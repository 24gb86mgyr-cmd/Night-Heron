#pragma once
#include "../../shared/LinkWire.h"
#include <string.h>
namespace NHWkybd {
// Bounded mirror of the last P4 terminal rows. Every accepted record must be
// valid under the shared display contract; anything else is ignored rather
// than rendered. The transport already guarantees ordering and authenticity.
class Mirror {
 NHLink::Display rows_[NHLink::MirrorRows]{};
 uint32_t revision_=1;
 bool open_=false, primed_=false;
public:
 Mirror(){for(auto& r:rows_) r.op=NHLink::DisplayOp::Line;}
 unsigned rows() const {return NHLink::MirrorRows;}
 uint32_t revision() const {return revision_;}
 const NHLink::Display& row(unsigned index) const {
  static const NHLink::Display empty{};
  return index<NHLink::MirrorRows?rows_[index]:empty;
 }
 void clear(){
  for(auto& r:rows_){r=NHLink::Display{};r.op=NHLink::DisplayOp::Line;}
  ++revision_;
 }
 bool apply(const NHLink::Display& display){
  if(!NHLink::displayValid(display)) return false;
  if(display.op==NHLink::DisplayOp::Clear){clear();return true;}
  auto& row=rows_[display.row];
  if(row.op==display.op&&row.length==display.length&&
     !memcmp(row.text,display.text,display.length)) return true;
  row=display;++revision_;
  return true;
 }
 // The v2 record has no generation. Mirror off does not change the session
 // id, so a Line that was already on the wire stays valid. Rejection is
 // local: after consent returns, lines are ignored until the Clear that
 // P4 sends at the start of every opt-in.
 void consent(bool on){
  open_=on; primed_=false; clear();
 }
 bool receive(const NHLink::Display& display){
  if(!open_||!NHLink::displayValid(display)) return false;
  if(display.op==NHLink::DisplayOp::Clear){primed_=true;return apply(display);}
  if(!primed_) return false;
  return apply(display);
 }
 bool blank() const {
  for(const auto& r:rows_) if(r.op!=NHLink::DisplayOp::Line||r.length) return false;
  return true;
 }
};
}
