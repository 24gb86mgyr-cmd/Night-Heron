#pragma once
#include <stdint.h>
namespace NH {
constexpr uint8_t BASE_CARDS=12, DECK_CARDS=20;
struct LocalDeck {
 uint8_t extra=0; bool open=false;
 uint8_t index(uint8_t legacy)const{return extra?uint8_t(BASE_CARDS+extra-1):legacy;}
 void select(uint8_t i,uint8_t& legacy){if(i>=DECK_CARDS)return;open=false;if(i<BASE_CARDS){legacy=i;extra=0;}else extra=uint8_t(i-BASE_CARDS+1);}
 void move(int step,uint8_t& legacy){if(open)return;int next=(int(index(legacy))+step)%DECK_CARDS;if(next<0)next+=DECK_CARDS;select(uint8_t(next),legacy);}
 void enter(){if(extra)open=true;}
 void back(){open=false;}
 void reset(){extra=0;open=false;}
};
constexpr const char* extraNames[]={"CENTINEL","EVIDENCE","ZIGBEE/THREAD","NEXUS","MESHCORE","GNSS","4CAST","wKYBD"};
constexpr const char* extraDetails[]={"C5 health / observed peer","RAM journal / local history","Zigbee / Thread instrument","Linux host / planned","LoRa mesh / local chat","Navigation / saved waypoint","NEXUS forecast / local ZIP","P4 wireless keyboard"};
constexpr uint8_t WKYBD_EXTRA=8;
static_assert(sizeof(extraDetails)/sizeof(extraDetails[0])==DECK_CARDS-BASE_CARDS,"detail count");
static_assert(sizeof(extraNames)/sizeof(extraNames[0])==DECK_CARDS-BASE_CARDS,"deck count");
}
