#pragma once
#include "LinkRetry.h"
namespace NHWkybd {
// One recovery epoch per link loss. The epoch starts at the first failure and
// survives every failed attempt inside it, so repeated failures can neither
// extend the five-attempt limit nor restart the 45 second budget. Exhaustion
// is reported once and the operator must ask for another attempt explicitly.
class Recovery {
public:
 enum class Action:uint8_t { None, Retry, Expired };
 // Record a loss. Starts the epoch only once; later losses inside the same
 // epoch leave the spent attempts and the original deadline untouched.
 void fault(uint32_t now){
  if(!active_){retry_.begin(now);active_=true;}
  if(!retry_.pending()&&!retry_.exhausted())retry_.schedule(now);
 }
 // Advance the epoch. Returns Retry when an attempt may start now, and
 // Expired exactly once when the budget or attempt count is spent.
 Action tick(uint32_t now,bool allowed){
  retry_.expire(now);
  if(retry_.exhausted()){
   if(expired_)return Action::None;
   expired_=true;return Action::Expired;
  }
  if(!allowed||!retry_.pending()||!retry_.due(now))return Action::None;
  retry_.consumed();return Action::Retry;
 }
 // Report the outcome of an attempt that tick() authorised.
 void started(bool ok,uint32_t now){
  if(ok)return;
  if(!retry_.exhausted())retry_.schedule(now);
 }
 // Physical authorization completed, so the epoch is over.
 void authorized(){reset();}
 void cancel(){retry_.cancel();expired_=false;}
 void reset(){retry_.reset();active_=false;expired_=false;}
 uint8_t attempts() const {return retry_.attempts();}
 bool exhausted() const {return retry_.exhausted();}
 bool active() const {return active_;}
private:
 Retry retry_;
 bool active_=false,expired_=false;
};
}
