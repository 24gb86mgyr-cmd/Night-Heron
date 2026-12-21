#pragma once
#include "LineInput.h"
namespace NH {
// Stage 4: Dictionary folded into the Terminal (Fn+D overlay) -- no longer a distinct mode. It
// was the last entry here, so removing it doesn't renumber any other mode.
// Stage 5: Console (isolated local web) folded into Network as its CONSOLE page. Web was not the
// last mode, so Settings moves from index 8 to 7; Lab module ids, not indices, identify modules.
enum class Mode : uint8_t { Standalone, Wexp, Nfc, Radio, Ble, System, Network, Settings, Count };
struct ModeCard { const char* title; const char* detail; const char* availability; };
constexpr ModeCard cards[] = {
 {"TERMINAL", "Local command terminal", "LOCAL / READY"},
 {"WIRELESS EXPANDER", "C5 network utilities", "DIRECT / READ ONLY"},
 {"NFC", "NFC-A test instruments", "LOCAL / GROVE"},
 {"LORA / GNSS", "Radio and positioning", "LORA / GNSS"},
 {"BLUETOOTH", "BLE discovery", "PASSIVE / BENCH"},
 {"SYSTEM", "Power, diagnostics, bus, archive", "LOCAL / READY"},
 {"NETWORK", "Wi-Fi station + local web console", "LOCAL / ON DEMAND"},
 {"SETTINGS", "Display timing and USB", "LOCAL / CONFIGURABLE"}
};
constexpr uint8_t MODE_COUNT=static_cast<uint8_t>(Mode::Count);
static_assert(sizeof(cards)/sizeof(cards[0])==MODE_COUNT,"Card count mismatch");
struct Arrow { int dx,dy; };
// Cardputer ADV printed arrows, including shifted punctuation.
constexpr Arrow arrowFor(char c){
 return c==','||c=='<' ? Arrow{-1,0} : c=='/'||c=='?' ? Arrow{1,0} :
        c==';'||c==':' ? Arrow{0,-1} : c=='.'||c=='>' ? Arrow{0,1} : Arrow{0,0};
}
// The single arrow-vs-literal decision for every local keypress (main.cpp keyboardTick).
// Fn always means arrow. Without Fn, a printed-arrow key moves only outside free-text entry
// (typing=false) and only with Shift and Ctrl up; while typing it stays a literal character, so
// "10.0.0.92" and "10.0.0.190:8788" can be entered. Same truth table as the inline condition it
// replaces; moved here so tests/navigation.cpp can pin it.
constexpr Arrow arrowIntent(char c,bool fn,bool shift,bool ctrl,bool typing){
 return fn||(!typing&&!shift&&!ctrl) ? arrowFor(c) : Arrow{0,0};
}
// KEYTRACE helper: the M5Cardputer 1.1.1 TCA8418 reader maps a TCA8418 key (row r, col k) to
// logical x=2r+(k>3), y=k%4. That map is one-to-one onto the 4x14 table, so the TCA8418 position
// and event code a logical key came from can be recovered exactly. Returns false off the table.
struct TcaKey { int row,col,code; };
constexpr bool tcaFromLogical(int x,int y,TcaKey& out){
 if(x<0||x>13||y<0||y>3)return false;
 out.row=x/2;out.col=y+(x%2?4:0);out.code=out.row*10+out.col+1;return true;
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
 // Three-column, four-row grid; skip any slot past MODE_COUNT so wrapping never lands on an
 // unused cell. Left/right wrap within the occupied part of the row: with 8 modes the third row
 // holds only slots 6 and 7, and a plain 3-wide wrap from 7 would select the empty slot 8.
 void direction(int dx,int dy){if(inMode)return;int r=selected/3,c=selected%3;if(dx){int width=int(MODE_COUNT)-r*3;if(width>3)width=3;if(width<1)width=1;c=(c+dx%width+width)%width;}if(dy){do{r=(r+dy+4)%4;}while(r*3+c>=MODE_COUNT);}selected=uint8_t(r*3+c);}
 void open(){inMode=true;}
 void home(){inMode=false;}
 Mode mode()const{return static_cast<Mode>(selected);}
};
}
