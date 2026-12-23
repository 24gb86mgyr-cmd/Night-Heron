#pragma once
// Drawing primitives shared by every PHOSPHOR screen. main.cpp includes this once, in its display
// section. Geometry and type sizes live in PanelText.h.
//
// The look is the 14 December one: a dark plate with a green name, a pink stroke under it and an amber
// counter, full-color neon signs, thin round letters. The letters are now 15 px tall, with a faint halo that
// always leaves them 4.5:1 contrast; tests/screens measures that on every screen.
//
// A screen calls screen(id), then header / hero / rows / footer, then done(). Text is painted in
// opaque strips, so a live value is overwritten in place: the panel is cleared only when the screen
// changes, and values that update every second do not blink.
#ifndef NH_TEXT_PROBE
#define NH_TEXT_PROBE(face,x,y,s,n,fg,bg,rows) ((void)0)  // tests/screens records what was drawn; called just after
#endif
namespace Console {
// The palette of 14 December, quantized to the native RGB565 panel.
constexpr uint16_t rgb565(unsigned r,unsigned g,unsigned b){return uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3));}
constexpr uint16_t BG=0,IVORY=rgb565(237,246,252),MUTED=rgb565(166,188,205);
constexpr uint16_t AMBER=rgb565(255,191,80),SIGNAL=rgb565(75,255,155),RED=NHLab::DANGER,VIOLET=rgb565(91,210,255),NEON=rgb565(245,86,235);
constexpr uint16_t PLATE=rgb565(20,38,60),PAPER=rgb565(16,30,46),ACTIVE=rgb565(28,58,77),RULE=rgb565(41,71,93),MARK=rgb565(82,108,128);
using NH::Type::L;using NH::Type::HL;

