#pragma once
// Pinned upstream MeshCore MIT core. Shared existing SX1262, not a second SPI owner.
#include <Mesh.h>
#include <helpers/BaseChatMesh.h>
#include <helpers/SimpleMeshTables.h>
#include <helpers/ArduinoHelpers.h>
#include <esp_random.h>
#include <Preferences.h>
#include <time.h>
#include <new>
#include "MeshSessionPolicy.h"
namespace NHMesh {
static NH::MeshSessionPolicy policy;
static const char* notice="ENTER TO START RX";
static bool lab=false,identityReady=false,compose=false,dm=false,ackPending=false;
// 21 Dec usability patch: a help/side screen (H toggles it, any page) explaining RX, profiles,
// contacts, inbox and chat to an operator who hasn't used MeshCore before. Read-only -- it changes
// no radio or TX state, so the existing guards (policy.arm/canSend/lab-profile TX lock) are untouched.
static bool help=false;
static unsigned page=0,selected=0,inboxIndex=0,draftLen=0,first=0,count=0;
static uint32_t rxCount=0,txCount=0,failCount=0,blocked=0,ackHash=0,epoch=0,epochAt=0;
static float rssi=0,snr=0;
static char draft[121]{},nodeName[24]="NH-PHOSPHOR";
static uint8_t ackPeer[PUB_KEY_SIZE]{};
static mesh::LocalIdentity identity;
struct Msg{char from[32],text[161];};
static Msg inbox[8]{};
static void safeText(char* dst,size_t cap,const char* src){size_t i=0;while(*src&&i+1<cap){unsigned char c=*src++;dst[i++]=c>=32&&c<=126?char(c):'?';}dst[i]=0;}
static void add(const char* from,const char* text){unsigned i=(first+count)%8;if(count==8){i=first;first=(first+1)%8;}else ++count;safeText(inbox[i].from,sizeof inbox[i].from,from);safeText(inbox[i].text,sizeof inbox[i].text,text);inboxIndex=count-1;dirty=true;}
static const Msg* message(){return count?&inbox[(first+inboxIndex)%8]:nullptr;}
class Clock:public mesh::RTCClock{public:
 uint32_t getCurrentTime()override{if(epoch)return epoch+uint32_t(millis()-epochAt)/1000;time_t t=time(nullptr);return t>=1704067200&&t<=2147483647?uint32_t(t):0;}
 void setCurrentTime(uint32_t t)override{if(t>=1704067200&&t<=2147483647){epoch=t;epochAt=millis();}}
};
static Clock clockSource;static ArduinoMillis ms;
class Rng:public mesh::RNG{public:void random(uint8_t* d,size_t n)override{esp_fill_random(d,n);}};
static Rng rng;
static bool clockOK(){return clockSource.getCurrentTime()>=1704067200;}
static bool prepareIdentity(bool entropy){
 if(identityReady)return true;
 Preferences p;if(!p.begin("nh-mesh",false)){notice="IDENTITY NVS ERROR";return false;}
 uint8_t key[PRV_KEY_SIZE]{};
 size_t size=p.getBytesLength("identity");
 if(size){if(size!=sizeof key||p.getBytes("identity",key,sizeof key)!=sizeof key||!mesh::LocalIdentity::validatePrivateKey(key)){memset(key,0,sizeof key);p.end();notice="IDENTITY INVALID / KEEP NVS";return false;}identity.readFrom(key,sizeof key);}
 else{if(!entropy){p.end();notice="CONNECT WIFI FIRST FOR ID";return false;}
  bool ok=false;for(unsigned i=0;i<32;i++){identity=mesh::LocalIdentity(&rng);if(identity.pub_key[0]!=0&&identity.pub_key[0]!=255){ok=true;break;}}
  if(!ok||identity.writeTo(key,sizeof key)!=sizeof key||p.putBytes("identity",key,sizeof key)!=sizeof key){memset(key,0,sizeof key);p.end();notice="IDENTITY SAVE FAILED";return false;}
 }
 memset(key,0,sizeof key);p.end();identityReady=true;snprintf(nodeName,sizeof nodeName,"NH-%02X%02X%02X",identity.pub_key[0],identity.pub_key[1],identity.pub_key[2]);return true;
}
// Fixed resettable packet pool. No dynamic packet allocation.
class Pool:public mesh::PacketManager{
 static constexpr int N=16;
 mesh::Packet packets[N];uint8_t state[N]{},pri[N]{};uint32_t due[N]{};
 int idx(mesh::Packet* p){for(int i=0;i<N;i++)if(p==&packets[i])return i;return -1;}
 int pick(uint8_t s,uint32_t now){int b=-1;for(int i=0;i<N;i++)if(state[i]==s&&int32_t(now-due[i])>=0&&(b<0||pri[i]<pri[b]))b=i;return b;}
 mesh::Packet* take(int i){if(i<0)return nullptr;state[i]=1;return &packets[i];}
 void queue(mesh::Packet* p,uint8_t s,uint8_t pr,uint32_t d){int i=idx(p);if(i>=0&&state[i]==1){state[i]=s;pri[i]=pr;due[i]=d;}}
 public:void reset(){memset(state,0,sizeof state);}
 mesh::Packet* allocNew()override{for(int i=0;i<N;i++)if(!state[i]){packets[i]=mesh::Packet();return take(i);}return nullptr;}
 void free(mesh::Packet* p)override{int i=idx(p);if(i>=0)state[i]=0;}
 void queueOutbound(mesh::Packet* p,uint8_t pr,uint32_t d)override{queue(p,2,pr,d);}
 mesh::Packet* getNextOutbound(uint32_t n)override{return take(pick(2,n));}
 int getOutboundCount(uint32_t n)const override{int k=0;for(int i=0;i<N;i++)if(state[i]==2&&(n==0xffffffffu||int32_t(n-due[i])>=0))++k;return k;}
 int getOutboundTotal()const override{return getOutboundCount(0xffffffffu);}
 int getFreeCount()const override{int k=0;for(auto s:state)if(!s)++k;return k;}
 mesh::Packet* getOutboundByIdx(int k)override{if(k<0)return nullptr;for(int i=0;i<N;i++)if(state[i]==2&&k--==0)return &packets[i];return nullptr;}
 mesh::Packet* removeOutboundByIdx(int k)override{return take(idx(getOutboundByIdx(k)));}
 void queueInbound(mesh::Packet* p,uint32_t d)override{queue(p,3,0,d);}
 mesh::Packet* getNextInbound(uint32_t n)override{return take(pick(3,n));}
};
static Pool pool;static SimpleMeshTables tables;
class Cap:public mesh::Radio{
 bool rx=false,tx=false;float lr=0,ls=0;
 bool startRx(){BenchRadio::irq=false;BenchRadio::radio.setPacketReceivedAction(BenchRadio::onPacket);rx=BenchRadio::radio.startReceive()==RADIOLIB_ERR_NONE;if(!rx)notice="RX START ERROR";return rx;}
 public:void begin()override{rx=tx=false;startRx();}
 void reset(){rx=tx=false;BenchRadio::irq=false;}
 bool sending()const{return tx;}
 int recvRaw(uint8_t* b,int cap)override{if(tx)return 0;if(!rx){startRx();return 0;}if(!BenchRadio::irq)return 0;BenchRadio::irq=false;size_t n=BenchRadio::radio.getPacketLength();int got=0;
 if(n&&n<=size_t(cap)&&BenchRadio::radio.readData(b,n)==RADIOLIB_ERR_NONE){lr=rssi=BenchRadio::radio.getRSSI();ls=snr=BenchRadio::radio.getSNR();++rxCount;got=int(n);}rx=false;startRx();dirty=true;return got;}
 uint32_t getEstAirtimeFor(int n)override{return n>0&&n<=255?(BenchRadio::radio.getTimeOnAir(n)+999)/1000:0;}
 float packetScore(float s,int n)override{float v=(s+7.5f)/10.f;if(v<0)v=0;if(v>1)v=1;return v*(1.f-n/256.f);}
 bool startSendRaw(const uint8_t* b,int n)override{
 if(!policy.allowed(millis())||n<=0||n>255||BenchRadio::irq||!policy.reserve(millis(),getEstAirtimeFor(n))){++blocked;notice="TX BLOCKED / GUARD";return false;}
 rx=false;BenchRadio::irq=false;if(BenchRadio::radio.standby()!=RADIOLIB_ERR_NONE){notice="STANDBY ERROR";return false;}
 BenchRadio::radio.setPacketSentAction(BenchRadio::onPacket);tx=BenchRadio::radio.startTransmit(const_cast<uint8_t*>(b),n)==RADIOLIB_ERR_NONE;if(!tx)startRx();return tx;}
 bool isSendComplete()override{return tx&&BenchRadio::irq;}
 void onSendFinished()override{if(tx)BenchRadio::radio.finishTransmit();tx=false;startRx();}
 bool isInRecvMode()const override{return rx;}
 bool isReceiving()override{return rx&&BenchRadio::irq;}
 float getLastRSSI()const override{return lr;}
 float getLastSNR()const override{return ls;}
};
static Cap cap;
class Chat:public BaseChatMesh{
 mesh::GroupChannel channel{};
 public:Chat():BaseChatMesh(cap,ms,rng,clockSource,pool,tables){self_id=identity;
 const uint8_t psk[]={0x8b,0x33,0x87,0xe9,0xc5,0xcd,0xea,0x6a,0xc9,0xe5,0xed,0xba,0xa1,0x15,0xcd,0x72};
 memcpy(channel.secret,psk,sizeof psk);mesh::Utils::sha256(channel.hash,sizeof channel.hash,channel.secret,sizeof psk);}
 bool publicSend(const char* s){return sendGroupMessage(clockSource.getCurrentTimeUnique(),channel,nodeName,s,strlen(s));}
 bool directSend(ContactInfo& c,const char* s){uint32_t wait=0;if(sendMessage(c,clockSource.getCurrentTimeUnique(),0,s,ackHash,wait)==MSG_SEND_FAILED)return false;memcpy(ackPeer,c.id.pub_key,sizeof ackPeer);ackPending=true;return true;}
 bool advert(){auto* p=createSelfAdvert(nodeName);if(!p)return false;sendZeroHop(p);return true;}
 protected:
 bool allowPacketForward(const mesh::Packet*)override{return false;}
 bool shouldAutoAddContactType(uint8_t t)const override{return t==ADV_TYPE_CHAT;}
 int searchChannelsByHash(const uint8_t* h,mesh::GroupChannel* dst,int max)override{if(max>0&&h[0]==channel.hash[0]){dst[0]=channel;return 1;}return 0;}
 void onDiscoveredContact(ContactInfo&,bool,uint8_t,const uint8_t*)override{dirty=true;}
 void onContactPathUpdated(const ContactInfo&)override{dirty=true;}
 ContactInfo* processAck(const uint8_t* d)override{if(ackPending&&!memcmp(d,&ackHash,4)){ackPending=false;notice="DM ACK RECEIVED";dirty=true;return lookupContactByPubKey(ackPeer,PUB_KEY_SIZE);}return nullptr;}
 void onMessageRecv(const ContactInfo& c,mesh::Packet*,uint32_t,const char* s)override{add(c.name,s);}
 void onCommandDataRecv(const ContactInfo&,mesh::Packet*,uint32_t,const char*)override{}
 void onCLICommandRecv(const ContactInfo&,mesh::Packet*,uint32_t,const char*,char* reply)override{reply[0]=0;}
 void onSignedMessageRecv(const ContactInfo& c,mesh::Packet*,uint32_t,const uint8_t*,const char* s)override{add(c.name,s);}
 void onChannelMessageRecv(const mesh::GroupChannel&,mesh::Packet*,uint32_t,const char* s)override{add("PUBLIC / UNVERIFIED",s);}
 uint8_t onContactRequest(const ContactInfo&,uint32_t,const uint8_t*,uint8_t,uint8_t*)override{return 0;}
 void onContactResponse(const ContactInfo&,const uint8_t*,uint8_t)override{}
 uint32_t calcFloodTimeoutMillisFor(uint32_t a)const override{return 500+16*a;}
 uint32_t calcDirectTimeoutMillisFor(uint32_t a,uint8_t p)const override{return 500+(6*a+250)*((p&63)+1);}
 void onSendTimeout()override{if(ackPending){ackPending=false;notice="DM ACK TIMEOUT";dirty=true;}}
 float getAirtimeBudgetFactor()const override{return 99.f;}
 int calcRxDelay(float,uint32_t)const override{return 0;}
 void logTx(mesh::Packet*,int)override{++txCount;if(!ackPending)notice="RF SENT / NO DELIVERY CLAIM";dirty=true;}
 void logTxFail(mesh::Packet*,int)override{++failCount;dirty=true;}
};
alignas(Chat) static unsigned char storage[sizeof(Chat)];
static Chat* chat=nullptr;
static unsigned contacts(){return chat?unsigned(chat->getNumContacts()):0;}
static bool selectedContact(ContactInfo& c){return chat&&selected<contacts()&&chat->getContactByIdx(MAX_ANON_CONTACTS+selected,c)&&!c.isEmptySlot();}
static bool active(){return chat!=nullptr;}
static void stop(){policy.stop();if(chat){chat->~Chat();chat=nullptr;}pool.reset();cap.reset();ackPending=compose=false;BenchRadio::stop();BenchRadio::ready=false;notice=BenchRadio::fault?"RADIO STOP FAULT / REBOOT":"SESSION STOPPED";dirty=true;}
static void start(){
 if(active()||!identityReady||BenchRadio::fault)return;
 if(!BenchRadio::ready)BenchRadio::init();if(!BenchRadio::ready){notice="CAP INIT FAILED";return;}
 if(!BenchRadio::rfOn()){stop();notice="CAP SWITCH ERROR";return;}
 BenchRadio::code=BenchRadio::radio.begin(lab?915.f:910.525f,lab?500.f:62.5f,7,5,0x2B,2,32,3.f,true);
 if(BenchRadio::code!=RADIOLIB_ERR_NONE||BenchRadio::radio.setDio2AsRfSwitch(true)!=RADIOLIB_ERR_NONE){BenchRadio::fault=true;stop();notice="MESH INIT ERROR";return;}
 pool.reset();tables=SimpleMeshTables();rxCount=txCount=failCount=blocked=0;selected=0;ackPending=false;
 policy.begin(lab,millis());chat=new(storage) Chat();chat->begin();if(!cap.isInRecvMode()){stop();notice="MESH RX ERROR";return;}notice=lab?"LAB RX / TX LOCKED":"BOSTON RX ONLY";dirty=true;
}
static void tick(uint32_t now,bool power){if(active()){if(!power||!policy.live(now)){stop();return;}chat->loop();}}
static bool canSend(){return active()&&policy.allowed(millis())&&clockOK()&&!ackPending&&!cap.sending()&&pool.getOutboundTotal()==0;}
static void sendDraft(){if(!canSend()||!draftLen){notice="TX LOCKED / EMPTY";return;}bool ok=false;if(dm){ContactInfo c;if(selectedContact(c))ok=chat->directSend(c,draft);}else ok=chat->publicSend(draft);if(ok){add(dm?"OUT / DM QUEUED":"OUT / PUBLIC QUEUED",draft);draftLen=0;draft[0]=0;compose=false;notice=dm?"DM QUEUED / WAIT ACK":"PUBLIC QUEUED";}else notice="QUEUE REJECTED";}
}
