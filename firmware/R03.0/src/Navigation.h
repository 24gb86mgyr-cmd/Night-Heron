#pragma once
#include "LineInput.h"
namespace NH {
enum class Mode : uint8_t { Standalone, Wexp, Nfc, Radio, Ble, Diagnostics, Power, Bus, Network, Web, Settings, Dictionary, Count };
struct ModeCard { const char* title; const char* detail; const char* availability; };
constexpr ModeCard cards[] = {
 {"STANDALONE", "Local command terminal", "LOCAL / READY"},
 {"WIRELESS EXPANDER", "C5 network utilities", "DIRECT / READ ONLY"},
 {"NFC", "NFC-A test instruments", "LOCAL / GROVE"},
 {"LORA / GNSS", "Radio and positioning", "LORA / GNSS"},
 {"BLUETOOTH", "BLE discovery", "PASSIVE / BENCH"},
 {"DIAGNOSTICS", "System / heap / uptime", "LOCAL / READY"},
 {"POWER", "Battery ADC estimate", "LOCAL / READY"},
 {"BUS", "Grove I2C pin information", "LOCAL / INFO ONLY"},
 {"NETWORK", "Wi-Fi station setup", "LOCAL / ON DEMAND"},
 {"CONSOLE", "Isolated local web", "LOCAL / ON DEMAND"},
 {"SETTINGS", "Display timing and USB", "LOCAL / CONFIGURABLE"},
 {"DICTIONARY", "Commands and user aliases", "LOCAL / CONFIGURABLE"}
};
constexpr uint8_t MODE_COUNT=static_cast<uint8_t>(Mode::Count);
static_assert(sizeof(cards)/sizeof(cards[0])==MODE_COUNT,"Card count mismatch");
struct Arrow { int dx,dy; };
// Cardputer ADV printed arrows, including shifted punctuation.
constexpr Arrow arrowFor(char c){
 return c==','||c=='<' ? Arrow{-1,0} : c=='/'||c=='?' ? Arrow{1,0} :
        c==';'||c==':' ? Arrow{0,-1} : c=='.'||c=='>' ? Arrow{0,1} : Arrow{0,0};
}
struct Navigation {
 uint32_t bootAt=0, activity=0, bootMs=BOOT_MS, idleMs=IDLE_MS;
 uint8_t selected=0;
 bool bootDone=false, inMode=false;
 void begin(uint32_t now){bootAt=activity=now;bootDone=false;selected=0;inMode=false;}
 void tick(uint32_t now){if(!bootDone && uint32_t(now-bootAt)>=bootMs){bootDone=true;activity=now;}}
 Screen state(uint32_t now)const {if(!bootDone)return Screen::Boot;return idleMs&&uint32_t(now-activity)>=idleMs?Screen::Idle:Screen::Status;}
 // A physical key is ignored during splash; an idle key wakes only.
 bool acceptKey(uint32_t now){tick(now);auto before=state(now);if(before==Screen::Boot)return false;activity=now;return before!=Screen::Idle;}
 void move(int step){if(inMode)return;selected=static_cast<uint8_t>((int(selected)+step+MODE_COUNT)%MODE_COUNT);}
 // Three-column grid, wrap within row/column; skip the unused twelfth slot.
 void direction(int dx,int dy){if(inMode)return;int r=selected/3,c=selected%3;if(dx){int width=3;c=(c+dx+width)%width;}if(dy){do{r=(r+dy+4)%4;}while(r*3+c>=MODE_COUNT);}selected=uint8_t(r*3+c);}
 void open(){inMode=true;}
 void home(){inMode=false;}
 Mode mode()const{return static_cast<Mode>(selected);}
};
}
