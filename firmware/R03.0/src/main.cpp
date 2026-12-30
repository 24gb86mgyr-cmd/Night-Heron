#include <Arduino.h>
#include <M5Cardputer.h>
#include "AdvianSSH.h"
#include "AdvUplinkPort.h"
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
#include <algorithm>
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
#include "Release.h"
#include "NeonIcons.h"
#include "Universal.h"
#include "LabSurvey.h"
#include "EdgeEvidence.h"

// Shared dispatcher; USB framing is independent of the local keyboard terminal.
static bool dirty=true;
static bool ecoMode=false;
#include "Nfc.h"
#include "NHNetwork.h"
#include "FourCastClient.h"
#include "FourCastSettings.h"
#include "LanTime.h"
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
// NETWORK is showing its CONSOLE page (isolated local web).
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
static NHTime::Client lanTime;static const char* clockFrom=""; // who set the mesh clock: NEXUS, or USB (MESH TIME), which always wins
static uint32_t escAt=0;static bool escPending=false;constexpr uint32_t ESC_AGAIN_MS=3000; // ESC clears the line; a second one, while the prompt says so, goes home
static bool enterWas=false;
static bool escWas=false;
static bool aliasStore(const NH::UserAliases& v){Preferences p;if(!PowerStats::monitor.allow()||!p.begin("nh-alias",false))return false;bool ok=p.putBytes("table",&v,sizeof v)==sizeof v;p.end();return ok;}
static void loadAliases(){Preferences p;if(p.begin("nh-alias",true)){if(p.getBytesLength("table")==sizeof userAliases){p.getBytes("table",&userAliases,sizeof userAliases);if(!userAliases.valid())userAliases.repair();}p.end();}}
static bool systemFromSettings=false;static uint8_t settingsRow=0;static bool dictionaryEdit=false;static uint8_t systemPage=0;
static void applySettings(){nav.bootMs=uint32_t(settings.bootSeconds)*1000;nav.idleMs=uint32_t(settings.idleSeconds)*1000;dirty=true;}
static void loadSettings(){Preferences p;NH::UserSettings v;NH::DeviceSettings old;if(p.begin("nh-ui",true)){if(p.getBytesLength("config2")==sizeof v&&p.getBytes("config2",&v,sizeof v)==sizeof v&&v.valid())settings=v;else if(p.getBytesLength("config")==sizeof old&&p.getBytes("config",&old,sizeof old)==sizeof old&&old.valid())settings.migrate(old);p.end();}applySettings();}
static bool saveSettings(){if(!settingsDraft.valid()||!PowerStats::monitor.allow())return false;Preferences p;if(!p.begin("nh-ui",false))return false;bool ok=p.putBytes("config2",&settingsDraft,sizeof settingsDraft)==sizeof settingsDraft;p.end();if(ok){settings=settingsDraft;applySettings();}return ok;}

// user@host:path$, as on any Linux board; the path is the mode.
static const char* promptText(){static char b[24];snprintf(b,sizeof b,"heron@nh:%s$ ",compatMode==1?"~":compatMode==26?"/c5":compatMode==13?"/ble":compatMode==14?"/wifi":compatMode==24?"/lora":compatMode==5?"/i2c":"/mode");return choosingMode?"Mode number: ":b;}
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
// The SD card shares the LoRa radio's SPI bus. After a radio fault the chip may still hold it.
static bool sdBlocked(){return fieldBusy()||BenchRadio::fault||BenchRadio::switchEnabled||!PowerStats::monitor.allow();}
static const char* sdFault(){return BenchRadio::fault?"RADIO FAULT: REBOOT":BenchRadio::switchEnabled&&!fieldBusy()?"RF SWITCH STILL ON":nullptr;}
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
// Fn+C in WEXP: the live C5 health and peer screen over the terminal.
static bool wexpStatus=false;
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
 if(deck.open&&deck.index(nav.selected)==NH::DICTIONARY_CARD)return S::Dictionary;
 if(nav.inMode&&nav.mode()!=NH::Mode::Standalone&&nav.mode()!=NH::Mode::Wexp){switch(nav.mode()){case NH::Mode::Radio:return radioPage==NH::RadioPage::Position?S::Gnss:S::Lora;case NH::Mode::Ble:return S::Ble;case NH::Mode::Network:return consolePage?S::Console:S::Wifi;case NH::Mode::Nfc:return S::Nfc;case NH::Mode::System:return S::System;case NH::Mode::Settings:return S::Settings;default:break;}}
 switch(compatMode){case 5:return S::Bus;case 13:return S::Ble;case 14:return S::Wifi;case 24:return S::Lora;case 26:return S::Wexp;default:return S::Local;}}
