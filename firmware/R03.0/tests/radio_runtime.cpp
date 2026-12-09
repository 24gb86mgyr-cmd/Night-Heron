#include <cstdint>
#include <cassert>
#include <cstdio>
#include <cstring>
#define IRAM_ATTR
#define OUTPUT 1
#define HIGH 1
#define SERIAL_8N1 0
static bool dirty=false;static uint32_t clockMs=100;
uint32_t millis(){return clockMs;}void pinMode(int,int){}void digitalWrite(int,int){}
struct FakeSerial {void end(){}void setRxBufferSize(int){}void begin(int,int,int,int){}int available(){return 0;}int read(){return -1;}};static FakeSerial Serial1;
#include "../src/BenchRadio.h"
int main(){using namespace BenchRadio;
 receive();assert(ready&&listening&&switchEnabled&&radio.starts==1);
 clockMs+=1000;tick(clockMs);assert(signalSamples==1&&liveRssi==-105&&packets==0);
 onPacket();tick(clockMs);assert(packets==1&&lastBytes==3&&radio.starts==2&&rssi==-70);
 radio.readCode=-7;onPacket();tick(clockMs);assert(rxErrors==1&&lastRxError==-7&&listening);
 clockMs=startAt+NH::RADIO_RX_MS;tick(clockMs);assert(!listening&&!switchEnabled&&!strcmp(status,"RX COMPLETE / 120s"));assert(rxElapsed==NH::RADIO_RX_MS);
 radio.readCode=0;receive();assert(listening&&!packets&&!signalSamples);radio.rxCode=-9;onPacket();tick(clockMs);assert(!listening&&!switchEnabled&&code==-9&&!strcmp(status,"ERR RX RESTART"));
 radio.rxCode=0;receive();assert(listening);stop();assert(!listening&&!switchEnabled);
 assert(profile.parse("906875 250 11 5 2B"));ready=false;receive();assert(listening&&radio.beginPreamble==16&&radio.beginSync==0x2B);stop();
 BenchGps::start();assert(BenchGps::active);clockMs+=NH::GPS_ACQUIRE_MS;BenchGps::tick(clockMs);assert(!BenchGps::active&&!strcmp(BenchGps::status,"GNSS TIMEOUT"));
 puts("PASS mocked SX1262 start, signal without packets, RX interrupt/error/restart, timeout and RF shutdown; GNSS timeout");}
