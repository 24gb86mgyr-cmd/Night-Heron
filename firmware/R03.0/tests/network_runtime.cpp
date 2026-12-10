#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
static bool dirty=false;
static uint32_t clockMs=0;
uint32_t millis(){return clockMs;}
#include "../src/NHNetwork.h"
static void tick(uint32_t t,bool permit=true){clockMs=t;Net::tick(t,permit);}
static void enter(const char* name,const char* pw){strcpy(Net::ssid,name);strcpy(Net::pass,pw);Net::join();}
int main(){
 NH::Profile p;assert(!p.valid());strcpy(p.ssid,"home");strcpy(p.pass,"password");assert(p.valid());memset(p.pass,'A',64);p.pass[64]=0;assert(p.valid());p.pass[3]='Z';assert(!p.valid());memset(p.pass,'a',65);assert(!p.valid());
 NH::Backoff b;b.reset(0xfffffff0u);assert(b.ready(20));b.failed(0xfffffff0u);assert(!b.ready(100));assert(b.ready(5000));for(int i=0;i<10;++i)b.failed(100);assert(b.next==60100);
 Net::load(0);assert(!Net::enabled);enter("Home","password");
 assert(Net::pending&&!Net::station&&!WiFi.starts&&!Net::pass[0]&&nvs.empty());
 tick(500,false);assert(!Net::station&&!WiFi.starts);tick(1000);assert(Net::station&&!WiFi.starts);tick(1499);assert(!WiFi.starts);tick(1500);assert(WiFi.starts==1&&Net::joining);
 WiFi.st=WL_CONNECTED;tick(1600);tick(3000,false);assert(!Net::wasConnected&&nvs.empty());tick(3100);tick(5099);assert(!Net::wasConnected);tick(5100);assert(Net::savedOK&&Net::wasConnected&&nvs.size()==sizeof(NH::Profile));assert(!Net::bridgeReady(clockMs)&&!C5::start("PING"));tick(8099);assert(!Net::bridgeReady(clockMs));tick(8100);assert(Net::bridgeReady(clockMs));
 Net::beginInput();enter("Home","password");assert(WiFi.starts==1&&!Net::pending);
 WiFi.st=WL_DISCONNECTED;tick(9000);assert(!Net::wasConnected&&Net::enabled);tick(13999);assert(WiFi.starts==1);tick(14000);assert(WiFi.starts==2);WiFi.st=WL_CONNECTED;tick(14100);tick(16100);tick(19100);assert(Net::bridgeReady(clockMs));
 enter("Bad","badpassword");assert(WiFi.starts==2);tick(19600);assert(!Net::wasConnected&&WiFi.starts==2);tick(20100);assert(WiFi.starts==3);tick(40100);assert(!Net::pending&&Net::savedOK);tick(45100);assert(WiFi.selected=="Home");WiFi.st=WL_CONNECTED;tick(45200);tick(47200);tick(50200);assert(Net::bridgeReady(clockMs));
 strcpy(C5::last,"MEMORY");strcpy(C5::frame.text,"old result");C5::frame.done=true;C5::automatic=true;C5::heartbeatFrame.done=true;C5::wireStarted=clockMs-200;C5::finish("FRAME COMPLETE");assert(!strcmp(C5::last,"MEMORY")&&!strcmp(C5::frame.text,"old result"));assert(!strcmp(C5::health(),"ONLINE")&&C5::heartbeatMs==200);C5::automatic=true;C5::heartbeatFrame.done=false;C5::finish("TIMEOUT");assert(!strcmp(C5::health(),"RETRYING"));
 C5::automatic=true;C5::identityProbe=true;C5::heartbeatFrame.done=true;strcpy(C5::heartbeatFrame.text,"ESP32-C5 BRIDGE VERSION: v6.7-bridge-safe-candidate\n");C5::finish("FRAME COMPLETE");assert(C5::peer.fresh(clockMs)&&!strcmp(C5::last,"MEMORY")&&!strcmp(C5::frame.text,"old result"));C5::linkDown();assert(!C5::peer.fresh(clockMs));
 Net::stop();assert(!Net::enabled&&Net::savedOK&&!nvs.empty());
 resetReason=ESP_RST_BROWNOUT;Net::load(51000);assert(Net::bootHold&&!Net::enabled);Net::resume();Net::beginInput();enter("Home","password");tick(52000);assert(Net::bootHold&&!Net::station&&!Net::pending&&!Net::input);Net::resume(true);tick(52500);assert(Net::station&&!Net::bootHold);tick(53000);assert(Net::joining);Net::stop();
 resetReason=1;clockMs=60000;Net::load(clockMs);Net::bootAuto(false);Net::requestSavedNow(clockMs);assert(!Net::enabled&&!Net::startupPending);Net::load(clockMs);assert(Net::savedOK&&Net::enabled&&Net::startupPending);tick(79999);assert(!Net::station);tick(80000);assert(Net::station&&!Net::joining);tick(80500);assert(Net::joining&&WiFi.selected=="Home"&&WiFi.secret=="password");Net::stop();clockMs=60000;Net::load(clockMs);Net::requestSavedNow(clockMs);tick(60499);assert(!Net::station);tick(60500);assert(Net::station);Net::stop();Net::forget();assert(nvs.empty()&&!Net::savedOK);
 nvsOK=false;clockMs=70000;enter("Home","password");tick(70500);tick(71000);WiFi.st=WL_CONNECTED;tick(71100);tick(73100);assert(Net::savedOK&&Net::saveError&&nvs.empty());nvsOK=true;enter("Home","password");assert(Net::saveError&&nvs.empty());tick(73200,false);assert(nvs.empty());tick(73300);assert(!Net::saveError&&!nvs.empty());Net::forget();
 resetReason=ESP_RST_BROWNOUT;Net::load(80000);assert(Net::bootHold);Net::resume();assert(Net::bootHold);Net::resume(true);assert(!Net::bootHold&&!Net::enabled);Net::beginInput();assert(Net::input==1);Net::erase();
 puts("PASS deferred join, staged STA, power gating, stable association, C5 grace, retry, rollback profile, peer isolation, physical hold and deferred save");
}
