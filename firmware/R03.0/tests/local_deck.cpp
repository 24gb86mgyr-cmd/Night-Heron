#include "../src/LocalDeck.h"
#include <cassert>
#include <cstdio>
int main(){NH::LocalDeck d;uint8_t legacy=0;assert(d.index(legacy)==0);d.move(-1,legacy);assert(d.index(legacy)==18&&legacy==0);d.move(1,legacy);assert(d.index(legacy)==0);for(unsigned i=0;i<NH::DECK_CARDS;++i){d.select(i,legacy);assert(d.index(legacy)==i);assert(legacy<12);}d.select(12,legacy);d.enter();assert(d.open);d.move(1,legacy);assert(d.index(legacy)==12);d.back();d.move(1,legacy);assert(d.index(legacy)==13);d.select(11,legacy);assert(!d.extra&&legacy==11);d.select(16,legacy);assert(d.extra==5);d.select(17,legacy);assert(d.extra==6);d.select(18,legacy);assert(d.extra==7);d.reset();assert(d.index(legacy)==11);puts("PASS 19-card wrap, local extensions, legacy index isolation");}
