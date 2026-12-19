#include "../src/PowerMode.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace NH;
 static_assert(powerClock(true)==80&&powerClock(false)==160,"fixed clock");
 static_assert(powerBrightness(255,true)==76&&powerBrightness(20,true)==20,"user brightness cap");
 static_assert(powerSampleMs(true,true)==500&&powerSampleMs(true,false)==2000,"active guard unchanged");
 static_assert(panelRefreshMs(false)==5000&&panelRefreshMs(true)==1000,"UI-only cadence");
 ChargeGate g;g.enter(0);assert(g.engaged());g.complete(false,100);
 assert(g.screenOn(100000));g.complete(true,200);
 assert(g.screenOn(10199)&&!g.screenOn(10200));
 assert(!g.key(11000,true,true));assert(!g.key(12999,true,true));
 assert(g.key(13000,true,true));g.exit();assert(!g.engaged());
 g.enter(0xfffffff0u);g.complete(true,0xfffffff0u);
 assert(g.screenOn(20));assert(!g.key(0xfffffff0u,true,true));assert(g.key(1984,true,true));
 puts("PASS NH-CORE-03 fixed profiles and physical resume gate");
}
