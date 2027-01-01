#pragma once
#include "Navigation.h"
namespace NH {
// Only display order lives here. Shared Lab IDs and local artwork IDs stay stable.
constexpr uint8_t BASE_CARDS=MODE_COUNT;
constexpr uint8_t ZT_EXTRA=3, MESH_EXTRA=5, GNSS_EXTRA=6, WKYBD_EXTRA=7;
constexpr uint8_t localId(uint8_t extra){return BASE_CARDS+extra-1;}
constexpr uint8_t carousel[]={
 uint8_t(Mode::Standalone),uint8_t(Mode::Nfc),uint8_t(Mode::Radio),
 uint8_t(Mode::Ble),uint8_t(Mode::Network),uint8_t(Mode::Settings),
 localId(ZT_EXTRA),localId(MESH_EXTRA),localId(GNSS_EXTRA),localId(WKYBD_EXTRA)
};
constexpr uint8_t DECK_CARDS=sizeof carousel/sizeof *carousel;
constexpr const char* extraNames[]={nullptr,nullptr,"ZIGBEE/THREAD",nullptr,"MESHCORE","GNSS","wKYBD"};
static_assert(sizeof extraNames/sizeof *extraNames==WKYBD_EXTRA,"artwork slots");
struct LocalDeck {
 uint8_t extra=0; bool open=false;
 uint8_t index(uint8_t legacy)const{
  if(legacy==uint8_t(Mode::Dictionary)||legacy==uint8_t(Mode::Wexp))legacy=uint8_t(Mode::Standalone);
  const auto id=extra?localId(extra):legacy;
  for(uint8_t i=0;i<DECK_CARDS;++i)if(carousel[i]==id)return i;
  return indexSettings();
 }
 static constexpr uint8_t indexSettings(){
  for(uint8_t i=0;i<DECK_CARDS;++i)if(carousel[i]==uint8_t(Mode::Settings))return i;
  return 0;
 }
 void select(uint8_t i,uint8_t& legacy){
  if(i>=DECK_CARDS||open)return;
  auto id=carousel[i];
  extra=id<BASE_CARDS?0:id-BASE_CARDS+1;
  legacy=extra?uint8_t(Mode::Standalone):id;
 }
 void shortcut(uint8_t id,uint8_t& legacy){
  for(uint8_t i=0;i<DECK_CARDS;++i)if(carousel[i]==id){select(i,legacy);return;}
 }
 void move(int step,uint8_t& legacy){select((int(index(legacy))+step+DECK_CARDS)%DECK_CARDS,legacy);}
 void enter(){if(extra)open=true;}
 void back(){open=false;}
 void reset(){extra=0;open=false;}
};
struct SettingsMenu {
 struct Item {const char* name; Mode mode; bool logs;};
 inline static constexpr Item items[]={{"Preferences",Mode::Settings,false},{"Power",Mode::Power,false},{"System",Mode::Diagnostics,false},{"Diagnostics",Mode::Diagnostics,true},{"Web console",Mode::Web,false}};
 static constexpr unsigned count=sizeof items/sizeof *items;
 uint8_t row=0;
 bool editing=false;
 bool logs() const{return items[row].logs;}
 void move(int step){row=(int(row)+step+int(count))%int(count);}
 Mode enter(){auto mode=items[row].mode;editing=mode==Mode::Settings;return mode;}
 bool back(uint8_t& selected){
  auto m=Mode(selected);
  if(!editing&&m!=Mode::Power&&m!=Mode::Diagnostics&&m!=Mode::Web&&m!=Mode::Bus)return false;
  editing=false;selected=uint8_t(Mode::Settings);return true;
 }
};
}
