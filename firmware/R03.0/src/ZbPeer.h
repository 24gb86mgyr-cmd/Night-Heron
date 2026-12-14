#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
namespace NH {
// Read-only observation of the C5 bridge's v6.9-experimental Zigbee/Thread
// status text (see BitPirateC5WirelessExpander
// experimental/v69/ZigbeeDiagnostics.h, writeStatusText()). Modeled directly
// on C5Peer.h's VERSION-banner pattern: bounded parsing, no authentication,
// no new remote verb, no action taken on the device's behalf. This struct
// only ever reports what the last "ZB STATUS" reply said.
//
// NOT WIRED IN YET. This file compiles standalone but is not instantiated or
// polled from main.cpp, Navigation.h, or BitPirateModes.h -- that is a
// separate, hardware-reviewed step (see docs/ZIGBEE-THREAD-PROPOSAL.md),
// kept out of this change so nothing here can affect the existing
// static_assert-sized mode carousel or any safety-gated control flow. The
// Lab's zigbee-thread.html page exercises the same C5 ZB STATUS /
// C5 ZB SCAN commands directly over USB in the meantime.
struct ZbPeer {
 enum class State : uint8_t { NotObserved, Ready, Initializing, Fault, Stale };
 char role[16]{};
 char note[64]{};
 uint32_t observedAt=0;
 uint8_t channel=0;
 bool seen=false,valid=false;
 void invalidate(){valid=false;}
 bool fresh(uint32_t now)const{return valid&&uint32_t(now-observedAt)<=300000u;} // 5 min, same window as C5Peer
 State state(uint32_t now)const{
  if(!seen)return State::NotObserved;
  if(!fresh(now))return State::Stale;
  if(!strcmp(role,"FAULT"))return State::Fault;
  if(!strcmp(role,"INITIALIZING"))return State::Initializing;
  return valid?State::Ready:State::Fault;
 }
 // Parses the body of a completed "ZB STATUS" reply (the text already
 // stripped of the @C5 BEGIN/END frame by C5Frame, same as C5Peer::observe
 // receives post-frame text). Expects line-oriented ZB_KEY=VALUE pairs as
 // produced by ZigbeeDiagnostics::writeStatusText(). Rejects anything that
 // doesn't look like that exact shape rather than guessing.
 bool observe(const char* text,uint32_t now,bool complete){
  valid=false;if(!complete||!text)return false;
  char stateField[16]{},roleField[16]{},noteField[64]{};unsigned chField=0;
  bool haveState=false,haveRole=false;
  const char* p=text;
  while(*p){
   const char* e=strchr(p,'\n');if(!e)e=p+strlen(p);
   size_t n=size_t(e-p);if(n&&p[n-1]=='\r')--n;
   // Strict charset for fields that drive state()/fresh() decisions.
   auto tokenField=[&](const char* key,char* out,size_t outLen)->bool{
    size_t klen=strlen(key);
    if(n<=klen||strncmp(p,key,klen))return false;
    size_t len=n-klen;if(!len||len>=outLen)return false;
    for(size_t i=0;i<len;++i){char c=p[klen+i];
     if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-'||c=='_'))return false;}
    memcpy(out,p+klen,len);out[len]=0;return true;
   };
   // Looser charset for the advisory note field only: any printable ASCII.
   // Never consulted by state()/fresh()/channel -- purely informational, so
   // it can safely accept the comma/space text writeStatusText() actually
   // produces (e.g. "initialized, no join attempted").
   auto textField=[&](const char* key,char* out,size_t outLen)->bool{
    size_t klen=strlen(key);
    if(n<=klen||strncmp(p,key,klen))return false;
    size_t len=n-klen;if(!len||len>=outLen)return false;
    for(size_t i=0;i<len;++i){unsigned char c=(unsigned char)p[klen+i];if(c<0x20||c>0x7E)return false;}
    memcpy(out,p+klen,len);out[len]=0;return true;
   };
   if(tokenField("ZB_STATE=",stateField,sizeof stateField))haveState=true;
   else if(tokenField("ZB_ROLE=",roleField,sizeof roleField))haveRole=true;
   else if(textField("ZB_NOTE=",noteField,sizeof noteField)){} // optional, sanitized above
   else if(n>strlen("ZB_CHANNEL=")&&!strncmp(p,"ZB_CHANNEL=",11)){
    unsigned v=0;bool digits=true;
    for(size_t i=11;i<n;++i){if(p[i]<'0'||p[i]>'9'){digits=false;break;}v=v*10+unsigned(p[i]-'0');if(v>26){digits=false;break;}}
    if(digits)chField=v;
   }
   if(!*e)break;
   p=e+1;
  }
  if(!haveState)return false;
  // snprintf, not memcpy: these are fixed C-string literals/variables, not
  // fields whose exact length is already known the way the parsed tokens
  // above are -- memcpy(dst,"FAULT",sizeof role) would over-read past the
  // literal's 6 bytes trying to fill all 16 bytes of `role`.
  snprintf(role,sizeof role,"%s",haveRole?roleField:"NONE");
  memcpy(note,noteField,sizeof note);
  channel=uint8_t(chField);
  observedAt=now;seen=true;
  valid=!strcmp(stateField,"READY")||!strcmp(stateField,"INITIALIZING");
  if(!strcmp(stateField,"FAULT")){snprintf(role,sizeof role,"FAULT");valid=true;} // observed-fault is still a valid observation
  if(!strcmp(stateField,"INITIALIZING"))snprintf(role,sizeof role,"INITIALIZING");
  return true;
 }
};
}
