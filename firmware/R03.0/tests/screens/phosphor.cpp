// Runs the real main.cpp on a simulated Cardputer (board/) and checks what a unit test cannot:
//  1. every screen, card and key list is readable: 15 px capitals, strong contrast, nothing cut, clipped,
//     crowded, damaged or off the panel;
//  2. every key on every screen gets a visible answer;
//  3. idle, wake and the RADIO / TEXT draft follow the agreed rules, and only a deliberate Y transmits.
// Positions and names below are invented.
#include <Arduino.h>
uint32_t simNow=1000;
#include "PanelText.h"
#include <M5Cardputer.h>
SimCardputer M5Cardputer;
#include FIRMWARE
#include <functional>
#include <set>
using namespace Console;
static Panel& panel=M5Cardputer.Display;
static unsigned checks=0,failures=0;static std::string where;
static void seen(){for(const auto& r:panel.runs)if(r.left>0&&r.s.find_first_not_of(' ')!=std::string::npos)printf("      | %3d,%3d [%s]\n",r.x,r.y,r.s.c_str());}
#define CHECK(ok,...) do{++checks;if(!(ok)){if(++failures<=60){printf("FAIL %s (line %d): ",where.c_str(),__LINE__);printf(__VA_ARGS__);puts("");if(failures<=2)seen();}}}while(0)

// ---- hands ----
struct Key{const char* name;const char* word="";bool enter=false,del=false,fn=false;};
static const Key ENTER{"ENTER","",true},DEL{"DEL","",false,true},ESC{"ESC","`"},LEFTK{"LEFT",","},RIGHTK{"RIGHT","/"},UPK{"UP",";"},DOWNK{"DOWN","."};
static void run(unsigned frames,uint32_t ms=60){while(frames--){simNow+=ms;loop();}}
static void press(const Key& k){static int n=0;auto& b=M5Cardputer.Keyboard;b.state={};b.down.clear();n=(n+5)%50;for(const char* p=k.word;*p;++p)b.state.word.push_back(*p);b.state.enter=k.enter;b.state.del=k.del;b.state.fn=k.fn;b.down.push_back({n%14,n/14});run(1,20);}
static void release(){auto& b=M5Cardputer.Keyboard;b.state={};b.down.clear();run(1,20);}
static void tap(const Key& k){press(k);release();run(2);}
static void type(const char* s){for(;*s;++s){const char w[2]={*s,0};tap({"",w});}}
static bool shows(const char* s){for(const auto& r:panel.runs)if(r.left>0&&r.s.find(s)!=std::string::npos)return true;return false;}
static bool sending(){return BenchRadio::transmitting||BenchRadio::txLen||pendingField==FieldOp::LoRaTx;}

// ---- a quiet unit on the home screen ----
static void quiet(){
 ADVian::leave();AdvianLink::stage=AdvianLink::Off;
 BenchBle::scan=BLEDevice::getScan();
 toastOn=helpOpen=false;escPending=commandOverlay=dictionaryEdit=wexpStatus=choosingMode=keyTrace=false;consolePage=false;compatMode=1;keyboard=NH::KeyboardLine{};scrollback.clear();modeScroll.clear();
 DictUi::enter();DictUi::fromTerminal=false;userAliases={};
 greeted=false;
 deck.reset();nav.home();nav.selected=0;nav.idleMs=0;fieldCancel();field=NH::FieldPolicy{};radioNotice[0]=0;archive.last=NH::ArchiveState::Ram;systemPage=0;radioPage=NH::RadioPage::Receive;chargeGate=NH::ChargeGate{};
 Survey::visible=Survey::running=surveyDetails=remoteSurvey=remoteSurveyPending=false;Survey::count=0;Survey::selected=0;Survey::message="READY";Net::input=0;Net::len=0;Net::savedOK=Net::station=Net::wasConnected=Net::enabled=Net::joining=Net::pending=Net::bootHold=false;Net::status="OFF";WiFi.st=WL_DISCONNECTED;Web::consoleAP=Web::isolatedAP=false;
 Nfc::leave();Nfc::uid[0]=Nfc::type[0]=Nfc::ndefStatus[0]=0;Nfc::attempts=0;nfcGuard.clear();BenchBle::count=0;BenchBle::running=BenchBle::fault=BenchBle::full=false;BenchBle::status="IDLE";
 BenchRadio::fault=BenchRadio::listening=BenchRadio::transmitting=BenchRadio::attempted=BenchRadio::ready=false;BenchRadio::status="IDLE";BenchRadio::packets=BenchRadio::rxErrors=BenchRadio::txCount=0;BenchRadio::txGuard=NH::TxGuard{};BenchRadio::profile=NH::RadioProfile{};rawDraft=NH::RadioDraft{};BenchGps::active=false;BenchGps::hasLastFix=false;BenchGps::fix=BenchGps::lastFix=NH::GnssFix{};BenchGps::status="IDLE";waypoint=Waypoint{};
 settings=NH::UserSettings{};settings.idleSeconds=0;settingsDraft=settings;settingsRow=0;C5::phase=0;C5::heartbeatSeen=C5::heartbeatVerified=false;
 NHMesh::page=NHMesh::selected=NHMesh::count=NHMesh::first=NHMesh::inboxIndex=NHMesh::draftLen=NHMesh::simContacts=0;NHMesh::compose=NHMesh::simActive=NHMesh::lab=NHMesh::dm=false;NHMesh::notice="ENTER TO START RX";
 MeshUi::view=MeshUi::View::Status;MeshUi::actionsOpen=false;MeshUi::threadTab=false;MeshUi::model=NH::Mesh::Model{};MeshUi::lastJobs.clear();MeshUi::want[0]=MeshUi::wantSigned[0]=MeshUi::jobToken[0]=MeshUi::listCmd[0]=0;MeshUi::sel=0;
 nav.activity=simNow;invalidate();dirty=true;run(3);nav.activity=simNow;
}
static void shortcuts(){userAliases={};userAliases.set("G","GPS START");userAliases.set("RELAY","LORA CONFIG 910525 62.5 7 5 12");}
static void open(NH::Mode m){deck.reset();nav.selected=uint8_t(m);enterInstrument();}
static void radio(NH::RadioPage p){open(NH::Mode::Radio);radioPage=p;}
static void draft(unsigned n,bool review=true){static const char* t="On my way to the pier now, ETA ten minutes, bring a rope";rawDraft.edit(BenchRadio::txGuard);while(rawDraft.length)rawDraft.erase();while(rawDraft.length<n)rawDraft.append(t[rawDraft.length]);if(review)rawDraft.review(BenchRadio::txGuard);}
static void canSend(){BenchRadio::profile.parse("915000 500 9 7 12");}

