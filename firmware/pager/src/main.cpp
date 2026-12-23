// MeshCore pager for the Cardputer ADV and the Cap LoRa-1262: read, draft, share with the phone. It never
// sends: see PagerRadio.h. One engine, MeshCore's own companion firmware, serves the keyboard and the phone.
#include <Arduino.h>
#include <M5Cardputer.h>
#include <Preferences.h>
#include <SPIFFS.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_random.h>
#include <type_traits>
#include <algorithm>
#include <stdarg.h>
#include <MyMesh.h>
#include <helpers/esp32/SerialBLEInterface.h>
#include "target.h"
#include "PhoneGate.h"
#include "PagerLog.h"
// PHOSPHOR's display standard: same type, same colors, same legibility rules.
#include "LabContract.h"
#include "PanelMetrics.h"
#include "PanelText.h"

static bool dirty=true;
struct PagerSettings{uint8_t version=1,bright=5,beep=1,phone=0,profile=0,spare=0;uint16_t idle=60;bool valid()const{return version==1&&bright>=1&&bright<=10&&beep<=1&&phone<=1&&profile<Pager::PROFILE_COUNT&&idle>=15&&idle<=300;}};
static PagerSettings settings;
namespace Console{static uint8_t activeBrightness(){return uint8_t(settings.bright*25);}}
#include "PanelDraw.h"

class EspRng:public mesh::RNG{public:void random(uint8_t* d,size_t n)override{esp_fill_random(d,n);}};
static EspRng rng;static SimpleMeshTables tables;static DataStore store(SPIFFS,rtc_clock);
MyMesh the_mesh(radio_driver,rng,rtc_clock,tables,store);
static SerialBLEInterface bluetooth;

