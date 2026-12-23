#pragma once
// Drawing primitives shared by every PHOSPHOR screen. main.cpp includes this once, in its display
// section. Geometry and type sizes live in PanelText.h.
//
// The look is a lit neon sign on a black field: colored tubes, a soft halo around every letter, no
// filled bars. The halo stays dark enough that each letter keeps 4.5:1 contrast against it, so the glow
// never costs legibility; tests/screens measures that on every screen.
//
// A screen calls screen(id), then header / hero / rows / footer, then done(). Text is painted in
// opaque strips, so a live value is overwritten in place: the panel is cleared only when the screen
// changes, and values that update every second do not blink.
#ifndef NH_TEXT_PROBE
#define NH_TEXT_PROBE(face,x,y,s,n,fg,bg,rows) ((void)0)  // tests/screens records what was drawn; called just after
#endif
namespace Console {
// The palette of the original carousel art, quantized to the native RGB565 panel.
constexpr uint16_t rgb565(unsigned r,unsigned g,unsigned b){return uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3));}
constexpr uint16_t BG=0,IVORY=rgb565(238,230,252),MUTED=rgb565(182,168,212);
constexpr uint16_t AMBER=rgb565(255,160,56),SIGNAL=rgb565(95,250,150),RED=NHLab::DANGER,VIOLET=rgb565(195,138,255),NEON=rgb565(255,96,228);
constexpr uint16_t TUBE_CYAN=rgb565(80,215,255),PHOSPHOR=rgb565(140,255,72),HOT=rgb565(255,242,220); // HOT: the white core of a lit tube
constexpr uint16_t RULE=rgb565(80,53,99),MARK=rgb565(92,60,122);
using NH::Type::L;using NH::Type::HL;

