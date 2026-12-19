#include "../src/LocalDeck.h"
#include <cassert>
#include <cstdio>
int main(){NH::LocalDeck d;uint8_t legacy=0;assert(d.index(legacy)==0);d.move(-1,legacy);assert(d.index(legacy)==15&&legacy==0);d.move(1,legacy);assert(d.index(legacy)==0);for(unsigned i=0;i<NH::DECK_CARDS;++i){d.select(i,legacy);assert(d.index(legacy)==i);assert(legacy<10);}d.select(10,legacy);d.enter();assert(d.open);d.move(1,legacy);assert(d.index(legacy)==10);d.back();d.move(1,legacy);assert(d.index(legacy)==11);d.select(9,legacy);assert(!d.extra&&legacy==9);d.select(13,legacy);assert(d.extra==4);d.select(14,legacy);assert(d.extra==5);d.select(15,legacy);assert(d.extra==6);d.reset();assert(d.index(legacy)==9);puts("PASS 16-card wrap, local extensions, legacy index isolation");}
