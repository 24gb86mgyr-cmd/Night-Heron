#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
static bool dirty=false;
static uint32_t clockMs=0;
uint32_t millis(){return clockMs;}
#include "../src/NHNetwork.h"
static void tick(uint32_t t){clockMs=t;Net::tick(t);}
static void enter(const char* name,const char* pw){strcpy(Net::ssid,name);strcpy(Net::pass,pw);Net::join();}
int main(){
 NH::Profile p;assert(!p.valid());strcpy(p.ssid,"home");strcpy(p.pass,"password");assert(p.valid());memset(p.pass,'A',64);p.pass[64]=0;assert(p.valid());p.pass[3]='Z';assert(!p.valid());memset(p.pass,'a',65);assert(!p.valid());
 NH::Backoff b;b.reset(0xfffffff0u);b.failed(0xfffffff0u);assert(!b.ready(100));assert(b.ready(5000));for(int i=0;i<10;++i)b.failed(100);assert(b.next==60100);
 Net::load(0);assert(!Net::enabled);enter("Home","password");assert(WiFi.starts==1&&nvs.empty());WiFi.st=WL_CONNECTED;tick(1100);assert(Net::savedOK&&Net::wasConnected&&nvs.size()==sizeof(NH::Profile));assert(!strcmp(Net::saved.ssid,"Home"));
 Net::beginInput();assert(WiFi.st==WL_CONNECTED);enter("Home","password");assert(WiFi.starts==1); // no link disruption for same saved profile
 WiFi.st=WL_DISCONNECTED;tick(2000);assert(!Net::wasConnected&&Net::enabled);tick(6999);assert(WiFi.starts==1);tick(7000);assert(WiFi.starts==2&&WiFi.stops==0);WiFi.st=WL_CONNECTED;tick(8100);assert(Net::wasConnected);
 enter("Bad","badpassword");assert(WiFi.starts==3);tick(28100);assert(!Net::pending&&Net::savedOK);tick(33100);assert(WiFi.selected=="Home");WiFi.st=WL_CONNECTED;tick(34200);assert(Net::wasConnected);
 // Heartbeat completion preserves manual result, records fresh verification.
 strcpy(C5::last,"MEMORY");strcpy(C5::frame.text,"old result");C5::frame.done=true;C5::automatic=true;C5::heartbeatFrame.done=true;C5::wireStarted=clockMs-200;C5::finish("FRAME COMPLETE");assert(!strcmp(C5::last,"MEMORY")&&!strcmp(C5::frame.text,"old result"));assert(!strcmp(C5::health(),"ONLINE")&&C5::heartbeatMs==200);C5::automatic=true;C5::heartbeatFrame.done=false;C5::finish("TIMEOUT");assert(!strcmp(C5::health(),"RETRYING"));
 C5::automatic=true;C5::identityProbe=true;C5::heartbeatFrame.done=true;strcpy(C5::heartbeatFrame.text,"ESP32-C5 BRIDGE VERSION: v6.7-bridge-safe-candidate\n");C5::finish("FRAME COMPLETE");assert(C5::peer.fresh(clockMs)&&!strcmp(C5::last,"MEMORY")&&!strcmp(C5::frame.text,"old result"));C5::linkDown();assert(!C5::peer.fresh(clockMs));
 // Failure reasons survive finish(): what the C5 actually said, or the socket error.
 auto feedFrame=[](NH::C5Frame& f,const char* t){for(;*t;++t)f.push((unsigned char)*t);};
 C5::automatic=false;C5::frame.reset("0badc0de",false);feedFrame(C5::frame,"ERR server busy; retry\n");C5::finish("INCOMPLETE FRAME");assert(!strcmp(C5::why,"SAID: ERR server busy; retry"));
 C5::automatic=false;C5::frame.reset("0badc0de",false);C5::finish("INCOMPLETE FRAME");assert(!strcmp(C5::why,"C5 SENT 0 BYTES, NO BEGIN"));
 C5::automatic=false;C5::frame.reset("0badc0de",false);feedFrame(C5::frame,"@C5 BEGIN 0badc0de\nPART\n");C5::finish("INCOMPLETE FRAME");assert(!strncmp(C5::why,"BEGIN, NO END (",15));
 errno=ECONNRESET;C5::automatic=false;C5::frame.reset("0badc0de",false);C5::finish("RECEIVE FAILED");assert(!strncmp(C5::why,"RECV RESET E",12));assert(strlen(C5::why)<sizeof C5::why);
 errno=EPIPE;C5::automatic=false;C5::frame.reset("0badc0de",false);C5::finish("SEND FAILED");assert(!strncmp(C5::why,"SEND PIPE E",11));
 C5::automatic=false;C5::frame.reset("0badc0de",false);C5::finish("CANCELLED / NOT VERIFIED");assert(!C5::why[0]);
 C5::why[0]=0;C5::automatic=true;C5::heartbeatFrame.reset("0badc0de",true);feedFrame(C5::heartbeatFrame,"ERR server busy; retry\n");C5::finish("INCOMPLETE FRAME");assert(!strcmp(C5::beatWhy,"SAID: ERR server busy; retry")&&!C5::why[0]);
 C5::automatic=true;C5::heartbeatFrame.reset("0badc0de",true);C5::heartbeatFrame.done=true;C5::finish("FRAME COMPLETE");assert(!C5::beatWhy[0]);
 Net::stop();assert(!Net::enabled&&Net::savedOK&&!nvs.empty());Net::resume();tick(35000);assert(WiFi.selected=="Home");Net::stop();
 resetReason=ESP_RST_BROWNOUT;Net::load(36000);assert(!Net::enabled&&Net::bootHold);tick(100000);assert(!Net::station);Net::resume();tick(100000);assert(Net::station);Net::stop();resetReason=1;Net::load(110000);tick(116499);assert(!Net::station);tick(116500);assert(Net::station);Net::forget();assert(nvs.empty()&&!Net::enabled&&!Net::savedOK);
 nvsOK=false;enter("Home","password");WiFi.st=WL_CONNECTED;tick(131100);assert(Net::savedOK&&Net::saveError&&nvs.empty());assert(!strcmp(Net::profileState(),"RAM ONLY / SAVE FAILED"));nvsOK=true;enter("Home","password");assert(!Net::saveError&&!nvs.empty());Net::forget();assert(nvs.empty());
 // Boot shortcut is one-shot and never overrides the saved-auto preference or hold.
NH::Profile home;strcpy(home.ssid,"Home");strcpy(home.pass,"password");assert(Net::store(home));Net::load(140000);Net::bootAuto(false);Net::requestSavedNow(140001);assert(!Net::enabled&&!Net::startupPending&&!strcmp(Net::status,"SAVED / AUTO WIFI OFF"));
Net::load(140000);Net::requestSavedNow(140001);assert(Net::enabled&&!Net::startupPending&&Net::retry.ready(140001));tick(140001);assert(Net::joining&&WiFi.selected=="Home");Net::stop();assert(!strcmp(C5::health(),"LOCAL LINK REQUIRED"));
resetReason=ESP_RST_BROWNOUT;Net::load(150000);Net::requestSavedNow(150001);assert(Net::bootHold&&!Net::enabled&&!Net::startupPending);resetReason=1;Net::forget();
puts("PASS profile, reconnect, boot shortcut, boot Wi-Fi preference, backoff, brownout hold, heartbeat isolation, pause and forget");
}
