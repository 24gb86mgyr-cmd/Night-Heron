// PHOSPHOR type scale (src/PanelText.h): the grid, visible cuts, and wrapping without loss.
#include "../src/PanelText.h"
#include "../src/Terminal.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
using namespace NH::Type;
static std::string squash(const std::string& s){std::string o;for(char c:s)if(c!=' ')o+=c;return o;}
int main(){
 // Grid: every row clears its neighbours and the footer; the scrollback views match what is drawn.
 for(unsigned i=1;i<BODY_ROWS;++i)assert(bodyY(i)-bodyY(i-1)==PITCH);
 assert(bodyY(BODY_ROWS-1)+INK_BOTTOM<FOOT_RULE&&tabY(TAB_ROWS-1)+INK_BOTTOM<FOOT_RULE);
 assert(columns(LEFT)==COLS&&columns(-1)==0&&columns(W)==0);
 assert(NH::LargeScrollback::COLS==COLS&&NH::LargeScrollback::VIEW==TERM_ROWS);
 assert(NH::PanelScrollback::COLS==COLS&&NH::PanelScrollback::VIEW==BODY_ROWS);
 // A cut is always visible.
 char b[COLS+2];
 assert(fit("ENTER ARM",b,COLS)==9&&!strcmp(b,"ENTER ARM"));
 assert(fit("12345678901234567890123456789",b,COLS)==29&&b[28]=='9');
 assert(fit("123456789012345678901234567890",b,COLS)==29&&b[28]=='~'&&!b[29]);
 assert(fit("ABC",b,0)==0&&!b[0]);assert(fit(nullptr,b,COLS)==0&&!b[0]);
 // Wrapping: breaks at spaces, never exceeds the width, loses nothing while the text fits.
 char r[6][COLS+1];
 assert(wrap("",r,6)==0&&wrap(nullptr,r,6)==0&&wrap("X",r,0)==0);
 assert(wrap("ERASE ZIGBEE NETWORK + REBOOT?",r,2)==2&&!strcmp(r[0],"ERASE ZIGBEE NETWORK +")&&!strcmp(r[1],"REBOOT?"));
 assert(wrap("ERR SX1262 INIT; CHECK CAP / REBOOT",r,2)==2);
 std::string longest(160,'x');for(size_t i=7;i<longest.size();i+=9)longest[i]=' ';
 for(const std::string& s:{std::string("one"),std::string("Copy that. Tide gate is open and the relay on the pier is back on battery."),longest,std::string(160,'m'),std::string(174,'m')}){
  unsigned n=wrap(s.c_str(),r,6);assert(n&&n<=6);std::string all;for(unsigned i=0;i<n;++i){assert(strlen(r[i])<=COLS);all+=r[i];}
  assert(squash(all)==squash(s));   // a 160-character MeshCore message always fits six rows
 }
 unsigned n=wrap(std::string(175,'m').c_str(),r,6);assert(n==6&&r[5][COLS-1]=='~');
 puts("PASS panel type scale: grid, visible cuts, lossless wrapping");
}
