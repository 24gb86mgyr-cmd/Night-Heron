#pragma once
#include <stdint.h>
#include <string.h>
namespace NH {
// Observed legacy VERSION banner; no authentication or new remote verb.
struct C5Peer {
 char version[64]{};
 uint32_t observedAt=0;
 bool seen=false,valid=false;
 void invalidate(){valid=false;}
 bool fresh(uint32_t now)const{return valid&&uint32_t(now-observedAt)<=300000u;}
 const char* state(uint32_t now)const{return fresh(now)?(!strcmp(version,"v6.7-bridge-safe-candidate")?"KNOWN V6.7":!strcmp(version,"v6.9-aurora-candidate")?"AURORA CANDIDATE":"UNRECOGNIZED VERSION"):seen?"STALE / UNVERIFIED":"NOT OBSERVED";}
 bool observe(const char* text,uint32_t now,bool complete){
  valid=false;if(!complete||!text)return false;
  constexpr char prefix[]="ESP32-C5 BRIDGE VERSION: ";
  const char* p=text;char candidate[64]{};unsigned matches=0;
  while(*p){const char* e=strchr(p,'\n');if(!e)e=p+strlen(p);size_t n=size_t(e-p);if(n&&p[n-1]=='\r')--n;
   if(n>=sizeof(prefix)-1&&!strncmp(p,prefix,sizeof(prefix)-1)){size_t len=n-(sizeof(prefix)-1);if(++matches!=1||!len||len>=sizeof candidate)return false;
    const char* v=p+sizeof(prefix)-1;for(size_t i=0;i<len;++i){char c=v[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-'||c=='_'))return false;}memcpy(candidate,v,len);candidate[len]=0;}
   if(!*e)break;
   p=e+1;
  }
  if(matches!=1)return false;
  memcpy(version,candidate,sizeof version);observedAt=now;seen=valid=true;return true;
 }
};
}
