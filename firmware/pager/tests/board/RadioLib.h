#pragma once
// The air and one SX1262. A packet arrives only if the chip listens on its channel with its sync word.
#include <SPI.h>
#include <cstdint>
#include <cstring>
#include <deque>
#include <string>
#define RADIOLIB_ERR_NONE 0
#define RADIOLIB_SX126X_SYNC_WORD_PRIVATE 0x12
struct Packet_{std::string bytes;float rssi,snr;};
struct SimAir{
 float mhz=0,khz=0,tcxo=0;unsigned sf=0,cr=0,sync=0,preamble=0;int power=99;bool ldo=false,listening=false,dio2=false;int beginCode=0,readCode=0;
 void(*action)()=nullptr;std::string held;float rssi=0,snr=0;unsigned transmitted=0,missed=0;
 bool hear(const std::string& b,float m,float k,unsigned word=0x12,float r=-93,float s=7.5){if(!listening||m!=mhz||k!=khz||word!=sync){++missed;return false;}held=b;rssi=r;snr=s;if(action)action();return true;}
};
extern SimAir air;
struct Module{Module(int,int,int,int,SPIClass&,SPISettings){}};
struct SX1262{
 explicit SX1262(Module*){}
 int begin(float m,float k,unsigned sf,unsigned cr,unsigned sync,int power,unsigned preamble,float tcxo,bool ldo){air.mhz=m;air.khz=k;air.sf=sf;air.cr=cr;air.sync=sync;air.power=power;air.preamble=preamble;air.tcxo=tcxo;air.ldo=ldo;air.listening=false;return air.beginCode;}
 int setDio2AsRfSwitch(bool v){air.dio2=v;return 0;}int standby(){air.listening=false;return 0;}int startReceive(){air.listening=true;return 0;}
 int setFrequency(float v){air.mhz=v;return 0;}int setBandwidth(float v){air.khz=v;return 0;}int setSpreadingFactor(unsigned v){air.sf=v;return 0;}int setCodingRate(unsigned v){air.cr=v;return 0;}int setRxBoostedGainMode(bool){air.listening=false;return 0;}
 void setPacketReceivedAction(void(*f)()){air.action=f;}size_t getPacketLength(){return air.held.size();}
 int readData(uint8_t* b,size_t n){memcpy(b,air.held.data(),n<air.held.size()?n:air.held.size());return air.readCode;}
 float getRSSI(bool=true){return air.rssi?air.rssi:-117;}float getSNR(){return air.snr;}uint32_t getTimeOnAir(size_t n){return uint32_t(n)*2000;}uint8_t randomByte(){static uint8_t r=91;return r=uint8_t(r*73+41);}
 int startTransmit(uint8_t*,size_t){++air.transmitted;return 0;}int transmit(uint8_t*,size_t){++air.transmitted;return 0;}
};
