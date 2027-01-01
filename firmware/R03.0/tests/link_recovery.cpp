#include "../src/LinkRecovery.h"
#include <cassert>
#include <cstdio>
using namespace NHWkybd;
using Action = Recovery::Action;
// End-to-end model of the WKYBD reconnect path: each failing attempt re-enters
// the view's fault handler, exactly as a real dropped link does.
static void failingAttemptsShareOneBudget(){
 Recovery r;
 uint32_t t=0;
 r.fault(t);
 assert(r.attempts()==1);
 // Repeated fault transitions inside one epoch must not re-arm the budget.
 for(uint32_t i=1;i<=20;++i){t=i*100;r.fault(t);assert(r.attempts()==1);assert(!r.exhausted());}
 t=2000;
 assert(r.tick(t,true)==Action::Retry);
 r.started(false,t);
 assert(r.attempts()==2);
 const uint32_t due[]{6000,14000,22000,30000};
 for(unsigned i=0;i<4;++i){
  const uint32_t at=due[i];
  assert(r.tick(at-1,true)==Action::None);
  assert(r.tick(at,true)==Action::Retry);
  r.started(false,at);
 }
 // Five attempts spent: the epoch is closed, not restarted.
 assert(r.attempts()==5&&r.exhausted());
 assert(r.tick(31000,true)==Action::Expired);
 assert(r.tick(32000,true)==Action::None);
 // Only an explicit new attempt clears it.
 r.reset();
 assert(!r.exhausted()&&r.attempts()==0);
 r.fault(40000);assert(r.attempts()==1);
}
// A link that never becomes eligible must still expire on the deadline.
static void deadlineExpiresWithoutEligibility(){
 Recovery r;
 r.fault(0);
 assert(r.tick(44999,false)==Action::None);
 assert(!r.exhausted());
 assert(r.tick(45000,false)==Action::Expired);
 assert(r.exhausted());
 assert(r.tick(45001,true)==Action::None);
}
// A pending attempt is discarded once the epoch deadline has passed.
static void deadlineBeatsAPendingAttempt(){
 Recovery r;
 r.fault(0);
 // First attempt authorised late, second attempt scheduled far past the budget.
 assert(r.tick(44000,true)==Action::Retry);
 r.started(false,44000);
 assert(r.attempts()==2);
 assert(r.tick(45001,true)==Action::Expired);
 assert(r.exhausted());
}
// Authorization or an explicit cancel ends the epoch.
static void authorizationAndCancelEndTheEpoch(){
 Recovery r;
 r.fault(0);
 assert(r.tick(2000,true)==Action::Retry);
 r.started(true,2000);
 assert(r.active());
 r.authorized();
 assert(!r.active()&&r.attempts()==0&&!r.exhausted());
 r.fault(5000);assert(r.attempts()==1);
 r.cancel();
 assert(r.exhausted()&&r.tick(60000,true)==Action::Expired);
}
int main(){
 failingAttemptsShareOneBudget();
 deadlineExpiresWithoutEligibility();
 deadlineBeatsAPendingAttempt();
 authorizationAndCancelEndTheEpoch();
 puts("PASS recovery epoch: one budget across repeated failures, deadline and explicit reset");
}
