#pragma once
#include <stdint.h>
namespace NHWkybd {
// Bounded automatic recovery after an unexpected link loss. It never replays
// input: every attempt starts a fresh authenticated session with a new
// session id and sequence space, and the P4 still requires physical approval.
class Retry {
public:
 static constexpr uint8_t MaxAttempts=5;
 static constexpr uint32_t FirstDelayMs=2000, MaxDelayMs=8000, BudgetMs=45000;
 void reset(){attempts_=0;pending_=false;due_=0;started_=0;begun_=false;exhausted_=false;}
 void begin(uint32_t now){reset();started_=now;begun_=true;}
 // Schedule the next attempt; false when the bounded budget is spent.
 bool schedule(uint32_t now){
  if(exhausted_) return false;
  if(attempts_>=MaxAttempts){exhausted_=true;return false;}
  if(begun_&&uint32_t(now-started_)>=BudgetMs){exhausted_=true;return false;}
  uint32_t delay=FirstDelayMs<<(attempts_>2?2:attempts_);
  if(delay>MaxDelayMs) delay=MaxDelayMs;
  ++attempts_;pending_=true;due_=now+delay;
  return true;
 }
 bool due(uint32_t now) const {
  if(!pending_||exhausted_)return false;
  if(begun_&&uint32_t(now-started_)>=BudgetMs)return false;
  return uint32_t(now-due_)<0x80000000u;
 }
 void consumed(){pending_=false;}
 // The budget is a hard deadline for the whole epoch, so a pending attempt is
 // discarded rather than fired once the deadline has passed.
 void expire(uint32_t now){
  if(exhausted_||!begun_)return;
  if(uint32_t(now-started_)>=BudgetMs){exhausted_=true;pending_=false;}
 }
 void cancel(){pending_=false;exhausted_=true;}
 uint8_t attempts() const {return attempts_;}
 bool pending() const {return pending_;}
 bool exhausted() const {return exhausted_;}
private:
 uint8_t attempts_=0;bool pending_=false,exhausted_=false,begun_=false;
 uint32_t due_=0,started_=0;
};
}
