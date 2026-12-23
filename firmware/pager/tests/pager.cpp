// Runs the real pager on a simulated Cardputer: the real screens, the real MeshCore engine (unmodified), a
// simulated SX1262 and a simulated simPhone. A second MeshCore node sends real, encrypted packets.
// Names, messages and keys below are invented.
#include <Arduino.h>
uint32_t simNow=1000;
#include "PanelText.h"
#include <M5Cardputer.h>
#include <SPIFFS.h>
#include <RadioLib.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <helpers/esp32/SerialBLEInterface.h>
SimPager M5Cardputer;SimSerial Serial;SimESP ESP;fs::SPIFFSFS SPIFFS;SimAir air;SimPhone simPhone;
esp_partition_t simApps[2]={{0x10000,0x400000,"factory",0,0,true},{0x410000,0x1e0000,"ota_0",0,16,true}};unsigned simAppCount=1;const esp_partition_t* simBoot=nullptr;bool simConfirmed=false;
#include "../src/PagerRadio.cpp"
#include "../src/target.cpp"
#include "../src/main.cpp"
#include <functional>
using namespace Pager;
static Panel& panel=M5Cardputer.Display;
static unsigned checks=0,failures=0;static std::string where;
static void seen(){for(const auto& r:panel.runs)if(r.left>0&&r.s.find_first_not_of(' ')!=std::string::npos)printf("      | %3d,%3d [%s]\n",r.x,r.y,r.s.c_str());}
#define CHECK(ok,...) do{++checks;if(!(ok)){if(++failures<=40){printf("FAIL %s (line %d): ",where.c_str(),__LINE__);printf(__VA_ARGS__);puts("");if(failures<=3)seen();}}}while(0)

// ---- hands ----
static void run(unsigned frames,uint32_t ms=40){while(frames--){simNow+=ms;loop();}}
static void wait(uint32_t ms){while(ms>=1000){simNow+=1000-3;loop();ms-=1000;}run(1,ms);}
struct K{int x,y;bool shift=false,fn=false;};
static const K ENTER{13,2},DEL{13,0},ESC{0,0},TAB{0,1},UP{11,2},DOWN{11,3},LEFTK{10,3},RIGHTK{12,3},FNUP{11,2,false,true},FNDOWN{11,3,false,true};
static void hold(std::initializer_list<K> keys){auto& b=M5Cardputer.Keyboard;b.state={};b.down.clear();for(const K& k:keys){if(k.shift){b.state.shift=true;b.down.push_back({1,2});}if(k.fn){b.state.fn=true;b.down.push_back({0,2});}b.down.push_back({k.x,k.y});}run(1);}
static void release(){hold({});}
static void tap(const K& k){hold({k});release();run(1);}
static K at(char c){auto& b=M5Cardputer.Keyboard;for(int y=0;y<4;++y)for(int x=0;x<14;++x){const auto v=b.getKeyValue({x,y});if(v.value_first==c)return {x,y};if(v.value_second==c)return {x,y,true};}return {13,3};}
static void type(const char* s){for(;*s;++s)tap(at(*s));}
static bool shows(const char* s){for(const auto& r:panel.runs)if(r.left>0&&r.s.find(s)!=std::string::npos)return true;return false;}
static bool black(){return !panel.bright&&std::all_of(&panel.px[0][0],&panel.px[0][0]+240*135,[](uint16_t c){return !c;});}
static std::vector<uint16_t> picture(){std::vector<uint16_t> v(&panel.px[0][0],&panel.px[0][0]+240*135);v.push_back(panel.bright);return v;}
static void home(){for(int i=0;i<4;++i)tap(ESC);run(100);} // and let the last message go
static void inbox(){home();explaining=false;page=Page::Inbox;dirty=true;run(3);}

