#pragma once
// Stand-in for src/MeshCoreInstrument.h: the same names, no radio library. Contacts are invented.
#include "MeshSessionPolicy.h"
constexpr int PUB_KEY_SIZE=32;
struct SimId{uint8_t pub_key[32]{};};struct ContactInfo{SimId id;char name[32]{};bool isEmptySlot(){return false;}};
namespace NHMesh{
static NH::MeshSessionPolicy policy;static const char* notice="ENTER TO START RX";
static bool lab=false,identityReady=true,compose=false,dm=false,ackPending=false,simActive=false;
static unsigned page=0,selected=0,inboxIndex=0,draftLen=0,first=0,count=0,simContacts=0;
static uint32_t rxCount=0,txCount=0,failCount=0,blocked=0,ackHash=0,epoch=0,epochAt=0;static float rssi=0,snr=0;
static char draft[121]{},nodeName[24]="NH-PHOSPHOR";
struct Msg{char from[32],text[161];};static Msg inbox[8]{};
static void safeText(char* d,size_t c,const char* s){snprintf(d,c,"%s",s);}
static void add(const char* f,const char* t){unsigned i=(first+count)%8;if(count<8)++count;safeText(inbox[i].from,32,f);safeText(inbox[i].text,161,t);inboxIndex=count-1;}
static const Msg* message(){return count?&inbox[(first+inboxIndex)%8]:nullptr;}
struct SimClock{uint32_t getCurrentTime(){return epoch;}void setCurrentTime(uint32_t t){epoch=t;}};static SimClock clockSource;
static bool clockOK(){return epoch>=1704067200;}static bool prepareIdentity(bool){return true;}
struct SimChat{bool advert(){return true;}};static SimChat chatObj;static SimChat* chat=&chatObj;
static unsigned contacts(){return simContacts;}
static bool selectedContact(ContactInfo& c){if(!simContacts)return false;snprintf(c.name,32,"HARBOR-RELAY-%02u",selected+1);c.id.pub_key[0]=0xA1;c.id.pub_key[1]=0xB2;c.id.pub_key[2]=0xC3;c.id.pub_key[3]=0xD4;return true;}
static bool contactAt(unsigned i,ContactInfo& c){static const char* n[]={"HARBOR-RELAY-01","Field unit two","PIER-7","NH-A1B2C3","Lookout Hill repeater"};if(i>=simContacts)return false;snprintf(c.name,32,"%s",n[i%5]);c.id.pub_key[0]=uint8_t(0xA1+i);c.id.pub_key[1]=0xB2;return true;}
static bool active(){return simActive;}static void stop(){simActive=false;}static void start(){simActive=true;}static void tick(uint32_t,bool){}static bool canSend(){return false;}static void sendDraft(){notice="TX LOCKED / EMPTY";}
}
