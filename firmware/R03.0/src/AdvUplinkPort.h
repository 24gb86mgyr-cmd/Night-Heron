#pragma once
#include "../../shared/LinkWire.h"
namespace NHAdvPort {
enum class Phase:uint8_t { Idle, Connecting, Offer, Compare, ReadyWait, Active, Fault, Closing };
struct Status { Phase phase=Phase::Idle; uint32_t comparison=0; };
bool configured();
bool start(const char* ipv4);
Status status();
bool approve();
bool key(NHLink::Kind kind,uint8_t text=0);
// Remote navigation of the existing P4 module surface. Same authenticated
// session and same worker mailbox as input; no second transport.
bool nav(NHLink::NavAction action);
// Bounded P4 -> ADV mirror rows, copied under the port lock.
uint32_t mirrorRevision();
bool mirrorRow(unsigned index,char* out,size_t cap);
// False drops every following display record and clears stored rows.
void mirrorConsent(bool on);
// Last successfully paired P4 IPv4, persisted in NVS. Formatting only; the
// returned address still needs the ordinary connect action and P4 consent.
bool remembered(char* out,size_t cap);
void cancel();
}
