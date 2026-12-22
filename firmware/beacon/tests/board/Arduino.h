#pragma once
// Just enough Arduino to run BEACON's setup() and loop() on a computer.
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>
#define IRAM_ATTR
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT_PULLUP 2
inline uint32_t simNow=0;inline bool simDown=false;
inline uint32_t millis(){return simNow;}inline void delay(uint32_t n){simNow+=n;}
inline void pinMode(int,int){}inline void digitalWrite(int,int){}inline int digitalRead(int){return simDown?LOW:HIGH;}
struct FakeSerial{std::string in,out;void begin(int){}int available(){return int(in.size());}int read(){const char c=in[0];in.erase(0,1);return c;}
 void println(const char* s){out+=s;out+='\n';}void printf(const char* f,...){char b[400];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);out+=b;}};
inline FakeSerial Serial;
