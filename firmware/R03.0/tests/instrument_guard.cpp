#include "../src/InstrumentGuard.h"
#include <cassert>
#include <cstdio>
int main(){NH::NfcGuard g;g.begin();assert(!g.permit(false,0));g.acknowledge(100);assert(!g.permit(true,101));assert(g.permit(false,102));assert(!g.permit(false,103));g.acknowledge(1000);assert(g.available(30999));assert(!g.available(31000));assert(g.expire(31000));assert(!g.permit(false,31001));g.acknowledge(UINT32_MAX-50);assert(g.permit(false,10));g.acknowledge(0);g.clear();assert(!g.permit(false,1));g.begin(false);assert(g.permit(false,0));assert(!g.permit(true,0));puts("NFC physical arm, expiry, single-use and rollover passed");}
