#pragma once
// BEACON: a second LoRa node for PHOSPHOR's bench tests. It listens, shows what it hears, and sends one
// packet only when its button is pressed twice. This part has no Arduino code, so tests/beacon.cpp runs it.
//
// The radio profile, the rule for when it may transmit and the arm / single use / 10 s pause guard are
// PHOSPHOR's own (RadioPolicy.h). There is no second copy to fall out of step.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../R03.0/src/RadioPolicy.h"
namespace NH { namespace Beacon {
constexpr int POWER_DBM=2;                     // same as PHOSPHOR's bench power
constexpr size_t COLS=14,ROWS=4,TEXT=56;       // 9x15 bold on the 128x64 OLED: 10 px capitals, about 1.7 mm
static_assert(COLS*ROWS==TEXT,"a full PHOSPHOR draft fills exactly one page");

// The BENCH TX preset, by name. False if it is missing or is ever changed to something that may not transmit.
inline bool benchProfile(RadioProfile& p){
 for(const auto& r:radioPresets)if(!strcmp(r.name,"BENCH TX"))return p.parse(r.config)&&p.txProfile();
 return false;
}

// One true per debounced press. A button already held at power-on does not count until it has been let go.
struct Button{
 bool level=false,stable=true;uint32_t since=0;
 bool pressed(bool down,uint32_t now){
  if(down!=level){level=down;since=now;}
  if(level==stable||uint32_t(now-since)<30)return false;
  stable=level;return stable;
 }
};

struct Node{
 enum class Do:uint8_t{Nothing,Send};
 RadioProfile profile;TxGuard guard;
 uint32_t heard=0,bad=0,sent=0,heardAt=0;float rssi=0,snr=0;char text[TEXT+1]{};
 bool sending=false;const char* fault=nullptr;

 bool cooling(uint32_t now)const{return guard.sent&&uint32_t(now-guard.last)<10000;}
 // First press arms for 30 s, a second one sends. Nothing else transmits.
 Do press(uint32_t now){
  if(fault||sending||!profile.txProfile()||cooling(now))return Do::Nothing;
  if(guard.consume(now)){sending=true;return Do::Send;}
  guard.arm(now);return Do::Nothing;
 }
 size_t reply(char* out,size_t cap)const{
  const int n=heard?snprintf(out,cap,"BEACON %lu / HEARD %lu / LAST %.0f dBm",(unsigned long)sent+1,(unsigned long)heard,rssi)
                   :snprintf(out,cap,"BEACON %lu / NOTHING HEARD YET",(unsigned long)sent+1);
  return n<0?0:size_t(n)<cap?size_t(n):cap-1;
 }
 void received(const uint8_t* data,size_t n,float r,float s,uint32_t now){
  ++heard;heardAt=now;rssi=r;snr=s;if(n>TEXT)n=TEXT;
  for(size_t i=0;i<n;++i)text[i]=data[i]>=32&&data[i]<=126?char(data[i]):'.';text[n]=0;
 }
 // Four rows of at most 14 characters.
 void screen(uint32_t now,char (*r)[COLS+1])const{
  for(size_t i=0;i<ROWS;++i)r[i][0]=0;
  auto row=[&](size_t i,const char* f,auto... a){snprintf(r[i],COLS+1,f,a...);};
  if(fault){row(0,"%s","RADIO FAULT");const size_t n=strlen(fault);for(size_t i=0;i<3&&i*COLS<n;++i)row(i+1,"%s",fault+i*COLS);return;}
  if(sending){row(0,"%s","SENDING");row(1,"%d dBm",POWER_DBM);return;}
  if(guard.available(now)){row(0,"TX ARMED %us",remainingSeconds(now,guard.armedAt,30000));row(1,"%s","PRESS TO SEND");row(3,"%s","WAIT = CANCEL");return;}
  if(!heard){row(0,"%s","LISTENING");row(1,"%.1f MHz",profile.khz/1000.0);row(2,"BW%u SF%u",profile.bw,profile.sf);}
  else if(uint32_t(now-heardAt)/3000%2==0){const size_t n=strlen(text);if(!n)row(0,"%s","(EMPTY)");for(size_t i=0;i<ROWS&&i*COLS<n;++i)row(i,"%s",text+i*COLS);return;}
  else{row(0,"HEARD %lu",(unsigned long)heard%1000000);row(1,"%.0f dBm",rssi);row(2,"SNR %.1f",snr);}
  if(cooling(now))row(3,"SENT WAIT %us",remainingSeconds(now,guard.last,10000));
  else row(3,"TX %lu BAD %lu",(unsigned long)(sent>999?999:sent),(unsigned long)(bad>999?999:bad));
 }
 // One line per packet on USB. Quotes and backslashes are escaped, so a packet cannot fake a line.
 size_t line(char* out,size_t cap)const{
  int n=snprintf(out,cap,"RX n=%lu rssi=%.1f snr=%.1f bad=%lu text=\"",(unsigned long)heard,rssi,snr,(unsigned long)bad);
  size_t at=n<0?0:size_t(n);if(at+3>=cap)return 0;
  for(const char* p=text;*p&&at+4<cap;++p){
   if(*p=='"'||*p=='\\')out[at++]='\\';
   out[at++]=*p;
  }
  out[at++]='"';out[at]=0;return at;
 }
};
}}
