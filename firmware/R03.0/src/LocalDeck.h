#pragma once
#include <stdint.h>
#include <string.h>
namespace NH {
// The carousel: the eight cards of the shared Lab contract, then three of PHOSPHOR's own. New cards go last, so
// that no other card moves. 4CAST, CONSOLE and the live C5 screen have no card: they are in the Terminal,
// NETWORK and WEXP.
constexpr uint8_t BASE_CARDS=8, DECK_CARDS=10;
// Logical IDs remain stable for shortcuts and Lab compatibility. The carousel
// shows parent modules; System, Zigbee/Thread and MeshCore open inside them.
constexpr uint8_t VISIBLE_CARDS=7;
constexpr uint8_t visibleCards[VISIBLE_CARDS]={0,1,2,3,4,6,7};
inline uint8_t visibleIndex(uint8_t logical){
 if(logical==5)return 6; // Settings / System
 if(logical==8)return 1; // ESP32-C5 Bridge / Zigbee and Thread
 if(logical==9)return 3; // Communications / MeshCore
 for(uint8_t i=0;i<VISIBLE_CARDS;++i)if(visibleCards[i]==logical)return i;
 return 0;
}
// Name the extra cards: two shortcuts kept pointing at old slot numbers when cards were removed.
constexpr uint8_t ZIGBEE_CARD=BASE_CARDS, MESHCORE_CARD=BASE_CARDS+1, DICTIONARY_CARD=BASE_CARDS+2;
struct LocalDeck {
 uint8_t extra=0; bool open=false;
 uint8_t index(uint8_t legacy)const{return extra?uint8_t(BASE_CARDS+extra-1):legacy;}
 void select(uint8_t i,uint8_t& legacy){if(i>=DECK_CARDS)return;open=false;if(i<BASE_CARDS){legacy=i;extra=0;}else extra=uint8_t(i-BASE_CARDS+1);}
 void move(int step,uint8_t& legacy){if(open)return;int next=(int(visibleIndex(index(legacy)))+step)%VISIBLE_CARDS;if(next<0)next+=VISIBLE_CARDS;select(visibleCards[next],legacy);}
 void enter(){if(extra)open=true;}
 void back(uint8_t& legacy){if(extra){legacy=visibleCards[visibleIndex(index(legacy))];extra=0;}open=false;}
 void reset(){extra=0;open=false;}
};
constexpr const char* extraNames[]={"ZIGBEE/THREAD","MESHCORE"};
constexpr const char* extraDetails[]={"Zigbee / Thread instrument","LoRa mesh / local chat"};
// CD <name>: every name people use for a card. -1 if there is none.
constexpr int GNSS_PAGE=100; // GNSS is a page of the RADIO card
inline int cardFor(const char* name){
 static constexpr struct{const char* word;int card;} at[]={{"TERMINAL",0},{"TERM",0},{"C5",1},{"WEXP",1},{"BRIDGE",1},{"NFC",2},{"RADIO",3},{"LORA",3},{"GNSS",GNSS_PAGE},{"GPS",GNSS_PAGE},{"BLE",4},{"BT",4},{"SYSTEM",5},{"SYS",5},{"POWER",5},{"WIFI",6},{"NETWORK",6},{"NET",6},{"SETTINGS",7},{"SET",7},{"ZIGBEE",ZIGBEE_CARD},{"THREAD",ZIGBEE_CARD},{"ZT",ZIGBEE_CARD},{"MESH",MESHCORE_CARD},{"MESHCORE",MESHCORE_CARD},{"DICTIONARY",DICTIONARY_CARD},{"DICT",DICTIONARY_CARD},{"D",DICTIONARY_CARD}};
 for(const auto& e:at){if(!strcmp(name,e.word))return e.card;}
 return -1;
}
static_assert(sizeof(extraNames)/sizeof(extraNames[0])==DECK_CARDS-BASE_CARDS,"deck count");
}