static uint16_t blend(uint16_t f,uint16_t b,unsigned a){
 const unsigned i=15-a;
 return uint16_t((((b>>11)*i+(f>>11)*a+7)/15)<<11|(((b>>5&63)*i+(f>>5&63)*a+7)/15)<<5|((b&31)*i+(f&31)*a+7)/15);
}
constexpr uint16_t mix(uint16_t f,uint16_t b,unsigned a){ // a of 256
 return uint16_t((((b>>11)*(256-a)+(f>>11)*a+128)>>8)<<11|(((b>>5&63)*(256-a)+(f>>5&63)*a+128)>>8)<<5|((b&31)*(256-a)+(f&31)*a+128)>>8);
}
static bool glow=true;                              // SETTINGS / Neon glow
// One run of text in a strip, and the color it glows in.
struct Ink{const char* s;size_t n;int x;uint16_t c,halo;};
constexpr int HALO=3;constexpr unsigned HALO_MOST=58; // how far it reaches, and how bright it gets, of 256
// Paints one opaque strip: background, halo and letters in a single pass, so nothing flickers.
// ty is the top of the glyph boxes; a strip shorter than the box trims it.
static void strip(const NH::Type::Face& f,int x0,int y,int w,int h,int ty,const Ink* ink,unsigned inks,uint16_t bg=BG){
 constexpr int W=NH::Type::W,SPAN=2*HALO+1;constexpr uint8_t bell[SPAN]={1,2,3,4,3,2,1}; // sums to 16
 static uint8_t sharp[SPAN][W],soft[SPAN][W],who[W];static uint16_t line[W];
 const unsigned size=(f.w*f.h+1u)/2;
 memset(who,0,sizeof who);
 for(int out=HALO;out>=0;out-=HALO)for(unsigned k=0;k<inks;++k)if(ink[k].n){ // halos first, then the letters' own ground
  int a=ink[k].x-out,b=ink[k].x+NH::Type::wide(f,ink[k].s,ink[k].n)+out;if(a<x0)a=x0;if(b>x0+w)b=x0+w;for(int x=a;x<b;++x)who[x]=uint8_t(k+1);}
 auto load=[&](int g){ // glyph row g, and the same row blurred sideways
  uint8_t* s=sharp[unsigned(g+SPAN)%SPAN];uint8_t* o=soft[unsigned(g+SPAN)%SPAN];memset(s,0,W);memset(o,0,W);if(g<0||g>=f.h)return;
  for(unsigned k=0;k<inks;++k){int at=ink[k].x;for(size_t i=0;i<ink[k].n;++i){const unsigned c=NH::Type::glyph(ink[k].s[i]);const uint8_t* bits=f.bits+c*size;
   for(int q=0;q<f.w;++q){const int p=g*f.w+q,x=at+q;const uint8_t v=(bits[p>>1]>>((p&1)?0:4))&15;if(v&&x>=0&&x<W&&v>s[x])s[x]=v;}at+=f.adv[c];}}
  for(int x=x0;x<x0+w;++x)if(who[x]){unsigned v=0;for(int k=-HALO;k<=HALO;++k)if(x+k>=0&&x+k<W)v+=bell[k+HALO]*s[x+k];o[x]=uint8_t(v);}
 };
 auto& d=M5Cardputer.Display;d.startWrite();
 for(int g=y-ty-HALO;g<y-ty+HALO;++g)load(g);
 for(int j=0;j<h;++j){
  const int g=y+j-ty;load(g+HALO);const uint8_t* s=sharp[unsigned(g+SPAN)%SPAN];
  for(int x=x0;x<x0+w;++x){
   const unsigned k=who[x];uint16_t c=bg;
   if(k){
    const unsigned a=s[x];
    if(glow&&a<15){unsigned v=0;for(int r=-HALO;r<=HALO;++r)v+=bell[r+HALO]*soft[unsigned(g+r+SPAN)%SPAN][x];v>>=6;if(v)c=mix(ink[k-1].halo,bg,v>HALO_MOST?HALO_MOST:v);}
    if(a==15){const uint8_t* up=sharp[unsigned(g-1+SPAN)%SPAN];const uint8_t* dn=sharp[unsigned(g+1+SPAN)%SPAN]; // the core of a tube 3 px thick burns white
     c=glow&&f.h>21&&x>0&&x+1<W&&s[x-1]>11&&s[x+1]>11&&up[x]>11&&dn[x]>11?mix(IVORY,ink[k-1].c,140):ink[k-1].c;}
    else if(a)c=blend(ink[k-1].c,c,a);
   }
   line[x]=c;
  }
  d.pushImage(x0,y+j,w,1,reinterpret_cast<const lgfx::rgb565_t*>(line+x0));
 }
 d.endWrite();
 for(unsigned k=0;k<inks;++k)if(ink[k].n)NH_TEXT_PROBE(f,ink[k].x,ty,ink[k].s,ink[k].n,ink[k].c,bg,y+h-ty<f.h?y+h-ty:f.h);
}
// One run of text in its own strip. rows trims the strip where a row is shorter than the glyph box.
static int put(const NH::Type::Face& f,int x,int y,const char* s,size_t n,uint16_t fg,uint16_t bg,int rows=255){
 if(!n)return x;const Ink k{s,n,x,fg,fg};const int w=NH::Type::wide(f,s,n);strip(f,x,y,w,rows<f.h?rows:f.h,y,&k,1,bg);return x+w;
}
constexpr int RIGHT_EDGE=NH::Type::LEFT+int(NH::Type::COLS)*NH::Type::Body.w; // where right-aligned text ends

// ---- toast: a visible answer to every key that cannot act, and to every result worth reading ----
constexpr uint32_t TOAST_MS=3000;
static char toastText[2*NH::Type::COLS+1]{},toastLine[2][NH::Type::COLS+1]{};static uint32_t toastAt=0;static bool toastOn=false,toastPainted=false;
static uint8_t toastRows=0;static int toastTop=0;   // rows of the toast; where the painted one starts, 0 when none is
static void toast(const char* s){if(!s||!*s)return;snprintf(toastText,sizeof toastText,"%s",s);toastRows=uint8_t(NH::Type::wrap(toastText,toastLine,2));toastOn=true;toastPainted=false;toastAt=millis();dirty=true;}
static void toastEnd(){if(toastOn){toastOn=false;dirty=true;}}
static void toastTick(uint32_t now){if(toastOn&&uint32_t(now-toastAt)>=TOAST_MS)toastEnd();}

