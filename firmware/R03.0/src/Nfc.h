#pragma once
#include <Wire.h>
#include <M5UnitUnified.h>
#include <M5UnitUnifiedNFC.h>
#include <new>
#include <esp_random.h>
#include "NdefBench.h"

// Explicit, bounded sessions; reader, blank-test-tag writer and original test profile.
namespace Nfc {
constexpr uint32_t SCAN_MS=5000, POLL_MS=150, EMU_MS=20000;
enum Operation {READ_TAG,WRITE_TEST,EMU_TEST};
static Operation operation=READ_TAG;
class TestEmulator : public m5::nfc::EmulationLayerA {
public:
 explicit TestEmulator(m5::unit::UnitST25R3916& u):EmulationLayerA(u){}
 State receive_callback(const uint8_t* rx,const uint32_t len) override {
  // Only read/selection traffic; reject writes to the original RAM profile.
  if(!rx||!len)return State::Idle;
  switch(rx[0]){case 0x30:case 0x3a:case 0x50:return EmulationLayerA::receive_callback(rx,len);default:return State::Idle;}
 }
};
constexpr size_t MAX_RECORDS=8, MAX_PREVIEW=108;
struct Session {
 m5::unit::UnitNFC unit{};
 m5::nfc::NFCLayerA layer{unit};
 TestEmulator emu{unit};
 m5::unit::UnitUnified units;
 uint8_t profile[64]{};
 bool added=false;
};
struct Record {char type[24]{};char preview[MAX_PREVIEW+1]{};unsigned bytes=0,tnf=0;bool clipped=false;};
static Session* session=nullptr;
static bool wireOpen=false, rfWarning=false;
static int lastAck=-1; static unsigned attempts=0;
static enum State {IDLE,STARTING,SCANNING,EMULATING,RESULT,ERROR} state=IDLE;
static uint32_t started=0,lastPoll=0;
bool busy(){return state==STARTING||state==SCANNING||state==EMULATING;}
static char message[40]="IDLE; NS TO SCAN",uid[38]{},type[38]{},ndefStatus[40]{};
static unsigned atqa=0,sak=0,userBytes=0,totalBytes=0,recordCount=0,shownCount=0,page=0;
static bool identified=false;
static Record records[MAX_RECORDS];
void cleanText(char* dst,size_t cap,const char* src){
 size_t n=0;if(src)while(*src&&n+1<cap){unsigned char c=*src++;dst[n++]=(c>=32&&c<=126)?char(c):'.';}dst[n]=0;
}
void say(const char* text){snprintf(message,sizeof message,"%s",text);dirty=true;}
void finish(){
 if(session){
  if(session->added){
   if(operation==EMU_TEST&&!session->emu.end())rfWarning=true;
   if(!session->unit.disableField())rfWarning=true;
  }
  delete session;session=nullptr;
 }
 if(wireOpen){Wire.end();wireOpen=false;}
}
void clearResults(){uid[0]=type[0]=ndefStatus[0]=0;atqa=sak=userBytes=totalBytes=recordCount=shownCount=page=0;identified=false;for(auto& r:records)r=Record{};}
// A deliberate exit (DEL/escape, or the USB "NFC CANCEL" command -- both of
// which call leave() unconditionally, even from ERROR/rfWarning) is the
// operator's explicit cancel/reset gesture, so it's the right place to clear
// a latched rfWarning. start() itself still refuses on rfWarning and still
// says "RECONNECT NFC / RESTART": a bare ENTER retry from the faulted state
// does not silently retry past an unacknowledged warning -- only an explicit
// leave gives init() a genuine fresh attempt and its own real ACK probe at
// 0x50 a chance to run again.
void enter(){finish();state=IDLE;clearResults();rfWarning=false;say("IDLE; NS TO SCAN");}
void leave(){finish();state=IDLE;clearResults();rfWarning=false;say("IDLE; NS TO SCAN");}
void error(const char* text){finish();state=ERROR;say(text);}
void start(Operation op=READ_TAG){
 if(busy())return;
 operation=op;
 if(rfWarning){state=ERROR;say("RECONNECT NFC / RESTART");return;}
 clearResults();state=STARTING;say(op==EMU_TEST?"STARTING EMULATOR":"STARTING READER");
}
void init(){
 // Grove on the previously validated Cardputer ADV setup.
 Wire.end();
 if(!Wire.begin(2,1,operation==EMU_TEST?400000:100000)){Wire.end();error("I2C INIT FAILED");return;}
 wireOpen=true;
 Wire.setTimeOut(25);
 lastAck=-1;attempts=0;
 for(unsigned i=0;i<3;++i){++attempts;Wire.beginTransmission(0x50);lastAck=Wire.endTransmission();if(lastAck==0)break;delay(20);}
 if(lastAck!=0){error("NO ACK AT 0x50");return;}
 session=new(std::nothrow) Session;
 if(!session){error("LOW MEMORY");return;}
 if(operation==EMU_TEST){auto cfg=session->unit.config();cfg.emulation=true;cfg.mode=m5::nfc::NFC::A;session->unit.config(cfg);}
 session->added=session->units.add(session->unit,Wire);
 if(!session->added||!session->units.begin()){error("DRIVER INIT FAILED");return;}
 started=millis();
 if(operation==EMU_TEST){
  uint8_t id[7]{};esp_fill_random(id,sizeof id);id[0]=0x04;
  NHNdef::makeProfile(session->profile,id);
  m5::nfc::a::PICC tag{};
  if(!tag.emulate(m5::nfc::a::Type::MIFARE_Ultralight,id,sizeof id)||!session->emu.begin(tag,session->profile,sizeof session->profile)){error("EMU START FAILED");return;}
  session->emu.setExpiredTime(1000);state=EMULATING;say("EMU TEST TEXT / 20s");return;
 }
 lastPoll=started-POLL_MS;state=SCANNING;say(operation==WRITE_TEST?"PRESENT BLANK NTAG213":"PRESENT ONE TEST TAG");
}
void readNdef(m5::nfc::a::PICC& picc){
 auto& layer=session->layer;
 if(!identified){snprintf(ndefStatus,sizeof ndefStatus,"NDEF: TYPE UNCONFIRMED");return;}
 if(!picc.supportsNDEF()){snprintf(ndefStatus,sizeof ndefStatus,"NDEF: NOT SUPPORTED");return;}
 // Avoid unbounded reads on large or unknown-capacity tags in this first build.
 if(!userBytes||userBytes>4096){snprintf(ndefStatus,sizeof ndefStatus,"NDEF: CAPACITY LIMIT");return;}
 if(!layer.reactivate(picc)){snprintf(ndefStatus,sizeof ndefStatus,"NDEF: RESELECT FAILED");return;}
 bool valid=false;
 if(!layer.ndefIsValidFormat(valid)){snprintf(ndefStatus,sizeof ndefStatus,"NDEF: FORMAT CHECK FAILED");}
 else if(!valid){snprintf(ndefStatus,sizeof ndefStatus,"NDEF: NOT FORMATTED");}
 else {
  m5::nfc::ndef::TLV msg{};
  if(!layer.ndefRead(msg)){snprintf(ndefStatus,sizeof ndefStatus,"NDEF: READ FAILED");}
  else if(!msg.isMessageTLV()){snprintf(ndefStatus,sizeof ndefStatus,"NDEF: NO MESSAGE");}
  else {
   for(auto&& r:msg.records()){
    ++recordCount;if(shownCount>=MAX_RECORDS)continue;
    auto& out=records[shownCount++];out.bytes=static_cast<unsigned>(r.payloadSize());out.tnf=static_cast<unsigned>(r.tnf());
    cleanText(out.type,sizeof out.type,r.type());
    if(r.tnf()==m5::nfc::ndef::TNF::Wellknown && (!strcmp(out.type,"T")||!strcmp(out.type,"U")) && out.bytes<=1024){
     const auto payload=r.payloadAsString();cleanText(out.preview,sizeof out.preview,payload.c_str());out.clipped=payload.size()>MAX_PREVIEW;
    }else cleanText(out.preview,sizeof out.preview,"Metadata only");
   }
   snprintf(ndefStatus,sizeof ndefStatus,"NDEF: %u RECORD(S)",recordCount);
  }
 }
 layer.deactivate();
}
void writeTest(m5::nfc::a::PICC& tag){
 using namespace m5::nfc::ndef;
 auto& layer=session->layer;
 if(!identified||tag.type!=m5::nfc::a::Type::NTAG_213||!tag.supportsNDEF()){say("WRITE REFUSED: NTAG213 ONLY");return;}
 if(!layer.reactivate(tag)){say("WRITE REFUSED: RESELECT");return;}
 bool formatted=false;
 if(!layer.ndefIsValidFormat(formatted)||!formatted){say("WRITE REFUSED: NOT FORMATTED");return;}
 TLV old{};
 if(!layer.ndefRead(old)){say("WRITE REFUSED: READ FAILED");return;}
 if(!(old.isNullTLV()||(old.isMessageTLV()&&old.records().empty()))){say("WRITE REFUSED: EXISTING NDEF");return;}
 TLV msg{Tag::Message};m5::nfc::ndef::Record rec{};
 if(!rec.setTextPayload(NHNdef::text,"en")||!msg.push_back(rec)||msg.required()+1>tag.userAreaSize()){say("WRITE REFUSED: SIZE/ENCODE");return;}
 if(!layer.ndefWrite(msg)){say("WRITE FAILED; CHECK TAG");return;}
 TLV check{};
 if(!layer.ndefRead(check)||!check.isMessageTLV()||check.records().size()!=1){say("WRITE DONE; VERIFY FAILED");return;}
 const auto& got=check.records()[0];
 if(got.tnf()!=rec.tnf()||strcmp(got.type(),rec.type())||got.payloadSize()!=rec.payloadSize()||memcmp(got.payload(),rec.payload(),rec.payloadSize())){say("WRITE DONE; VERIFY MISMATCH");return;}
 snprintf(ndefStatus,sizeof ndefStatus,"NDEF TEST TEXT VERIFIED");say("WRITE VERIFIED");
}
void tick(uint32_t now){
 if(state==STARTING){init();return;}
 if(state==EMULATING&&session){
  if(now-started>=EMU_MS){finish();state=IDLE;say("EMU COMPLETE");return;}
  session->units.update();session->emu.update();return;
 }
 if(state!=SCANNING||!session)return;
 if(now-started>=SCAN_MS){error("NO TAG DETECTED");return;}
 if(now-lastPoll<POLL_MS)return;
 lastPoll=now;session->units.update();
 m5::nfc::a::PICC tag{};
 if(!session->layer.detect(tag))return;
 identified=session->layer.identify(tag);
 cleanText(uid,sizeof uid,tag.uidAsString().c_str());cleanText(type,sizeof type,tag.typeAsString().c_str());
 atqa=tag.atqa;sak=tag.sak;
 if(identified){userBytes=tag.userAreaSize();totalBytes=tag.totalSize();}
 if(operation==WRITE_TEST){writeTest(tag);session->layer.deactivate();finish();state=RESULT;return;}
 readNdef(tag);
 finish();state=RESULT;say("TAG DETECTED");
}
}
