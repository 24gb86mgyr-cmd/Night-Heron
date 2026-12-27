#pragma once
#include <stddef.h>
#include <string.h>
#include "PanelFont.h"
#include "SmallTerminalFont.h"
// PHOSPHOR display standard. Every screen is drawn on this grid; tests/panel_text.cpp pins it and
// tests/screens renders every screen and fails on cut, overlapping or undersized text.
//
// The 1.14" panel is 14.864 x 24.912 mm, 0.110 mm per pixel vertically. Comfortable text needs about
// 16-20 minutes of arc. The body face has 15 px capitals: 1.65 mm, 16' at 35 cm and 19' at 30 cm.
// (The original 5x7 font was 7.6' at 35 cm; an 8x16 or 8x12 cell gives about 11'.)
// That buys 23 columns and four rows, so a screen shows less at once and has more pages. Do not add
// a smaller size to fit more in: shorten the text or add a page.
namespace NH { namespace Type {
constexpr int W=240,H=135;
constexpr int LEFT=4;
constexpr size_t COLS=23,HERO_COLS=15;
constexpr int BODY_W=236;                                  // the last 4 px hold the page marks
constexpr int HEAD_H=21,HEAD_Y=2;                          // bar height, text cell top
constexpr int ROW_TOP=22,ROW_H=23,ROW_TEXT=2;constexpr unsigned ROWS=4;
constexpr int HERO_TOP=22,HERO_H=27,HERO_TEXT=1;           // one large value, then three rows
constexpr int UNDER_TOP=49,UNDER_H=22,UNDER_TEXT=1;constexpr unsigned UNDER_ROWS=3;
constexpr int FOOT_TOP=115,FOOT_Y=116;
constexpr int TERM_TOP=1,TERM_H=SmallTerm.h;constexpr unsigned TERM_ROWS=6,TERM_LINES=TERM_ROWS+1; // a console: seven lines, the last of them for the prompt
constexpr char LEFT_KEY='\1',RIGHT_KEY='\2',UP_KEY='\3',DOWN_KEY='\4',DEGREE='\x7f';

constexpr int capTop(const Face& f){return f.base-f.cap;}
static_assert(Body.cap>=15,"body capitals below 15 px are not readable at 35 cm on this panel");
static_assert(Title.cap>Body.cap&&int(HERO_COLS)*Title.w<=W,"a card name must fit");
static_assert(Hero.cap*2>=Body.cap*2+12,"the large face must be clearly larger than the body face");
static_assert(LEFT+int(COLS)*Body.w<=BODY_W&&LEFT+int(HERO_COLS)*Hero.w<=BODY_W,"columns must fit beside the page marks");
static_assert(ROW_TEXT+Body.h<=ROW_H&&UNDER_TEXT+Body.h<=UNDER_H,"a row must hold its descenders");
static_assert(ROW_H-Body.cap>=8&&UNDER_H-Body.cap>=7,"rows need air between capitals");
static_assert(HEAD_Y+Body.base<=HEAD_H&&ROW_TOP>=HEAD_H,"header text must sit inside its bar");
static_assert(ROW_TOP+int(ROWS)*ROW_H<=FOOT_TOP&&UNDER_TOP+int(UNDER_ROWS)*UNDER_H<=FOOT_TOP,"rows run into the footer");
static_assert(HERO_TOP+HERO_TEXT+Hero.base<=UNDER_TOP&&HERO_TOP+HERO_H<=UNDER_TOP,"the large value runs into the rows");
static_assert(FOOT_Y+Body.base+3<=H,"the footer needs room for tails such as Q and a comma");
static_assert(TERM_TOP+int(TERM_LINES)*TERM_H<=H&&TERM_H-SmallTerm.cap>=4&&SmallTerm.cap>=14&&LEFT+int(COLS)*SmallTerm.w<=W,"the console does not fit");

// A literal that is too wide fails the build instead of being cut on the device.
template<size_t N> constexpr const char* L(const char (&s)[N]){static_assert(N-1<=COLS,"text is wider than 23 columns");return s;}
template<size_t N> constexpr const char* HL(const char (&s)[N]){static_assert(N-1<=HERO_COLS,"large text is wider than 15 columns");return s;}

// Glyph index of a character; anything unknown shows as '?'.
constexpr unsigned glyph(char c){unsigned u=(unsigned char)c;return u>=32&&u<=127?u-32:u>=1&&u<=4?95+u:unsigned('?'-32);}

// Copy one row. Text that does not fit ends in '~', so a cut is visible, never silent.
// Letters keep their own widths, none wider than its cell: whatever fits in COLS columns fits on the panel.
inline int wide(const Face& f,const char* s,size_t n){int w=0;for(size_t i=0;i<n;++i)w+=f.adv[glyph(s[i])];return w;}
inline size_t fit(const char* s,char* out,size_t cols){
 size_t n=0;if(!s)s="";while(s[n]&&n<cols){out[n]=s[n];++n;}if(s[n]&&n)out[n-1]='~';out[n]=0;return n;
}
// Length of the first row of s when broken for cols columns: at a space, else after - / , ; or :, else
// mid-word. The caller skips spaces at the start of the next row.
inline size_t breakAt(const char* s,size_t left,size_t cols){
 if(left<=cols)return left;
 if(s[cols]==' ')return cols;
 for(size_t k=cols;k>cols/3;--k)if(s[k-1]==' ')return k;
 for(size_t k=cols;k>cols/3;--k)if(strchr("-/,;:",s[k-1]))return k;
 return cols;
}
// Split text over at most max rows. If tidy breaks would need more rows than there are, break
// mid-word instead, so nothing is lost while it can still fit. Returns the rows used; the last one
// ends in '~' if text remains.
inline unsigned wrap(const char* s,char (*rows)[COLS+1],unsigned max,size_t cols=COLS){
 if(!s||!*s||!max||!cols)return 0;
 if(cols>COLS)cols=COLS;
 for(int tidy=1;tidy>=0;--tidy){
  const char* p=s;unsigned used=0;
  while(*p&&used<max){
   size_t left=strlen(p),n=tidy?breakAt(p,left,cols):left<cols?left:cols;
   memcpy(rows[used],p,n);size_t e=n;while(e&&rows[used][e-1]==' ')--e;rows[used][e]=0;++used;
   p+=n;while(tidy&&*p==' ')++p;
  }
  if(!*p)return used;
  if(!tidy){size_t e=strlen(rows[max-1]);if(e<cols)rows[max-1][e++]='~';else rows[max-1][e-1]='~';rows[max-1][e]=0;return max;}
 }
 return 0;
}
// First item of the page that holds sel, so rows stay put while the selection moves within a page.
constexpr unsigned pageOf(unsigned sel,unsigned rows=ROWS){return sel/rows*rows;}
}}

