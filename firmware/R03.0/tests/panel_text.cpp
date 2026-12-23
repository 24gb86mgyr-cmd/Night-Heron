// PHOSPHOR display standard (src/PanelText.h, src/PanelFont.h): readable type, visible cuts, lossless wrapping.
#include "../src/PanelText.h"
#include "../src/Terminal.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
using namespace NH::Type;
static std::string squash(const std::string& s){std::string o;for(char c:s)if(c!=' ')o+=c;return o;}
static int ink(const Face& f,char c,int x,int y){const uint8_t* g=f.bits+glyph(c)*((f.w*f.h+1u)/2);const int p=y*f.w+x;return (g[p>>1]>>((p&1)?0:4))&15;}
static void rows(const Face& f,char c,int& top,int& bottom){top=f.h;bottom=-1;for(int y=0;y<f.h;++y)for(int x=0;x<f.w;++x)if(ink(f,c,x,y)>7){if(y<top)top=y;bottom=y;}}
static int differ(const Face& f,char a,char b){int n=0;for(int y=0;y<f.h;++y)for(int x=0;x<f.w;++x)n+=std::abs(ink(f,a,x,y)-ink(f,b,x,y));return n/15;}
int main(){
 // Release requirement: capitals of at least 15 px (1.65 mm) everywhere, twice that apart from the large face.
 assert(Body.cap>=15&&Term.cap>=15&&Hero.cap>=21);
 for(const Face& f:{Body,Wide,Title,Hero,Term}){
  int top,bottom;
  for(char c:{'H','E','T','8','5'}){rows(f,c,top,bottom);assert(top>=capTop(f)-1&&top<=capTop(f)+1&&bottom>=f.base-2&&bottom<=f.base);} // cap and base describe the drawn shapes
  for(int c=33;c<127;++c){rows(f,char(c),top,bottom);assert(bottom>=0);}                    // every printable character draws something
  for(char c:{LEFT_KEY,RIGHT_KEY,UP_KEY,DOWN_KEY,DEGREE}){rows(f,c,top,bottom);assert(bottom>=0);}
  // No letter is wider than its cell, so 23 of any of them fit; digits share one width, so a live value stands still.
  for(int c=32;c<128;++c)assert(f.adv[c-32]>0&&f.adv[c-32]<=f.w);
  for(char c='0';c<='9';++c)assert(f.adv[c-32]==f.adv['0'-32]);
  for(int c=33;c<127;++c)for(int y=0;y<f.h;++y)for(int x=f.adv[c-32]+1;x<f.w;++x)assert(!ink(f,char(c),x,y)); // and none leans on the next
  // Characters that are easily confused in addresses, keys and frequencies stay clearly apart.
  for(const char* p:{"0O","0D","1l","1I","lI","5S","8B","2Z","6b","9g","uv","rn","cl","0Q","VY","69","38"})assert(differ(f,p[0],p[1])>=8);
 }
 assert(glyph(' ')==0&&glyph('~')==94&&glyph('\x7f')==95&&glyph('\1')==96&&glyph('\4')==99&&glyph('\n')==glyph('?')&&glyph(char(200))==glyph('?'));
 // The scrollback views hold exactly what the Terminal and the panels draw.
 assert(NH::LargeScrollback::COLS==COLS&&NH::LargeScrollback::VIEW==TERM_ROWS);
 assert(NH::PanelScrollback::COLS==COLS&&NH::PanelScrollback::VIEW==ROWS);
 // A cut is always visible.
 char b[COLS+2];const char* wide="1234567890123456789012345";
 assert(fit("ENTER ARM",b,COLS)==9&&!strcmp(b,"ENTER ARM"));
 assert(fit("12345678901234567890123",b,COLS)==23&&b[22]=='3');
 assert(fit(wide,b,COLS)==23&&b[22]=='~'&&!b[23]);
 assert(fit("ABC",b,0)==0&&!b[0]);assert(fit(nullptr,b,COLS)==0&&!b[0]);
 // Wrapping: breaks at spaces, never exceeds the width, loses nothing while the text can fit.
 char r[8][COLS+1];
 assert(wrap("",r,8)==0&&wrap(nullptr,r,8)==0&&wrap("X",r,0)==0);
 assert(wrap("HELD AFTER BROWNOUT: R RESUMES WI-FI",r,2)==2&&!strcmp(r[0],"HELD AFTER BROWNOUT: R")&&!strcmp(r[1],"RESUMES WI-FI"));
 assert(wrap("ev1-1a2b3c4d-0000002a-0007.csv",r,3)==2&&!strcmp(r[0],"ev1-1a2b3c4d-0000002a-")&&!strcmp(r[1],"0007.csv")); // a file name breaks after a dash
 assert(wrap("04:A1:B2:C3:D4:E5:F6:07:18:29",r,2)==2&&!strcmp(r[1],"07:18:29"));  // and a tag ID after a colon
 assert(wrap("ERR SX1262 INIT; CHECK CAP / REBOOT",r,2)==2);
 std::string longest(160,'x');for(size_t i=7;i<longest.size();i+=9)longest[i]=' ';
 for(const std::string& s:{std::string("one"),std::string("Copy that. Tide gate is open and the relay on the pier is back on battery."),longest,std::string(160,'m'),std::string(COLS*8,'m')}){
  unsigned n=wrap(s.c_str(),r,8);assert(n&&n<=8);std::string all;for(unsigned i=0;i<n;++i){assert(strlen(r[i])<=COLS);all+=r[i];}
  assert(squash(all)==squash(s));   // a 160-character MeshCore message always fits eight rows
 }
 unsigned n=wrap(std::string(COLS*8+1,'m').c_str(),r,8);assert(n==8&&r[7][COLS-1]=='~');
 // A 56-character radio draft always fits the three rows of the TEXT page, whatever its spacing.
 for(unsigned mask=0;mask<4096;++mask){std::string d;for(unsigned i=0;i<56;++i)d+=((mask>>(i%12))&1)&&i%3==0?' ':'w';char t[3][COLS+1];const unsigned k=wrap(d.c_str(),t,3);std::string all;for(unsigned i=0;i<k;++i)all+=t[i];assert(squash(all)==squash(d));}
 for(unsigned sel=0;sel<12;++sel)assert(pageOf(sel)<=sel&&sel-pageOf(sel)<ROWS&&pageOf(sel)%ROWS==0);
 puts("PASS display standard: 15 px capitals, distinct glyphs, visible cuts, lossless wrapping");
}
