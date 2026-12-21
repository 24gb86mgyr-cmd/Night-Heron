#pragma once
// 4CAST configuration kept across reboots: NVS namespace "nh-4cast", key "cfg".
// Non-secret only: the NEXUS gateway's private IPv4, a five-digit US ZIP and the unit letter.
// No coordinates, no credentials. Fixed layout and version so a future change cannot
// misread an older record. No Arduino dependency, so tests/fourcast_settings.cpp can pin it.
#include <stdint.h>
#include <string.h>
namespace NHWeather {
// Same rule as Client::privateHost (10/8, 172.16/12, 192.168/16), without inet_pton:
// exactly four decimal octets of 1-3 digits, each 0-255, nothing else.
inline bool privateIPv4(const char* s){
 if(!s)return false;
 unsigned octet[4]{};unsigned n=0;
 for(;;){
  unsigned digits=0,v=0;
  while(*s>='0'&&*s<='9'){if(++digits>3)return false;v=v*10u+unsigned(*s-'0');++s;}
  if(!digits||v>255||n>=4)return false;
  octet[n++]=v;
  if(*s==0)break;
  if(*s!='.')return false;
  ++s;
 }
 if(n!=4)return false;
 return octet[0]==10||(octet[0]==172&&(octet[1]&0xF0u)==16)||(octet[0]==192&&octet[1]==168);
}
inline bool zipDigits(const char* s){if(!s||strlen(s)!=5)return false;for(unsigned i=0;i<5;++i)if(s[i]<'0'||s[i]>'9')return false;return true;}
struct Settings {
 uint8_t version=1;
 char host[16]{};          // empty = not configured
 char zip[6]{'0','2','1','2','9',0};
 char units='F';
 uint8_t reserved=0;
 bool valid()const{
  if(version!=1||reserved!=0||(units!='C'&&units!='F'))return false;
  if(memchr(host,0,sizeof host)==nullptr||memchr(zip,0,sizeof zip)==nullptr)return false;
  return (host[0]==0||privateIPv4(host))&&zipDigits(zip);
 }
 bool setHost(const char* h){if(!privateIPv4(h)||strlen(h)>=sizeof host)return false;memcpy(host,h,strlen(h)+1);return true;}
 bool setZip(const char* z){if(!zipDigits(z))return false;memcpy(zip,z,6);return true;}
 bool setUnits(char u){if(u!='C'&&u!='F')return false;units=u;return true;}
};
static_assert(sizeof(Settings)==25,"4CAST settings NVS layout");
}
