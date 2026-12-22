#pragma once
#include "SPI.h"
#include <Arduino.h>
#define FILE_WRITE "w"
#define FILE_READ "r"
#define CARD_NONE 0
struct File{explicit operator bool()const{return false;}size_t write(const uint8_t*,size_t n){return n;}size_t print(const char*){return 0;}void flush(){}void close(){}size_t size(){return 0;}size_t read(uint8_t*,size_t){return 0;}int read(){return -1;}int available(){return 0;}bool isDirectory(){return false;}File openNextFile(){return {};}const char* name(){return "";}};
struct FakeSD{bool begin(int,SPIClass&,int){return false;}void end(){}bool exists(const char*){return false;}bool mkdir(const char*){return false;}bool remove(const char*){return true;}bool rename(const char*,const char*){return true;}File open(const char*,const char* =""){return {};}int cardType(){return 0;}uint64_t cardSize(){return 0;}uint64_t totalBytes(){return 0;}uint64_t usedBytes(){return 0;}};
inline FakeSD SD;