static bool listCommands(const char* cmd,Reply& out,bool scoped){
 char verb[128];snprintf(verb,sizeof verb,"%s",cmd);NH::ListAsk ask;unsigned page=1;
 if(!NH::listAsk(verb,ask)){char* last=strrchr(verb,' ');if(!last||last[1]<'1'||last[1]>'9')return false;char* end=nullptr;const unsigned long v=strtoul(last+1,&end,10);if(*end||v>999)return false;page=unsigned(v);*last=0;if(!NH::listAsk(verb,ask))return false;}
 const auto scope=ask.named?ask.scope:listScope(scoped);const unsigned per=ask.details?10:20;unsigned total=0,i=0;
 auto included=[&](const NH::Command& e){return ask.all?!ask.named||NH::scopeMatch(scope,e.name):NH::scopeMatch(scope,e.name)&&!NH::advancedCommand(e.name);};
 for(const auto& e:NH::dictionary)if(included(e))++total;const unsigned pages=total?(total+per-1)/per:1;if(page>pages){out.add("ERR page %u/%u\n",page,pages);return true;}
 out.add("%s %u/%u\n",ask.all&&!ask.named?"ALL COMMANDS":NH::scopeName(scope),page,pages);
 for(const auto& e:NH::dictionary){if(!included(e))continue;const unsigned index=i++;if(index<(page-1)*per||index>=page*per)continue;out.add("%s%s%s\n",e.name,*e.alias?" / ":"",e.alias);if(ask.details)out.add("  %s\n",e.detail);}
 if(page<pages)out.add("NEXT: %s %u\n",verb,page+1);else if(!ask.all)out.add("LS -A lists them all\n");return true;
}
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
// 4CAST has no card; the Terminal's 4CAST commands use these.
namespace FourCastUi { const NHWeather::Settings& config(); bool configSaved(); void command(const char* c,uint32_t now); void ageText(char* out,size_t n,uint32_t s); const char* currentNotice(); }
void dispatch(const char* raw,Reply& out,bool scoped=true){
 if(healthCommand(raw)){out.add("ERR health provisioning is USB only\n");return;}
 char cmd[MAX_CMD+1]{};if(strlen(raw)>MAX_CMD||!NH::normalize(raw,cmd,sizeof cmd)||!NH::simplify(cmd,sizeof cmd,userAliases)){out.add("ERR command length or invalid ASCII\n");return;}
 if(listCommands(cmd,out,scoped)){++commands;dirty=true;return;}if(!NH::expand(cmd,sizeof cmd)||!userAliases.resolve(cmd,sizeof cmd)){out.add("ERR command length or invalid ASCII\n");return;}
 if(healthCommand(cmd)){out.add("ERR health provisioning is USB only\n");return;}
 // Compatibility selection is logical only; never silently activate drivers.
 if(scoped){
  char original[MAX_CMD+1]{};NH::normalize(raw,original,sizeof original);
  if(!strcmp(original,"WEXP")||!strcmp(original,"C5 BRIDGE")||!strcmp(original,"ESP32-C5 BRIDGE"))snprintf(cmd,sizeof cmd,"MODE WEXP");
  if(compatMode==26&&!choosingMode){if(!strcmp(original,"LS")||!strcmp(original,"COMMANDS"))snprintf(cmd,sizeof cmd,"C5 COMMANDS");}
  if(!strncmp(cmd,"LOCAL ",6)){dispatch(cmd+6,out,false);return;}
  if(!strcmp(cmd,"MODE")){choosingMode=true;out.add("Select mode:\n");for(unsigned i=0;i<26;++i)out.add("%u. %s%s\n",i+1,i==25?"ESP32-C5 BRIDGE":NH::compatModes[i].name,NH::compatModes[i].selectable?"":" [unavailable]");out.add("Mode Number > (or M <name>)\n");return;}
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
 }else if(!strcmp(cmd,"SCAN"))snprintf(cmd,sizeof cmd,"SURVEY START");
 auto is=[&](const char* s){return strcmp(cmd,s)==0;};
 if(is("MESH STATUS")){out.add("MESHCORE=%s\nPROFILE=%s\nTX=%s\nRX=%lu TX_COUNT=%lu FAIL=%lu BLOCKED=%lu\nCONTACTS=%u INBOX=%u\nUTC=%lu\n",NHMesh::active()?"ACTIVE":"IDLE",NHMesh::lab?"LAB 915 / BW500":"BOSTON 910.525 / BW62.5",NHMesh::policy.allowed(millis())?"ARMED":"LOCKED",(unsigned long)NHMesh::rxCount,(unsigned long)NHMesh::txCount,(unsigned long)NHMesh::failCount,(unsigned long)NHMesh::blocked,NHMesh::contacts(),NHMesh::count,(unsigned long)NHMesh::clockSource.getCurrentTime());return;}
 if(!strncmp(cmd,"MESH TIME ",10)){char* end=nullptr;unsigned long t=strtoul(cmd+10,&end,10);if(fieldBusy()||!end||*end||t<1704067200ul||t>2147483647ul){out.add("ERR idle required; MESH TIME <UTC epoch seconds>\n");return;}NHMesh::clockSource.setCurrentTime(uint32_t(t));clockFrom="USB";out.add("Mesh clock set / volatile until reboot\n");return;}
 if(is("LORA STOP")&&NHMesh::active()){out.add("ERR MeshCore owns radio; exit module or FIELD CANCEL\n");return;}
 // Do not show arbitrary input (e.g. accidentally pasted credentials) on the LCD.
 const char* label="COMMAND";
 const char* known[]={"HELP","PING","VERSION","INFO","SYSTEM","MEMORY","UPTIME","POWER","NETINFO","CAPS","BUS INFO","C5 INFO","NFC INFO","NFC SCAN","NFC STATUS","NFC NDEF","NFC CANCEL","DISPLAY STATUS","WEB STATUS","MARKET STATUS","TAPE","CONNECT","STATUS","DICT","ALIASES","CLEAR","ZT","ZT STATUS","ZT HELP","ARCHIVE STATUS","ARCHIVE SAVE","ARCHIVE STORAGE"};
 for(const auto* k:known)if(is(k)){label=k;break;}
 if(NH::weatherRequest(cmd))label="4CAST";else if(!strncmp(cmd,"HEX ",4))label="HEX";else if(!strncmp(cmd,"DEC ",4))label="DEC";
 snprintf(lastCommand,sizeof lastCommand,"%s",label);++commands;dirty=true;
 // The same basics in every mode, one per row of the panel; a mode only adds its own.
 if(is("HELP")){
  out.add("NIGHT HERON / BASICS\n");for(const auto& e:NH::basics)out.add("%-7s %s\n",e.key,e.what);
  if(scoped&&compatMode==24)out.add("LORA ALSO: INIT, RX\nNo automatic TX.\n");
  if(scoped&&compatMode==26)out.add("C5 ALSO: SCAN 24, SCAN 5\nRESULT, CHANNEL, TIME\nCAPS, HOST, COMMANDS\nFn+C: live C5 status\n");
  out.add("Fn+T: Terminal anywhere\nFn+D: DICT  Fn+R: P4 SSH\nFn+up/down: history\n");
 }
 else if(is("STOP")){const bool c5=C5::phase&&!C5::automatic,any=fieldBusy()||Survey::running||c5;if(Survey::running)Survey::stop();if(c5)C5::cancel();if(fieldBusy())fieldCancel();out.add(any?"Stopped.\n":"Nothing is running.\n");}
 else if(is("CD")||!strncmp(cmd,"CD ",3)||!strncmp(cmd,"OPEN ",5))out.add("CD opens cards on the Cardputer itself.\n");
 else if(is("DICT")||!strncmp(cmd,"DICT ",5)||is("ALIASES")){
  char term[MAX_CMD+1]{};unsigned page=1,total=0;bool aliases=is("ALIASES");
  if(!aliases&&!NH::dictionaryQuery(!strncmp(cmd,"DICT ",5)?cmd+5:"",term,sizeof term,page)){out.add("ERR DICT [term] [page]\n");return;}
  if(aliases){for(const auto& e:userAliases.entries)if(*e.name)out.add("%s = %s (yours)\n",e.name,e.target);for(const auto& e:NH::dictionary)if(*e.alias)out.add("%s = %s\n",e.alias,e.name);return;}
  for(const auto& e:NH::dictionary)if(NH::dictionaryMatch(e,term))++total;
  const unsigned per=*term?7:14;unsigned pages=(total+per-1)/per;
  if(!total){out.add("No dictionary matches\n");return;}if(page>pages){out.add("ERR page %u/%u\n",page,pages);return;}
  out.add("DICT %s %u/%u (%u)\n",term,page,pages,total);unsigned i=0;
  for(const auto& e:NH::dictionary)if(NH::dictionaryMatch(e,term)){
   if(i>=per*(page-1)&&i<per*page){
    out.add("%s%s%s\n",e.name,*e.alias?" / ":"",e.alias);
    if(*term)out.add("  %s\n",e.detail);
   }
   ++i;
  }
  if(page<pages)out.add("Next: D%s%s %u\n",*term?" ":"",term,page+1);
 }
 else if(is("ALIAS")||is("ALIAS LIST")||!strncmp(cmd,"ALIAS LIST ",11)){unsigned page=1;if(!strncmp(cmd,"ALIAS LIST ",11)){char* end=nullptr;unsigned long v=strtoul(cmd+11,&end,10);if(*end||v<1||v>4){out.add("ERR ALIAS LIST 1-4\n");return;}page=v;}unsigned n=0;for(const auto& e:userAliases.entries)if(*e.name){if(n>=(page-1)*8&&n<page*8)out.add("%s = %s\n",e.name,e.target);++n;}out.add("%u of %u yours\nNew: G=GPS START\nRemove: UNALIAS G\n",n,NH::UserAliases::CAP);}
 else if(!strncmp(cmd,"ALIAS SET ",10)||!strncmp(cmd,"ALIAS DEL ",10)){
  if(fieldBusy()||Survey::running||Net::joining){out.add("BUSY; alias save deferred\n");return;}static NH::UserAliases draft;draft=userAliases;char* name=cmd+10;char* target=strchr(name,' ');bool ok=false;
  if(!strncmp(cmd,"ALIAS SET ",10)&&target){*target++=0;char canonical[128];snprintf(canonical,sizeof canonical,"%s",target);
   for(const auto& e:NH::dictionary)if(!strcmp(name,e.alias)||!strcmp(name,e.name)){out.add("ERR %s is built in: %s\n",name,e.name);return;}
   if(NH::UserAliases::reserved(name)){out.add("ERR %s is a built-in word\n",name);return;}
   if(NH::simplify(canonical,sizeof canonical,userAliases)&&NH::expand(canonical,sizeof canonical)){userAliases.resolve(canonical,sizeof canonical);if(!NH::UserAliases::goodTarget(canonical)){out.add("ERR no command %s\nD and a word finds one\n",target);return;}ok=draft.set(name,canonical);}}else if(!target)ok=draft.del(name);
  if(!ok)out.add("ERR alias invalid, full or not found\n");else if(!memcmp(&draft,&userAliases,sizeof draft))out.add("Alias unchanged\n");else if(!aliasStore(draft))out.add("ERR alias save failed / power guard\n");else{userAliases=draft;out.add("Saved\n");}}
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
  if(sdBlocked()){archive.last=NH::ArchiveState::Busy;out.add(sdFault()?"ERR radio fault or RF switch on; SD not touched\n":"ERR archive busy; another instrument owns the shared bus\n");}
  else{archive.save(evidence);out.add("STATE=%s LAST_VERIFIED=%s ERROR=%s\n",NH::archiveStateName(archive.last),archive.lastPath[0]?archive.lastPath:"-",archive.lastError[0]?archive.lastError:"-");}
 }
 else if(is("ARCHIVE STORAGE")){
  if(sdBlocked())out.add(sdFault()?"ERR radio fault or RF switch on; SD not touched\n":"ERR archive busy; another instrument owns the shared bus\n");
  else{uint64_t total=0,used=0;if(archive.storage(total,used))out.add("TOTAL=%llu USED=%llu FREE=%llu\n",(unsigned long long)total,(unsigned long long)used,(unsigned long long)(total-used));else out.add("ERR SD MOUNT FAILED\n");}
 }
 else if(is("LAB STATUS")){const auto state=nav.state(millis());out.add("CONTRACT=%s\nVIEW=%s\nMODULE=%s\nFIELD_BUSY=%u\nSURVEY_RUNNING=%u\n",NHLab::ID,state==NH::Screen::Boot?"BOOT":state==NH::Screen::Idle?"IDLE":commandOverlay?"TERMINAL":nav.inMode?"INSTRUMENT":"CAROUSEL",NHLab::modules[nav.selected].id,unsigned(fieldBusy()),unsigned(Survey::running));if(deck.extra)out.add("LOCAL_CARD=%s\nLOCAL_VIEW=%s\n",NH::extraNames[deck.extra-1],deck.open?"OPEN":"SELECTED");}
 else if(is("SURVEY STATUS"))surveySnapshot(out);
 else if(is("SURVEY START")){if(startSharedSurvey(millis()))out.add("SURVEY STARTED\n");else out.add("ERR survey not started / power, link or busy guard\n");surveySnapshot(out);}
 else if(is("SURVEY CANCEL")){Survey::stop();surveySnapshot(out);}
 else if(!strncmp(cmd,"SURVEY PAGE ",12)){unsigned page=0;if(!NHLab::pageNumber(cmd+12,page))out.add("ERR page 1-4\n");else surveySnapshot(out,page);}
 else if(is("BUILD"))out.add("PHOSPHOR %s\nUnified %s; CLI4 USB protocol; NH-MESH v1 client\n",NH::RELEASE,NH::EDGE_VERSION);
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
  // HOST, ZIP, UNITS, REFRESH and STATUS. One foreground request for each explicit REFRESH.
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
static bool chargePrevEco=false,chargeWasLit=false;
static uint32_t chargeSampleAt=0;
static int chargeMv=-1;
static bool chargeNeedsDraw=false;
static const char* chargeReason="";
struct Waypoint {uint32_t magic=0;double lat=0,lon=0;bool valid=false;};static Waypoint waypoint;static const char* waypointNotice="S SAVES THIS POSITION";
static void loadWaypoint(){Preferences p;if(!p.begin("nh-gnss",true))return;Waypoint w;if(p.getBytesLength("home")==sizeof w&&p.getBytes("home",&w,sizeof w)==sizeof w&&w.magic==0x4e484750u&&w.valid&&std::isfinite(w.lat)&&std::isfinite(w.lon)&&fabs(w.lat)<=90&&fabs(w.lon)<=180)waypoint=w;p.end();}
static void saveWaypoint(){const auto& f=BenchGps::fix;if(!BenchGps::active||!f.fresh(millis())){waypointNotice="NEED LIVE FIX";return;}if(!PowerStats::monitor.allow()){waypointNotice="POWER GUARD";return;}Waypoint w{};w.magic=0x4e484750u;w.lat=f.lat;w.lon=f.lon;w.valid=true;Preferences p;if(!p.begin("nh-gnss",false)){waypointNotice="SAVE FAILED";return;}bool ok=p.putBytes("home",&w,sizeof w)==sizeof w;p.end();if(ok){waypoint=w;waypointNotice="HOME SAVED IN NVS";}else waypointNotice="SAVE FAILED";}

