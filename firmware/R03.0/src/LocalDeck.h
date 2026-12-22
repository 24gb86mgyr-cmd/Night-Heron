#pragma once
#include <stdint.h>
namespace NH {
// Stage 4: Dictionary folded into Standalone (Fn+D overlay), so BASE_CARDS drops to 9; the four
// extras shift down by one absolute slot again, same as Stage 3's CENTINEL removal.
// Stage 6: NEXUS was a static "planned" placeholder with no backend behind it (issue #46 P0) --
// removed rather than left as empty UI. MESHCORE and 4CAST each shift down one extra slot; the
// absolute carousel position of extras before NEXUS (ZIGBEE/THREAD) is unchanged.
// Stage 5: Console folded into Network's CONSOLE page, so BASE_CARDS drops to 8 and every extra
// shifts down one absolute slot again.
// Stage 7 (21 Dec usability patch): 4CAST's carousel card is gone -- the gateway client and its
// HOST/ZIP/UNITS/REFRESH/STATUS commands moved to the Terminal (main.cpp's "4CAST ..." dispatch,
// FourCastUi::command/tick), which never needed a card slot. DECK_CARDS drops to 10.
constexpr uint8_t BASE_CARDS=8, DECK_CARDS=10;
// Name the extra cards: two shortcuts kept pointing at old slot numbers when cards were removed.
constexpr uint8_t ZIGBEE_CARD=BASE_CARDS, MESHCORE_CARD=BASE_CARDS+1;
struct LocalDeck {
 uint8_t extra=0; bool open=false;
 uint8_t index(uint8_t legacy)const{return extra?uint8_t(BASE_CARDS+extra-1):legacy;}
 void select(uint8_t i,uint8_t& legacy){if(i>=DECK_CARDS)return;open=false;if(i<BASE_CARDS){legacy=i;extra=0;}else extra=uint8_t(i-BASE_CARDS+1);}
 void move(int step,uint8_t& legacy){if(open)return;int next=(int(index(legacy))+step)%DECK_CARDS;if(next<0)next+=DECK_CARDS;select(uint8_t(next),legacy);}
 void enter(){if(extra)open=true;}
 void back(){open=false;}
 void reset(){extra=0;open=false;}
};
constexpr const char* extraNames[]={"ZIGBEE/THREAD","MESHCORE"};
constexpr const char* extraDetails[]={"Zigbee / Thread instrument","LoRa mesh / local chat"};
static_assert(sizeof(extraNames)/sizeof(extraNames[0])==DECK_CARDS-BASE_CARDS,"deck count");
}
