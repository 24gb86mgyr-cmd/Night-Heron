#pragma once
#include "HealthPushPolicy.h"
#include <mbedtls/md.h>
#include <esp_random.h>
#include <lwip/sockets.h>
#include <lwip/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <strings.h>
namespace NHHealth {
struct Client {
 uint8_t key[32]{};
 char host[16]{},device[25]{},boot[33]{};
 char bodyBuf[768]{},request[1280]{},header[768]{};
 Clock clock;
 in_addr address{};
 int fd=-1;
 uint8_t phase=0;
 bool enrolled=false,pending=false;
 uint32_t seq=0,dropped=0,bodyAt=0,nextAt=0,started=0,lastAck=0;
 size_t sent=0,used=0;
 const char* status="DISABLED / USB ENROLL";
 static int digit(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
 static bool privateHost(const char* s,in_addr& a){
  if(!s||inet_pton(AF_INET,s,&a)!=1)return false;
  uint32_t ip=ntohl(a.s_addr);
  return (ip>>24)==10||(ip>>20)==0xac1||(ip>>16)==0xc0a8;
 }
 void closeWire(){
  if(fd>=0)close(fd);
  fd=-1;phase=0;sent=used=0;
  wipe(request,sizeof request);wipe(header,sizeof header);
 }
 void dropBody(){
  if(pending&&dropped<UINT32_MAX)++dropped;
  pending=false;wipe(bodyBuf,sizeof bodyBuf);
 }
 void off(){
  closeWire();dropBody();wipe(key,sizeof key);wipe(host,sizeof host);wipe(device,sizeof device);wipe(boot,sizeof boot);
  clock.clear();enrolled=false;seq=dropped=0;status="DISABLED";
 }
 bool set(const char* h,const char* d,const char* secret,uint32_t now){
  in_addr a{};
  if(!privateHost(h,a)||!label(d)||!secret||strlen(secret)!=64)return false;
  uint8_t k[32]{};
  for(unsigned i=0;i<32;++i){int x=digit(secret[2*i]),y=digit(secret[2*i+1]);if(x<0||y<0){wipe(k,sizeof k);return false;}k[i]=uint8_t(x*16+y);}
  off();memcpy(key,k,32);wipe(k,sizeof k);
  snprintf(host,sizeof host,"%s",h);snprintf(device,sizeof device,"%s",d);
  address=a;enrolled=true;nextAt=now;status="RAM KEY / SET UTC";return true;
 }
 void pause(uint32_t now){
  if(phase){closeWire();nextAt=now+RETRY_MS;status="PAUSED / KEEP PENDING";}
 }
 void expire(uint32_t now){
  if(pending&&uint32_t(now-bodyAt)>=MAX_PENDING_MS){closeWire();dropBody();nextAt=now;status="STALE RECORD DISCARDED";}
 }
 bool wantsSample(uint32_t now,uint64_t mono,bool permit){
  expire(now);
  return permit&&enrolled&&!phase&&!pending&&clock.now(mono)&&due(now,nextAt);
 }
 void retry(uint32_t now,const char* why){
  closeWire();nextAt=now+RETRY_MS;status=why;
 }
 bool open(uint32_t now,uint64_t utc){
  uint8_t digest[32]{},mac[32]{};
  char hexDigest[65]{},hexMac[65]{},msg[160]{};
  const mbedtls_md_info_t* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  bool ok=md&&mbedtls_md(md,reinterpret_cast<const unsigned char*>(bodyBuf),strlen(bodyBuf),digest)==0;
  if(ok){hexout(digest,32,hexDigest);ok=canonical(device,utc,hexDigest,msg,sizeof msg);}
  if(ok)ok=mbedtls_md_hmac(md,key,sizeof key,reinterpret_cast<const unsigned char*>(msg),strlen(msg),mac)==0;
  if(ok)hexout(mac,32,hexMac);
  int n=ok?snprintf(request,sizeof request,
   "POST /v1/health HTTP/1.0\r\nHost: %s:8788\r\nContent-Type: application/json\r\n"
   "X-NH-Device: %s\r\nX-NH-Ts: %llu\r\nX-NH-Sig: sha256=%s\r\nContent-Length: %u\r\nConnection: close\r\n\r\n%s",
   host,device,(unsigned long long)utc,hexMac,(unsigned)strlen(bodyBuf),bodyBuf):-1;
  wipe(digest,sizeof digest);wipe(mac,sizeof mac);wipe(hexDigest,sizeof hexDigest);wipe(hexMac,sizeof hexMac);wipe(msg,sizeof msg);
  if(n<=0||size_t(n)>=sizeof request){retry(now,"SIGN / RECORD FAILED");return false;}
  fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
  if(fd<0){retry(now,"SOCKET FAILED");return false;}
  int flags=fcntl(fd,F_GETFL,0);
  if(fd>=FD_SETSIZE||flags<0||fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0){retry(now,"NONBLOCK FAILED");return false;}
  sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(8788);a.sin_addr=address;
  int r=connect(fd,reinterpret_cast<sockaddr*>(&a),sizeof a);
  if(r<0&&errno!=EINPROGRESS&&errno!=EWOULDBLOCK){retry(now,"CONNECT FAILED");return false;}
  phase=r==0?2:1;started=now;sent=used=0;status="SENDING HEALTH";return true;
 }
 void complete(uint32_t now,int code){
  if(code==200||code==204){
   closeWire();pending=false;wipe(bodyBuf,sizeof bodyBuf);lastAck=now;nextAt=now+INTERVAL_MS;status="ACKNOWLEDGED";return;
  }
  if(code==401){clock.clear();retry(now,"AUTH / CHECK UTC AND KEY");return;}
  if(code==403||code==409){off();status="ENROLLMENT OR SEQUENCE REJECTED";return;}
  if(code==400||code==413||code==411){closeWire();dropBody();enrolled=false;wipe(key,sizeof key);status="SCHEMA REJECTED / RE-ENROLL";return;}
  retry(now,code==429||code==503?"NEXUS BUSY / RETRY":"HTTP NOT ACCEPTED");
 }
 void step(uint32_t now,uint64_t mono,bool permit,const Snapshot* sample){
  expire(now);
  if(!permit||!enrolled){pause(now);return;}
  uint64_t utc=clock.now(mono);
  if(!utc){pause(now);status="SET TRUSTED UTC VIA USB";return;}
  if(!phase){
   if(!due(now,nextAt))return;
   if(!pending){
    if(!sample)return;
    if(!boot[0]){uint8_t random[16];esp_fill_random(random,sizeof random);hexout(random,sizeof random,boot);wipe(random,sizeof random);}
    if(seq==UINT32_MAX){off();status="SEQUENCE EXHAUSTED / RE-ENROLL";return;}
    ++seq;
    if(!body(device,boot,seq,*sample,dropped,bodyBuf,sizeof bodyBuf)){retry(now,"RECORD FAILED");return;}
    pending=true;bodyAt=now;
   }
   if(!open(now,utc))return;
  }
  if(uint32_t(now-started)>=10000u||(phase==1&&uint32_t(now-started)>=2000u)){retry(now,"HEALTH TIMEOUT");return;}
  if(phase==1){
   fd_set w;FD_ZERO(&w);FD_SET(fd,&w);timeval tv{};
   int r=select(fd+1,nullptr,&w,nullptr,&tv);
   if(r<0){retry(now,"CONNECT FAILED");return;}if(!r)return;
   int e=0;socklen_t n=sizeof e;
   if(getsockopt(fd,SOL_SOCKET,SO_ERROR,&e,&n)<0||e){retry(now,"CONNECT FAILED");return;}phase=2;
  }
  if(phase==2){
   size_t left=strlen(request)-sent;
   if(left>256)left=256;
   int n=send(fd,request+sent,left,0);
   if(n<0){if(errno!=EAGAIN&&errno!=EWOULDBLOCK)retry(now,"SEND FAILED");return;}
   if(!n){retry(now,"SEND FAILED");return;}
   sent+=size_t(n);if(sent<strlen(request))return;phase=3;
  }
  if(phase==3){
   if(used>=sizeof header-1){retry(now,"HTTP HEADER TOO LARGE");return;}
   size_t left=sizeof header-1-used;if(left>128)left=128;
   int n=recv(fd,header+used,left,0);
   if(n<0){if(errno!=EAGAIN&&errno!=EWOULDBLOCK)retry(now,"RECEIVE FAILED");return;}
   if(!n){retry(now,"TRUNCATED HTTP");return;}
   used+=size_t(n);header[used]=0;
   if(!strstr(header,"\r\n\r\n"))return;
   if(used<13||(strncmp(header,"HTTP/1.0 ",9)&&strncmp(header,"HTTP/1.1 ",9))||
      header[9]<'0'||header[9]>'9'||header[10]<'0'||header[10]>'9'||header[11]<'0'||header[11]>'9'||header[12]!=' '){retry(now,"INVALID HTTP");return;}
   complete(now,(header[9]-'0')*100+(header[10]-'0')*10+header[11]-'0');
  }
 }
};
}
