#pragma once
#include <cstdint>
#include <cstring>
namespace NH {
struct Profile {
 char ssid[33]{},pass[65]{};
 bool valid() const {
  const char* a=(const char*)memchr(ssid,0,sizeof ssid);
  const char* b=(const char*)memchr(pass,0,sizeof pass);
  if(!a||!b||a==ssid)return false;
  const auto n=b-pass;
  if(n==0||(n>=8&&n<=63))return true;
  if(n!=64)return false;
  for(auto c:pass){if(!c)break;if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;}
  return true;
 }
};
inline bool sameProfile(const Profile& a,const Profile& b){return !strcmp(a.ssid,b.ssid)&&!strcmp(a.pass,b.pass);}
inline bool due(uint32_t now,uint32_t at){return uint32_t(now-at)<0x80000000u;}
struct Backoff {
 unsigned failures=0;
 uint32_t next=0;
 void reset(uint32_t now){failures=0;next=now;}
 void failed(uint32_t now){if(failures<6)++failures;uint32_t seconds=5u<<(failures-1);if(seconds>60)seconds=60;next=now+seconds*1000;}
 bool ready(uint32_t now)const{return due(now,next);}
};
}
