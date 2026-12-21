#include "../src/LocalDeck.h"
#include <cassert>
#include <cstdio>
// Stage 5: 8 base cards (Console folded into Network) + 3 extras = 11; extras sit at 8, 9, 10.
int main(){NH::LocalDeck d;uint8_t legacy=0;assert(NH::BASE_CARDS==8&&NH::DECK_CARDS==11);assert(d.index(legacy)==0);d.move(-1,legacy);assert(d.index(legacy)==10&&legacy==0);d.move(1,legacy);assert(d.index(legacy)==0);for(unsigned i=0;i<NH::DECK_CARDS;++i){d.select(i,legacy);assert(d.index(legacy)==i);assert(legacy<8);}d.select(9,legacy);d.enter();assert(d.open);d.move(1,legacy);assert(d.index(legacy)==9);d.back();d.move(1,legacy);assert(d.index(legacy)==10);d.select(7,legacy);assert(!d.extra&&legacy==7);d.select(10,legacy);assert(d.extra==3);d.reset();assert(d.index(legacy)==7);puts("PASS 11-card wrap, local extensions, legacy index isolation");}