static bool radioQueued(){return pendingField==FieldOp::LoRaInit||pendingField==FieldOp::LoRaRx||pendingField==FieldOp::LoRaTx||pendingField==FieldOp::Gps;}
}
#include "PanelDraw.h"
#include "PanelScreens.h"
#include "DictionaryDeck.h"
namespace Console {
// The menu (built in PanelDraw.h) runs an action through the same handler its hotkey would.
static HelpList helpFor();
static void openMenu();
static void scrollOrMenu(int dy);   // scroll the card stack, or open the menu once past its edge
// Show an answer from its first row; Enter on an empty line pages through the rest.
static void showFrom(uint32_t before){const size_t rows=scrollback.appended-before;scrollback.offset=rows>NH::LargeScrollback::VIEW?rows-NH::LargeScrollback::VIEW:0;if(scrollback.offset>scrollback.maxOffset())scrollback.offset=scrollback.maxOffset();}
// ---- key feedback: a key that cannot act says why ----
static void unused(){toast("NOT USED HERE. \3\4 MENU");}
// Why a new session cannot start now; nullptr when it can.
static const char* busyWhy(uint32_t heap=24000){
 if(Nfc::busy())return "NFC SESSION IS ON";
 if(BenchBle::running)return "BLE SCAN IS RUNNING";
 if(BenchRadio::transmitting)return "RADIO IS SENDING";
 if(BenchRadio::active())return "RADIO IS LISTENING";
 if(BenchGps::active)return "GNSS IS RUNNING";
 if(NHMesh::active())return "MESHCORE IS RUNNING";
 if(archive.busy)return "SD SAVE IN PROGRESS";
 if(fieldBusy())return "WAIT: SESSION CHANGING";
 if(Survey::running)return "WI-FI SCAN IS RUNNING";
 if(Net::input)return "FINISH THE WI-FI ENTRY";
 if(Net::joining||Net::pending)return "WAIT: WI-FI IS JOINING";
 if(Web::active())return "STOP WEB CONSOLE FIRST";
 if(!PowerStats::monitor.allow())return "LOW VOLTAGE GUARD IS ON";
 if(ESP.getFreeHeap()<heap)return "NOT ENOUGH MEMORY";
 return nullptr;
}
static const char* surveyWhy(){
 if(remoteSurveyPending)return "C5 IS STILL SCANNING";
 if(const char* why=busyWhy(32000))return why;
 if(Net::bootHold)return "HELD AFTER BROWNOUT: R RESUMES WI-FI";
 if(Net::enabled&&!Net::wasConnected)return "WAIT: WI-FI IS JOINING";
 if(C5::phase&&!C5::automatic)return "WAIT: C5 IS BUSY";
 return Survey::message;
}
// UP/DOWN through the cards of a page: cardMove wraps, cardStep stops at the ends.
static void cardMove(int d){if(cardCount<2){toast("NO MORE ON THIS PAGE");return;}cardSel=uint8_t((int(cardSel)+cardCount+d)%cardCount);}
static bool cardStep(int d){const int next=int(cardSel)+d;if(next<0||next>=cardCount)return false;cardSel=uint8_t(next);return true;}
// bootArt is native-order RGB565. M5GFX reads a plain uint16_t* as byte-swapped, which showed the heron
// as colored noise, so the pixel type is named here instead of relying on a setSwapBytes() elsewhere.
void art(uint8_t brightness){
 auto& d=M5Cardputer.Display;invalidate();d.setBrightness(brightness);
 if(d.width()==240&&d.height()==135)d.pushImage(0,0,240,135,reinterpret_cast<const lgfx::rgb565_t*>(bootArt));
 else{d.fillScreen(BG);put(NH::Type::Hero,4,30,"NIGHT HERON",11,SIGNAL,BG);}
}
constexpr uint8_t cardGlyphs[]={9,10,2,3,4,5,1,8}; // glyph() ids in NH::Mode order
static_assert(sizeof cardGlyphs==NH::MODE_COUNT&&NHLab::COUNT==NH::MODE_COUNT,"carousel icon mapping");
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
static_assert(NH::BASE_CARDS==NH::MODE_COUNT,"local deck must preserve shared module count");
// The neon signs: the original RGB565 artwork, plus two in the same style for the cards it does not cover.
// Drawn full size from flash, no canvas.
static const uint16_t* cardArt(unsigned card){
 static constexpr uint8_t base[]={0,1,2,3,4,5,8,10}; // terminal, wexp, nfc, radio, ble, system, wifi, settings
 static_assert(sizeof base==NH::BASE_CARDS&&NH::BASE_CARDS+NHCarousel::ICONS==NH::DICTIONARY_CARD,"every card has its sign");
 return card<NH::BASE_CARDS?NHCarousel::artwork[base[card]]:card==NH::DICTIONARY_CARD?NHCarousel::artwork[11]:NHCarousel::icons[card-NH::BASE_CARDS];
}
void carouselScreen(){
 constexpr int TOP=22,NAME=87,DOTS=111;constexpr unsigned SKIP=4,ROWS=64; // rows of the art that carry light
 if(!deck.extra&&nav.selected==uint8_t(NH::Mode::System))nav.selected=uint8_t(NH::Mode::Settings);
 const unsigned i=deck.index(nav.selected),v=NH::visibleIndex(i);char b[12];snprintf(b,sizeof b,"%02u/%02u",v+1,unsigned(NH::VISIBLE_CARDS));
 footPlate=BG;screen(PG_CAROUSEL+i);header("NIGHT HERON",b);
 if(!frame.once){ // the sign is drawn once per card
  frame.once=true;const bool extra=i>=NH::BASE_CARDS;const unsigned n=extra?i-NH::BASE_CARDS:0;const uint16_t accent=i==NH::ZIGBEE_CARD?NEON:i==NH::MESHCORE_CARD?VIOLET:SIGNAL;auto& d=M5Cardputer.Display;
  d.pushImage((NH::Type::W-int(NHCarousel::WIDTH))/2,TOP,NHCarousel::WIDTH,ROWS,reinterpret_cast<const lgfx::rgb565_t*>(cardArt(i)+SKIP*NHCarousel::WIDTH));
  const char* title=extra?NH::extraNames[n]:i==0?"Standalone - WEXP32":i==1?"ESP32-C5 BRIDGE":i==3?"Communications":NHLab::modules[i].title;const size_t len=strlen(title);
  const auto& face=NH::Type::wide(NH::Type::Title,title,len)<=NH::Type::W-8?NH::Type::Title:NH::Type::Body;
  const Ink k{title,len,(NH::Type::W-NH::Type::wide(face,title,len))/2,accent,accent};strip(face,0,NAME,NH::Type::W,DOTS-NAME,NAME,&k,1);
  for(int w=0;w<2;++w){d.drawLine(15+w,46,8+w,54,AMBER);d.drawLine(8+w,54,15+w,62,AMBER);d.drawLine(224+w,46,231+w,54,AMBER);d.drawLine(231+w,54,224+w,62,AMBER);}
  constexpr int step=224/int(NH::VISIBLE_CARDS);for(unsigned j=0;j<NH::VISIBLE_CARDS;++j)d.fillRect((NH::Type::W-step*int(NH::VISIBLE_CARDS)+4)/2+int(j)*step,DOTS,step-4,3,j==v?accent:RULE);
 }
 footer("ENTER","OPEN","\3\4","MENU");done();footPlate=PAPER;
}
}
#include "MeshDeck.h"
namespace Console {
// Public drafts survive navigation in RAM. A private draft never enters this buffer.
static char meshPublicDraft[121]{};
static bool meshDraftOnly=true;
static void meshCoreScreen(){
 using namespace NHMesh;using NH::Type::COLS;constexpr unsigned rows=NH::Type::ROWS;char b[80],c[24];
 // News about the session shows at once; the last notice also stays on the second status card.
 static const char* seen=nullptr;const bool open=frame.page>=PG_MESH&&frame.page<PG_MESH+0x100;if(open&&notice!=seen)toast(notice);seen=notice;
 const bool armed=policy.allowed(millis());
 if(compose){
  screen(PG_MESH+8);snprintf(b,sizeof b,"%s %u/120",dm?"DIRECT":"PUBLIC",draftLen);header("MESHCORE",b,dm?SIGNAL:AMBER);
  const unsigned line=draftLen/COLS,first=line>2?line-2:0; // fixed breaks; the view follows the cursor
  for(unsigned i=0;i<3;++i){const unsigned at=(first+i)*COLS;if(at>draftLen){text(i,"");continue;}unsigned n=draftLen-at;if(n>COLS)n=COLS;memcpy(b,draft+at,n);if(n<COLS&&draftLen<120)b[n++]='_';b[n]=0;text(i,b);}
  if(armed&&(dm||!meshDraftOnly))bar(3,L("TX ARMED"),dm?L("DIRECT"):L("NOT PRIVATE"),RED);else text(3,"TX LOCKED",AMBER);
  entryBox(0,3);
  if(!dm&&(meshDraftOnly||!canSend()))footer("ENTER","SAVE","ESC","BACK");
  else footer("ENTER","SEND","ESC","BACK");
  done();return;
 }
 if(page==0){
  screen(PG_MESH);snprintf(c,sizeof c,"I INBOX %u NEW",unreadCount());header("MESHCORE",c);
  if(card()){
   hero(active()?(policy.pager?HL("PAGER RX"):HL("LISTENING")):pendingField==FieldOp::Mesh?HL("STARTING"):HL("RX OFF"),active()?SIGNAL:AMBER);
   if(lab)paint(0,L("LAB 915.000 MHz"),VIOLET,L("BW500"),MUTED);else paint(0,L("BOSTON 910.525"),VIOLET,L("RX ONLY"),MUTED);
   if(armed)bar(1,L("TX ARMED"),L("LAB ONLY"),RED);else if(!active()&&!lab)text(1,"L Profile   P Draft",IVORY);else if(policy.pager)text(1,"TX LOCKED / WI-FI OFF",AMBER);else fact(1,"Transmit","LOCKED",MUTED);
   snprintf(b,sizeof b,"RX %lu TX %lu",(unsigned long)rxCount,(unsigned long)txCount);snprintf(c,sizeof c,"ERR %lu",(unsigned long)failCount);paint(2,b,rxCount?SIGNAL:IVORY,c,failCount?AMBER:MUTED);
  }
  if(card()){
   const unsigned n=paragraph(0,notice,2,AMBER);
   if(rxCount){snprintf(b,sizeof b,"%.0f dBm",rssi);snprintf(c,sizeof c,"SNR %.1f",snr);paint(n,b,IVORY,c,IVORY);}else text(n,"NOTHING RECEIVED YET",MUTED);
   fact(n+1,"UTC clock",!clockOK()?"NOT SET":*clockFrom?clockFrom:"READY",clockOK()?SIGNAL:AMBER);
  }
  if(active()||pendingField==FieldOp::Mesh)footer("ENTER","STOP","I","INBOX");else if(lab)footer("ENTER","LISTEN","L","PROFILE");else footer("ENTER","120s","G","PAGER");
 }else if(page==1){
  screen(PG_MESH+1);header("MESHCORE","CONTACTS 2/3");const unsigned total=contacts();
  if(!total){text(0,"NO CONTACTS HEARD YET",MUTED);text(1,"They appear when they",MUTED);text(2,"advertise on the air.",MUTED);}
  const unsigned first=NH::Type::pageOf(selected);
  for(unsigned i=first;i<total&&i<first+rows;++i){ContactInfo k;if(!contactAt(i,k))continue;snprintf(b,sizeof b,"%s",k.name);snprintf(c,sizeof c,"%02X%02X",k.id.pub_key[0],k.id.pub_key[1]);if(i==selected)bar(i-first,b,c);else paint(i-first,b,SIGNAL,c,MUTED);}
  pages((total+rows-1)/rows,first/rows);footer("D","MESSAGE","\3\4","MENU");
 }else{
  Msg* m=message();if(m)m->unread=false;screen(PG_MESH+0x10+inboxIndex);header("MESHCORE","INBOX 3/3");
  if(!m){text(0,"NO MESSAGES RECEIVED",MUTED);text(1,meshPublicDraft[0]?"P  Resume public draft":"P  Write public draft",IVORY);text(2,"Left/right changes tab",MUTED);}
  else{
   static char lines[12][COLS+1];const unsigned used=NH::Type::wrap(m->text,lines,12);snprintf(c,sizeof c,"%u/%u",inboxIndex+1,count);
   for(unsigned at=0;at<used||!at;at+=3)if(card()){paint(0,m->from,SIGNAL,c,MUTED);for(unsigned k=0;k<3&&at+k<used;++k)text(1+k,lines[at+k]);}
  }
  footer("\3\4","READ","P","PUBLIC");
 }
 done();
}
static void meshCoreKey(bool escape,bool del,bool enter,int dx,int dy,char forced=0){
 using namespace NHMesh;const auto& keys=M5Cardputer.Keyboard.keysState();const uint32_t now=millis();
 auto say=[](const char* s){notice=s;toast(s);};
 if(compose){
  if(escape){compose=false;return;}
  if(del&&draftLen)draft[--draftLen]=0;
  if(enter){
   if(!dm&&(meshDraftOnly||!canSend())){compose=false;say(draftLen?"DRAFT HELD / NOT SENT":"EMPTY / NOT SENT");return;}
   sendDraft();if(!dm&&!draftLen)meshPublicDraft[0]=0;toast(notice);return;
  }
  if(!keys.fn&&!keys.ctrl)for(char c:keys.word)if(c>=32&&c<=126){if(draftLen<120){draft[draftLen++]=c;draft[draftLen]=0;}else toast("FULL AT 120 CHARACTERS");}
  if(!dm)memcpy(meshPublicDraft,draft,draftLen+1);
  return;
 }
 if(escape){if(active()||pendingField==FieldOp::Mesh)fieldCancel();deck.back(nav.selected);return;}
 if(del){toast("ESC TWICE TO LEAVE");return;}
 if(dx){page=unsigned((int(page)+dx+3)%3);return;}
 if(dy){
  if(page==0)scrollOrMenu(dy);
  else if(page==1){if(contacts()>1)selected=unsigned((int(selected)+dy+int(contacts()))%int(contacts()));else toast(contacts()?"ONLY ONE CONTACT":"NO CONTACTS YET");}
  else if(!count)toast("NO MESSAGES YET");
  else if(!cardStep(dy)){if(count>1)inboxIndex=unsigned((int(inboxIndex)+dy+int(count))%int(count));else toast("NO OTHER MESSAGES");} // read to the end, then the next one
  return;
 }
 const bool pagerKey=page==0&&(forced?forced=='G':(!keys.fn&&!keys.ctrl&&keys.word.size()==1&&(keys.word[0]=='g'||keys.word[0]=='G')));
 if(enter||pagerKey){
  if(page!=0){page=0;return;}
  if(pagerKey&&(lab||active()||pendingField==FieldOp::Mesh)){say(lab?"L FOR RX PROFILE":"ENTER STOPS RX");return;}
  if(active()||pendingField==FieldOp::Mesh){fieldCancel();return;}
  if(const char* why=busyWhy()){say(why);return;}
  if(!prepareIdentity(Net::station&&WiFi.status()==WL_CONNECTED)){toast(notice);return;}
  pagerRequested=pagerKey;
  Reply out;if(!queueField(out,FieldOp::Mesh)){say("RADIO QUEUE FAILED");return;}say("STARTING / WIFI QUIET");return;
 }
 auto act=[&](char c){
  if(c=='I'){if(page==2&&!unreadCount()){toast("NO UNREAD MESSAGES");return;}page=2;oldestUnread();cardSel=0;dirty=true;}
  else if(c=='L'){if(const char* why=active()?"STOP LISTENING FIRST":fieldBusy()?busyWhy():nullptr)toast(why);else{lab=!lab;say(lab?"LAB PROFILE / TX LOCKED":"BOSTON RX ONLY");}}
  else if(c=='A')say(policy.arm(now,true,clockOK())?"TX ARMED / LAB ONLY":"ARM REFUSED / CHECK LAB UTC");
  else if(c=='V')say(canSend()&&chat->advert()?"ADVERT QUEUED":"ADVERT BLOCKED");
  else if(c=='P'){meshDraftOnly=!canSend();dm=false;compose=true;draftLen=strlen(meshPublicDraft);memcpy(draft,meshPublicDraft,draftLen+1);}
  else if(c=='D'){if(!canSend()){say("TX LOCKED / BUSY");return;}ContactInfo contact;if(!selectedContact(contact)){say("SELECT CONTACT FIRST");return;}dm=true;compose=true;draftLen=0;draft[0]=0;}
  else unused();
 };
 if(forced){if(forced!='G')act(forced);}
 else for(char ch:keys.word){act(char(toupper((unsigned char)ch)));break;}
}
}
namespace Console {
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
 if(deck.extra==2)meshCoreScreen();else if(deck.extra==1)MeshUi::draw();else if(deck.extra==3)DictUi::draw();else{deck.reset();dirty=true;}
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
   ecoMode=chargePrevEco;C5::ecoPolling=ecoMode;chargeGate.exit();invalidate();
   powerNotice="RESUMED / WIFI ON DEMAND";enterWas=true;nav.activity=now;
   terminalValid=false;dirty=true;usbReply.begin("POWER RESUMED / WIFI ON DEMAND\n");
   return true;
  }
  chargeReason="CPU RESUME FAILED";chargeGate.complete(false,now);chargeNeedsDraw=true;
 }
 if(uint32_t(now-chargeSampleAt)>=10000u){chargeMv=M5Cardputer.Power.getBatteryVoltage();chargeSampleAt=now;chargeNeedsDraw=true;}
 const bool lit=chargeGate.screenOn(now);
 const uint8_t light=NH::powerBrightness(settings.active(),true);
 if(lit!=chargeWasLit){M5Cardputer.Display.setBrightness(lit?light:0);chargeWasLit=lit;chargeNeedsDraw=true;}
 if(lit&&chargeNeedsDraw){chargeScreen(chargeSampleAt,light);chargeNeedsDraw=false;}
 return true;
}

