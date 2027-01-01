#include "../src/LinkRetry.h"
#include <cassert>
using namespace NHWkybd;
int main(){
 Retry r;
 // Five bounded attempts, then stop; no unbounded reconnect loop.
 const uint32_t starts[5]={2000,4000,8000,8000,8000};
 uint32_t now=0;
 for(unsigned i=0;i<Retry::MaxAttempts;++i){
  assert(r.schedule(now));
  const uint32_t issued=now;
  assert(!r.due(issued));
  assert(!r.due(issued+starts[i]-1));
  assert(r.due(issued+starts[i]));
  r.consumed();
  assert(!r.due(issued+starts[i]));
  now=issued+starts[i];
 }
 assert(!r.schedule(now));
 assert(r.exhausted());
 // An explicit cancel stops pending work immediately.
 r.reset();assert(r.schedule(1000));assert(r.due(6000));
 r.cancel();assert(!r.due(6000));
 // The wall-clock budget also stops a slow stream of failures.
 r.reset();r.begin(0);
 assert(r.schedule(0));r.consumed();
 assert(r.schedule(2000));r.consumed();
 assert(r.schedule(6000));r.consumed();
 assert(!r.schedule(Retry::BudgetMs));
 // Reset returns a usable policy for a new operator-initiated session.
 r.reset();assert(!r.exhausted()&&r.attempts()==0);assert(r.schedule(0));
}
