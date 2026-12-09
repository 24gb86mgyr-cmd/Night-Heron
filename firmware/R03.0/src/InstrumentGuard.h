#pragma once
#include <stdint.h>
namespace NH {
// One local physical acknowledgement per RF session, expires after 30 seconds.
struct NfcGuard {
 static constexpr uint32_t WINDOW_MS=30000;
 bool restricted=true, armed=false; uint32_t at=0;
 void begin(bool requireArm=true){restricted=requireArm;armed=false;at=0;}
 void acknowledge(uint32_t now){armed=true;at=now;}
 void clear(){armed=false;}
 bool available(uint32_t now)const{return armed&&uint32_t(now-at)<WINDOW_MS;}
 bool expire(uint32_t now){if(armed&&!available(now)){armed=false;return true;}return false;}
 bool permit(bool competing,uint32_t now){expire(now);if(competing||(restricted&&!armed))return false;armed=false;return true;}
};
}
