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
 // Consent is checked at reception. A record that arrives after mirror-off
 // must not replace or restore a row, including one already dequeued by TLS.
 bool admit(bool consent, const NHLink::Display& display){
  if(!consent) return false;
  return apply(display);
 }
 bool blank() const {
  for(const auto& r:rows_) if(r.op!=NHLink::DisplayOp::Line||r.length) return false;
  return true;
 }
};
}
