#pragma once
// PHOSPHOR's simulated board (R03.0/tests/screens/board), with what MeshCore's engine also needs.
#define Serial SerialBase
#define Serial1 SerialBase1
#define Serial2 SerialBase2
#define ESP ESPBase
#include_next <Arduino.h>
#undef Serial
#undef Serial1
#undef Serial2
#undef ESP
#include "Stream.h"
struct SimSerial:Stream{std::string in,out;void begin(int){}int available()override{return int(in.size());}int read()override{if(in.empty())return -1;const char c=in[0];in.erase(0,1);return uint8_t(c);}size_t write(const uint8_t* b,size_t n)override{out.append(reinterpret_cast<const char*>(b),n);return n;}using Print::write;
 explicit operator bool()const{return true;}};
extern SimSerial Serial;
struct SimESP:FakeESP{unsigned restarts=0;void restart(){++restarts;}};
extern SimESP ESP;
inline void randomSeed(unsigned long){}
inline long random(long a,long b){static uint32_t s=77;s=s*1664525u+1013904223u;return a+long((s>>8)%uint32_t(b-a));}
inline long random(long b){return random(0,b);}
template<class T,class L,class H>inline T constrain(T v,L lo,H hi){return v<T(lo)?T(lo):v>T(hi)?T(hi):v;}
using std::max;using std::min;
#define F(x) x
#define pgm_read_byte(p) (*(const uint8_t*)(p))
inline char* ltoa(long v,char* b,int){sprintf(b,"%ld",v);return b;}
inline char* itoa(int v,char* b,int){sprintf(b,"%d",v);return b;}
inline char* utoa(unsigned v,char* b,int){sprintf(b,"%u",v);return b;}
inline char* ultoa(unsigned long v,char* b,int){sprintf(b,"%lu",v);return b;}
inline char* dtostrf(double v,int w,int p,char* b){sprintf(b,"%*.*f",w,p,v);return b;}
