#pragma once
#include <cstddef>
#include <cstdint>
#include "SPI.h"
#define RADIOLIB_ERR_NONE 0
struct Module {Module(int,int,int,int,SPIClass&,SPISettings){}};
struct SX1262 {
 explicit SX1262(Module*){}
 int beginCode=0,rxCode=0,readCode=0,standbyCode=0;int starts=0,stops=0;std::size_t length=3;float signal=-105;
 unsigned beginPreamble=0,beginSync=0;int begin(float,float,unsigned,unsigned,unsigned sync,int,unsigned preamble,float,bool){beginPreamble=preamble;beginSync=sync;return beginCode;}
 int setDio2AsRfSwitch(bool){return 0;}
 int standby(){++stops;return standbyCode;}
 void setPacketReceivedAction(void(*)()){} void setPacketSentAction(void(*)()){}
 int startReceive(){++starts;return rxCode;}
 int startTransmit(uint8_t*,std::size_t){return 0;}int finishTransmit(){return 0;}
 std::size_t getPacketLength(){return length;}
 int readData(uint8_t* b,std::size_t n){if(!readCode)for(std::size_t i=0;i<n;++i)b[i]=uint8_t(i+1);return readCode;}
 float getRSSI(bool packet=true){return packet?-70:signal;}float getSNR(){return 6;}
};
