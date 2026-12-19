#pragma once
#include <stdint.h>
namespace NH {
// Fixed clocks only. A request is not proof of an applied hardware state.
constexpr unsigned powerClock(bool eco){return eco?80u:160u;}
constexpr uint8_t powerBrightness(uint8_t requested,bool eco){
 return eco&&requested>76?76:requested;
}
constexpr uint32_t powerSampleMs(bool eco,bool active){return eco&&!active?2000u:500u;}
// UI-only cadence; do not slow instrument ticks or power safety sampling.
constexpr uint32_t panelRefreshMs(bool active){return active?1000u:5000u;}
struct ChargeGate {
 enum class State : uint8_t { Off, Entering, Quiet, Failed };
 State state=State::Off;
 uint32_t wakeAt=0, holdAt=0;
 bool holding=false;
 bool engaged()const{return state!=State::Off;}
 void enter(uint32_t now){state=State::Entering;wakeAt=now;holding=false;}
 void complete(bool verified,uint32_t now){state=verified?State::Quiet:State::Failed;wakeAt=now;}
 bool screenOn(uint32_t now)const{return state!=State::Quiet||uint32_t(now-wakeAt)<10000u;}
 bool key(uint32_t now,bool any,bool enterDown){
  if(any)wakeAt=now;
  if(!enterDown){holding=false;return false;}
  if(!holding){holding=true;holdAt=now;return false;}
  return uint32_t(now-holdAt)>=2000u;
 }
 void exit(){state=State::Off;holding=false;}
};
}
