#pragma once
// The SX1262 on the LoRa cap, receive only. This firmware contains no transmit call. startSendRaw() is
// the one place where MeshCore's engine puts a packet on the air: here it counts the packet and drops it.
#include <Arduino.h>
#include <Mesh.h>
#include "MeshSessionPolicy.h" // MESHCORE_SYNC, shared with PHOSPHOR
namespace Pager {
struct Profile{const char* name;float mhz,khz;uint8_t sf,cr;};
constexpr Profile PROFILES[]={{"BOSTON",910.525f,62.5f,7,5},{"LAB",915.0f,500.0f,7,5}};
constexpr unsigned PROFILE_COUNT=sizeof PROFILES/sizeof *PROFILES;

class Radio:public mesh::Radio{
 bool rx=false;float rssi=0,snr=0;uint32_t floorAt=0;int noise=0;bool boosted=true;unsigned profile_=0;
 bool listen();bool tune();
public:
 const char* fault=nullptr;                       // what failed, for the RADIO page
 bool ready=false,paused=false;
 uint32_t received=0,damaged=0,refused=0,lastAt=0; // refused: packets the engine wanted to send
 bool power();                                    // cap, bus and chip; once, before the engine starts
 void entropy(uint8_t* out,size_t n);             // receiver noise, for a new identity without Wi-Fi
 void pause(bool on);
 void select(unsigned p);unsigned profile()const{return profile_;}
 // mesh::Radio
 void begin()override{if(ready&&!paused&&!rx)listen();}
 int recvRaw(uint8_t* bytes,int size)override;
 uint32_t getEstAirtimeFor(int n)override;
 float packetScore(float s,int n)override{float v=(s+7.5f)/10.f;v=v<0?0:v>1?1:v;return v*(1.f-n/256.f);}
 bool startSendRaw(const uint8_t*,int)override{++refused;return false;}
 bool isSendComplete()override{return true;}
 void onSendFinished()override{}
 bool isInRecvMode()const override{return rx||paused;}
 int getNoiseFloor()const override{return noise;}
 float getLastRSSI()const override{return rssi;}
 float getLastSNR()const override{return snr;}
 void loop()override;
 // What MyMesh.cpp calls on `radio_driver`. Settings that arrive here from the engine's saved preferences
 // cannot widen anything: only the profiles above are tuned, and there is no power to set.
 void setParams(float,float,uint8_t,uint8_t){if(ready&&!paused)tune();}
 void setTxPower(int8_t){}
 void powerOff(){pause(true);} // MeshCore's board file, unused here, wants to be able to say this
 bool setRxBoostedGainMode(bool on);bool getRxBoostedGainMode()const{return boosted;}
 uint32_t getPacketsRecv()const{return received;}uint32_t getPacketsRecvErrors()const{return damaged;}uint32_t getPacketsSent()const{return 0;}
};
}