static uint16_t blend(uint16_t f,uint16_t b,unsigned a){
 const unsigned i=15-a;
 return uint16_t((((b>>11)*i+(f>>11)*a+7)/15)<<11|(((b>>5&63)*i+(f>>5&63)*a+7)/15)<<5|((b&31)*i+(f&31)*a+7)/15);
}
constexpr uint16_t mix(uint16_t f,uint16_t b,unsigned a){ // a of 256
 return uint16_t((((b>>11)*(256-a)+(f>>11)*a+128)>>8)<<11|(((b>>5&63)*(256-a)+(f>>5&63)*a+128)>>8)<<5|((b&31)*(256-a)+(f&31)*a+128)>>8);
}
static uint16_t accent=VIOLET;                      // the tube color of the open module
constexpr bool glow=true;                          // Fixed visual effect. Keep High contrast for terminal text.
static int ruleTop=NH::Type::HEAD_H,ruleFoot=NH::Type::FOOT_TOP;static uint16_t footTube=RULE; // the lit lines of this page; -1 for none
// The field is black, and just lifted beside a lit line.
static uint16_t night(int y){
 if(!glow)return BG;
 const int a=y>ruleTop?y-ruleTop:ruleTop-y,b=y>ruleFoot?y-ruleFoot:ruleFoot-y;constexpr uint8_t lift[]={0,46,26,12};
 if(ruleTop>=0&&a<4)return mix(accent,BG,lift[a]);
 return ruleFoot>=0&&b<4?mix(footTube,BG,lift[b]):BG;
}
static void wash(int x,int y,int w,int h){ // back to the empty night
 auto& d=M5Cardputer.Display;d.startWrite();
 while(h>0){const uint16_t c=night(y);int n=1;while(n<h&&night(y+n)==c)++n;d.fillRect(x,y,w,n,c);y+=n;h-=n;}
 d.endWrite();
}
// One run of text in a strip, and the color it glows in.
struct Ink{const char* s;size_t n;int x;uint16_t c,halo;};
enum class Edge:uint8_t{None,Tube,Top}; // Tube: a lit outline around the strip. Top: a lit line along its upper edge.
constexpr int HALO=3;
// Paints one opaque strip: field, halo, letters, outline, in a single pass so nothing flickers.
// ty is the top of the glyph boxes; a strip shorter than the box trims it.
static void strip(const NH::Type::Face& f,int x0,int y,int w,int h,int ty,const Ink* ink,unsigned inks,uint16_t bg=BG,Edge edge=Edge::None,uint16_t tube=AMBER){
 constexpr int W=NH::Type::W,SPAN=2*HALO+1;constexpr uint8_t bell[SPAN]={1,2,3,4,3,2,1}; // sums to 16
 static uint8_t sharp[SPAN][W],soft[SPAN][W],who[W];static uint16_t line[W];
 const unsigned size=(f.w*f.h+1u)/2;const bool lit=glow&&(bg==BG||edge!=Edge::None);
 memset(who,0,sizeof who);
 for(unsigned k=0;k<inks;++k){int a=ink[k].x-HALO,b=ink[k].x+int(ink[k].n)*f.w+HALO;if(a<x0)a=x0;if(b>x0+w)b=x0+w;if(ink[k].n)for(int x=a;x<b;++x)who[x]=uint8_t(k+1);}
 auto load=[&](int g){ // glyph row g, and the same row blurred sideways
  uint8_t* s=sharp[unsigned(g+SPAN)%SPAN];uint8_t* o=soft[unsigned(g+SPAN)%SPAN];memset(s,0,W);memset(o,0,W);if(g<0||g>=f.h)return;
  for(unsigned k=0;k<inks;++k)for(size_t i=0;i<ink[k].n;++i){const uint8_t* bits=f.bits+NH::Type::glyph(ink[k].s[i])*size;const int at=ink[k].x+int(i)*f.w;
   for(int q=0;q<f.w;++q){const int p=g*f.w+q,x=at+q;if(x>=0&&x<W)s[x]=(bits[p>>1]>>((p&1)?0:4))&15;}}
  if(lit)for(int x=x0;x<x0+w;++x)if(who[x]){unsigned v=0;for(int k=-HALO;k<=HALO;++k)if(x+k>=0&&x+k<W)v+=bell[k+HALO]*s[x+k];o[x]=uint8_t(v);}
 };
 auto& d=M5Cardputer.Display;d.startWrite();
 for(int g=y-ty-HALO;g<y-ty+HALO;++g)load(g);
 for(int j=0;j<h;++j){
  const int g=y+j-ty;load(g+HALO);const uint16_t base=bg==BG?night(y+j):bg;const uint8_t* s=sharp[unsigned(g+SPAN)%SPAN];
  for(int x=x0;x<x0+w;++x){
   const unsigned k=who[x];uint16_t c=base;
   if(k){
    const unsigned a=s[x];
    if(a<15&&lit){unsigned v=0;for(int r=-HALO;r<=HALO;++r)v+=bell[r+HALO]*soft[unsigned(g+r+SPAN)%SPAN][x];v>>=(f.w==15?4:5);if(v)c=mix(ink[k-1].halo,base,v>76?76:v);}
    if(a)c=a==15?ink[k-1].c:blend(ink[k-1].c,c,a);
   }
   line[x]=c;
  }
  if(edge==Edge::Top&&!j)for(int x=x0;x<x0+w;++x)line[x]=tube;
  if(edge==Edge::Tube){
   const int e=j<h-1-j?j:h-1-j,r=x0+w-1;
   if(!e){line[x0]=line[x0+1]=line[r]=line[r-1]=BG;for(int x=x0+2;x<r-1;++x)line[x]=tube;}
   else{line[x0]=line[r]=e==1?BG:tube;if(e==1)line[x0+1]=line[r-1]=tube;}
  }
  d.pushImage(x0,y+j,w,1,reinterpret_cast<const lgfx::rgb565_t*>(line+x0));
 }
 d.endWrite();
 for(unsigned k=0;k<inks;++k)if(ink[k].n)NH_TEXT_PROBE(f,ink[k].x,ty,ink[k].s,ink[k].n,ink[k].c,bg,y+h-ty<f.h?y+h-ty:f.h);
}
// One run of text in its own strip. rows trims the strip where a row is shorter than the glyph box.
static int put(const NH::Type::Face& f,int x,int y,const char* s,size_t n,uint16_t fg,uint16_t bg,int rows=255){
 if(!n)return x;const Ink k{s,n,x,fg,fg};strip(f,x,y,int(n)*f.w,rows<f.h?rows:f.h,y,&k,1,bg);return x+int(n)*f.w;
}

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
static void screen(uint32_t page,uint8_t brightness=0,bool headTube=true){
 auto& d=M5Cardputer.Display;d.setBrightness(brightness?brightness:activeBrightness());
 if(page!=frame.page)cardSel=0;
 ruleTop=headTube?NH::Type::HEAD_H:-1;ruleFoot=NH::Type::FOOT_TOP;footTube=RULE;
 if(page!=frame.page||cardSel!=frame.card){d.fillScreen(BG);wash(0,NH::Type::ROW_TOP,NH::Type::W,NH::Type::FOOT_TOP-NH::Type::ROW_TOP);frame=Frame{};frame.page=page;frame.card=cardSel;toastPainted=false;toastTop=0;}
 else if(toastTop&&!(toastOn&&toastPainted)){ // that toast is over: give back only the strip it covered
  if(toastTop<NH::Type::FOOT_TOP){wash(0,toastTop,NH::Type::W,NH::Type::FOOT_TOP-toastTop);frame.kind[(frame.layout==1?NH::Type::UNDER_ROWS:NH::Type::ROWS)-1]=0;frame.shownMarks=0;frame.shownMark=255;frame.once=false;}
  toastTop=0;
 }
 frame.used=frame.cards=frame.marks=frame.mark=0;frame.hero=false;
}
// Pages with more facts than four rows are split into cards: if(card()){...draw it...}
static bool card(){return frame.cards++==cardSel;}
static void layout(){
 const int8_t want=frame.hero?1:0;if(frame.layout==want)return;
 if(frame.layout>=0)wash(0,NH::Type::ROW_TOP,NH::Type::BODY_W,NH::Type::FOOT_TOP-NH::Type::ROW_TOP);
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
 if(frame.kind[i]!=kind){const Band b=band(i);if(frame.kind[i]||kind>1)wash(0,b.y,NH::Type::BODY_W,b.h);frame.kind[i]=kind;}
 frame.used|=uint8_t(1u<<i);return true;
}
// One full-width row: text on the left, text on the right. On AMBER it is the selected row: a lit tube
// with white-hot letters. Any other background is solid.
static bool paint(unsigned i,const char* l,uint16_t lc,const char* r="",uint16_t rc=0,uint16_t bg=BG){
 using namespace NH::Type;if(!claim(i,1))return false;
 const Band w=band(i);char a[COLS+1],b[COLS+1];const size_t nb=fit(r,b,COLS),na=fit(l,a,nb?(nb+1<COLS?COLS-nb-1:0):COLS);const int xb=LEFT+int(COLS-nb)*Body.w;
 const bool chosen=bg==AMBER;const Ink k[2]={{a,na,LEFT,chosen?HOT:lc,chosen?AMBER:lc},{b,nb,xb,chosen?HOT:rc,chosen?AMBER:rc}};
 strip(Body,0,w.y,BODY_W,w.h,w.y+w.text,k,2,chosen?mix(AMBER,BG,46):bg,chosen?Edge::Tube:Edge::None);return true;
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
// The current selection (AMBER, a lit tube) or a state that must not be missed (RED, solid with dark text).
static void bar(unsigned i,const char* l,const char* r="",uint16_t color=AMBER){paint(i,l,BG,r,BG,color);}
// An editable field: its value sits in a box. Selected, the whole row is a lit tube.
static void choice(unsigned i,const char* label,const char* value,bool selected){
 using namespace NH::Type;auto& d=M5Cardputer.Display;const Band w=band(i);
 size_t n=strlen(value);if(n>COLS)n=COLS;const int x=LEFT+int(COLS-n)*Body.w,bw=int(n)*Body.w;
 if(!selected){if(paint(i,label,MUTED,value,IVORY))d.drawRect(x-3,w.y+1,bw+5,w.h-2,RULE);return;}
 if(!paint(i,label,BG,"",0,AMBER))return;
 d.fillRect(x-3,w.y+2,bw+4,w.h-4,BG);put(Body,x,w.y+w.text,value,n,AMBER,BG,w.h-w.text-2);
}
// The outline of a text field that takes typing. Call it after the row below: its lower edge sits just
// inside that row, clear of tails and the cursor.
static void entryBox(unsigned i,unsigned rows){const Band a=band(i),b=band(i+rows-1);M5Cardputer.Display.drawRect(0,a.y,NH::Type::BODY_W,b.y+b.h-a.y+1,TUBE_CYAN);}
// Long text over up to max rows; returns the rows used.
static unsigned paragraph(unsigned i,const char* s,unsigned max,uint16_t c=IVORY,uint16_t bg=BG){
 char rows[NH::Type::ROWS][NH::Type::COLS+1];if(max>NH::Type::ROWS)max=NH::Type::ROWS;
 const unsigned n=NH::Type::wrap(s,rows,max);for(unsigned k=0;k<n;++k)paint(i+k,rows[k],c,"",0,bg);return n;
}
// Lit segments with a white-hot core, over dark ones.
static void segmentMeter(int x,int y,int w,int h,unsigned segments,int percent,uint16_t color,uint16_t off=mix(RULE,BG,150)){
 auto& d=M5Cardputer.Display;if(!segments||w<int(segments)*2||h<=0)return;d.startWrite();
 for(int r=0;r<h;++r){
  const int e=r<h-1-r?r:h-1-r;const uint16_t on=!glow?color:!e?mix(color,BG,110):2*e>=h-3?mix(HOT,color,120):color;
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
// The title is a sign in the color of its module, over a lit line.
static void header(const char* title,const char* right,uint16_t rc=AMBER,uint16_t bg=BG,uint16_t tc=0){
 using namespace NH::Type;char a[COLS+1],b[COLS+1];const size_t nb=fit(right,b,COLS),na=fit(title,a,nb?COLS-nb-1:COLS);if(!tc&&bg==BG)tc=accent==AMBER?VIOLET:accent;
 const Ink k[2]={{a,na,LEFT,tc,tc},{b,nb,LEFT+int(COLS-nb)*Body.w,rc,rc}};strip(Body,0,0,W,HEAD_H,HEAD_Y,k,2,bg);
 if(ruleTop>=0)M5Cardputer.Display.drawFastHLine(0,ruleTop,W,accent);
}
// A header made of two tabs; the open one is lit and underlined. The dot repeats the state color.
static void tabs(const char* a,const char* b,bool second,uint16_t dot){
 using namespace NH::Type;auto& d=M5Cardputer.Display;Ink k[2];int x=0,from=0,wide=0;
 for(int i=0;i<2;++i){const char* s=i?b:a;const bool on=(i==1)==second;const size_t n=strlen(s);k[i]={s,n,x+8,on?accent:MUTED,on?accent:BG};if(on){from=x+2;wide=int(n)*Body.w+12;}x+=int(n)*Body.w+16;}
 strip(Body,0,0,W,HEAD_H,HEAD_Y,k,2);d.drawFastHLine(0,ruleTop,W,mix(accent,BG,90));d.fillRect(from,ruleTop-2,wide,3,accent);d.fillCircle(W-14,HEAD_H/2-1,5,dot);
}
// At most two hints: the main action on the left, one more on the right. Everything else is under H.
constexpr int HINT_GAP=6;
static void hints(const char* k1,const char* a1,const char* k2,const char* a2,uint16_t c2=IVORY){
 using namespace NH::Type;if(toastOn)return;const size_t n1=strlen(k1),n2=strlen(a1),n3=strlen(k2),n4=strlen(a2);
 const int at=LEFT+int(COLS-n3-n4)*Body.w-(n3?HINT_GAP:0);
 const Ink k[4]={{k1,n1,LEFT,AMBER,AMBER},{a1,n2,LEFT+int(n1)*Body.w+HINT_GAP,IVORY,VIOLET},{k2,n3,at,AMBER,AMBER},{a2,n4,at+int(n3)*Body.w+(n3?HINT_GAP:0),c2,c2==IVORY?VIOLET:c2}};
 M5Cardputer.Display.drawFastHLine(0,FOOT_TOP,W,RULE);strip(Body,0,FOOT_Y,W,H-FOOT_Y,FOOT_Y,k,4);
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
 if(n!=frame.shownMarks)wash(BODY_W,ROW_TOP,W-BODY_W,FOOT_TOP-ROW_TOP);
 frame.shownMarks=uint8_t(n);frame.shownMark=frame.mark;if(n<2)return;
 for(int i=0;i<n;++i){const int a=top+i*(span+2)/n,b=top+(i+1)*(span+2)/n-2;d.fillRect(BODY_W+1,a,3,b-a,i==frame.mark?NEON:MARK);}
}
// Painted once, over the footer and, when it needs two rows, the last text row.
static void drawToast(){
 using namespace NH::Type;if(toastPainted||!toastRows)return;const bool two=toastRows>1;const Band b=band((frame.hero?UNDER_ROWS:ROWS)-1);
 const uint16_t bg=mix(AMBER,BG,66);toastTop=two?b.y:FOOT_TOP;Ink k{toastLine[0],strlen(toastLine[0]),LEFT,HOT,AMBER};
 if(two)strip(Body,0,b.y,W,FOOT_TOP-b.y,b.y+b.text,&k,1,bg,Edge::Top);
 k.s=toastLine[two];k.n=strlen(k.s);strip(Body,0,FOOT_TOP,W,H-FOOT_TOP,FOOT_Y,&k,1,bg,two?Edge::None:Edge::Top);toastPainted=true;
}
static void done(){
 for(unsigned i=0;i<NH::Type::ROWS;++i)if((frame.was&~frame.used)>>i&1){const Band b=band(i);wash(0,b.y,NH::Type::BODY_W,b.h);frame.kind[i]=0;}
 frame.was=frame.used;cardCount=frame.cards?frame.cards:1;
 if(cardSel>=cardCount){cardSel=uint8_t(cardCount-1);drawAgain=true;}
 if(frame.cards>1)pages(frame.cards,cardSel);
 drawMarks();if(toastOn)drawToast();
}

// A key or short word, and what it does, in two columns.
constexpr int KEY_COLS=8;
static void pair(unsigned i,const char* key,const char* what,bool chosen=false){
 using namespace NH::Type;if(!claim(i,1))return;const Band w=band(i);const size_t room=COLS-size_t(KEY_COLS),n=strlen(what);
 const Ink k[2]={{key,strlen(key),LEFT,chosen?HOT:AMBER,AMBER},{what,n<room?n:room,LEFT+KEY_COLS*Body.w,chosen?HOT:IVORY,chosen?AMBER:VIOLET}};
 strip(Body,0,w.y,BODY_W,w.h,w.y+w.text,k,2,chosen?mix(AMBER,BG,46):BG,chosen?Edge::Tube:Edge::None);
}

// ---- H: every key of the current screen, in the same large type ----
struct KeyHelp{const char* key;const char* act;};
template<size_t N> constexpr bool helpFits(const KeyHelp (&k)[N]){for(size_t i=0;i<N;++i){size_t a=0,b=0;while(k[i].key[a])++a;while(k[i].act[b])++b;if(a>7||b>15)return false;}return true;}
struct HelpList{const char* title;const KeyHelp* keys;unsigned n;};
static bool helpOpen=false;
static void helpScreen(const HelpList& h){
 using namespace NH::Type;screen(0xF0000000u|(uint32_t(reinterpret_cast<uintptr_t>(h.keys))&0x0FFFFFFFu));header(h.title,"KEYS");
 for(unsigned at=0;at<h.n;at+=ROWS)if(card())for(unsigned i=0;i<ROWS&&at+i<h.n;++i)pair(i,h.keys[at+i].key,h.keys[at+i].act);
 if(h.n>ROWS)footer("H","CLOSE","\3\4","MORE");else footer("H","CLOSE");
 done();
}
}
