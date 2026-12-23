#pragma once
#include <stdint.h>
#include <string.h>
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
// 23 Dec: DICTIONARY is a card again, last in the deck so that no other card moves.
constexpr uint8_t BASE_CARDS=8, DECK_CARDS=11;
// Name the extra cards: two shortcuts kept pointing at old slot numbers when cards were removed.
constexpr uint8_t ZIGBEE_CARD=BASE_CARDS, MESHCORE_CARD=BASE_CARDS+1, DICTIONARY_CARD=BASE_CARDS+2;
struct LocalDeck {
 uint8_t extra=0; bool open=false;
 uint8_t index(uint8_t legacy)const{return extra?uint8_t(BASE_CARDS+extra-1):legacy;}
 void select(uint8_t i,uint8_t& legacy){if(i>=DECK_CARDS)return;open=false;if(i<BASE_CARDS){legacy=i;extra=0;}else extra=uint8_t(i-BASE_CARDS+1);}
 void move(int step,uint8_t& legacy){if(open)return;int next=(int(index(legacy))+step)%DECK_CARDS;if(next<0)next+=DECK_CARDS;select(uint8_t(next),legacy);}
 void enter(){if(extra)open=true;}
 void back(){open=false;}
 void reset(){extra=0;open=false;}
};
constexpr const char* extraNames[]={"ZIGBEE/THREAD","MESHCORE","DICTIONARY"};
constexpr const char* extraDetails[]={"Zigbee / Thread instrument","LoRa mesh / local chat","Short commands, all commands, yours"};
// CD <name>: every name people use for a card. -1 if there is none.
constexpr int GNSS_PAGE=100; // GNSS is a page of the RADIO card
inline int cardFor(const char* name){
 static constexpr struct{const char* word;int card;} at[]={{"TERMINAL",0},{"TERM",0},{"C5",1},{"WEXP",1},{"BRIDGE",1},{"NFC",2},{"RADIO",3},{"LORA",3},{"GNSS",GNSS_PAGE},{"GPS",GNSS_PAGE},{"BLE",4},{"BT",4},{"SYSTEM",5},{"SYS",5},{"POWER",5},{"WIFI",6},{"NETWORK",6},{"NET",6},{"SETTINGS",7},{"SET",7},{"ZIGBEE",ZIGBEE_CARD},{"THREAD",ZIGBEE_CARD},{"ZT",ZIGBEE_CARD},{"MESH",MESHCORE_CARD},{"MESHCORE",MESHCORE_CARD},{"DICTIONARY",DICTIONARY_CARD},{"DICT",DICTIONARY_CARD},{"D",DICTIONARY_CARD}};
 for(const auto& e:at){if(!strcmp(name,e.word))return e.card;}
 return -1;
}
static_assert(sizeof(extraNames)/sizeof(extraNames[0])==DECK_CARDS-BASE_CARDS,"deck count");
}