// ---- every screen worth looking at ----
struct State{const char* name;std::function<void()> set;bool longNames=false;}; // longNames: a list may shorten a name that has its own detail view
static std::vector<State> states(){
 using M=NH::Mode;using P=NH::RadioPage;using V=MeshUi::View;
 auto online=[]{Net::savedOK=true;strcpy(Net::saved.ssid,"BENCH-NET-5G");Net::station=Net::wasConnected=true;WiFi.st=WL_CONNECTED;Net::status="CONNECTED / SAVED";C5::heartbeatSeen=C5::heartbeatVerified=true;C5::heartbeatAt=simNow;C5::heartbeatMs=14;};
 auto networks=[](unsigned n,unsigned sel){static const char* name[]={"BENCH-NET-5G","HarborCoffee-Guest-Upstairs-2ndFl","","LAB-IOT","ORBI-88","example-wifi"};open(M::Network);Survey::visible=true;Survey::message="6 NETWORKS";Survey::count=n;for(unsigned i=0;i<n;++i){auto& a=Survey::rows[i];snprintf(a.ssid,sizeof a.ssid,"%s",name[i]);a.rssi=-41-9*int(i);a.channel=i%2?11:149;a.remote=!(i%2);a.auth=i%3?NH::Auth::Wpa2:NH::Auth::Open;}Survey::selected=sel;};
 auto listening=[]{radio(P::Receive);BenchRadio::attempted=BenchRadio::ready=BenchRadio::expander=BenchRadio::listening=true;BenchRadio::startAt=simNow-6000;BenchRadio::status="RECEIVING";BenchRadio::liveRssi=-93;BenchRadio::signalSamples=5;};
 auto packet=[](const char* s){BenchRadio::packets=9999;BenchRadio::rxErrors=999;BenchRadio::rssi=-121;BenchRadio::snr=-17.5;strcpy(reinterpret_cast<char*>(BenchRadio::payload),s);BenchRadio::lastBytes=strlen(s);};
 auto fix=[]{radio(P::Position);BenchGps::active=true;BenchGps::started=simNow-7000;BenchGps::bytes=900;BenchGps::valid=40;auto& f=BenchGps::fix;f.valid=f.hasHdop=f.hasAlt=true;f.quality=1;f.satellites=5;f.lat=42.000001;f.lon=-171.000002;f.hdop=12.4;f.alt=1808.4;f.at=simNow+200;BenchGps::lastFix=f;BenchGps::hasLastFix=true;};
 auto zigbee=[]{openCard(NH::ZIGBEE_CARD);auto& m=MeshUi::model;m.capsSeen=true;m.okAt=m.capsAt=simNow;strcpy(m.proto,"zb");strcpy(m.profile,"zigbee");strcpy(m.fw,"8.0.0-mesh-zigbee");strcpy(m.boot,"1a2b3c4d");strcpy(m.gov,"READY");m.heap=61440;m.c5Key=true;strcpy(m.zbStack,"ready");};
 auto formed=[=]{zigbee();auto& m=MeshUi::model;strcpy(m.zbNet,"formed");m.zbCh=15;strcpy(m.zbPan,"0x1A2B");m.zbDevices=32;m.zbReports=9999;};
 auto thread=[]{openCard(NH::ZIGBEE_CARD);auto& m=MeshUi::model;m.capsSeen=true;m.okAt=m.capsAt=simNow;strcpy(m.proto,"th");strcpy(m.profile,"thread");strcpy(m.fw,"8.0.0-mesh-thread");strcpy(m.boot,"1a2b3c4d");strcpy(m.gov,"READY");strcpy(m.thStack,"ready");strcpy(m.thRole,"leader");m.thDataset=true;m.thCh=25;strcpy(m.thPan,"0xABCD");strcpy(m.thName,"NIGHTHERON-TH");m.thSeen=true;MeshUi::threadTab=true;};
 auto devices=[=](unsigned sel){zigbee();MeshUi::view=V::List;strcpy(MeshUi::listCmd,"MESH ZB DEVICES");auto& m=MeshUi::model;m.pages=2;for(const char* r:{"1A2B RTR ACTIVE  EP 1,2,242","3C4D ED  SLEEPY  EP 1","5E6F ED  ACTIVE  EP 1,11","7A8B RTR LOST    EP -","9C0D ED  ACTIVE  EP 1","AE1F RTR ACTIVE  EP 1,2,3,4,5,6"})m.addRow("zb.dev",r,"0x1A2B");MeshUi::sel=uint8_t(sel);};
 auto endpoints=[=](unsigned n){zigbee();MeshUi::view=V::Device;strcpy(MeshUi::device,"0x1A2B");auto& m=MeshUi::model;if(n)m.addRow("zb.ep","EP1 0104/0100 IN 0000,0003,0004,0005","1");if(n>1)m.addRow("zb.ep","EP242 A1E0/0061 IN 0021","242");m.addRow("zb.attr","0006/0000 = 1",nullptr);};
 auto mesh=[](unsigned page){openCard(NH::MESHCORE_CARD);NHMesh::page=page;};
 auto dictionary=[](uint8_t tab,unsigned sel,bool detail=false){openCard(NH::DICTIONARY_CARD);DictUi::tab=tab;DictUi::sel=sel;DictUi::detail=detail;};
 std::vector<State> s={
  {"rx-off",[=]{radio(P::Receive);}},{"rx-on",listening},{"rx-packet",[=]{listening();packet("HELLO FROM THE HARBOR RELAY, TEST 7. This one is long enough to need more than one card on the panel, as a relay text can.");}},{"rx-fault",[=]{radio(P::Receive);BenchRadio::fault=true;BenchRadio::status="ERR SX1262 INIT; CHECK CAP / REBOOT";}},
  {"gnss-off",[=]{radio(P::Position);}},{"gnss-acquiring",[=]{fix();BenchGps::fix=BenchGps::lastFix=NH::GnssFix{};BenchGps::hasLastFix=false;}},{"gnss-silent",[=]{fix();BenchGps::fix=NH::GnssFix{};BenchGps::hasLastFix=false;BenchGps::bytes=BenchGps::valid=0;}},{"gnss-live",[=]{fix();waypoint.valid=true;waypoint.lat=42.0002;waypoint.lon=-171.0002;}},{"gnss-stale",[=]{fix();BenchGps::active=false;BenchGps::status="GNSS TIMEOUT";BenchGps::fix=NH::GnssFix{};}},
  {"profile-bench-rx",[=]{radio(P::Profile);}},{"profile-bench-tx",[=]{canSend();radio(P::Profile);}},{"profile-longfast",[=]{BenchRadio::profile.parse("906875 250 11 5 2B");radio(P::Profile);radioProfileRow=2;}},{"profile-last-row",[=]{BenchRadio::profile.parse("906875 250 11 5 2B");radio(P::Profile);radioProfileRow=5;}},
  {"text-none",[=]{radio(P::Test);}},{"text-edit-0",[=]{radio(P::Test);draft(0,false);}},{"text-edit-22",[=]{radio(P::Test);draft(22,false);}},{"text-edit-23",[=]{radio(P::Test);draft(23,false);}},{"text-edit-24",[=]{radio(P::Test);draft(24,false);}},{"text-edit-46",[=]{radio(P::Test);draft(46,false);}},{"text-edit-47",[=]{radio(P::Test);draft(47,false);}},{"text-edit-56",[=]{radio(P::Test);draft(56,false);}},
  {"text-blocked",[=]{radio(P::Test);draft(56);}},{"text-ready",[=]{canSend();radio(P::Test);draft(56);}},{"text-armed",[=]{canSend();radio(P::Test);draft(56);BenchRadio::txGuard.arm(simNow-5000);}},{"text-armed-usb",[=]{canSend();radio(P::Test);BenchRadio::txGuard.arm(simNow-5000);}},{"text-pause",[=]{canSend();radio(P::Test);draft(56);BenchRadio::txGuard.sent=true;BenchRadio::txGuard.last=simNow-3000;}},{"text-sent",[=]{canSend();radio(P::Test);draft(12);BenchRadio::txCount=1;BenchRadio::status="TX COMPLETE (NO ACK)";}},{"text-fault",[=]{canSend();radio(P::Test);draft(12);BenchRadio::fault=true;}},{"text-other-session",[=]{canSend();radio(P::Test);draft(12);BenchBle::running=true;BenchBle::began=simNow;}},
  {"system-power",[=]{open(M::System);PowerStats::extraSeen=true;PowerStats::extraAt=simNow;PowerStats::mv=3921;PowerStats::batteryPercent=76;PowerStats::cpu[0]=100;PowerStats::cpu[1]=100;PowerStats::temp=41.2f;PowerStats::vbus=5012;}},{"system-detail",[=]{open(M::System);systemPage=1;}},{"system-health",[=]{open(M::System);systemPage=2;}},{"system-bus",[=]{open(M::System);systemPage=3;}},{"system-archive",[=]{open(M::System);systemPage=4;}},
  {"system-saved",[=]{open(M::System);systemPage=4;archive.last=NH::ArchiveState::Verified;strcpy(archive.lastPath,"/evidence/logs/ev1-1a2b3c4d-0000002a-0007.csv");}},{"system-no-card",[=]{open(M::System);systemPage=4;archive.last=NH::ArchiveState::NoCard;strcpy(archive.lastError,"NO SD CARD");}},
  {"network-new",[=]{open(M::Network);}},{"network-online",[=]{open(M::Network);online();}},{"network-held",[=]{open(M::Network);Net::savedOK=true;strcpy(Net::saved.ssid,"HarborCoffee-Guest-Upstairs-2ndF");Net::bootHold=true;Net::status="BROWNOUT HOLD / R RESUMES";},true},{"network-busy",[=]{open(M::Network);BenchBle::running=true;BenchBle::began=simNow;}},
  {"network-name",[=]{open(M::Network);Net::beginInput();}},{"network-name-32",[=]{open(M::Network);Net::beginInput();strcpy(Net::ssid,"HarborCoffee-Guest-Upstairs-2ndF");Net::len=32;}},{"network-password",[=]{open(M::Network);Net::beginInput();strcpy(Net::ssid,"LAB");Net::input=2;Net::len=0;}},
  {"survey-running",[=]{open(M::Network);Survey::visible=Survey::running=true;Survey::started=simNow;Survey::message="LISTENING ON 2.4 GHz";}},{"survey-none",[=]{open(M::Network);Survey::visible=true;Survey::message="NO NETWORKS HEARD";}},{"survey-list",[=]{networks(6,1);},true},{"survey-one",[=]{networks(1,0);}},{"survey-detail",[=]{networks(6,1);surveyDetails=true;}},{"survey-detail-5g",[=]{networks(6,0);surveyDetails=true;}},{"survey-detail-hidden",[=]{networks(6,2);surveyDetails=true;}},
  {"c5-scan",[=]{open(M::Network);remoteSurvey=remoteSurveyPending=true;C5::phase=1;C5::automatic=false;remoteSurveyAt=C5::started;}},{"c5-scan-list",[=]{open(M::Network);remoteSurvey=true;modeScroll.append("OK SCAN24 7 APS\nBENCH-NET -41 CH6 WPA2\nHarborCoffee-Guest -50 CH11 OPEN\nLAB-IOT -68 CH1 WPA2\nPRINTER-22 -71 CH6 WPA2");modeScroll.offset=2;}},
  {"web-off",[=]{open(M::Network);consolePage=true;}},{"web-access-point",[=]{open(M::Network);consolePage=true;Web::consoleAP=Web::isolatedAP=true;strcpy(Web::apPass,"a1b2c3d4e5f60718");strcpy(Web::token,"0011223344556677");Web::opened=simNow;}},{"web-lan",[=]{open(M::Network);online();consolePage=true;Web::consoleAP=true;strcpy(Web::token,"0011223344556677");Web::opened=simNow;}},
  {"nfc-locked",[=]{open(M::Nfc);}},{"nfc-armed",[=]{open(M::Nfc);nfcGuard.acknowledge(simNow);}},{"nfc-error",[=]{open(M::Nfc);Nfc::state=Nfc::ERROR;strcpy(Nfc::message,"NO ACK AT 0x50");Nfc::attempts=3;Nfc::lastAck=2;}},{"nfc-tag",[=]{open(M::Nfc);Nfc::state=Nfc::RESULT;strcpy(Nfc::message,"TAG DETECTED");strcpy(Nfc::uid,"04:A1:B2:C3:D4:E5:F6");strcpy(Nfc::type,"NTAG213");strcpy(Nfc::ndefStatus,"NDEF: 1 RECORD(S)");Nfc::userBytes=144;Nfc::totalBytes=180;}},{"nfc-refused",[=]{open(M::Nfc);Nfc::state=Nfc::RESULT;strcpy(Nfc::message,"WRITE REFUSED: NOT FORMATTED");strcpy(Nfc::uid,"04:A1:B2:C3:D4:E5:F6:07:18:29");}},
  {"ble-idle",[=]{open(M::Ble);}},{"ble-scanning",[=]{open(M::Ble);BenchBle::running=true;BenchBle::began=simNow;BenchBle::status="SCANNING";}},{"ble-fault",[=]{open(M::Ble);BenchBle::fault=true;BenchBle::status="INIT FAILED; REBOOT";}},{"ble-list",[=]{open(M::Ble);BenchBle::count=6;const char* n[]={"Heron-Buds","","Govee_H5075_1A2B","TV Living Room","Watch","Keyboard K3"};for(int i=0;i<6;++i){strcpy(BenchBle::entries[i].name,n[i]);BenchBle::entries[i].rssi=-48-10*i;}}},
  {"settings",[=]{open(M::Settings);}},{"settings-changed",[=]{open(M::Settings);settingsRow=3;settingsDraft.logMode=1;}},{"settings-last-row",[=]{open(M::Settings);settingsRow=5;}},
  {"terminal",[=]{open(M::Standalone);}},{"terminal-typing",[=]{open(M::Standalone);keyboard.load("c5 ping 10.0.0.92 and then some more");}},{"terminal-answer",[=]{open(M::Standalone);keyboard.load("HELP");tap(ENTER);}},{"terminal-c5",[=]{open(M::Wexp);}},{"terminal-long",[=]{open(M::Standalone);keyboard.load("lora text On my way to the pier now, ETA ten minutes, bring a rope and the lamp");}},{"terminal-middle",[=]{open(M::Standalone);keyboard.load("c5 ping 10.0.0.92");keyboard.pos=8;}},{"terminal-error",[=]{open(M::Standalone);keyboard.load("lora text");tap(ENTER);keyboard.load("status");tap(ENTER);}},{"terminal-mode",[=]{open(M::Standalone);keyboard.load("m 24");tap(ENTER);}},{"c5-status",[=]{online();open(M::Wexp);wexpStatus=true;}},{"dictionary-basics",[=]{dictionary(0,1);}},{"dictionary-explain",[=]{dictionary(0,4,true);}},{"dictionary-every",[=]{dictionary(1,1);}},{"dictionary-command",[=]{dictionary(1,8,true);}},{"dictionary-none-yet",[=]{dictionary(2,0);}},{"dictionary-yours",[=]{shortcuts();dictionary(2,0);},true},{"dictionary-yours-explain",[=]{shortcuts();dictionary(2,1,true);}},
  {"zt-waiting",[=]{openCard(NH::ZIGBEE_CARD);}},{"zt-other-image",[=]{openCard(NH::ZIGBEE_CARD);MeshUi::model.foreignFrame(simNow,"ERR UNKNOWN OR UNAVAILABLE COMMA");}},{"zigbee-ready",zigbee},{"zigbee-formed",formed},{"zigbee-joining",[=]{formed();MeshUi::model.zbPermit=54;}},{"zigbee-jobs",[=]{formed();MeshUi::lastJobs.record("zb.scan","OK",3);MeshUi::lastJobs.record("zb.energy","TIMEOUT",0);}},{"thread-absent",[=]{zigbee();MeshUi::threadTab=true;}},{"thread-leader",thread},
  {"zigbee-devices",[=]{devices(1);}},{"zigbee-devices-wide",[=]{devices(5);}},{"zigbee-no-devices",[=]{zigbee();MeshUi::view=V::List;strcpy(MeshUi::listCmd,"MESH ZB REPORTS");}},{"zigbee-device",[=]{endpoints(2);}},{"zigbee-one-endpoint",[=]{endpoints(1);}},{"zigbee-no-endpoint",[=]{endpoints(0);}},{"zigbee-confirm",[=]{zigbee();MeshUi::view=V::Confirm;MeshUi::confirmAt=simNow;strcpy(MeshUi::confirmText,"ERASE ZIGBEE NETWORK + REBOOT?");strcpy(MeshUi::confirmOp,"ZB LEAVE");strcpy(MeshUi::keyFp,"DEADBEEF");}},
  {"mesh-off",[=]{mesh(0);}},{"mesh-on",[=]{mesh(0);NHMesh::simActive=NHMesh::lab=true;NHMesh::rxCount=9999;NHMesh::txCount=99;NHMesh::rssi=-118;NHMesh::snr=-6.25f;}},{"mesh-no-contacts",[=]{mesh(1);}},{"mesh-one-contact",[=]{mesh(1);NHMesh::simContacts=1;}},{"mesh-contacts",[=]{mesh(1);NHMesh::simContacts=5;}},{"mesh-no-messages",[=]{mesh(2);}},{"mesh-inbox",[=]{mesh(2);NHMesh::add("PIER-7","ok");NHMesh::add("HARBOR-RELAY-01","Copy that. Tide gate is open and the relay on the pier is back on battery, will check again at 1800.");}},
  {"mesh-writing",[=]{mesh(2);NHMesh::compose=true;strcpy(NHMesh::draft,"On my way to the pier now.");NHMesh::draftLen=26;}},{"mesh-writing-120",[=]{mesh(2);NHMesh::compose=true;memset(NHMesh::draft,'m',120);NHMesh::draft[120]=0;NHMesh::draftLen=120;}},
 };
 static char names[NH::DECK_CARDS][12];for(unsigned i=0;i<NH::DECK_CARDS;++i){snprintf(names[i],12,"home-%02u",i+1);s.insert(s.begin()+int(i),{names[i],[i]{deck.select(uint8_t(i),nav.selected);}});}
 return s;
}