// Run an instrument command from its own screen; a refusal is shown, never swallowed.
static bool run(const char* cmd){
 loadMode(cmd);const char* r=panelReply.text;
 if(!strncmp(r,"ERR ",4)){char b[47];const size_t n=strcspn(r+4,"\n");snprintf(b,sizeof b,"%.*s",int(n<46?n:46),r+4);toast(b);return false;}
 if(!*r||!strncmp(r,"BUSY",4)){const char* why=busyWhy();toast(why?why:"COULD NOT START");return false;}
 return true;
}
// Why TEXT cannot arm or send right now, most basic reason first.
static void testNotice(uint32_t now){
 const char* why=BenchRadio::fault?"RADIO FAULT / REBOOT":BenchRadio::profile.txBlock();if(!why)why=busyWhy();
 if(!why&&!BenchRadio::txGuard.available(now))why=BenchRadio::txGuard.sent&&now-BenchRadio::txGuard.last<10000?"WAIT 10s BETWEEN SENDS":"NOT ARMED: ENTER ARMS";
 snprintf(radioNotice,sizeof radioNotice,"%s",why?why:"");
}
void instrumentScreen(){
 switch(nav.mode()){
  case NH::Mode::Nfc:nfcPanel();break;case NH::Mode::Ble:blePanel();break;case NH::Mode::Radio:radioPanel();break;
  case NH::Mode::System:systemScreen();break;case NH::Mode::Settings:settingsScreen();break;case NH::Mode::Network:if(consolePage)webScreen();else networkScreen();break;
  default:nav.home();dirty=true;break;
 }
}
void enterInstrument(){
 nav.open();radioPage=NH::RadioPage::Receive;radioProfileRow=0;radioNotice[0]=0;bleOffset=0;surveyDetails=false;
 terminalValid=false;
 if(nav.mode()==NH::Mode::Network)consolePage=Web::active(); // open on the Wi-Fi page unless a web session is somehow still running
 if(nav.mode()==NH::Mode::Network&&!fieldBusy()&&!Web::active()&&PowerStats::monitor.allow())Net::requestSavedNow(millis());
 if(nav.mode()==NH::Mode::Settings){settingsDraft=settings;settingsRow=0;}
 if(nav.mode()==NH::Mode::System){systemPage=0;if(!fieldBusy()&&!Survey::running)PowerStats::readings(millis());}
 if(nav.mode()==NH::Mode::Standalone){compatMode=1;choosingMode=false;scrollback.offset=0;}
 if(nav.mode()==NH::Mode::Wexp){compatMode=26;choosingMode=false;wexpStatus=false;scrollback.append("ESP32-C5 BRIDGE\nC connect  S status\nLS commands  H help");}
 modeRefresh(false);dirty=true;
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
// ---- keys of each instrument ----
// c is the letter or digit pressed, upper case, or 0. Every path either acts, changes the screen, or
// shows a toast: no key fails silently.
using Keys=Keyboard_Class::KeysState;
static char letter(const Keys& keys){for(char c:keys.word)if(isalnum((unsigned char)c))return char(toupper((unsigned char)c));return 0;}
// C, S and V open the Terminal with that command's answer.
static bool terminalShortcut(char c){
 if(c!='C'&&c!='S'&&c!='V')return false;
 commandOverlay=true;compatMode=1;choosingMode=false;const char cmd[2]={c,0};auto& r=panelReply;r.len=0;r.text[0]=0;dispatch(cmd,r);const uint32_t before=scrollback.appended;scrollback.append(r.text);showFrom(before);return true;
}
static void openCard(uint8_t card){
 if(card==NH::DICTIONARY_CARD){
  deck.reset();
  if(!nav.inMode||nav.mode()!=NH::Mode::Standalone){nav.selected=uint8_t(NH::Mode::Standalone);enterInstrument();}
  auto& r=panelReply;r.len=0;r.text[0]=0;dispatch("DICT",r);
  const uint32_t before=scrollback.appended;scrollback.append(r.text);showFrom(before);return;
 }
 deck.select(card,nav.selected);if(deck.extra){nav.home();deck.enter();}else enterInstrument();
}
#include "Advian.h"

// Dedicated, opt-in local keyboard view for the authenticated P4 A1 endpoint.
// The old ADVian SSH/relay commands remain unchanged.
namespace P4Key {
using NHAdvPort::Phase;
static bool view=false,revoked=false;
static NHAdvPort::Status shown{};
static bool eligible(){
 return displayOK&&Net::station&&WiFi.status()==WL_CONNECTED&&!Net::input&&!Net::joining&&!Net::pending&&
        !fieldBusy()&&!Survey::running&&!Web::active()&&PowerStats::monitor.allow()&&
        nav.state(millis())==NH::Screen::Status&&!ADVian::active;
}
static void begin(const char* host){
 if(!NHAdvPort::configured()){toast("P4 KEY NOT PROVISIONED");return;}
 if(!eligible()){toast("CONNECT WI-FI / STOP ACTIVE JOB");return;}
 if(!NHAdvPort::start(host)){toast("P4 KEY: CHECK IPv4 OR WAIT");return;}
 view=true;revoked=false;shown=NHAdvPort::status();toastEnd();invalidate();dirty=true;
}
static void stop(){NHAdvPort::cancel();view=false;revoked=false;invalidate();dirty=true;}
static void abort(){NHAdvPort::cancel();revoked=true;dirty=true;}
static void tick(){
 if(!view)return;
 if(!revoked&&!eligible())abort();
 const auto s=NHAdvPort::status();
 if(s.phase!=shown.phase||s.comparison!=shown.comparison){shown=s;dirty=true;}
}
static void key(const Keys& keys,bool enter,bool escape){
 if(escape){stop();return;}
 if(revoked)return;
 const auto s=NHAdvPort::status();
 if(s.phase==Phase::Compare){if(enter)NHAdvPort::approve();return;}
 if(s.phase!=Phase::Active)return;
 // Every supported action comes from keyboardTick's existing physical edge
 // filter. Unsupported/ambiguous edits revoke rather than silently truncate.
 NHLink::Kind kind=NHLink::Kind::Text;uint8_t text=0;
 unsigned actions=unsigned(enter)+unsigned(keys.del);
 if(!keys.word.empty())actions+=unsigned(keys.word.size());
 if(!actions)return; // modifier alone
 if(actions!=1||keys.ctrl){abort();return;}
 if(enter)kind=NHLink::Kind::Enter;
 else if(keys.del)kind=NHLink::Kind::Backspace;
 else{
  const char c=keys.word[0];
  if(keys.fn){
   auto a=NH::arrowFor(c);
   if(a.dx<0&&!a.dy)kind=NHLink::Kind::Left;
   else if(a.dx>0&&!a.dy)kind=NHLink::Kind::Right;
   else{abort();return;}
  }else{
   if(uint8_t(c)<32||uint8_t(c)>126){abort();return;}
   text=uint8_t(c);
  }
 }
 if(!NHAdvPort::key(kind,text))abort();
}
}

static void carouselKeys(char c,bool enter,int dx,int dy){
 if(c=='A'){ADVian::home();return;}
 if(dx){deck.move(dx,nav.selected);return;}      // left/right walk the signs
 if(dy){openMenu();return;}                      // up/down drop the full card list
 if(enter){openCard(uint8_t(deck.index(nav.selected)));return;}
 if(c=='G'){openCard(uint8_t(NH::Mode::Radio));radioPage=NH::RadioPage::Position;return;}
 if(c=='M'){openCard(NH::MESHCORE_CARD);return;}
 if(c=='Z'){openCard(NH::ZIGBEE_CARD);return;}
 if(c=='D'){openCard(NH::DICTIONARY_CARD);return;}
 // Number keys select visible parent modules in carousel order.
 if(c>='0'&&c<='9'){const uint8_t card=uint8_t(c=='0'?9:c-'1');if(card<NH::VISIBLE_CARDS)openCard(NH::visibleCards[card]);else unused();return;}
 unused();
}
static void settingsKeys(char c,bool back,bool enter,int dx,int dy){
 if(back){const bool changed=memcmp(&settingsDraft,&settings,sizeof settings)!=0;settingsDraft=settings;nav.home();if(changed)toast("CHANGES NOT SAVED");return;}
 if(dy){if((dy<0&&settingsRow==0)||(dy>0&&settingsRow+1>=NH::UserSettings::ROWS)){openMenu();return;}settingsRow=uint8_t(int(settingsRow)+dy);return;}
 if(dx){const auto before=settingsDraft;settingsDraft.change(settingsRow,dx);if(!memcmp(&before,&settingsDraft,sizeof before))toast("ALREADY AT ITS LIMIT");return;}
 if(enter){toast(saveSettings()?"SAVED":"SAVE FAILED / NOT APPLIED");return;}
 if(c=='S'){if(memcmp(&settingsDraft,&settings,sizeof settings)){toast("SAVE OR DISCARD FIRST");return;}systemFromSettings=true;openCard(uint8_t(NH::Mode::System));return;}
 if(c=='R'){settingsDraft=NH::UserSettings{};toast("DEFAULTS. ENTER SAVES");}
 else if(c=='W'){if(!fieldBusy()&&!Web::active()){nav.selected=uint8_t(NH::Mode::Network);enterInstrument();Net::beginInput();}else toast(busyWhy());}
 else unused();
}
static void webKeys(bool back,bool enter,int dx,int dy){
 // ESC/DEL stops the session and returns to the Wi-Fi page, staying put if the stop fails.
 if(back){if(Web::active())Web::webStop();if(Web::active())toast(Web::webMessage);else consolePage=false;return;}
 if(dx){if(Web::active())toast("STOP WEB CONSOLE FIRST");else consolePage=false;return;}
 if(dy){scrollOrMenu(dy);return;}
 if(!enter){unused();return;}
 if(Web::active()){Web::webStop();return;}
 if(fieldBusy()||Survey::running||!PowerStats::monitor.allow()){toast(busyWhy());return;}
 Web::webStart();if(!Web::active())toast(Web::webMessage);
}
static void networkKeys(char c,bool back,bool enter,int dx,int dy,uint32_t now){
 constexpr const char* HELD="HELD AFTER BROWNOUT: R RESUMES WI-FI";
 if(back){
  if(remoteSurvey){C5::cancel();remoteSurvey=remoteSurveyPending=false;return;}
  if(Survey::visible){Survey::stop();Survey::visible=false;surveyDetails=false;return;}
  nav.home();return;
 }
 if((dx||dy)&&Survey::visible&&Survey::running){toast("WI-FI SCAN IS RUNNING");return;}
 if(dy&&remoteSurvey){ // a page at a time
  constexpr size_t rows=NH::Type::ROWS;const size_t most=modeScroll.count>rows?modeScroll.count-rows:0;auto& at=modeScroll.offset;
  if(remoteSurveyPending)toast("C5 IS STILL SCANNING");
  else if(dy<0){if(at<most)at=at+rows<most?at+rows:most;else toast("TOP OF THE LIST");}
  else if(at)at=at>rows?at-rows:0;else toast("END OF THE LIST");
  return;
 }
 if(dy&&Survey::visible){if(!Survey::count)toast("NO NETWORKS LISTED");else if(!surveyDetails||!cardStep(dy)){if(Survey::count>1)Survey::move(dy);else toast("ONLY ONE NETWORK");}return;}
 if(dy){scrollOrMenu(dy);return;}
 if(dx&&Survey::visible){const bool detail=dx>0&&Survey::count;if(dx>0&&!Survey::count)toast("NO NETWORKS LISTED");else if(detail==surveyDetails)toast(detail?"\3\4 SHOW MORE, \1 GOES BACK":"ESC CLOSES THIS LIST");surveyDetails=detail;return;}
 if(dx&&!remoteSurvey)c='L';else if(dx){toast("ESC CLOSES THIS LIST");return;}
 if(enter){if(!startSharedSurvey(now))toast(surveyWhy());return;}
 if(!c){unused();return;}
 if(Web::active()||fieldBusy()||!PowerStats::monitor.allow()||Survey::running){toast(busyWhy());return;}
 if(c=='C'&&Survey::visible&&surveyDetails){
  const auto& a=Survey::rows[Survey::selected];
  if(!Survey::canConnect()){toast(Net::bootHold?HELD:a.remote?"5 GHz: ONLY THE C5 CAN HEAR IT":"HIDDEN NAME: N ENTERS IT");return;}
  if(Net::savedOK&&!strcmp(a.ssid,Net::saved.ssid)&&!Net::bootHold){Survey::visible=false;Net::resume();toast(Net::status);}else Survey::choose();
  surveyDetails=false;return;
 }
 if(c=='2'||c=='5'){
  if(C5::phase&&!C5::automatic){toast("WAIT: C5 IS BUSY");return;}
  C5::yieldHeartbeat();
  if(C5::start(c=='2'?"WIFI SCAN24":"WIFI SCAN5")){Survey::visible=false;remoteSurvey=remoteSurveyPending=true;remoteSurveyAt=C5::started;modeScroll.clear();}
  else{remoteSurvey=true;remoteSurveyPending=false;modeScroll.clear();modeScroll.append(C5::status);}
  return;
 }
 if(c=='S'){if(!remoteSurvey&&!Survey::visible){unused();return;}if(remoteSurveyPending)C5::cancel();remoteSurvey=remoteSurveyPending=false;Survey::visible=false;return;}
 if(remoteSurveyPending){toast("C5 IS STILL SCANNING");return;}
 switch(c){
  case 'X':if(Survey::visible&&ESP.getFreeHeap()>=32000){if(!Survey::start(now))toast(surveyWhy());}else{Net::stop();toast(Net::status);}return;
  case 'L':Survey::visible=remoteSurvey=false;surveyDetails=false;consolePage=true;return;
  case 'N':Survey::visible=remoteSurvey=false;Net::beginInput();return;
  case 'W':if(Net::bootHold){toast(HELD);return;}Survey::visible=remoteSurvey=false;if(Net::savedOK){Net::resume();toast(Net::status);}else Net::beginInput();return;
  case 'C':if(Net::bootHold){toast(HELD);return;}Net::resume();toast(Net::status);return;
  case 'R':Net::resume();toast(Net::status);return;
  case 'F':Net::forget();toast(Net::status);return;
  default:unused();return;
 }
}
static void systemKeys(char c,bool enter,int dx,int dy,uint32_t now){
 if(systemPage<2){if(c=='E'||c=='N'){retune(c=='E');toast(powerNotice);return;}if(c=='C'){enterCharge(now);return;}}
 if(dx){systemPage=uint8_t((int(systemPage)+dx+5)%5);return;}
 if(dy){scrollOrMenu(dy);return;}
 if(enter){
  if(systemPage<2){commandOverlay=true;compatMode=1;auto& r=panelReply;r.len=0;r.text[0]=0;dispatch("FAULTS",r);const uint32_t before=scrollback.appended;scrollback.append(r.text);showFrom(before);}
  else if(systemPage==4){if(sdBlocked()){archive.last=NH::ArchiveState::Busy;toast(sdFault()?sdFault():busyWhy());return;}archive.save(evidence);const auto s=archive.last;toast(s==NH::ArchiveState::Verified?"SAVED AND VERIFIED":s==NH::ArchiveState::Error||s==NH::ArchiveState::NoCard?archive.lastError:NH::archiveStateName(s));}
  else toast("REFRESHED");
  return;
 }
 if(systemPage<2&&c=='R'){PowerStats::reset();toast("LOW / HIGH RESET");return;}
 if(!terminalShortcut(c))unused();
}
static void radioKeys(char c,bool enter,int dx,int dy,uint32_t now){
 if(c=='M'){if(BenchRadio::active()||BenchGps::active||radioQueued()){toast("STOP RADIO FIRST");return;}openCard(NH::MESHCORE_CARD);return;}
 if(dx){
  if(BenchRadio::active()||BenchGps::active||radioQueued()){toast(BenchGps::active?"STOP GNSS FIRST: ENTER":"STOP RADIO FIRST: ENTER");return;}
  radioPage=NH::radioPageMove(radioPage,dx);BenchRadio::txGuard.clear();radioNotice[0]=0;return;
 }
 if(dy&&radioPage==NH::RadioPage::Profile){radioProfileRow=uint8_t((int(radioProfileRow)+dy+6)%6);return;}
 if(dy){scrollOrMenu(dy);return;}
 if(radioPage==NH::RadioPage::Position&&c=='S'){saveWaypoint();toast(waypointNotice);return;}
 if(!enter){if(!terminalShortcut(c))unused();return;}
 if(radioPage==NH::RadioPage::Receive||radioPage==NH::RadioPage::Position){
  if(radioQueued()||BenchRadio::active()||BenchGps::active)fieldCancel();else run(radioPage==NH::RadioPage::Position?"GPS START":"LORA RX");
  return;
 }
 if(radioPage==NH::RadioPage::Profile){
  if(BenchRadio::fault){toast("RADIO FAULT / REBOOT");return;}
  if(fieldBusy()){toast(busyWhy());return;}
  auto p=BenchRadio::profile;char cmd[48];
  switch(radioProfileRow){
   case 0:snprintf(cmd,sizeof cmd,"LORA CONFIG %s",NH::nextPreset(p));run(cmd);return;
   case 1:p.khz=p.khz<902000||p.khz>=923000?902000:((p.khz/1000)+1)*1000;break;
   case 2:p.bw=p.bw==125?250:p.bw==250?500:125;break;
   case 3:p.sf=p.sf>=12?7:p.sf+1;break;
   case 4:p.cr=p.cr>=8?5:p.cr+1;break;
   default:p.sync=p.sync==0x12?0x34:p.sync==0x34?0x2B:0x12;break;
  }
  snprintf(cmd,sizeof cmd,"LORA CONFIG %u %u %u %u %02X",p.khz,p.bw,p.sf,p.cr,p.sync);run(cmd);return;
 }
 // TEXT, reviewed draft: Enter stops a transmission or arms. T and Y are handled before this point.
 if(BenchRadio::active()||radioQueued()){fieldCancel();return;}
 if(fieldBusy()||BenchRadio::fault||!BenchRadio::profile.txProfile()){testNotice(now);return;}
 BenchRadio::txGuard.arm(now);radioNotice[0]=0;
 if(BenchRadio::txGuard.sent&&uint32_t(now-BenchRadio::txGuard.last)<10000)testNotice(now);
}
static void bleKeys(char c,bool enter,int dx,int dy){
 if(dy){
  portENTER_CRITICAL(&BenchBle::mux);const unsigned count=BenchBle::count;portEXIT_CRITICAL(&BenchBle::mux);constexpr unsigned rows=NH::Type::ROWS;
  if(count<=rows)openMenu();else if(dy<0)bleOffset=bleOffset>=rows?bleOffset-rows:(count-1)/rows*rows;else bleOffset=bleOffset+rows<count?bleOffset+rows:0;
  return;
 }
 if(dx){toast("NO OTHER PAGES");return;}
 if(enter){bleOffset=0;run("BLE SCAN");return;}
 if(c=='X'){if(BenchBle::running||pendingField==FieldOp::Ble)run("BLE CANCEL");else toast("NOT SCANNING");return;}
 if(!terminalShortcut(c))unused();
}
static void nfcKeys(char c,bool enter,int dx,int dy,uint32_t now){
 if(dy){scrollOrMenu(dy);return;}
 if(dx){toast("NO OTHER PAGES");return;}
 if(enter){if(fieldBusy()){toast(busyWhy());return;}if(!nfcGuard.available(now))nfcGuard.acknowledge(now);else run("NFC SCAN");return;}
 if(c=='X'){nfcGuard.clear();fieldCancel();toast("CANCELLED");return;}
 if(c=='W'){if(nfcGuard.available(now))run("NFC WRITE TEST");else toast("NOT ARMED: ENTER ARMS");return;}
 if(c=='E'){if(nfcGuard.available(now))run("NFC EMU TEST");else toast("NOT ARMED: ENTER ARMS");return;}
 if(c=='S'){archiveNfc();toast(archiveNotice&&*archiveNotice?archiveNotice:"NOTHING TO SAVE");return;}
 if(!terminalShortcut(c))unused();
}
static void instrumentDispatch(char c,bool back,bool enter,int dx,int dy,uint32_t now){
 const auto mode=nav.mode();
 if(mode==NH::Mode::Settings){settingsKeys(c,back,enter,dx,dy);return;}
 if(mode==NH::Mode::Network){if(consolePage)webKeys(back,enter,dx,dy);else networkKeys(c,back,enter,dx,dy,now);return;}
 if(back){
  if(mode==NH::Mode::Nfc){nfcGuard.clear();if(pendingField==FieldOp::NfcRead||pendingField==FieldOp::NfcWrite||pendingField==FieldOp::NfcEmu)pendingField=FieldOp::None;Nfc::leave();}
  if(mode==NH::Mode::Ble){if(pendingField==FieldOp::Ble)pendingField=FieldOp::None;BenchBle::cancel();}
  if(mode==NH::Mode::Radio){if(radioQueued())pendingField=FieldOp::None;BenchRadio::txGuard.clear();BenchRadio::txLen=0;if(BenchRadio::active()||BenchRadio::switchEnabled)BenchRadio::stop();BenchGps::stop();}
  if(mode==NH::Mode::System){
   nav.selected=uint8_t(NH::Mode::Settings);
   if(systemFromSettings){systemFromSettings=false;enterInstrument();return;}
  }
  nav.home();return;
 }
 switch(mode){
  case NH::Mode::System:systemKeys(c,enter,dx,dy,now);return;case NH::Mode::Radio:radioKeys(c,enter,dx,dy,now);return;
  case NH::Mode::Ble:bleKeys(c,enter,dx,dy);return;case NH::Mode::Nfc:nfcKeys(c,enter,dx,dy,now);return;default:unused();return;
 }
}
static void instrumentKeys(const Keys& keys,bool escape,bool enter,int dx,int dy,uint32_t now){instrumentDispatch(letter(keys),escape,enter,dx,dy,now);}
// Runs a menu entry through the same handler its hotkey reaches, so there is one path, not two.
// The C5 BRIDGE screen's read-only actions: pick a card, ping the link, or jump to the Zigbee/Thread status.
static void wexpAct(char c){
 switch(c){
  case 'L':cardSel=0;dirty=true;toast("LINK HEALTH");break;
  case 'I':cardSel=1;dirty=true;toast("C5 IDENTITY");break;
  case 'B':cardSel=2;dirty=true;toast("BLE BEACON");break;
  case 'H':ADVian::history();break;         // what NEXUS has stored, over SSH; the cards stay live
  case 'P':if(run("C5 PING"))toast("PINGING C5");break;
  case 'Z':wexpStatus=false;openCard(NH::ZIGBEE_CARD);break;
  default:unused();break;
 }
}
static void menuAct(char c,bool enter){
 const uint32_t now=millis();
 if(!nav.inMode&&!deck.open){carouselKeys(c,enter,0,0);return;}
 if(deck.open&&deck.extra==2){meshCoreKey(false,false,enter,0,0,c);return;}
 if(nav.inMode&&nav.mode()==NH::Mode::Wexp&&wexpStatus){wexpAct(c);return;}
 if(nav.inMode&&nav.mode()!=NH::Mode::Standalone&&nav.mode()!=NH::Mode::Wexp)instrumentDispatch(c,false,enter,0,0,now);
}
// A module's top level: the point at which an ESC would leave it for the home screen, rather than
// step back inside it. Used to make leaving a module take two presses, like the Terminal already does.
static bool atModuleTop(){
 if(deck.open){
  if(deck.extra==2)return !NHMesh::compose;                                   // MeshCore: compose steps back; any page exits
  if(deck.extra==1)return MeshUi::view==MeshUi::View::Status&&!MeshUi::actionsOpen; // Zigbee/Thread: Status is the top
  if(deck.extra==3)return false;                                             // Dictionary is a reference: keep its page/list/home step-back on single ESC
  return true;
 }
 if(!nav.inMode)return false;                                                 // the carousel is home, not a module
 switch(nav.mode()){
  case NH::Mode::Network:return !consolePage&&!Survey::visible&&!remoteSurvey&&!Net::input;
  case NH::Mode::Standalone:case NH::Mode::Wexp:return false;                 // the Terminal keeps its own ESC-again timer
  default:return true;                                                        // Radio/System/NFC/BLE/Settings exit on ESC
 }
}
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
 // The library reports every key that is down. When the next key goes down before the last one is up,
 // only the new one counts: otherwise quick typing repeats letters, and a held DEL erases again.
 {auto& state=k.keysState();const bool second=state.shift||state.ctrl||k.capslocked();
  for(const auto& pos:k.keyList()){if(pos.x<0||pos.x>=14||pos.y<0||pos.y>=4)continue;const auto value=k.getKeyValue(pos);
   if(added>>(pos.y*14+pos.x)&1)continue;
   if(pos.x==13&&pos.y==0){state.del=false;continue;}
   const auto held=std::find(state.word.begin(),state.word.end(),second?value.value_second:value.value_first);if(held!=state.word.end())state.word.erase(held);}}
 KeyTraceScope trace;if(keyTrace&&!ADVian::active){trace.on=true;trace.added=added;trace.keys=&keys;trace.d0=keyboard.n;trace.w0=Net::len;trace.secretBefore=Net::input==2;}
 const uint32_t now=millis();dirty=true;
 // The key that wakes the display does nothing else, and TX armed before the sleep does not stay armed.
 if(!nav.acceptKey(now)){BenchRadio::txGuard.clear();trace.note="WAKE/SPLASH";return;}
 if(P4Key::view){P4Key::key(keys,enterEdge,escEdge);return;}
 if(ADVian::active){toastEnd();ADVian::key(keys,enterEdge,escDown);return;}
 toastEnd(); // the answer to the previous key
 if(helpOpen){
  // The dropdown menu covers the screen: up/down move, ENTER or RIGHT run the chosen action, anything else closes.
  int mdx=0,mdy=0;for(char c:keys.word){const auto a=NH::arrowFor(c);mdx+=a.dx;mdy+=a.dy;}
  if(mdy){if(menuCount)menuSel=uint8_t((int(menuSel)+int(menuCount)+(mdy>0?1:-1))%int(menuCount));return;}
  if((enterEdge||mdx>0)&&menuCount&&menuSel<menuCount){
   const MenuItem m=menuItems[menuSel];helpOpen=false;toastOn=false;invalidate();
   if(m.send)toast("PRESS Y TO SEND");else menuAct(m.c,m.enter);
   return;
  }
  helpOpen=false;toastOn=false;invalidate();return;  // ESC, LEFT, or any other key closes it
 }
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
    if(!fieldReady(out)){const char* why=busyWhy();strcpy(radioNotice,why?why:"BUSY / POWER OR HEAP");return;}
    if(!rawDraft.stage(BenchRadio::txGuard,millis(),BenchRadio::profile,BenchRadio::fault||radioQueued(),
                       BenchRadio::txData,sizeof BenchRadio::txData)){testNotice(now);return;}
    BenchRadio::txLen=rawDraft.length;radioNotice[0]=0;
    if(!queueField(out,FieldOp::LoRaTx)){BenchRadio::txLen=0;strcpy(radioNotice,"QUEUE FAILED / DRAFT KEPT");}
    return;
   }
  }
 }
 if(!deck.extra&&keys.fn&&!Net::input){for(char c:keys.word)if(c=='t'||c=='T'){if(nav.inMode&&(nav.mode()==NH::Mode::Wexp||nav.mode()==NH::Mode::Standalone)){commandOverlay=false;nav.home();choosingMode=false;wexpStatus=false;
  }else commandOverlay=!commandOverlay;return;}}
 // Fn+C toggles the live C5 screen, in WEXP only, so it cannot collide with Fn+T in other modes.
 if(!deck.extra&&keys.fn&&nav.inMode&&nav.mode()==NH::Mode::Wexp){for(char c:keys.word)if(c=='c'||c=='C'){wexpStatus=!wexpStatus;terminalValid=false;dirty=true;return;}}
 if(!deck.extra&&keys.fn&&nav.inMode&&nav.mode()==NH::Mode::Standalone&&!commandOverlay){
  for(char c:keys.word)if(c=='r'||c=='R'){ADVian::remote();return;}
 }
 // Fn+D prints the dictionary in the terminal.
 if(!deck.extra&&keys.fn&&nav.inMode&&(nav.mode()==NH::Mode::Standalone||nav.mode()==NH::Mode::Wexp)&&!commandOverlay){for(char c:keys.word)if(c=='d'||c=='D'){openCard(NH::DICTIONARY_CARD);return;}}
 // M5Cardputer 1.1.1 exposes Fn plus ordinary key characters, not arrow flags.
 int dx=0,dy=0;bool escape=false;
 // The ADV prints its arrows on , . ; and / (Navigation.h, arrowFor). While a command is being typed they must be
 // the characters themselves, or an address like 10.0.0.92 cannot be entered. Fn makes them arrows everywhere.
 bool typing=commandOverlay||((!deck.open&&nav.inMode&&(nav.mode()==NH::Mode::Standalone||nav.mode()==NH::Mode::Wexp))&&!(wexpStatus&&nav.mode()==NH::Mode::Wexp));
 for(char c:keys.word){if(escEdge)escape=true;auto a=NH::arrowIntent(c,keys.fn,keys.shift,keys.ctrl,typing);if(a.dx)dx=a.dx;if(a.dy)dy=a.dy;}
 trace.decided=true;trace.typing=typing;trace.dx=dx;trace.dy=dy;
 const bool pressed=!keys.word.empty()||enterEdge||keys.del; // Shift, Fn or Ctrl alone is not a request
 // Leaving a module takes two ESCs: the first only warns. DEL no longer leaves a module at all.
 if(escape&&!commandOverlay&&atModuleTop()){
  if(escPending&&now-escAt<=ESC_AGAIN_MS)escPending=false; // the second press falls through and exits
  else{escPending=true;escAt=now;toast("ESC AGAIN: HOME");return;}
 }else if(!escape)escPending=false;
 if(deck.open&&!commandOverlay){
  if(!pressed)return;
  if(deck.extra==2){meshCoreKey(escape,keys.del,enterEdge,dx,dy);return;}
  if(deck.extra==1&&MeshUi::keys(keys,dx,dy,enterEdge,escape))return;
  if(deck.extra==3){DictUi::keys(keys,dx,dy,enterEdge,escape);return;}
  if(escape)deck.back(nav.selected);else if(keys.del)toast("ESC TWICE TO LEAVE");else unused();
  return;
 }
 if(!commandOverlay&&!nav.inMode){if(pressed)carouselKeys(letter(keys),enterEdge,dx,dy);return;}
 if(!commandOverlay&&nav.mode()!=NH::Mode::Standalone&&nav.mode()!=NH::Mode::Wexp){
  if(!pressed)return;
  if(nav.mode()==NH::Mode::Network&&Net::input){
   if(escape){Net::erase();Net::status=Net::wasConnected?"CONNECTED / SAVED":"INPUT CANCELLED";}
   else if(keys.enter&&Net::input==1&&!Net::len)toast("TYPE A NAME FIRST");
   else{const unsigned field=Net::input,n=unsigned(Net::len);Net::key(keys);if(!keys.enter&&!keys.del&&!keys.word.empty()&&Net::input==field&&Net::len==n)toast(field==1?"FULL AT 32 CHARACTERS":"FULL AT 63 CHARACTERS");}
   return;
  }
  instrumentKeys(keys,escape,enterEdge,dx,dy,now);
  return;
 }
 // Standalone preserves draft and history when returning to the carousel.
 if(!escape)escPending=false;
 // The live C5 screen takes every key, so nothing reaches the draft under it; ESC closes it. Checked against
 // the mode as well as the flag: a flag left set on some other exit must never swallow keys elsewhere.
 if(wexpStatus&&nav.mode()==NH::Mode::Wexp){
  if(escape){wexpStatus=false;terminalValid=false;dirty=true;}
  else if(dx)cardMove(dx);              // left/right walk the C5 cards
  else if(dy)scrollOrMenu(dy);          // up/down past the edge opens the read-only menu
  else if(pressed){const char ch=letter(keys);if(ch)wexpAct(ch);else unused();}
  return;
 }
 if(escape&&dictionaryEdit){keyboard.reset();commandOverlay=false;dictionaryEdit=false;terminalValid=false;return;}
 if(escape){if(keys.fn||(escPending&&now-escAt<=ESC_AGAIN_MS)){choosingMode=false;keyboard.reset();commandOverlay=false;nav.home();terminalValid=false;escPending=false;}else{keyboard.reset();choosingMode=false;escPending=true;escAt=now;}return;}
 // With the fix above, dy can only be nonzero here via Fn (a bare period/semicolon now falls
 // through to keyboard.add() below instead of reaching this block). Fn alone keeps its existing
 // meaning, command history; Fn+Shift recovers the scrollback scroll that a bare keypress used
 // to give, since Fn was already the only modifier arrowFor looked at before this patch -- Shift
 // was never distinguished here previously, so this doesn't take anything away.
 if(dy){if(keys.fn){if(keys.shift){if(dy<0)scrollback.older();else scrollback.newer();}else{if(dy<0)keyboard.previous();else keyboard.next();}}else{if(dy<0)scrollback.older();else scrollback.newer();}return;}if(dx<0){keyboard.left();return;}if(dx>0){keyboard.right();return;}
 if(keys.del){keyboard.del();return;}
 if(enterEdge){
  if(!keyboard.n){ // Enter on an empty line: the next page of a long answer, else a fresh prompt line
   constexpr size_t step=NH::LargeScrollback::VIEW-1;
   if(scrollback.offset)scrollback.offset=scrollback.offset>step?scrollback.offset-step:0;else{scrollback.append(promptText(),true);}
   return;
  }
  char cmd[MAX_CMD+1];snprintf(cmd,sizeof cmd,"%s",keyboard.draft);char normalized[MAX_CMD+1];snprintf(normalized,sizeof normalized,"%s",cmd);for(char* p=normalized;*p;++p)*p=toupper((unsigned char)*p);
  if(!strcmp(normalized,"MENU")){choosingMode=false;keyboard.reset();if(commandOverlay){commandOverlay=false;dictionaryEdit=false;}else nav.home();return;}
  if(!strcmp(normalized,"P4 KEY")){keyboard.reset();toast("P4 KEY <IPv4 ADDRESS>");return;}
  if(!strncmp(normalized,"P4 KEY ",7)){keyboard.reset();P4Key::begin(cmd+7);return;}
  if(!strcmp(normalized,"P4")||!strcmp(normalized,"P4 REMOTE")){keyboard.reset();ADVian::remote();return;}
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
  if(!strncmp(normalized,"CD",2)&&(!normalized[2]||normalized[2]==' ')||!strncmp(normalized,"OPEN ",5)||!strcmp(normalized,"HOME")){
   const char* name=normalized[0]=='O'?normalized+5:normalized[0]=='H'||!normalized[2]?"..":normalized+3;while(*name==' ')++name;const int card=NH::cardFor(name);
   if(card<0&&strcmp(name,"..")&&strcmp(name,"~")&&strcmp(name,"/")){scrollback.append(cmd,true);scrollback.append("ERR no such card\nTry CD RADIO or CD ..");scrollback.offset=0;keyboard.reset();localError=true;return;}
   keyboard.remember();choosingMode=commandOverlay=dictionaryEdit=false;deck.reset();if(card<0){nav.home();return;}
   openCard(uint8_t(card==NH::GNSS_PAGE?int(NH::Mode::Radio):card));if(card==NH::GNSS_PAGE)radioPage=NH::RadioPage::Position;return;
  }
  if(!strcmp(normalized,"NFC")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;nav.selected=uint8_t(NH::Mode::Nfc);enterInstrument();return;}
  if(!strcmp(normalized,"GPS")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;deck.reset();nav.selected=uint8_t(NH::Mode::Radio);enterInstrument();radioPage=NH::RadioPage::Position;return;}
  if(!strcmp(normalized,"ZIGBEE")||!strcmp(normalized,"THREAD")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;openCard(NH::ZIGBEE_CARD);return;}
  if(!strcmp(normalized,"MESHCORE")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;openCard(NH::MESHCORE_CARD);return;}
  if(!strcmp(normalized,"MESH")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;openCard(NH::MESHCORE_CARD);return;}
  if(!strcmp(normalized,"ARCHIVE")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;deck.reset();nav.selected=uint8_t(NH::Mode::System);enterInstrument();systemPage=4;return;}
  if(!strcmp(normalized,"SAVE")){keyboard.reset();commandOverlay=false;dictionaryEdit=false;deck.reset();nav.selected=uint8_t(NH::Mode::System);enterInstrument();systemPage=4;if(sdBlocked()){archive.last=NH::ArchiveState::Busy;if(sdFault())toast(sdFault());}else archive.save(evidence);return;}
  // WIFI/BLE/LORA: local-only shorthand for MODE 14/13/24, same no-op-radio semantics as
  // typing the number. Rewritten here (not in CommandDictionary::expand(), which dispatch()
  // also uses for USB) so these stay unreachable from scripted/USB automation -- finding #4
  // from the independent V5 review (ARGUS/JANUS): the shared-dictionary version expanded for
  // USB dispatch too, contrary to the local-only intent of these shortcuts.
  if(!strcmp(normalized,"WIFI")){snprintf(cmd,sizeof cmd,"MODE 14");snprintf(normalized,sizeof normalized,"MODE 14");}
  else if(!strcmp(normalized,"BLE")){snprintf(cmd,sizeof cmd,"MODE 13");snprintf(normalized,sizeof normalized,"MODE 13");}
  else if(!strcmp(normalized,"LORA")){snprintf(cmd,sizeof cmd,"MODE 24");snprintf(normalized,sizeof normalized,"MODE 24");}
  {char probe[MAX_CMD+1]{};if(healthCommand(cmd)||(NH::normalize(cmd,probe,sizeof probe)&&NH::expand(probe,sizeof probe)&&userAliases.resolve(probe,sizeof probe)&&(healthCommand(probe)||!strncmp(probe,"ZT KEY SET",10)))){memset(keyboard.draft,0,sizeof keyboard.draft);memset(keyboard.saved,0,sizeof keyboard.saved);keyboard.reset();memset(cmd,0,sizeof cmd);memset(normalized,0,sizeof normalized);memset(probe,0,sizeof probe);scrollback.offset=0;scrollback.append("> SECRET COMMAND [withheld]",true);scrollback.append("ERR provisioning is USB only; nothing stored");localError=true;return;}memset(probe,0,sizeof probe);}
  char echo[MAX_CMD+24];snprintf(echo,sizeof echo,"%s%s",promptText(),cmd);const uint32_t before=scrollback.appended;scrollback.append(echo,true);keyboard.remember();auto& result=panelReply;result.len=0;result.text[0]=0;dispatch(cmd,result);if(!strncmp(result.text,"C5 request started",18)){localC5Pending=true;localC5Started=C5::started;scrollback.append("C5 request sent / waiting for frame...");}else scrollback.append(result.text);showFrom(before);localError=!strncmp(result.text,"ERR",3)||!strncmp(result.text,"Unknown",7);return;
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
// MeshCore needs UTC before it can arm; this only sets the clock. Runs on Wi-Fi that is already up, never
// during a field session, and leaves a time given over USB alone.
static void timeTick(uint32_t now){
 const bool permit=Net::station&&Net::wasConnected&&WiFi.status()==WL_CONNECTED&&!fieldBusy()&&!Survey::running&&!Web::active()&&!Net::joining&&!Net::input&&!Net::pending&&PowerStats::monitor.allow()&&strcmp(clockFrom,"USB");
 uint32_t utc=0;if(lanTime.tick(now,permit,FourCastUi::cfg.host,[]{return esp_random();},utc)){NHMesh::clockSource.setCurrentTime(utc);clockFrom="NEXUS";dirty=true;}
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
 if(remoteSurveyPending&&(!C5::phase||C5::automatic||C5::started!=remoteSurveyAt)){remoteSurveyPending=false;modeScroll.clear();modeScroll.append(C5::started==remoteSurveyAt&&C5::frame.done?C5::frame.text:C5::status);modeScroll.offset=modeScroll.count>NH::Type::ROWS?modeScroll.count-NH::Type::ROWS:0;dirty=true;}
 if(!localC5Pending)return;
 if(C5::started!=localC5Started){localC5Pending=false;scrollback.append("C5 result superseded; use WR for latest.");dirty=true;return;}
 if(C5::phase&&!C5::automatic)return;
 localC5Pending=false;char summary[180];snprintf(summary,sizeof summary,"%s: %s (%lu ms)",C5::last,C5::status,(unsigned long)C5::elapsed);const uint32_t before=scrollback.appended;scrollback.append(summary);if(C5::why[0])scrollback.append(C5::why);if(C5::frame.done){scrollback.append(C5::frame.text);if(C5::frame.truncated)scrollback.append("C5 response truncated");}showFrom(before);dirty=true;
}
// The Terminal is laid out like a Linux console: fixed-width type, answers in order, the prompt on the line
// after the last of them, long commands wrapping onto the next line, and a block cursor.
struct TermLine{char s[NH::Type::COLS+1];uint8_t kind;int8_t cursor;};
enum:uint8_t{T_BLANK,T_OUT,T_IN,T_HINT};
// The terminal uses a flat green raster on black. No halo or per-character
// color analysis is needed for this high-frequency drawing path.
static void termPaint(int r,const TermLine& l){
 using namespace NH::Type;
 const int y=TERM_TOP+r*TERM_H;
 const size_t n=strlen(l.s);
 static uint16_t line[W];
 auto& d=M5Cardputer.Display;d.startWrite();
 for(int row=0;row<SmallTerm.h;++row){
  memset(line,0,sizeof line);
  for(size_t i=0;i<n;++i){
   const uint8_t* glyphBits=SmallTerm.bits+glyph(l.s[i])*90;
   for(int col=0;col<SmallTerm.w;++col){
    const int p=row*SmallTerm.w+col;
    const unsigned a=(glyphBits[p>>1]>>((p&1)?0:4))&15;
    const int x=LEFT+int(i)*SmallTerm.w+col;
    if(x<W&&a)line[x]=blend(SIGNAL,BG,a);
   }
  }
  d.pushImage(0,y+row,W,1,reinterpret_cast<const lgfx::rgb565_t*>(line));
 }
 d.endWrite();
 if(l.cursor>=0&&size_t(l.cursor)<n){
  if(l.cursor)NH_TEXT_PROBE(SmallTerm,LEFT,y,l.s,size_t(l.cursor),SIGNAL,BG,SmallTerm.h);
  const size_t after=size_t(l.cursor)+1;
  if(after<n)NH_TEXT_PROBE(SmallTerm,LEFT+int(after)*SmallTerm.w,y,l.s+after,n-after,SIGNAL,BG,SmallTerm.h);
 }else if(n)NH_TEXT_PROBE(SmallTerm,LEFT,y,l.s,n,SIGNAL,BG,SmallTerm.h);
 if(l.cursor>=0){const int x=LEFT+int(l.cursor)*SmallTerm.w;d.fillRect(x,y,SmallTerm.w,SmallTerm.base+2,SIGNAL);if(size_t(l.cursor)<n&&l.s[l.cursor]!=' ')put(SmallTerm,x,y,l.s+l.cursor,1,BG,SIGNAL,SmallTerm.base+2);}
}
// What a board tells you when you log in.
static void motd(){
 char b[168];const unsigned long up=millis()/60000;char ip[20]="none";if(WiFi.status()==WL_CONNECTED)snprintf(ip,sizeof ip,"%s",WiFi.localIP().toString().c_str());
 int n=snprintf(b,sizeof b,"Welcome to PHOSPHOR\n");
 n+=snprintf(b+n,sizeof b-size_t(n),up<120?"Up time: %lu min\n":"Up time: %lu h\n",up<120?up:up/60);
 if(PowerStats::mv>0)n+=snprintf(b+n,sizeof b-size_t(n),"Battery: %d mV\n",PowerStats::mv);
 snprintf(b+n,sizeof b-size_t(n),"IP: %s\nC connect  S status\nLS commands  H help",ip);scrollback.append(b);
}
static bool greeted=false;
void statusScreen(){
 using namespace NH::Type;using SB=NH::LargeScrollback;static_assert(COLS==SB::COLS,"one line of text, one line of console");
 if(!P4Key::view&&nav.mode()==NH::Mode::Wexp&&wexpStatus){wexpStatusScreen();return;}
 if(!greeted){greeted=true;if(!scrollback.count)motd();}
 auto& d=M5Cardputer.Display;static TermLine shownLines[TERM_LINES];static uint8_t oldBright=0;const uint8_t light=activeBrightness();
 if(!terminalValid||frame.page!=PG_TEXT){frame=Frame{};frame.page=PG_TEXT;d.setBrightness(oldBright=light);d.fillScreen(BG);memset(shownLines,0,sizeof shownLines);for(auto& l:shownLines)l.cursor=-1;terminalValid=true;}
 if(oldBright!=light)d.setBrightness(oldBright=light);
 TermLine want[TERM_LINES];memset(want,0,sizeof want);for(auto& l:want)l.cursor=-1;
 if(P4Key::view){
  using NHAdvPort::Phase;
  const auto st=NHAdvPort::status();
  auto line=[&](unsigned i,const char* text,uint8_t kind=T_OUT){
   if(i<TERM_LINES){snprintf(want[i].s,sizeof want[i].s,"%s",text);want[i].kind=kind;}
  };
  line(0,"P4 / DIRECT WIRELESS KEYBOARD",T_IN);
  line(2,P4Key::revoked?"LINK CLOSED / NO RETRIES":
   st.phase==Phase::Connecting?"ESTABLISHING ENCRYPTED LINK":
   st.phase==Phase::Offer?"WAITING FOR P4 OFFER":
   st.phase==Phase::Compare?"COMPARE CODE ON P4":
   st.phase==Phase::ReadyWait?"APPROVE ON P4 TOUCHSCREEN":
   st.phase==Phase::Active?"ACTIVE / TYPE ON ADV":
   "LINK CLOSED / NO RETRIES");
  if(!P4Key::revoked&&(st.phase==Phase::Compare||st.phase==Phase::ReadyWait)){
   char code[24];snprintf(code,sizeof code,"PAIR %06lu",(unsigned long)st.comparison);line(4,code,T_IN);
   line(6,st.phase==Phase::Compare?"ENTER THEN TAP P4 PAIR":"WAIT FOR READY");
  }
  if(!P4Key::revoked&&st.phase==Phase::Active){line(4,"COMMANDS DISPLAY ON P4");line(6,"ENTER SUBMITS ON P4");}
  line(TERM_LINES-1,"ESC DISCONNECTS / LOCAL",T_HINT);
  for(unsigned i=0;i<TERM_LINES;++i)if(memcmp(&want[i],&shownLines[i],sizeof want[i])){termPaint(int(i),want[i]);shownLines[i]=want[i];}
  return;
 }

 const char* hint=keyboard.n?nullptr:escPending?L("ESC AGAIN: HOME"):scrollback.offset?L("--More--   ENTER MORE"):nullptr;const bool reading=scrollback.offset&&!keyboard.n;
 char in[NH::KeyboardLine::LIMIT+32];const size_t lead=size_t(snprintf(in,sizeof in,"%s",promptText()));snprintf(in+lead,sizeof in-lead,"%s",keyboard.draft);
 const size_t len=strlen(in),cursor=lead+keyboard.pos;size_t lines=reading?0:(len>cursor?len-1:cursor)/COLS+1;const size_t room=TERM_LINES-(hint?1:0);if(lines>room)lines=room;
 const size_t first=scrollback.start(),held=scrollback.count-first<SB::VIEW?scrollback.count-first:SB::VIEW,most=room-lines,rows=held<most?held:most,skip=held-rows;size_t r=0;
 for(;r<rows;++r){const size_t at=first+skip+r;snprintf(want[r].s,sizeof want[r].s,"%s",scrollback.at(at));want[r].kind=scrollback.isInput(at)?T_IN:T_OUT;}
 for(size_t i=0;i<lines;++i,++r){const size_t a=i*COLS,m=a<len?(len-a<COLS?len-a:COLS):0;memcpy(want[r].s,in+(m?a:0),m);want[r].kind=T_IN;if(cursor/COLS==i)want[r].cursor=int8_t(cursor%COLS);}
 if(hint){snprintf(want[TERM_LINES-1].s,sizeof want[0].s,"%s",hint);want[TERM_LINES-1].kind=T_HINT;}
 for(unsigned i=0;i<TERM_LINES;++i)if(memcmp(&want[i],&shownLines[i],sizeof want[i])){termPaint(int(i),want[i]);shownLines[i]=want[i];}
}
// The help list for whatever is on screen.
static HelpList helpFor(){
#define NH_HELP(title,list) HelpList{title,list,sizeof(list)/sizeof(list[0])}
 if(deck.open){
  if(deck.extra==2)return NH_HELP("MESHCORE",helpMesh);
  if(deck.extra==3)return NH_HELP("DICTIONARY",helpDictionary);
  if(MeshUi::view==MeshUi::View::List)return NH_HELP("LIST",helpList);
  if(MeshUi::view==MeshUi::View::Device)return NH_HELP("DEVICE",helpDevice);
  if(!MeshUi::model.capsSeen || MeshUi::model.peer(millis())!=NH::Mesh::Peer::Online ||
     !MeshUi::model.runs(MeshUi::threadTab?"th":"zb")){
   static constexpr KeyHelp inactive[]={{"\1\2","CHANGE TAB"},{"R","REFRESH"},{"ESC","GO BACK"}};
   return NH_HELP("C5 STATUS",inactive);
  }
  return MeshUi::threadTab?NH_HELP("THREAD",helpThread):NH_HELP("ZIGBEE",helpZigbee);
 }
 if(!nav.inMode)return NH_HELP("NIGHT HERON",helpCarousel);
 if(nav.mode()==NH::Mode::Wexp&&wexpStatus)return NH_HELP("C5 BRIDGE",helpWexp);
 switch(nav.mode()){
  case NH::Mode::Radio:switch(radioPage){case NH::RadioPage::Position:return NH_HELP("GNSS",helpGnss);case NH::RadioPage::Profile:return NH_HELP("PROFILE",helpProfile);case NH::RadioPage::Test:return NH_HELP("RADIO TEXT",helpText);default:return NH_HELP("RADIO RX",helpRx);}
  case NH::Mode::Network:if(consolePage)return NH_HELP("WEB CONSOLE",helpWeb);if(Survey::visible||remoteSurvey)return NH_HELP("NETWORKS",helpSurvey);return NH_HELP("NETWORK",helpWifi);
  case NH::Mode::System:return NH_HELP("SYSTEM",helpSystem);case NH::Mode::Nfc:return NH_HELP("NFC",helpNfc);case NH::Mode::Ble:return NH_HELP("BLE",helpBle);
  case NH::Mode::Settings:return NH_HELP("SETTINGS",helpSettings);default:return NH_HELP("DICTIONARY",helpDictionary);
 }
#undef NH_HELP
}
// Opens the dropdown menu for the current screen. The carousel lists its cards; an instrument or the pager
// lists its own actions. The Terminal, the live C5 screen, the Zigbee/Thread card (its ENTER action list)
// and the Dictionary (a browsable manual) have their own navigation and get no generic menu.
static void openMenu(){
 if(helpOpen)return;
 if(wexpStatus&&nav.mode()==NH::Mode::Wexp)menuFromList(helpFor());  // the C5 BRIDGE read-only menu
 else if(wexpStatus)return;
 else if(!nav.inMode&&!deck.open)menuCarousel();
 else if(deck.open&&deck.extra==2)menuFromList(helpFor());
 else if(nav.inMode&&nav.mode()!=NH::Mode::Standalone&&nav.mode()!=NH::Mode::Wexp)menuFromList(helpFor());
 else return;
 if(!menuCount){helpOpen=false;return;}
 menuSel=0;helpOpen=true;toastOn=false;invalidate();dirty=true;
}
static void scrollOrMenu(int dy){
 if(cardCount<2||(dy<0&&cardSel==0)||(dy>0&&int(cardSel)+1>=int(cardCount)))openMenu();
 else cardMove(dy);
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
 glow=settings.highContrast;
 if(next==NH::Screen::Status&&radioNotice[0]){toast(radioNotice);radioNotice[0]=0;} // TEXT: why nothing was armed or sent
 if(next==NH::Screen::Idle){NHMesh::policy.armed=false;BenchRadio::txGuard.clear();invalidate();M5Cardputer.Display.setBrightness(0);M5Cardputer.Display.fillScreen(BG);}
 else if(next==NH::Screen::Boot){art(activeBrightness());}
 else if(P4Key::view)statusScreen();
 else if(ADVian::active)ADVian::draw();
 else if(helpOpen)menuScreen();
 else if(commandOverlay)statusScreen();
 else if(deck.open)localDeckScreen();
 else if(!nav.inMode)carouselScreen();
 else if(nav.mode()==NH::Mode::Standalone||nav.mode()==NH::Mode::Wexp)statusScreen();
 else instrumentScreen();
 dirty=drawAgain;drawAgain=false;
}
}
void setup(){
 Serial.begin(115200);auto cfg=M5.config();cfg.internal_mic=false;cfg.internal_spk=false;M5Cardputer.begin(cfg,true);auto& d=M5Cardputer.Display;d.setRotation(0);if(d.width()!=240||d.height()!=135)d.setRotation(2);
 Console::displayOK=d.width()==240&&d.height()==135;
 // Physical opt-in after any reboot: brownouts may appear as a subsequent software reset.
 Console::nfcGuard.begin(true);
 Console::evidence.boot=esp_random();
 if(!setCpuFrequencyMhz(NH::powerClock(false))||ESP.getCpuFreqMHz()!=NH::powerClock(false))Console::powerNotice="CPU CHANGE FAILED";
 Console::nav.begin(millis());Console::loadSettings();Console::loadAliases();Console::loadWaypoint();Console::FourCastUi::load();Console::MeshUi::loadKey();if(Console::displayOK&&Console::settings.bootSeconds)Console::art(Console::activeBrightness());Net::load(millis());Net::bootAuto(Console::settings.autoConnect);PowerStats::record(1,esp_reset_reason());
 // No blocking splash delay, no Wi-Fi or external reader initialization at boot.
 static char hello[80];snprintf(hello,sizeof hello,"Night Heron %s / %s / CLI4 / HELP\n",NH::EDGE_VERSION,NH::RELEASE);Console::usbReply.begin(hello);
}
void loop(){
 M5Cardputer.update();if(Console::chargeTick(millis())){if(Console::P4Key::view)Console::P4Key::stop();delay(100);return;}
 Console::localC5Tick();Console::ADVian::tick();Console::P4Key::tick();Console::keyboardTick();if(Console::chargeGate.engaged()){delay(100);return;}
 Console::serialTick();uint32_t now=millis();
 if(Console::nfcGuard.expire(now)||BenchRadio::txGuard.expire(now))dirty=true;Nfc::tick(now);BenchBle::tick(now);BenchRadio::tick(now);BenchGps::tick(now);NHMesh::tick(now,PowerStats::monitor.allow());Console::fieldTick(now);if(!Console::fieldBusy()&&!Survey::running&&!Web::isolatedAP&&PowerStats::monitor.allow())Net::tick(now);Console::FourCastUi::tick(now);Console::healthTick(now);Console::timeTick(now);if(!Console::wx.phase&&!Console::healthPush.phase&&(!Survey::running||Survey::remoteActive))C5::tick(now);Console::localC5Tick();Web::tick();
 static bool oldNfcFault=false,oldRadioFault=false;static unsigned oldBeats=0;bool nf=Nfc::state==Nfc::ERROR||Nfc::rfWarning;if(nf&&!oldNfcFault)PowerStats::record(6,Nfc::lastAck);oldNfcFault=nf;if(BenchRadio::fault&&!oldRadioFault){PowerStats::record(7,uint32_t(int32_t(BenchRadio::code)));if(Console::healthRadioFaults<UINT32_MAX)++Console::healthRadioFaults;}oldRadioFault=BenchRadio::fault;if(C5::beatFailures>oldBeats)PowerStats::record(8,C5::beatFailures);oldBeats=C5::beatFailures;
 if(Console::nav.bootDone&&Console::nav.inMode&&Console::nav.mode()==NH::Mode::System&&Console::nav.state(now)==NH::Screen::Status&&!Console::fieldBusy()&&!Survey::running)PowerStats::readings(now);
 if(Console::nav.bootDone)PowerStats::tick(now,Console::nav.inMode&&Console::nav.mode()==NH::Mode::System&&Console::nav.state(now)==NH::Screen::Status,Console::fieldBusy()||Survey::running||Web::active()||Net::joining||C5::phase);if(Survey::running&&!PowerStats::monitor.allow())Survey::stop();else Survey::tick(now);if(!Console::fieldBusy()&&!Survey::running&&!Web::active()&&!C5::phase&&!Console::healthPush.phase)PowerStats::transmit(Console::settings.logMode,now);
 static const char* prev=nullptr;static const char* netPrev=nullptr;static uint32_t prevStart=0;static const char* prevHealth=nullptr;if(C5::status!=prev||Net::status!=netPrev||prevStart!=C5::started||prevHealth!=C5::health()){prev=C5::status;netPrev=Net::status;prevStart=C5::started;prevHealth=C5::health();dirty=true;}
 static uint32_t lastSystemRefresh=0;
 // The TEXT page counts down the arm window and the pause between sends, so it refreshes every second.
 const auto& guard=BenchRadio::txGuard;const bool counting=Console::radioPage==NH::RadioPage::Test&&((guard.armed&&uint32_t(now-guard.armedAt)<32000)||(guard.sent&&uint32_t(now-guard.last)<12000));
 if(Console::nav.inMode&&!Console::commandOverlay&&(Console::nav.mode()==NH::Mode::System||Console::nav.mode()==NH::Mode::Radio||(Console::nav.mode()==NH::Mode::Network&&Console::consolePage)||(Console::nav.mode()==NH::Mode::Wexp&&Console::wexpStatus))&&Console::nav.state(now)==NH::Screen::Status&&now-lastSystemRefresh>=NH::panelRefreshMs(Console::fieldBusy()||Survey::running||Web::active()||counting)){lastSystemRefresh=now;dirty=true;}
 Console::MeshUi::tick(now,Console::deck.open&&Console::deck.extra==1&&Console::nav.state(now)==NH::Screen::Status);Console::evidenceTick();if(Console::deck.open&&Console::deck.extra!=3&&Console::nav.state(now)==NH::Screen::Status){static uint32_t lastDeckDraw=0;if(now-lastDeckDraw>=NH::panelRefreshMs(Console::fieldBusy()||Survey::running||C5::phase)){lastDeckDraw=now;dirty=true;}}Console::toastTick(now);if(Console::escPending&&now-Console::escAt>Console::ESC_AGAIN_MS){Console::escPending=false;dirty=true;}Console::displayTick(now);delay(Nfc::state==Nfc::EMULATING?1:(ecoMode&&!Console::fieldBusy()&&!Survey::running&&!Web::active()&&!Net::joining&&!C5::phase?20:10));
}

