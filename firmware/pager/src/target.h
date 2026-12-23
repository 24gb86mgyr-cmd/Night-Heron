#pragma once
// The board, as MeshCore's companion engine asks for it.
#include <Arduino.h>
#include <Mesh.h>
#include <helpers/SensorManager.h>
#include <helpers/KeyValueStore.h>
#include "PagerRadio.h"
namespace Pager {
// Counts from the time it was last given. `sure` is true once the phone has set it: until then the pager
// shows how long ago something happened only for this power-on.
class Clock:public mesh::RTCClock{
 uint32_t base=1767225600,at=0; // 1 Jan 2026, so an unset clock is never in the future
public:
 bool sure=false;
 uint32_t getCurrentTime()override{return base+uint32_t(millis()-at)/1000;}
 void setCurrentTime(uint32_t t)override{base=t;at=millis();}
 void tick()override{const uint32_t s=uint32_t(millis()-at)/1000;if(s>=86400){base+=s;at+=s*1000;}} // before millis() wraps
};
class Board:public mesh::MainBoard{
public:
 uint16_t millivolts=0; // read by the screen code, once in a while
 uint16_t getBattMilliVolts()override{return millivolts;}
 const char* getManufacturerName()const override{return "Night Heron pager (RX only)";}
 void reboot()override{ESP.restart();}
 uint8_t getStartupReason()const override{return BD_STARTUP_NORMAL;}
 void attachDynamicPrefs(KeyValueStore*){}
};
enum class IdentityFrom:uint8_t{Stored,Phosphor,New,Unsaved};
}
extern Pager::Board board;
extern Pager::Radio radio_driver;
extern Pager::Clock rtc_clock;
extern SensorManager sensors;
extern Pager::IdentityFrom identityFrom;
mesh::LocalIdentity radio_new_identity(); // called by the engine when its store has no identity