// ---- 1. readable ----
static std::string pictures;static unsigned drawn=0;static double dimmest=99;
static double light(uint16_t c){auto f=[](double v){return v<=0.03928?v/12.92:pow((v+0.055)/1.055,2.4);};return 0.2126*f((c>>11)/31.0)+0.7152*f((c>>5&63)/63.0)+0.0722*f((c&31)/31.0);}
static double x_(uint16_t c){return light(c);}
static void look(const std::string& name,bool longNames=false){
 where=name;++drawn;
 if(!pictures.empty()){FILE* o=fopen((pictures+"/"+name+".ppm").c_str(),"wb");if(o){fprintf(o,"P6\n240 135\n255\n");for(auto& row:panel.px)for(uint16_t c:row){fputc((c>>11)*255/31,o);fputc((c>>5&63)*255/63,o);fputc((c&31)*255/31,o);}fclose(o);}}
 std::vector<const Run*> v;for(const auto& r:panel.runs)if(r.left>0&&r.s.find_first_not_of(' ')!=std::string::npos)v.push_back(&r);
 CHECK(!v.empty(),"nothing is written on this screen");
 for(size_t i=0;i<v.size();++i){
  const Run& a=*v[i];const char* s=a.s.c_str();const double x=light(a.fg),y=light(a.bg),contrast=(std::max(x,y)+0.05)/(std::min(x,y)+0.05);
  CHECK(a.cap>=15,"[%s] capitals are %d px",s,a.cap);CHECK(contrast>=4.5,"[%s] contrast is only %.1f:1",s,contrast);CHECK(!a.clipped,"[%s] loses the tail of a letter",s);
  CHECK(a.s.back()!='~'||a.s=="~"||longNames,"[%s] is cut",s);CHECK(a.left==a.w*a.cap,"[%s] is partly covered or off the panel",s);
  // What the panel really shows: each stroke in its own color, and every pixel beside it dark enough against it.
  {const size_t size=(a.cw*a.ch+1u)/2;double worst=99;bool solid=true;int at=a.x;for(char ch:a.s){const unsigned id=NH::Type::glyph(ch);const uint8_t* g=a.bits+id*size;for(int y=a.capTop;y<a.capTop+a.cap;++y)for(int x=0;x<a.adv[id];++x){const int q=y*a.cw+x;const unsigned c=(g[q>>1]>>((q&1)?0:4))&15;const uint16_t p=panel.px[a.y+y][at+x];if(c==15&&p!=a.fg&&(a.ch<=21||light(p)<light(a.fg)))solid=false;if(!c&&a.left==a.w*a.cap){const double z=light(p);worst=std::min(worst,(std::max(x_(a.fg),z)+0.05)/(std::min(x_(a.fg),z)+0.05));}}at+=a.adv[id];}
   CHECK(solid||a.left!=a.w*a.cap,"[%s] is not drawn in its own color",s);CHECK(worst>=4.5,"[%s] is only %.1f:1 against its halo",s,worst);dimmest=std::min(dimmest,worst);}
  for(size_t j=i+1;j<v.size();++j){const Run& b=*v[j];const int at=a.y+a.capTop,bt=b.y+b.capTop;CHECK(a.x>=b.x+b.w||b.x>=a.x+a.w||at>=bt+b.cap+4||bt>=at+a.cap+4,"[%s] and [%s] are less than 4 px apart",s,b.s.c_str());}
 }
}
static void everyScreen(const std::vector<State>& all){
 std::set<std::string> helps;
 for(const auto& s:all){
  quiet();s.set();dirty=true;run(2);
  for(unsigned i=0;i<12;++i){cardSel=uint8_t(i);dirty=true;run(1);look(std::string(s.name)+(cardCount>1?std::string("-")+char('a'+i):""),s.longNames);if(i+1u>=cardCount)break;}
  // The same screen under a one-row and a two-row message, and again once that has gone.
  cardSel=0;dirty=true;run(1);if(!commandOverlay&&!(nav.inMode&&!deck.open&&(nav.mode()==NH::Mode::Standalone||nav.mode()==NH::Mode::Wexp)&&!wexpStatus)){
   const std::vector<uint16_t> before(&panel.px[0][0],&panel.px[0][0]+240*135);const unsigned clears=panel.clears;
   toast("NOT USED HERE. H: KEYS");run(1);look(std::string(s.name)+"-message",s.longNames);toastEnd();run(1);
   if(nav.inMode||deck.open){toast("HELD AFTER BROWNOUT: R RESUMES WI-FI");run(1);look(std::string(s.name)+"-long-message",s.longNames);toastEnd();run(1);}
   const std::vector<uint16_t> after(&panel.px[0][0],&panel.px[0][0]+240*135);CHECK(shows("KEYS")||before==after||BenchRadio::active()||BenchGps::active||PowerStats::extraSeen,"a message left marks behind");CHECK(panel.clears==clears,"a message blanked the whole panel");
  }
  // Its dropdown menu, scrolled a page at a time.
  quiet();s.set();dirty=true;run(2);openMenu();
  if(helpOpen){if(helps.insert(menuTitle).second)for(unsigned i=0;i<menuCount;i+=NH::Type::ROWS){menuSel=uint8_t(i);dirty=true;run(1);look(std::string("menu-")+menuTitle+"-"+char('a'+i/NH::Type::ROWS));}helpOpen=false;}
 }
 quiet();for(uint8_t tab:{0,1})for(unsigned i=0;i<DictUi::count(tab);++i)for(bool detail:{false,true}){if(!detail&&i%NH::Type::ROWS)continue;openCard(NH::DICTIONARY_CARD);DictUi::tab=tab;DictUi::sel=i;DictUi::detail=detail;dirty=true;run(1);look(std::string(tab?"dictionary-all-":"dictionary-basics-")+std::to_string(i)+(detail?"-explained":""));}
 quiet();chargeGate.state=NH::ChargeGate::State::Quiet;chargeReason="SOFTWARE QUIET";chargeMv=3921;for(uint32_t t:{20000u,30000u}){invalidate();cardSel=0;chargeScreen(t,80);chargeScreen(t,80);look("charge-only-"+std::to_string(t/10000));}
 // Neon glow off in SETTINGS: the same screens, letters on plain black.
 for(const auto& s:all){quiet();s.set();settings.highContrast=0;invalidate();terminalValid=false;dirty=true;run(2);look(std::string("plain-")+s.name,s.longNames);CHECK(!glow,"the setting reaches the screen");}
 quiet();CHECK(helps.size()>=10,"only %u menus were reached",unsigned(helps.size()));
}

