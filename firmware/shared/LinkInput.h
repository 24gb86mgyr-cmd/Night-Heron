#pragma once
#include <stdint.h>
#include <stddef.h>
namespace NHLink {
// Wire payload inside an independently authenticated encrypted session.
// Transport must verify peer and session before calling decode.
enum class Kind : uint8_t { Text=1, Enter, Backspace, Escape, Up, Down, Left, Right, Home };
struct Event { Kind kind; uint32_t sequence; uint8_t text; };
constexpr size_t WireSize=7;
inline bool valid(const Event& e) {
  const auto k=static_cast<uint8_t>(e.kind);
  return e.sequence!=0 && k>=1 && k<=9 &&
    (e.kind==Kind::Text ? e.text>=32 && e.text<=126 : e.text==0);
}
inline bool encode(const Event& e,uint8_t* out,size_t n) {
  if(!out || n!=WireSize || !valid(e)) return false;
  out[0]=1; out[1]=static_cast<uint8_t>(e.kind);
  for(unsigned i=0;i<4;++i) out[2+i]=uint8_t(e.sequence>>(24-8*i));
  out[6]=e.text; return true;
}
inline bool decode(const uint8_t* in,size_t n,Event& out) {
  if(!in || n!=WireSize || in[0]!=1) return false;
  Event e{static_cast<Kind>(in[1]),0,in[6]};
  for(unsigned i=0;i<4;++i) e.sequence=(e.sequence<<8)|in[2+i];
  if(!valid(e)) return false;
  out=e; return true;
}
// One instance per verified session; never reset within a session.
class SequenceGate {
  uint32_t last_=0;
public:
  bool accept(const Event& e) {
    if(!valid(e)||e.sequence<=last_) return false;
    last_=e.sequence; return true;
  }
};
}
