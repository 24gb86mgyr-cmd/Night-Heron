#include "AdvUplinkPort.h"
#include "TargetStore.h"
#include "WkybdMirror.h"
#include "EventQueue.h"
#if __has_include("UplinkLocal.h")
#include "UplinkLocal.h"
#include "AdvTlsPsk.h"
#include <Arduino.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>
#include <fcntl.h>
#include <errno.h>
#include <mutex>
#include <Preferences.h>
namespace NHAdvPort {
namespace {
using namespace NHAdv;
static_assert(sizeof NH_UPLINK_PSK==32,"A1 requires a 256-bit private pair key");
constexpr char identity[]="nh-adv-a1";
std::mutex mx;
Status st;
NHWkybd::EventQueue queue;
NHWkybd::Mirror mirror;
bool stopping=false,running=false,confirmed=false;
uint32_t peerIp=0;
constexpr const char* NvsSpace="nh-uplink";constexpr const char* NvsKey="target";
SessionHistory history;
void rememberTarget(uint32_t ip){
 NHWkybd::Target t{};t.valid=1;t.ip[0]=uint8_t(ip);t.ip[1]=uint8_t(ip>>8);t.ip[2]=uint8_t(ip>>16);t.ip[3]=uint8_t(ip>>24);
 if(!t.usable())return;
 Preferences p;if(!p.begin(NvsSpace,false))return;
 NHWkybd::Target old{};
 if(p.getBytesLength(NvsKey)!=sizeof old || p.getBytes(NvsKey,&old,sizeof old)!=sizeof old || !old.same(t)){
  // Best effort. A later authenticated session retries if storage failed.
  (void)p.putBytes(NvsKey,&t,sizeof t);
 }
 p.end();
}
void resetLocked(){queue.clear();}
bool live(){std::lock_guard<std::mutex> lock(mx);return running&&!stopping;}
void publish(Phase p){std::lock_guard<std::mutex> lock(mx);if(!stopping)st.phase=p;}
void finish(){std::lock_guard<std::mutex> lock(mx);resetLocked();mirror.consent(false);confirmed=false;st.comparison=0;st.phase=stopping?Phase::Idle:Phase::Fault;running=false;stopping=false;}
bool pop(NHWkybd::Event& e){std::lock_guard<std::mutex> lock(mx);if(stopping||st.phase!=Phase::Active)return false;return queue.pop(e);}
class Tcp final : public Socket {
 int fd=-1;
 static bool retry(){return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
public:
 ~Tcp() override{close();}
 bool live()const override{return fd>=0&&NHAdvPort::live();}
 bool open(uint32_t ip){
  fd=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(fd<0)return false;
  const int flags=fcntl(fd,F_GETFL,0);if(flags<0||fcntl(fd,F_SETFL,flags|O_NONBLOCK))return false;
  sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(7443);addr.sin_addr.s_addr=ip;
  const int rc=::connect(fd,reinterpret_cast<sockaddr*>(&addr),sizeof addr);
  if(!rc)return live();
  if(errno!=EINPROGRESS&&errno!=EWOULDBLOCK)return false;
  const uint32_t begin=millis();
  while(live()&&uint32_t(millis()-begin)<2500){
   fd_set writeSet;FD_ZERO(&writeSet);FD_SET(fd,&writeSet);
   timeval timeout{};timeout.tv_usec=20000;
   const int n=select(fd+1,nullptr,&writeSet,nullptr,&timeout);
   if(n<0){if(errno==EINTR)continue;return false;}
   if(!n){vTaskDelay(1);continue;}
   int err=0;socklen_t len=sizeof err;
   return getsockopt(fd,SOL_SOCKET,SO_ERROR,&err,&len)==0&&!err&&live();
  }
  return false;
 }
 int send(const unsigned char* b,size_t n)override {
  if(!live())return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
  const int r=::send(fd,b,n,0);
  return r<0?(retry()?MBEDTLS_ERR_SSL_WANT_WRITE:MBEDTLS_ERR_SSL_INTERNAL_ERROR):r;
 }
 int recv(unsigned char* b,size_t n)override {
  if(!live())return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
  const int r=::recv(fd,b,n,0);
  return r<0?(retry()?MBEDTLS_ERR_SSL_WANT_READ:MBEDTLS_ERR_SSL_INTERNAL_ERROR):r;
 }
 void close()override{if(fd>=0){::shutdown(fd,SHUT_RDWR);::close(fd);fd=-1;}}
};
class Ui final : public Consent {
public:
 void show(uint32_t code)override{std::lock_guard<std::mutex> lock(mx);if(!stopping){st.comparison=code;st.phase=Phase::Compare;confirmed=false;}}
 bool approved()override{std::lock_guard<std::mutex> lock(mx);return confirmed&&!stopping;}
 bool rejected()override{return !live();}
 void clear()override{std::lock_guard<std::mutex> lock(mx);confirmed=false;st.comparison=0;}
};
void run(){
 bool attemptedSave=false;
 Tcp tcp;
 if(!tcp.open(peerIp))return;
 TlsPsk tls(tcp);
 if(!tls.connect(NH_UPLINK_PSK,sizeof NH_UPLINK_PSK,reinterpret_cast<const unsigned char*>(identity),sizeof identity-1))return;
 Ui ui;NHAdv::Client client(tls,ui,&history);client.start(millis());publish(Phase::Offer);
 while(live()){
  client.poll(millis(),!live());
  switch(client.state()){
   case State::Fault:case State::Offline:return;
   case State::WaitingOffer:publish(Phase::Offer);break;
   case State::PendingConsent:break;
   case State::WaitingReady:publish(Phase::ReadyWait);break;
   case State::Active:{
    {
     std::lock_guard<std::mutex> lock(mx);
     if(stopping)return;
     st.phase=Phase::Active;
    }
    // The worker owns peerIp until finish(). Keep NVS outside the input lock.
    if(!attemptedSave){attemptedSave=true;rememberTarget(peerIp);}
    NHLink::Display row{};
    while(client.takeDisplay(row)){
     std::lock_guard<std::mutex> lock(mx);
     if(!mirror.receive(row)) continue;
    }
    NHWkybd::Event e{};
    if(pop(e)){
     if(e.isNav){if(!client.nav(e.nav))return;}
     else if(!client.key(e.kind,e.text))return;
    }
    break;
   }
  }
  vTaskDelay(pdMS_TO_TICKS(10)?pdMS_TO_TICKS(10):1);
 }
 // Cancellation deliberately closes the connection, with no uncertain retries.
}
void worker(void*){run();finish();vTaskDelete(nullptr);}
}
bool configured(){return true;}
Status status(){std::lock_guard<std::mutex> lock(mx);return st;}
bool start(const char* ip){
 NHWkybd::Target target{};
 if(!NHWkybd::parseIPv4(ip,target)||WiFi.status()!=WL_CONNECTED)return false;
 uint32_t addr=0;if(inet_pton(AF_INET,ip,&addr)!=1||!addr||addr==UINT32_MAX)return false;
 {
  std::lock_guard<std::mutex> lock(mx);if(running)return false;
  resetLocked();peerIp=addr;st={Phase::Connecting,0};running=true;stopping=confirmed=false;
 }
 if(xTaskCreate(worker,"nhAdvA1",12288,nullptr,1,nullptr)!=pdPASS){finish();return false;}
 return true;
}
bool approve(){std::lock_guard<std::mutex> lock(mx);if(stopping||st.phase!=Phase::Compare)return false;confirmed=true;st.phase=Phase::ReadyWait;return true;}
bool key(NHLink::Kind kind,uint8_t text){
 std::lock_guard<std::mutex> lock(mx);
 if(stopping||st.phase!=Phase::Active)return false;
 if(!queue.pushKey(kind,text)){
  resetLocked();stopping=true;st.phase=Phase::Fault;return false;
 }return true;
}
bool nav(NHLink::NavAction action){
 std::lock_guard<std::mutex> lock(mx);
 if(stopping||st.phase!=Phase::Active||!NHLink::navValid(action))return false;
 if(!queue.pushNav(action)){
  resetLocked();stopping=true;st.phase=Phase::Fault;return false;
 }return true;
}
uint32_t mirrorRevision(){std::lock_guard<std::mutex> lock(mx);return mirror.revision();}
bool mirrorRow(unsigned index,char* out,size_t cap){
 std::lock_guard<std::mutex> lock(mx);
 if(!out)return false;
 const auto& r=mirror.row(index);
 if(cap<size_t(r.length)+1)return false;
 if(r.length)memcpy(out,r.text,r.length);
 out[r.length]=0;return true;
}
void mirrorConsent(bool on){
 std::lock_guard<std::mutex> lock(mx);
 mirror.consent(on);
}
bool remembered(char* out,size_t cap){
 Preferences p;if(!p.begin(NvsSpace,true))return false;
 NHWkybd::Target t{};bool ok=false;
 if(p.getBytesLength(NvsKey)==sizeof t&&p.getBytes(NvsKey,&t,sizeof t)==sizeof t)
  ok=NHWkybd::formatIPv4(t,out,cap);
 p.end();return ok;
}
void cancel(){std::lock_guard<std::mutex> lock(mx);resetLocked();confirmed=false;if(running){stopping=true;st.phase=Phase::Closing;}else st=Status{};}
}
#else
namespace NHAdvPort {
bool configured(){return false;}
Status status(){return Status{};}
bool start(const char*){return false;}
bool approve(){return false;}
bool key(NHLink::Kind,uint8_t){return false;}
bool nav(NHLink::NavAction){return false;}
uint32_t mirrorRevision(){return 0;}
bool mirrorRow(unsigned,char*,size_t){return false;}
void mirrorConsent(bool){}
bool remembered(char*,size_t){return false;}
void cancel(){}
}
#endif