// ---- another node ----
class PeerRng:public mesh::RNG{uint32_t s;public:explicit PeerRng(uint32_t seed):s(seed){}void random(uint8_t* d,size_t n)override{while(n--){s=s*1664525u+1013904223u;*d++=uint8_t(s>>16);}}};
class PeerRadio:public mesh::Radio{public:std::deque<std::string> sent,in;int recvRaw(uint8_t* b,int)override{if(in.empty())return 0;const std::string s=in.front();in.pop_front();memcpy(b,s.data(),s.size());return int(s.size());}uint32_t getEstAirtimeFor(int)override{return 20;}float packetScore(float,int)override{return 1;}bool startSendRaw(const uint8_t* b,int n)override{sent.emplace_back(reinterpret_cast<const char*>(b),size_t(n));return true;}bool isSendComplete()override{return true;}void onSendFinished()override{}bool isInRecvMode()const override{return true;}};
class PeerClock:public mesh::RTCClock{public:uint32_t t=1798000000u;uint32_t getCurrentTime()override{return t+simNow/1000;}void setCurrentTime(uint32_t)override{}};
static ArduinoMillis peerMillis;static PeerClock peerClock;
class Peer:public BaseChatMesh{
public:
 PeerRadio& air_;std::string name;unsigned acks=0;ContactInfo us;ChannelDetails* pub=nullptr;
 Peer(PeerRadio& r,PeerRng& g,SimpleMeshTables& t,const char* n):BaseChatMesh(r,peerMillis,g,peerClock,*new StaticPoolPacketManager(16),t),air_(r),name(n){self_id=mesh::LocalIdentity(&g);pub=addChannel("Public","izOH6cXN6mrJ5e26oRXNcg==");}
 void know(const mesh::Identity& id){us=ContactInfo{};us.id=id;strcpy(us.name,"pager");us.type=ADV_TYPE_CHAT;us.out_path_len=0xFF;addContact(us);}
 std::vector<std::string> pump(){for(int i=0;i<8;++i){simNow+=1;loop();simNow+=400;}std::vector<std::string> v(air_.sent.begin(),air_.sent.end());air_.sent.clear();return v;}
 std::vector<std::string> advert(uint8_t type=ADV_TYPE_CHAT){uint8_t app[MAX_ADVERT_DATA_SIZE];AdvertDataBuilder b(type,name.c_str());const uint8_t n=b.encodeTo(app);sendFlood(createAdvert(self_id,app,n));return pump();}
 std::vector<std::string> direct(const char* text,uint32_t ts,uint8_t attempt=0){uint32_t ack,timeout;ContactInfo* c=lookupContactByPubKey(us.id.pub_key,PUB_KEY_SIZE);sendMessage(*c,ts,attempt,text,ack,timeout);return pump();}
 std::vector<std::string> channel(const char* text,uint32_t ts){sendGroupMessage(ts,pub->channel,name.c_str(),text,int(strlen(text)));return pump();}
protected:
 bool allowPacketForward(const mesh::Packet*)override{return false;}void onDiscoveredContact(ContactInfo&,bool,uint8_t,const uint8_t*)override{}void onContactPathUpdated(const ContactInfo&)override{}ContactInfo* processAck(const uint8_t*)override{++acks;return nullptr;}
 void onMessageRecv(const ContactInfo&,mesh::Packet*,uint32_t,const char*)override{}void onCommandDataRecv(const ContactInfo&,mesh::Packet*,uint32_t,const char*)override{}void onCLICommandRecv(const ContactInfo&,mesh::Packet*,uint32_t,const char*,char* r)override{r[0]=0;}void onSignedMessageRecv(const ContactInfo&,mesh::Packet*,uint32_t,const uint8_t*,const char*)override{}void onChannelMessageRecv(const mesh::GroupChannel&,mesh::Packet*,uint32_t,const char*)override{}
 uint8_t onContactRequest(const ContactInfo&,uint32_t,const uint8_t*,uint8_t,uint8_t*)override{return 0;}void onContactResponse(const ContactInfo&,const uint8_t*,uint8_t)override{}uint32_t calcFloodTimeoutMillisFor(uint32_t)const override{return 500;}uint32_t calcDirectTimeoutMillisFor(uint32_t,uint8_t)const override{return 500;}void onSendTimeout()override{}
 float getAirtimeBudgetFactor()const override{return 0;}int calcRxDelay(float,uint32_t)const override{return 0;}
};
struct Node{PeerRadio radio;PeerRng rng;SimpleMeshTables tables;Peer mesh;Node(const char* n,uint32_t seed):rng(seed),mesh(radio,rng,tables,n){}};
static void hear(const std::vector<std::string>& v){for(const auto& p:v){CHECK(air.hear(p,PROFILES[radio_driver.profile()].mhz,PROFILES[radio_driver.profile()].khz),"the chip was listening");run(12,50);}}