// ---- frame ----
struct Frame{uint32_t page=0;uint8_t card=0,cards=0,used=0,was=0,marks=0,mark=0;int8_t layout=-1;bool hero=false,once=false;uint8_t kind[NH::Type::ROWS]{};uint8_t shownMarks=0,shownMark=255;};
static Frame frame;
static uint8_t cardSel=0;           // which card of the current page is shown (UP/DOWN)
static uint8_t cardCount=1;         // cards the last drawn page had
static bool drawAgain=false;        // the page lost cards while its last one was open
static void invalidate(){frame.page=0;}
static void screen(uint32_t page,uint8_t brightness=0){
 auto& d=M5Cardputer.Display;d.setBrightness(brightness?brightness:activeBrightness());
 if(page!=frame.page)cardSel=0;
 if(page!=frame.page||cardSel!=frame.card){d.fillScreen(BG);frame=Frame{};frame.page=page;frame.card=cardSel;toastPainted=false;toastTop=0;}
 else if(toastTop&&!(toastOn&&toastPainted)){ // that toast is over: give back only the strip it covered
  if(toastTop<NH::Type::FOOT_TOP){M5Cardputer.Display.fillRect(0,toastTop,NH::Type::W,NH::Type::FOOT_TOP-toastTop,BG);frame.kind[(frame.layout==1?NH::Type::UNDER_ROWS:NH::Type::ROWS)-1]=0;frame.shownMarks=0;frame.shownMark=255;frame.once=false;}
  toastTop=0;
 }
 frame.used=frame.cards=frame.marks=frame.mark=0;frame.hero=false;
}
// Pages with more facts than four rows are split into cards: if(card()){...draw it...}
static bool card(){return frame.cards++==cardSel;}
static void layout(){
 const int8_t want=frame.hero?1:0;if(frame.layout==want)return;
 if(frame.layout>=0)M5Cardputer.Display.fillRect(0,NH::Type::ROW_TOP,NH::Type::BODY_W,NH::Type::FOOT_TOP-NH::Type::ROW_TOP,BG);
 frame.layout=want;frame.was=0;memset(frame.kind,0,sizeof frame.kind);
}
struct Band{int y,h,text;};
static Band band(unsigned i){
 using namespace NH::Type;
 return frame.hero?Band{UNDER_TOP+int(i)*UNDER_H,UNDER_H,UNDER_TEXT}:Band{ROW_TOP+int(i)*ROW_H,ROW_H,ROW_TEXT};
}
static bool claim(unsigned i,uint8_t kind){
 layout();const unsigned rows=frame.hero?NH::Type::UNDER_ROWS:NH::Type::ROWS;if(i>=rows)return false;
 if(toastOn&&toastRows>1&&i+1==rows){frame.used|=uint8_t(1u<<i);frame.kind[i]=0;return false;} // under a two-row toast
 if(frame.kind[i]!=kind){const Band b=band(i);if(frame.kind[i]||kind>1)M5Cardputer.Display.fillRect(0,b.y,NH::Type::BODY_W,b.h,BG);frame.kind[i]=kind;}
 frame.used|=uint8_t(1u<<i);return true;
}
// One full-width row: text on the left, text on the right. On AMBER it is the selected row: a lit plate with a
// pink stroke at its edge and its value in amber. Any other background is solid.
static void row(unsigned i,Ink a,Ink b,uint16_t bg){
 using namespace NH::Type;const Band w=band(i);const Ink k[2]={a,b};strip(Body,0,w.y,BODY_W,w.h,w.y+w.text,k,2,bg);if(bg==ACTIVE)M5Cardputer.Display.fillRect(0,w.y,3,w.h,NEON);
}
static bool paint(unsigned i,const char* l,uint16_t lc,const char* r="",uint16_t rc=0,uint16_t bg=BG){
 using namespace NH::Type;if(!claim(i,1))return false;
 char a[COLS+1],b[COLS+1];const size_t nb=fit(r,b,COLS),na=fit(l,a,nb?(nb+1<COLS?COLS-nb-1:0):COLS);const bool chosen=bg==AMBER;
 if(chosen){lc=IVORY;rc=AMBER;bg=ACTIVE;}
 row(i,{a,na,LEFT,lc,lc==BG?bg:lc},{b,nb,RIGHT_EDGE-wide(Body,b,nb),rc,rc==BG?bg:rc},bg);return true;
}
// Literals wider than the panel do not compile; wrap the branches of a ?: in L().
template<size_t N> static void text(unsigned i,const char (&s)[N],uint16_t c=IVORY){paint(i,L(s),c);}
template<size_t N> static void text(unsigned i,char (&s)[N],uint16_t c=IVORY){paint(i,s,c);}
template<class T,std::enable_if_t<std::is_pointer<T>::value,int> =0> static void text(unsigned i,const T& s,uint16_t c=IVORY){paint(i,s,c);}
// Label and value. The value always wins: a label is cut before a value is.
template<size_t N> static void fact(unsigned i,const char (&label)[N],const char* value,uint16_t c=IVORY){static_assert(N-1<=16,"label leaves no room for its value");paint(i,label,MUTED,value,c);}
template<size_t N> static void fact(unsigned i,const char (&label)[N],unsigned long value,uint16_t c=IVORY){char b[12];snprintf(b,sizeof b,"%lu",value);fact(i,label,b,c);}
// A counter that shares its row: 9999, then 10k.
static const char* compact(unsigned long n,char* b,size_t cap,unsigned long most=9999){snprintf(b,cap,n>most?"%luk":"%lu",n>most?n/1000:n);return b;}
// The current selection (AMBER, a lit plate) or a state that must not be missed (RED, solid with dark text).
static void bar(unsigned i,const char* l,const char* r="",uint16_t color=AMBER){paint(i,l,BG,r,BG,color);}
// An editable field: its value sits in a box. Selected, the whole row is lit and the value turns amber.
static void choice(unsigned i,const char* label,const char* value,bool selected){
 using namespace NH::Type;size_t n=strlen(value);if(n>COLS)n=COLS;const Band w=band(i);const int bw=wide(Body,value,n),x=RIGHT_EDGE-bw;
 if(selected){paint(i,label,BG,value,BG,AMBER);return;}
 if(paint(i,label,MUTED,value,IVORY))M5Cardputer.Display.drawRect(x-3,w.y+1,bw+5,w.h-2,RULE);
}
// The outline of a text field that takes typing. Call it after the row below: its lower edge sits just
// inside that row, clear of tails and the cursor.
static void entryBox(unsigned i,unsigned rows){const Band a=band(i),b=band(i+rows-1);M5Cardputer.Display.drawRect(0,a.y,NH::Type::BODY_W,b.y+b.h-a.y+1,VIOLET);}
// Long text over up to max rows; returns the rows used.
static unsigned paragraph(unsigned i,const char* s,unsigned max,uint16_t c=IVORY,uint16_t bg=BG){
 char rows[NH::Type::ROWS][NH::Type::COLS+1];if(max>NH::Type::ROWS)max=NH::Type::ROWS;
 const unsigned n=NH::Type::wrap(s,rows,max);for(unsigned k=0;k<n;++k)paint(i+k,rows[k],c,"",0,bg);return n;
}
// Lit segments with a bright core, over dark ones.
static void segmentMeter(int x,int y,int w,int h,unsigned segments,int percent,uint16_t color,uint16_t off=RULE){
 auto& d=M5Cardputer.Display;if(!segments||w<int(segments)*2||h<=0)return;d.startWrite();
 for(int r=0;r<h;++r){
  const int e=r<h-1-r?r:h-1-r;const uint16_t on=!e?mix(color,BG,150):2*e>=h-3?mix(IVORY,color,110):color;
  for(unsigned j=0;j<segments;++j){const int left=x+int(j)*w/int(segments),right=x+int(j+1)*w/int(segments)-2,fill=NHPanel::segmentFill(percent,j,segments,right-left);
   if(fill>0)d.fillRect(left,y+r,fill,1,on);if(fill<right-left)d.fillRect(left+fill,y+r,right-left-fill,1,off);}
 }
 d.endWrite();
}
static void meter(unsigned i,int percent,uint16_t color){if(!claim(i,2))return;const Band w=band(i);segmentMeter(NH::Type::LEFT,w.y+5,232,w.h-11,16,percent,color);}
// The one large value of a screen. cols limits how much of the line it owns.
static void hero(const char* s,uint16_t c,size_t cols=NH::Type::HERO_COLS){
 using namespace NH::Type;frame.hero=true;layout();char b[HERO_COLS+1];const Ink k{b,fit(s,b,cols),LEFT,c,c};
 strip(Hero,0,HERO_TOP,cols>=HERO_COLS?BODY_W:LEFT+int(cols)*Hero.w,HERO_H,HERO_TOP+HERO_TEXT,&k,1);
}
// A second large value; takes the place of the first two rows under the first.
static void hero2(const char* s,uint16_t c){
 using namespace NH::Type;frame.hero=true;if(!claim(0,3)||!claim(1,3))return;char b[HERO_COLS+1];const Ink k{b,fit(s,b,HERO_COLS),LEFT,c,c};
 strip(Hero,0,UNDER_TOP+4,BODY_W,Hero.h+4,UNDER_TOP+6,&k,1);
}
// The plate: a green name with a pink stroke under it, and what is on the right in amber.
static void plate(const NH::Type::Face& f,const Ink* k,unsigned n,int from,int to,uint16_t bg=PLATE,uint16_t stroke=NEON){
 using namespace NH::Type;strip(f,0,0,W,HEAD_H-1,HEAD_Y,k,n,bg);auto& d=M5Cardputer.Display;
 for(int y=HEAD_H-1;y<=HEAD_H;++y){const uint16_t c=y==HEAD_H?RULE:bg;if(from)d.drawFastHLine(0,y,from,c);d.drawFastHLine(from,y,to-from,stroke);d.drawFastHLine(to,y,W-to,c);}
}
static void header(const char* title,const char* right,uint16_t rc=AMBER,uint16_t bg=PLATE,uint16_t tc=SIGNAL){
 using namespace NH::Type;char a[COLS+1],b[COLS+1];const size_t nb=fit(right,b,COLS),na=fit(title,a,nb?COLS-nb-1:COLS); // an AMBER title is an action that waits for a yes
 const Face& f=int(na+nb+1)*Wide.w<=RIGHT_EDGE-LEFT?Wide:Body;
 const int wa=wide(f,a,na);const Ink k[2]={{a,na,LEFT,tc,tc},{b,nb,RIGHT_EDGE-wide(f,b,nb),rc,rc}};plate(f,k,2,0,LEFT+wa+2,bg,tc==AMBER?AMBER:NEON);
}
// A plate with two tabs; the pink stroke is under the open one. The dot repeats the state color.
static void tabs(const char* a,const char* b,bool second,uint16_t dot){
 using namespace NH::Type;Ink k[2];int x=LEFT,from=0,to=0;
 for(int i=0;i<2;++i){const char* s=i?b:a;const bool on=(i==1)==second;const size_t n=strlen(s);const int w=wide(Wide,s,n);k[i]={s,n,x,on?SIGNAL:MUTED,on?SIGNAL:PLATE};if(on){from=x==LEFT?0:x-2;to=x+w+2;}x+=w+16;}
 plate(Wide,k,2,from,to);M5Cardputer.Display.fillCircle(W-12,HEAD_H/2-1,5,dot);
}
// At most two hints: the main action on the left, one more on the right. Everything else is under H.
constexpr int HINT_GAP=6;static uint16_t footPlate=PAPER; // the home screen has none
static void hints(const char* k1,const char* a1,const char* k2,const char* a2,uint16_t c2=IVORY){
 using namespace NH::Type;if(toastOn)return;const size_t n1=strlen(k1),n2=strlen(a1),n3=strlen(k2),n4=strlen(a2);
 const Face& f=int(n1+n2+n3+n4+1)*Wide.w+2*HINT_GAP<=RIGHT_EDGE-LEFT?Wide:Body;const int at4=RIGHT_EDGE-wide(f,a2,n4),at3=at4-(n3?wide(f,k2,n3)+HINT_GAP:0);const uint16_t bg=footPlate;
 const Ink k[4]={{k1,n1,LEFT,SIGNAL,SIGNAL},{a1,n2,LEFT+wide(f,k1,n1)+HINT_GAP,IVORY,IVORY},{k2,n3,at3,SIGNAL,SIGNAL},{a2,n4,at4,c2,c2}};
 M5Cardputer.Display.drawFastHLine(0,FOOT_TOP,W,bg==BG?BG:RULE);strip(f,0,FOOT_Y,W,H-FOOT_Y,FOOT_Y,k,4,bg);
}
template<size_t A,size_t B,size_t C,size_t D> static void footer(const char (&k1)[A],const char (&a1)[B],const char (&k2)[C],const char (&a2)[D]){static_assert(A+B+C+D-4<=20,"footer hints are too long");hints(k1,a1,k2,a2);}
template<size_t A,size_t B> static void footer(const char (&k)[A],const char (&a)[B]){static_assert(A+B-2<=21,"footer hint is too long");hints(k,a,"","");}
// The right side is a state, not a key.
static void footerState(const char* k,const char* a,const char* state,uint16_t c){hints(k,a,"",state,c);}

