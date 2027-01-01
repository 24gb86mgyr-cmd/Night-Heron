#pragma once
#include "../../shared/LinkInput.h"
#include "../../shared/LinkWire.h"
namespace NHWkybd {
enum class Result { Ignore, Send, Nav, Mirror, Reject };
struct Decision { Result result; NHLink::Kind kind; uint8_t text; NHLink::NavAction nav; };
// One physical key edge maps to at most one remote action. FN layer follows
// the ADV keyboard arrows: FN+',' left, FN+'/' right, FN+';' up, FN+'.' down.
// Up/down drive P4 module focus because the input contract owns a single-line
// editor; they are never injected as text. FN+H/T/ENTER/M reach the existing
// P4 Home, terminal, focused module and mirror toggle.
inline Decision decide(unsigned words, char c, bool enter, bool enterEdge,
                       bool del, bool fn, bool ctrl, bool overlap) {
  const unsigned actions=words+unsigned(enter)+unsigned(del);
  if(!actions) return {Result::Ignore,NHLink::Kind::Text,0,NHLink::NavAction::FocusPrev};
  if(actions!=1||ctrl||overlap||(enter&&!enterEdge))
    return {Result::Reject,NHLink::Kind::Text,0,NHLink::NavAction::FocusPrev};
  if(enter&&fn) {
    if(!words) return {Result::Nav,NHLink::Kind::Enter,0,NHLink::NavAction::Open};
    return {Result::Reject,NHLink::Kind::Text,0,NHLink::NavAction::FocusPrev};
  }
  if(enter) return {Result::Send,NHLink::Kind::Enter,0,NHLink::NavAction::FocusPrev};
  if(del) return {Result::Send,NHLink::Kind::Backspace,0,NHLink::NavAction::FocusPrev};
  if(fn) {
    auto nav=[&](NHLink::NavAction a){return Decision{Result::Nav,NHLink::Kind::Text,0,a};};
    if(c==','||c=='<') return {Result::Send,NHLink::Kind::Left,0,NHLink::NavAction::FocusPrev};
    if(c=='/'||c=='?') return {Result::Send,NHLink::Kind::Right,0,NHLink::NavAction::FocusPrev};
    if(c==';'||c==':') return nav(NHLink::NavAction::FocusPrev);
    if(c=='.'||c=='>') return nav(NHLink::NavAction::FocusNext);
    if(c=='h'||c=='H') return nav(NHLink::NavAction::Home);
    if(c=='t'||c=='T') return nav(NHLink::NavAction::Terminal);
    if(c=='m'||c=='M') return {Result::Mirror,NHLink::Kind::Text,0,NHLink::NavAction::MirrorOn};
    return {Result::Reject,NHLink::Kind::Text,0,NHLink::NavAction::FocusPrev};
  }
  if(uint8_t(c)<32||uint8_t(c)>126)
    return {Result::Reject,NHLink::Kind::Text,0,NHLink::NavAction::FocusPrev};
  return {Result::Send,NHLink::Kind::Text,uint8_t(c),NHLink::NavAction::FocusPrev};
}
}