// ---- the phone ----
static void say(std::string f){simPhone.toDevice.push_back(f);run(4);}
static std::string answer(){if(simPhone.toPhone.empty())return "";const std::string s=simPhone.toPhone.front();simPhone.toPhone.pop_front();return s;}
static std::string ask(const std::string& f){simPhone.toPhone.clear();say(f);std::string s;do s=answer();while(!s.empty()&&(uint8_t(s[0])&0x80));return s;} // skip unasked notices
static std::string le(uint32_t v){return std::string(reinterpret_cast<const char*>(&v),4);}

#include "looks.h"
static void turnOff(){keepDrafts();} // what a tidy power-off adds; a cut adds nothing
static void restart(){ // everything in RAM is gone; flash and NVS stay
 the_mesh.~MyMesh();new(&the_mesh) MyMesh(radio_driver,rng,rtc_clock,tables,store);tables.~SimpleMeshTables();new(&tables) SimpleMeshTables();messages.~Log();new(&messages) Log();radio_driver.~Radio();new(&radio_driver) Pager::Radio();gate.~PhoneGate();new(&gate) PhoneGate();rtc_clock.~Clock();new(&rtc_clock) Pager::Clock();rtc_clock.setCurrentTime(1767225600);bluetooth.~SerialBLEInterface();new(&bluetooth) SerialBLEInterface();
 identityFrom=IdentityFrom::Stored;settings=PagerSettings{};page=Page::Inbox;bluetoothUp=asleep=explaining=draftDirty=false;upSeconds=0;forPhone=0;moreRow=listRow=settingsRow=0;scroll=0;toastOn=false;simPhone.near=false;simPhone.toDevice.clear();simPhone.toPhone.clear();air.listening=false;air.held.clear();SPIFFS.disk.dead=false;SPIFFS.disk.budget=-1;invalidate();dirty=true;setup();run(3);
}

