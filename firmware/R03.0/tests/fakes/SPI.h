#pragma once
#define HSPI 1
#define MSBFIRST 1
#define SPI_MODE0 0
struct SPISettings {SPISettings(int,int,int){}};
struct SPIClass {explicit SPIClass(int){} void begin(int,int,int,int){}};
