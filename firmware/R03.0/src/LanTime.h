#pragma once
// UTC from NEXUS (the Pi) over the LAN, for MeshCore message times. One SNTP question to the NEXUS address
// already saved for 4CAST: no name lookup, no internet server, no library, no task. It sets a clock and
// nothing else. SNTP is not authenticated, so the signed health push keeps its own HP TIME.
#include <errno.h>
#include <fcntl.h>
#include <lwip/inet.h>
#include <lwip/sockets.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include "FourCastSettings.h"
namespace NHTime {
constexpr uint32_t MIN_UTC=1704067200u,MAX_UTC=2147483647u,FROM_1900=2208988800u;
constexpr uint32_t WAIT_MS=1500,RETRY_MS=60000,REFRESH_MS=6u*3600u*1000u;
inline void ask(uint8_t (&p)[48],const uint8_t (&nonce)[8]){memset(p,0,48);p[0]=0x23;memcpy(p+40,nonce,8);} // version 4, client
// Only a synchronized server's answer to this very question counts.
inline bool answer(const uint8_t* p,size_t n,const uint8_t (&nonce)[8],uint32_t& utc){
 if(n<48||(p[0]&7)!=4||p[0]>>6==3||p[1]<1||p[1]>15||memcmp(p+24,nonce,8))return false;
 const uint32_t t=(uint32_t(p[40])<<24|uint32_t(p[41])<<16|uint32_t(p[42])<<8|p[43])-FROM_1900;
 if(t<MIN_UTC||t>MAX_UTC)return false;
 utc=t;return true;
}
struct Client{
 int fd=-1;uint8_t nonce[8]{};uint32_t askedAt=0,nextAt=0;bool scheduled=false;uint16_t port=123;
 void stop(){if(fd>=0)close(fd);fd=-1;}
 void again(uint32_t now,uint32_t wait){stop();nextAt=now+wait;scheduled=true;}
 // True once, with utc filled in, when an answer arrives. permit false drops the question at once.
 template<class Random> bool tick(uint32_t now,bool permit,const char* host,Random random,uint32_t& utc){
  if(!permit||!NHWeather::privateIPv4(host)){stop();return false;}
  if(fd<0){
   if(scheduled&&int32_t(now-nextAt)<0)return false;
   sockaddr_in to{};to.sin_family=AF_INET;to.sin_port=htons(port);
   if(inet_pton(AF_INET,host,&to.sin_addr)!=1)return false;
   fd=socket(AF_INET,SOCK_DGRAM,0);uint8_t p[48];
   for(auto& b:nonce)b=uint8_t(random());
   ask(p,nonce);const int flags=fd<0?-1:fcntl(fd,F_GETFL,0);
   // connect() makes the socket accept datagrams from this address only.
   if(fd<0||flags<0||fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0||connect(fd,reinterpret_cast<sockaddr*>(&to),sizeof to)<0||send(fd,p,sizeof p,0)!=int(sizeof p)){again(now,RETRY_MS);return false;}
   askedAt=now;return false;
  }
  uint8_t p[64];const int n=int(recv(fd,p,sizeof p,0));
  if(n>0&&answer(p,size_t(n),nonce,utc)){again(now,REFRESH_MS);return true;}
  if((n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK)||uint32_t(now-askedAt)>=WAIT_MS)again(now,RETRY_MS);
  return false;
 }
};
}
