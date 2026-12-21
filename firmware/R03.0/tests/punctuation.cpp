// Terminal punctuation on the Cardputer ADV: , . ; / (and shifted < > : ?) are printed arrows.
// Pins the single decision main.cpp's keyboardTick makes (NH::arrowIntent) and the KEYTRACE
// TCA8418 inverse (NH::tcaFromLogical) against M5Cardputer 1.1.1's own remap().
#include "../src/Navigation.h"
#include "../src/Terminal.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace NH;

// Copy of M5Cardputer 1.1.1 TCA8418KeyboardReader: event decode + remap(), verbatim arithmetic.
static void libraryRemap(int code,int& x,int& y){
 unsigned buffer=unsigned(code)&0x7F;buffer--;int row=int(buffer/10),col=int(buffer%10);
 int c=row*2;if(col>3)c++;int r=(col+4)%4;x=c;y=r;
}

// The shared 1.1.1 key table rows that hold the printed-arrow keys.
static const char base[4][14]={
 {'`','1','2','3','4','5','6','7','8','9','0','-','=',0},
 {0,'q','w','e','r','t','y','u','i','o','p','[',']','\\'},
 {0,0,'a','s','d','f','g','h','j','k','l',';','\'',0},
 {0,0,0,'z','x','c','v','b','n','m',',','.','/',' '}};
static const char shifted[4][14]={
 {'~','!','@','#','$','%','^','&','*','(',')','_','+',0},
 {0,'Q','W','E','R','T','Y','U','I','O','P','{','}','|'},
 {0,0,'A','S','D','F','G','H','J','K','L',':','"',0},
 {0,0,0,'Z','X','C','V','B','N','M','<','>','?',' '}};

// Mirror of keyboardTick's terminal path for one keypress: arrow decision first, then either
// navigation (history/cursor) or KeyboardLine::add(). Returns true if the key was typed.
static bool press(KeyboardLine& line,char c,bool fn,bool shift,bool typing){
 auto a=arrowIntent(c,fn,shift,false,typing);
 if(a.dy){if(a.dy<0)line.previous();else line.next();return false;}
 if(a.dx<0){line.left();return false;}
 if(a.dx>0){line.right();return false;}
 size_t before=line.n;line.add(c);return line.n==before+1;
}
static char shiftOf(char c){for(int y=0;y<4;y++)for(int x=0;x<14;x++)if(base[y][x]==c)return shifted[y][x];return 0;}
static void typeAll(KeyboardLine& line,const char* s){
 for(;*s;++s){char c=*s;bool shift=false;
  for(int y=0;y<4;y++)for(int x=0;x<14;x++)if(shifted[y][x]==c&&base[y][x]!=c){shift=true;}
  assert(press(line,c,false,shift,true));
 }
}

int main(){
 // 1. Inverse used by KEYTRACE is exact for all 56 TCA8418 positions of a 7x8 matrix.
 bool seen[4][14]{};
 for(int row=0;row<7;row++)for(int col=0;col<8;col++){
  int code=row*10+col+1,x,y;libraryRemap(code|0x80,x,y);assert(x>=0&&x<14&&y>=0&&y<4);
  assert(!seen[y][x]);seen[y][x]=true;
  TcaKey t{};assert(tcaFromLogical(x,y,t));assert(t.row==row&&t.col==col&&t.code==code);
 }
 for(auto& r:seen)for(bool b:r)assert(b);
 TcaKey off{};assert(!tcaFromLogical(14,0,off)&&!tcaFromLogical(0,4,off)&&!tcaFromLogical(-1,0,off));
 // The period lives at logical (11,3) = TCA8418 row 5 / col 7 / event 58.
 TcaKey dot{};assert(tcaFromLogical(11,3,dot)&&dot.row==5&&dot.col==7&&dot.code==58&&base[3][11]=='.');
 assert(shiftOf('.')=='>'&&shiftOf(';')==':');

 // 2. Truth table for the four dual-purpose keys, bare and shifted.
 const char keys[]={',','.',';','/','<','>',':','?'};
 for(char c:keys){
  Arrow arrow=arrowFor(c);assert(arrow.dx||arrow.dy);
  for(int fn=0;fn<2;fn++)for(int shift=0;shift<2;shift++)for(int ctrl=0;ctrl<2;ctrl++)for(int typing=0;typing<2;typing++){
   Arrow a=arrowIntent(c,fn,shift,ctrl,typing);
   bool move=fn||(!typing&&!shift&&!ctrl);
   if(move)assert(a.dx==arrow.dx&&a.dy==arrow.dy);else assert(!a.dx&&!a.dy);
  }
  // Typing context: bare and shifted keys type; Fn still navigates.
  Arrow t=arrowIntent(c,false,false,false,true);assert(!t.dx&&!t.dy);
  Arrow f=arrowIntent(c,true,false,false,true);assert(f.dx==arrow.dx&&f.dy==arrow.dy);
  // Carousel/list context: bare key still navigates there.
  Arrow n=arrowIntent(c,false,false,false,false);assert(n.dx==arrow.dx&&n.dy==arrow.dy);
 }
 for(char c='a';c<='z';c++){for(int fn=0;fn<2;fn++)for(int typing=0;typing<2;typing++){Arrow a=arrowIntent(c,fn,false,false,typing);assert(!a.dx&&!a.dy);}}

 // 3. Acceptance strings through the terminal path, one press each.
 KeyboardLine line;
 typeAll(line,"C5 PING 10.0.0.92");assert(!strcmp(line.draft,"C5 PING 10.0.0.92"));
 line.reset();typeAll(line,"10.0.0.190:8788");assert(!strcmp(line.draft,"10.0.0.190:8788"));
 line.reset();typeAll(line,", . ; / < > : ?");assert(!strcmp(line.draft,", . ; / < > : ?"));
 // Each key consumed exactly once: one press grows the draft by exactly one character.
 line.reset();for(char c:keys){size_t n=line.n;assert(press(line,c,false,c!=','&&c!='.'&&c!=';'&&c!='/',true));assert(line.n==n+1);}

 // 4. Fn keeps history and cursor movement inside the terminal.
 line.clear();typeAll(line,"PING");line.remember();typeAll(line,"VERSION");line.remember();
 typeAll(line,"10.0");
 assert(!press(line,';',true,false,true));assert(!strcmp(line.draft,"VERSION"));
 assert(!press(line,';',true,false,true));assert(!strcmp(line.draft,"PING"));
 assert(!press(line,'.',true,false,true));assert(!strcmp(line.draft,"VERSION"));
 assert(!press(line,'.',true,false,true));assert(!strcmp(line.draft,"10.0"));
 assert(!press(line,',',true,false,true));assert(line.pos==3);
 assert(press(line,'.',false,false,true));assert(!strcmp(line.draft,"10..0"));
 assert(!press(line,'/',true,false,true));assert(line.pos==5);

 puts("Punctuation: TCA8418 inverse exact for 56 keys, arrowIntent truth table, 10.0.0.92 and 10.0.0.190:8788 typed, Fn history/cursor kept");
}
