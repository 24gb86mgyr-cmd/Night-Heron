#pragma once
// A paired phone, as frames in and out.
#include <helpers/BaseSerialInterface.h>
#include <deque>
#include <string>
struct SimPhone{std::deque<std::string> toDevice,toPhone;bool near=false;std::string name;uint32_t pin=0;unsigned begins=0;size_t room=4;};
extern SimPhone simPhone;
class SerialBLEInterface:public BaseSerialInterface{bool on=false;public:
 void begin(const char* prefix,char* name,uint32_t pin){++simPhone.begins;simPhone.name=std::string(prefix)+name;simPhone.pin=pin;}
 void enable()override{on=true;}void disable()override{on=false;simPhone.toDevice.clear();}bool isEnabled()const override{return on;}bool isConnected()const override{return on&&simPhone.near;}bool isWriteBusy()const override{return simPhone.toPhone.size()>=simPhone.room;}
 size_t writeFrame(const uint8_t f[],size_t n)override{if(!isConnected()||simPhone.toPhone.size()>=simPhone.room)return 0;simPhone.toPhone.emplace_back(reinterpret_cast<const char*>(f),n);return n;}
 size_t checkRecvFrame(uint8_t f[])override{if(!isConnected()||simPhone.toDevice.empty())return 0;const std::string s=simPhone.toDevice.front();simPhone.toDevice.pop_front();memcpy(f,s.data(),s.size());return s.size();}
};