int main(int argc,char** argv){
 if(argc>1)pictures=argv[1];
 // PHOSPHOR has been here before: it has an identity.
 {PeerRng g(5);mesh::LocalIdentity id(&g);uint8_t k[PRV_KEY_SIZE];id.writeTo(k,sizeof k);Preferences p;p.begin("nh-mesh");p.putBytes("identity",k,sizeof k);}
 const auto nvsKey=simNvs["nh-mesh/identity"];
 where="cold start";SPIFFS.formatted=false;setup();run(3);
 CHECK(SPIFFS.formats==1&&storageOK,"prepares its storage once");CHECK(air.sync==0x12&&air.mhz==910.525f&&air.khz==62.5f&&air.sf==7&&air.cr==5&&air.preamble==32&&air.tcxo==3.0f&&air.ldo&&air.dio2,"the radio as PHOSPHOR sets it, on MeshCore's channel");
 CHECK(air.listening&&shows("MESHCORE")&&shows("NO NEW")&&shows("# Public")&&shows("OPEN")&&shows("MORE"),"the inbox is up and listening, with no phone, Wi-Fi, Pi or C5");
 {uint8_t k[PRV_KEY_SIZE];the_mesh.self_id.writeTo(k,sizeof k);CHECK(!memcmp(k,nvsKey.data(),sizeof k)&&identityFrom==IdentityFrom::Phosphor,"it is the same node as PHOSPHOR");CHECK(simNvs["nh-mesh/identity"]==nvsKey,"and leaves that identity alone");CHECK(!strncmp(the_mesh.getNodePrefs()->node_name,"NH-",3),"with the same name: %s",the_mesh.getNodePrefs()->node_name);}

 Node ada("Ada",11),bay("Bay Relay",23),mia("Mia Lopez",37);for(Node* n:{&ada,&bay,&mia})n->mesh.know(the_mesh.self_id);
 where="hearing the mesh";
 {const auto p=ada.mesh.channel("Tide gate is open now",1798000100u);CHECK(!air.hear(p[0],910.525f,62.5f,0x2B),"Meshtastic's sync word would not have been heard");hear(p);}
 CHECK(shows("# Public")&&shows("1 NEW"),"a public message arrives");CHECK(M5Cardputer.Speaker.tones==1,"with one beep");
 hear(ada.mesh.advert());CHECK(the_mesh.getNumContacts()==1,"an advert makes a contact");hear(ada.mesh.direct("Can you bring the long rope?",1798000200u));
 CHECK(shows("Ada")&&shows("2 NEW")&&messages.unread()==2,"a direct message arrives");CHECK(radio_driver.refused>0&&!air.transmitted,"the engine tried to acknowledge it: dropped, not sent");

 where="one message, however often it is repeated";
 {const unsigned n=messages.size();hear(ada.mesh.direct("Can you bring the long rope?",1798000200u,1));hear(ada.mesh.direct("Can you bring the long rope?",1798000200u,2));CHECK(messages.size()==n&&messages.unread()==2,"two more copies add nothing");hear(ada.mesh.direct("Can you bring the long rope?",1798000260u));CHECK(messages.size()==n+1,"the same words sent again later are a new message");}

 where="reading";
 CHECK(!strncmp(talks[0].name,"Ada",4),"unread and newest comes first");tap(UP);tap(ENTER);CHECK(page==Page::Talk&&shows("ADA")&&shows("RX ONLY")&&shows("Can you bring the long"),"ENTER opens the unread talk");run(4);CHECK(messages.unread()==1&&messages.unread(open_)==0,"reading marks it read");
 tap(UP);CHECK(scroll==2,"up goes back, nothing is typed");tap(DOWN);tap(DOWN);CHECK(!scroll&&shows("THIS IS THE NEWEST"),"and down returns");
 where="writing";
 type("hi, H;.,/ ok?");{const Draft* d=messages.draft(open_);CHECK(d&&!strcmp(d->text,"hi, H;.,/ ok?"),"every key is text, got [%s]",d?d->text:"");}CHECK(!explaining&&page==Page::Talk,"H does not open help here");
 hold({at('a')});hold({at('a'),at('b')});hold({at('b')});release();CHECK(!strcmp(messages.draft(open_)->text,"hi, H;.,/ ok?ab"),"rolling keys type once each: [%s]",messages.draft(open_)->text);tap(DEL);tap(DEL);
 tap(ENTER);CHECK(page==Page::Review&&shows("TX LOCKED")&&shows("NOT SENT")&&shows("TO ADA")&&shows("hi, H;.,/ ok?"),"ENTER reviews");tap(ESC);CHECK(page==Page::Talk,"ESC edits");tap(ENTER);tap(ENTER);CHECK(page==Page::Inbox&&shows("DRAFT KEPT / NOT SENT"),"ENTER keeps it, and says it was not sent");run(100);CHECK(shows("DRAFT"),"and the inbox shows it");
 {const std::string full(170,'x');tap(ENTER);type(full.c_str());const Draft* d=messages.draft(open_);CHECK(d&&strlen(d->text)==(open_[0]=='D'?160:limit()),"a full draft stops at the limit: %u",unsigned(d?strlen(d->text):0));CHECK(shows("FULL LENGTH"),"and says so");for(int i=0;i<200;++i)tap(DEL);CHECK(!messages.draft(open_)||!messages.draft(open_)->text[0],"DEL empties it");CHECK(shows("NOTHING TO ERASE"),"and says when it is empty");}
 hold({at('q')});release();type("z long one here");{hold({DEL});run(30,60);release();CHECK(strlen(messages.draft(open_)->text)<6,"holding DEL keeps erasing: [%s]",messages.draft(open_)->text);}for(int i=0;i<8;++i)tap(DEL);type("On my way");tap(ESC);

 where="black screen";inbox();const unsigned before=messages.size();const auto drafts=std::string(messages.drafts[0].text);
 wait(61000);CHECK(asleep&&black(),"black after a minute, backlight off");wait(180000);CHECK(air.listening,"three minutes later it is still listening");
 hear(mia.mesh.advert());const auto msg=mia.mesh.direct("Meet at pier 7 at nine",1798000900u);hear(msg);CHECK(black(),"a message does not light the screen");CHECK(messages.size()==before+1&&messages.unread()==2,"it is stored once and unread");
 for(const auto& p:msg)air.hear(p,910.525f,62.5f);run(20);CHECK(messages.size()==before+1,"a repeater's copy adds nothing");
 {const Page was=page;const uint32_t refused=radio_driver.refused;tap(ENTER);CHECK(!asleep&&page==was&&page==Page::Inbox,"the waking key opens nothing");CHECK(shows("Mia Lopez")&&shows("1 NEW")&&messages.unread()==2&&!strcmp(talks[chosenRow()].name,"Mia Lopez"),"the message is there, still unread");CHECK(radio_driver.refused==refused&&!air.transmitted,"and nothing was sent");}
 where="wake with a letter";for(const K& k:{at('x'),at('h'),DEL,ESC,TAB,at(';')}){inbox();tap(ENTER);const std::string d=messages.draft(open_)?messages.draft(open_)->text:"";wait(61000);CHECK(black(),"asleep in a talk");tap(k);CHECK(page==Page::Talk&&!asleep&&d==(messages.draft(open_)?messages.draft(open_)->text:""),"the key is swallowed");}

 where="phone";inbox();tap(TAB);for(int i=0;i<3;++i)tap(DOWN);tap(ENTER);CHECK(page==Page::Phone&&shows("OFF")&&!simPhone.begins,"Bluetooth has not started");tap(ENTER);CHECK(simPhone.begins==1&&shows("WAITING")&&shows("PIN")&&simPhone.pin>=100000&&simPhone.pin<=999999,"a random PIN is on screen");
 simPhone.near=true;run(3);CHECK(shows("CONNECTED"),"it connects");
 CHECK(ask(std::string("\x16\x08",2))[0]==13,"device query is answered");{const std::string s=ask(std::string("\x01\0\0\0\0\0\0\0test",12));CHECK(s.size()>40&&s[0]==5&&!memcmp(s.data()+4,the_mesh.self_id.pub_key,32),"the phone sees the same node");CHECK(s[2]==2&&s[3]==2,"no power to turn up");}
 CHECK(ask("\x06"+le(1798300000u))[0]==0&&rtc_clock.sure,"the phone sets the clock");
 {std::vector<std::string> got;for(int i=0;i<40;++i){const std::string s=ask("\x0a");if(s.empty()||s[0]==10)break;got.push_back(s);}unsigned ropes=0;for(auto& s:got)ropes+=s.find("Can you bring the long rope?")!=std::string::npos;CHECK(got.size()==4,"four messages reach the phone, got %u",unsigned(got.size()));CHECK(ropes==2&&gate.repeats==2,"the two repeated copies do not: %u, %lu held back",ropes,(unsigned long)gate.repeats);}
 {const std::string key(reinterpret_cast<const char*>(ada.mesh.self_id.pub_key),32);const float f=the_mesh.getNodePrefs()->freq;const uint32_t before=radio_driver.refused;
  struct T{const char* what;std::string f;int code;};const T no[]={{"direct message",std::string("\x02\0\0",3)+le(1)+key.substr(0,6)+"hello",4},{"channel message",std::string("\x03\0\0",3)+le(1)+"hello",4},{"advert",std::string("\x07",1),4},{"share contact","\x10"+key,4},{"raw data",std::string("\x19\0",2)+"abcdef",4},{"login","\x1a"+key+"pw",4},{"status request","\x1b"+key,4},{"trace",std::string("\x24",1)+std::string(12,'\1'),4},{"telemetry request",std::string("\x27\0\0\0",4)+key,4},{"binary request","\x32"+key+"x",4},{"path discovery",std::string("\x34\0",2)+key,4},{"control data",std::string("\x37\x80\1",3),4},{"anonymous request","\x39"+key+"x",4},{"channel data",std::string("\x3e\0\xff\1\1x",6),4},{"raw packet",std::string("\x41\0\1\2\3",5),4},
   {"radio settings","\x0b"+le(915000)+le(250000)+"\x0a\x05",4},{"power",std::string("\x0c\x16",2),4},{"timing","\x15"+le(0)+le(0),4},{"automatic replies",std::string("\x26\0\x3f\1\2",5),4},{"path size",std::string("\x3d\0\1",3),4},{"region",std::string("\x36\0",2)+std::string(16,'k'),4},
   {"private key out","\x17",1},{"private key in","\x18"+std::string(64,'k'),1},{"signing","\x21",1},{"PIN",std::string("\x25",1)+le(123456),1},{"position","\x0e"+le(1)+le(1),1},{"factory reset","\x33reset",1},{"restart","\x13reboot",1},{"command line","\x42set tx 22",1},{"a command from a later app","\x7fxyz",1},{"remote command rights","\x09"+key+std::string("\1\x10\xff",3)+std::string(64,'\0')+std::string(32,'n')+le(1),1}};
  for(const T& t:no){const unsigned was=gate.refused;const std::string s=ask(t.f);CHECK(s.size()==2&&s[0]==1&&s[1]==t.code,"%s gets an error, got %u bytes, code %d",t.what,unsigned(s.size()),s.size()>1?s[1]:-1);CHECK(gate.refused==was+1,"%s is counted",t.what);}
  CHECK(shows("REFUSED"),"and the pager says so");CHECK(the_mesh.getNodePrefs()->freq==f&&air.mhz==910.525f&&ESP.restarts==0&&radio_driver.refused==before&&!air.transmitted,"none of it did anything");}
 {simPhone.room=0;simPhone.toPhone.clear();simPhone.toDevice.push_back(std::string("\x07",1));simPhone.toDevice.push_back("\x05");run(6);simPhone.room=4;run(6);CHECK(simPhone.toPhone.size()==2&&simPhone.toPhone[0][0]==1&&simPhone.toPhone[1][0]==9,"a refusal waits for room and is never lost");}
 where="draft and phone";inbox();for(int i=0;i<4&&!shows("DRAFT");++i)run(20);{unsigned r=0;gather();for(unsigned i=0;i<talkCount;++i)if(talks[i].draft)r=i;memcpy(chosen,talks[r].conv,CONV);dirty=true;run(2);tap(ENTER);const std::string d=messages.draft(open_)->text;type(" now");for(int i=0;i<3;++i){simPhone.near=false;run(10);simPhone.near=true;run(10);ask(std::string("\x16\x08",2));ask("\x0a");}CHECK(d+" now"==messages.draft(open_)->text&&page==Page::Talk,"a draft survives the phone coming and going");}
 hear(bay.mesh.advert(ADV_TYPE_REPEATER));

 where="power cut";{const unsigned n=messages.size(),u=messages.unread();const std::string d=messages.draft(open_)->text;const auto id=the_mesh.self_id;run(100);restart();CHECK(messages.size()==n&&messages.unread()==u,"messages and read marks come back: %u of %u, %u unread of %u",messages.size(),n,messages.unread(),u);bool found=false;for(auto& x:messages.drafts)found|=d==x.text;CHECK(found,"and the draft");CHECK(the_mesh.self_id.matches(id)&&identityFrom==IdentityFrom::Stored&&the_mesh.getNumContacts()>=2,"same node, same contacts");CHECK(simNvs["nh-mesh/identity"]==nvsKey,"PHOSPHOR's identity untouched");CHECK(shows("earlier")||shows("NEW"),"no invented times before the clock is known");}
 for(long cut:{0L,1L,100L,long(Pager::Log::RECORD)-1}){where="power cut while storing, after "+std::to_string(cut)+" bytes";const unsigned n=messages.size();SPIFFS.disk.budget=cut;hear(ada.mesh.channel(("Cut test "+std::to_string(cut)).c_str(),1798002000u+uint32_t(cut)));restart();CHECK(messages.size()==n,"what was there is still there: %u of %u",messages.size(),n);hear(ada.mesh.channel(("After cut "+std::to_string(cut)).c_str(),1798003000u+uint32_t(cut)));restart();CHECK(messages.size()==n+1,"and new ones are stored after it: %u of %u",messages.size(),n+1);}
 {where="damaged storage";const unsigned n=messages.size();const std::string last=messages[n-1].text;auto& v=SPIFFS.disk.files[SPIFFS.disk.files["/pager1.log"].size()&&SPIFFS.disk.files["/pager0.log"].size()<SPIFFS.disk.files["/pager1.log"].size()?"/pager1.log":"/pager0.log"];v[v.size()-Pager::Log::RECORD/2]^=0x20;restart();bool wrong=false;for(unsigned i=0;i<messages.size();++i)wrong|=!strncmp(messages[i].text,"After",5)&&strncmp(messages[i].text,"After cut ",10);CHECK(messages.size()==n-1&&!wrong,"a record that changed in storage is left out, not shown wrong: %u of %u, last was [%s]",messages.size(),n,last.c_str());}
 for(long cut:{0L,3L,500L,long(Pager::Log::DRAFT_FILE)-1}){where="power cut while saving a draft, after "+std::to_string(cut)+" bytes";inbox();tap(ENTER);for(int i=0;i<170;++i)tap(DEL);type("Kept text");tap(ESC);run(100);std::string kept="Kept text";tap(ENTER);type(" plus");SPIFFS.disk.budget=cut;keepDrafts();restart();bool found=false;for(auto& x:messages.drafts)found|=kept==x.text;CHECK(found,"the last good draft is there");}
 where="many messages";{for(int i=0;i<150;++i){char t[40];snprintf(t,sizeof t,"Message number %d",i);hear(mia.mesh.channel(t,1798004000u+uint32_t(i)));}CHECK(messages.size()==Pager::Log::KEEP,"the newest %u are kept",messages.size());CHECK(!strcmp(messages[messages.size()-1].text,"Message number 149"),"in order");restart();CHECK(messages.size()>=24&&!strcmp(messages[messages.size()-1].text,"Message number 149"),"after a restart too: %u",messages.size());CHECK(SPIFFS.disk.files["/pager0.log"].size()<=16384&&SPIFFS.disk.files["/pager1.log"].size()<=16384,"in two small files");}

 where="LAB channel";inbox();tap(TAB);tap(DOWN);tap(DOWN);tap(ENTER);CHECK(page==Page::Radio&&shows("LISTENING")&&shows("BOSTON"),"the radio page");tap(RIGHTK);CHECK(air.mhz==915.0f&&air.khz==500.0f&&air.sync==0x12&&shows("LAB")&&air.listening,"LAB");{const auto p=ada.mesh.channel("Lab check",1798009000u);CHECK(!air.hear(p[0],910.525f,62.5f),"BOSTON is not heard on LAB");hear(p);CHECK(!strcmp(messages[messages.size()-1].text,"Lab check"),"LAB is");}
 tap(ENTER);CHECK(shows("PAUSED")&&!air.listening,"ENTER lets go of the radio");run(40);CHECK(!air.listening,"and it stays off");tap(ENTER);CHECK(shows("LISTENING")&&air.listening,"and takes it back");restart();CHECK(air.mhz==915.0f&&radio_driver.profile()==1,"the channel is remembered");inbox();tap(TAB);tap(DOWN);tap(DOWN);tap(ENTER);tap(LEFTK);CHECK(air.mhz==910.525f,"back to BOSTON");

 where="back to PHOSPHOR";inbox();tap(TAB);tap(UP);tap(ENTER);CHECK(page==Page::Exit&&shows("one")&&shows("by USB"),"one program: it says how");tap(ENTER);CHECK(!simBoot&&!ESP.restarts,"and does nothing");
 simAppCount=2;tap(ESC);tap(ENTER);CHECK(shows("The pager stops"),"two programs: it asks");tap(ESC);CHECK(!ESP.restarts,"ESC stays");tap(ENTER);tap(ENTER);CHECK(simBoot==&simApps[1]&&ESP.restarts==1&&!air.listening,"ENTER starts the other one, radio quiet");simAppCount=1;simBoot=nullptr;restart();
 CHECK(simConfirmed,"after 15 good seconds the start counts as good");

 where="no radio";air.beginCode=-2;restart();CHECK(shows("NO RADIO"),"the inbox says so");tap(TAB);tap(DOWN);tap(DOWN);tap(ENTER);CHECK(shows("Check the LoRa cap")&&shows("RETRY"),"and the radio page how to go on");air.beginCode=0;tap(ENTER);CHECK(shows("LISTENING")&&air.listening,"it can try again");
 where="other identities";{auto keep=simNvs["nh-mesh/identity"];simNvs["nh-mesh/identity"].assign(64,0);SPIFFS.disk.files.clear();restart();CHECK(identityFrom==IdentityFrom::Unsaved&&simNvs["nh-mesh/identity"]==std::vector<uint8_t>(64,0),"a damaged one is not overwritten");simNvs.erase("nh-mesh/identity");SPIFFS.disk.files.clear();restart();CHECK(identityFrom==IdentityFrom::New&&simNvs["nh-mesh/identity"].size()==64,"without one it makes its own, offline, and leaves it for PHOSPHOR");simNvs["nh-mesh/identity"]=keep;SPIFFS.disk.files.clear();restart();CHECK(identityFrom==IdentityFrom::Phosphor,"and takes PHOSPHOR's again");}

 where="USB";Serial.out.clear();Serial.in="LORA TEXT hi\nY\n?";run(3);CHECK(Serial.out.find("PAGER rx-only channel=BOSTON")!=std::string::npos&&Serial.out.find("Ada")==std::string::npos,"? answers with numbers only");
 everyScreen(ada,bay,mia);everyKey(ada,bay,mia);monkey(ada,mia);
 CHECK(!air.transmitted,"nothing was ever transmitted");
 if(failures){printf("FAIL pager: %u of %u checks\n",failures,checks);return 1;}
 printf("PASS pager: hears, stores, drafts, wakes, survives power cuts, refuses the phone, never transmits: %u checks\n",checks);
}
