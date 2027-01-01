#pragma once
#include <stdint.h>
#include "../../shared/LinkWire.h"
namespace NHWkybd {
// One bounded, ordered queue for every outbound control event. Keystrokes and
// navigation share a single sequence, so an earlier navigation is never
// overtaken by later text and the drain order is exactly the operator's order.
// Nothing here replays: the queue is emptied on every session boundary.
struct Event {
 bool isNav=false;
 NHLink::Kind kind{};
 uint8_t text=0;
 NHLink::NavAction nav=NHLink::NavAction::FocusPrev;
};
class EventQueue {
public:
 static constexpr unsigned Capacity=24;
 // Returns false when the event cannot be queued; the caller must then stop
 // the session rather than drop an event and reorder the rest.
 bool pushKey(NHLink::Kind kind,uint8_t text){
  if(!NHLink::valid(NHLink::Event{kind,1,text}))return false;
  if(count_>=Capacity)return false;
  Event e{};e.kind=kind;e.text=text;
  ring_[(head_+count_)%Capacity]=e;++count_;return true;
 }
 bool pushNav(NHLink::NavAction nav){
  if(!NHLink::navValid(nav))return false;
  if(count_>=Capacity)return false;
  Event e{};e.isNav=true;e.nav=nav;
  ring_[(head_+count_)%Capacity]=e;++count_;return true;
 }
 bool pop(Event& out){
  if(!count_)return false;
  out=ring_[head_];ring_[head_]=Event{};
  head_=(head_+1)%Capacity;--count_;return true;
 }
 void clear(){
  head_=0;count_=0;
  for(auto& e:ring_)e=Event{};
 }
 unsigned size() const {return count_;}
 bool full() const {return count_>=Capacity;}
private:
 Event ring_[Capacity]{};
 unsigned head_=0,count_=0;
};
}
