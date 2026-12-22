#include <Arduino.h>
#include <M5Cardputer.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <esp_chip_info.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <stdarg.h>
#include <errno.h>
#include <ctype.h>
#include <strings.h>
#include <math.h>
#include <type_traits>
#include "PowerMode.h"
#include "LineInput.h"
#include "Terminal.h"
#include "BitPirateModes.h"
#include "Navigation.h"
#include "LocalDeck.h"
#include "PanelMetrics.h"
#include "PanelText.h"
#include "DeviceSettings.h"
#include "InstrumentGuard.h"
#include "FieldPolicy.h"
#include "PowerIntegrity.h"
#include "PowerReadings.h"
#include "ScopedList.h"
#include "LabContract.h"
#include "BootArt.h"
#include "LabSurvey.h"
#include "EdgeEvidence.h"

// Shared dispatcher; USB framing is independent of the local keyboard terminal.
static bool dirty=true;
static bool ecoMode=false;
#include "Nfc.h"
#include "NHNetwork.h"
#include "FourCastClient.h"
#include "FourCastSettings.h"
#include "HealthPush.h"
#include "NetworkSurvey.h"
#include "BenchBle.h"
#include "BenchRadio.h"
#include "RadioDraft.h"
#include "Archive.h"
#include "MeshCoreInstrument.h"
#include <SD.h>
#include "NfcArchive.h"
namespace Web { extern bool active(); }
namespace PowerStats {
static NH::PowerMonitor monitor;static NH::FaultRing faults;static uint32_t last=0;
static int batteryPercent=-1,charge=0,vbus=-1,cpu[2]={-1,-1};static uint32_t extraAt=0;static bool extraSeen=false;static float temp=NAN;
void readings(uint32_t now){if(extraSeen&&now-extraAt<1000)return;extraSeen=true;extraAt=now;
 int value=M5Cardputer.Power.getBatteryLevel();batteryPercent=value>=0&&value<=100?value:-1;
 // ADV carrier has no charger status/current or VBUS telemetry path.
 charge=0;vbus=-1;temp=temperatureRead();
#if configGENERATE_RUN_TIME_STATS == 1 && configUSE_TRACE_FACILITY == 1
 static TaskStatus_t tasks[32];using Counter=decltype(tasks[0].ulRunTimeCounter);static NH::CpuWindow<Counter> window;Counter total=0,idle[2]={0,0};bool found[2]={false,false};
 UBaseType_t n=uxTaskGetSystemState(tasks,32,&total);for(UBaseType_t i=0;i<n;++i){if(!strcmp(tasks[i].pcTaskName,"IDLE0")){idle[0]=tasks[i].ulRunTimeCounter;found[0]=true;}else if(!strcmp(tasks[i].pcTaskName,"IDLE1")){idle[1]=tasks[i].ulRunTimeCounter;found[1]=true;}}
 if(found[0]&&found[1])window.sample(total,idle[0],idle[1]);else window.reset();cpu[0]=window.percent[0];cpu[1]=window.percent[1];
#endif
}
static int& mv=monitor.mv;static int& lo=monitor.lo;static int& hi=monitor.hi;static uint32_t& count=monitor.count;
void record(uint16_t code,uint32_t detail){faults.add(millis(),code,mv,detail);}
void reset(){monitor.lo=monitor.hi=monitor.mv;monitor.count=monitor.mv?1:0;monitor.mean=monitor.mv;monitor.m2=0;dirty=true;}
void tick(uint32_t now,bool shown,bool active){if(now-last<NH::powerSampleMs(ecoMode,active))return;last=now;bool before=monitor.allow();monitor.sample(M5Cardputer.Power.getBatteryVoltage());if(before!=monitor.allow())record(monitor.allow()?3:2,monitor.interventions);if(shown)dirty=true;}
void transmit(bool enabled,uint32_t now){static uint32_t lastSend=0,sent=0;if(!enabled||!monitor.allow()||now-lastSend<5000||!Net::wasConnected||WiFi.status()!=WL_CONNECTED||!faults.count||sent==faults.seq)return;lastSend=now;unsigned i=0;while(i+1<faults.count&&faults.at(i).seq<=sent)++i;const auto& e=faults.at(i);int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(fd<0)return;int f=fcntl(fd,F_GETFL,0);if(f<0||fcntl(fd,F_SETFL,f|O_NONBLOCK)<0){close(fd);return;}sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(5514);inet_pton(AF_INET,"10.0.0.92",&a.sin_addr);char b[100];int n=snprintf(b,sizeof b,"NH|%lu|%lu|%u|%u|%lu",(unsigned long)e.seq,(unsigned long)e.ms,e.code,e.mv,(unsigned long)e.detail);if(n>0&&n<int(sizeof b)&&sendto(fd,b,n,0,(sockaddr*)&a,sizeof a)==n)sent=e.seq;close(fd);}

}

