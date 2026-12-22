#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#define RADIOLIB_ERR_NONE 0
struct Module{Module(int cs,int irq,int rst,int busy):pins{cs,irq,rst,busy}{}int pins[4];};
struct SimAir{float mhz=0,bw=0,tcxo=0;unsigned sf=0,cr=0,sync=0,preamble=0;int power=99,pins[4]{},beginCode=0,readCode=0,starts=0;bool ldo=true,receiving=false;std::string incoming;std::vector<std::string> sent;std::vector<uint32_t> at;void(*irq)()=nullptr;};
inline SimAir air;extern uint32_t simNow;
struct SX1262{
 SX1262(Module* m){memcpy(air.pins,m->pins,sizeof air.pins);delete m;}
 int16_t begin(float f,float b,unsigned s,unsigned c,unsigned y,int p,unsigned pre,float t,bool l){air.mhz=f;air.bw=b;air.sf=s;air.cr=c;air.sync=y;air.power=p;air.preamble=pre;air.tcxo=t;air.ldo=l;return int16_t(air.beginCode);}
 void setDio1Action(void(*f)()){air.irq=f;}int16_t startReceive(){air.receiving=true;++air.starts;return 0;}int16_t standby(){air.receiving=false;return 0;}
 int16_t startTransmit(const uint8_t* d,size_t n){air.receiving=false;air.sent.emplace_back(reinterpret_cast<const char*>(d),n);air.at.push_back(simNow);return 0;}int16_t finishTransmit(){return 0;}
 size_t getPacketLength(){return air.incoming.size();}int16_t readData(uint8_t* d,size_t n){memcpy(d,air.incoming.data(),n);return int16_t(air.readCode);}float getRSSI(){return -42;}float getSNR(){return 9.5f;}
};