// Page marks on the right edge: where this card or list page sits among the others.
static void pages(unsigned count,unsigned current){frame.marks=uint8_t(count>12?12:count);frame.mark=uint8_t(count>12?current*12/count:current);}
static void drawMarks(){
 using namespace NH::Type;auto& d=M5Cardputer.Display;const int top=ROW_TOP+2,span=FOOT_TOP-4-top,n=frame.marks;
 if(n==frame.shownMarks&&frame.mark==frame.shownMark)return;
 if(n!=frame.shownMarks)M5Cardputer.Display.fillRect(BODY_W,ROW_TOP,W-BODY_W,FOOT_TOP-ROW_TOP,BG);
 frame.shownMarks=uint8_t(n);frame.shownMark=frame.mark;if(n<2)return;
 for(int i=0;i<n;++i){const int a=top+i*(span+2)/n,b=top+(i+1)*(span+2)/n-2;d.fillRect(BODY_W+1,a,3,b-a,i==frame.mark?NEON:MARK);}
}
// Painted once, over the footer and, when it needs two rows, the last text row.
static void drawToast(){
 using namespace NH::Type;if(toastPainted||!toastRows)return;const bool two=toastRows>1;const Band b=band((frame.hero?UNDER_ROWS:ROWS)-1);
 toastTop=two?b.y:FOOT_TOP;Ink k{toastLine[0],strlen(toastLine[0]),LEFT,AMBER,AMBER};auto& d=M5Cardputer.Display;
 if(two)strip(Body,0,b.y,W,FOOT_TOP-b.y,b.y+b.text,&k,1,ACTIVE);else d.drawFastHLine(0,FOOT_TOP,W,ACTIVE);
 if(two)d.drawFastHLine(0,FOOT_TOP,W,ACTIVE);
 k.s=toastLine[two];k.n=strlen(k.s);strip(Body,0,FOOT_Y,W,H-FOOT_Y,FOOT_Y,&k,1,ACTIVE);d.fillRect(0,toastTop,3,H-toastTop,NEON);toastPainted=true;
}
static void done(){
 for(unsigned i=0;i<NH::Type::ROWS;++i)if((frame.was&~frame.used)>>i&1){const Band b=band(i);M5Cardputer.Display.fillRect(0,b.y,NH::Type::BODY_W,b.h,BG);frame.kind[i]=0;}
 frame.was=frame.used;cardCount=frame.cards?frame.cards:1;
 if(cardSel>=cardCount){cardSel=uint8_t(cardCount-1);drawAgain=true;}
 if(frame.cards>1)pages(frame.cards,cardSel);
 drawMarks();if(toastOn)drawToast();
}