// ---- 2. no silent keys, and nothing transmits by accident ----
static std::vector<Key> allKeys(){
 static char w[36][2];std::vector<Key> k={ENTER,DEL,ESC,LEFTK,RIGHTK,UPK,DOWNK,{"SPACE"," "},{"=","="}};for(int i=0;i<36;++i){w[i][0]=char(i<26?'a'+i:'0'+i-26);k.push_back({w[i],w[i]});}return k;
}
static std::vector<uint16_t> picture(){std::vector<uint16_t> v(&panel.px[0][0],&panel.px[0][0]+240*135);v.push_back(panel.bright);return v;}
static void everyKey(const std::vector<State>& all){
 unsigned presses=0;
 for(const auto& s:all)for(const Key& k:allKeys()){
  where=std::string(s.name)+" + "+k.name;quiet();s.set();dirty=true;run(3);const auto before=picture();const bool send=!strcmp(s.name,"text-armed")&&!strcmp(k.name,"y"),full=shows("FULL");
  const bool nothingToErase=k.del&&(!strncmp(s.name,"terminal",8)||!strcmp(s.name,"network-name")||!strcmp(s.name,"network-password")||!strcmp(s.name,"text-edit-0"));
  press(k);const bool queued=sending();run(3);CHECK(picture()!=before||nothingToErase||full,"no visible answer");CHECK((queued||sending())==send,"%s",send?"Y did not send":"started a transmission");release();++presses;
 }
 printf("  %u key presses on %u screens\n",presses,unsigned(all.size()));
}
// Random typing for a while: no crash (address and undefined-behaviour checks are on), and every packet
// follows a Y pressed on an armed, reviewed draft.
static void monkey(){
 quiet();const auto keys=allKeys();uint32_t seed=20261222;auto next=[&](uint32_t n){seed=seed*1664525u+1013904223u;return (seed>>8)%n;};unsigned sent=0;where="random keys";
 for(int i=0;i<30000;++i){
  Key k=keys[next(uint32_t(keys.size()))];if(!next(25))k.fn=true;if(!next(400)){quiet();canSend();}if(!next(100)){quiet();canSend();radio(NH::RadioPage::Test);draft(5+next(50));run(2);tap(ENTER);}
  const bool may=!sending()&&nav.inMode&&!deck.open&&!commandOverlay&&!helpOpen&&nav.mode()==NH::Mode::Radio&&radioPage==NH::RadioPage::Test&&rawDraft.ready()&&BenchRadio::txGuard.available(simNow+20)&&!k.fn&&!strcmp(k.word,"y");
  const bool was=sending();press(k);if(!was&&sending()){++sent;CHECK(may,"%s sent a packet",k.name);}release();if(BenchRadio::transmitting)BenchRadio::irq=true;if(!next(40))run(4,next(9)*1000);
 }
 CHECK(sent>5,"the random run only reached %u transmissions",sent);printf("  30000 random keys, %u deliberate transmissions\n",sent);
}

