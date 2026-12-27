#include "../src/LocalDeck.h"
#include <cassert>
#include <cstdio>
// Stage 7 (21 Dec usability patch): 4CAST's card is gone -- 8 base cards + 2 extras
// (ZIGBEE/THREAD, MESHCORE) = 10; extras sit at 8, 9.
int main(){
 NH::LocalDeck d;uint8_t legacy=0;
 assert(NH::BASE_CARDS==8&&NH::DECK_CARDS==10);
 assert(d.index(legacy)==0);
 d.move(-1,legacy);assert(d.index(legacy)==NH::DECK_CARDS-1&&legacy==0);          // wraps to the last extra
 d.move(1,legacy);assert(d.index(legacy)==0);                      // and back to the first base card
 for(unsigned i=0;i<NH::DECK_CARDS;++i){d.select(i,legacy);assert(d.index(legacy)==i);assert(legacy<8);}
 d.select(8,legacy);d.enter();assert(d.open);                      // ZIGBEE/THREAD open
 d.move(1,legacy);assert(d.index(legacy)==8);                      // move() blocked while open
 d.back();d.move(1,legacy);assert(d.index(legacy)==9);             // steps on to MESHCORE
 d.select(7,legacy);assert(!d.extra&&legacy==7);                   // selecting a base card clears extra
 d.select(9,legacy);assert(d.extra==2);                            // MESHCORE is extra==2
 d.select(NH::ZIGBEE_CARD,legacy);assert(d.extra==1);d.select(NH::MESHCORE_CARD,legacy);assert(d.extra==2);d.select(NH::DICTIONARY_CARD,legacy);assert(d.extra==2); // the names the shortcuts use
 assert(NH::cardFor("RADIO")==3&&NH::cardFor("GPS")==NH::GNSS_PAGE&&NH::cardFor("D")==NH::DICTIONARY_CARD&&NH::cardFor("NOPE")<0);
 d.reset();assert(d.index(legacy)==7);                             // reset keeps the last legacy slot
 puts("PASS 10-card wrap, dictionary command sentinel, legacy index isolation");
}

