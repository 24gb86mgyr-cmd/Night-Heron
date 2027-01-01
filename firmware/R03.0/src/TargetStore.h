#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
namespace NHWkybd {
// Versioned, fixed-layout NVS value for the last successfully paired P4.
// Never stores credentials; pairing still requires the local PSK and the P4
// physical consent. A saved address only removes manual entry.
struct Target {
 uint32_t magic=0x4e485054u; // NHPT
 uint8_t version=1;
 uint8_t ip[4]{};
 uint8_t valid=0;
 uint8_t reserved=0;
 uint8_t padding=0;
 bool usable() const {
  return magic==0x4e485054u && version==1 && valid==1 && reserved==0 && padding==0 &&
         ip[0]!=0 && ip[0]!=127 && ip[0]<224;
 }
 bool same(const Target& o) const {
  return usable() && o.usable() && !memcmp(ip,o.ip,4);
 }
};
static_assert(sizeof(Target)==12,"Target NVS layout");
// Strict dotted-quad parse. Rejects leading zeros, spaces, short or long
// fields, non-unicast and broadcast, so a typed address is never ambiguous.
inline bool parseIPv4(const char* text, Target& out) {
 if(!text) return false;
 unsigned value[4]{};unsigned field=0,digits=0;unsigned acc=0;
 for(const char* p=text;;++p){
  const char c=*p;
  if(c>='0'&&c<='9'){
   if(digits==3) return false;
   if(digits==1&&acc==0) return false; // leading zero
   acc=acc*10+unsigned(c-'0');++digits;
   if(acc>255) return false;
   continue;
  }
  if(c=='.'||c==0){
   if(!digits||field>3) return false;
   value[field++]=acc;acc=0;digits=0;
   if(c==0) break;
   continue;
  }
  return false;
 }
 if(field!=4||value[0]==0||value[0]==255||value[0]>=224) return false;
 Target t{};t.valid=1;
 for(unsigned i=0;i<4;++i) t.ip[i]=uint8_t(value[i]);
 if(!t.usable()) return false;
 out=t;return true;
}
inline bool formatIPv4(const Target& target,char* out,size_t cap) {
 if(!target.usable()||!out||cap<16) return false;
 const int n=snprintf(out,cap,"%u.%u.%u.%u",unsigned(target.ip[0]),
                      unsigned(target.ip[1]),unsigned(target.ip[2]),
                      unsigned(target.ip[3]));
 return n>0&&size_t(n)<cap;
}
inline bool decodeTarget(const void* data,size_t size,Target& out) {
 if(!data||size!=sizeof(Target)) return false;
 Target t{};memcpy(&t,data,sizeof t);
 if(!t.usable()) return false;
 out=t;return true;
}
}