// ---- 3. agreed rules ----
static void wakeRules(){
 where="idle and wake";
 for(const Key& k:{ENTER,Key{"y","y"},Key{"t","t"},DOWNK,ESC,DEL}){
  quiet();canSend();radio(NH::RadioPage::Test);draft(12);dirty=true;run(2);tap(ENTER);CHECK(BenchRadio::txGuard.available(simNow),"armed before idle");
  NHMesh::policy.armed=true;nav.idleMs=15000;nav.activity=simNow;run(1,15100);run(2);CHECK(!NHMesh::policy.armed,"idle disarms MeshCore");
  CHECK(std::all_of(&panel.px[0][0],&panel.px[0][0]+240*135,[](uint16_t c){return !c;})&&!panel.bright,"idle is black with the backlight off");CHECK(!BenchRadio::txGuard.armed,"idle disarms");
  press(k);CHECK(panel.bright>0&&shows("TEXT 4/4")&&shows("On my way to"),"%s brings the same screen back",k.name);CHECK(!rawDraft.editing&&rawDraft.length==12&&!BenchRadio::txGuard.armed&&!sending(),"%s only wakes: no edit, arm or send",k.name);release();
 }
 quiet();nav.begin(simNow);nav.bootMs=3000;dirty=true;run(1);const auto art=picture();unsigned colors=0;{std::set<uint16_t> c(art.begin(),art.end());colors=unsigned(c.size());}CHECK(colors>200,"the splash shows the artwork");tap(ENTER);CHECK(!nav.inMode,"the splash ignores keys");run(1,3100);run(2);CHECK(picture()!=art&&shows("NIGHT HERON"),"then the home screen");
}
static void draftRules(){
 where="TEXT draft";quiet();radio(NH::RadioPage::Test);dirty=true;run(2);const char* full="On my way to the pier now, ETA ten minutes, bring a rope";
 type("t");CHECK(rawDraft.editing&&!BenchRadio::txGuard.armed,"T opens a draft, TX disarmed, even where TX is not possible");
 type("T.,;/ Mixed h y 9");CHECK(!strcmp(rawDraft.data,"T.,;/ Mixed h y 9"),"typed as is, got [%s]",rawDraft.data);CHECK(radioPage==NH::RadioPage::Test&&nav.inMode&&!commandOverlay&&!helpOpen,"typing never navigates");
 for(int i=0;i<20;++i)tap(DEL);CHECK(!rawDraft.length&&rawDraft.editing&&nav.inMode,"DEL empties the draft and stays");
 type(full);type("X");CHECK(rawDraft.length==56&&!strcmp(rawDraft.data,full),"56 characters, the 57th is refused");CHECK(shows("On my way to the pier n")&&shows("ow, ETA ten minutes, br")&&shows("ing a rope")&&shows("FULL"),"all three rows show");
 tap(ENTER);CHECK(!rawDraft.editing&&!BenchRadio::txGuard.armed,"ENTER reviews, it does not arm");CHECK(shows("SET BANDWIDTH 500 kHz"),"the exact reason is on screen");tap(ENTER);type("y");CHECK(!BenchRadio::txGuard.armed&&!sending(),"an unsuitable profile neither arms nor sends");
 tap(LEFTK);CHECK(radioPage==NH::RadioPage::Profile,"LEFT opens PROFILE");CHECK(!strcmp(NH::presetName(BenchRadio::profile),"BENCH RX"),"boot default");BenchRadio::txGuard.arm(simNow);radioProfileRow=0;tap(ENTER);
 {const auto& p=BenchRadio::profile;CHECK(p.khz==915000&&p.bw==500&&p.sf==9&&p.cr==7&&p.sync==0x12&&p.preamble()==8,"BENCH TX is the approved profile");CHECK(shows("BENCH TX")&&shows("TX OK"),"and is named");CHECK(!BenchRadio::txGuard.armed,"choosing it disarms");}
 tap(RIGHTK);CHECK(!strcmp(rawDraft.data,full)&&!sending(),"the draft survives a profile change");
 tap(ENTER);CHECK(BenchRadio::txGuard.available(simNow)&&!sending()&&shows("ARMED"),"ENTER arms and says so");
 for(const Key& k:{DOWNK,UPK,Key{"n","n"},Key{"SPACE"," "},Key{"Fn+Y","y",false,false,true}}){tap(k);CHECK(!sending(),"%s does not send",k.name);}
 openMenu();CHECK(helpOpen,"the menu opens over the armed draft");
 bool hasSend=false;for(unsigned i=0;i<menuCount;i++)if(menuItems[i].send){hasSend=true;menuSel=uint8_t(i);break;}
 CHECK(hasSend,"the TEXT menu lists SEND");tap(ENTER);CHECK(!sending()&&!helpOpen,"choosing SEND in the menu never transmits");
 {auto& b=M5Cardputer.Keyboard;b.state={};b.down={{1,1}};run(1,20);b.state.word={'y'};b.down={{1,1},{5,1}};run(1,20);CHECK(!sending(),"Y with another key held does not send");release();}
 BenchRadio::txGuard.arm(simNow);press({"y","y"});CHECK(pendingField==FieldOp::LoRaTx&&BenchRadio::txLen==56&&!memcmp(BenchRadio::txData,full,56),"a fresh Y queues the whole draft");CHECK(!BenchRadio::txGuard.armed,"the arm is used up");
 for(int i=0;i<40&&!BenchRadio::transmitting;++i)run(1,50);CHECK(BenchRadio::transmitting,"it goes on the air");BenchRadio::irq=true;run(60,50);CHECK(BenchRadio::txCount==1&&!sending(),"one packet, held Y or not");release();CHECK(!strcmp(rawDraft.data,full)&&!rawDraft.editing,"the draft stays for reuse");
 tap(ENTER);type("y");CHECK(!sending(),"10 s between packets");run(1,10000);tap(ENTER);CHECK(BenchRadio::txGuard.available(simNow),"then it can be armed again");run(1,30100);run(2);type("y");CHECK(!sending(),"an expired arm does not send");
 BenchBle::running=true;BenchBle::began=simNow;tap(ENTER);CHECK(!BenchRadio::txGuard.available(simNow)&&shows("BLE SCAN IS RUNNING"),"busy: does not arm, says which session");
 quiet();canSend();radio(NH::RadioPage::Test);dirty=true;run(2);tap(ENTER);CHECK(BenchRadio::txGuard.available(simNow)&&shows("ARMED FOR USB ONLY"),"without a draft ENTER arms the USB command only");type("y");CHECK(!sending(),"and Y has nothing to send");
 {static Reply r;r.len=0;r.text[0]=0;BenchRadio::txGuard.arm(simNow);dispatch("LORA TEXT cli",r,false);CHECK(BenchRadio::txLen==3,"the USB command still works once armed: %s",r.text);}
 quiet();radio(NH::RadioPage::Test);dirty=true;run(2);tap({"Fn+T","t",false,false,true});CHECK(commandOverlay&&!rawDraft.editing,"Fn+T still opens the Terminal");type("c5 ping 10.0.0.92;,/");CHECK(!strcmp(keyboard.draft,"c5 ping 10.0.0.92;,/"),"Terminal punctuation, got [%s]",keyboard.draft);
}
// What the library reports for the keys that are down, at their real places on the board.
static void hold(std::initializer_list<Point2D_t> keys){auto& b=M5Cardputer.Keyboard;b.state={};b.down=keys;for(const auto& p:keys){const char c=b.getKeyValue(p).value_first;if(p.x==13&&p.y==0)b.state.del=true;else b.state.word.push_back(c);}run(1,20);}
static void overlapRules(){
 where="overlapping keys";quiet();open(NH::Mode::Standalone);dirty=true;run(2);const Point2D_t a{2,2},b{7,3},c{5,3},del{13,0};
 hold({a});hold({a,b});hold({b});hold({b,c});hold({c});release();CHECK(!strcmp(keyboard.draft,"abc"),"rolling a-b-c types abc, got [%s]",keyboard.draft);
 hold({b});hold({a,b});release();CHECK(!strcmp(keyboard.draft,"abcba"),"whatever order the keys are listed in, got [%s]",keyboard.draft);
 hold({del});hold({del,a});release();CHECK(!strcmp(keyboard.draft,"abcba"),"a held DEL erases once: one off, one on, got [%s]",keyboard.draft);
 quiet();radio(NH::RadioPage::Test);dirty=true;run(2);type("t");hold({a});hold({a,b});release();CHECK(!strcmp(rawDraft.data,"ab"),"the TEXT page too, got [%s]",rawDraft.data);
}
static void expiryRules(){
 where="unused arm";quiet();canSend();radio(NH::RadioPage::Test);draft(12);nav.idleMs=0;dirty=true;run(2);tap(ENTER);CHECK(BenchRadio::txGuard.armed,"armed");
 run(1,30100);run(1);CHECK(!BenchRadio::txGuard.armed,"over after 30 s, not just unavailable");
 simNow+=0u-30000u;CHECK(!BenchRadio::txGuard.available(simNow),"and not back when the clock has gone all the way round");
}
static void otherRules(){
 quiet();type("a");look("advian");CHECK(ADVian::active&&shows("ADVian"),"ADVian opens");
 type("g");CHECK(!ADVian::active&&radioPage==NH::RadioPage::Position,"GNSS route");
 quiet();Net::station=true;WiFi.st=WL_CONNECTED;type("as");type("pi.local");tap(ENTER);type("test");tap(ENTER);
 CHECK(AdvianLink::stage==AdvianLink::Dial&&!strcmp(AdvianLink::host,"pi.local"),"host entry");
 strcpy(AdvianLink::fingerprint,"SHA256:abcdefghijklmnopqrstuvwxyz0123456789ABCDEFG");
 AdvianLink::stage=AdvianLink::Verify;run(3);look("advian-verify");type("n");
 CHECK(AdvianLink::stage==AdvianLink::Verify,"unknown key accepted");type("y");type("mock");run(2);
 CHECK(shows("****")&&!shows("mock"),"masked input");tap(ESC);CHECK(!ADVian::active&&!ADVian::edit[0],"cancel clears draft");
 quiet();type("ad");CHECK(deck.open&&deck.extra==3,"Dictionary route");
 quiet();type("a");tap(ESC);CHECK(!ADVian::active,"ADVian closes");
 quiet();type("a");ADVian::view=ADVian::Session;AdvianLink::stage=AdvianLink::Live;
 ADVian::resetRows();for(char c:"pwd\r\n/home/pi")ADVian::feed(c);
 run(2);look("advian-shell");tap({"exit","`",false,false,true});CHECK(!ADVian::active,"SSH escape");
 ADVian::resetRows();for(char c:"pwd\r\n/home/pi")ADVian::feed(c);
 CHECK(!strncmp(ADVian::rows[3],"pwd",3)&&!strncmp(ADVian::rows[4],"/home/pi",8),"SSH output");

 {
  where="pager inbox";quiet();openCard(NH::MESHCORE_CARD);
  for(unsigned i=0;i<30;i++){char b[12];snprintf(b,sizeof b,"Note %u",i);NHMesh::add("LOCAL",b);}
  CHECK(NHMesh::count==24&&NHMesh::unreadCount()==24,"bounded unread ring");
  type("i");CHECK(NHMesh::page==2&&!strcmp(NHMesh::message()->text,"Note 6"),"oldest retained message");
  CHECK(NHMesh::unreadCount()==23,"only the visible message was read");
  NHMesh::add("OUT","own message",false);CHECK(NHMesh::unreadCount()==23,"outgoing messages are read");
 }

 {
  where="public draft"; quiet(); openCard(NH::MESHCORE_CARD); NHMesh::page=2; meshPublicDraft[0]=0;
  type("p");CHECK(NHMesh::compose&&!NHMesh::dm,"public draft opens offline");
  type("H.,;/");tap(ESC);type("p");
  CHECK(!helpOpen&&!strcmp(NHMesh::draft,"H.,;/"),"literal text survives escape");
  tap(ENTER);CHECK(!NHMesh::compose&&!strcmp(meshPublicDraft,"H.,;/"),"locked enter retains draft");
  meshPublicDraft[0]=0;
 }
 {
  where="mesh actions"; quiet(); openCard(NH::ZIGBEE_CARD);
  auto& m=MeshUi::model; m.capsSeen=true; m.okAt=m.capsAt=simNow; strcpy(m.proto,"zb"); strcpy(m.profile,"zigbee");
  Keyboard_Class::KeysState k{};
  MeshUi::keys(k,0,0,true,false);
  CHECK(MeshUi::actionsOpen,"enter opens actions");
  MeshUi::keys(k,0,1,false,false);
  CHECK(MeshUi::actionIndex==1,"down selects energy");
  for(int i=1;i<MeshUi::actionCount();++i) MeshUi::keys(k,0,1,false,false);
  CHECK(MeshUi::actionIndex==0,"all actions wrap to scan");
  MeshUi::keys(k,0,0,false,true);
  CHECK(!MeshUi::actionsOpen&&!MeshUi::want[0],"back sends nothing");
  MeshUi::keys(k,1,0,false,false);
  MeshUi::keys(k,0,0,true,false);
  CHECK(!MeshUi::actionsOpen&&!MeshUi::want[0]&&!m.capsSeen,"inactive tab requests a refresh only");
 }

 where="home shortcuts";for(char c='1';c<='8';++c){quiet();const char w[2]={c,0};tap({"",w});CHECK(nav.inMode&&nav.selected==c-'1',"%c",c);}
 quiet();type("9");CHECK(deck.open&&deck.extra==1,"9 opens ZIGBEE/THREAD");quiet();type("0");CHECK(deck.open&&deck.extra==2,"0 opens MESHCORE");quiet();type("m");CHECK(!deck.open&&deck.index(nav.selected)==NH::MESHCORE_CARD,"M finds MESHCORE");quiet();type("d");CHECK(deck.open&&deck.extra==3&&shows("BASICS"),"D opens DICTIONARY");
 where="Terminal";quiet();open(NH::Mode::Standalone);type("MESH");tap(ENTER);CHECK(deck.open&&deck.extra==2,"MESH opens MESHCORE");
 quiet();open(NH::Mode::Standalone);type("HELP");tap(ENTER);CHECK(shows("HELP")&&scrollback.offset&&shows("ENTER MORE"),"a long answer starts at its first row");unsigned pages=0;while(scrollback.offset&&++pages<60)tap(ENTER);CHECK(!scrollback.offset,"ENTER reads to the end");
 tap(ESC);CHECK(shows("ESC AGAIN: HOME")&&nav.inMode,"the first ESC says what the second does");tap(ESC);CHECK(!nav.inMode,"the second goes home");
 where="console";quiet();open(NH::Mode::Standalone);dirty=true;run(2);CHECK(shows("Welcome to PHOSPHOR")&&shows("heron@nh")&&shows("LS commands"),"it greets once");
 {auto rowOf=[](const char* s){for(const auto& r:panel.runs)if(r.left>0&&r.s.find(s)!=std::string::npos)return r.y;return -1;};scrollback.clear();dirty=true;run(2);CHECK(rowOf("heron@nh")==NH::Type::TERM_TOP,"an empty console starts at the top");type("ping");tap(ENTER);CHECK(shows("ping"),"what was typed stays above its answer");
  type("abcdefghijklmnopqrstuvwxyz0123456789");dirty=true;run(2);CHECK(shows("abcdefghijk")&&shows("lmnopqrstuvwxyz01234567")&&shows("89"),"a long line wraps, all of it in view");for(int i=0;i<36;++i)tap(DEL);CHECK(!keyboard.n&&!shows("lmnop"),"and unwraps");}
 open(NH::Mode::Standalone);dirty=true;run(2);CHECK(!shows("Welcome"),"but only once");
 auto run_=[](const char* s){type(s);tap(ENTER);};
 where="short commands";quiet();open(NH::Mode::Standalone);
 for(const char* s:{"c","s","x","scan","ls","ls -a","ls -al","ls ble","ll","d gps","h","a","p","v","i","ip","bat"}){scrollback.clear();run_(s);bool bad=false;for(size_t i=0;i<scrollback.count;++i)bad|=!strncmp(scrollback.at(i),"Unknown",7)||!strncmp(scrollback.at(i),"ERR command",11)||!strncmp(scrollback.at(i),"ERR page",8);CHECK(!bad&&scrollback.count>1&&nav.inMode,"%s is understood",s);Survey::stop();}
 {static Reply r;r.len=0;r.text[0]=0;dispatch("ls -a",r);CHECK(strstr(r.text,"ALL COMMANDS 1/")&&strstr(r.text,"NEXT: LS -A 2"),"ls -a starts the whole list: %s",r.text);unsigned listed=0;for(unsigned p=1;p<=9;++p){char q[16];snprintf(q,sizeof q,"ls -a %u",p);r.len=0;r.text[0]=0;dispatch(q,r);if(!strncmp(r.text,"ERR",3))break;for(const char* c=r.text;*c;++c)listed+=*c=='\n';listed-=1+(strstr(r.text,"NEXT: ")!=nullptr);}CHECK(listed==DictUi::KNOWN,"its pages hold all %u commands, got %u",DictUi::KNOWN,listed);
  r.len=0;r.text[0]=0;dispatch("LS LORA",r,false);CHECK(strstr(r.text,"LORA RX")&&!strstr(r.text,"LORA TX\n")&&!strstr(r.text,"GPS"),"ls lora over USB: %s",r.text);r.len=0;r.text[0]=0;dispatch("cd radio",r,false);CHECK(strstr(r.text,"on the Cardputer itself")&&nav.inMode,"cd over USB moves nothing");}
 where="your own shortcuts";quiet();open(NH::Mode::Standalone);run_("g=gps start");CHECK(userAliases.valid()&&DictUi::yours()==1&&shows("Saved"),"g=gps start saves");run_("up2 = up");CHECK(DictUi::yours()==2&&!strcmp(DictUi::mine(1)->target,"UPTIME"),"a short form is kept as its full command");
 run_("s=gps start");CHECK(DictUi::yours()==2&&shows("S is built in"),"S keeps its meaning and says so");run_("z=nonsense");CHECK(DictUi::yours()==2&&shows("no command NONSENSE"),"an unknown command is refused by name");run_("unalias up2");CHECK(DictUi::yours()==1,"unalias removes one");
 shortcuts();openCard(NH::DICTIONARY_CARD);DictUi::tab=2;dirty=true;run(2);CHECK(shows("RELAY")&&shows("GPS START"),"a long command does not push its name off the row");
 where="cd";for(const auto& go:{std::pair<const char*,int>{"cd radio",3},{"cd wifi",6},{"cd c5",1},{"open ble",4}}){quiet();open(NH::Mode::Standalone);run_(go.first);CHECK(nav.inMode&&!deck.open&&nav.selected==go.second,"%s",go.first);}
 quiet();open(NH::Mode::Standalone);run_("cd gps");CHECK(nav.selected==3&&radioPage==NH::RadioPage::Position,"cd gps");quiet();open(NH::Mode::Standalone);run_("cd zigbee");CHECK(deck.open&&deck.extra==1,"cd zigbee");tap(ESC);CHECK(deck.open,"one ESC only warns");tap(ESC);CHECK(!deck.open&&!nav.inMode,"a second ESC is the home screen");
 for(const char* s:{"cd ..","cd","home"}){quiet();open(NH::Mode::Standalone);run_(s);CHECK(!nav.inMode&&!commandOverlay,"%s goes home",s);}quiet();open(NH::Mode::Standalone);run_("cd nowhere");CHECK(nav.inMode&&shows("no such card"),"an unknown card is named as such");
 where="double ESC";quiet();open(NH::Mode::Nfc);tap(ESC);CHECK(nav.inMode&&nav.mode()==NH::Mode::Nfc&&shows("ESC AGAIN"),"one ESC only warns and stays in the module");tap(ESC);CHECK(!nav.inMode,"a second ESC leaves");
 quiet();open(NH::Mode::Nfc);tap(DEL);CHECK(nav.inMode&&nav.mode()==NH::Mode::Nfc,"DEL no longer leaves a module");
 quiet();open(NH::Mode::Radio);tap(ESC);CHECK(nav.inMode,"radio warns on the first ESC");tap(ESC);CHECK(!nav.inMode,"and leaves on the second");
 where="SENTINEL menu";quiet();open(NH::Mode::Wexp);wexpStatus=true;run(2);
 openMenu();CHECK(helpOpen&&shows("C5 BRIDGE")&&menuCount>=5,"the C5 BRIDGE menu opens with read-only actions");
 bool sentinelMut=false;for(unsigned i=0;i<menuCount;i++)if(menuItems[i].send)sentinelMut=true;
 CHECK(!sentinelMut,"no SENTINEL menu entry is a transmit");
 for(unsigned i=0;i<menuCount;i++){openMenu();menuSel=uint8_t(i);tap(ENTER);CHECK(!sending(),"a SENTINEL entry never transmits");if(!nav.inMode||nav.mode()!=NH::Mode::Wexp){open(NH::Mode::Wexp);wexpStatus=true;run(1);}}
 where="C5 history";quiet();open(NH::Mode::Wexp);wexpStatus=true;run(2);type("h");CHECK(!ADVian::active&&shows("NO WI-FI"),"history needs the link");
 Net::station=true;WiFi.st=WL_CONNECTED;type("h");CHECK(ADVian::active&&ADVian::view==ADVian::Host&&ADVian::wantHistory,"history asks for the Pi");look("c5-history-host");
 auto sent=[]{return std::string(AdvianLink::typed,AdvianLink::typedN);};auto reset=[]{AdvianLink::typedN=0;AdvianLink::typed[0]=0;};
 AdvianLink::accept=true;reset();ADVian::view=ADVian::Session;AdvianLink::stage=AdvianLink::Live;for(char c:"Welcome banner\r\n")if(c)ADVian::feed(c);run(200);
 CHECK(ADVian::wantHistory&&sent().empty(),"a banner and a long silence send nothing");look("c5-history-ready");CHECK(shows("RUN nh history"),"it says what ENTER will do");
 tap(ENTER);CHECK(sent()=="nh history\r"&&!ADVian::wantHistory,"ENTER sends exactly the one command");
 tap(ENTER);CHECK(sent()=="nh history\r\r","and only once");reset();
 ADVian::wantHistory=true;type("x");CHECK(sent()=="x"&&!ADVian::wantHistory,"another key drops the offer");AdvianLink::accept=false;
 tap({"exit","`",false,false,true});CHECK(!ADVian::active&&wexpStatus,"and leaving returns to the C5 screen");
 type("h");tap(ESC);type("s");ADVian::leave();CHECK(!ADVian::wantHistory,"cancelling drops the request");
 where="SD and the radio"; // 0: clean and idle, 1: latched fault, 2: RF switch left on
 for(int bad=0;bad<3;++bad){
  quiet();open(NH::Mode::System);systemPage=4;BenchRadio::fault=bad==1;BenchRadio::switchEnabled=bad==2;run(2);
  CHECK(!fieldBusy(),"the session itself has ended");
  tap(ENTER);CHECK((archive.last==NH::ArchiveState::Busy)==(bad!=0),"evidence save, case %d",bad);
  if(bad)CHECK(shows(bad==1?"RADIO FAULT":"RF SWITCH"),"and says why, case %d",bad);
  Reply sd;dispatch("ARCHIVE STORAGE",sd,false);CHECK(!!strstr(sd.text,"SD not touched")==(bad!=0),"storage query, case %d",bad);
  Reply st;dispatch("ARCHIVE STATUS",st,false);CHECK(!strncmp(st.text,"STATE=",6),"status stays readable, case %d",bad);
  Nfc::state=Nfc::RESULT;Nfc::operation=Nfc::READ_TAG;Nfc::identified=true;Nfc::rfWarning=false;archiveNfc();
  CHECK(!!strstr(archiveNotice,"GUARD")==(bad!=0),"NFC save, case %d: %s",bad,archiveNotice);
  BenchRadio::fault=BenchRadio::switchEnabled=false;
 }
 quiet();
 where="DICTIONARY";quiet();type("d");CHECK(shows("CONNECT WI-FI"),"opens on the basics");tap(DOWNK);tap(ENTER);CHECK(shows("STATUS")&&shows("USE IT"),"ENTER explains");tap(ENTER);CHECK(commandOverlay&&!strcmp(keyboard.draft,"S"),"ENTER again types it, not run yet: [%s]",keyboard.draft);tap(ESC);CHECK(!commandOverlay&&deck.open&&shows("BASICS"),"ESC returns to the list");
 tap(RIGHTK);CHECK(shows("ALL 1/"),"every command");tap(RIGHTK);CHECK(shows("NONE YET"),"yours is empty");type("n");CHECK(commandOverlay,"N starts one");run_("w=c5 status");CHECK(DictUi::yours()==1,"typed there, saved");tap(ESC);CHECK(shows("YOURS 1/1"),"and listed");tap(DEL);CHECK(commandOverlay&&!strcmp(keyboard.draft,"UNALIAS W"),"DEL asks first");tap(ENTER);CHECK(!DictUi::yours(),"then removes it");tap(ESC);tap(ESC);CHECK(!deck.open&&!nav.inMode,"ESC goes home");
 quiet();open(NH::Mode::Standalone);type("half typed");tap({"Fn+D","d",false,false,true});CHECK(deck.open&&deck.extra==3,"Fn+D opens it from the Terminal");tap(ESC);CHECK(nav.inMode&&!deck.open&&!strcmp(keyboard.draft,"half typed"),"and comes back to the same line, got [%s]",keyboard.draft);
 where="mesh clock";quiet();openCard(NH::MESHCORE_CARD);cardSel=1;dirty=true;run(2);cardSel=1;dirty=true;run(2);CHECK(shows("NOT SET"),"no time yet");
 NHMesh::clockSource.setCurrentTime(1798000000u);clockFrom="NEXUS";dirty=true;run(2);CHECK(shows("UTC clock")&&shows("NEXUS"),"says where the time came from");CHECK(!NHMesh::policy.allowed(simNow),"and having the time does not arm anything");clockFrom="";NHMesh::epoch=0;
 where="web console";quiet();open(NH::Mode::Network);consolePage=true;Web::consoleAP=Web::isolatedAP=true;Web::opened=simNow;dirty=true;run(2);tap(ESC);CHECK(!Web::active()&&!consolePage&&nav.inMode,"ESC stops it and returns to the Wi-Fi page");
 where="live screen";quiet();radio(NH::RadioPage::Receive);BenchRadio::ready=BenchRadio::listening=true;BenchRadio::status="RECEIVING";BenchRadio::startAt=simNow;BenchRadio::signalSamples=3;dirty=true;run(3);const unsigned clears=panel.clears;for(int i=0;i<100;++i){BenchRadio::liveRssi=-90-(i%5);run(1,100);}CHECK(panel.clears==clears,"live values repaint in place, without blanking the panel");
}
int main(int argc,char** argv){
 if(argc>1)pictures=argv[1];
 setup();run(1,60000);const auto all=states();
 everyScreen(all);printf("  %u pictures checked, letters at least %.1f:1 against their own halo\n",drawn,dimmest);wakeRules();draftRules();overlapRules();expiryRules();otherRules();everyKey(all);monkey();
 if(failures){printf("FAIL screens: %u of %u checks\n",failures,checks);return 1;}
 printf("PASS screens: readable type on every screen, no silent keys, draft / idle / wake rules, %u checks\n",checks);
}
