#pragma once
#include <stdint.h>
namespace NHLab {
constexpr char ID[]="796fb49c488e470c";
constexpr char VERSION[]="R03.0-SYNC";
constexpr uint16_t rgb(unsigned r,unsigned g,unsigned b){return uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3));}
constexpr uint16_t BG=rgb(7,6,10);
constexpr uint16_t PANEL=rgb(16,13,23);
constexpr uint16_t PANEL2=rgb(21,16,30);
constexpr uint16_t LINE=rgb(51,36,66);
constexpr uint16_t UV=rgb(194,138,255);
constexpr uint16_t GREEN=rgb(155,255,92);
constexpr uint16_t AMBER=rgb(255,179,94);
constexpr uint16_t CYAN=rgb(114,220,255);
constexpr uint16_t TEXT=rgb(236,231,243);
constexpr uint16_t MUTED=rgb(169,157,184);
constexpr uint16_t DIM=rgb(116,104,128);
constexpr uint16_t ACTIVE=rgb(36,18,54);
constexpr uint16_t DANGER=rgb(255,112,146);
struct Module {const char* id;const char* title;};
constexpr Module modules[]={
 {"terminal","TERMINAL"},
 {"wexp","WEXP"},
 {"nfc","NFC"},
 {"radio","RADIO"},
 {"ble","BLE"},
 {"system","SYSTEM"},
 {"power","POWER"},
 {"bus","BUS"},
 {"wifi","WIFI"},
 {"console","CONSOLE"},
 {"settings","SETTINGS"},
 {"dictionary","DICTIONARY"},
};
constexpr unsigned COUNT=sizeof(modules)/sizeof(modules[0]);
}
