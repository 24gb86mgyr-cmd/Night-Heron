#pragma once
#include <Arduino.h>
#include <cstring>
// Unit Gateway H2 Grove: yellow H2 RX -> G2 TX, white H2 TX -> G1 RX.
// Only native text CLI firmware; binary RCP/NCP is not compatible.
namespace H2Console {
enum class Profile:uint8_t { Off,Thread,Zigbee };
static Profile profile=Profile::Off;
static char text[1025]{};
static size_t used=0;
static bool busy=false,clipped=false;
static uint32_t started=0,lastByte=0;
static const char* state="NOT ARMED";
inline bool armed(){return profile!=Profile::Off;}
inline const char* profileName(){return profile==Profile::Thread?"THREAD CLI":profile==Profile::Zigbee?"ZIGBEE CLI":"OFF";}
inline const char* status(){return state;}
inline void release(){if(armed())Serial2.end();profile=Profile::Off;busy=false;state="RELEASED / STALE";dirty=true;}
inline void arm(bool thread,uint32_t now){if(armed())return;Serial2.setRxBufferSize(1024);Serial2.begin(115200,SERIAL_8N1,1,2);profile=thread?Profile::Thread:Profile::Zigbee;busy=clipped=false;used=0;text[0]=0;started=lastByte=now;state="ARMED / NOT VERIFIED";dirty=true;}
inline bool query(const char* verb,uint32_t now){
 if(!armed()||busy)return false;
 const char* cmd=nullptr;
 if(!strcmp(verb,"STATE"))cmd=profile==Profile::Thread?"state":"address";
 else if(!strcmp(verb,"CHANNEL"))cmd="channel";
 else if(!strcmp(verb,"ADDRESS"))cmd=profile==Profile::Thread?"ipaddr":"address -x";
 else if(!strcmp(verb,"NEIGHBORS")&&profile==Profile::Thread)cmd="neighbor table";
 if(!cmd)return false;
 for(unsigned i=0;i<1024&&Serial2.available();++i)Serial2.read();
 used=0;text[0]=0;clipped=false;busy=true;started=lastByte=now;state="WAITING / RAW CAPTURE";
 Serial2.print(cmd);Serial2.print("\r\n");dirty=true;return true;
}
inline void tick(uint32_t now){
 if(!armed())return;
 for(unsigned i=0;i<128&&Serial2.available();++i){int c=Serial2.read();if(!busy)continue;lastByte=now;if(c=='\r')continue;if(c=='\n'||(c>=32&&c<=126)){if(used<sizeof text-1){text[used++]=char(c);text[used]=0;}else clipped=true;}}
 if(busy&&((used&&uint32_t(now-lastByte)>=400)||uint32_t(now-started)>=3500)){
  busy=false;state=!used?"NO RESPONSE / CHECK PROFILE":clipped?"TRUNCATED / UNVERIFIED":"RAW REPLY / UNVERIFIED";dirty=true;
 }
}
}
