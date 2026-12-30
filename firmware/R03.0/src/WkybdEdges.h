#pragma once
#include "../../shared/LinkInput.h"
namespace NHWkybd {
enum class Result { Ignore, Send, Reject };
struct Decision { Result result; NHLink::Kind kind; uint8_t text; };
inline Decision decide(unsigned words, char c, bool enter, bool enterEdge,
                       bool del, bool fn, bool ctrl, bool overlap) {
  const unsigned actions=words+unsigned(enter)+unsigned(del);
  if(!actions) return {Result::Ignore,NHLink::Kind::Text,0};
  if(actions!=1||ctrl||overlap||(enter&&!enterEdge)) return {Result::Reject,NHLink::Kind::Text,0};
  if(enter) return {Result::Send,NHLink::Kind::Enter,0};
  if(del) return {Result::Send,NHLink::Kind::Backspace,0};
  if(fn) {
    if(c==','||c=='<') return {Result::Send,NHLink::Kind::Left,0};
    if(c=='/'||c=='?') return {Result::Send,NHLink::Kind::Right,0};
    return {Result::Reject,NHLink::Kind::Text,0};
  }
  if(uint8_t(c)<32||uint8_t(c)>126) return {Result::Reject,NHLink::Kind::Text,0};
  return {Result::Send,NHLink::Kind::Text,uint8_t(c)};
}
}
