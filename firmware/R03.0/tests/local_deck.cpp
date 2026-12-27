#include "../src/LocalDeck.h"
#include <cassert>
#include <cstdio>
// Stage 7 (21 Dec usability patch): 4CAST's card is gone -- 8 base cards + 2 extras
// (ZIGBEE/THREAD, MESHCORE) = 10; extras sit at 8, 9.
int main(){
 NH::LocalDeck d;uint8_t legacy=0;
 assert(NH::BASE_CARDS==8&&NH::VISIBLE_CARDS==7);
 assert(d.index(legacy)==0);
 d.move(-1,legacy);assert(d.index(legacy)==7);
 d.move(1,legacy);assert(d.index(legacy)==0);
 for(unsigned i=0;i<NH::VISIBLE_CARDS;++i){
  assert(d.index(legacy)==NH::visibleCards[i]);d.move(1,legacy);
 }
 d.select(NH::ZIGBEE_CARD,legacy);d.enter();assert(d.open);
 d.move(1,legacy);assert(d.index(legacy)==NH::ZIGBEE_CARD);
 d.back(legacy);assert(!d.open&&!d.extra&&legacy==1);
 d.select(NH::MESHCORE_CARD,legacy);d.enter();d.back(legacy);
 assert(!d.open&&!d.extra&&legacy==3);
 assert(NH::visibleIndex(5)==6&&NH::visibleIndex(8)==1&&NH::visibleIndex(9)==3);
 d.select(NH::DICTIONARY_CARD,legacy);assert(!d.extra&&legacy==3);
 assert(NH::cardFor("RADIO")==3&&NH::cardFor("GPS")==NH::GNSS_PAGE&&NH::cardFor("D")==NH::DICTIONARY_CARD&&NH::cardFor("NOPE")<0);
 puts("PASS parent carousel wrap, grouped subcards, dictionary command sentinel");
}