namespace Console {
constexpr size_t MAX_CMD=127, MAX_OUT=2048;
struct Reply {
 uint32_t id=0; size_t len=0; char text[MAX_OUT]{};
 void add(const char* fmt,...){if(len>=sizeof(text)-1)return;va_list a;va_start(a,fmt);int n=vsnprintf(text+len,sizeof(text)-len,fmt,a);va_end(a);if(n>0)len+=((size_t)n<sizeof(text)-len-1?(size_t)n:sizeof(text)-len-1);}
};
static Reply panelReply;
namespace MeshUi { void command(const char* cmd,Reply& out); }
static char lastCommand[MAX_CMD+1]="WAITING FOR LAB";
static uint32_t commands=0, lastUsb=0;
static bool usbSeen=false;
static NH::LargeScrollback scrollback;
static NH::KeyboardLine keyboard;
static bool localError=false;
static bool commandOverlay=false;
// Stage 5: Network card is showing its CONSOLE page (the former CONSOLE card, isolated local web).
static bool consolePage=false;
static unsigned compatMode=1;
static bool choosingMode=false;
static bool localC5Pending=false;
static uint32_t localC5Started=0;
static bool displayOK=false;
static NH::Navigation nav;
static NH::LocalDeck deck;
static NH::UserSettings settings,settingsDraft;
static const char* powerNotice="NORMAL / FIXED CLOCK";
static NH::ChargeGate chargeGate;
static NHWeather::Client wx;
static NHHealth::Client healthPush;
static uint32_t healthRadioFaults=0;
static uint8_t activeBrightness(){return NH::powerBrightness(settings.active(),ecoMode);}
static NH::UserAliases userAliases;
static bool terminalValid=false;
static uint32_t escAt=0;static bool escPending=false;
static bool enterWas=false;
static bool escWas=false;
static bool aliasStore(const NH::UserAliases& v){Preferences p;if(!PowerStats::monitor.allow()||!p.begin("nh-alias",false))return false;bool ok=p.putBytes("table",&v,sizeof v)==sizeof v;p.end();return ok;}
static void loadAliases(){Preferences p;if(p.begin("nh-alias",true)){if(p.getBytesLength("table")==sizeof userAliases){p.getBytes("table",&userAliases,sizeof userAliases);if(!userAliases.valid())userAliases={};}p.end();}}
static uint8_t settingsRow=0;static unsigned dictionaryOffset=0,dictionarySelected=0;static bool dictionaryEdit=false;static uint8_t systemPage=0;
static const char* settingsMessage="ENTER SAVE / R DEFAULTS";
static void applySettings(){nav.bootMs=uint32_t(settings.bootSeconds)*1000;nav.idleMs=uint32_t(settings.idleSeconds)*1000;dirty=true;}
static void loadSettings(){Preferences p;NH::UserSettings v;NH::DeviceSettings old;if(p.begin("nh-ui",true)){if(p.getBytesLength("config2")==sizeof v&&p.getBytes("config2",&v,sizeof v)==sizeof v&&v.valid())settings=v;else if(p.getBytesLength("config")==sizeof old&&p.getBytes("config",&old,sizeof old)==sizeof old&&old.valid())settings.migrate(old);p.end();}applySettings();}
static bool saveSettings(){if(!settingsDraft.valid()||!PowerStats::monitor.allow())return false;Preferences p;if(!p.begin("nh-ui",false))return false;bool ok=p.putBytes("config2",&settingsDraft,sizeof settingsDraft)==sizeof settingsDraft;p.end();if(ok){settings=settingsDraft;applySettings();}return ok;}
static const char* promptName(){return compatMode==26?"C5":NH::compatModes[compatMode-1].name;}

static NH::NfcGuard nfcGuard;
// One bounded high-load instrument at a time. The stationary C5 is independent.
using NH::FieldOp;
static NH::FieldPolicy field;
static FieldOp& pendingField=field.pending;
static bool& restoreWifi=field.restoreWifi;
static bool& fieldHeld=field.held;
static NH::ArchiveStore archive;
static bool fieldActive(){return Nfc::busy()||BenchBle::running||BenchRadio::active()||BenchGps::active||NHMesh::active()||archive.busy;}
static bool fieldBusy(){return field.busy(fieldActive());}
static bool competingNfc(){return fieldBusy()||Survey::running||Net::input||Net::joining||Net::pending||Web::active();}
static bool fieldReady(Reply& out){if(competingNfc()||Survey::running||!PowerStats::monitor.allow()||ESP.getFreeHeap()<24000){out.add("BUSY / power or heap guard; finish field or network session\n");return false;}return true;}
static bool queueField(Reply& out,FieldOp op){
 if(!fieldReady(out))return false;
 if(!field.queue(op,millis(),Net::enabled&&Net::savedOK,fieldActive()))return false;
 if((Net::station||Net::enabled)&&!Net::stop()){field.cancel();field.release(false,false);PowerStats::record(4,0);out.add("ERR Wi-Fi shutdown failed; field cancelled\n");return false;}
 out.add("FIELD QUEUED / S3 radio quiet; poll instrument STATUS\nC5 server and Lab stay online; S3 Wi-Fi resumes after session if previously enabled.\n");dirty=true;return true;
}
static void fieldCancel(){field.cancel();if(NHMesh::active())NHMesh::stop();if(Nfc::busy())Nfc::leave();if(BenchBle::running)BenchBle::cancel();BenchRadio::txGuard.clear();BenchRadio::txLen=0;if(BenchRadio::active()||BenchRadio::switchEnabled)BenchRadio::stop();if(BenchGps::active)BenchGps::stop();dirty=true;}
static void fieldTick(uint32_t now){
 if(pendingField!=FieldOp::None){if(!PowerStats::monitor.allow()){field.cancel();PowerStats::record(5,0);dirty=true;return;}auto op=field.take(now);if(op==FieldOp::None)return;
  switch(op){case FieldOp::NfcRead:Nfc::start(Nfc::READ_TAG);break;case FieldOp::NfcWrite:Nfc::start(Nfc::WRITE_TEST);break;case FieldOp::NfcEmu:Nfc::start(Nfc::EMU_TEST);break;case FieldOp::Ble:BenchBle::start();break;case FieldOp::LoRaInit:BenchRadio::init();break;case FieldOp::LoRaRx:BenchRadio::receive();break;case FieldOp::LoRaTx:BenchRadio::transmit();break;case FieldOp::Gps:BenchGps::start();break;case FieldOp::Mesh:NHMesh::start();break;default:break;}dirty=true;return;}
 if(fieldHeld&&!fieldActive()) {if(field.release(false,!Nfc::rfWarning&&!BenchRadio::switchEnabled&&!BenchRadio::fault))Net::resume();dirty=true;}
}
static bool beginNfc(Reply& out,Nfc::Operation op=Nfc::READ_TAG){
 if(Nfc::busy()){out.add("BUSY NFC; poll NFC STATUS\n");return false;}
 if(!fieldReady(out))return false;
 if(!nfcGuard.permit(false,millis())){out.add("ERR NFC safety hold; physical NFC panel ENTER to arm one session (30s)\n");return false;}
 return queueField(out,op==Nfc::WRITE_TEST?FieldOp::NfcWrite:op==Nfc::EMU_TEST?FieldOp::NfcEmu:FieldOp::NfcRead);
}
static NH::PanelScrollback modeScroll;
static NH::RadioPage radioPage=NH::RadioPage::Receive;
// Stage 3: CENTINEL's old live health/peer dashboard, folded into WEXP as a toggled overlay
// (Fn+C) rather than a separate carousel card -- WEXP is a terminal mode (statusScreen()),
// not a tabbed instrument panel, so there was no hidden page to reveal the way Radio's
// Position tab was in Stage 2.
static bool wexpStatus=false;
// Stage 4: Dictionary's browsable list + alias CRUD, folded into Standalone the same way
// CENTINEL was folded into WEXP -- a toggled full-screen overlay (Fn+D) instead of its own
// carousel card, scoped strictly to Standalone from day one (see Stage 3's corrective PR #39).
static bool dictOverlay=false;
static uint8_t radioProfileRow=0;
static char radioNotice[40]{};
static NH::RadioDraft rawDraft;
static_assert(sizeof BenchRadio::txData==NH::RadioDraft::limit,"LoRa payload size");
static unsigned bleOffset=0;
static bool surveyDetails=false;
static bool remoteSurvey=false,remoteSurveyPending=false;static uint32_t remoteSurveyAt=0;
static NH::Screen shown=NH::Screen::Boot;
static NH::EvidenceJournal evidence;
 static void evidenceTick(){
  static uint32_t lastPoll=0;uint32_t now=millis();if(uint32_t(now-lastPoll)<(ecoMode&&!fieldBusy()?1000u:250u))return;lastPoll=now;
  NH::EvidenceSample s;s.ms=uint64_t(esp_timer_get_time()/1000);s.heap=ESP.getFreeHeap();s.faults=PowerStats::faults.seq;s.packets=BenchRadio::packets;
  s.adc=PowerStats::mv>0?uint16_t(PowerStats::mv):0;
  const bool live=BenchGps::active&&BenchGps::fix.fresh(now),peer=C5::peer.fresh(now);
  if(live)s.satellites=uint8_t(BenchGps::fix.satellites);
  s.flags=uint16_t((!PowerStats::monitor.allow()?NH::PowerCaution:0)|(Net::station&&Net::wasConnected&&WiFi.status()==WL_CONNECTED?NH::WifiUp:0)|(!strcmp(C5::health(),"ONLINE")?NH::C5Online:0)|(fieldBusy()?NH::FieldBusy:0)|(live?NH::GnssLive:0)|(Nfc::state==Nfc::RESULT?NH::NfcResult:0)|(Nfc::state==Nfc::ERROR||Nfc::rfWarning?NH::NfcFault:0)|(BenchRadio::listening?NH::RadioRx:0)|(BenchRadio::fault?NH::RadioFault:0)|(BenchBle::running?NH::BleActive:0)|(Survey::running?NH::SurveyActive:0)|(peer?NH::PeerFresh:0)|(peer&&!strcmp(C5::peer.version,"v6.7-bridge-safe-candidate")?NH::PeerKnown:0));
  s.c5Failures=uint8_t(C5::beatFailures>255?255:C5::beatFailures);s.surveyCount=uint8_t(Survey::count);evidence.sample(s);
 }
 static void evidenceMeta(Reply& out){out.add("EDGE_EVIDENCE=1 BOOT=%08lX SNAP=%lu COUNT=%u PAGES=%u DROPPED=%lu\n",(unsigned long)evidence.boot,(unsigned long)evidence.generation,evidence.frozenCount,evidence.pages(),(unsigned long)evidence.frozenDropped);}
 static void evidencePageReply(Reply& out,unsigned page){
  if(!evidence.generation||!page||page>evidence.pages()){out.add("ERR evidence snapshot page unavailable\n");return;}
  evidenceMeta(out);out.add("PAGE=%u\n",page);
  for(unsigned i=0;i<NH::EvidenceJournal::PAGE;++i){const auto* r=evidence.pageRow(page,i);if(!r)break;
   out.add("EV|%lu|%llu|%lu|%u|%u|%lu|%lu|%u|%u|%u\n",(unsigned long)r->seq,(unsigned long long)r->ms,(unsigned long)r->heap,unsigned(r->adc),unsigned(r->flags),(unsigned long)r->faults,(unsigned long)r->packets,unsigned(r->satellites),unsigned(r->c5Failures),unsigned(r->surveyCount));}
 }
 static bool startSharedSurvey(uint32_t now){if(remoteSurveyPending||Web::active()||fieldBusy()||!PowerStats::monitor.allow()||ESP.getFreeHeap()<32000||Survey::running)return false;remoteSurvey=false;surveyDetails=false;return Survey::start(now);}
static void surveySnapshot(Reply& out,unsigned page=0){
 out.add("SURVEY_GEN=%lu COUNT=%u RUNNING=%u OBSERVED=%u CLIPPED=%u\n",(unsigned long)Survey::generation,Survey::count,unsigned(Survey::running),unsigned(Survey::observed),unsigned(Survey::table.clipped));
 out.add("STATE=%s\nAGE_MS=%lu\n",Survey::message,(unsigned long)(Survey::observed?millis()-Survey::started:0));
 if(!page)return;
 if(!Survey::observed||Survey::running){out.add("ERR snapshot not ready\n");return;}
 out.add("PAGE=%u\n",page);for(unsigned i=(page-1)*NHLab::PAGE_ROWS;i<Survey::count&&i<page*NHLab::PAGE_ROWS;++i){char row[140];if(NHLab::rowText(Survey::rows[i],row,sizeof row))out.add("%s",row);}
}

static NH::ListScope listScope(bool scoped){using S=NH::ListScope;if(!scoped)return S::Local;
 // Stage 4: Dictionary is no longer a nav mode, so it can't be scoped by nav.mode() below; scope
 // it by the overlay flag instead, same reasoning as every other scope here.
 if(dictOverlay&&nav.mode()==NH::Mode::Standalone)return S::Dictionary;
 if(nav.inMode&&nav.mode()!=NH::Mode::Standalone&&nav.mode()!=NH::Mode::Wexp){switch(nav.mode()){case NH::Mode::Radio:return radioPage==NH::RadioPage::Position?S::Gnss:S::Lora;case NH::Mode::Ble:return S::Ble;case NH::Mode::Network:return consolePage?S::Console:S::Wifi;case NH::Mode::Nfc:return S::Nfc;case NH::Mode::System:return S::System;case NH::Mode::Settings:return S::Settings;default:break;}}
 switch(compatMode){case 5:return S::Bus;case 13:return S::Ble;case 14:return S::Wifi;case 24:return S::Lora;case 26:return S::Wexp;default:return S::Local;}}
static bool listCommands(const char* cmd,Reply& out,bool scoped){
 using K=NH::ListKind;char verb[128];snprintf(verb,sizeof verb,"%s",cmd);unsigned page=1;char* last=strrchr(verb,' ');if(last&&last[1]>='0'&&last[1]<='9'){char* end=nullptr;unsigned long v=strtoul(last+1,&end,10);if(!*end&&v>=1&&v<=999){page=unsigned(v);*last=0;}}
 auto kind=NH::listKind(verb);if(kind==K::None)return false;auto scope=listScope(scoped);bool universal=kind==K::Universal||kind==K::UniversalLong;bool detailed=kind==K::Long||kind==K::AllLong||kind==K::UniversalLong;bool advanced=kind==K::AllLong||universal;unsigned per=detailed?10:20,total=0;
 auto included=[&](const NH::Command& e){return (universal||NH::scopeMatch(scope,e.name))&&(advanced||!NH::advancedCommand(e.name));};for(const auto& e:NH::dictionary)if(included(e))++total;unsigned pages=total?(total+per-1)/per:1;if(page>pages){out.add("ERR page %u/%u\n",page,pages);return true;}out.add("%s / %s %u/%u\n",universal?"UNIVERSAL":NH::scopeName(scope),detailed?"DETAIL":"COMMANDS",page,pages);unsigned i=0;for(const auto& e:NH::dictionary){if(!included(e))continue;unsigned index=i++;if(index<(page-1)*per||index>=page*per)continue;out.add("%s%s%s\n",e.name,*e.alias?" / ":"",e.alias);if(detailed)out.add("  %s\n",e.detail);}if(page<pages)out.add("NEXT: %s %u\n",verb,page+1);out.add("DICT [term] [page] / LS -AL / LS -UL\n");return true;
}
static unsigned dictionaryCount(){unsigned n=sizeof(NH::dictionary)/sizeof(NH::dictionary[0]);for(const auto& e:userAliases.entries)if(*e.name)++n;return n;}
static const NH::UserAliases::Entry* customAt(unsigned i){const unsigned n=sizeof(NH::dictionary)/sizeof(NH::dictionary[0]);if(i<n)return nullptr;i-=n;for(const auto& e:userAliases.entries)if(*e.name){if(!i)return &e;--i;}return nullptr;}
static const char* archiveNotice="";
static void archiveNfc(){
 if(Nfc::state!=Nfc::RESULT||Nfc::operation!=Nfc::READ_TAG||!Nfc::identified||Nfc::rfWarning){archiveNotice="NO COMPLETE READ TO SAVE";dirty=true;return;}
 if(fieldBusy()||Survey::running||Web::active()||Net::joining||Net::pending||BenchRadio::switchEnabled||BenchRadio::fault||C5::phase||!PowerStats::monitor.allow()||ESP.getFreeHeap()<32000){archiveNotice="BUSY / POWER / HEAP GUARD";dirty=true;return;}
 archiveNotice=NHArchive::save();dirty=true;
}
void nfcResult(Reply& out,bool includeNdef){
  out.add("%s\n",Nfc::message);if(Nfc::state==Nfc::RESULT){out.add("UID=%s\nType=%s ATQA=%04X SAK=%02X\nCapacity=%u/%u B\n%s\n",Nfc::uid,Nfc::type,Nfc::atqa,Nfc::sak,Nfc::userBytes,Nfc::totalBytes,Nfc::ndefStatus);if(includeNdef)for(unsigned i=0;i<Nfc::shownCount;i++){const auto& r=Nfc::records[i];out.add("%u TNF=%u type=%s bytes=%u %s%s\n",i+1,r.tnf,r.type,r.bytes,r.preview,r.clipped?" [truncated]":"");}}out.add("RF shutdown warning=%s\nI2C last code=%d attempts=%u\n",Nfc::rfWarning?"YES":"NO",Nfc::lastAck,Nfc::attempts);
}
static bool healthCommand(const char* raw){while(*raw==' ')++raw;return !strncasecmp(raw,"HP",2)&&(raw[2]==0||raw[2]==' ');}
// 21 Dec: the 4CAST card is gone; command()/ageText()/currentNotice() are the Terminal path now.
namespace FourCastUi { const NHWeather::Settings& config(); bool configSaved(); void command(const char* c,uint32_t now); void ageText(char* out,size_t n,uint32_t s); const char* currentNotice(); }
void dispatch(const char* raw,Reply& out,bool scoped=true){
 if(healthCommand(raw)){out.add("ERR health provisioning is USB only\n");return;}
 char cmd[MAX_CMD+1]{};if(strlen(raw)<=MAX_CMD&&NH::normalize(raw,cmd,sizeof cmd)&&listCommands(cmd,out,scoped)){++commands;dirty=true;return;}if(strlen(raw)>MAX_CMD||!NH::normalize(raw,cmd,sizeof cmd)||!NH::expand(cmd,sizeof cmd)||!userAliases.resolve(cmd,sizeof cmd)){out.add("ERR command length or invalid ASCII\n");return;}
 if(healthCommand(cmd)){out.add("ERR health provisioning is USB only\n");return;}
 // Compatibility selection is logical only; never silently activate drivers.
 if(scoped){
  char original[MAX_CMD+1]{};NH::normalize(raw,original,sizeof original);
  if(!strcmp(original,"WEXP")||!strcmp(original,"C5 BRIDGE")||!strcmp(original,"ESP32-C5 BRIDGE"))snprintf(cmd,sizeof cmd,"MODE WEXP");
  if(compatMode==26&&!choosingMode){if(!strcmp(original,"LS")||!strcmp(original,"COMMANDS"))snprintf(cmd,sizeof cmd,"C5 COMMANDS");}
  if(!strncmp(cmd,"LOCAL ",6)){dispatch(cmd+6,out,false);return;}
  if(!strcmp(cmd,"MODE")){choosingMode=true;out.add("Select mode:\n");for(unsigned i=0;i<26;++i)if(NH::compatModes[i].selectable)out.add("%u. %s\n",i+1,i==25?"ESP32-C5 BRIDGE":NH::compatModes[i].name);out.add("Mode Number > (or M <name>)\n");return;}
  if(!choosingMode&&compatMode==26&&!strcmp(cmd,"HOST")){out.add("C5 gateway: 10.0.0.92:2323\n");return;}
  if(!strcmp(cmd,"MODE STATUS")){out.add("%u. %s / %s\n",compatMode,NH::compatModes[compatMode-1].name,NH::compatModes[compatMode-1].availability);return;}
  bool explicitMode=!strncmp(cmd,"MODE ",5)||!strcmp(cmd,"EXIT");
  unsigned requested=explicitMode?(!strcmp(cmd,"EXIT")?1:NH::compatNumber(cmd+5)):(choosingMode?NH::compatNumber(cmd):0);
  if(explicitMode||choosingMode){choosingMode=false;if(!requested){out.add("ERR mode must be 1-26 or exact name\n");return;}
   if(!NH::compatModes[requested-1].selectable){out.add("ERR %s not integrated; mode unchanged\n",NH::compatModes[requested-1].name);return;}
   if(fieldBusy()||Net::input||Web::active()||(C5::phase&&!C5::automatic)){out.add("BUSY; complete/cancel active session before switching mode\n");return;}
   compatMode=requested;dirty=true;out.add("Mode changed to %s\n%s\n",NH::compatModes[requested-1].name,NH::compatModes[requested-1].availability);return;
  }
  choosingMode=false;
  const char* mapped=NH::scopedDiagnostic(compatMode,cmd);if(mapped!=cmd)snprintf(cmd,sizeof cmd,"%s",mapped);
 }
 auto is=[&](const char* s){return strcmp(cmd,s)==0;};
 if(is("MESH STATUS")){out.add("MESHCORE=%s\nPROFILE=%s\nTX=%s\nRX=%lu TX_COUNT=%lu FAIL=%lu BLOCKED=%lu\nCONTACTS=%u INBOX=%u\nUTC=%lu\n",NHMesh::active()?"ACTIVE":"IDLE",NHMesh::lab?"LAB 915 / BW500":"BOSTON 910.525 / BW62.5",NHMesh::policy.allowed(millis())?"ARMED":"LOCKED",(unsigned long)NHMesh::rxCount,(unsigned long)NHMesh::txCount,(unsigned long)NHMesh::failCount,(unsigned long)NHMesh::blocked,NHMesh::contacts(),NHMesh::count,(unsigned long)NHMesh::clockSource.getCurrentTime());return;}
 if(!strncmp(cmd,"MESH TIME ",10)){char* end=nullptr;unsigned long t=strtoul(cmd+10,&end,10);if(fieldBusy()||!end||*end||t<1704067200ul||t>2147483647ul){out.add("ERR idle required; MESH TIME <UTC epoch seconds>\n");return;}NHMesh::clockSource.setCurrentTime(uint32_t(t));out.add("Mesh clock set / volatile until reboot\n");return;}
 if(is("LORA STOP")&&NHMesh::active()){out.add("ERR MeshCore owns radio; exit module or FIELD CANCEL\n");return;}
 // Do not show arbitrary input (e.g. accidentally pasted credentials) on the LCD.
 const char* label="COMMAND";
 const char* known[]={"HELP","PING","VERSION","INFO","SYSTEM","MEMORY","UPTIME","POWER","NETINFO","CAPS","BUS INFO","C5 INFO","NFC INFO","NFC SCAN","NFC STATUS","NFC NDEF","NFC CANCEL","DISPLAY STATUS","WEB STATUS","MARKET STATUS","TAPE","CONNECT","STATUS","DICT","ALIASES","CLEAR","ZT","ZT STATUS","ZT HELP","ARCHIVE STATUS","ARCHIVE SAVE","ARCHIVE STORAGE"};
 for(const auto* k:known)if(is(k)){label=k;break;}
 if(NH::weatherRequest(cmd))label="4CAST";else if(!strncmp(cmd,"HEX ",4))label="HEX";else if(!strncmp(cmd,"DEC ",4))label="DEC";
 snprintf(lastCommand,sizeof lastCommand,"%s",label);++commands;dirty=true;
 if(is("HELP")&&scoped&&compatMode==13)out.add("BLUETOOTH / existing bench subset\nSCAN passive discovery / STATUS / STOP\nM modes / D BLE dictionary / LOCAL STATUS\n");
 else if(is("HELP")&&scoped&&compatMode==24)out.add("LORA / existing bench subset\nINIT / RX / STATUS / STOP\nD LORA dictionary / M modes\nNo automatic TX; physical guard retained.\n");
 else if(is("HELP")&&scoped&&compatMode==26)out.add("ESP32-C5 BRIDGE / framed terminal\nP PING / V VERSION / S STATUS / I INFO\nLS: local mode list / COMMANDS: remote inventory\nC CONNECT S3 / LOCAL STATUS\nNETINFO MEMORY UPTIME CHANNEL TIME CAPS\nHOST / WIFI HELP / WIFI SCAN24 / WIFI SCAN5\nM modes / D C5 dictionary / WC cancel\nArrows scroll; Fn up/down history; ESC twice home\nFn+C: live health/peer dashboard (ESC or Fn+C back)\n4CAST [ZIP] / 4C [ZIP]\nRemote commands limited to supported diagnostics.\n");
 else if(is("HELP"))out.add("NIGHT HERON / SHARED COMMANDS\nM MODE / M 26 / MS MODE STATUS / EXIT\nC CONNECT  S STATUS  V VERSION\nP PING  H HELP  D DICT  A ALIASES\nD 2 = next dictionary page\nD NFC / D NFC 2 = search pages\nWP WEXP PING / WS STATUS / WV VERSION\nWR RESULT / WC CANCEL\nFn+T: console in every module\nFn+D: dictionary/alias browser (Standalone)\nArrows scroll/cursor; Fn up/down history\n4CAST [ZIP] / 4C [ZIP] direct to NEXUS\nPhysical instrument guards unchanged.\n");
 else if(is("DICT")||!strncmp(cmd,"DICT ",5)||is("ALIASES")){
  char term[MAX_CMD+1]{};unsigned page=1,total=0;bool aliases=is("ALIASES");
  if(!aliases&&!NH::dictionaryQuery(!strncmp(cmd,"DICT ",5)?cmd+5:"",term,sizeof term,page)){out.add("ERR DICT [term] [page]\n");return;}
  if(aliases){out.add("? = HELP; MAN = DICT\nWEXP C/S/V/P/I = scoped verbs\n");for(const auto& e:NH::dictionary)if(*e.alias)out.add("%s = %s\n",e.alias,e.name);return;}
  for(const auto& e:NH::dictionary)if(NH::dictionaryMatch(e,term))++total;
  constexpr unsigned per=7;unsigned pages=(total+per-1)/per;
  if(!total){out.add("No dictionary matches\n");return;}if(page>pages){out.add("ERR page %u/%u\n",page,pages);return;}
  out.add("DICT %s %u/%u (%u)\n",term,page,pages,total);unsigned i=0;
  for(const auto& e:NH::dictionary)if(NH::dictionaryMatch(e,term)){if(i>=per*(page-1)&&i<per*page)out.add("%s%s%s\n  %s\n",e.name,*e.alias?" / ":"",e.alias,e.detail);++i;}
  if(page<pages)out.add("Next: D%s%s %u\n",*term?" ":"",term,page+1);
 }
 else if(is("ALIAS")||is("ALIAS LIST")||!strncmp(cmd,"ALIAS LIST ",11)){unsigned page=1;if(!strncmp(cmd,"ALIAS LIST ",11)){char* end=nullptr;unsigned long v=strtoul(cmd+11,&end,10);if(*end||v<1||v>4){out.add("ERR ALIAS LIST 1-4\n");return;}page=v;}unsigned n=0;for(const auto& e:userAliases.entries)if(*e.name){if(n>=(page-1)*8&&n<page*8)out.add("%s = %s\n",e.name,e.target);++n;}out.add("%u/%u custom / page %u. ALIAS SET name command / ALIAS DEL name\n",n,NH::UserAliases::CAP,page);}
 else if(!strncmp(cmd,"ALIAS SET ",10)||!strncmp(cmd,"ALIAS DEL ",10)){
  if(fieldBusy()||Survey::running||Net::joining){out.add("BUSY; alias save deferred\n");return;}static NH::UserAliases draft;draft=userAliases;char* name=cmd+10;char* target=strchr(name,' ');bool ok=false;
  if(!strncmp(cmd,"ALIAS SET ",10)&&target){*target++=0;char canonical[128];snprintf(canonical,sizeof canonical,"%s",target);if(NH::expand(canonical,sizeof canonical))ok=draft.set(name,canonical);}else if(!target)ok=draft.del(name);
  if(!ok)out.add("ERR alias invalid, reserved, full or not found\n");else if(!memcmp(&draft,&userAliases,sizeof draft))out.add("Alias unchanged\n");else if(!aliasStore(draft))out.add("ERR alias save failed / power guard\n");else{userAliases=draft;out.add("Alias saved\n");}}
 else if(is("FAULTS")){auto& f=PowerStats::faults;out.add("RAM faults=%u overwritten=%lu; UDP best effort\n",f.count,(unsigned long)f.dropped);unsigned start=f.count>20?f.count-20:0;for(unsigned j=start;j<f.count;++j){const auto& e=f.at(j);out.add("%lu %lu ms C%u %u mV D%lu\n",(unsigned long)e.seq,(unsigned long)e.ms,e.code,e.mv,(unsigned long)e.detail);}}
 else if(is("SELFTEST")){out.add("Passive snapshot (no bus or RF probe)\nDISPLAY=%s HEAP=%lu\nADC=%d mV GUARD=%s\nNFC=%s\nC5=%s\n",displayOK?"READY":"UNKNOWN",(unsigned long)ESP.getFreeHeap(),PowerStats::mv,PowerStats::monitor.allow()?"NORMAL":"CAUTION",Nfc::message,C5::health());}
 else if(is("CONNECT")){
  if(fieldBusy()||Survey::running||!PowerStats::monitor.allow()||Net::input||Net::pending||Web::active()){out.add("BUSY; finish field or network session first\n");return;}
  if(Net::bootHold){out.add("ERR brownout hold; use physical R in NETWORK after checking power\n");return;}
  if(!Net::savedOK){out.add("ERR no saved Wi-Fi; NETWORK W to configure\n");return;}
  Net::resume();out.add("S3 Wi-Fi: %s\nC5 route: %s\nPoll S or WS; association is asynchronous.\n",Net::status,C5::health());
 }
 else if(is("STATUS")){out.add("LOCAL CLI: READY\nUSB CLI: READY at 115200\nCommands: %lu\n",(unsigned long)commands);if(usbSeen)out.add("Last USB command %lu s ago\n",(unsigned long)((millis()-lastUsb)/1000));else out.add("No USB command observed since boot\n");out.add("NFC: %s\nWi-Fi: %s\nWeb: %s\n",Nfc::message,Net::status,Web::active()?"ON":"OFF");}
 else if(is("CLEAR"))out.add("Local keyboard: CLS clears screen and history.\n");
 else if(is("LAB CONTRACT")){out.add("CONTRACT=%s\nFIRMWARE=%s\nPROTOCOL=CLI4\nDISPLAY=240x135\nMODULES=%u\nSURVEY_PAGE_ROWS=8\nEDGE_EVIDENCE=1\nEDGE_FIRMWARE=%s\n",NHLab::ID,NHLab::VERSION,NHLab::COUNT,NH::EDGE_VERSION);for(unsigned i=0;i<NHLab::COUNT;++i)out.add("%02u|%s|%s\n",i+1,NHLab::modules[i].id,NHLab::modules[i].title);}
 else if(is("LAB EVIDENCE STATUS")){out.add("EDGE_EVIDENCE=1 LIVE_COUNT=%u LIVE_DROPPED=%lu\n",evidence.count,(unsigned long)evidence.dropped);evidenceMeta(out);}
 else if(is("LAB EVIDENCE SNAPSHOT")){evidence.capture();evidenceMeta(out);}
 else if(!strncmp(cmd,"LAB EVIDENCE PAGE ",18)){unsigned page=0;if(!NH::evidencePage(cmd+18,page))out.add("ERR evidence page 1-8\n");else evidencePageReply(out,page);}
 else if(is("ARCHIVE STATUS"))out.add("STATE=%s LAST_VERIFIED=%s ERROR=%s\n",NH::archiveStateName(archive.last),archive.lastPath[0]?archive.lastPath:"-",archive.lastError[0]?archive.lastError:"-");
 else if(is("ARCHIVE SAVE")){
  if(fieldBusy()||!PowerStats::monitor.allow()){archive.last=NH::ArchiveState::Busy;out.add("ERR archive busy; another instrument owns the shared bus\n");}
  else{archive.save(evidence);out.add("STATE=%s LAST_VERIFIED=%s ERROR=%s\n",NH::archiveStateName(archive.last),archive.lastPath[0]?archive.lastPath:"-",archive.lastError[0]?archive.lastError:"-");}
 }
 else if(is("ARCHIVE STORAGE")){
  if(fieldBusy()||!PowerStats::monitor.allow())out.add("ERR archive busy; another instrument owns the shared bus\n");
  else{uint64_t total=0,used=0;if(archive.storage(total,used))out.add("TOTAL=%llu USED=%llu FREE=%llu\n",(unsigned long long)total,(unsigned long long)used,(unsigned long long)(total-used));else out.add("ERR SD MOUNT FAILED\n");}
 }
 else if(is("LAB STATUS")){const auto state=nav.state(millis());out.add("CONTRACT=%s\nVIEW=%s\nMODULE=%s\nFIELD_BUSY=%u\nSURVEY_RUNNING=%u\n",NHLab::ID,state==NH::Screen::Boot?"BOOT":state==NH::Screen::Idle?"IDLE":commandOverlay?"TERMINAL":nav.inMode?"INSTRUMENT":"CAROUSEL",NHLab::modules[nav.selected].id,unsigned(fieldBusy()),unsigned(Survey::running));if(deck.extra)out.add("LOCAL_CARD=%s\nLOCAL_VIEW=%s\n",NH::extraNames[deck.extra-1],deck.open?"OPEN":"SELECTED");}
 else if(is("SURVEY STATUS"))surveySnapshot(out);
 else if(is("SURVEY START")){if(startSharedSurvey(millis()))out.add("SURVEY STARTED\n");else out.add("ERR survey not started / power, link or busy guard\n");surveySnapshot(out);}
 else if(is("SURVEY CANCEL")){Survey::stop();surveySnapshot(out);}
 else if(!strncmp(cmd,"SURVEY PAGE ",12)){unsigned page=0;if(!NHLab::pageNumber(cmd+12,page))out.add("ERR page 1-4\n");else surveySnapshot(out,page);}
 else if(is("BUILD"))out.add("Unified %s; CLI4 USB protocol; PHOSPHOR NH-CORE-03 power candidate; NH-MESH v1 client\n",NH::EDGE_VERSION);
 else if(is("VERSION"))out.add("Night Heron ADV %s / CLI4\n",NH::EDGE_VERSION);
 else if(is("PING"))out.add("PONG\n");
 else if(is("CHRONOS"))out.add("MONOTONIC_US=%llu\nC5_LAST_MS=%lu\nC5_FRAME=%s\nClock is boot-relative; not UTC or exchange latency.\n",(unsigned long long)esp_timer_get_time(),(unsigned long)C5::elapsed,C5::frame.done?"COMPLETE":"UNVERIFIED");
 else if(is("FIELD STATUS")){out.add("FIELD=%s\nWi-Fi restore=%s\nNFC=%s\nBLE=%s\nLORA=%s\nGNSS=%s\n",pendingField!=FieldOp::None?"QUEUED":fieldActive()?"ACTIVE":"IDLE",restoreWifi?"YES":"NO",Nfc::message,BenchBle::status,BenchRadio::status,BenchGps::status);}
 else if(is("FIELD CANCEL")){fieldCancel();out.add("Field session cancelled; Wi-Fi recovery follows.\n");}
 else if(is("HEALTH")){out.add("HEALTH_PUSH=%s\n",healthPush.status);out.add("RESET=%d\nHEAP_FREE=%lu\nNFC_SAFETY_HOLD=%s\nNFC_ARMED=%s\nNFC=%s\nBLE=%s\nLORA=%s\nGNSS=%s\nC5=%s\n",(int)esp_reset_reason(),(unsigned long)ESP.getFreeHeap(),nfcGuard.restricted?"YES":"NO",nfcGuard.available(millis())?"YES":"NO",Nfc::message,BenchBle::status,BenchRadio::status,BenchGps::status,C5::health());}
 else if(is("INFO")||is("SYSTEM")){esp_chip_info_t info{};esp_chip_info(&info);out.add("ESP32-S3 cores=%u revision=%u CPU=%u MHz\nIDF=%s\nFlash=%lu bytes reset=%d\n",(unsigned)info.cores,(unsigned)info.revision,(unsigned)ESP.getCpuFreqMHz(),esp_get_idf_version(),(unsigned long)ESP.getFlashChipSize(),(int)esp_reset_reason());const esp_partition_t* p=esp_ota_get_running_partition();if(p)out.add("App partition=%s size=%lu bytes\n",p->label,(unsigned long)p->size);}
 else if(is("MEMORY")){constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;out.add("Internal 8-bit heap free=%lu min=%lu largest=%lu bytes\nLoop stack watermark=%lu bytes (IDF)\n",(unsigned long)heap_caps_get_free_size(caps),(unsigned long)heap_caps_get_minimum_free_size(caps),(unsigned long)heap_caps_get_largest_free_block(caps),(unsigned long)uxTaskGetStackHighWaterMark(nullptr));}
 else if(is("UPTIME"))out.add("%llu s\n",(unsigned long long)(esp_timer_get_time()/1000000));
 else if(is("POWER")||is("POWER STATUS")){
  out.add("POWER_MODE=%s / PHYSICAL PANEL E N C\n",ecoMode?"ECO":"NORMAL");
  if(!fieldBusy()&&!Survey::running)PowerStats::readings(millis());char up[32];NH::uptimeText(uint64_t(esp_timer_get_time()/1000000),up,sizeof up);
  if(PowerStats::batteryPercent>=0)out.add("BATTERY_PCT=%d (estimate)\n",PowerStats::batteryPercent);else out.add("BATTERY_PCT=N/A\n");out.add("UPTIME=%s\nCHARGE=%s\n",up,NH::chargeText(PowerStats::charge));if(PowerStats::vbus>=0)out.add("VBUS_MV=%d\n",PowerStats::vbus);else out.add("VBUS_MV=N/A\n");if(PowerStats::cpu[0]>=0&&PowerStats::cpu[1]>=0)out.add("CPU0_PCT=%d CPU1_PCT=%d\n",PowerStats::cpu[0],PowerStats::cpu[1]);else out.add("CPU0_PCT=N/A CPU1_PCT=N/A\n");out.add("CPU_MHZ=%u\n",(unsigned)ESP.getCpuFreqMHz());if(std::isfinite(PowerStats::temp))out.add("CHIP_TEMP_C=%.1f (estimate)\n",PowerStats::temp);else out.add("CHIP_TEMP_C=N/A\n");
  out.add("ADC estimate: %d mV; USB/switch affects reading\n",PowerStats::mv);out.add("RESET=%d HEAP=%lu MIN_HEAP=%lu LARGEST=%lu\n",(int)esp_reset_reason(),(unsigned long)ESP.getFreeHeap(),(unsigned long)ESP.getMinFreeHeap(),(unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
  if(PowerStats::count)out.add("MIN=%d MAX=%d SPAN=%d mV N=%lu\n",PowerStats::lo,PowerStats::hi,PowerStats::hi-PowerStats::lo,(unsigned long)PowerStats::count);
  else out.add("MIN=N/A MAX=N/A SPAN=N/A N=0\n");out.add("AVG=%d DELTA=%d SD=%.1f mV GUARD=%s INTERVENTIONS=%lu\n",PowerStats::monitor.average,PowerStats::monitor.lastDelta,PowerStats::count>1?sqrtf(PowerStats::monitor.m2/(PowerStats::count-1)):0.0f,PowerStats::monitor.allow()?"NORMAL":"CAUTION",(unsigned long)PowerStats::monitor.interventions);
 }
 else if(is("NETINFO")){out.add("Wi-Fi: %s\nProfile: %s\nC5 direct: %s\n",Net::status,Net::profileState(),C5::health());if(Net::station&&WiFi.status()==WL_CONNECTED)out.add("IP: %s RSSI: %d dBm\n",WiFi.localIP().toString().c_str(),WiFi.RSSI());}
 else if(is("WEB STATUS"))out.add("Local web: %s; LAN or isolated AP, physical controls only\n",Web::active()?"ON":"OFF");
 else if(is("CAPS"))out.add("LOCAL: keyboard + USB CLI, SYSTEM, POWER, NFC-A read + test NDEF write/emu, HEX/DEC\nDISPLAY: 11-card local carousel, 8 shared modules, configurable boot and idle, key wake\nNETWORK: saved STA / reconnect / local LAN console\nC5: background PING + bounded diagnostics + NH-MESH v1 (Zigbee/Thread via v8 mesh C5 images; ZT HELP)\nDESKTOP: MARKET, NEWS, FLOW, FILES, CLOUD, OBS\nBENCH: BLE passive scan, LoRa P2P RX/TX bench, MeshCore local chat, GNSS GGA/RMC/GSV, NFC-A test sessions\nFIELD: one bounded session; S3 Wi-Fi quiet then resume\n");
 else if(is("BUS INFO"))out.add("Grove I2C SDA=2 SCL=1 100kHz NFC=0x50; explicit NFC sessions\n");
 else if(is("C5 INFO"))out.add("C5 endpoint: 10.0.0.92:2323\nWi-Fi: %s\nHeartbeat: %s\nLast verified RTT: %lu ms; failures: %u\nLast: %s / %s\nWhy: %s | Beat: %s\nCommands: C5 PING, STATUS, MEMORY, VERSION, NETINFO, UPTIME, CHANNEL, CAPS, TIME, BRIDGE STATUS, C5 REMOTE INFO, C5 COMMANDS\nC5 RESULT | C5 CANCEL\n",Net::status,C5::health(),(unsigned long)C5::heartbeatMs,C5::beatFailures,C5::last,C5::status,C5::why[0]?C5::why:"-",C5::beatWhy[0]?C5::beatWhy:"-");
 else if(is("C5 PEER")){uint32_t now=millis();out.add("PEER=%s\nVERSION=%s\nAGE_MS=",C5::peer.state(now),C5::peer.seen?C5::peer.version:"N/A");if(C5::peer.seen)out.add("%lu\n",(unsigned long)(now-C5::peer.observedAt));else out.add("N/A\n");out.add("HEARTBEAT=%s\nIdentity is a framed observation, not authentication.\n",C5::health());}
 else if(is("C5 RESULT")||is("C5 RESULT 1")||is("C5 RESULT 2")||is("C5 RESULT 3")){unsigned page=is("C5 RESULT 2")?1:is("C5 RESULT 3")?2:0;out.add("%s: %s (%lu ms)\n",C5::last,C5::status,(unsigned long)C5::elapsed);if(C5::why[0])out.add("WHY: %s\n",C5::why);if(C5::frame.stray[0]&&!C5::frame.done)out.add("STRAY: %s\n",C5::frame.stray);if(C5::frame.done){unsigned offset=page*1400;out.add("Page %u/3; %u retained bytes%s\n",page+1,C5::frame.used,C5::frame.truncated?" / TRUNCATED":"");if(offset<C5::frame.used){unsigned limit=offset+1400;if(limit>C5::frame.used)limit=C5::frame.used;out.add("| ");for(unsigned i=offset;i<limit;++i){char c=C5::frame.text[i];out.add("%c",c);if(c=='\n'&&i+4<limit&&!strncmp(C5::frame.text+i+1,"NH> ",4))out.add("| ");}out.add("\n");}}}
 else if(is("C5 CANCEL")){if(Survey::running){Survey::stop();out.add("%s\n",Survey::message);}else{C5::cancel();out.add("%s\n",C5::status);}}
 else if(NH::weatherRequest(cmd)){
  // 21 Dec: no more 4CAST card: HOST/ZIP/UNITS/REFRESH/STATUS run here, same gateway client and
  // config as before (FourCastUi::command/config), one foreground request per explicit REFRESH.
  if(cmd[5])FourCastUi::command(cmd+6,millis());
  const auto& c=FourCastUi::config();const auto& v=wx.view;uint32_t now=millis();
  out.add("NEXUS %s / ZIP %s / %c / config %s\n",c.host[0]?c.host:"NOT SET",c.zip,c.units,FourCastUi::configSaved()?"SAVED":"NOT SAVED");
  if(v.valid){char age[10];FourCastUi::ageText(age,sizeof age,v.ageSeconds(now));out.add("%s: %d%c, %s (%s, upd %s ago)\n",v.place,v.temp,v.units,v.sky,v.old(now)?"STALE":"FRESH",age);}
  else out.add("No forecast loaded\n");
  out.add("%s\n",FourCastUi::currentNotice());
 }
 else if(!strncmp(cmd,"C5 ",3)&&NH::weatherRequest(cmd+3)){
  char weather[16]{};const char* arg=!strncmp(cmd,"C5 ",3)?cmd+3:cmd;
  if(!NH::makeWeatherRequest(arg,weather,sizeof weather)){out.add("ERR usage: 4CAST [5-digit US ZIP]\n");return;}
  if(fieldBusy()||Survey::running||Net::joining||Net::input||Net::pending||!PowerStats::monitor.allow()){out.add("BUSY / field or network session; retry when ready\n");return;}
  if(C5::phase&&!C5::automatic){out.add("BUSY C5; use C5 RESULT\n");return;}
  if(C5::automatic)C5::yieldHeartbeat();
  if(C5::start(weather))out.add("C5 request started; poll C5 RESULT\n");else out.add("ERR %s\n",C5::status);
 }
 else if(!strncmp(cmd,"C5 ",3)){if(Survey::running){out.add("BUSY local scan\n");return;}const char* arg=is("C5 REMOTE INFO")?"INFO":cmd+3;if(!NH::allowedC5(arg))out.add("ERR unsupported C5 diagnostic\n");else if(C5::phase&&!C5::automatic)out.add("BUSY C5; use C5 RESULT\n");else if((!C5::automatic||(C5::yieldHeartbeat(),true))&&C5::start(arg))out.add("C5 request started; poll C5 RESULT\n");else out.add("ERR %s\n",C5::status);}
 else if(is("DISPLAY STATUS"))out.add("Boot art=%u s; idle=%u s; brightness=%u/10; idle=off; startup=launcher; geometry=%s\n",settings.bootSeconds,settings.idleSeconds,settings.brightness,displayOK?"240x135":"unexpected");
 else if(is("NFC PROBE")){
  if(competingNfc()||!PowerStats::monitor.allow()){out.add("BUSY; stop other instruments or LAN console first\n");return;}
  for(uint32_t hz: {100000u,400000u}){Wire.end();if(Wire.begin(2,1,hz)){Wire.setTimeOut(25);for(unsigned i=0;i<3;++i){Wire.beginTransmission(0x50);out.add("Grove G2/G1 %lu Hz probe %u: code=%u\n",(unsigned long)hz,i+1,(unsigned)Wire.endTransmission());delay(20);}Wire.end();}else out.add("Grove Wire begin failed\n");}
  out.add("Internal bus SDA=%d SCL=%d\n",m5::In_I2C.getSDA(),m5::In_I2C.getSCL());
  if(m5::In_I2C.getSDA()==8&&m5::In_I2C.getSCL()==9)out.add("Cap G8/G9 0x50: %s; 0x43: %s\n",m5::In_I2C.scanID(0x50,100000)?"ACK":"NO ACK",m5::In_I2C.scanID(0x43,100000)?"ACK":"NO ACK");
  out.add("Code 0=ACK; 2=NACK/fail; 5=timeout; 4=other error\n");
 }
 else if(is("BLE SCAN")){if(BenchBle::fault){out.add("ERR BLE fault; reboot required\n");return;}queueField(out,FieldOp::Ble);}
 else if(is("BLE CANCEL")){if(pendingField==FieldOp::Ble)pendingField=FieldOp::None;BenchBle::cancel();out.add("%s\n",BenchBle::status);}
 else if(is("BLE STATUS")){
  BenchBle::Entry snapshot[16];unsigned count,reports;bool full;portENTER_CRITICAL(&BenchBle::mux);count=BenchBle::count;reports=BenchBle::reports;full=BenchBle::full;memcpy(snapshot,BenchBle::entries,count*sizeof(snapshot[0]));portEXIT_CRITICAL(&BenchBle::mux);
  out.add("%s; %u stored / %u reports%s\n",BenchBle::status,count,reports,full?" / TABLE FULL":"");for(unsigned i=0;i<count;++i)out.add("%u %d dBm %s\n",i+1,snapshot[i].rssi,snapshot[i].name[0]?snapshot[i].name:"(unnamed)");
 }
 else if(!strncmp(cmd,"LORA CONFIG ",12)){
  if(fieldBusy()||BenchRadio::fault){out.add("ERR field busy or radio fault; stop or reboot first\n");return;}
  NH::RadioProfile next;if(!next.parse(cmd+12)){out.add("ERR use LORA CONFIG 915000 125 9 7 12 (kHz BW SF CR sync)\n");return;}
  BenchRadio::profile=next;BenchRadio::ready=false;BenchRadio::txGuard.clear();out.add("Profile changed; next INIT/RX applies it. TX disarmed.\n");
 }
 else if(!strncmp(cmd,"LORA TEXT ",10)||!strncmp(cmd,"LORA TX ",8)){
  if(!fieldReady(out))return;
  if(BenchRadio::fault||!BenchRadio::profile.txProfile()){out.add("ERR TX requires 902500-922500 kHz, BW500, SF7-10; 2 dBm bench only\n");return;}
  size_t len=0;if(!strncmp(cmd,"LORA TEXT ",10)){const char* t=!strncasecmp(raw,"LORA TEXT ",10)?raw+10:!strncasecmp(raw,"LMSG ",5)?raw+5:cmd+10;len=strlen(t);if(len>sizeof BenchRadio::txData)len=0;for(size_t i=0;i<len;++i)if((unsigned char)t[i]<32||(unsigned char)t[i]>126){len=0;break;}if(len)memcpy(BenchRadio::txData,t,len);}else len=NH::decodePayload(cmd+8,BenchRadio::txData,sizeof BenchRadio::txData);
  if(!len){out.add("ERR payload 1-56 bytes (ASCII text or hex)\n");return;}
  if(!BenchRadio::txGuard.consume(millis())){out.add("ERR TX not armed; open RADIO / TEXT, Enter to arm (one packet/30s, 10s minimum interval)\n");return;}
  BenchRadio::txLen=len;if(!queueField(out,FieldOp::LoRaTx))BenchRadio::txLen=0;
 }
 else if(is("LORA PACKET")){
  if(!BenchRadio::packets){out.add("No received packet in current RX session\n");return;}
  out.add("LAST_RX_BYTES=%u RSSI=%.1f SNR=%.1f\nPACKET_SEQ=%lu\nHEX=",BenchRadio::lastBytes,BenchRadio::rssi,BenchRadio::snr,(unsigned long)BenchRadio::packets);for(unsigned i=0;i<BenchRadio::lastBytes;++i)out.add("%02X",BenchRadio::payload[i]);out.add("\nTEXT=");for(unsigned i=0;i<BenchRadio::lastBytes;++i){unsigned char c=BenchRadio::payload[i];out.add("%c",c>=32&&c<=126?c:'.');}out.add("\n");
 }
 else if(is("LORA INIT")||is("LORA RX")||is("LORA STOP")||is("LORA STATUS")){
  if(is("LORA INIT")||is("LORA RX")){if(BenchRadio::fault){out.add("ERR radio shutdown fault; reboot required\n");return;}queueField(out,is("LORA INIT")?FieldOp::LoRaInit:FieldOp::LoRaRx);return;}
  if(is("LORA STOP")){if(pendingField==FieldOp::LoRaRx||pendingField==FieldOp::LoRaInit||pendingField==FieldOp::LoRaTx)pendingField=FieldOp::None;BenchRadio::txGuard.clear();BenchRadio::txLen=0;if(BenchRadio::active()||BenchRadio::switchEnabled)BenchRadio::stop();}
  auto& p=BenchRadio::profile;out.add("%s; code=%d\nCAP=%s\nFREQ_KHZ=%u BW_KHZ=%u SF=%u CR=4/%u SYNC=%02X TX_DBM=2\nRX packets=%lu errors=%lu last bytes=%u last error=%d\nTX completed=%lu ARM=%s\n",BenchRadio::status,BenchRadio::code,!BenchRadio::attempted?"UNPROBED":BenchRadio::expander?"U214 IOE":"NO IOE; LEGACY CANDIDATE",p.khz,p.bw,p.sf,p.cr,p.sync,(unsigned long)BenchRadio::packets,(unsigned long)BenchRadio::rxErrors,BenchRadio::lastBytes,BenchRadio::lastRxError,(unsigned long)BenchRadio::txCount,BenchRadio::txGuard.available(millis())?"READY":"LOCKED");out.add("RX_ELAPSED_MS=%lu\n",(unsigned long)(BenchRadio::listening?millis()-BenchRadio::startAt:BenchRadio::rxElapsed));if(BenchRadio::listening&&BenchRadio::signalSamples)out.add("LIVE_RSSI=%.1f dBm samples=%lu\n",BenchRadio::liveRssi,(unsigned long)BenchRadio::signalSamples);if(BenchRadio::packets)out.add("RSSI=%.1f dBm SNR=%.1f dB\n",BenchRadio::rssi,BenchRadio::snr);else out.add("RSSI=N/A SNR=N/A (no packet)\n");
 }
 else if(is("GPS START")||is("GPS STATUS")||is("GPS STOP")){
  if(is("GPS START")){queueField(out,FieldOp::Gps);return;}
  if(is("GPS STOP")){if(pendingField==FieldOp::Gps)pendingField=FieldOp::None;BenchGps::stop();}
  const auto& f=BenchGps::fix;uint32_t now=millis();out.add("%s UART1 RX15 115200\nBytes=%lu valid NMEA=%lu rejected=%lu\nFIX=%s quality=%u satellites=%u\n",BenchGps::status,(unsigned long)BenchGps::bytes,(unsigned long)BenchGps::valid,(unsigned long)BenchGps::bad,BenchGps::active&&f.fresh(now)?"LIVE":f.valid?"STALE":"NONE",f.quality,f.satellites);
  if(f.valid)out.add("LAT=%.6f LON=%.6f AGE_MS=%lu UTC=%s\n",f.lat,f.lon,(unsigned long)(now-f.at),f.utc);else if(BenchGps::hasLastFix){const auto& old=BenchGps::lastFix;out.add("LAST_FIX=STALE LAT=%.6f LON=%.6f AGE_MS=%lu\n",old.lat,old.lon,(unsigned long)(now-old.at));}if(f.cn0Seen&&now-f.cn0At<=5000)out.add("GSV_LAST_MAX_CN0=%u dB-Hz (%u satellites in last sentence)\n",f.cn0Max,f.cn0Count);if(f.hasHdop)out.add("HDOP=%.2f\n",f.hdop);if(f.hasAlt)out.add("ALT_M=%.1f\n",f.alt);if(BenchGps::active&&f.motionFresh(now))out.add("SPEED_KMH=%.2f COURSE_DEG=%.1f DATE_DDMMYY=%s\n",f.speedKnots*1.852,f.course,f.date);if(f.viewAt&&now-f.viewAt<=5000)out.add("LAST_GSV_IN_VIEW=%u (one talker)\n",f.inView);if(BenchGps::firstFix)out.add("TTFF_MS=%lu\n",(unsigned long)(BenchGps::firstFix-1));else out.add("TTFF_MS=N/A\n");
 }
 else if(is("NFC INFO"))out.add("ST25R3916 NFC-A Grove 0x50; READ, blank NTAG213 test write, original test emu\n");
 else if(is("NFC WRITE TEST")||is("NFC EMU TEST")){
  beginNfc(out,is("NFC WRITE TEST")?Nfc::WRITE_TEST:Nfc::EMU_TEST);
 }
 else if(is("NFC SCAN")){archiveNotice="";beginNfc(out);}
 else if(is("NFC CANCEL")){if(pendingField==FieldOp::NfcRead||pendingField==FieldOp::NfcWrite||pendingField==FieldOp::NfcEmu)pendingField=FieldOp::None;nfcGuard.clear();Nfc::leave();out.add("NFC session closed; RF shutdown warning=%s\n",Nfc::rfWarning?"YES":"NO");}
 else if(is("NFC STATUS")||is("NFC NDEF")){
  if(pendingField==FieldOp::NfcRead||pendingField==FieldOp::NfcWrite||pendingField==FieldOp::NfcEmu){out.add("NFC QUEUED; poll again\n");return;}
  nfcResult(out,is("NFC NDEF"));
 }
 else if(is("MARKET STATUS")||is("TAPE"))out.add("Use desktop Lab TAPE; no market provider on S3\n");
 else if(!strncmp(cmd,"HEX ",4)||!strncmp(cmd,"DEC ",4)){bool hex=cmd[0]=='D';const char* p=cmd+4;char* end=nullptr;errno=0;unsigned long v=strtoul(p,&end,hex?16:10);if(!*p||*p=='-'||*p=='+'||*end||errno==ERANGE)out.add("ERR invalid unsigned 32-bit value\n");else out.add(hex?"%lu\n":"0x%08lX\n",v);}
 else if(is("ZT")||!strncmp(cmd,"ZT ",3))MeshUi::command(cmd,out);
 else out.add("Unknown command. HELP for implemented commands.\n");
}

}
#include "Web.h"
#include "UsbReply.h"
namespace Web { bool active(){return consoleAP;} }
namespace Console {
// CRLF for standard serial terminals; NH> prompt preserves Lab's current framing.
static NH::UsbReply usbReply;
static NH::LineInput serialInput;
static void healthUsb(char* raw,Reply& out){
 while(*raw==' ')++raw;
 const uint32_t now=millis();
 const uint64_t mono=uint64_t(esp_timer_get_time()/1000);
 if(!strcasecmp(raw,"HP STATUS")||!strcasecmp(raw,"HP")){
  out.add("HP=%s / %s / UTC=%s / SEQ=%lu / DROPPED=%lu\n",healthPush.enrolled?"ENROLLED RAM":"DISABLED",healthPush.status,healthPush.clock.now(mono)?"OPERATOR SET":"UNAVAILABLE",(unsigned long)healthPush.seq,(unsigned long)healthPush.dropped);return;
 }
 if(!strcasecmp(raw,"HP OFF")){healthPush.off();out.add("HP DISABLED / RAM KEY CLEARED\n");return;}
 if(!strncasecmp(raw,"HP TIME ",8)){
  char* end=nullptr;errno=0;unsigned long long t=strtoull(raw+8,&end,10);
  if(!healthPush.enrolled||errno||!end||end==raw+8||*end||!healthPush.clock.set(t,mono)){out.add("ERR enroll then HP TIME <trusted UTC epoch>\n");return;}
  healthPush.nextAt=now;out.add("HP operator UTC set for up to 12h\n");return;
 }
 if(!strncasecmp(raw,"HP SET ",7)){
  char* host=raw+7;char* device=strchr(host,' ');if(device)*device++=0;
  char* key=device?strchr(device,' '):nullptr;if(key)*key++=0;
  if(!device||!key||!PowerStats::monitor.allow()||!healthPush.set(host,device,key,now)){out.add("ERR HP SET <private IPv4> <device-label> <64 hex>; idle power guard required\n");return;}
  out.add("HP RAM ENROLLED / SET TRUSTED UTC / NO WIFI WAKE\n");return;
 }
 out.add("HP STATUS | HP SET <private IPv4> <device-label> <64 hex> | HP TIME <UTC epoch> | HP OFF\n");
}
void serialTick(){
 auto& input=serialInput;static Reply response;
 usbReply.pump(Serial);
 if(usbReply.active())return;
 for(unsigned budget=0;budget<128&&Serial.available();++budget){
  auto e=input.push(Serial.read());if(e==NH::LineEvent::None)continue;
  if(e==NH::LineEvent::Invalid){NHHealth::wipe(input.line,sizeof input.line);usbReply.begin("ERR line too long or non-ASCII\n");}
  else if(e==NH::LineEvent::Command){response.len=0;response.text[0]=0;usbSeen=true;lastUsb=millis();if(healthCommand(input.line))healthUsb(input.line,response);else dispatch(input.line,response);NHHealth::wipe(input.line,sizeof input.line);usbReply.begin(response.text);}
  else usbReply.begin("");
  usbReply.pump(Serial);
  break;
 }
}
// Lab display palette, quantized to the native RGB565 panel.
constexpr uint16_t rgb565(unsigned r,unsigned g,unsigned b){return uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3));}
constexpr uint16_t BG=0, PAPER=0, DARK=0;
constexpr uint16_t IVORY=rgb565(237,246,252), WHITE=IVORY, MUTED=rgb565(166,188,205);
constexpr uint16_t AMBER=rgb565(255,191,80), SIGNAL=rgb565(75,255,155), RED=NHLab::DANGER, VIOLET=rgb565(91,210,255), NEON=rgb565(245,86,235);
constexpr uint16_t RULE=rgb565(41,71,93), ACTIVE=rgb565(28,58,77);
using NH::Type::L;using NH::Type::LEFT;
// The body face for every screen (PanelText.h). The background is left alone, so callers draw on a
// cleared area and one row can never box out the descenders of the row above it.
void text(int x,int y,const char* s,uint16_t color=IVORY){
 if(x<0||y<0||y+NH::Type::CELL_H>NH::Type::H)return;
 char b[NH::Type::COLS+2];if(!NH::Type::fit(s,b,NH::Type::columns(x)<=NH::Type::COLS?NH::Type::columns(x):NH::Type::COLS))return;
 auto& d=M5Cardputer.Display;d.setFont(&fonts::AsciiFont8x16);d.setTextSize(1);d.setTextColor(color);d.setCursor(x,y);d.print(b);
}
void textRight(int y,const char* s,uint16_t color){int n=int(strlen(s));if(n<=int(NH::Type::COLS))text(LEFT+(int(NH::Type::COLS)-n)*NH::Type::CELL_W,y,s,color);}
// One headline value per screen at most: 14 px capitals, 12 px per character.
void headline(int x,int y,const char* s,uint16_t color){
 char b[21];if(x<0||y<0||y+16>NH::Type::H||!NH::Type::fit(s,b,size_t((NH::Type::W-x)/12)<20?size_t((NH::Type::W-x)/12):20))return;
 auto& d=M5Cardputer.Display;d.setFont(&fonts::Font0);d.setTextSize(2);d.setTextColor(color);d.setCursor(x,y);d.print(b);d.setTextSize(1);
}
// Grid rows. A string literal wider than the panel does not compile; wrap ternary branches in L().
template<size_t N> void row(unsigned i,const char (&s)[N],uint16_t c=IVORY){text(LEFT,NH::Type::bodyY(i),L(s),c);}
template<size_t N> void row(unsigned i,char (&s)[N],uint16_t c=IVORY){text(LEFT,NH::Type::bodyY(i),s,c);}
template<class T,std::enable_if_t<std::is_pointer<T>::value,int> =0> void row(unsigned i,const T& s,uint16_t c=IVORY){text(LEFT,NH::Type::bodyY(i),s,c);}
template<size_t N> void tabRow(unsigned i,const char (&s)[N],uint16_t c=IVORY){text(LEFT,NH::Type::tabY(i),L(s),c);}
template<size_t N> void tabRow(unsigned i,char (&s)[N],uint16_t c=IVORY){text(LEFT,NH::Type::tabY(i),s,c);}
template<class T,std::enable_if_t<std::is_pointer<T>::value,int> =0> void tabRow(unsigned i,const T& s,uint16_t c=IVORY){text(LEFT,NH::Type::tabY(i),s,c);}
// Long text over up to max rows starting at y; returns the rows used.
unsigned paragraph(int y,const char* s,unsigned max,uint16_t c=IVORY){char rows[6][NH::Type::COLS+1];if(max>6)max=6;unsigned n=NH::Type::wrap(s,rows,max);for(unsigned i=0;i<n;++i)text(LEFT,y+int(i)*NH::Type::PITCH,rows[i],c);return n;}
void selectBar(int y){auto& d=M5Cardputer.Display;d.fillRect(0,y+1,240,NH::Type::PITCH,ACTIVE);d.fillRect(0,y+1,2,NH::Type::PITCH,AMBER);}
struct Plate { const char* name; const char* detail1; const char* detail2; const char* group; int glyph; };
constexpr Plate plates[]={
 {"TERMINAL","Command line","Local / USB","CONTROL",9},
 {"WEXP","C5 coprocessor","Remote terminal","LINK",10},
 {"NFC","Read / write","NDEF reader","CONTACTLESS",2},
 {"RADIO","LoRa / GNSS","RX / positioning","RADIO",3},
 {"BLE","Passive survey","Bluetooth LE","WIRELESS",4},
 {"SYSTEM","Power / memory / bus","Diagnostics + archive","CORE",5},
 {"NETWORK","Wi-Fi / local web","Station + console","LINK",1},
 {"SETTINGS","Display / USB","Device preferences","CONFIG",8}
};
static_assert(sizeof(plates)/sizeof(plates[0])==NH::MODE_COUNT&&NHLab::COUNT==NH::MODE_COUNT,"plate mapping");
void plateHeader(const char* name,const char* right,bool alert=false){auto& d=M5Cardputer.Display;d.fillRect(0,0,240,16,DARK);d.drawFastHLine(0,15,240,RULE);d.fillRect(0,14,48,2,alert?RED:NEON);text(LEFT,0,name,SIGNAL);textRight(0,right,alert?RED:AMBER);}
// One line of key hints. Notices and secondary facts get a body row instead of a second footer line.
template<size_t N> void footer(const char (&s)[N]){M5Cardputer.Display.drawFastHLine(0,NH::Type::FOOT_RULE,240,RULE);text(LEFT,NH::Type::FOOT_TOP,L(s),SIGNAL);}
template<class T,std::enable_if_t<std::is_pointer<T>::value,int> =0> void footer(const T& s){M5Cardputer.Display.drawFastHLine(0,NH::Type::FOOT_RULE,240,RULE);text(LEFT,NH::Type::FOOT_TOP,s,SIGNAL);}
void tabBar(const char* const* names,const uint8_t* xs,unsigned n,unsigned active,uint16_t color){
 auto& d=M5Cardputer.Display;for(unsigned i=0;i<n;++i)text(xs[i],NH::Type::TAB_Y,names[i],i==active?color:MUTED);
 d.drawFastHLine(0,NH::Type::TAB_RULE,240,RULE);d.fillRect(xs[active],NH::Type::TAB_RULE-2,int(strlen(names[active]))*NH::Type::CELL_W,3,color);
}
// bootArt is native-order RGB565. M5GFX reads a plain uint16_t* as byte-swapped, which showed the heron
// as colored noise, so the pixel type is named here instead of relying on a setSwapBytes() elsewhere.
void art(uint8_t brightness){auto& d=M5Cardputer.Display;d.setBrightness(brightness);if(d.width()==240&&d.height()==135)d.pushImage(0,0,240,135,reinterpret_cast<const lgfx::rgb565_t*>(bootArt));else{d.fillScreen(BG);headline(48,42,"NIGHT HERON",SIGNAL);text(60,77,"PHOSPHOR / ADV",NEON);}}
void loadMode(const char* cmd){
 auto& result=panelReply;result.len=0;result.text[0]=0;dispatch(cmd,result,false);
 modeScroll.clear();modeScroll.append(result.text);dirty=true;
}
void modeRefresh(bool /*advance*/){
 switch(nav.mode()){
 case NH::Mode::Wexp:break;
 case NH::Mode::Network:break;
 case NH::Mode::Radio:loadMode("LORA STATUS");break;
 case NH::Mode::Ble:loadMode("BLE STATUS");break;
 case NH::Mode::System:break;
 case NH::Mode::Settings:break;
 default:break;
 }
 dirty=true;
}
void glyph(int id,int x,int y,uint16_t c,int scale=2){auto& d=M5Cardputer.Display;
 auto l=[&](int a,int b,int e,int f){d.drawLine(x+a*scale,y+b*scale,x+e*scale,y+f*scale,c);};
 auto r=[&](int a,int b,int w,int h){d.drawRect(x+a*scale,y+b*scale,w*scale,h*scale,c);};
 auto dot=[&](int a,int b){d.fillCircle(x+a*scale,y+b*scale,scale,c);};
 switch(id){
 case 0: l(-9,7,9,7);l(-9,7,-9,-7);l(-7,4,-3,-1);l(-3,-1,1,2);l(1,2,8,-7);l(4,-7,8,-7);l(8,-7,8,-3);break;
 case 1: for(int i=1;i<=3;i++){int t=i*3;l(-t,-t+1,0,-t-2);l(0,-t-2,t,-t+1);}dot(0,3);break;
 case 2: r(-10,-6,9,12);for(int i=0;i<3;i++){int a=1+i*3;l(a,-4-i,a+2,0);l(a+2,0,a,4+i);}break;
 case 3: l(0,-5,-6,8);l(0,-5,6,8);l(-4,4,4,4);dot(0,-5);l(-4,-8,-7,-5);l(-7,-5,-4,-2);l(4,-8,7,-5);l(7,-5,4,-2);break;
 case 4: l(0,-10,0,10);l(0,-10,6,-5);l(6,-5,-6,5);l(-6,-5,6,5);l(6,5,0,10);break;
 case 5: r(-6,-6,12,12);r(-2,-2,4,4);for(int i=-4;i<=4;i+=4){l(-9,i,-6,i);l(6,i,9,i);l(i,-9,i,-6);l(i,6,i,9);}break;
 case 6: r(-9,-5,16,10);r(7,-2,2,4);l(0,-4,-3,1);l(-3,1,2,1);l(2,1,-1,4);break;
 case 9: r(-10,-7,20,14);l(-6,-3,-2,0);l(-2,0,-6,3);l(1,4,6,4);break;
 case 10: r(-10,-6,8,12);r(3,-6,8,12);l(-2,-3,3,-3);l(-2,3,3,3);l(-8,-2,-4,-2);l(5,2,9,2);break;
 case 11: l(-9,-6,9,-6);l(-9,0,9,0);l(-9,6,9,6);for(int i=-6;i<=6;i+=6){dot(i,-6);dot(i,0);dot(i,6);}break;
 case 7: l(-9,-5,-3,-5);l(-3,-5,-1,-2);l(-1,-2,9,-2);l(9,-2,9,7);l(9,7,-9,7);l(-9,7,-9,-5);break;
 default: d.drawCircle(x,y,7*scale,c);d.drawCircle(x,y,2*scale,c);l(-10,0,-7,0);l(7,0,10,0);l(0,-10,0,-7);l(0,7,0,10);break;
 }}
static_assert(NH::BASE_CARDS==NH::MODE_COUNT,"local deck must preserve shared module count");
// Original RGB565 artwork and distinct neon signs; no canvas allocation.
void neonExtra(unsigned n){
 // n is 0-indexed into NH::extraNames (ZIGBEE/THREAD, MESHCORE). CENTINEL's old hex-star shape
 // is gone with it -- Stage 3 folded CENTINEL into WEXP instead of the carousel. Stage 6 removed
 // NEXUS's placeholder ladder shape the same way. Stage 7 (21 Dec) removed 4CAST's cloud shape
 // (was n==2) along with its carousel card -- only n==0/n==1 (ZIGBEE/THREAD, MESHCORE) exist now.
 auto& d=M5Cardputer.Display;
 const uint16_t colors[]={rgb565(240,70,255),rgb565(205,95,255)};
 const uint16_t glow[]={rgb565(64,12,65),rgb565(51,14,75)};
 auto seg=[&](int x,int y,int a,int b){for(int j=-2;j<=2;j++){d.drawLine(x+j,y,a+j,b,glow[n]);d.drawLine(x,y+j,a,b+j,glow[n]);}d.drawLine(x,y,a,b,colors[n]);d.drawLine(x,y+1,a,b+1,colors[n]);};
 auto ring=[&](int x,int y,int r){for(int j=-2;j<=2;j++)d.drawCircle(x,y,r+j,glow[n]);d.drawCircle(x,y,r,colors[n]);d.drawCircle(x,y,r-1,colors[n]);};
 if(n==1){
 seg(84,28,156,28);seg(156,28,156,65);seg(156,65,117,65);seg(117,65,101,79);seg(101,79,101,65);seg(101,65,84,65);seg(84,65,84,28);
 ring(102,46,4);ring(120,46,4);ring(138,46,4);
 }else{
 const int x[]={120,145,145,120,95,95},y[]={24,38,66,80,66,38};
 for(int k=0;k<6;k++){seg(x[k],y[k],x[(k+1)%6],y[(k+1)%6]);seg(120,52,x[k],y[k]);}
 for(int k=0;k<6;k++)ring(x[k],y[k],4);ring(120,52,6);
 }
}
void segmentMeter(int x,int y,int w,int h,unsigned segments,int percent,uint16_t color,uint16_t bg=RULE){
 auto& d=M5Cardputer.Display;if(!segments||w<int(segments)*2||h<=0)return;
 for(unsigned j=0;j<segments;++j){int left=x+int(j)*w/int(segments),right=x+int(j+1)*w/int(segments)-1;
  d.fillRect(left,y,right-left,h,bg);int fill=NHPanel::segmentFill(percent,j,segments,right-left);if(fill>0)d.fillRect(left,y,fill,h,color);}
}
void carouselScreen(){
 auto& d=M5Cardputer.Display;d.setBrightness(activeBrightness());d.fillScreen(0);
 const unsigned i=deck.index(nav.selected);char counter[16];snprintf(counter,sizeof counter,"%02u/%02u",i+1,unsigned(NH::DECK_CARDS));
 plateHeader("NIGHT HERON",counter);
 const bool extra=i>=NH::BASE_CARDS;const unsigned n=extra?i-NH::BASE_CARDS:0;
 if(!extra)glyph(plates[i].glyph,120,54,SIGNAL,3);else neonExtra(n);
 const char* title=extra?NH::extraNames[n]:i==1?"ESP32-C5 BRIDGE":i==3?"LORA":NHLab::modules[i].title;
 const uint16_t accents[]={NEON,VIOLET};const uint16_t accent=extra?accents[n]:SIGNAL;
 d.drawLine(15,49,8,56,AMBER);d.drawLine(8,56,15,63,AMBER);d.drawLine(225,49,232,56,AMBER);d.drawLine(232,56,225,63,AMBER);
 headline((240-int(strlen(title))*12)/2,91,title,accent);
 const unsigned pitch=224/NH::DECK_CARDS;for(unsigned j=0;j<NH::DECK_CARDS;++j)d.fillRect(8+j*pitch,110,pitch>3?pitch-3:1,3,j==i?accent:RULE);
 text(LEFT,NH::Type::FOOT_TOP,L("ARROWS MOVE / ENTER OPEN"));
}
}
#include "MeshDeck.h"
namespace Console {
void meshCoreScreen(){
 using namespace NHMesh;char b[80];
 if(help){
  row(0,"RX: ENTER STARTS AND STOPS");
  row(1,"L: LAB 915 OR BOSTON RX");
  row(2,"LEFT/RIGHT: CONTACTS, INBOX");
  row(3,"UP/DOWN: SELECT OR BROWSE");
  row(4,"P PUBLIC  D DIRECT  V ADVERT");
  row(5,"A ARMS TX / LAB PROFILE ONLY",AMBER);
  row(6,"RADIO / TX GUARDS UNCHANGED",MUTED);
  footer("H OR ESC CLOSES HELP");return;
 }
 if(compose){
  row(0,dm?L("DIRECT MESSAGE"):L("PUBLIC / NOT PRIVATE"),VIOLET);
  snprintf(b,sizeof b,"%u/120",draftLen);textRight(NH::Type::bodyY(0),b,MUTED);
  // Fixed breaks, not word wrap: the text must not jump around while it is being typed.
  for(unsigned i=0;i<5;i++){unsigned offset=i*NH::Type::COLS;if(offset>=draftLen)break;snprintf(b,sizeof b,"%.*s",int(NH::Type::COLS),draft+offset);row(1+i,b);}
  row(6,"TX MUST BE PHYSICALLY ARMED",AMBER);
  footer("ENTER SEND / DEL / ESC EXIT");return;
 }
 if(page==0){
  row(0,lab?L("LAB 915 / BW500"):L("BOSTON RX 910.525 / BW62.5"),VIOLET);
  row(1,active()?L("SESSION ACTIVE"):L("SESSION IDLE"),active()?SIGNAL:MUTED);
  row(2,policy.allowed(millis())?L("TX ARMED / LAB ONLY"):L("TX LOCKED"),policy.allowed(millis())?AMBER:MUTED);
  snprintf(b,sizeof b,"RX %lu  TX %lu  ERR %lu",(unsigned long)rxCount,(unsigned long)txCount,(unsigned long)failCount);row(3,b);
  snprintf(b,sizeof b,"RSSI %.0f dBm / SNR %.1f",rssi,snr);row(4,b);
  row(5,notice,AMBER);row(6,clockOK()?L("UTC READY"):L("USB: MESH TIME <epoch>"),MUTED);
  footer("ENTER RX / L PROFILE / A ARM");return;
 }
 if(page==1){
  snprintf(b,sizeof b,"CONTACTS %u / RAM",contacts());row(0,b,VIOLET);
  ContactInfo c;if(selectedContact(c)){snprintf(b,sizeof b,"%u/%u %.25s",selected+1,contacts(),c.name);row(2,b,SIGNAL);
  snprintf(b,sizeof b,"KEY %02X%02X%02X%02X",c.id.pub_key[0],c.id.pub_key[1],c.id.pub_key[2],c.id.pub_key[3]);row(3,b);row(5,"D COMPOSES A DIRECT MESSAGE",MUTED);}
  else row(2,"NO CHAT CONTACTS OBSERVED",MUTED);
 }else{
  const Msg* m=message();if(m){snprintf(b,sizeof b,"%u/%u %.25s",inboxIndex+1,count,m->from);row(0,b,SIGNAL);paragraph(NH::Type::bodyY(1),m->text,6);}
  else{row(0,"INBOX 0 / 8 RAM",VIOLET);row(2,"NO MESSAGES RECEIVED",MUTED);}
 }
 footer("UP/DOWN / D DIRECT / P PUBLIC");
}
void meshCoreKey(bool escape,bool del,bool enter,int dx,int dy){
 using namespace NHMesh;const auto& keys=M5Cardputer.Keyboard.keysState();uint32_t now=millis();
 if(compose){if(escape){compose=false;return;}if(del&&draftLen)draft[--draftLen]=0;if(enter){sendDraft();return;}if(!keys.fn&&!keys.ctrl)for(char c:keys.word)if(c>=32&&c<=126&&draftLen<120){draft[draftLen++]=c;draft[draftLen]=0;}return;}
 // Help is read-only: while it's open, ESC or H close it and nothing else is actioned -- no
 // accidental RX start, arm or advert from a key meant for the help screen.
 if(help){if(escape){help=false;return;}for(char ch:keys.word)if(toupper((unsigned char)ch)=='H'){help=false;return;}return;}
 for(char ch:keys.word)if(toupper((unsigned char)ch)=='H'){help=true;return;}
 if(escape){if(active()||pendingField==FieldOp::Mesh)fieldCancel();deck.back();return;}
 if(dx){page=unsigned((int(page)+dx+3)%3);return;}
 if(dy){if(page==1&&contacts())selected=unsigned((int(selected)+dy+int(contacts()))%int(contacts()));if(page==2&&count)inboxIndex=unsigned((int(inboxIndex)+dy+int(count))%int(count));return;}
 if(enter&&page==0){if(active()||pendingField==FieldOp::Mesh){fieldCancel();return;}Reply out;if(!fieldReady(out)){notice="BUSY / POWER / HEAP";return;}if(!prepareIdentity(Net::station&&WiFi.status()==WL_CONNECTED))return;if(!queueField(out,FieldOp::Mesh)){notice="RADIO QUEUE FAILED";return;}notice="STARTING / WIFI QUIET";return;}
 for(char ch:keys.word){char c=char(toupper((unsigned char)ch));if(c=='L'&&!fieldBusy()){lab=!lab;notice=lab?"LAB PROFILE / TX LOCKED":"BOSTON RX ONLY";}
 else if(c=='A'){notice=policy.arm(now,true,clockOK())?"TX ARMED / LAB ONLY":"ARM REFUSED / CHECK LAB UTC";}
 else if(c=='V'){notice=canSend()&&chat->advert()?"ADVERT QUEUED":"ADVERT BLOCKED";}
 else if(c=='P'||c=='D'){if(!canSend()){notice="TX LOCKED / BUSY";break;}ContactInfo contact;if(c=='D'&&!selectedContact(contact)){notice="SELECT CONTACT FIRST";break;}dm=c=='D';compose=true;draftLen=0;draft[0]=0;}break;}
}
struct Waypoint {uint32_t magic=0;double lat=0,lon=0;bool valid=false;};static Waypoint waypoint;static const char* waypointNotice="S: SAVE CURRENT POSITION";
static void loadWaypoint(){Preferences p;if(!p.begin("nh-gnss",true))return;Waypoint w;if(p.getBytesLength("home")==sizeof w&&p.getBytes("home",&w,sizeof w)==sizeof w&&w.magic==0x4e484750u&&w.valid&&std::isfinite(w.lat)&&std::isfinite(w.lon)&&fabs(w.lat)<=90&&fabs(w.lon)<=180)waypoint=w;p.end();}
static void saveWaypoint(){const auto& f=BenchGps::fix;if(!BenchGps::active||!f.fresh(millis())){waypointNotice="NEED LIVE FIX";return;}if(!PowerStats::monitor.allow()){waypointNotice="POWER GUARD";return;}Waypoint w{};w.magic=0x4e484750u;w.lat=f.lat;w.lon=f.lon;w.valid=true;Preferences p;if(!p.begin("nh-gnss",false)){waypointNotice="SAVE FAILED";return;}bool ok=p.putBytes("home",&w,sizeof w)==sizeof w;p.end();if(ok){waypoint=w;waypointNotice="HOME SAVED IN NVS";}else waypointNotice="SAVE FAILED";}

namespace FourCastUi {
// HOST/ZIP/UNITS persist in NVS (FourCastSettings.h); the forecast itself stays RAM-only.
static NHWeather::Settings cfg;
static bool cfgSaved=false;
static char noticeBuf[48]{};
static const char* notice="HOST <NEXUS IP> / ZIP";
const char* currentNotice(){return notice;}
static void load(){
 Preferences p;NHWeather::Settings v;
 if(p.begin("nh-4cast",true)){if(p.getBytesLength("cfg")==sizeof v&&p.getBytes("cfg",&v,sizeof v)==sizeof v&&v.valid()){cfg=v;cfgSaved=true;}p.end();}
}
static bool save(){
 if(!cfg.valid()||!PowerStats::monitor.allow())return cfgSaved=false;
 Preferences p;if(!p.begin("nh-4cast",false))return cfgSaved=false;
 NHWeather::Settings check;
 bool ok=p.putBytes("cfg",&cfg,sizeof cfg)==sizeof cfg&&p.getBytes("cfg",&check,sizeof check)==sizeof check&&!memcmp(&check,&cfg,sizeof cfg);
 p.end();return cfgSaved=ok;
}
const NHWeather::Settings& config(){return cfg;}
bool configSaved(){return cfgSaved;}
static void say(const char* a,const char* b){snprintf(noticeBuf,sizeof noticeBuf,"%s%s",a,b);notice=noticeBuf;}
static bool ready(){
 return !fieldBusy()&&!Survey::running&&!Web::active()&&!Net::joining&&!Net::input&&!Net::pending&&
  Net::station&&Net::wasConnected&&WiFi.status()==WL_CONNECTED&&PowerStats::monitor.allow()&&
  ESP.getFreeHeap()>=32000&&(!C5::phase||C5::automatic);
}
static void refresh(uint32_t now){
 if(wx.phase){notice="REQUEST ALREADY ACTIVE";return;}
 if(!NHWeather::Client::privateHost(cfg.host)){notice="SET HOST <PRIVATE IP>";return;}
 if(!ready()){notice="WIFI / FIELD / POWER GUARD";return;}
 if(C5::automatic)C5::yieldHeartbeat();
 wx.start(cfg.host,cfg.zip,cfg.units,now);notice=wx.status;dirty=true;
}
// A setting change clears the shown forecast (it no longer matches) and is saved at once.
static void changed(uint32_t now,bool fetch){
 wx.cancel();wx.lastFailed=false;wx.view=NHWeather::View{};
 const bool ok=save();
 if(fetch)refresh(now);
 if(!ok)notice="SET, NOT SAVED (POWER/NVS)";
 else if(!fetch)notice="HOST SAVED / ENTER REFRESH";
}
// Parses one Terminal "4CAST" sub-command (the caller has already stripped the "4CAST"/"4CAST "
// prefix). HOST/ZIP/UNITS/REFRESH/STATUS only -- the old card's NEAR/HOURLY/WEEK/ALERTS tabs and
// its GPS placeholder went with the card; there is nothing left to switch tabs on from a line of
// Terminal text, and the Terminal caller already prints status/forecast after every command.
void command(const char* c,uint32_t now){
 if(!*c||!strcmp(c,"REFRESH"))refresh(now);
 else if(!strncmp(c,"HOST ",5)){
  if(NHWeather::Client::privateHost(c+5)&&cfg.setHost(c+5))changed(now,false);
  else notice="PRIVATE IPV4 REQUIRED";
 }else if(NHWeather::zipValid(c)||(!strncmp(c,"ZIP ",4)&&NHWeather::zipValid(c+4))){
  cfg.setZip(NHWeather::zipValid(c)?c:c+4);changed(now,true);
 }else if(!strcmp(c,"UNITS C")||!strcmp(c,"UNITS F")){
  cfg.setUnits(c[6]);changed(now,true);
 }else if(!strcmp(c,"STATUS")){snprintf(noticeBuf,sizeof noticeBuf,"%.26s / CFG %s",wx.status,cfgSaved?"SAVED":"NOT SAVED");notice=noticeBuf;}
 else notice="ZIP / HOST / UNITS / REFRESH";
}
// Runs any in-flight request every loop(), independent of the carousel -- there's no card to be
// "visible" anymore. ready() already covers the resource-contention guards (field/survey/wifi/
// power/C5); still one request per explicit HOST/ZIP/UNITS/REFRESH command, never a periodic poll.
void tick(uint32_t now){
 if(wx.phase){
  if(!ready()||(C5::phase&&!C5::automatic)){wx.cancel("REQUEST CANCELLED / GUARD");notice=wx.status;dirty=true;}
  else if(wx.tick(now)){
   // A failed refresh keeps the last good forecast, labelled as offline.
   if(!wx.phase&&wx.lastFailed&&wx.view.valid)say("OFFLINE: ",wx.status);else notice=wx.status;
   dirty=true;
  }
 }
}
void ageText(char* out,size_t n,uint32_t s){
 if(s<60)snprintf(out,n,"<1m");else if(s<3600)snprintf(out,n,"%lum",(unsigned long)(s/60));
 else if(s<86400)snprintf(out,n,"%luh%02lu",(unsigned long)(s/3600),(unsigned long)(s%3600/60));else snprintf(out,n,">1d");
}
}

void localDeckScreen(){
 // Stage 6: NEXUS's static "planned" placeholder (the old extra==2 case) is gone. Stage 7 (21 Dec)
 // removed 4CAST's card -- two real extras left, each with an actual instrument behind it. No bare
 // fallback screen is reachable for a valid deck.extra value now; the footer below only guards an
 // out-of-range extra.
 auto& d=M5Cardputer.Display;d.setBrightness(activeBrightness());d.fillScreen(BG);
 plateHeader(NH::extraNames[deck.extra-1],deck.extra==2&&!NHMesh::help&&!NHMesh::compose?"H HELP":"LOCAL");
 if(deck.extra==2){meshCoreScreen();return;}
 if(deck.extra==1){MeshUi::draw();return;}
 footer("ESC BACK");
}
// Unified SYSTEM card (R03.0 Stage 1 consolidation): pages 0/1 are the former
// POWER instrument, 2 is the former DIAGNOSTICS, 3 is the former BUS, 4 is the
// former ARCHIVE extra. Bodies below are reused verbatim from those four
// screens; only the shared header/page-cycle wrapper is new.
void systemScreen(){
 auto& d=M5Cardputer.Display;d.fillScreen(BG);
 const char* pageNames[]={"POWER","DETAIL","DIAGNOSTICS","BUS","ARCHIVE"};
 char right[24],title[20];bool archAlert=systemPage==4&&archive.last==NH::ArchiveState::Error;
 if(systemPage==4)snprintf(right,sizeof right,"%s",NH::archiveStateName(archive.last));
 else if(systemPage<2)snprintf(right,sizeof right,"%s",ecoMode?"ECO":"NORMAL");
 else snprintf(right,sizeof right,"%s",pageNames[systemPage]);
 snprintf(title,sizeof title,"06 / SYSTEM %u/5",unsigned(systemPage)+1);plateHeader(title,right,archAlert);
 char b[64];
 if(systemPage==0){
  const bool fresh=PowerStats::extraSeen&&uint32_t(millis()-PowerStats::extraAt)<=3000u;
  int pct=NHPanel::batteryPercent(PowerStats::batteryPercent,fresh);uint16_t c=pct<0?MUTED:pct<=15?RED:pct<=30?AMBER:SIGNAL;
  d.drawRoundRect(4,21,72,19,2,c);d.fillRect(76,27,4,7,c);segmentMeter(7,24,66,13,10,pct,c);
  snprintf(b,sizeof b,pct>=0?"%d%%":"N/A",pct);headline(88,23,b,c);
  if(PowerStats::mv>0)snprintf(b,sizeof b,"%d mV ADC",PowerStats::mv);else snprintf(b,sizeof b,"ADC N/A");textRight(23,b,IVORY);
  row(2,"BATTERY EST. / CHARGE N/A",AMBER);
  char up[32];NH::uptimeText(uint64_t(esp_timer_get_time()/1000000),up,sizeof up);snprintf(b,sizeof b,"UPTIME %s",up);row(3,b);
  if(fresh&&PowerStats::cpu[0]>=0&&PowerStats::cpu[1]>=0)snprintf(b,sizeof b,"CPU %u MHz / %d%% %d%%",(unsigned)ESP.getCpuFreqMHz(),PowerStats::cpu[0],PowerStats::cpu[1]);else snprintf(b,sizeof b,"CPU %u MHz / LOAD N/A",(unsigned)ESP.getCpuFreqMHz());row(4,b);
  if(fresh&&PowerStats::vbus>=0)snprintf(b,sizeof b,"USB VBUS %d mV",PowerStats::vbus);else snprintf(b,sizeof b,"USB VBUS N/A");row(5,b,MUTED);
  row(6,powerNotice,VIOLET);
  footer("E ECO / N NORMAL / C CHARGE");
 }else if(systemPage==1){
  snprintf(b,sizeof b,"MIN %d MAX %d mV",PowerStats::lo,PowerStats::hi);row(0,b,SIGNAL);
  snprintf(b,sizeof b,"AVG %d SPAN %d mV",PowerStats::monitor.average,PowerStats::hi-PowerStats::lo);row(1,b,VIOLET);
  snprintf(b,sizeof b,"DELTA %d / GUARD %s",PowerStats::monitor.lastDelta,PowerStats::monitor.allow()?"NORMAL":"CAUTION");row(2,b,PowerStats::monitor.allow()?SIGNAL:AMBER);
  snprintf(b,sizeof b,"HEAP %luK / MIN %luK",(unsigned long)ESP.getFreeHeap()/1024,(unsigned long)ESP.getMinFreeHeap()/1024);row(3,b,VIOLET);
  snprintf(b,sizeof b,"LARGEST %luK / FAULTS %u",(unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)/1024,PowerStats::faults.count);row(4,b,SIGNAL);
  unsigned brown=0;for(unsigned i=0;i<PowerStats::faults.count;++i){auto& f=PowerStats::faults.at(i);if(f.code==1&&f.detail==ESP_RST_BROWNOUT)++brown;}
  snprintf(b,sizeof b,"BROWNOUT %u / GUARD %lu",brown,(unsigned long)PowerStats::monitor.interventions);row(5,b,AMBER);
  char temp[16],vbus[16];if(std::isfinite(PowerStats::temp))snprintf(temp,sizeof temp,"%.1f C",PowerStats::temp);else snprintf(temp,sizeof temp,"N/A");if(PowerStats::vbus>=0)snprintf(vbus,sizeof vbus,"%d mV",PowerStats::vbus);else snprintf(vbus,sizeof vbus,"N/A");
  snprintf(b,sizeof b,"TEMP %s / VBUS %s",temp,vbus);row(6,b,MUTED);
  footer("R RESET / LEFT-RIGHT PAGE");
 }else if(systemPage==2){
  constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
  unsigned total=heap_caps_get_total_size(caps),free=heap_caps_get_free_size(caps);
  unsigned pct=total?unsigned(uint64_t(free)*100/total):0;if(pct>100)pct=100;
  row(0,"HEAP FREE / INTERNAL",MUTED);snprintf(b,sizeof b,"%u KiB",free/1024);headline(LEFT,33,b,IVORY);
  snprintf(b,sizeof b,"%u%%",pct);headline(236-int(strlen(b))*12,33,b,IVORY);
  segmentMeter(4,52,232,6,20,int(pct),pct<15?RED:SIGNAL);
  snprintf(b,sizeof b,"MIN %uK / MAX BLOCK %uK",(unsigned)heap_caps_get_minimum_free_size(caps)/1024,(unsigned)heap_caps_get_largest_free_block(caps)/1024);row(3,b,MUTED);
  snprintf(b,sizeof b,"UPTIME %llu s",(unsigned long long)(esp_timer_get_time()/1000000));row(4,b);snprintf(b,sizeof b,"RESET %d / CPU %u MHz",(int)esp_reset_reason(),(unsigned)ESP.getCpuFreqMHz());row(5,b,esp_reset_reason()==ESP_RST_BROWNOUT?RED:MUTED);
  snprintf(b,sizeof b,"JOURNAL %u/64 / LOST %lu",evidence.count,(unsigned long)evidence.dropped);row(6,b,MUTED);
  footer("ENTER REFRESH / DEL HOME");
 }else if(systemPage==3){
  row(0,"GROVE / I2C 100 kHz",SIGNAL);row(1,"SIGNAL MAP / NOT A SCAN",MUTED);
  const char* labels[]={"GND","5V","G2 SDA","G1 SCL"};const uint16_t cs[]={MUTED,RED,AMBER,VIOLET};
  for(unsigned i=0;i<4;++i){int x=4+59*i,w=int(strlen(labels[i]))*NH::Type::CELL_W;d.drawRoundRect(x,48,55,22,3,cs[i]);text(x+(55-w)/2,52,labels[i],cs[i]);}
  row(4,"NFC 0x50 / EXPLICIT SESSION");row(5,"H2 UART / NOT CONFIGURED",MUTED);row(6,"NO AUTOMATIC BUS PROBE",MUTED);
  footer("ENTER REFRESH / DEL HOME");
 }else{
  snprintf(b,sizeof b,"LIVE %u/%u  DROPPED %lu",evidence.count,NH::EvidenceJournal::CAP,(unsigned long)evidence.dropped);row(0,b,SIGNAL);
  segmentMeter(4,34,232,6,16,int(evidence.count*100/NH::EvidenceJournal::CAP),SIGNAL);
  if(evidence.count){const auto& e=evidence.at(evidence.count-1);snprintf(b,sizeof b,"HEAP %luK / ADC %u mV",(unsigned long)e.heap/1024,unsigned(e.adc));row(2,b);snprintf(b,sizeof b,"FLAGS %04X / FAULTS %lu",unsigned(e.flags),(unsigned long)e.faults);row(3,b);}
  snprintf(b,sizeof b,"SNAP %lu / %u ROWS",(unsigned long)evidence.generation,evidence.frozenCount);row(4,b,VIOLET);
  if(archive.last==NH::ArchiveState::Verified){
   // The folder, then the whole file name: the old single line cut the name off.
   const char* slash=strrchr(archive.lastPath,'/');const char* name=slash?slash+1:archive.lastPath;const char* dot=strrchr(name,'.');
   snprintf(b,sizeof b,"SAVED %.*s",slash?int(slash-archive.lastPath):0,archive.lastPath);row(5,b,SIGNAL);
   snprintf(b,sizeof b,"%.*s",dot?int(dot-name):int(strlen(name)),name);row(6,b,SIGNAL);
  }
  else if(archive.last==NH::ArchiveState::Error){row(5,"SAVE ERROR",RED);row(6,archive.lastError,RED);}
  else if(archive.last==NH::ArchiveState::NoCard)row(6,archive.lastError,AMBER);
  else row(6,"RAM ONLY / ENTER TO SAVE",MUTED);
  footer("ENTER SAVE / ESC BACK");
 }
}



// Physical-only power transitions. Charge mode hard-gates the normal scheduler;
// no queued USB or Web commands can restart an instrument while quiescent.
static bool retune(bool eco){
 healthPush.pause(millis());
 if(fieldBusy()||Survey::running||Web::active()||Net::joining||Net::input||Net::pending||
    (C5::phase&&!C5::automatic)){powerNotice="BUSY / STOP SESSION FIRST";return false;}
 if(C5::automatic)C5::yieldHeartbeat();
 if((Net::enabled||Net::station)&&!Net::stop()){powerNotice="WIFI STOP FAILED";return false;}
 if(!setCpuFrequencyMhz(NH::powerClock(eco))||ESP.getCpuFreqMHz()!=NH::powerClock(eco)){
  powerNotice="CPU CHANGE FAILED";return false;
 }
 ecoMode=eco;C5::ecoPolling=eco;powerNotice=eco?"ECO / WIFI ON DEMAND":"NORMAL / WIFI ON DEMAND";dirty=true;return true;
}
static bool chargePrevEco=false,chargeWasLit=false;
static uint32_t chargeSampleAt=0;
static int chargeMv=-1;
static bool chargeNeedsDraw=false;
static const char* chargeReason="";
static void discardUsb(){
 serialInput=NH::LineInput{};usbReply=NH::UsbReply{};
 for(unsigned i=0;i<512&&Serial.available();++i)Serial.read();
}
static void enterCharge(uint32_t now){
 chargePrevEco=ecoMode;chargeGate.enter(now);chargeReason="";healthPush.pause(now);if(wx.phase)wx.cancel("CHARGE ONLY");
 // Prevent FieldPolicy from restoring Wi-Fi after cancelling a session.
 restoreWifi=false;nfcGuard.clear();fieldCancel();
 if(!fieldActive())field.release(false,false);
 Survey::stop();remoteSurveyPending=false;localC5Pending=false;
 Web::webStop();C5::cancel();
 bool wifiOk=Net::stop();
 const bool quiet=wifiOk&&WiFi.getMode()==WIFI_OFF&&!fieldBusy()&&!Survey::running&&
  !Web::active()&&!C5::phase&&!healthPush.phase&&!Nfc::rfWarning&&!BenchBle::fault&&
  !BenchRadio::switchEnabled&&!BenchRadio::fault;
 bool clockOk=quiet&&setCpuFrequencyMhz(80)&&ESP.getCpuFreqMHz()==80;
 chargeReason=!quiet?"STOP NOT VERIFIED":!clockOk?"CPU CHANGE FAILED":"SOFTWARE QUIET";
 chargeGate.complete(quiet&&clockOk,millis());
 discardUsb();keyboard.clear();commandOverlay=false;
 chargeMv=M5Cardputer.Power.getBatteryVoltage();chargeSampleAt=millis();
 chargeWasLit=false;chargeNeedsDraw=true;
}
static bool chargeTick(uint32_t now){
 if(!chargeGate.engaged())return false;
 discardUsb();
 auto& k=M5Cardputer.Keyboard;
 if(chargeGate.key(now,k.keyList().size()!=0,k.keysState().enter)){
  if(setCpuFrequencyMhz(NH::powerClock(chargePrevEco))&&ESP.getCpuFreqMHz()==NH::powerClock(chargePrevEco)){
   // Never resume a previously interrupted radio operation or automatic join.
   ecoMode=chargePrevEco;C5::ecoPolling=ecoMode;chargeGate.exit();
   powerNotice="RESUMED / WIFI ON DEMAND";enterWas=true;nav.activity=now;
   terminalValid=false;dirty=true;usbReply.begin("POWER RESUMED / WIFI ON DEMAND\n");
   return true;
  }
  chargeReason="CPU RESUME FAILED";chargeGate.complete(false,now);chargeNeedsDraw=true;
 }
 if(uint32_t(now-chargeSampleAt)>=10000u){chargeMv=M5Cardputer.Power.getBatteryVoltage();chargeSampleAt=now;chargeNeedsDraw=true;}
 const bool lit=chargeGate.screenOn(now);
 auto& d=M5Cardputer.Display;
 if(lit!=chargeWasLit){d.setBrightness(lit?NH::powerBrightness(settings.active(),true):0);chargeWasLit=lit;chargeNeedsDraw=true;}
 if(lit&&chargeNeedsDraw){
  d.fillScreen(BG);plateHeader("06 / CHARGE ONLY",chargeGate.state==NH::ChargeGate::State::Quiet?"QUIET":"FAULT");
  row(0,chargeReason,chargeGate.state==NH::ChargeGate::State::Quiet?SIGNAL:AMBER);
  char b[42];snprintf(b,sizeof b,"CPU %u MHz / CELL %d mV",(unsigned)ESP.getCpuFreqMHz(),chargeMv);row(1,b,VIOLET);
  row(2,"CHARGE STATE NOT MEASURABLE");
  row(3,"SIDE SWITCH ON TO CHARGE",SIGNAL);
  row(4,"CAP SLEEP NOT VERIFIED",AMBER);
  row(5,"OPTIONAL SCHEDULER SUSPENDED",MUTED);
  row(6,"ANY KEY WAKES SCREEN",MUTED);
  footer("HOLD ENTER 2s TO RESUME");
  chargeNeedsDraw=false;
 }
 return true;
}

void networkScreen(){
 auto& d=M5Cardputer.Display;d.fillScreen(BG);plateHeader("07 / NETWORK","STA");row(0,Net::status,SIGNAL);d.drawFastHLine(0,NH::Type::TAB_RULE,240,RULE);
 char b[48];
 if(Net::input){
  // An SSID can be 32 characters, so it may need a second row. A password only ever shows stars.
  char value[33]{};size_t n=Net::len>32?32:Net::len;if(Net::input==1)memcpy(value,Net::ssid,n);else memset(value,'*',n);
  tabRow(0,Net::input==1?L("SSID"):L("PASSWORD"),MUTED);
  snprintf(b,sizeof b,"%.*s",int(NH::Type::COLS),value);tabRow(1,b);if(n>NH::Type::COLS)tabRow(2,value+NH::Type::COLS);
  tabRow(4,"SAVED ONCE IT CONNECTS",MUTED);footer("ENTER NEXT / DEL ERASE");return;
 }
 if(remoteSurvey){
  tabRow(0,remoteSurveyPending?L("C5 SCAN PENDING"):C5::status,AMBER);
  size_t first=modeScroll.count>5+modeScroll.offset?modeScroll.count-5-modeScroll.offset:0;for(unsigned i=0;i<5;++i)tabRow(1+i,modeScroll.at(first+i));
  footer("2 / 5 C5 SCAN / ESC BACK");return;
 }
 if(Survey::visible){
  if(surveyDetails&&!Survey::running&&Survey::selected<Survey::count){
   const auto& a=Survey::rows[Survey::selected];char mac[18];
   unsigned used=paragraph(NH::Type::tabY(0),a.ssid[0]?a.ssid:"[hidden]",2,SIGNAL);
   snprintf(b,sizeof b,"%ld dBm / %s GHz / CH %u",(long)a.rssi,a.channel>14?"5":"2.4",unsigned(a.channel));tabRow(used,b);
   snprintf(b,sizeof b,"%s / SECURITY %s",a.remote?"C5 REMOTE":"S3 LOCAL",NH::authText(a.auth));tabRow(used+1,b);
   NH::bssidText(a.bssid,mac);tabRow(used+2,mac,MUTED);tabRow(5,"ENTER RESCAN / ESC BACK",MUTED);
   footer(Survey::canConnect()?L("C CONNECT SSID / LEFT BACK"):L("DETAILS ONLY / LEFT BACK"));return;
  }
  tabRow(0,Survey::message,AMBER);
  unsigned start=Survey::selected>3?Survey::selected-3:0;
  for(unsigned j=start;j<Survey::count&&j<start+5;++j){
   const auto& a=Survey::rows[j];const int y=NH::Type::tabY(1+j-start);const bool sel=j==Survey::selected;if(sel)selectBar(y);
   snprintf(b,sizeof b,"%-12.12s %4ld %-3s %-5.5s %c",a.ssid[0]?a.ssid:"[hidden]",(long)a.rssi,a.channel>14?"5":"2.4",NH::authText(a.auth),a.remote?'C':'S');
   text(LEFT,y,b,sel?IVORY:((j-start)%2?IVORY:SIGNAL));
  }
  footer("ENTER SCAN / RIGHT DETAILS");return;
 }
 const bool online=!strcmp(C5::health(),"ONLINE");
 snprintf(b,sizeof b,"S3 %s",Net::profileState());tabRow(0,b);
 snprintf(b,sizeof b,"IP %s",Net::station&&WiFi.status()==WL_CONNECTED?WiFi.localIP().toString().c_str():"N/A");tabRow(1,b);
 if(online)snprintf(b,sizeof b,"C5 ONLINE / %lu ms",(unsigned long)C5::heartbeatMs);else snprintf(b,sizeof b,"C5 %s",C5::health());tabRow(2,b,online?SIGNAL:AMBER);
 snprintf(b,sizeof b,"SSID %.32s",Net::savedOK?Net::saved.ssid:"NONE / W CONFIGURE");tabRow(3,b);
 tabRow(4,settings.autoConnect?L("BOOT WI-FI ON"):L("BOOT WI-FI OFF"),MUTED);
 tabRow(5,"2/5 C5 SCAN F FORGET L WEB",MUTED);
 footer("ENTER SCAN C CONNECT N NEW");
}
void webScreen(){
 auto& d=M5Cardputer.Display;d.fillScreen(BG);plateHeader("07 / NETWORK","CONSOLE");row(0,Web::webMessage,SIGNAL);char b[48];
 if(Web::active()){
  if(Web::isolatedAP){row(1,"SSID NightHeron");snprintf(b,sizeof b,"PASS %s",Web::apPass);row(2,b);}
  else{row(1,"LAN / SHARED STATION",MUTED);row(2,"C5 LINK RETAINED",MUTED);}
  snprintf(b,sizeof b,"OPEN http://%s",(Web::isolatedAP?WiFi.softAPIP():WiFi.localIP()).toString().c_str());row(3,b,VIOLET);
  snprintf(b,sizeof b,"CODE %s",Web::token);row(4,b,AMBER);
  unsigned secs=NHPanel::secondsLeft(millis(),Web::opened,Web::SESSION_MS);snprintf(b,sizeof b,"READ ONLY / %02u:%02u LEFT",secs/60,secs%60);row(5,b,secs<60?AMBER:MUTED);
 }else row(3,"CONNECT WI-FI FIRST FOR LAN",MUTED);
 row(6,"SESSION CODE STAYS LOCAL",MUTED);
 footer("ENTER START/STOP / DEL BACK");
}
// Compact live instrument panels. Values come from the existing driver state;
// no extra radio activity, fabricated readings, or telemetry persistence.
void nfcPanel(){auto& d=M5Cardputer.Display;char b[48];
 d.fillRect(4,18,3,13,(Nfc::state==Nfc::ERROR||Nfc::rfWarning||Nfc::busy())?RED:RULE);text(12,NH::Type::bodyY(0),Nfc::message);
 d.drawFastHLine(0,NH::Type::TAB_RULE,240,RULE);
 if(Nfc::state==Nfc::RESULT){
  tabRow(0,Nfc::rfWarning?L("UID / RF SHUTDOWN WARNING"):L("UID"),Nfc::rfWarning?RED:MUTED);
  tabRow(1,Nfc::uid,SIGNAL);tabRow(2,Nfc::type);
  snprintf(b,sizeof b,"CAP %u/%u BYTES",Nfc::userBytes,Nfc::totalBytes);tabRow(3,b);
  snprintf(b,sizeof b,"ATQA %04X  SAK %02X",Nfc::atqa,Nfc::sak);tabRow(4,b);tabRow(5,Nfc::ndefStatus,MUTED);
 }else{
  glyph(2,212,60,IVORY,2);tabRow(0,"GROVE / 13.56 MHz",MUTED);
  if(Nfc::attempts)snprintf(b,sizeof b,"I2C CODE %d",Nfc::lastAck);else snprintf(b,sizeof b,"I2C / --");headline(LEFT,52,b,IVORY);
  snprintf(b,sizeof b,"ATTEMPTS %u",Nfc::attempts);tabRow(3,b);
  tabRow(4,Nfc::rfWarning?L("RF SHUTDOWN WARNING"):L("RF SHUTDOWN WARNING: NO"),Nfc::rfWarning?RED:MUTED);
 }
 const bool readOnly=Nfc::state==Nfc::RESULT&&Nfc::operation==Nfc::READ_TAG;
 if(!nfcGuard.restricted)footer("ENTER SCAN / X CANCEL");
 else if(!nfcGuard.available(millis()))footer("ENTER TO ARM / X CANCEL");
 else footer(readOnly?L("ARMED: ENTER READ / X CANCEL"):L("ARMED: ENTER READ / W WRITE"));
}
void blePanel(){auto& d=M5Cardputer.Display;char b[48];BenchBle::Entry entries[4];unsigned count,reports;bool full;
 portENTER_CRITICAL(&BenchBle::mux);count=BenchBle::count;reports=BenchBle::reports;full=BenchBle::full;if(bleOffset>=count)bleOffset=0;unsigned remaining=count-bleOffset;unsigned n=remaining<4?remaining:4;memcpy(entries,BenchBle::entries+bleOffset,n*sizeof(entries[0]));portEXIT_CRITICAL(&BenchBle::mux);
 d.fillCircle(9,24,3,BenchBle::fault?RED:BenchBle::running?SIGNAL:RULE);text(20,NH::Type::bodyY(0),BenchBle::status);
 snprintf(b,sizeof b,"%u SEEN / %u REPORTS%s",count,reports,full?" / FULL":"");row(1,b,MUTED);
 for(unsigned i=0;i<n;++i){const int y=NH::Type::bodyY(2+i);snprintf(b,sizeof b,"%-13.13s %4d dBm",entries[i].name[0]?entries[i].name:"(unnamed)",entries[i].rssi);text(LEFT,y,b,i%2?IVORY:SIGNAL);int strength=NHPanel::rssiPercent(entries[i].rssi,-100,-30);segmentMeter(188,y+4,48,7,6,strength,strength<25?AMBER:VIOLET);}
 if(!n)row(3,"NO OBSERVATIONS YET",MUTED);
 if(count>4){snprintf(b,sizeof b,"%u-%u OF %u / UP-DOWN PAGES",bleOffset+1,bleOffset+n,count);row(6,b,MUTED);}
 footer("ENTER SCAN X STOP DEL HOME");
}
static bool radioQueued(){return pendingField==FieldOp::LoRaInit||pendingField==FieldOp::LoRaRx||pendingField==FieldOp::LoRaTx||pendingField==FieldOp::Gps;}
static void radioAction(const char* cmd){loadMode(cmd);snprintf(radioNotice,sizeof radioNotice,"%.36s",panelReply.text);char* nl=strchr(radioNotice,'\n');if(nl)*nl=0;}
// TEXT tab: a refused Enter/T says why instead of doing nothing. Reports only; never arms or sends.
static void testNotice(uint32_t now){const char* why=BenchRadio::fault?"RADIO FAULT":!BenchRadio::profile.txProfile()?"PROFILE CANNOT TRANSMIT":fieldBusy()?"BUSY / STOP OTHER INSTRUMENT":BenchRadio::txGuard.available(now)?"":BenchRadio::txGuard.armed&&now-BenchRadio::txGuard.armedAt<30000?"WAIT / 10s BETWEEN PACKETS":"PRESS ENTER TO ARM FIRST";snprintf(radioNotice,sizeof radioNotice,"%s",why);}
static void gnssPage(uint32_t now,bool queued){
 char b[64];const auto& f=BenchGps::fix;const bool live=BenchGps::active&&f.fresh(now);const bool have=f.valid||BenchGps::hasLastFix;const auto& pos=f.valid?f:BenchGps::lastFix;
 unsigned view=0,best=0;const char* state=queued?"QUEUED":live?"LIVE FIX":f.valid?"STALE":BenchGps::active?"ACQUIRING":"IDLE";
 if(f.viewTotal(now,view)&&view>=f.satellites)snprintf(b,sizeof b,"%s / USED %u OF %u",state,f.satellites,view);else snprintf(b,sizeof b,"%s / USED %u",state,f.satellites);
 tabRow(0,b,live?SIGNAL:AMBER);
 if(have){snprintf(b,sizeof b,"LAT %+.6f%s",pos.lat,live?"":" STALE");tabRow(1,b,live?SIGNAL:AMBER);snprintf(b,sizeof b,"LON %+.6f%s",pos.lon,live?"":" STALE");tabRow(2,b,live?SIGNAL:AMBER);}
 else{const bool late=BenchGps::active&&now-BenchGps::started>=5000;tabRow(1,late&&!BenchGps::bytes?L("NO UART DATA"):late&&!BenchGps::valid?L("NO VALID NMEA"):L("NO POSITION FIX"),AMBER);snprintf(b,sizeof b,"NMEA %lu / BAD %lu",(unsigned long)BenchGps::valid,(unsigned long)BenchGps::bad);tabRow(2,b);}
 char alt[20]="",hdop[16]="HDOP --",cno[12]="";if(live&&f.hasAlt)snprintf(alt,sizeof alt,"ALT %.1fm ",f.alt);if(f.hasHdop)snprintf(hdop,sizeof hdop,"HDOP %.1f",f.hdop);if(f.viewBest(now,best))snprintf(cno,sizeof cno," CNO %u",best);
 snprintf(b,sizeof b,"%s%s%s",alt,hdop,cno);tabRow(3,b,MUTED);
 if(BenchGps::active){const unsigned left=NH::remainingSeconds(now,BenchGps::started,NH::GPS_ACQUIRE_MS);if(have)snprintf(b,sizeof b,"LEFT %us / FIX AGE %lus",left,(unsigned long)(now-pos.at)/1000);else snprintf(b,sizeof b,"LEFT %us",left);}
 else snprintf(b,sizeof b,"%s",queued?"WAITING FOR FIELD":!strncmp(radioNotice,"BUSY",4)?radioNotice:BenchGps::status);
 tabRow(4,b,AMBER);
 if(waypoint.valid&&live){const double rad=0.017453292519943295;double a=f.lat*rad,z=waypoint.lat*rad,dl=(waypoint.lon-f.lon)*rad;double h=pow(sin((z-a)/2),2)+cos(a)*cos(z)*pow(sin(dl/2),2);h=h<0?0:h>1?1:h;double distance=12742000.0*asin(sqrt(h));double bearing=fmod(atan2(sin(dl)*cos(z),cos(a)*sin(z)-sin(a)*cos(z)*cos(dl))/rad+360,360);snprintf(b,sizeof b,"HOME %.0f m / %.0f deg true",distance,bearing);tabRow(5,b,VIOLET);}else tabRow(5,waypointNotice,AMBER);
 footer(BenchGps::active||queued?L("ENTER STOP / S SAVE HOME"):L("ENTER START / ARROWS TAB"));
}
void radioPanel(){
 auto& d=M5Cardputer.Display;char b[64];auto& p=BenchRadio::profile;const uint32_t now=millis();const bool queued=radioQueued();
 static const char* const tabs[]={"RX","GNSS","PROFILE","TEXT"};static constexpr uint8_t xs[]={4,52,116,204};tabBar(tabs,xs,4,unsigned(radioPage),AMBER);
 if(radioPage==NH::RadioPage::Position){gnssPage(now,queued);return;}
 if(radioPage==NH::RadioPage::Profile){
  const char* names[]={"Preset","Frequency","Bandwidth","Spreading","Coding","Sync/preamble"};char vals[6][18];snprintf(vals[0],18,"%s",p.meshLongFast()?"US LONGFAST":"BENCH / CUSTOM");snprintf(vals[1],18,"%.3f MHz",p.khz/1000.0);snprintf(vals[2],18,"%u kHz",p.bw);snprintf(vals[3],18,"SF%u",p.sf);snprintf(vals[4],18,"4/%u",p.cr);snprintf(vals[5],18,"%02X / %u",p.sync,p.preamble());
  for(unsigned i=0;i<6;++i){const int y=NH::Type::tabY(i);const bool sel=i==radioProfileRow;if(sel)selectBar(y);text(LEFT,y,names[i],sel?AMBER:MUTED);text(124,y,vals[i],sel?AMBER:SIGNAL);}
  footer(fieldBusy()?L("STOP SESSION TO EDIT"):L("UP/DOWN FIELD / ENTER CHANGE"));return;
 }
 if(radioPage==NH::RadioPage::Test){
  const char* block=p.txBlock();
  const bool armed=BenchRadio::txGuard.available(now);
  const bool busy=fieldBusy()||queued;
  snprintf(b,sizeof b,"%s  %u/56",rawDraft.editing?"EDIT RAW LORA":"RAW LORA / NO MESH",unsigned(rawDraft.length));
  tabRow(0,b,SIGNAL);
  for(unsigned i=0;i<2;++i){
   const size_t at=i*28;
   if(rawDraft.length<at)break;
   size_t n=rawDraft.length-at;if(n>28)n=28;
   memcpy(b,rawDraft.data+at,n);
   if(rawDraft.editing&&n<28)b[n++]='_';
   b[n]=0;tabRow(1+i,b);
  }
  if(rawDraft.editing){
   tabRow(4,rawDraft.length==56?L("FULL / DEL TO ERASE"):L("DEL ERASE / ESC KEEP"),MUTED);
   footer("ENTER REVIEW / TX OFF");return;
  }
  tabRow(3,radioNotice[0]?radioNotice:BenchRadio::status,MUTED);
  if(rawDraft.length)tabRow(5,"DRAFT KEPT / RAM ONLY",MUTED);
  const bool cooling=BenchRadio::txGuard.sent&&uint32_t(now-BenchRadio::txGuard.last)<10000;
  const char* why=BenchRadio::fault?"RADIO FAULT / REBOOT":block?block:busy?"BUSY / WAIT":cooling?"WAIT / 10s BETWEEN PACKETS":nullptr;
  if(why)tabRow(4,why,AMBER);
  else if(armed){
   snprintf(b,sizeof b,"ARMED / %u s",NH::remainingSeconds(now,BenchRadio::txGuard.armedAt,30000));
   tabRow(4,b,AMBER);
  }else tabRow(4,"LOCKED",MUTED);
  footer(queued||BenchRadio::active()?L("ENTER STOP / T EDIT"):block?L("T EDIT / LEFT PROFILE"):why?L("T EDIT"):armed?(rawDraft.ready()?L("Y SEND / T EDIT"):L("CLI ARMED / T EDIT")):L("T EDIT / ENTER ARM"));return;
 }
 // The longest init error needs two rows; it matters more than the frequency line it displaces.
 const char* status=queued?"QUEUED":BenchRadio::status;const uint16_t statusColor=BenchRadio::fault?RED:BenchRadio::listening?SIGNAL:AMBER;
 if(paragraph(NH::Type::tabY(0),status,2,statusColor)<2){snprintf(b,sizeof b,"%.3f MHz BW%u SF%u CR4/%u",p.khz/1000.0,p.bw,p.sf,p.cr);tabRow(1,b,MUTED);}
 if(BenchRadio::listening){snprintf(b,sizeof b,"%us LEFT",NH::remainingSeconds(now,BenchRadio::startAt,NH::RADIO_RX_MS));textRight(NH::Type::tabY(0),b,AMBER);}
 snprintf(b,sizeof b,"RX %lu ERR %lu CODE %d",(unsigned long)BenchRadio::packets,(unsigned long)BenchRadio::rxErrors,BenchRadio::code);tabRow(2,b,SIGNAL);
 if(BenchRadio::listening&&BenchRadio::signalSamples){snprintf(b,sizeof b,"LIVE %.1f dBm",BenchRadio::liveRssi);tabRow(3,b,SIGNAL);int bars=NHPanel::rssiPercent(int(BenchRadio::liveRssi),-125,-25);segmentMeter(136,NH::Type::tabY(3)+4,100,7,10,bars,SIGNAL);}else tabRow(3,"LIVE RSSI --",MUTED);
 if(BenchRadio::packets){
  snprintf(b,sizeof b,"MSG %.0f dBm / SNR %.1f",BenchRadio::rssi,BenchRadio::snr);tabRow(4,b,MUTED);
  char msg[37]{};for(unsigned i=0;i<36&&i<BenchRadio::lastBytes;++i){unsigned char c=BenchRadio::payload[i];msg[i]=c>=32&&c<=126?c:'.';}tabRow(5,msg,AMBER);
 }else{
  snprintf(b,sizeof b,"NO PACKETS / LAST ERR %d",BenchRadio::lastRxError);tabRow(4,b,MUTED);
  if(!strncmp(radioNotice,"BUSY",4))snprintf(b,sizeof b,"%s",radioNotice);else snprintf(b,sizeof b,"%s / SYNC %02X",BenchRadio::attempted?(BenchRadio::expander?"U214 IOE":"LEGACY?"):"UNPROBED",p.sync);tabRow(5,b,AMBER);
 }
 footer(BenchRadio::active()||queued?L("ENTER STOP / ESC HOME"):L("ENTER RECEIVE / ARROWS TAB"));
}
// Stage 4: folded in from the deleted Dictionary carousel card (same precedent as Stage 3's
// CENTINEL dashboard).
void dictionaryScreen(){
 auto& d=M5Cardputer.Display;char b[48];d.fillScreen(BG);constexpr unsigned rows=NH::Type::BODY_ROWS;
 unsigned total=dictionaryCount();if(dictionarySelected>=total)dictionarySelected=total?total-1:0;if(dictionarySelected<dictionaryOffset)dictionaryOffset=dictionarySelected;if(dictionarySelected>=dictionaryOffset+rows)dictionaryOffset=dictionarySelected-(rows-1);
 snprintf(b,sizeof b,"%u/%u",dictionarySelected+1,total);plateHeader("DICTIONARY",b);
 const unsigned count=sizeof(NH::dictionary)/sizeof(NH::dictionary[0]);
 for(unsigned i=0;i<rows&&dictionaryOffset+i<total;++i){const unsigned n=dictionaryOffset+i;const char* name="",*alias="";if(n<count){name=NH::dictionary[n].name;alias=NH::dictionary[n].alias;}else if(auto e=customAt(n)){name=e->target;alias=e->name;}
  const int y=NH::Type::bodyY(i);const bool sel=n==dictionarySelected;if(sel)selectBar(y);const int gap=int(NH::Type::COLS)-1-int(strlen(alias));snprintf(b,sizeof b,"%-*.*s %s",gap,gap,name,alias);text(LEFT,y,b,sel?IVORY:(i%2?IVORY:SIGNAL));}
 footer("+ NEW / E EDIT / DEL REMOVE");
}
static void dictionaryCommand(const char* prefix,const char* name="",const char* target=""){char b[128];snprintf(b,sizeof b,"%s%s%s",prefix,name,target);keyboard.load(b);compatMode=1;choosingMode=false;commandOverlay=true;dictionaryEdit=true;terminalValid=false;dirty=true;}
void instrumentScreen(){
 auto& d=M5Cardputer.Display;d.setBrightness(activeBrightness());d.fillScreen(BG);const auto& p=plates[nav.selected];char head[32];snprintf(head,sizeof head,"%02u / %s",(unsigned)nav.selected+1,NHLab::modules[nav.selected].title);plateHeader(head,p.group);
 if(nav.mode()==NH::Mode::Nfc){nfcPanel();return;}
 if(nav.mode()==NH::Mode::Ble){blePanel();return;}
 if(nav.mode()==NH::Mode::Radio){radioPanel();return;}
 const size_t first=modeScroll.start();for(unsigned i=0;i<NH::Type::BODY_ROWS;++i)row(i,modeScroll.at(first+i),i%2?IVORY:SIGNAL);
 footer("ENTER NEXT / DEL HOME");
}
void enterInstrument(){
 nav.open();radioPage=NH::RadioPage::Receive;radioProfileRow=0;radioNotice[0]=0;bleOffset=0;surveyDetails=false;
 terminalValid=false;
 if(nav.mode()==NH::Mode::Network)consolePage=Web::active(); // open on the Wi-Fi page unless a web session is somehow still running
 if(nav.mode()==NH::Mode::Network&&!fieldBusy()&&!Web::active()&&PowerStats::monitor.allow())Net::requestSavedNow(millis());
 if(nav.mode()==NH::Mode::Settings){settingsDraft=settings;settingsRow=0;settingsMessage="ENTER SAVE / R DEFAULTS";}
 if(nav.mode()==NH::Mode::System){systemPage=0;if(!fieldBusy()&&!Survey::running)PowerStats::readings(millis());}
 if(nav.mode()==NH::Mode::Standalone){compatMode=1;choosingMode=false;dictOverlay=false;scrollback.append("H help / Fn+D dictionary");}
 if(nav.mode()==NH::Mode::Wexp){compatMode=26;choosingMode=false;wexpStatus=false;scrollback.append("ESP32-C5 BRIDGE\nH help / D dictionary / Fn+C status");}
 modeRefresh(false);dirty=true;
}
void settingsScreen(){
 auto& d=M5Cardputer.Display;d.setBrightness(NH::powerBrightness(settingsDraft.active(),ecoMode));d.fillScreen(BG);plateHeader("08 / SETTINGS","EDIT");
 const char* names[]={"Brightness","Boot splash","Idle timeout","Fault telemetry","Wi-Fi at boot","High contrast"};
 for(unsigned i=0;i<NH::UserSettings::ROWS;++i){
  const int y=NH::Type::bodyY(i);const bool sel=i==settingsRow;if(sel)selectBar(y);text(LEFT,y,names[i]);char v[20];
  switch(i){case 0:snprintf(v,sizeof v,"%u/10",settingsDraft.brightness);break;case 1:snprintf(v,sizeof v,"%u s",settingsDraft.bootSeconds);break;case 2:snprintf(v,sizeof v,"%u s",settingsDraft.idleSeconds);break;case 3:snprintf(v,sizeof v,"%s",settingsDraft.logMode?"UDP":"OFF");break;case 4:snprintf(v,sizeof v,"%s",settingsDraft.autoConnect?"ON":"OFF");break;default:snprintf(v,sizeof v,"%s",settingsDraft.highContrast?"ON":"OFF");break;}
  text(140,y,v,sel?AMBER:IVORY);if(i==0)segmentMeter(188,y+4,48,7,10,int(settingsDraft.brightness)*10,sel?AMBER:SIGNAL,sel?BG:RULE);
 }
 row(6,settingsMessage,AMBER);footer("ARROWS EDIT / ESC BACK");
}
// KEYTRACE: local-only keyboard diagnostic. Toggled by typing KEYTRACE in the on-device
// Terminal; handled beside the other local shortcuts below and never routed through dispatch(),
// so USB/Lab framing and contract/lab.json are untouched. While on, each new physical press
// appends one record to the Terminal scrollback after the press has been fully handled:
//   K <ch><hex>.. @x,y ~T<row>/<col> e<code> F<fn>S<shift>C<ctrl> t<typing> a<dx>,<dy> d<before>><after> [w<before>><after>] M<mode>/<inMode>/<deckOpen>/<overlay> [note]
// x,y: logical position M5Cardputer 1.1.1's TCA8418 reader reported. ~T/e are DERIVED, not read
// from the chip: the TCA8418 row/col and event code that would produce x,y under the library's
// remap (NH::tcaFromLogical). The library keeps the raw event private, so true raw capture would
// need a replacement reader; not done here. t/a: typing decision and NH::arrowIntent result
// ('?' if a Fn shortcut returned first). d: command draft length -- grows by one when the
// character reached the buffer. w: Wi-Fi SSID entry length. While the Wi-Fi password field is
// active nothing about the key is shown (no character, position, modifier or length). A position the reader reports outside the 4x14 table is logged as
// "K DROP", because the edge filter below cannot see it. Scrollback is RAM-only and is not sent
// over USB, but traced text is visible on screen: use dummy text while tracing.
static bool keyTrace=false;
struct KeyTraceScope{
 bool on=false,decided=false,typing=false,secretBefore=false;int dx=0,dy=0;uint64_t added=0;size_t d0=0,w0=0;const char* note="";
 const Keyboard_Class::KeysState* keys=nullptr;
 ~KeyTraceScope(){
  if(!on||!keys)return;
  // Wi-Fi password field: record nothing about its keys. Characters, positions, modifiers, the
  // length counter, even one line per press (the count is the length) could each help
  // reconstruct the password, so the trace pauses with a single note until the field closes.
  // Checked before AND after the press was handled: Enter (submit) or Backspace on an empty
  // field closes it during handling, and that press still belongs to the password field.
  static bool pausedNoted=false;
  if(secretBefore||Net::input==2){if(!pausedNoted){scrollback.append("KEYTRACE paused: Wi-Fi password field");pausedNoted=true;}return;}
  pausedNoted=false;
  char b[200];size_t n=0;auto put=[&](const char* f,auto... v){if(n<sizeof b){int w=snprintf(b+n,sizeof b-n,f,v...);if(w>0)n+=size_t(w);if(n>=sizeof b)n=sizeof b-1;}};
  put("%s","K");
  for(char c:keys->word){unsigned char u=(unsigned char)c;if(u>=33&&u<=126)put(" %c%02X",c,u);else put(" %02X",u);}
  if(keys->word.empty())put("%s"," -");
  for(const auto& pos:M5Cardputer.Keyboard.keyList()){if(pos.x<0||pos.x>=14||pos.y<0||pos.y>=4||!(added&(uint64_t(1)<<(pos.y*14+pos.x))))continue;NH::TcaKey t{};NH::tcaFromLogical(pos.x,pos.y,t);put(" @%d,%d ~T%d/%d e%d",pos.x,pos.y,t.row,t.col,t.code);}
  put(" F%dS%dC%d",keys->fn?1:0,keys->shift?1:0,keys->ctrl?1:0);
  if(decided)put(" t%d a%d,%d",typing?1:0,dx,dy);else put("%s"," t? a?");
  put(" d%u>%u",unsigned(d0),unsigned(keyboard.n));
  if(Net::input)put(" w%u>%u",unsigned(w0),unsigned(Net::len));
  put(" M%u/%d/%d/%d",unsigned(nav.selected),nav.inMode?1:0,deck.open?1:0,commandOverlay?1:0);
  if(*note)put(" %s",note);
  scrollback.append(b);
 }
};
void keyboardTick(){
 auto& k=M5Cardputer.Keyboard;const auto& keys=k.keysState();bool enterEdge=keys.enter&&!enterWas;enterWas=keys.enter;bool escDown=false;for(char c:keys.word)if(c=='`'&&!keys.shift&&!keys.ctrl)escDown=true;bool escEdge=escDown&&!escWas;escWas=escDown;
 // Pinned library isChange compares only key count. Track a fixed bitset of physical positions instead.
 static uint64_t previous=0;uint64_t current=0;for(const auto& pos:k.keyList())if(pos.x>=0&&pos.x<14&&pos.y>=0&&pos.y<4)current|=uint64_t(1)<<(pos.y*14+pos.x);
 if(keyTrace){static uint32_t offGridWas=0;uint32_t offGrid=0;char b[64]{};size_t n=0;
  for(const auto& pos:k.keyList())if(pos.x<0||pos.x>=14||pos.y<0||pos.y>=4){offGrid=offGrid*131u+uint32_t(pos.x*16+pos.y+1);if(n<sizeof b-12)n+=size_t(snprintf(b+n,sizeof b-n," @%d,%d",pos.x,pos.y));}
  // The off-table report runs before any handling, so Net::input is still the press-time state.
  if(offGrid&&offGrid!=offGridWas&&Net::input!=2){char line[80];snprintf(line,sizeof line,"K DROP%s off 4x14 table",b);scrollback.append(line);dirty=true;}
  offGridWas=offGrid;}
 uint64_t added=current&~previous;previous=current;if(!added)return;
 KeyTraceScope trace;if(keyTrace){trace.on=true;trace.added=added;trace.keys=&keys;trace.d0=keyboard.n;trace.w0=Net::len;trace.secretBefore=Net::input==2;}
 const uint32_t now=millis();dirty=true;
 if(!nav.acceptKey(now)){trace.note="WAKE/SPLASH";return;}
 // Handle the draft before global shortcuts, arrows and Del-to-home.
 if(!commandOverlay&&!deck.open&&nav.inMode&&nav.mode()==NH::Mode::Radio&&radioPage==NH::RadioPage::Test){
  if(rawDraft.editing){
   if(escEdge||enterEdge)rawDraft.review(BenchRadio::txGuard);
   else if(keys.del)rawDraft.erase();
   else if(!keys.fn&&!keys.ctrl)for(char c:keys.word)rawDraft.append(c);
   return;
  }
  if(!keys.fn&&!keys.ctrl&&!keys.enter&&!keys.del&&keys.word.size()==1){
   const char c=keys.word[0];
   if(c=='t'||c=='T'){radioNotice[0]=0;rawDraft.edit(BenchRadio::txGuard);return;}
   if((c=='y'||c=='Y')&&current==added&&!(current&(current-1))){
    auto& out=panelReply;out.len=0;out.text[0]=0;
    if(!BenchRadio::txGuard.available(now)){testNotice(now);return;}
    if(!rawDraft.ready()){strcpy(radioNotice,"T TO WRITE A MESSAGE");return;}
    if(!fieldReady(out)){strcpy(radioNotice,"BUSY / POWER OR HEAP");return;}
    if(!rawDraft.stage(BenchRadio::txGuard,millis(),BenchRadio::profile,BenchRadio::fault||radioQueued(),
                       BenchRadio::txData,sizeof BenchRadio::txData)){testNotice(now);return;}
    BenchRadio::txLen=rawDraft.length;radioNotice[0]=0;
    if(!queueField(out,FieldOp::LoRaTx)){BenchRadio::txLen=0;strcpy(radioNotice,"QUEUE FAILED / DRAFT KEPT");}
    return;
   }
  }
 }
 if(!deck.extra&&keys.fn&&!Net::input){for(char c:keys.word)if(c=='t'||c=='T'){if(nav.inMode&&(nav.mode()==NH::Mode::Wexp||nav.mode()==NH::Mode::Standalone)){commandOverlay=false;nav.home();choosingMode=false;wexpStatus=false;
   // Stage 4: clear alongside wexpStatus for the same reason, even though every dictOverlay read
   // below is already co-gated on nav.mode()==Standalone (and re-entering Standalone resets it in
   // enterInstrument() regardless) -- so a stale true here can never swallow input. Clearing it
   // anyway keeps this exit path leaving no stale overlay flags at all, not just provably-inert ones.
   dictOverlay=false;
  }else commandOverlay=!commandOverlay;return;}}
 // Stage 3: CENTINEL's live health/peer view, now reached from inside WEXP instead of its own
 // carousel card. Fn+C toggles it as a full-screen overlay; scoped to WEXP so it can't collide
 // with Fn+T's terminal-overlay toggle used from every other mode.
 if(!deck.extra&&keys.fn&&nav.inMode&&nav.mode()==NH::Mode::Wexp){for(char c:keys.word)if(c=='c'||c=='C'){wexpStatus=!wexpStatus;terminalValid=false;dirty=true;return;}}
 // Stage 4: Dictionary's browsable list, now reached from inside Standalone instead of its own
 // carousel card. Fn+D toggles it, scoped to Standalone (not WEXP) and gated on !commandOverlay so
 // it can't fire mid alias-edit (that state exits back to the list on its own ESC handling below).
 if(!deck.extra&&keys.fn&&nav.inMode&&nav.mode()==NH::Mode::Standalone&&!commandOverlay){for(char c:keys.word)if(c=='d'||c=='D'){dictOverlay=!dictOverlay;if(dictOverlay)dictionaryOffset=dictionarySelected=0;terminalValid=false;dirty=true;return;}}
 // M5Cardputer 1.1.1 exposes Fn plus ordinary key characters, not arrow flags.
 int dx=0,dy=0;bool escape=false;
 // Cardputer ADV prints arrows on ',' '.' ';' '/' (see Navigation.h::arrowFor). That overload
 // only makes sense outside free-text entry: while a command is being typed (Standalone/Wexp
 // terminal, or any commandOverlay editor such as a dictionary alias), those keys must type
 // their literal character instead, or a dotted address (e.g. "C5 PING 10.0.0.92") can never
 // be entered. Fn still forces arrow behavior everywhere, so Fn+period/semicolon keeps working
 // as command-history navigation inside the terminal -- see the dy branch below. MeshCore and
 // the mode carousel are untouched: neither can have `typing` true (MeshCore runs only with
 // deck.open, which forces typing=false unless commandOverlay is also set, and the carousel/mode
 // screens require nav.mode() outside Standalone/Wexp). 4CAST has no card anymore (21 Dec) -- its
 // Terminal commands go through Standalone/Wexp typing like any other command. Stage 4: the Dictionary
 // overlay is a browsable list, not free text, while it's just showing (commandOverlay false) --
 // same as the old dedicated Dictionary mode (neither Standalone nor Wexp) used bare punctuation
 // to move its selection; once Enter/+/e hand off into an alias edit, commandOverlay flips true
 // and the OR up front already makes typing true for that part, matching the old behavior exactly.
 bool typing=commandOverlay||((!deck.open&&nav.inMode&&(nav.mode()==NH::Mode::Standalone||nav.mode()==NH::Mode::Wexp))&&!(dictOverlay&&nav.mode()==NH::Mode::Standalone));
 for(char c:keys.word){if(escEdge)escape=true;auto a=NH::arrowIntent(c,keys.fn,keys.shift,keys.ctrl,typing);if(a.dx)dx=a.dx;if(a.dy)dy=a.dy;}
 trace.decided=true;trace.typing=typing;trace.dx=dx;trace.dy=dy;
 if(deck.open&&!commandOverlay){
 if(deck.extra==2){meshCoreKey(escape,keys.del,enterEdge,dx,dy);return;}
 if(deck.extra==1&&MeshUi::keys(keys,dx,dy,enterEdge,escape))return;
 if(escape||keys.del){deck.back();return;}
 return;
 }
 if(!commandOverlay&&!nav.inMode){
  if(dx||dy){deck.move(dx?dx:dy,nav.selected);return;}
  if(enterEdge){if(deck.extra)deck.enter();else enterInstrument();return;}
  for(char c:keys.word){if(c=='g'||c=='G'){deck.reset();nav.selected=uint8_t(NH::Mode::Radio);enterInstrument();radioPage=NH::RadioPage::Position;return;}if(c=='m'||c=='M'){deck.select(9,nav.selected);return;}int m=c>='1'&&c<='9'?c-'1':-1;if(m>=0){deck.reset();nav.selected=uint8_t(m);enterInstrument();}break;}return;
 }
 if(!commandOverlay&&nav.mode()!=NH::Mode::Standalone&&nav.mode()!=NH::Mode::Wexp){
  if(nav.mode()==NH::Mode::Network&&Net::input){if(escape){Net::erase();Net::status=Net::wasConnected?"CONNECTED / SAVED":"INPUT CANCELLED";}else Net::key(keys);return;}
  if(nav.mode()==NH::Mode::Settings){
   if(keys.del||escape){settingsDraft=settings;nav.home();return;}
   if(dy){settingsRow=uint8_t((int(settingsRow)+dy+NH::UserSettings::ROWS)%NH::UserSettings::ROWS);return;}
   if(dx){settingsDraft.change(settingsRow,dx);settingsMessage="UNSAVED / ENTER SAVE";return;}
   if(enterEdge){settingsMessage=saveSettings()?"SAVED IN NVS":"SAVE FAILED / NOT APPLIED";return;}
   for(char c:keys.word){if(c=='r'||c=='R'){settingsDraft=NH::UserSettings{};settingsMessage="DEFAULTS / ENTER SAVE";}else if(c=='w'||c=='W'){if(!fieldBusy()&&!Web::active()){nav.selected=uint8_t(NH::Mode::Network);enterInstrument();Net::beginInput();}else settingsMessage="BUSY / WIFI NOT CHANGED";}break;}return;
  }

  if(keys.del||escape){if(nav.mode()==NH::Mode::Network&&remoteSurvey){C5::cancel();remoteSurvey=remoteSurveyPending=false;return;}if(nav.mode()==NH::Mode::Network&&Survey::visible){Survey::stop();Survey::visible=false;surveyDetails=false;return;}if(nav.mode()==NH::Mode::Nfc){nfcGuard.clear();if(pendingField==FieldOp::NfcRead||pendingField==FieldOp::NfcWrite||pendingField==FieldOp::NfcEmu)pendingField=FieldOp::None;Nfc::leave();}if(nav.mode()==NH::Mode::Ble){if(pendingField==FieldOp::Ble)pendingField=FieldOp::None;BenchBle::cancel();}if(nav.mode()==NH::Mode::Radio){if(pendingField==FieldOp::LoRaRx||pendingField==FieldOp::LoRaInit||pendingField==FieldOp::LoRaTx||pendingField==FieldOp::Gps)pendingField=FieldOp::None;BenchRadio::txGuard.clear();BenchRadio::txLen=0;if(BenchRadio::active()||BenchRadio::switchEnabled)BenchRadio::stop();BenchGps::stop();}nav.home();return;}
  // Stage 5: Network's CONSOLE page is the old CONSOLE card, same keys: ENTER starts or stops
  // the local web session; ESC/DEL stops it and returns to the Wi-Fi page (staying put if the
  // stop fails). The page can't be left while the session runs, as the card couldn't before.
  if(nav.mode()==NH::Mode::Network&&consolePage){
   if(keys.del||escape){Web::webStop();if(!Web::active())consolePage=false;return;}
   if(enterEdge){if(Web::active())Web::webStop();else if(!fieldBusy()&&!Survey::running&&PowerStats::monitor.allow())Web::webStart();}
   return;
  }
  if(nav.mode()==NH::Mode::Network){
   if(dy&&remoteSurvey){if(dy<0){if(modeScroll.offset+5<modeScroll.count)++modeScroll.offset;}else modeScroll.newer();return;}
   if(dy&&Survey::visible&&!Survey::running){Survey::move(dy);return;}
   if(dx&&Survey::visible&&!Survey::running){surveyDetails=dx>0&&Survey::count;return;}
   if(enterEdge){startSharedSurvey(now);return;}
   for(char c:keys.word){if(Web::active()||fieldBusy()||!PowerStats::monitor.allow()||Survey::running)break;
    if((c=='c'||c=='C')&&Survey::visible&&surveyDetails){if(Survey::canConnect()){if(Net::savedOK&&!strcmp(Survey::rows[Survey::selected].ssid,Net::saved.ssid)&&!Net::bootHold){Survey::visible=false;Net::resume();}else Survey::choose();surveyDetails=false;}break;}
    if(c=='2'||c=='5'){if(C5::phase&&!C5::automatic)break;C5::yieldHeartbeat();if(C5::start(c=='2'?"WIFI SCAN24":"WIFI SCAN5")){Survey::visible=false;remoteSurvey=remoteSurveyPending=true;remoteSurveyAt=C5::started;modeScroll.clear();}else{remoteSurvey=true;remoteSurveyPending=false;modeScroll.clear();modeScroll.append(C5::status);}break;}
    if(c=='s'||c=='S'){if(remoteSurveyPending)C5::cancel();remoteSurvey=remoteSurveyPending=false;Survey::visible=false;break;}
    if(c=='x'||c=='X'){if(remoteSurveyPending)break;if(Survey::visible&&ESP.getFreeHeap()>=32000)Survey::start(now);else Net::stop();break;}
    if(remoteSurveyPending)break;
    if(c=='l'||c=='L'){Survey::visible=remoteSurvey=false;surveyDetails=false;consolePage=true;break;}
    if(c=='n'||c=='N'){Survey::visible=remoteSurvey=false;Net::beginInput();}else if(c=='w'||c=='W'){Survey::visible=remoteSurvey=false;if(Net::savedOK&&!Net::bootHold)Net::resume();else if(!Net::savedOK&&!Net::bootHold)Net::beginInput();}else if(c=='r'||c=='R')Net::resume();else if(c=='c'||c=='C'){if(!Net::bootHold)Net::resume();}else if(c=='f'||c=='F')Net::forget();break;
   }return;}

  if(nav.mode()==NH::Mode::System){
   if(systemPage<2){for(char c:keys.word){if(c=='e'||c=='E'){retune(true);return;}if(c=='n'||c=='N'){retune(false);return;}if(c=='c'||c=='C'){enterCharge(now);return;}}}
   if(dx){systemPage=uint8_t((int(systemPage)+dx+5)%5);return;}
   if(systemPage<2&&enterEdge){commandOverlay=true;compatMode=1;auto& r=panelReply;r.len=0;r.text[0]=0;dispatch("FAULTS",r);scrollback.append(r.text);return;}
   if(systemPage==4&&enterEdge){if(fieldBusy()||!PowerStats::monitor.allow()){archive.last=NH::ArchiveState::Busy;return;}archive.save(evidence);return;}
   if(systemPage<2)for(char c:keys.word){if(c=='r'||c=='R'){PowerStats::reset();return;}}
  }

  for(char c:keys.word){if(nav.mode()==NH::Mode::Nfc&&(c=='s'||c=='S'))return;if(nav.mode()==NH::Mode::Radio&&radioPage==NH::RadioPage::Position&&(c=='s'||c=='S'))continue;if(c=='c'||c=='C'||c=='s'||c=='S'||c=='v'||c=='V'){commandOverlay=true;compatMode=1;choosingMode=false;char cmd[2]={c,0};auto& r=panelReply;r.len=0;r.text[0]=0;dispatch(cmd,r);scrollback.append(r.text);return;}}
  if(nav.mode()==NH::Mode::Radio){
   if(dx){if(!BenchRadio::active()&&!BenchGps::active&&!radioQueued()){radioPage=NH::radioPageMove(radioPage,dx);BenchRadio::txGuard.clear();radioNotice[0]=0;}return;}
   if(dy&&radioPage==NH::RadioPage::Profile){radioProfileRow=uint8_t((int(radioProfileRow)+dy+6)%6);return;}
   if(radioPage==NH::RadioPage::Position){for(char c:keys.word)if(c=='s'||c=='S'){saveWaypoint();return;}}
   if(!enterEdge)return;
   if(radioPage==NH::RadioPage::Receive||radioPage==NH::RadioPage::Position){if(radioQueued()||BenchRadio::active()||BenchGps::active){fieldCancel();radioNotice[0]=0;}else radioAction(radioPage==NH::RadioPage::Position?"GPS START":"LORA RX");return;}
   if(radioPage==NH::RadioPage::Profile){if(fieldBusy()||BenchRadio::fault)return;auto p=BenchRadio::profile;switch(radioProfileRow){case 0:radioAction(p.meshLongFast()?"LORA CONFIG 915000 125 9 7 12":"LORA CONFIG 906875 250 11 5 2B");return;case 1:p.khz=p.khz<902000||p.khz>=923000?902000:((p.khz/1000)+1)*1000;break;case 2:p.bw=p.bw==125?250:p.bw==250?500:125;break;case 3:p.sf=p.sf>=12?7:p.sf+1;break;case 4:p.cr=p.cr>=8?5:p.cr+1;break;default:p.sync=p.sync==0x12?0x34:p.sync==0x34?0x2B:0x12;break;}char cmd[48];snprintf(cmd,sizeof cmd,"LORA CONFIG %u %u %u %u %02X",p.khz,p.bw,p.sf,p.cr,p.sync);radioAction(cmd);return;}
   if(radioPage==NH::RadioPage::Test){if(BenchRadio::active()||radioQueued()){fieldCancel();return;}if(fieldBusy()||BenchRadio::fault||!BenchRadio::profile.txProfile()){testNotice(now);return;}BenchRadio::txGuard.arm(now);radioNotice[0]=0;}return;
  }
  if(nav.mode()==NH::Mode::Ble){if(dy){portENTER_CRITICAL(&BenchBle::mux);unsigned count=BenchBle::count;portEXIT_CRITICAL(&BenchBle::mux);if(dy<0)bleOffset=bleOffset>=4?bleOffset-4:0;else if(bleOffset+4<count)bleOffset+=4;return;}if(enterEdge){bleOffset=0;loadMode("BLE SCAN");return;}for(char c:keys.word){if(c=='x'||c=='X')loadMode("BLE CANCEL");break;}return;}
  if(nav.mode()==NH::Mode::Nfc){
   if(enterEdge){if(!Nfc::busy()&&!fieldBusy()){if(!nfcGuard.available(now)){nfcGuard.acknowledge(now);dirty=true;}else loadMode("NFC SCAN");}return;}
   for(char c:keys.word){if(c=='x'||c=='X'){nfcGuard.clear();fieldCancel();}else if((c=='w'||c=='W')&&nfcGuard.available(millis()))loadMode("NFC WRITE TEST");break;}return;
  }
  if(dx){modeRefresh(true);return;}if(dy){if(dy<0)modeScroll.older();else modeScroll.newer();return;}
  if(enterEdge){modeRefresh(true);return;}
  for(char c:keys.word){if(c==';')modeScroll.older();else if(c=='.')modeScroll.newer();break;}return;
 }
 // Standalone preserves draft and history when returning to the carousel.
 if(!escape)escPending=false;
 // CENTINEL overlay (Fn+C, Stage 3): swallow every key here so nothing leaks into the typed
 // draft underneath while it's shown; ESC closes it back to the terminal instead of the usual
 // double-ESC-to-exit-mode behavior below. Stage 3 corrective (ARGUS review of #38): explicitly
 // scoped to Wexp, not just gated on the flag -- Fn+T above can leave Wexp while the overlay is
 // still open (now also cleared there), but scoping the guard itself means a missed clear on some
 // future exit path can never again swallow input in Standalone or anywhere else.
 if(wexpStatus&&nav.mode()==NH::Mode::Wexp){if(escape){wexpStatus=false;terminalValid=false;dirty=true;}return;}
 // Dictionary overlay (Fn+D, Stage 4): swallow list-navigation keys while browsing, same scoped
 // pattern as the WEXP overlay above (guard requires nav.mode()==Standalone, not just the flag).
 // Gated on !commandOverlay so that once Enter/+/e hand off into an alias edit (commandOverlay=
 // true, dictionaryEdit=true), this block steps aside and the dictionaryEdit-escape line just
 // below takes over; escaping *that* edit clears commandOverlay/dictionaryEdit but leaves
 // dictOverlay set, so the very next key re-enters this block showing the list again -- exactly
 // mirroring how the old dedicated Dictionary mode handled escape-from-edit before Stage 4.
 if(dictOverlay&&nav.mode()==NH::Mode::Standalone&&!commandOverlay){
  unsigned n=dictionaryCount();
  if(escape){dictOverlay=false;terminalValid=false;dirty=true;return;}
  if(dy&&n){dictionarySelected=unsigned((int(dictionarySelected)+int(n)+dy)%int(n));return;}
  if(dx&&n){dictionarySelected=unsigned((int(dictionarySelected)+int(n)+dx*int(NH::Type::BODY_ROWS))%int(n));return;}
  const auto* e=customAt(dictionarySelected);
  if(keys.del&&e){dictionaryCommand("ALIAS DEL ",e->name);return;}
  if(enterEdge){if(e){dictionaryCommand("ALIAS SET ",e->name," ");}else{const auto& entry=NH::dictionary[dictionarySelected];scrollback.append(entry.name);scrollback.append(entry.detail);keyboard.reset();commandOverlay=true;dictionaryEdit=true;terminalValid=false;}return;}
  for(char c:keys.word){if(c=='+'||c=='n'||c=='N'){dictionaryCommand("ALIAS SET ");return;}if((c=='e'||c=='E')&&e){char tail[72];snprintf(tail,sizeof tail," %s",e->target);dictionaryCommand("ALIAS SET ",e->name,tail);return;}}
  return;
 }
 if(escape&&dictionaryEdit){keyboard.reset();commandOverlay=false;dictionaryEdit=false;terminalValid=false;return;}
 if(escape){if(keys.fn||(escPending&&now-escAt<=500)){choosingMode=false;keyboard.reset();commandOverlay=false;nav.home();terminalValid=false;escPending=false;}else{keyboard.reset();choosingMode=false;escPending=true;escAt=now;}return;}
 // With the fix above, dy can only be nonzero here via Fn (a bare period/semicolon now falls
 // through to keyboard.add() below instead of reaching this block). Fn alone keeps its existing
 // meaning, command history; Fn+Shift recovers the scrollback scroll that a bare keypress used
 // to give, since Fn was already the only modifier arrowFor looked at before this patch -- Shift
 // was never distinguished here previously, so this doesn't take anything away.
 if(dy){if(keys.fn){if(keys.shift){if(dy<0)scrollback.older();else scrollback.newer();}else{if(dy<0)keyboard.previous();else keyboard.next();}}else{if(dy<0)scrollback.older();else scrollback.newer();}return;}if(dx<0){keyboard.left();return;}if(dx>0){keyboard.right();return;}
 if(keys.del){keyboard.del();return;}
 if(enterEdge){
  if(!keyboard.n)return;
  char cmd[MAX_CMD+1];snprintf(cmd,sizeof cmd,"%s",keyboard.draft);char normalized[MAX_CMD+1];snprintf(normalized,sizeof normalized,"%s",cmd);for(char* p=normalized;*p;++p)*p=toupper((unsigned char)*p);
  if(!strcmp(normalized,"MENU")){choosingMode=false;keyboard.reset();if(commandOverlay){commandOverlay=false;dictionaryEdit=false;}else nav.home();return;}
  if(!strcmp(normalized,"CLS")||!strcmp(normalized,"CLEAR")){scrollback.clear();keyboard.clear();localError=false;scrollback.append("Screen cleared. H for help.");return;}
  // Local-interactive-only navigation shortcuts (PHOSPHOR-Spec section B). These move the
  // deck/carousel directly and are never routed through dispatch(), so USB automation and
  // scripted M/MODE numbers are untouched -- only a human typing in the on-device Terminal
  // reaches this block. Each also drops commandOverlay/dictionaryEdit (same as the existing
  // MENU command) so displayTick() actually shows the card just jumped to, instead of still
  // prioritizing the overlay the shortcut was typed from.
  // KEYTRACE: local-only toggle for the keyboard trace above. The ON line carries this binary's
  // compile time, so it also proves which build is actually on the device.
  if(!strcmp(normalized,"KEYTRACE")){keyboard.reset();keyTrace=!keyTrace;scrollback.offset=0;scrollback.append(keyTrace?"KEYTRACE ON / build " __DATE__ " " __TIME__ " / ~T e = derived, not raw / use dummy text":"KEYTRACE OFF");return;}
  if(!strcmp(normalized,"NFC")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;nav.selected=uint8_t(NH::Mode::Nfc);enterInstrument();return;}
  if(!strcmp(normalized,"GPS")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;deck.reset();nav.selected=uint8_t(NH::Mode::Radio);enterInstrument();radioPage=NH::RadioPage::Position;return;}
  if(!strcmp(normalized,"MESH")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;deck.select(10,nav.selected);deck.enter();return;}
  if(!strcmp(normalized,"ARCHIVE")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;deck.reset();nav.selected=uint8_t(NH::Mode::System);enterInstrument();systemPage=4;return;}
  if(!strcmp(normalized,"SAVE")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;deck.reset();nav.selected=uint8_t(NH::Mode::System);enterInstrument();systemPage=4;if(fieldBusy()||!PowerStats::monitor.allow())archive.last=NH::ArchiveState::Busy;else archive.save(evidence);return;}
  // WIFI/BLE/LORA: local-only shorthand for MODE 14/13/24, same no-op-radio semantics as
  // typing the number. Rewritten here (not in CommandDictionary::expand(), which dispatch()
  // also uses for USB) so these stay unreachable from scripted/USB automation -- finding #4
  // from the independent V5 review (ARGUS/JANUS): the shared-dictionary version expanded for
  // USB dispatch too, contrary to the local-only intent of these shortcuts.
  if(!strcmp(normalized,"WIFI")){snprintf(cmd,sizeof cmd,"MODE 14");snprintf(normalized,sizeof normalized,"MODE 14");}
  else if(!strcmp(normalized,"BLE")){snprintf(cmd,sizeof cmd,"MODE 13");snprintf(normalized,sizeof normalized,"MODE 13");}
  else if(!strcmp(normalized,"LORA")){snprintf(cmd,sizeof cmd,"MODE 24");snprintf(normalized,sizeof normalized,"MODE 24");}
  {char probe[MAX_CMD+1]{};if(healthCommand(cmd)||(NH::normalize(cmd,probe,sizeof probe)&&NH::expand(probe,sizeof probe)&&userAliases.resolve(probe,sizeof probe)&&(healthCommand(probe)||!strncmp(probe,"ZT KEY SET",10)))){memset(keyboard.draft,0,sizeof keyboard.draft);memset(keyboard.saved,0,sizeof keyboard.saved);keyboard.reset();memset(cmd,0,sizeof cmd);memset(normalized,0,sizeof normalized);memset(probe,0,sizeof probe);scrollback.offset=0;scrollback.append("> SECRET COMMAND [withheld]",true);scrollback.append("ERR provisioning is USB only; nothing stored");localError=true;return;}memset(probe,0,sizeof probe);}
  char echo[MAX_CMD+24];snprintf(echo,sizeof echo,"%s> %s",promptName(),cmd);scrollback.offset=0;scrollback.append(echo,true);keyboard.remember();auto& result=panelReply;result.len=0;result.text[0]=0;dispatch(cmd,result);if(!strncmp(result.text,"C5 request started",18)){localC5Pending=true;localC5Started=C5::started;scrollback.append("C5 request sent / waiting for frame...");}else scrollback.append(result.text);if(choosingMode||!strncmp(result.text,"DICT ",5)){size_t rows=0;for(const char* q=result.text;*q;){size_t len=strcspn(q,"\n");rows+=(len?((len+NH::LargeScrollback::COLS-1)/NH::LargeScrollback::COLS):1);q+=len;if(*q)++q;}scrollback.offset=rows>NH::LargeScrollback::VIEW?rows-NH::LargeScrollback::VIEW:0;if(scrollback.offset>scrollback.maxOffset())scrollback.offset=scrollback.maxOffset();}localError=!strncmp(result.text,"ERR",3)||!strncmp(result.text,"Unknown",7);return;
 }
 for(char c:keys.word){keyboard.add(c);scrollback.offset=0;}

}
static const char* healthReset(){
 switch(esp_reset_reason()){
 case ESP_RST_POWERON:return "POWERON";
 case ESP_RST_SW:return "SW";
 case ESP_RST_PANIC:return "PANIC";
 case ESP_RST_BROWNOUT:return "BROWNOUT";
 case ESP_RST_INT_WDT:case ESP_RST_TASK_WDT:case ESP_RST_WDT:return "WDT";
 default:return "OTHER";
 }
}
static void healthTick(uint32_t now){
 // No radio start, DNS, SNTP or extra task. ECO uses the same already-up
 // Wi-Fi gate as NORMAL; CHARGE ONLY bypasses the scheduler completely.
 bool link=Net::station&&Net::wasConnected&&WiFi.status()==WL_CONNECTED;
 bool clear=!fieldBusy()&&!Survey::running&&!Web::active()&&!Net::joining&&!Net::input&&!Net::pending&&!wx.phase&&!C5::phase&&PowerStats::monitor.allow()&&ESP.getFreeHeap()>=32000;
 bool permit=NHHealth::allowed(healthPush.enrolled,link,clear,chargeGate.engaged());
 uint64_t mono=uint64_t(esp_timer_get_time()/1000);
 NHHealth::Snapshot sample;const NHHealth::Snapshot* ptr=nullptr;
 if(healthPush.wantsSample(now,mono,permit)){
  sample.uptime=uint32_t(mono/1000);sample.heapMin=ESP.getMinFreeHeap();sample.heapFree=ESP.getFreeHeap();sample.cpuMhz=ESP.getCpuFreqMHz();
  sample.eco=ecoMode;sample.reset=healthReset();
  if(PowerStats::count&&uint32_t(now-PowerStats::last)<=5000u)sample.batteryMv=PowerStats::mv;
  if(PowerStats::extraSeen&&uint32_t(now-PowerStats::extraAt)<=3000u){sample.cpu0=PowerStats::cpu[0];sample.cpu1=PowerStats::cpu[1];}
  // Raw bench counters only; no claims about Meshtastic/CAD or a complete
  // GSV group. No GNSS coordinates or radio payload enter this record.
  if(BenchRadio::attempted){sample.radioTx=BenchRadio::txCount;sample.radioRx=BenchRadio::packets;}
  sample.radioFaults=healthRadioFaults;
  ptr=&sample;
 }
 healthPush.step(now,mono,permit,ptr);
}

void localC5Tick(){
 if(remoteSurveyPending&&(!C5::phase||C5::automatic||C5::started!=remoteSurveyAt)){remoteSurveyPending=false;modeScroll.clear();modeScroll.append(C5::started==remoteSurveyAt&&C5::frame.done?C5::frame.text:C5::status);modeScroll.offset=modeScroll.count>5?modeScroll.count-5:0;dirty=true;}
 if(!localC5Pending)return;
 if(C5::started!=localC5Started){localC5Pending=false;scrollback.append("C5 result superseded; use WR for latest.");dirty=true;return;}
 if(C5::phase&&!C5::automatic)return;
 localC5Pending=false;char summary[180];snprintf(summary,sizeof summary,"%s: %s (%lu ms)",C5::last,C5::status,(unsigned long)C5::elapsed);scrollback.append(summary);if(C5::why[0])scrollback.append(C5::why);if(C5::frame.done){scrollback.append(C5::frame.text);if(C5::frame.truncated)scrollback.append("C5 response truncated");}dirty=true;
}
// Same face as every other screen. Scrollback wraps at 29 columns, so nothing is cut.
void terminalInk(int x,int y,const char* s,uint16_t c){text(x,y,s,c);}
// Stage 3: CENTINEL's dashboard, reused verbatim from the deleted carousel-extra card (see
// Stage 2/Stage 1 precedent of reusing draw bodies rather than rewriting them). Reads the same
// C5::peer/C5::health() state the existing heartbeat already maintains -- no new polling, no
// second connection owner; WEXP's own C5 PING/STATUS/PEER/INFO commands are untouched.
void wexpStatusScreen(){
 auto& d=M5Cardputer.Display;d.setBrightness(activeBrightness());d.fillScreen(BG);
 char b[64];const uint32_t now=millis();
 plateHeader("C5 / CENTINEL","WEXP");
 const bool fresh=C5::peer.fresh(now);const char* health=C5::health();const bool online=!strcmp(health,"ONLINE");
 row(0,health,online?SIGNAL:AMBER);d.fillCircle(230,24,4,online?SIGNAL:AMBER);
 if(online)snprintf(b,sizeof b,"RTT %lu ms / FAILS %u",(unsigned long)C5::heartbeatMs,C5::beatFailures);else snprintf(b,sizeof b,"RTT NOT CURRENT");row(1,b);
 row(2,fresh?L("PEER / FRESH"):C5::peer.seen?L("PEER / STALE"):L("PEER / NOT OBSERVED"),fresh?SIGNAL:AMBER);
 if(C5::peer.seen)paragraph(NH::Type::bodyY(3),C5::peer.version,2,VIOLET);
 BenchBle::peerText(b,sizeof b,now);row(5,b,MUTED);
 if(online){snprintf(b,sizeof b,"PING AGE %lus / BLE EXT",(unsigned long)(now-C5::heartbeatAt)/1000);row(6,b,MUTED);}
 footer("ESC / FN+C TERMINAL");
}
void statusScreen(){auto& d=M5Cardputer.Display;
 if(nav.mode()==NH::Mode::Wexp&&wexpStatus){wexpStatusScreen();return;}
 if(nav.mode()==NH::Mode::Standalone&&dictOverlay){dictionaryScreen();return;}
 const uint16_t green=settings.highContrast?SIGNAL:rgb565(99,196,72),pink=NEON,black=0;
 static char previous[NH::LargeScrollback::VIEW][NH::LargeScrollback::COLS+1]{};static bool colors[NH::LargeScrollback::VIEW]{};static char oldPrompt[40]{};static size_t oldCursor=99;static uint8_t oldBright=0;
 const bool fresh=!terminalValid;
 if(fresh){d.setBrightness(activeBrightness());oldBright=activeBrightness();d.fillScreen(black);memset(previous,0,sizeof previous);oldPrompt[0]=0;oldCursor=99;d.drawFastHLine(0,NH::Type::TERM_RULE,240,NEON);terminalValid=true;}
 if(oldBright!=activeBrightness()){d.setBrightness(activeBrightness());oldBright=activeBrightness();}
 // Rows sit closer than one glyph cell, so a change redraws the whole block: clearing a single row
 // would clip the descenders of the row above it. Typing only touches the prompt.
 const size_t first=scrollback.start();bool changed=false;for(size_t i=0;i<NH::LargeScrollback::VIEW;++i)if(strcmp(previous[i],scrollback.at(first+i))||colors[i]!=scrollback.isInput(first+i))changed=true;
 if(changed){if(!fresh)d.fillRect(0,0,240,NH::Type::TERM_RULE,black);for(size_t i=0;i<NH::LargeScrollback::VIEW;++i){const char* r=scrollback.at(first+i);const bool input=scrollback.isInput(first+i);terminalInk(LEFT,int(i)*NH::Type::TERM_PITCH,r,input?pink:(i%2?IVORY:green));snprintf(previous[i],sizeof previous[i],"%s",r);colors[i]=input;}}
 char prompt[40];const char* name=choosingMode?"MODE":promptName();size_t prefix=strlen(name)+2,cap=NH::LargeScrollback::COLS-prefix;size_t tail=keyboard.pos>cap?keyboard.pos-cap:0;snprintf(prompt,sizeof prompt,"%s> %.*s",name,int(cap),keyboard.draft+tail);size_t cursor=prefix+keyboard.pos-tail;
 if(strcmp(oldPrompt,prompt)||oldCursor!=cursor){d.fillRect(0,NH::Type::TERM_PROMPT,240,NH::Type::H-NH::Type::TERM_PROMPT,black);terminalInk(LEFT,NH::Type::TERM_PROMPT-1,prompt,pink);d.fillRect(LEFT+int(cursor)*NH::Type::CELL_W,133,NH::Type::CELL_W-1,2,pink);snprintf(oldPrompt,sizeof oldPrompt,"%s",prompt);oldCursor=cursor;}
}
void displayTick(uint32_t now){
 nav.tick(now);if(!displayOK)return;auto next=nav.state(now);
 const bool changed=next!=shown;
 if(changed){shown=next;dirty=true;terminalValid=false;}
 if(!dirty)return;
 static uint32_t lastDraw=0;
 if(!changed&&uint32_t(now-lastDraw)<50)return;
 lastDraw=now;
 if(!changed && next!=NH::Screen::Status){dirty=false;return;}
 if(!(next==NH::Screen::Status&&(commandOverlay||(nav.inMode&&(nav.mode()==NH::Mode::Standalone||nav.mode()==NH::Mode::Wexp)))))terminalValid=false;
 if(next==NH::Screen::Idle){BenchRadio::txGuard.clear();M5Cardputer.Display.setBrightness(0);M5Cardputer.Display.fillScreen(BG);}
 else if(next==NH::Screen::Boot){art(activeBrightness());}
 else if(commandOverlay)statusScreen();
 else if(deck.open)localDeckScreen();
 else if(!nav.inMode)carouselScreen();
 else if(nav.mode()==NH::Mode::Standalone||nav.mode()==NH::Mode::Wexp)statusScreen();
 else if(nav.mode()==NH::Mode::Settings)settingsScreen();
 else if(nav.mode()==NH::Mode::Network){M5Cardputer.Display.setBrightness(activeBrightness());if(consolePage)webScreen();else networkScreen();}
 else if(nav.mode()==NH::Mode::System){M5Cardputer.Display.setBrightness(activeBrightness());systemScreen();}
 else instrumentScreen();
 dirty=false;
}
}
void setup(){
 Serial.begin(115200);auto cfg=M5.config();cfg.internal_mic=false;cfg.internal_spk=false;M5Cardputer.begin(cfg,true);auto& d=M5Cardputer.Display;d.setRotation(0);if(d.width()!=240||d.height()!=135)d.setRotation(2);
 Console::displayOK=d.width()==240&&d.height()==135;
 // Physical opt-in after any reboot: brownouts may appear as a subsequent software reset.
 Console::nfcGuard.begin(true);
 // 21 Dec: dropped the stale "K: MESHCORE" claim -- K's shortcut pointed at 4CAST's now-removed
 // carousel slot and never actually jumped to MESHCORE (M did). See LocalDeck.h / neonExtra().
 Console::scrollback.append("NIGHT HERON / CORE-03 candidate\nH help / D dictionary\nM: MESHCORE\n");Console::evidence.boot=esp_random();
 if(!setCpuFrequencyMhz(NH::powerClock(false))||ESP.getCpuFreqMHz()!=NH::powerClock(false))Console::powerNotice="CPU CHANGE FAILED";
 Console::nav.begin(millis());Console::loadSettings();Console::loadAliases();Console::loadWaypoint();Console::FourCastUi::load();Console::MeshUi::loadKey();if(Console::displayOK&&Console::settings.bootSeconds)Console::art(Console::activeBrightness());Net::load(millis());Net::bootAuto(Console::settings.autoConnect);PowerStats::record(1,esp_reset_reason());
 // No blocking splash delay, no Wi-Fi or external reader initialization at boot.
 Console::usbReply.begin("Night Heron R03.2-EDGE-WEXP / CLI4 / NH-CORE-03 + 4CAST CANDIDATE / HELP\n");
}
void loop(){
 M5Cardputer.update();if(Console::chargeTick(millis())){delay(100);return;}
 Console::localC5Tick();Console::keyboardTick();if(Console::chargeGate.engaged()){delay(100);return;}
 Console::serialTick();uint32_t now=millis();
 if(Console::nfcGuard.expire(now))dirty=true;Nfc::tick(now);BenchBle::tick(now);BenchRadio::tick(now);BenchGps::tick(now);NHMesh::tick(now,PowerStats::monitor.allow());Console::fieldTick(now);if(!Console::fieldBusy()&&!Survey::running&&!Web::isolatedAP&&PowerStats::monitor.allow())Net::tick(now);Console::FourCastUi::tick(now);Console::healthTick(now);if(!Console::wx.phase&&!Console::healthPush.phase&&(!Survey::running||Survey::remoteActive))C5::tick(now);Console::localC5Tick();Web::tick();
 static bool oldNfcFault=false,oldRadioFault=false;static unsigned oldBeats=0;bool nf=Nfc::state==Nfc::ERROR||Nfc::rfWarning;if(nf&&!oldNfcFault)PowerStats::record(6,Nfc::lastAck);oldNfcFault=nf;if(BenchRadio::fault&&!oldRadioFault){PowerStats::record(7,uint32_t(int32_t(BenchRadio::code)));if(Console::healthRadioFaults<UINT32_MAX)++Console::healthRadioFaults;}oldRadioFault=BenchRadio::fault;if(C5::beatFailures>oldBeats)PowerStats::record(8,C5::beatFailures);oldBeats=C5::beatFailures;
 if(Console::nav.bootDone&&Console::nav.inMode&&Console::nav.mode()==NH::Mode::System&&Console::nav.state(now)==NH::Screen::Status&&!Console::fieldBusy()&&!Survey::running)PowerStats::readings(now);
 if(Console::nav.bootDone)PowerStats::tick(now,Console::nav.inMode&&Console::nav.mode()==NH::Mode::System&&Console::nav.state(now)==NH::Screen::Status,Console::fieldBusy()||Survey::running||Web::active()||Net::joining||C5::phase);if(Survey::running&&!PowerStats::monitor.allow())Survey::stop();else Survey::tick(now);if(!Console::fieldBusy()&&!Survey::running&&!Web::active()&&!C5::phase&&!Console::healthPush.phase)PowerStats::transmit(Console::settings.logMode,now);
 static const char* prev=nullptr;static const char* netPrev=nullptr;static uint32_t prevStart=0;static const char* prevHealth=nullptr;if(C5::status!=prev||Net::status!=netPrev||prevStart!=C5::started||prevHealth!=C5::health()){prev=C5::status;netPrev=Net::status;prevStart=C5::started;prevHealth=C5::health();dirty=true;}
 static uint32_t lastSystemRefresh=0;
 if(Console::nav.inMode&&!Console::commandOverlay&&(Console::nav.mode()==NH::Mode::System||Console::nav.mode()==NH::Mode::Radio||(Console::nav.mode()==NH::Mode::Network&&Console::consolePage)||(Console::nav.mode()==NH::Mode::Wexp&&Console::wexpStatus))&&Console::nav.state(now)==NH::Screen::Status&&now-lastSystemRefresh>=NH::panelRefreshMs(Console::fieldBusy()||Survey::running||Web::active())){lastSystemRefresh=now;dirty=true;}
 Console::MeshUi::tick(now,Console::deck.open&&Console::deck.extra==1&&Console::nav.state(now)==NH::Screen::Status);Console::evidenceTick();if(Console::deck.open&&Console::deck.extra!=3&&Console::nav.state(now)==NH::Screen::Status){static uint32_t lastDeckDraw=0;if(now-lastDeckDraw>=NH::panelRefreshMs(Console::fieldBusy()||Survey::running||C5::phase)){lastDeckDraw=now;dirty=true;}}Console::displayTick(now);delay(Nfc::state==Nfc::EMULATING?1:(ecoMode&&!Console::fieldBusy()&&!Survey::running&&!Web::active()&&!Net::joining&&!C5::phase?20:10));
}
