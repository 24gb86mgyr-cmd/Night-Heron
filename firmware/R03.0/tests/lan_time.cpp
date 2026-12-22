// The LAN time client (src/LanTime.h) against a pretend network.
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
static int opened=0,closed=0,failSend=0;static std::string to,question,reply;static int recvError=EAGAIN;
static int simSocket(int,int type,int){assert(type==SOCK_DGRAM);++opened;question.clear();return 7;}
static int simClose(int){++closed;return 0;}
static int simFcntl(int,int,int){return 0;}
static int simConnect(int,const sockaddr* a,socklen_t){const auto* s=reinterpret_cast<const sockaddr_in*>(a);char b[32];inet_ntop(AF_INET,&s->sin_addr,b,sizeof b);to=std::string(b)+":"+std::to_string(ntohs(s->sin_port));return 0;}
static ssize_t simSend(int,const void* p,size_t n,int){if(failSend)return -1;question.assign(static_cast<const char*>(p),n);return ssize_t(n);}
static ssize_t simRecv(int,void* p,size_t n,int){if(reply.empty()){errno=recvError;return -1;}const size_t k=reply.size()<n?reply.size():n;memcpy(p,reply.data(),k);reply.clear();return ssize_t(k);}
#define socket simSocket
#define close simClose
#define fcntl simFcntl
#define connect simConnect
#define send simSend
#define recv simRecv
#include "../src/LanTime.h"
static uint32_t seed=1;static uint32_t dice(){return seed=seed*1664525u+1013904223u;}
static std::string good(uint32_t utc){std::string r(48,'\0');const uint32_t t=utc+2208988800u;r[0]=0x24;r[1]=3;r.replace(24,8,question.substr(40,8));r[40]=char(t>>24);r[41]=char(t>>16);r[42]=char(t>>8);r[43]=char(t);return r;}
int main(){
 const uint32_t UTC=1798000000u;NHTime::Client c;uint32_t utc=0,now=1000;auto tick=[&](bool ok=true,const char* h="10.0.0.5"){return c.tick(now,ok,h,dice,utc);};
 // No Wi-Fi, no saved address, a name or a public address: nothing is ever sent.
 assert(!tick(false)&&!tick(true,"")&&!tick(true,"pool.ntp.org")&&!tick(true,"8.8.8.8")&&!tick(true,"127.0.0.1")&&!opened);
 // One question to the saved address; the answer sets the time once.
 assert(!tick()&&opened==1&&to=="10.0.0.5:123"&&question.size()==48&&question[0]==0x23);assert(!tick());reply=good(UTC);now+=20;assert(tick()&&utc==UTC&&closed==1);
 // Then quiet for six hours.
 for(int i=0;i<359;++i){now+=60000;assert(!tick()&&opened==1);}now+=60001;assert(!tick()&&opened==2);
 // Wrong answers are ignored: another question's, unsynchronized, not a server, no or bad stratum, short, absurd times.
 auto refused=[&](std::string r){reply=r;now+=5;const bool got=tick();assert(!got&&c.fd>=0);};
 {auto r=good(UTC);r[24]=char(r[24]+1);refused(r);}{auto r=good(UTC);r[0]=char(0xE4);refused(r);}{auto r=good(UTC);r[0]=0x23;refused(r);}{auto r=good(UTC);r[1]=0;refused(r);}{auto r=good(UTC);r[1]=16;refused(r);}
 refused(good(UTC).substr(0,47));refused(good(1600000000u));refused(std::string(48,'\0'));refused("x");
 reply=good(UTC+5);assert(tick()&&utc==UTC+5);
 // Silence gives up after 1.5 s and waits a minute. So do a refused port and a failed send.
 now+=NHTime::REFRESH_MS+1;tick();const int n=opened;now+=1500;assert(!tick()&&c.fd<0);now+=59000;assert(!tick()&&opened==n);now+=1001;assert(!tick()&&opened==n+1);
 recvError=ECONNREFUSED;assert(!tick()&&c.fd<0);recvError=EAGAIN;now+=60001;failSend=1;assert(!tick()&&c.fd<0);failSend=0;
 // Losing Wi-Fi or starting a radio session drops the question, and a late answer cannot count.
 now+=60001;tick();assert(c.fd>=0);reply=good(UTC);assert(!tick(false)&&c.fd<0);reply.clear();assert(opened==closed);
 // The millisecond clock wrapping does not stall or flood it.
 now=UINT32_MAX-100;c=NHTime::Client{};tick();now+=1600;tick();const int k=opened;now+=59000;tick();assert(opened==k);now+=2000;tick();assert(opened==k+1);
 puts("PASS LAN time: saved private address only, answer checked against its question, retry and refresh limits");
}
