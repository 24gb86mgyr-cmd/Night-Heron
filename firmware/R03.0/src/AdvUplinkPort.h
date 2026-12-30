#pragma once
#include "../../shared/LinkInput.h"
namespace NHAdvPort {
enum class Phase:uint8_t { Idle, Connecting, Offer, Compare, ReadyWait, Active, Fault, Closing };
struct Status { Phase phase=Phase::Idle; uint32_t comparison=0; };
bool configured();
bool start(const char* ipv4);
Status status();
bool approve();
bool key(NHLink::Kind kind,uint8_t text=0);
void cancel();
}
