#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>
#include <climits>
#include <functional>
using std::isfinite;
typedef uint8_t byte;
#define PROGMEM
#define IRAM_ATTR
#define OUTPUT 1
#define INPUT 0
#define INPUT_PULLUP 2
#define HIGH 1
#define LOW 0
#define SERIAL_8N1 0
extern uint32_t simNow;
inline uint32_t millis(){return simNow;}
inline uint32_t micros(){return simNow*1000u;}
inline void delay(uint32_t n){simNow+=n;}
inline void yield(){}
inline void pinMode(int,int){}
inline void digitalWrite(int,int){}
inline int digitalRead(int){return 1;}
inline float temperatureRead(){return 41.2f;}
inline uint32_t simCpu=160;
inline bool setCpuFrequencyMhz(uint32_t m){simCpu=m;return true;}
class String{std::string s;public:String(){}String(const char* c):s(c?c:""){}String(const std::string& c):s(c){}const char* c_str()const{return s.c_str();}size_t length()const{return s.size();}char operator[](size_t i)const{return s[i];}bool operator==(const char* o)const{return s==o;}bool operator==(const String& o)const{return s==o.s;}};
struct FakeSerial{std::string in,out;bool wired=false;void begin(int,int=0,int=0,int=0){}void end(){}int available(){return int(in.size());}int read(){if(in.empty())return -1;const int c=uint8_t(in[0]);in.erase(0,1);return c;}int availableForWrite(){return 256;}size_t write(const uint8_t* p,size_t n){if(wired)out.append(reinterpret_cast<const char*>(p),n);return n;}size_t write(uint8_t c){return write(&c,1);}size_t print(const char*){return 0;}size_t println(const char* =""){return 0;}template<class...A>int printf(const char*,A...){return 0;}void setRxBufferSize(int){}void setTxBufferSize(int){}void flush(){}explicit operator bool()const{return true;}};
inline FakeSerial Serial,Serial1,Serial2;
struct FakeESP{uint32_t getFreeHeap(){return 151552;}uint32_t getMinFreeHeap(){return 118784;}uint32_t getCpuFreqMHz(){return simCpu;}uint32_t getFlashChipSize(){return 8u<<20;}uint32_t getSketchSize(){return 1997696;}uint32_t getFreeSketchSpace(){return 6000000;}const char* getChipModel(){return "ESP32-S3";}int getChipRevision(){return 0;}int getChipCores(){return 2;}const char* getSdkVersion(){return "sim";}uint32_t getHeapSize(){return 320000;}uint32_t getPsramSize(){return 0;}void restart(){}uint64_t getEfuseMac(){return 0x112233445566ull;}uint32_t getMaxAllocHeap(){return 110000;}};
inline FakeESP ESP;
inline const char* esp_get_idf_version(){return "sim";}
inline unsigned uxTaskGetStackHighWaterMark(void*){return 4096;}
// FreeRTOS
typedef int BaseType_t;typedef unsigned UBaseType_t;typedef void* QueueHandle_t;typedef void* TaskHandle_t;
struct portMUX_TYPE{int x;};
#define portMUX_INITIALIZER_UNLOCKED {0}
#define portENTER_CRITICAL(m) ((void)(m))
#define portEXIT_CRITICAL(m) ((void)(m))
#define pdTRUE 1
#define pdFALSE 0
#define pdMS_TO_TICKS(x) (x)
inline QueueHandle_t xQueueCreate(int,size_t){return (void*)1;}
inline int xQueueReceive(QueueHandle_t,void*,int){return 0;}
inline int xQueueSend(QueueHandle_t,const void*,int){return 1;}
inline int xQueueOverwrite(QueueHandle_t,const void*){return 1;}
inline void vQueueDelete(QueueHandle_t){}
inline size_t strlcpy_(char* d,const char* s,size_t n){snprintf(d,n,"%s",s);return strlen(s);}
