#pragma once
#include "SPI.h"
#include <cstdint>
#include <cstddef>
#define RADIOLIB_ERR_NONE 0
struct Module{Module(int,int,int,int,SPIClass&,SPISettings){}};
struct SX1262{explicit SX1262(Module*){}int begin(float,float,unsigned,unsigned,unsigned,int,unsigned,float,bool){return 0;}int setDio2AsRfSwitch(bool){return 0;}int standby(){return 0;}void setPacketReceivedAction(void(*)()){}void setPacketSentAction(void(*)()){}int startReceive(){return 0;}int startTransmit(uint8_t*,size_t){return 0;}int finishTransmit(){return 0;}size_t getPacketLength(){return 0;}int readData(uint8_t*,size_t){return 0;}float getRSSI(bool=true){return -93;}float getSNR(){return 7.5;}uint32_t getTimeOnAir(size_t){return 1000;}};
