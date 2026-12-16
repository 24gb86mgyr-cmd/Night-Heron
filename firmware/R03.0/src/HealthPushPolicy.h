#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
namespace NHHealth {
constexpr uint32_t INTERVAL_MS=300000u, RETRY_MS=30000u, MAX_PENDING_MS=300000u;
constexpr uint64_t CLOCK_MAX_MS=12ull*60*60*1000;
inline bool due(uint32_t now,uint32_t at){return int32_t(now-at)>=0;}
inline bool allowed(bool enrolled,bool connected,bool clear,bool charge){
 return enrolled&&connected&&clear&&!charge;
}
inline bool label(const char* s,size_t limit=24){
 if(!s||!*s||strlen(s)>limit||!((s[0]>='a'&&s[0]<='z')||(s[0]>='0'&&s[0]<='9')))return false;
 for(;*s;++s)if(!((*s>='a'&&*s<='z')||(*s>='0'&&*s<='9')||*s=='-'))return false;
 return true;
}
// Conservative token-level suppression: also catches LOCAL wrappers and alias definitions.
// This controls terminal history, not USB authorization.
inline bool containsHealthToken(const char* s){
 if(!s)return false;
 while(*s){
  while(*s==' '||*s=='\t')++s;
  const char* start=s;
  while(*s&&*s!=' '&&*s!='\t')++s;
  if(s-start==2&&(start[0]=='H'||start[0]=='h')&&(start[1]=='P'||start[1]=='p'))return true;
 }
 return false;
}
inline bool hex(const char* s,size_t n){
 if(!s||strlen(s)!=n)return false;
 for(;*s;++s)if(!((*s>='0'&&*s<='9')||(*s>='a'&&*s<='f')))return false;
 return true;
}
inline void wipe(void* p,size_t n){volatile uint8_t* q=static_cast<volatile uint8_t*>(p);while(n--)*q++=0;}
inline void hexout(const uint8_t* in,size_t n,char* out){
 const char* alphabet="0123456789abcdef";for(size_t i=0;i<n;++i){out[2*i]=alphabet[in[i]>>4];out[2*i+1]=alphabet[in[i]&15];}out[2*n]=0;
}
struct Clock {
 uint64_t utc=0,base=0;
 bool set(uint64_t epoch,uint64_t mono){
  if(epoch<1704067200ull||epoch>4102444800ull)return false;
  utc=epoch;base=mono;return true;
 }
 uint64_t now(uint64_t mono)const{
  if(!utc||mono<base||mono-base>CLOCK_MAX_MS)return 0;
  return utc+(mono-base)/1000;
 }
 void clear(){utc=base=0;}
};
struct Snapshot {
 uint32_t uptime=0,heapMin=0,heapFree=0,cpuMhz=0;
 int batteryMv=-1,cpu0=-1,cpu1=-1;
 int64_t radioTx=-1,radioRx=-1,radioFaults=-1;
 bool eco=false;
 const char* reset="OTHER";
};
inline void nullable(int64_t value,char (&out)[24]){
 if(value<0)memcpy(out,"null",5);
 else snprintf(out,sizeof out,"%llu",(unsigned long long)value);
}
inline bool body(const char* device,const char* boot,uint32_t seq,const Snapshot& s,uint32_t dropped,char* out,size_t cap){
 if(!label(device)||!hex(boot,32)||!seq||s.uptime>2147483647u)return false;
 const char* reasons[]={"POWERON","SW","PANIC","BROWNOUT","WDT","OTHER"};bool valid=false;
 for(const auto* r:reasons)if(s.reset&&!strcmp(s.reset,r))valid=true;
 if(!valid)return false;
 char b[48],tx[24],rx[24],faults[24],c0[24],c1[24];
 if(s.batteryMv>=2500&&s.batteryMv<=4500)snprintf(b,sizeof b,"{\"available\":true,\"mv\":%d}",s.batteryMv);
 else memcpy(b,"{\"available\":false}",20);
 nullable(s.radioTx,tx);nullable(s.radioRx,rx);nullable(s.radioFaults,faults);
 nullable(s.cpu0>=0&&s.cpu0<=100?s.cpu0:-1,c0);nullable(s.cpu1>=0&&s.cpu1<=100?s.cpu1:-1,c1);
 int n=snprintf(out,cap,
  "{\"schema\":\"NH-HEALTH-1\",\"device\":\"%s\",\"boot_id\":\"%s\",\"seq\":%lu,"
  "\"fw\":\"NH-CORE-03-HP1\",\"uptime_s\":%lu,\"reset_reason\":\"%s\",\"heap_min_free\":%lu,"
  "\"battery\":%s,\"charge\":\"UNKNOWN\",\"power_profile\":\"%s\","
  "\"radio\":{\"profile\":\"OFF\",\"tx\":%s,\"rx\":%s,\"cad_busy\":null,\"faults\":%s},"
  "\"gnss\":{\"sats_seen\":null,\"cno_max_dbhz\":null},\"dropped\":%lu,"
  "\"metrics\":{\"heap_free\":%lu,\"cpu_mhz\":%lu,\"cpu0_pct\":%s,\"cpu1_pct\":%s}}",
  device,boot,(unsigned long)seq,(unsigned long)s.uptime,s.reset,(unsigned long)s.heapMin,
  b,s.eco?"ECO":"NORMAL",tx,rx,faults,(unsigned long)dropped,(unsigned long)s.heapFree,
  (unsigned long)s.cpuMhz,c0,c1);
 return n>0&&size_t(n)<cap;
}
inline bool canonical(const char* device,uint64_t ts,const char* digest,char* out,size_t cap){
 if(!label(device)||!hex(digest,64)||!ts||ts>999999999999ull)return false;
 int n=snprintf(out,cap,"NH-HEALTH-1\nPOST\n/v1/health\n%s\n%llu\n%s",device,(unsigned long long)ts,digest);
 return n>0&&size_t(n)<cap;
}
}
