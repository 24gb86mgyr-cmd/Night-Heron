#pragma once
#include "FourCast2.h"
#include <lwip/sockets.h>
#include <lwip/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
namespace NHWeather {
// Foreground nonblocking one-shot client. No HTTP/TLS library or background task.
struct Client {
 View view;HttpFrame frame;int fd=-1;uint8_t phase=0;
 uint32_t started=0,connectAt=0,retryAt=0;size_t sent=0;uint8_t attempts=0;in_addr serverIp{};
 char request[160]{},requestedZip[6]{},requestedUnit='F';
 const char* status="SET HOST / ZIP";
 // lastFailed: the most recent request ended in an error (not a user or guard cancel). The
 // card uses it to show "offline, showing last forecast" instead of a bare status.
 bool lastFailed=false;
 int httpStatus()const{ // "HTTP/1.x NNN ..." -> NNN, or 0
  if(strncmp(frame.buf,"HTTP/1.",7)||(frame.buf[7]!='0'&&frame.buf[7]!='1')||frame.buf[8]!=' ')return 0;
  int v=0;for(int i=9;i<12;++i){char c=frame.buf[i];if(c<'0'||c>'9')return 0;v=v*10+(c-'0');}return v;
 }
 static bool privateHost(const char* host,in_addr* addr=nullptr){
  in_addr a{};if(!host||inet_pton(AF_INET,host,&a)!=1)return false;
  uint32_t ip=ntohl(a.s_addr);
  bool ok=(ip>>24)==10||(ip>>20)==0xac1||(ip>>16)==0xc0a8;
  if(ok&&addr){*addr=a;}return ok;
 }
 void cancel(const char* why="CANCELLED"){
  if(fd>=0){close(fd);}fd=-1;phase=0;status=why;
 }
 void fail(const char* why){cancel(why);lastFailed=true;}
 bool start(const char* host,const char* zip,char unit,uint32_t now){
  in_addr ip{};
  if(phase||!privateHost(host,&ip)||!zipValid(zip)||(unit!='C'&&unit!='F')){status="SET PRIVATE HOST / ZIP";return false;}
  int n=snprintf(request,sizeof request,"GET /v1/4cast?zip=%s&units=%c HTTP/1.0\r\nHost: %s:8788\r\nConnection: close\r\n\r\n",zip,unit,host);
  if(n<=0||size_t(n)>=sizeof request){status="REQUEST TOO LONG";return false;}
  serverIp=ip;started=now;attempts=0;copy(requestedZip,zip);requestedUnit=unit;
  return open(now);
 }
 bool open(uint32_t now){
  ++attempts;connectAt=now;
  fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
  if(fd<0){fail("SOCKET FAILED");return false;}
  int f=fcntl(fd,F_GETFL,0);
  if(fd>=FD_SETSIZE||f<0||fcntl(fd,F_SETFL,f|O_NONBLOCK)<0){fail("SOCKET SETUP FAILED");return false;}
  sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(8788);a.sin_addr=serverIp;
  int rc=connect(fd,(sockaddr*)&a,sizeof a);
  if(rc<0&&errno!=EINPROGRESS&&errno!=EWOULDBLOCK){fail("NEXUS UNREACHABLE");return false;}
  frame=HttpFrame{};sent=0;
  phase=rc==0?2:1;status="REQUESTING NEXUS";return true;
 }
 bool tick(uint32_t now){
  if(!phase)return false;
  if(phase==1&&uint32_t(now-connectAt)>=2000u){fail("NEXUS UNREACHABLE");return true;}
  if(uint32_t(now-started)>=45000u){fail("NEXUS TIMEOUT");return true;}
  if(phase==4){if(int32_t(now-retryAt)<0)return false;if(!open(now))return true;}
  if(phase==1){
   fd_set w;FD_ZERO(&w);FD_SET(fd,&w);timeval tv{};
   int r=select(fd+1,nullptr,&w,nullptr,&tv);
   if(r<0){fail("NEXUS UNREACHABLE");return true;}if(!r)return false;
   int e=0;socklen_t n=sizeof e;if(getsockopt(fd,SOL_SOCKET,SO_ERROR,&e,&n)<0||e){fail("NEXUS UNREACHABLE");return true;}phase=2;
  }
  if(phase==2){
   int n=send(fd,request+sent,strlen(request)-sent,0);
   if(n<0){if(errno==EAGAIN||errno==EWOULDBLOCK)return false;fail("SEND FAILED");return true;}
   sent+=size_t(n);if(sent<strlen(request))return false;phase=3;
  }
  if(phase==3){
   char b[256];int n=recv(fd,b,sizeof b,0);
   if(n<0){if(errno==EAGAIN||errno==EWOULDBLOCK)return false;fail("RECEIVE FAILED");return true;}
   if(!n){fail("TRUNCATED FORECAST");return true;}
   if(!frame.push(b,size_t(n))){
    const int code=httpStatus();
    const bool retryable=code==503||code==429;
    if(retryable&&attempts<12&&uint32_t(now-started)<42000u){close(fd);fd=-1;phase=4;retryAt=now+3000u;status="WAITING / NEXUS CACHE";return true;}
    // Permanent gateway answers end the request at once instead of retrying for 45 s.
    fail(retryable?"NWS UNAVAILABLE / NO CACHE":code==400?"ZIP UNKNOWN TO NEXUS":code==403?"NEXUS REFUSED / ALLOW ADV IP":
         code==404?"NOT A 4CAST GATEWAY":"HTTP ERROR / BAD RECORD");return true;
   }
   if(frame.done){
    View v;
    if(!v.parse(frame.body(),frame.expected,now)||strcmp(v.location,requestedZip)||v.units!=requestedUnit){fail("INVALID FORECAST");return true;}
    view=v;lastFailed=false;cancel("FORECAST READY");return true;
   }
  }
  return false;
 }
};
}
