#pragma once
#include <cstdint>
struct CayenneLPP{uint8_t b[8]{};explicit CayenneLPP(uint8_t){}void reset(){}uint8_t getSize(){return 0;}uint8_t* getBuffer(){return b;}uint8_t addVoltage(uint8_t,float){return 0;}uint8_t addTemperature(uint8_t,float){return 0;}uint8_t addGPS(uint8_t,float,float,float){return 0;}};