namespace Pager {
using namespace Console;using Console::BG;using Console::IVORY;using Console::MUTED;using Console::AMBER;using Console::SIGNAL;using Console::RED;using Console::VIOLET; // M5GFX has colors of the same names
using NH::Type::COLS;using NH::Type::ROWS;
static PhoneGate gate;static Log messages;
static uint16_t bootId=0;static uint32_t upSeconds=0,bootClock=0;static unsigned forPhone=0;
static uint32_t pin=0;static bool bluetoothUp=false,storageOK=false;
enum class Page:uint8_t{Inbox,Talk,Review,More,Contacts,Repeaters,Repeater,Radio,Phone,Settings,Exit};
static Page page=Page::Inbox;static unsigned moreRow=0,listRow=0,settingsRow=0;static bool asleep=false,explaining=false;
static uint32_t lastKey=0,lastEdit=0,lastBeep=0;static bool draftDirty=false;

// ---- words ----
// Radio text is anyone's text: plain printable characters only, and the usual typographic ones made plain.
static void plain(char* out,size_t cap,const char* in){
 size_t n=0;const uint8_t* s=reinterpret_cast<const uint8_t*>(in);
 while(*s&&n+1<cap){
  if(*s<0x80){out[n++]=*s>=32&&*s<127?char(*s):' ';++s;continue;}
  char c='?';if(s[0]==0xE2&&s[1]==0x80)c=s[2]==0x98||s[2]==0x99?'\'':s[2]==0x9C||s[2]==0x9D?'"':s[2]==0x93||s[2]==0x94?'-':s[2]==0xA6?'.':'?';
  if(s[0]==0xC3&&s[1]>=0x80&&s[1]<0xC0)c="AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"[s[1]-0x80]; // letters without their accents
  out[n++]=c;++s;while((*s&0xC0)==0x80)++s;
 }
 while(n&&out[n-1]==' ')--n;out[n]=0;
}
static const char* ago(uint32_t s,char* b,size_t n){if(s<60)snprintf(b,n,"now");else if(s<3600)snprintf(b,n,"%um",unsigned(s/60));else if(s<86400)snprintf(b,n,"%uh",unsigned(s/3600));else snprintf(b,n,"%ud",unsigned(s/86400));return b;}
// How long ago, but only where our own clock can know it.
static const char* when(const Message& m,char* b,size_t n){
 if(m.boot==bootId)return ago(upSeconds-m.up,b,n);const uint32_t now=rtc_clock.getCurrentTime();
 if(m.sure&&rtc_clock.sure&&now>=m.time)return ago(now-m.time,b,n);snprintf(b,n,"earlier");return b;
}
static const char* heardAt(uint32_t t,char* b,size_t n){const uint32_t now=rtc_clock.getCurrentTime();if((rtc_clock.sure||t>=bootClock)&&now>=t)return ago(now-t,b,n);snprintf(b,n,"earlier");return b;}

// Names in a header are capitals: the bar is too low for the tails of y and g.
static const char* capitals(const char* s,char* b,size_t n){size_t i=0;for(;s[i]&&i+1<n;++i)b[i]=char(toupper(uint8_t(s[i])));b[i]=0;return b;}

// ---- conversations ----
struct Talk{uint8_t conv[CONV];char name[NAME];unsigned unread;uint32_t last;const Message* newest;bool draft;};
static Talk talks[24];static unsigned talkCount=0;
static uint8_t open_[CONV]{};static char openName[NAME]{};static int scroll=0; // the open conversation; lines up from its end
static uint8_t chosen[CONV]{};                                            // the selection follows the conversation, not the row
static void channelConv(const ChannelDetails& c,uint8_t* conv){conv[0]='C';mesh::Utils::sha256(conv+1,CONV-1,c.channel.secret,sizeof c.channel.secret);}
static void contactConv(const uint8_t* key,uint8_t* conv){conv[0]='D';memcpy(conv+1,key,CONV-1);}
static Talk* talkOf(const uint8_t* conv,const char* name){
 for(unsigned i=0;i<talkCount;++i)if(!memcmp(talks[i].conv,conv,CONV))return &talks[i];
 if(talkCount==sizeof talks/sizeof *talks)return nullptr;Talk& t=talks[talkCount++];memset(&t,0,sizeof t);memcpy(t.conv,conv,CONV);snprintf(t.name,sizeof t.name,"%s",name);return &t;
}
static void nameOf(const uint8_t* conv,const char* fallback,char* out){ // a contact may have been renamed or removed since
 const ContactInfo* c=conv[0]=='D'?the_mesh.lookupContactByPubKey(conv+1,CONV-1):nullptr;if(c&&c->name[0])plain(out,NAME,c->name);else snprintf(out,NAME,"%s",fallback&&*fallback?fallback:"UNKNOWN");
}
static void gather(){
 talkCount=0;char name[NAME];uint8_t conv[CONV];
 for(int i=0;i<MAX_GROUP_CHANNELS;++i){ChannelDetails c;if(!the_mesh.getChannel(i,c)||!c.name[0])continue;channelConv(c,conv);char raw[NAME];plain(raw,sizeof raw-2,c.name);snprintf(name,sizeof name,"%s%s",raw[0]=='#'?"":"# ",raw);talkOf(conv,name);}
 for(unsigned i=messages.size();i--;){Message& m=messages[i];nameOf(m.conv,m.conv[0]=='D'?m.from:"# OLD CHANNEL",name);if(Talk* t=talkOf(m.conv,name)){if(!t->newest){t->newest=&m;t->last=m.id;}t->unread+=m.unread;}}
 for(auto& d:messages.drafts)if(d.text[0]){nameOf(d.conv,"DRAFT",name);if(Talk* t=talkOf(d.conv,name))t->draft=true;}
 std::stable_sort(talks,talks+talkCount,[](const Talk& a,const Talk& b){return (a.unread>0)!=(b.unread>0)?a.unread>0:a.last>b.last;});
}
static unsigned chosenRow(){for(unsigned i=0;i<talkCount;++i)if(!memcmp(talks[i].conv,chosen,CONV))return i;return 0;}

// ---- what the engine tells the screen ----
static void beep(){const uint32_t now=millis();if(settings.beep&&(!lastBeep||now-lastBeep>=10000)){lastBeep=now?now:1;M5Cardputer.Speaker.tone(1800,70);}}
class Screen:public MeshEventListener{
 void arrived(const uint8_t* conv,const char* from,const char* text,uint32_t sent,mesh::Packet* p){
  Message m;memset(&m,0,sizeof m);memcpy(m.conv,conv,CONV);plain(m.from,sizeof m.from,from);plain(m.text,sizeof m.text,text);m.senderTime=sent;m.time=rtc_clock.getCurrentTime();m.up=upSeconds;m.boot=bootId;m.sure=rtc_clock.sure;
  if(p){m.hops=p->isRouteFlood()?p->path_len&63:0;m.snr4=int8_t(p->getSNR()*4);}
  if(messages.add(m,conv[0]=='D')){beep();dirty=true;}
 }
public:
 void onMessageRecv(mesh::Packet* p,const ContactInfo& from,uint8_t type,uint32_t sent,const char* text)override{if(type==TXT_TYPE_CLI_COMMAND)return;uint8_t conv[CONV];contactConv(from.id.pub_key,conv);arrived(conv,from.name,text,sent,p);}
 void onChannelMessageRecv(mesh::Packet* p,ChannelDetails& c,const char* text)override{ // "NAME: text", and the name is whatever the sender wrote
  uint8_t conv[CONV];channelConv(c,conv);char from[NAME]="UNSIGNED";const char* cut=strstr(text,": ");if(cut&&cut>text&&cut-text<32){char raw[33];memcpy(raw,text,size_t(cut-text));raw[cut-text]=0;plain(from,sizeof from,raw);text=cut+2;}arrived(conv,from,text,0,p);
 }
 void onQueueSizeChanged(int n)override{forPhone=unsigned(n<0?0:n);if(page==Page::Phone)dirty=true;}
 void onDiscoveredContact(ContactInfo&,bool,uint8_t,const uint8_t*)override{dirty=true;}
};
static Screen listener;

// ---- settings, phone, exit ----
static void saveSettings(){Preferences p;if(!p.begin("nh-pager",false))return;p.putBytes("settings",&settings,sizeof settings);p.end();}
static void phone(bool on){
 if(on&&!bluetoothUp){pin=100000+esp_random()%900000;the_mesh.setBLEPin(pin);bluetooth.begin(BLE_NAME_PREFIX,the_mesh.getNodePrefs()->node_name,pin);gate.attach(&bluetooth);bluetoothUp=true;}
 if(bluetoothUp){if(on)gate.enable();else gate.disable();}settings.phone=on;dirty=true;
}
// The other program on this unit, if there is room for two and one is there.
static const esp_partition_t* other(){
 const esp_partition_t* here=esp_ota_get_running_partition();const esp_partition_t* found=nullptr;
 for(auto it=esp_partition_find(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_ANY,nullptr);it;it=esp_partition_next(it)){const esp_partition_t* p=esp_partition_get(it);esp_app_desc_t d;if(p&&here&&p->address!=here->address&&esp_ota_get_partition_description(p,&d)==ESP_OK)found=p;}
 return found;
}
static const char* leave(){
 const esp_partition_t* p=other();if(!p)return "NOTHING TO RETURN TO";messages.saveDrafts();if(bluetoothUp)gate.disable();radio_driver.pause(true); // hand the radio over quiet
 if(esp_ota_set_boot_partition(p)!=ESP_OK){radio_driver.pause(false);return "PHOSPHOR IMAGE IS DAMAGED";}delay(100);ESP.restart();return "RESTARTING";
}

// ---- drawing ----
static void cardMove(int d){if(cardCount<2){toast("NO MORE ON THIS PAGE");return;}cardSel=uint8_t((int(cardSel)+cardCount+d)%cardCount);dirty=true;}
static void drawInbox(){
 gather();const unsigned sel=chosenRow(),first=NH::Type::pageOf(sel),total=messages.unread();if(talkCount)memcpy(chosen,talks[sel].conv,CONV);char b[24];
 screen(0x100);if(radio_driver.fault)header("MESHCORE","NO RADIO",RED);else if(radio_driver.paused)header("MESHCORE","PAUSED",AMBER);else if(total){snprintf(b,sizeof b,"%u NEW",total);header("MESHCORE",b,AMBER);}else header("MESHCORE","NO NEW",MUTED);
 for(unsigned i=first;i<talkCount&&i<first+ROWS;++i){const Talk& t=talks[i];
  if(t.unread)snprintf(b,sizeof b,"%u NEW",t.unread);else if(t.draft)snprintf(b,sizeof b,"DRAFT");else if(t.newest)when(*t.newest,b,sizeof b);else b[0]=0;
  if(i==sel)bar(i-first,t.name,b);else paint(i-first,t.name,t.unread?IVORY:MUTED,b,t.unread?AMBER:t.draft?VIOLET:MUTED);}
 if(!talkCount)text(0,"NO CHANNELS YET",MUTED);
 pages((talkCount+ROWS-1)/ROWS,first/ROWS);footer("ENTER","OPEN","TAB","MORE");done();
}
// The conversation as lines, counted from the end: each message is a line with its sender and time, then its text.
struct Line{char text[COLS+1],right[12];bool head;};
static int history(int skip,Line* out,int want){ // fills out[] with the lines above the last `skip`; returns how many lines there are
 int at=0;char rows[8][COLS+1];
 for(unsigned i=messages.size();i--;){const Message& m=messages[i];if(memcmp(m.conv,open_,CONV))continue;
  const int n=int(NH::Type::wrap(m.text[0]?m.text:"(EMPTY)",rows,8));
  for(int k=n;k>=0;--k,++at)if(at>=skip&&at<skip+want){Line& l=out[want-1-(at-skip)];l.head=!k;l.right[0]=0;if(k)snprintf(l.text,sizeof l.text,"%s",rows[k-1]);else{snprintf(l.text,sizeof l.text,"%s",m.from);when(m,l.right,sizeof l.right);}}
 }
 return at;
}
static size_t limit(){return open_[0]=='C'?size_t(158-strlen(the_mesh.getNodePrefs()->node_name)):160;} // MeshCore puts "NAME: " in front of a channel message
static void drawTalk(){
 const Draft* d=messages.draft(open_);const size_t len=d?strlen(d->text):0;const int room=len?2:4;Line l[4];memset(l,0,sizeof l);char b[COLS+2];
 const int total=history(0,l,0);if(scroll>total-room)scroll=total-room;if(scroll<0)scroll=0;memset(l,0,sizeof l);history(scroll,l,room);
 if(len)snprintf(b,sizeof b,"%u/%u",unsigned(len),unsigned(limit()));else snprintf(b,sizeof b,"RX ONLY");
 char title[NAME];screen(0x200+(len?1:0));header(capitals(openName,title,sizeof title),b,AMBER);
 if(!total){text(0,"NO MESSAGES YET",MUTED);if(!len)text(1,"Type to write a draft",IVORY);}
 else{const int blank=total<room?room-total:0;for(int i=0;i<room;++i){const Line& x=l[(i+blank)%room];if(i<room-blank)paint(unsigned(i),x.text,x.head?SIGNAL:IVORY,x.right,MUTED);}}
 if(len){const size_t line=len/COLS,first=line>1?line-1:0;for(unsigned i=0;i<2;++i){const size_t at=(first+i)*COLS;size_t n=at<len?std::min(COLS,len-at):0;memcpy(b,d->text+at,n);if(n<COLS&&at<=len&&(at+n==len))b[n++]='_';b[n]=0;paint(2+i,b,IVORY);}entryBox(2,2);}
 if(total>room)pages(unsigned((total+room-1)/room),unsigned((total-room-scroll+room-1)/room));
 if(len)footer("ENTER","REVIEW","ESC","BACK");else if(total>room)footer("\3\4","SCROLL","ESC","BACK");else footer("TYPE","A DRAFT","ESC","BACK");
 done();if(!scroll&&!asleep&&messages.markRead(open_))dirty=true;
}
static void drawReview(){
 const Draft* d=messages.draft(open_);static char rows[8][COLS+1];const unsigned n=d?NH::Type::wrap(d->text,rows,8):0;char b[28],title[NAME];snprintf(b,sizeof b,"TO %s",capitals(openName,title,sizeof title));
 screen(0x300);header("REVIEW",b,SIGNAL);for(unsigned at=0;at<n||!at;at+=3)if(card()){for(unsigned k=0;k<3&&at+k<n;++k)text(k,rows[at+k]);bar(3,L("TX LOCKED"),L("NOT SENT"));}
 footer("ENTER","KEEP","ESC","EDIT");done();
}
static bool isTalkable(uint8_t type){return type==ADV_TYPE_CHAT||type==ADV_TYPE_ROOM;}
static uint8_t order[MAX_CONTACTS];static unsigned listed=0;
static bool contact(unsigned slot,ContactInfo& c){return the_mesh.getContactByIdx(MAX_ANON_CONTACTS+slot,c)&&!c.isEmptySlot();}
static void listContacts(bool talkable){
 listed=0;static uint32_t heard[MAX_CONTACTS];ContactInfo c;const unsigned n=unsigned(std::max(0,the_mesh.getNumContacts()));
 for(unsigned i=0;i<n&&i<MAX_CONTACTS;++i)if(contact(i,c)&&isTalkable(c.type)==talkable){heard[i]=c.lastmod;order[listed++]=uint8_t(i);}
 std::sort(order,order+listed,[&](uint8_t a,uint8_t b){return heard[a]!=heard[b]?heard[a]>heard[b]:a<b;});
}
static void drawContacts(bool talkable){
 listContacts(talkable);if(listRow>=listed)listRow=listed?listed-1:0;const unsigned first=NH::Type::pageOf(listRow);char b[24],name[NAME];ContactInfo c;
 screen(talkable?0x400:0x500);snprintf(b,sizeof b,"%u",listed);header(talkable?"CONTACTS":"REPEATERS",b);
 for(unsigned i=first;i<listed&&i<first+ROWS;++i){if(!contact(order[i],c))continue;plain(name,sizeof name,c.name);heardAt(c.lastmod,b,sizeof b);if(i==listRow)bar(i-first,name,b);else paint(i-first,name,IVORY,b,MUTED);}
 if(!listed){text(0,talkable?L("NO CONTACTS YET"):L("NO REPEATERS YET"),MUTED);text(1,"They appear when their",MUTED);text(2,"advert is heard.",MUTED);}
 pages((listed+ROWS-1)/ROWS,first/ROWS);if(listed)footer("ENTER",talkable?"OPEN":"MORE","ESC","BACK");else footer("ESC","BACK");done();
}
static void drawRepeater(){
 ContactInfo c;if(listRow>=listed||!contact(order[listRow],c)){page=Page::Repeaters;dirty=true;return;}char b[24],name[NAME];plain(name,sizeof name,c.name);
 screen(0x510);header("REPEATER",c.type==ADV_TYPE_REPEATER?"":"SENSOR");text(0,name,SIGNAL);fact(1,"Heard",heardAt(c.lastmod,b,sizeof b));
 if(c.out_path_len==0xFF)fact(2,"Hops","NOT KNOWN",MUTED);else{snprintf(b,sizeof b,"%u",c.out_path_len&63);fact(2,"Hops",b);}
 snprintf(b,sizeof b,"%02X%02X%02X%02X",c.id.pub_key[0],c.id.pub_key[1],c.id.pub_key[2],c.id.pub_key[3]);fact(3,"Key starts",b);footer("ESC","BACK");done();
}
static const char* phoneWord(){return !bluetoothUp||!gate.isEnabled()?"OFF":gate.isConnected()?"CONNECTED":"WAITING";}
enum More:unsigned{MContacts,MRepeaters,MRadio,MPhone,MSettings,MHelp,MExit,MCount};
static void drawMore(){
 static const char* const label[]={"Contacts","Repeaters","Radio","Phone link","Settings","How this works","Back to PHOSPHOR"};char value[24]="",b[8];const unsigned first=NH::Type::pageOf(moreRow);
 screen(0x600);const int charge=M5Cardputer.Power.getBatteryLevel();if(charge>=0&&charge<=100)snprintf(b,sizeof b,"%d%%",charge);else snprintf(b,sizeof b,"--");header("MORE",b,charge>=0&&charge<15?RED:MUTED);
 for(unsigned i=first;i<MCount&&i<first+ROWS;++i){value[0]=0;
  if(i==MContacts||i==MRepeaters){listContacts(i==MContacts);snprintf(value,sizeof value,"%u",listed);}else if(i==MRadio)snprintf(value,sizeof value,"%s",radio_driver.fault?"FAULT":radio_driver.paused?"PAUSED":"LISTENING");else if(i==MPhone)snprintf(value,sizeof value,"%s",phoneWord());
  if(i==moreRow)bar(i-first,label[i],value);else paint(i-first,label[i],IVORY,value,MUTED);}
 pages((MCount+ROWS-1)/ROWS,first/ROWS);footer("ENTER","OPEN","ESC","BACK");done();
}
static void drawRadio(){
 const Profile& p=PROFILES[radio_driver.profile()];char b[28];screen(0x700);header("RADIO","RX ONLY");
 if(card()){
  if(radio_driver.fault&&!radio_driver.ready){hero("NO RADIO",RED);text(0,radio_driver.fault,AMBER);text(1,"Check the LoRa cap.",MUTED);}
  else{hero(radio_driver.fault?"FAULT":radio_driver.paused?"PAUSED":"LISTENING",radio_driver.fault?RED:radio_driver.paused?AMBER:SIGNAL);
   choice(0,"Channel",p.name,false);snprintf(b,sizeof b,"%.3f MHz",double(p.mhz));char c[12];snprintf(c,sizeof c,p.khz<100?"BW %.1f":"BW %.0f",double(p.khz));paint(1,b,IVORY,c,IVORY);fact(2,"Packets heard",(unsigned long)radio_driver.received);}
 }
 if(card()){
  if(radio_driver.received){snprintf(b,sizeof b,"%.0f dBm",double(radio_driver.getLastRSSI()));fact(0,"Last signal",b);snprintf(b,sizeof b,"%.1f dB",double(radio_driver.getLastSNR()));fact(1,"Last SNR",b);}else{fact(0,"Last signal","--",MUTED);fact(1,"Last SNR","--",MUTED);}
  if(radio_driver.getNoiseFloor()){snprintf(b,sizeof b,"%d dBm",radio_driver.getNoiseFloor());fact(2,"Noise floor",b);}else fact(2,"Noise floor","--",MUTED);fact(3,"Damaged",(unsigned long)radio_driver.damaged);
 }
 if(card()){text(0,"THIS CANNOT TRANSMIT",AMBER);fact(1,"Sends dropped",(unsigned long)radio_driver.refused);fact(2,"Phone refused",(unsigned long)gate.refused);fact(3,"Copies hidden",(unsigned long)gate.repeats);}
 if(!radio_driver.ready)footer("ENTER","RETRY","ESC","BACK");else if(radio_driver.paused)footer("ENTER","LISTEN","\1\2","CHANNEL");else footer("ENTER","PAUSE","\1\2","CHANNEL");done();
}
static void drawPhone(){
 const bool on=bluetoothUp&&gate.isEnabled(),linked=on&&gate.isConnected();char b[24];screen(0x800+on);header("PHONE LINK","BLUETOOTH",MUTED);
 hero(phoneWord(),linked?SIGNAL:on?AMBER:MUTED);
 if(on){if(linked)text(0,"Phone reads and drafts.",IVORY);else{snprintf(b,sizeof b,"%06u",unsigned(pin));fact(0,"PIN",b,AMBER);}fact(1,"Waiting for it",(unsigned long)forPhone);if(gate.refused)fact(2,"Refused",(unsigned long)gate.refused,AMBER);else text(2,"It cannot send or tune.",MUTED);}
 else{text(0,"Turn on, then pair in",IVORY);text(1,"the MeshCore app.",IVORY);text(2,"It cannot send or tune.",MUTED);}
 if(on)footer("ENTER","TURN OFF","ESC","BACK");else footer("ENTER","TURN ON","ESC","BACK");done();
}
static void drawSettings(){
 char a[8],b[12];snprintf(a,sizeof a,"%u",settings.bright);snprintf(b,sizeof b,"%u s",settings.idle);screen(0x900);header("SETTINGS","");
 choice(0,"Brightness",a,settingsRow==0);choice(1,"Screen off",b,settingsRow==1);choice(2,"New message",settings.beep?"BEEP":"SILENT",settingsRow==2);text(3,"Saved as you change",MUTED);footer("\1\2","CHANGE","ESC","BACK");done();
}
static void drawExit(){
 screen(0xA00);header("BACK TO PHOSPHOR","");
 if(other()){text(0,"The pager stops",IVORY);text(1,"listening. Messages and",IVORY);text(2,"drafts stay saved.",IVORY);footer("ENTER","RESTART","ESC","STAY");}
 else{text(0,"This unit holds one",IVORY);text(1,"program. Flash PHOSPHOR",IVORY);text(2,"by USB to go back.",IVORY);text(3,"Messages stay saved.",MUTED);footer("ESC","BACK");}
 done();
}
// H explains. Nothing can be done only from here.
struct Explain{const char* title;const char* const* rows;unsigned n;};
template<size_t N> constexpr bool rowsFit(const char* const (&r)[N]){for(size_t i=0;i<N;++i){size_t n=0;while(r[i][n])++n;if(n>NH::Type::COLS)return false;}return true;}
static constexpr const char* aboutInbox[]={"Unread comes first.","# is a shared channel:","anyone can read it, and","can use any name there.","DRAFT marks text you","have not sent. It stays","through restarts.",""};
static constexpr const char* aboutRadio[]={"BOSTON is MeshCore's","public channel. LAB is","our own test channel.","","The pager cannot send:","the public channel is","too narrow for the rule","we transmit under."};
static constexpr const char* aboutPhone[]={"The phone sees the same","messages and contacts.","If it tries to send or","tune, it gets an error.","Text you type here does","not show on the phone:","MeshCore has no way to","tell it.",""};
static constexpr const char* aboutAll[]={"This only listens. It","goes on listening while","the screen is black.","Any key wakes it.","Type in a talk to write","a draft. ENTER shows","it. ESC goes back.","Nothing is ever sent."};
static_assert(rowsFit(aboutInbox)&&rowsFit(aboutRadio)&&rowsFit(aboutPhone)&&rowsFit(aboutAll),"help text is wider than 23 columns");
static Explain explain(){switch(page){case Page::Inbox:return {"INBOX",aboutInbox,8};case Page::Radio:return {"RADIO",aboutRadio,8};case Page::Phone:return {"PHONE LINK",aboutPhone,9};default:return {"HOW THIS WORKS",aboutAll,8};}}
static void drawExplain(){const Explain e=explain();screen(0xF00+uint32_t(page));header(e.title,"");for(unsigned at=0;at<e.n;at+=ROWS)if(card())for(unsigned i=0;i<ROWS&&at+i<e.n;++i)text(i,e.rows[at+i]);footer("\3\4","MORE","ESC","CLOSE");done();}
static void draw(){
 if(explaining){drawExplain();return;}
 switch(page){case Page::Inbox:drawInbox();break;case Page::Talk:drawTalk();break;case Page::Review:drawReview();break;case Page::More:drawMore();break;case Page::Contacts:drawContacts(true);break;case Page::Repeaters:drawContacts(false);break;case Page::Repeater:drawRepeater();break;case Page::Radio:drawRadio();break;case Page::Phone:drawPhone();break;case Page::Settings:drawSettings();break;case Page::Exit:drawExit();break;}
}

// ---- keys ----
struct Press{int dx=0,dy=0;bool enter=false,esc=false,del=false,tab=false,fn=false;char typed[8]{};unsigned n=0;bool any()const{return dx||dy||enter||esc||del||tab||n;}};
static void go(Page p){if(page==p)return;page=p;dirty=true;}
static void openTalk(const uint8_t* conv,const char* name){memcpy(open_,conv,CONV);memcpy(chosen,conv,CONV);snprintf(openName,sizeof openName,"%s",name);scroll=0;go(Page::Talk);}
static void keepDrafts(){if(draftDirty){draftDirty=false;if(!messages.saveDrafts())toast("DRAFT NOT SAVED: STORAGE");}}
static int step(int v,int d,int n){return n>0?(v+d+n)%n:0;}
static void talkKeys(const Press& p){
 Draft* d=messages.draft(open_);const bool writing=d&&d->text[0];
 if(p.esc){keepDrafts();if(writing)toast("DRAFT KEPT");go(Page::Inbox);return;}
 if(p.enter){if(writing){keepDrafts();go(Page::Review);}else toast("TYPE A MESSAGE FIRST");return;}
 if(p.dy){const int before=scroll;scroll-=p.dy*2;if(scroll<0)scroll=0;dirty=true;Line l[4];const int most=history(0,l,0)-(writing?2:4);if(scroll>most)scroll=most>0?most:0;if(scroll==before)toast(p.dy<0?"NOTHING OLDER":"THIS IS THE NEWEST");return;}
 if(p.del){if(!writing){toast("NOTHING TO ERASE");return;}d->text[strlen(d->text)-1]=0;draftDirty=true;lastEdit=millis();dirty=true;return;}
 for(unsigned i=0;i<p.n;++i){
  if(!d&&!(d=messages.draft(open_,true))){toast("6 DRAFTS IS THE LIMIT");return;}
  const size_t len=strlen(d->text);if(len>=limit()){toast("THAT IS THE FULL LENGTH");return;}
  d->text[len]=p.typed[i];d->text[len+1]=0;scroll=0;draftDirty=true;lastEdit=millis();dirty=true;
 }
 if(!p.n)toast("TYPE, OR ESC GOES BACK");
}
static void key(const Press& p){
 if(explaining){if(p.dy)cardMove(p.dy);else explaining=false;dirty=true;return;}
 if(page==Page::Talk){talkKeys(p);return;} // every printable key is text here, H and punctuation included
 if(p.n==1&&(p.typed[0]=='h'||p.typed[0]=='H')){explaining=true;dirty=true;return;}
 switch(page){
  case Page::Inbox:{
   const unsigned sel=chosenRow();if(p.tab||p.dx>0){moreRow=0;go(Page::More);return;}if(p.dy&&talkCount>1){memcpy(chosen,talks[step(int(sel),p.dy,int(talkCount))].conv,CONV);dirty=true;return;}if(p.enter&&talkCount){openTalk(talks[sel].conv,talks[sel].name);return;}
   toast(p.dy?"ONLY ONE TALK YET":p.esc?"THIS IS HOME / TAB: MORE":"ENTER OPENS / TAB: MORE");return;}
  case Page::Review:
   if(p.enter){toast("DRAFT KEPT / NOT SENT");go(Page::Inbox);return;}if(p.esc||p.del){go(Page::Talk);return;}if(p.dy&&cardCount>1){cardMove(p.dy);return;}toast("ENTER KEEPS / ESC EDITS");return;
  case Page::More:
   if(p.esc||p.tab||p.dx<0||p.del){go(Page::Inbox);return;}if(p.dy){moreRow=unsigned(step(int(moreRow),p.dy,MCount));dirty=true;return;}
   if(p.enter||p.dx>0){listRow=0;switch(moreRow){case MContacts:go(Page::Contacts);break;case MRepeaters:go(Page::Repeaters);break;case MRadio:go(Page::Radio);break;case MPhone:go(Page::Phone);break;case MSettings:go(Page::Settings);break;case MHelp:explaining=true;dirty=true;break;default:go(Page::Exit);}return;}
   toast("ENTER OPENS / ESC BACK");return;
  case Page::Contacts:case Page::Repeaters:
   if(p.esc||p.del||p.dx<0){go(Page::More);return;}if(p.dy&&listed>1){listRow=unsigned(step(int(listRow),p.dy,int(listed)));dirty=true;return;}
   if((p.enter||p.dx>0)&&listed){ContactInfo c;if(!contact(order[listRow],c))return;if(page==Page::Repeaters){go(Page::Repeater);return;}uint8_t conv[CONV];char name[NAME];contactConv(c.id.pub_key,conv);plain(name,sizeof name,c.name);openTalk(conv,name);return;}
   toast(listed?"ENTER OPENS / ESC BACK":"NOTHING HERE YET");return;
  case Page::Repeater:if(p.esc||p.del||p.dx<0||p.enter)go(Page::Repeaters);else toast("ESC GOES BACK");return;
  case Page::Radio:
   if(p.esc||p.del){go(Page::More);return;}if(p.dy){cardMove(p.dy);return;}
   if(p.dx){radio_driver.select(unsigned(step(int(radio_driver.profile()),p.dx,PROFILE_COUNT)));settings.profile=uint8_t(radio_driver.profile());saveSettings();dirty=true;return;}
   if(p.enter){if(!radio_driver.ready){if(radio_driver.power()){radio_driver.select(settings.profile);radio_driver.begin();}else toast(radio_driver.fault);}else radio_driver.pause(!radio_driver.paused);dirty=true;return;}
   toast("ENTER PAUSES / ESC BACK");return;
  case Page::Phone:if(p.esc||p.del||p.dx<0){go(Page::More);return;}if(p.enter){phone(!(bluetoothUp&&gate.isEnabled()));saveSettings();return;}toast("ENTER SWITCHES / ESC BACK");return;
  case Page::Settings:{
   if(p.esc||p.del||p.enter){go(Page::More);return;}if(p.dy){settingsRow=unsigned(step(int(settingsRow),p.dy,3));dirty=true;return;}
   if(p.dx){static const uint16_t idle[]={15,30,60,120,300};if(settingsRow==0)settings.bright=uint8_t(std::min(10,std::max(1,settings.bright+p.dx)));else if(settingsRow==1){int at=0;for(int i=0;i<5;++i)if(idle[i]<=settings.idle)at=i;settings.idle=idle[std::min(4,std::max(0,at+p.dx))];}else{settings.beep^=1;if(settings.beep){lastBeep=0;beep();}}saveSettings();dirty=true;toastEnd();return;}
   toast("ARROWS CHANGE / ESC BACK");return;}
  case Page::Exit:if(p.esc||p.del){go(Page::More);return;}if(p.enter){toast(leave());return;}toast("ESC GOES BACK");return;
  default:return;
 }
}
// Only keys that just went down count, so rolling from one key to the next never types twice.
static void keyboard(uint32_t now){
 auto& k=M5Cardputer.Keyboard;static uint64_t before=0;uint64_t down=0;for(const auto& q:k.keyList())if(q.x>=0&&q.x<14&&q.y>=0&&q.y<4)down|=uint64_t(1)<<(q.y*14+q.x);
 uint64_t fresh=down&~before;before=down;static uint32_t repeatAt=0;const uint64_t delBit=uint64_t(1)<<13;
 if(fresh&delBit)repeatAt=now+500;else if((down&delBit)&&!asleep&&page==Page::Talk&&int32_t(now-repeatAt)>=0){repeatAt=now+70;fresh|=delBit;} // holding DEL keeps erasing
 if(!fresh)return;lastKey=now;if(asleep){asleep=false;invalidate();dirty=true;if(messages.unread())memset(chosen,0,CONV);return;} // with something new, the first row is selected
 // the key that wakes the screen does nothing else
 const auto& s=k.keysState();const bool typing=page==Page::Talk&&!explaining,writing=typing&&messages.draft(open_)&&messages.draft(open_)->text[0];Press p;p.fn=s.fn;
 for(const auto& q:k.keyList()){if(q.x<0||q.x>=14||q.y<0||q.y>=4||!(fresh>>(q.y*14+q.x)&1))continue;
  if(q.x==13&&q.y==0){p.del=true;continue;}if(q.x==13&&q.y==2){p.enter=true;continue;}if(q.x==0&&q.y==1){p.tab=true;continue;}
  if((q.y==2&&q.x<2)||(q.y==3&&q.x<3))continue; // Fn, Shift, Ctrl, Opt, Alt
  const auto v=k.getKeyValue(q);const char c=s.shift||k.capslocked()?v.value_second:v.value_first;if(c=='`'){p.esc=true;continue;}
  // Arrows are printed on , . ; / keys. In a talk they are text, except with Fn, or before anything is written for the two that scroll.
  const char a=v.value_first;const bool arrow=s.fn||(!s.shift&&!s.ctrl&&(!typing||(!writing&&(a==';'||a=='.'))));
  if(arrow&&(a==','||a=='.'||a==';'||a=='/')){if(a==',')p.dx=-1;else if(a=='/')p.dx=1;else p.dy=a==';'?-1:1;continue;}
  if(!s.fn&&!s.ctrl&&c>=32&&c<127&&p.n<sizeof p.typed)p.typed[p.n++]=c;
 }
 if(!p.any())return;toastEnd();key(p);dirty=true;
}

// ---- running ----
static void begin(){
 Preferences p;if(p.begin("nh-pager",false)){PagerSettings s;if(p.getBytesLength("settings")==sizeof s&&p.getBytes("settings",&s,sizeof s)==sizeof s&&s.valid())settings=s;uint16_t n=0;if(p.getBytesLength("boot")==sizeof n)p.getBytes("boot",&n,sizeof n);bootId=uint16_t(n+1);p.putBytes("boot",&bootId,sizeof bootId);p.end();}
 storageOK=SPIFFS.begin(false);if(!storageOK){screen(1);header("MESHCORE","");text(0,"PREPARING STORAGE",AMBER);text(1,"First start only.",IVORY);text(2,"About half a minute.",MUTED);done();storageOK=SPIFFS.begin(true);} // PHOSPHOR never uses this partition
 radio_driver.power();radio_driver.select(settings.profile);
 store.begin();the_mesh.begin();NodePrefs& np=*the_mesh.getNodePrefs();
 bool changed=false;auto want=[&](auto& field,auto value){if(field!=value){field=value;changed=true;}};
 // Nothing that would send by itself, even in a later version that can: no repeating, no extra acknowledgements, no position or telemetry.
 if(np.isRepeatEn()){np.setRepeatEn(false);changed=true;}want(np.multi_acks,uint8_t(0));want(np.advert_loc_policy,uint8_t(ADVERT_LOC_NONE));want(np.telemetry_mode_base,uint8_t(TELEM_MODE_DENY));want(np.telemetry_mode_loc,uint8_t(TELEM_MODE_DENY));want(np.telemetry_mode_env,uint8_t(TELEM_MODE_DENY));want(np.tx_power_dbm,int8_t(2));
 char fresh[12];snprintf(fresh,sizeof fresh,"%02X%02X%02X%02X",the_mesh.self_id.pub_key[0],the_mesh.self_id.pub_key[1],the_mesh.self_id.pub_key[2],the_mesh.self_id.pub_key[3]);
 if(!strcmp(np.node_name,fresh)){snprintf(np.node_name,sizeof np.node_name,"NH-%.6s",fresh);changed=true;} // the name PHOSPHOR gives this identity
 if(changed)the_mesh.savePrefs();bootClock=rtc_clock.getCurrentTime();if(storageOK)messages.begin(SPIFFS);
 the_mesh.setListener(&listener);the_mesh.startInterface(gate);if(settings.phone)phone(true);
 lastKey=millis();if(identityFrom==IdentityFrom::Unsaved)toast("NEW ID: PHOSPHOR'S IS NOT READABLE");else if(!storageOK)toast("NO STORAGE: NOTHING IS SAVED");
}
static void clockFromPhone(){ // the phone just gave us the time: everything stamped since power-on moves with it
 const uint32_t now=rtc_clock.getCurrentTime();if(now<gate.time||now-gate.time>5)return;const uint32_t then=bootClock+upSeconds;const int64_t moved=int64_t(now)-then;
 if(!rtc_clock.sure||moved>2||moved<-2){ContactInfo c;for(unsigned i=0;contact(i,c);++i)if(c.lastmod>=bootClock&&c.lastmod<=then+2)if(ContactInfo* real=the_mesh.lookupContactByPubKey(c.id.pub_key,PUB_KEY_SIZE))real->lastmod=uint32_t(int64_t(c.lastmod)+moved);bootClock=uint32_t(int64_t(bootClock)+moved);}
 rtc_clock.sure=true;messages.clockSet(bootId,now,upSeconds);dirty=true;
}
static void tick(){
 const uint32_t now=millis();static uint32_t second=now,slow=0;static bool linked=false;
 while(now-second>=1000){second+=1000;++upSeconds;if(page==Page::Radio||page==Page::Phone)dirty=true;}
 the_mesh.loop();gate.loop();rtc_clock.tick();
 if(gate.clockSet){gate.clockSet=false;clockFromPhone();}
 if(gate.news){gate.news=false;toast(gate.last==Verdict::Send?"PHONE TRIED TO SEND: REFUSED":gate.last==Verdict::Radio?"PHONE TRIED TO TUNE: REFUSED":"PHONE REQUEST REFUSED");}
 if(gate.isConnected()!=linked){linked=!linked;dirty=true;}
 if(messages.failed){messages.failed=false;toast("STORAGE FAILED: NOT SAVED");}
 if(!slow||now-slow>=30000){slow=now?now:1;const int mv=M5Cardputer.Power.getBatteryVoltage();board.millivolts=mv>0&&mv<65536?uint16_t(mv):0;dirty=true;}
 if(draftDirty&&now-lastEdit>=3000)keepDrafts();
 keyboard(now);
 if(!asleep&&now-lastKey>=uint32_t(settings.idle)*1000){keepDrafts();asleep=true;toastOn=false;invalidate();M5Cardputer.Display.setBrightness(0);M5Cardputer.Display.fillScreen(BG);}
 toastTick(now);
 static bool confirmed=false;if(!confirmed&&upSeconds>=15){confirmed=true;esp_ota_mark_app_valid_cancel_rollback();} // running well: a crash before this returns to the other program
 while(Serial.available())if(Serial.read()=='?')Serial.printf("PAGER rx-only channel=%s heard=%lu damaged=%lu dropped=%lu unread=%u phone=%s refused=%lu heap=%lu up=%lu\n",PROFILES[radio_driver.profile()].name,(unsigned long)radio_driver.received,(unsigned long)radio_driver.damaged,(unsigned long)radio_driver.refused,messages.unread(),phoneWord(),(unsigned long)gate.refused,(unsigned long)ESP.getFreeHeap(),(unsigned long)upSeconds);
 if(dirty&&!asleep){dirty=false;draw();if(drawAgain){drawAgain=false;dirty=true;}}
}
}
void setup(){
 Serial.begin(115200);auto cfg=M5.config();cfg.internal_mic=false;cfg.internal_imu=false;M5Cardputer.begin(cfg,true);auto& d=M5Cardputer.Display;d.setRotation(1);if(d.width()!=240||d.height()!=135)d.setRotation(0);
 M5Cardputer.Speaker.setVolume(90);d.fillScreen(Console::BG);Pager::begin();
}
void loop(){M5Cardputer.update();Pager::tick();delay(Pager::asleep?12:3);}