// A key or short word, and what it does, in two columns.
constexpr int KEY_COLS=8;
static void pair(unsigned i,const char* key,const char* what,bool chosen=false){
 using namespace NH::Type;if(!claim(i,1))return;row(i,{key,strlen(key),LEFT,AMBER,AMBER},{what,strlen(what),LEFT+KEY_COLS*Body.w,IVORY,IVORY},chosen?ACTIVE:BG);
}

// ---- the dropdown menu: every action of the current screen, scrolled with the arrows ----
// Each screen still lists its keys in a KeyHelp table (below, in PanelScreens.h). The menu is built
// from that table at open time: it keeps the real actions, shows each one's hotkey, and runs the
// chosen one through the same handler the hotkey would. Navigation-only rows (arrows, ESC, USB, Fn+)
// are left out, so the menu is a list of things you can do, not a key legend.
struct KeyHelp{const char* key;const char* act;};
template<size_t N> constexpr bool helpFits(const KeyHelp (&k)[N]){for(size_t i=0;i<N;++i){size_t a=0,b=0;while(k[i].key[a])++a;while(k[i].act[b])++b;if(a>7||b>15)return false;}return true;}
struct HelpList{const char* title;const KeyHelp* keys;unsigned n;};
static bool helpOpen=false;        // the dropdown menu is open
static uint8_t menuSel=0;
static const char* menuTitle="";
struct MenuItem{const char* label;const char* keyName;char c;bool enter;bool send;};
static MenuItem menuItems[24];static unsigned menuCount=0;
inline bool menuNav(const char* key){
 if((unsigned char)key[0]>=1&&(unsigned char)key[0]<=4)return true;      // \1..\4 arrow glyphs
 return !strcmp(key,"ESC")||!strcmp(key,"USB")||!strncmp(key,"Fn+",3)||!strcmp(key,"1 to 8");
}
inline void menuFromList(const HelpList& h){
 menuCount=0;menuTitle=h.title;
 for(unsigned i=0;i<h.n&&menuCount<24;++i){
  const char* key=h.keys[i].key;if(menuNav(key))continue;
  MenuItem m{h.keys[i].act,key,0,false,false};
  if(!strcmp(key,"ENTER"))m.enter=true;
  else if(!strcmp(key,"Y")){m.c='Y';m.send=true;}
  else if(key[0]&&!key[1])m.c=char(key[0]>='a'&&key[0]<='z'?key[0]-32:key[0]);
  else continue;                                                         // anything else we can't run
  menuItems[menuCount++]=m;
 }
 if(menuSel>=menuCount)menuSel=0;
}
inline void menuCarousel(){
 static constexpr struct{const char* label;char c;} cards[]={
  {"TERMINAL",'1'},{"WEXP / C5",'2'},{"NFC",'3'},{"LORA / GNSS",'4'},{"BLUETOOTH",'5'},
  {"SYSTEM",'6'},{"NETWORK",'7'},{"SETTINGS",'8'},{"ZIGBEE/THREAD",'9'},{"MESHCORE",'0'},
  {"DICTIONARY",'D'},{"GNSS",'G'},{"ADVian SSH",'A'}};
 menuCount=0;menuTitle="NIGHT HERON";
 for(const auto& e:cards)if(menuCount<24)menuItems[menuCount++]=MenuItem{e.label,"",e.c,false,false};
 if(menuSel>=menuCount)menuSel=0;
}
static void menuScreen(){
 using namespace NH::Type;
 screen(0xE0000000u|unsigned(menuSel&0xFF));header(menuTitle,"MENU");
 const unsigned per=ROWS,first=(menuSel/per)*per;char one[2];
 for(unsigned i=0;i<per&&first+i<menuCount;++i){
  const auto& m=menuItems[first+i];const char* kb=m.keyName[0]?m.keyName:(one[0]=m.c,one[1]=0,one);
  if(first+i==menuSel)paint(i,m.label,BG,kb,BG,AMBER);                   // the lit row
  else paint(i,m.label,IVORY,kb,AMBER);
 }
 pages((menuCount+per-1)/per,first/per);
 footer("ENTER","DO IT","ESC","CLOSE");
 done();
}
}
