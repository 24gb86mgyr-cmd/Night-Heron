#pragma once
#include <stddef.h>
#include <string.h>
// PHOSPHOR type scale: one body face on one grid, so no screen can fall back to 6x8 text or crowd its
// rows. Free of Arduino and M5GFX so tests/panel_text.cpp can pin it; main.cpp draws with it.
//
// The 1.14" 240x135 panel is about 0.105 mm per pixel. The old 5x7 face gave 0.74 mm capitals with
// 1 px strokes. AsciiFont8x16 (already in the pinned M5GFX) gives 10 px / 1.05 mm capitals with 2 px
// strokes. The cost is 29 columns instead of 38, so text is written for 29 columns, not shrunk.
namespace NH { namespace Type {
constexpr int W=240,H=135;
constexpr int CELL_W=8,CELL_H=16;      // AsciiFont8x16 cell; every glyph's ink is inside rows 0-14
constexpr int CAP_TOP=2,CAP_H=10;      // capitals occupy rows 2-11
constexpr int INK_BOTTOM=14;           // lowest descender row (g j p q y)
constexpr int LEFT=4;
constexpr size_t COLS=29;
constexpr int PITCH=14;
constexpr int BODY_TOP=17;constexpr unsigned BODY_ROWS=7;  // under the header
constexpr int TAB_Y=17,TAB_RULE=32;
constexpr int TAB_TOP=33;constexpr unsigned TAB_ROWS=6;    // under the header and a tab bar
constexpr int FOOT_RULE=118,FOOT_TOP=119;
// Terminal: a denser 13 px pitch keeps 9 rows. The capitals still have 3 px between them.
constexpr int TERM_PITCH=13;constexpr unsigned TERM_ROWS=9;constexpr int TERM_RULE=119,TERM_PROMPT=120;

constexpr int bodyY(unsigned i){return BODY_TOP+int(i)*PITCH;}
constexpr int tabY(unsigned i){return TAB_TOP+int(i)*PITCH;}
constexpr size_t columns(int x){return x<0||x>=W?0:size_t((W-x)/CELL_W);}
static_assert(LEFT+int(COLS)*CELL_W<=W,"29 columns must fit the panel");
static_assert(PITCH>=CAP_H+4&&TERM_PITCH>=CAP_H+3,"rows need air between capitals");
static_assert(bodyY(BODY_ROWS-1)+INK_BOTTOM<FOOT_RULE,"last body row touches the footer rule");
static_assert(tabY(TAB_ROWS-1)+INK_BOTTOM<FOOT_RULE,"last tab-page row touches the footer rule");
static_assert(TAB_RULE<TAB_TOP+CAP_TOP,"tab rule touches the first row");
static_assert(FOOT_TOP+CELL_H<=H,"footer runs off the panel");
static_assert(int(TERM_ROWS-1)*TERM_PITCH+INK_BOTTOM<TERM_RULE&&TERM_PROMPT+INK_BOTTOM<H,"terminal rows collide");

// A literal that is too wide fails the build instead of being cut on the device.
template<size_t N> constexpr const char* L(const char (&s)[N]){static_assert(N-1<=COLS,"text is wider than 29 columns");return s;}

// Copy one row. Text that does not fit ends in '~', so a cut is visible, never silent.
inline size_t fit(const char* s,char* out,size_t cols){
 size_t n=0;if(!s)s="";while(s[n]&&n<cols){out[n]=s[n];++n;}if(s[n]&&n)out[n-1]='~';out[n]=0;return n;
}
// Split text over at most max rows of cols characters, breaking at spaces. If word breaks would need
// more rows than there are, break mid-word instead, so nothing is lost while it can still fit.
// rows is a char[max][COLS+1]. Returns the rows used; the last one ends in '~' if text remains.
inline unsigned wrap(const char* s,char (*rows)[COLS+1],unsigned max,size_t cols=COLS){
 if(!s||!*s||!max||!cols)return 0;if(cols>COLS)cols=COLS;
 for(int words=1;words>=0;--words){
  const char* p=s;unsigned used=0;
  while(*p&&used<max){
   size_t left=strlen(p),n=left<cols?left:cols;
   if(words&&left>cols&&p[n]!=' '){size_t k=n;while(k&&p[k-1]!=' ')--k;if(k)n=k;}
   memcpy(rows[used],p,n);size_t e=n;while(e&&rows[used][e-1]==' ')--e;rows[used][e]=0;++used;
   p+=n;while(words&&*p==' ')++p;
  }
  if(!*p)return used;
  if(!words){size_t e=strlen(rows[max-1]);if(e<cols)rows[max-1][e++]='~';else rows[max-1][e-1]='~';rows[max-1][e]=0;return max;}
 }
 return 0;
}
}}
