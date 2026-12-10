#pragma once
#include <WiFi.h>
#include <Preferences.h>
#include <esp_system.h>
#include "LinkPolicy.h"
#include <esp_wifi.h>
#include <esp_random.h>
#include <lwip/sockets.h>
#include <fcntl.h>
#include <unistd.h>
#include <lwip/inet.h>
#include <errno.h>
#include "C5Frame.h"
#include "C5Peer.h"
namespace Net {
static char ssid[33]{},pass[65]{};
static uint8_t input=0;static size_t len=0;
static bool station=false,joining=false,wasConnected=false;
static bool enabled=false,pending=false,savedOK=false,saveError=false,bootHold=false,startupPending=false;
const char* profileState(){return !savedOK?"NONE":saveError?"RAM ONLY / SAVE FAILED":"SAVED IN NVS";}
static NH::Profile saved,trial;
static NH::Backoff retry;
static uint32_t started=0,associatedAt=0,readyAt=0;static bool associated=false,resave=false,bridgeSettling=false;
constexpr uint32_t START_SETTLE=500,ASSOC_SETTLE=2000,C5_SETTLE=3000;
bool bridgeReady(uint32_t now){return station&&wasConnected&&(!bridgeSettling||NH::due(now,readyAt))&&WiFi.status()==WL_CONNECTED;}
static const char* status="OFF / W CONFIGURE";
void wipe(char* p,size_t n){volatile char* q=p;while(n--)*q++=0;}
void erase(){wipe(ssid,sizeof ssid);wipe(pass,sizeof pass);input=0;len=0;}
void clearProfile(NH::Profile& p){wipe(p.ssid,sizeof p.ssid);wipe(p.pass,sizeof p.pass);}
bool store(const NH::Profile& profile){Preferences pref;if(!pref.begin("nh-link",false))return false;bool ok=pref.putBytes("profile",&profile,sizeof profile)==sizeof profile;pref.end();return ok;}
void load(uint32_t now){Preferences pref;if(pref.begin("nh-link",true)){savedOK=pref.getBytesLength("profile")==sizeof saved&&pref.getBytes("profile",&saved,sizeof saved)==sizeof saved&&saved.valid();pref.end();}if(!savedOK)clearProfile(saved);bootHold=esp_reset_reason()==ESP_RST_BROWNOUT;enabled=savedOK&&!bootHold;startupPending=enabled;retry.reset(now+20000);associated=resave=bridgeSettling=false;readyAt=0;status=bootHold?"BROWNOUT HOLD / R RESUME":savedOK?"SAVED / AUTO START 20S":"OFF / W CONFIGURE";dirty=true;}

void bootAuto(bool on){if(!on&&!bootHold){enabled=startupPending=false;if(savedOK)status="SAVED / AUTO WIFI OFF";dirty=true;}}
void requestSavedNow(uint32_t now){if(startupPending&&enabled&&savedOK&&!bootHold&&!station&&!joining&&!pending&&!input){startupPending=false;retry.reset(now+START_SETTLE);status="RESUMING SAVED WIFI";dirty=true;}}
}
namespace C5 {
static int fd=-1;static uint8_t phase=0;static uint32_t started=0,elapsed=0;
static char request[96]{},last[32]="NONE";static size_t sent=0;static NH::C5Frame frame;
static const char* status="NO REQUEST";
static NH::C5Frame heartbeatFrame;
static bool automatic=false,heartbeatVerified=false,heartbeatSeen=false;
static uint32_t heartbeatAt=0,heartbeatMs=0,beatNext=0;
static unsigned beatFailures=0;
static bool linkWasUp=false;
static uint32_t wireStarted=0;
static NH::C5Peer peer;static bool identityProbe=false;static uint32_t peerNext=0;
const char* health(){if(!Net::station||!Net::wasConnected||WiFi.status()!=WL_CONNECTED)return "LOCAL LINK REQUIRED";if(!Net::bridgeReady(millis()))return "LOCAL LINK SETTLING";if(!heartbeatSeen)return "AWAITING PING";if(!heartbeatVerified)return "RETRYING";return millis()-heartbeatAt<=90000?"ONLINE":"STALE";}
NH::C5Frame& activeFrame(){return automatic?heartbeatFrame:frame;}
void finish(const char* s){if(fd>=0){close(fd);fd=-1;}phase=0;uint32_t now=millis();if(automatic&&identityProbe){peer.observe(heartbeatFrame.text,now,heartbeatFrame.done&&!heartbeatFrame.error&&!heartbeatFrame.truncated);peerNext=now+300000u;identityProbe=automatic=false;}else if(automatic){heartbeatSeen=true;heartbeatVerified=heartbeatFrame.done&&!heartbeatFrame.error; if(heartbeatVerified){heartbeatAt=now;heartbeatMs=now-wireStarted;beatFailures=0;}else if(beatFailures<6)++beatFailures;uint32_t delayMs=heartbeatVerified?30000u:(5000u<<(beatFailures?beatFailures-1:0));if(delayMs>60000)delayMs=60000;beatNext=now+delayMs+(esp_random()%3000);automatic=false;}else{elapsed=now-started;status=s;if(!strcmp(last,"VERSION")){peer.observe(frame.text,now,frame.done&&!frame.error&&!frame.truncated);peerNext=now+300000u;}if(!strcmp(last,"PING")&&frame.done&&!frame.error){heartbeatSeen=heartbeatVerified=true;heartbeatAt=now;heartbeatMs=now-wireStarted;beatFailures=0;beatNext=now+30000;}}dirty=true;}
void yieldHeartbeat(){if(!automatic)return;if(fd>=0){close(fd);fd=-1;}phase=0;if(identityProbe){peerNext=millis()+30000u;identityProbe=false;}automatic=false;beatNext=millis()+3000;dirty=true;}
void cancel(){if(phase&&!automatic)finish("CANCELLED / NOT VERIFIED");}
void linkDown(){if(phase)finish("WIFI LOST / NOT VERIFIED");heartbeatVerified=false;heartbeatSeen=false;linkWasUp=false;peer.invalidate();identityProbe=false;dirty=true;}
bool start(const char* cmd,bool autoPing=false){if(!NH::allowedC5(cmd)||phase)return false;if(!Net::station||!Net::wasConnected||WiFi.status()!=WL_CONNECTED){if(!autoPing){status="WIFI NOT CONNECTED";dirty=true;}return false;}
 if(!Net::bridgeReady(millis())){if(!autoPing){status="LOCAL LINK SETTLING";dirty=true;}return false;}
 automatic=autoPing;identityProbe=autoPing&&!strcmp(cmd,"VERSION");wireStarted=millis();if(!automatic){started=wireStarted;elapsed=0;snprintf(last,sizeof last,"%s",cmd);}char id[9];snprintf(id,sizeof id,"%08lx",(unsigned long)esp_random());activeFrame().reset(id,!strcmp(cmd,"PING"));snprintf(request,sizeof request,"@C5 %s %s\n",id,cmd);sent=0;
 fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(fd<0){finish("SOCKET FAILED");return false;}int flags=fcntl(fd,F_GETFL,0);if(fd>=FD_SETSIZE||flags<0||fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0){finish("NONBLOCK FAILED");return false;}
 sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(2323);inet_pton(AF_INET,"10.0.0.92",&addr.sin_addr);int rc=connect(fd,(sockaddr*)&addr,sizeof addr);if(rc<0&&errno!=EINPROGRESS&&errno!=EWOULDBLOCK){finish("CONNECT FAILED");return false;}phase=rc==0?2:1;if(!automatic)status="BUSY / CONNECTING";dirty=true;return true;}

void tick(uint32_t now){bool up=Net::station&&Net::wasConnected&&WiFi.status()==WL_CONNECTED;if(!up){if(linkWasUp||phase)linkDown();return;}if(!linkWasUp){linkWasUp=true;beatNext=now;peerNext=now;beatFailures=0;heartbeatSeen=false;}if(!phase){if(!Net::bridgeReady(now))return;if(NH::due(now,beatNext))start("PING",true);else if(heartbeatVerified&&uint32_t(now-heartbeatAt)<=90000u&&NH::due(now,peerNext))start("VERSION",true);return;}if(now-wireStarted>=(automatic?6000u:45000u)||(phase==1&&now-wireStarted>=2000)){finish("TIMEOUT / NOT VERIFIED");return;}
 if(phase==1){fd_set w;FD_ZERO(&w);FD_SET(fd,&w);timeval tv{};int ready=select(fd+1,nullptr,&w,nullptr,&tv);if(ready<0){finish("SELECT FAILED");return;}if(!ready)return;int e=0;socklen_t l=sizeof e;if(getsockopt(fd,SOL_SOCKET,SO_ERROR,&e,&l)<0||e){finish("CONNECT FAILED");return;}phase=2;}
 if(phase==2){int n=send(fd,request+sent,strlen(request)-sent,0);if(n<0){if(errno!=EAGAIN&&errno!=EWOULDBLOCK)finish("SEND FAILED");return;}sent+=n;if(sent<strlen(request))return;phase=3;if(!automatic)status="BUSY / WAITING FRAME";dirty=true;}
 if(phase==3){unsigned char b[512];int n=recv(fd,b,sizeof b,0);if(n<0){if(errno!=EAGAIN&&errno!=EWOULDBLOCK)finish("RECEIVE FAILED");return;}if(!n){finish("INCOMPLETE FRAME");return;}auto& f=activeFrame();for(int i=0;i<n;++i)f.push(b[i]);if(f.error)finish("INVALID FRAME / NOT VERIFIED");else if(f.done)finish(f.truncated?"FRAME COMPLETE / TRUNCATED":"FRAME COMPLETE");}
}
}
namespace Net {
// All connection and retry operations run in the foreground loop. No added task.
bool stop(){enabled=startupPending=false;C5::linkDown();if(station){WiFi.disconnect(false,false);if(!WiFi.mode(WIFI_OFF)){status="WIFI SHUTDOWN FAILED";dirty=true;return false;}}station=joining=wasConnected=pending=associated=resave=bridgeSettling=false;erase();clearProfile(trial);status=savedOK?"PAUSED / R RESUME":"OFF / W CONFIGURE";dirty=true;return true;}
void beginInput(){if(joining||pending){status="JOIN IN PROGRESS";dirty=true;return;}if(bootHold){status="BROWNOUT HOLD / R RESUME";dirty=true;return;}erase();input=1;const char* name=savedOK?saved.ssid:"Dave1";snprintf(ssid,sizeof ssid,"%s",name);len=strlen(ssid);status="ENTER SSID";dirty=true;}
void resume(bool physical=false){if(bootHold&&!physical){status="BROWNOUT HOLD / R RESUME";dirty=true;return;}if(physical)bootHold=false;if(joining||pending||input)return;startupPending=false;if(!savedOK){status="NO PROFILE / W CONFIGURE";dirty=true;return;}if(station&&wasConnected&&WiFi.status()==WL_CONNECTED&&!pending){enabled=true;status=saveError?"CONNECTED / SAVE FAILED":"CONNECTED / SAVED";dirty=true;return;}enabled=true;pending=false;clearProfile(trial);joining=false;wasConnected=associated=false;retry.reset(millis()+START_SETTLE);status="RESUMING SAVED WIFI";dirty=true;}
void forget(){if(savedOK){Preferences pref;if(!pref.begin("nh-link",false)){status="FORGET FAILED";dirty=true;return;}bool ok=!pref.isKey("profile")||pref.remove("profile");pref.end();if(!ok){status="FORGET FAILED";dirty=true;return;}}savedOK=false;clearProfile(saved);stop();status="PROFILE FORGOTTEN";dirty=true;}
void attempt(uint32_t now){if(bootHold||input)return;startupPending=false;associated=false;const auto& profile=pending?trial:saved;if(!profile.valid())return;C5::linkDown();WiFi.persistent(false);WiFi.setAutoReconnect(false);if(!station){if(!WiFi.mode(WIFI_STA)||esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK){WiFi.mode(WIFI_OFF);retry.failed(now);status="WIFI INIT FAILED / RETRY";dirty=true;return;}station=true;retry.next=now+START_SETTLE;status="RADIO READY / SETTLING";dirty=true;return;}else if(WiFi.status()==WL_CONNECTED){if(!WiFi.disconnect(false,false,1000)){retry.failed(now);joining=false;wasConnected=false;status="DISCONNECT FAILED / RETRY";dirty=true;return;}wasConnected=false;retry.next=now+START_SETTLE;status="REASSOCIATE / SETTLING";dirty=true;return;}
 joining=true;wasConnected=false;started=now;WiFi.begin(profile.ssid,profile.pass);status="CONNECTING / 20S LIMIT";dirty=true;}
void join(){if(bootHold||joining||pending){erase();status=bootHold?"BROWNOUT HOLD / R RESUME":"JOIN IN PROGRESS";dirty=true;return;}NH::Profile proposed;memcpy(proposed.ssid,ssid,sizeof ssid);memcpy(proposed.pass,pass,sizeof pass);erase();if(!proposed.valid()){clearProfile(proposed);status="INVALID PROFILE";dirty=true;return;}if(savedOK&&NH::sameProfile(saved,proposed)&&station&&wasConnected&&WiFi.status()==WL_CONNECTED&&!pending){if(saveError)resave=true;clearProfile(proposed);enabled=true;status=saveError?"CONNECTED / SAVE FAILED":"CONNECTED / SAVED";dirty=true;return;}trial=proposed;clearProfile(proposed);pending=true;enabled=true;startupPending=false;associated=false;retry.reset(millis()+START_SETTLE);status="JOIN QUEUED / POWER GATE";dirty=true;}
void tick(uint32_t now,bool permit=true){if(!enabled||bootHold)return;bool connected=station&&WiFi.status()==WL_CONNECTED;if(bridgeSettling&&NH::due(now,readyAt))bridgeSettling=false;if(!permit){if(joining)associated=false;return;}if(joining){const auto& profile=pending?trial:saved;if(connected&&WiFi.SSID()==profile.ssid){if(!associated){associated=true;associatedAt=now;status="ASSOCIATED / SETTLING";dirty=true;}if(now-associatedAt>=ASSOC_SETTLE){joining=false;wasConnected=true;associated=false;bridgeSettling=true;readyAt=now+C5_SETTLE;retry.reset(now);if(pending){saveError=!store(trial);saved=trial;savedOK=true;clearProfile(trial);pending=false;}status=saveError?"CONNECTED / SAVE FAILED":"CONNECTED / SAVED";dirty=true;return;}}else associated=false;}
 if(joining){if(now-started<20000)return;WiFi.disconnect(false,false);joining=false;wasConnected=false;if(pending){clearProfile(trial);pending=false;if(!savedOK){stop();status="JOIN FAILED / W CONFIGURE";return;}}retry.failed(now);status="JOIN TIMEOUT / RETRY";dirty=true;return;}
 if(connected&&wasConnected&&!pending){if(resave){resave=false;saveError=!store(saved);status=saveError?"CONNECTED / SAVE FAILED":"CONNECTED / SAVED";dirty=true;}return;}
 if(wasConnected&&!pending){wasConnected=false;bridgeSettling=false;C5::linkDown();retry.reset(now+5000);status="LINK LOST / RETRY";dirty=true;return;}if(!input&&retry.ready(now))attempt(now);}
void key(const Keyboard_Class::KeysState& k){if(!input)return;char* b=input==1?ssid:pass;size_t cap=input==1?32:64;if(k.del){if(len)b[--len]=0;else{erase();status=station&&WiFi.status()==WL_CONNECTED?"CONNECTED":"INPUT CANCELLED";}dirty=true;return;}if(k.enter){if(input==1){if(!len)return;input=2;len=0;status="ENTER PASSWORD";}else {bool ok=len==0||(len>=8&&len<=63);if(len==64){ok=true;for(size_t i=0;i<len;++i)if(!isxdigit((unsigned char)pass[i]))ok=false;}if(ok)join();else status="USE 8-63 CHARS OR 64 HEX";}dirty=true;return;}for(char c:k.word)if(c>=32&&c<=126&&len<cap){b[len++]=c;b[len]=0;}dirty=true;}
}
