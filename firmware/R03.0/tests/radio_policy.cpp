#include "../src/RadioPolicy.h"
#include <cassert>
#include <cstdio>
int main(){NH::RadioProfile p;assert(!p.txProfile());assert(p.parse("915000 500 9 7 12")&&p.txProfile());assert(!p.parse("999000 500 9 7 12"));assert(!p.parse("915000 500 9 7 12 X"));assert(p.parse("868000 125 12 5 34")&&!p.txProfile());assert(!p.parse("915000 125 13 5 34"));uint8_t b[2];assert(NH::decodePayload("4E48",b,2)==2&&b[0]==78&&b[1]==72);assert(!NH::decodePayload("4",b,2));assert(!NH::decodePayload("GG",b,2));assert(!NH::decodePayload("010203",b,2));NH::TxGuard g;assert(!g.consume(10));g.arm(10);assert(g.consume(11));assert(!g.consume(12));g.arm(13);assert(!g.consume(14));assert(g.consume(10011));g.arm(20000);assert(!g.consume(50000));g.arm(UINT32_MAX-5);assert(g.consume(5));
// An arm nobody used is over for good: without expire() it would work again after the clock wraps.
g=NH::TxGuard{};g.arm(100);assert(!g.expire(30099)&&g.armed);assert(g.available(101u));assert(g.expire(30100)&&!g.armed);assert(!g.expire(30101));for(uint64_t n=30100;n<=0x100000000ull+200;n+=9973)assert(!g.available(uint32_t(n)));puts("PASS profile bounds, hex payload, physical single-use TX guard, cooldown, expiry and rollover");}
