#pragma once
#include <stdint.h>
namespace NH {
enum class FieldOp { None, NfcRead, NfcWrite, NfcEmu, Ble, LoRaInit, LoRaRx, LoRaTx, Gps, Mesh };
// No hardware effects here. All actions are run by the foreground loop.
struct FieldPolicy {
 FieldOp pending=FieldOp::None;
 bool held=false,restoreWifi=false;
 uint32_t queuedAt=0;
 bool busy(bool active)const{return held||active||pending!=FieldOp::None;}
 bool queue(FieldOp op,uint32_t now,bool wasEnabled,bool active){if(op==FieldOp::None||busy(active))return false;pending=op;held=true;restoreWifi=wasEnabled;queuedAt=now;return true;}
 FieldOp take(uint32_t now){if(pending==FieldOp::None||uint32_t(now-queuedAt)<500)return FieldOp::None;auto op=pending;pending=FieldOp::None;return op;}
 // Finish only when driver is idle and no request is queued. Never auto-resume after a failed RF shutdown.
 bool release(bool active,bool safe){if(!held||active||pending!=FieldOp::None)return false;held=false;bool resume=restoreWifi&&safe;restoreWifi=false;return resume;}
 void cancel(){pending=FieldOp::None;}
};
}
