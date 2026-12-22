#pragma once
// Drawing primitives shared by every PHOSPHOR screen. main.cpp includes this once, in its display
// section. Geometry and type sizes live in PanelText.h.
//
// A screen calls screen(id), then header / hero / rows / footer, then done(). Text is painted in
// opaque cells, so a live value is overwritten in place: the panel is cleared only when the screen
// changes, and values that update every second do not blink.
#ifndef NH_TEXT_PROBE
#define NH_TEXT_PROBE(face,x,y,s,n,fg,bg,rows) ((void)0)  // tests/screens records what was drawn
#endif
namespace Console {
// Lab display palette, quantized to the native RGB565 panel.
constexpr uint16_t rgb565(unsigned r,unsigned g,unsigned b){return uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3));}
constexpr uint16_t BG=0,IVORY=rgb565(237,246,252),MUTED=rgb565(166,188,205);
constexpr uint16_t AMBER=rgb565(255,191,80),SIGNAL=rgb565(75,255,155),RED=NHLab::DANGER,VIOLET=rgb565(91,210,255),NEON=rgb565(245,86,235);
constexpr uint16_t BAR=rgb565(24,46,64),RULE=rgb565(41,71,93),MARK=rgb565(82,108,128);
using NH::Type::L;using NH::Type::HL;

static uint16_t blend(uint16_t f,uint16_t b,unsigned a){
 const unsigned i=15-a;
 return uint16_t((((b>>11)*i+(f>>11)*a+7)/15)<<11|(((b>>5&63)*i+(f>>5&63)*a+7)/15)<<5|((b&31)*i+(f&31)*a+7)/15);
}
// One run of text in opaque cells. rows trims the cell where a bar is shorter than the glyph box.
static int put(const NH::Type::Face& f,int x,int y,const char* s,size_t n,uint16_t fg,uint16_t bg,int rows=255){
 static uint16_t cell[NH::Type::Hero.w*NH::Type::Hero.h];uint16_t shade[16];
 for(unsigned a=0;a<16;++a)shade[a]=blend(fg,bg,a);
 if(rows>f.h)rows=f.h;
 const unsigned size=(f.w*f.h+1u)/2;const int pixels=f.w*rows;
 NH_TEXT_PROBE(f,x,y,s,n,fg,bg,rows);
 auto& d=M5Cardputer.Display;d.startWrite();
 for(size_t i=0;i<n;++i,x+=f.w){
  const uint8_t* bits=f.bits+NH::Type::glyph(s[i])*size;
  for(int p=0;p<pixels;++p)cell[p]=shade[(bits[p>>1]>>((p&1)?0:4))&15];
  d.pushImage(x,y,f.w,rows,reinterpret_cast<const lgfx::rgb565_t*>(cell));
 }
 d.endWrite();return x;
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
static void screen(uint32_t page,uint8_t brightness=0){
 auto& d=M5Cardputer.Display;d.setBrightness(brightness?brightness:activeBrightness());
 if(page!=frame.page)cardSel=0;
 if(page!=frame.page||cardSel!=frame.card){d.fillScreen(BG);frame=Frame{};frame.page=page;frame.card=cardSel;toastPainted=false;toastTop=0;}
 else if(toastTop&&!(toastOn&&toastPainted)){ // that toast is over: give back only the strip it covered
  if(toastTop<NH::Type::FOOT_TOP){d.fillRect(0,toastTop,NH::Type::W,NH::Type::FOOT_TOP-toastTop,BG);frame.kind[(frame.layout==1?NH::Type::UNDER_ROWS:NH::Type::ROWS)-1]=0;frame.shownMarks=0;frame.shownMark=255;frame.once=false;}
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
// One full-width row: text on the left, text on the right, one background.
static bool paint(unsigned i,const char* l,uint16_t lc,const char* r="",uint16_t rc=0,uint16_t bg=BG){
 using namespace NH::Type;if(!claim(i,1))return false;
 const Band w=band(i);const int ty=w.y+w.text,th=w.h-w.text<Body.h?w.h-w.text:Body.h;
 char a[COLS+1],b[COLS+1];const size_t nb=fit(r,b,COLS),na=fit(l,a,nb?(nb+1<COLS?COLS-nb-1:0):COLS);
 const int xa=LEFT+int(na)*Body.w,xb=LEFT+int(COLS-nb)*Body.w,xe=LEFT+int(COLS)*Body.w;
 auto& d=M5Cardputer.Display;d.startWrite();
 d.fillRect(0,w.y,BODY_W,w.text,bg);if(ty+th<w.y+w.h)d.fillRect(0,ty+th,BODY_W,w.y+w.h-ty-th,bg);
 d.fillRect(0,ty,LEFT,th,bg);if(xb>xa)d.fillRect(xa,ty,xb-xa,th,bg);d.fillRect(xe,ty,BODY_W-xe,th,bg);
 put(Body,LEFT,ty,a,na,lc,bg,th);put(Body,xb,ty,b,nb,rc,bg,th);
 d.endWrite();return true;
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
// Solid bar with dark text: the current selection (AMBER) or a state that must not be missed (RED).
static void bar(unsigned i,const char* l,const char* r="",uint16_t color=AMBER){paint(i,l,BG,r,BG,color);}
// An editable field: its value sits in a box. Selected, the whole row is a solid bar.
static void choice(unsigned i,const char* label,const char* value,bool selected){
 using namespace NH::Type;auto& d=M5Cardputer.Display;const Band w=band(i);
 size_t n=strlen(value);if(n>COLS)n=COLS;const int x=LEFT+int(COLS-n)*Body.w,bw=int(n)*Body.w;
 if(!selected){if(paint(i,label,MUTED,value,IVORY))d.drawRect(x-3,w.y,bw+5,w.h-1,VIOLET);return;}
 if(!paint(i,label,BG,"",0,AMBER))return;
 d.fillRect(x-3,w.y+1,bw+5,w.h-3,BG);put(Body,x,w.y+w.text,value,n,AMBER,BG,w.h-w.text-2);
}
// The outline of a text field that takes typing. Call it after the row below: its lower edge sits just
// inside that row, clear of tails and the cursor.
static void entryBox(unsigned i,unsigned rows){const Band a=band(i),b=band(i+rows-1);M5Cardputer.Display.drawRect(0,a.y,NH::Type::BODY_W,b.y+b.h-a.y+1,VIOLET);}
// Long text over up to max rows; returns the rows used.
static unsigned paragraph(unsigned i,const char* s,unsigned max,uint16_t c=IVORY,uint16_t bg=BG){
 char rows[NH::Type::ROWS][NH::Type::COLS+1];if(max>NH::Type::ROWS)max=NH::Type::ROWS;
 const unsigned n=NH::Type::wrap(s,rows,max);for(unsigned k=0;k<n;++k)paint(i+k,rows[k],c,"",0,bg);return n;
}
static void segmentMeter(int x,int y,int w,int h,unsigned segments,int percent,uint16_t color,uint16_t bg=RULE){
 auto& d=M5Cardputer.Display;if(!segments||w<int(segments)*2||h<=0)return;
 for(unsigned j=0;j<segments;++j){const int left=x+int(j)*w/int(segments),right=x+int(j+1)*w/int(segments)-2,fill=NHPanel::segmentFill(percent,j,segments,right-left);
  if(fill>0)d.fillRect(left,y,fill,h,color);if(fill<right-left)d.fillRect(left+fill,y,right-left-fill,h,bg);}
}
static void meter(unsigned i,int percent,uint16_t color){if(!claim(i,2))return;const Band w=band(i);segmentMeter(NH::Type::LEFT,w.y+5,232,w.h-11,16,percent,color);}
// The one large value of a screen. cols limits how much of the line it owns.
static void hero(const char* s,uint16_t c,size_t cols=NH::Type::HERO_COLS){
 using namespace NH::Type;frame.hero=true;layout();char b[HERO_COLS+1];const size_t n=fit(s,b,cols);
 const int x=put(Hero,LEFT,HERO_TOP+HERO_TEXT,b,n,c,BG,HERO_H-HERO_TEXT),end=cols>=HERO_COLS?BODY_W:LEFT+int(cols)*Hero.w;
 if(end>x)M5Cardputer.Display.fillRect(x,HERO_TOP,end-x,HERO_H,BG);
}
// A second large value; takes the place of the first two rows under the first.
static void hero2(const char* s,uint16_t c){
 using namespace NH::Type;frame.hero=true;if(!claim(0,3)||!claim(1,3))return;char b[HERO_COLS+1];const size_t n=fit(s,b,HERO_COLS);
 const int y=UNDER_TOP+6,x=put(Hero,LEFT,y,b,n,c,BG,Hero.h);if(BODY_W>x)M5Cardputer.Display.fillRect(x,y,BODY_W-x,Hero.h,BG);
}
static void header(const char* title,const char* right,uint16_t rc=AMBER,uint16_t bg=BAR,uint16_t tc=IVORY){
 using namespace NH::Type;char a[COLS+1],b[COLS+1];const size_t nb=fit(right,b,COLS),na=fit(title,a,nb?COLS-nb-1:COLS);const int rows=HEAD_H-HEAD_Y,xb=LEFT+int(COLS-nb)*Body.w,xe=LEFT+int(COLS)*Body.w;
 auto& d=M5Cardputer.Display;d.startWrite();d.fillRect(0,0,W,HEAD_Y,bg);d.fillRect(0,HEAD_Y,LEFT,rows,bg);
 const int x=put(Body,LEFT,HEAD_Y,a,na,tc,bg,rows);d.fillRect(x,HEAD_Y,xb-x,rows,bg);put(Body,xb,HEAD_Y,b,nb,rc,bg,rows);d.fillRect(xe,HEAD_Y,W-xe,rows,bg);d.endWrite();
}
// A header made of two tabs; the open one is a solid block. The dot repeats the state color.
static void tabs(const char* a,const char* b,bool second,uint16_t dot){
 using namespace NH::Type;auto& d=M5Cardputer.Display;const int rows=HEAD_H-HEAD_Y;d.startWrite();int x=0;
 for(int i=0;i<2;++i){const char* s=i?b:a;const bool on=(i==1)==second;const uint16_t bg=on?NEON:BAR;const int w=int(strlen(s))*Body.w+16;d.fillRect(x,0,w,HEAD_Y,bg);d.fillRect(x,HEAD_Y,8,rows,bg);put(Body,x+8,HEAD_Y,s,strlen(s),on?BG:MUTED,bg,rows);d.fillRect(x+w-8,HEAD_Y,8,rows,bg);x+=w;}
 d.fillRect(x,0,W-x,HEAD_H,BAR);d.fillCircle(W-14,HEAD_H/2,5,dot);d.endWrite();
}
// At most two hints: the main action on the left, one more on the right. Everything else is under H.
constexpr int HINT_GAP=6;
static void hints(const char* k1,const char* a1,const char* k2,const char* a2,uint16_t c2=IVORY){
 using namespace NH::Type;if(toastOn)return;const int rows=H-FOOT_Y;auto& d=M5Cardputer.Display;
 const int n1=int(strlen(k1)),n2=int(strlen(a1)),n3=int(strlen(k2)),n4=int(strlen(a2));
 d.startWrite();d.fillRect(0,FOOT_TOP,W,FOOT_Y-FOOT_TOP,BAR);d.fillRect(0,FOOT_Y,LEFT,rows,BAR);
 int x=put(Body,LEFT,FOOT_Y,k1,n1,AMBER,BAR,rows);d.fillRect(x,FOOT_Y,HINT_GAP,rows,BAR);x=put(Body,x+HINT_GAP,FOOT_Y,a1,n2,IVORY,BAR,rows);
 const int end=LEFT+int(COLS)*Body.w,at=end-(n3+n4)*Body.w-(n3?HINT_GAP:0);if(at>x)d.fillRect(x,FOOT_Y,at-x,rows,BAR);
 x=put(Body,at,FOOT_Y,k2,n3,AMBER,BAR,rows);if(n3){d.fillRect(x,FOOT_Y,HINT_GAP,rows,BAR);x+=HINT_GAP;}
 x=put(Body,x,FOOT_Y,a2,n4,c2,BAR,rows);d.fillRect(x,FOOT_Y,W-x,rows,BAR);d.endWrite();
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
 if(n!=frame.shownMarks)d.fillRect(BODY_W,ROW_TOP,W-BODY_W,FOOT_TOP-ROW_TOP,BG);
 frame.shownMarks=uint8_t(n);frame.shownMark=frame.mark;if(n<2)return;
 for(int i=0;i<n;++i){const int a=top+i*(span+2)/n,b=top+(i+1)*(span+2)/n-2;d.fillRect(BODY_W+1,a,3,b-a,i==frame.mark?AMBER:MARK);}
}
// Painted once, over the footer and, when it needs two rows, the last text row.
static void drawToast(){
 using namespace NH::Type;if(toastPainted||!toastRows)return;const bool two=toastRows>1;const Band b=band((frame.hero?UNDER_ROWS:ROWS)-1);
 auto& d=M5Cardputer.Display;toastTop=two?b.y:FOOT_TOP;d.fillRect(0,toastTop,W,H-toastTop,AMBER);
 if(two)put(Body,LEFT,b.y+b.text,toastLine[0],strlen(toastLine[0]),BG,AMBER,b.h-b.text);
 const char* last=toastLine[two];put(Body,LEFT,FOOT_Y,last,strlen(last),BG,AMBER,H-FOOT_Y);toastPainted=true;
}
static void done(){
 for(unsigned i=0;i<NH::Type::ROWS;++i)if((frame.was&~frame.used)>>i&1){const Band b=band(i);M5Cardputer.Display.fillRect(0,b.y,NH::Type::BODY_W,b.h,BG);frame.kind[i]=0;}
 frame.was=frame.used;cardCount=frame.cards?frame.cards:1;
 if(cardSel>=cardCount){cardSel=uint8_t(cardCount-1);drawAgain=true;}
 if(frame.cards>1)pages(frame.cards,cardSel);
 drawMarks();if(toastOn)drawToast();
}

// ---- H: every key of the current screen, in the same large type ----
struct KeyHelp{const char* key;const char* act;};
template<size_t N> constexpr bool helpFits(const KeyHelp (&k)[N]){for(size_t i=0;i<N;++i){size_t a=0,b=0;while(k[i].key[a])++a;while(k[i].act[b])++b;if(a>7||b>15)return false;}return true;}
struct HelpList{const char* title;const KeyHelp* keys;unsigned n;};
static bool helpOpen=false;
static void helpScreen(const HelpList& h){
 using namespace NH::Type;screen(0xF0000000u|(uint32_t(reinterpret_cast<uintptr_t>(h.keys))&0x0FFFFFFFu));header(h.title,"KEYS");
 for(unsigned at=0;at<h.n;at+=ROWS)if(card())for(unsigned i=0;i<ROWS&&at+i<h.n;++i){
  paint(i,"",0);const Band w=band(i);put(Body,LEFT,w.y+w.text,h.keys[at+i].key,strlen(h.keys[at+i].key),AMBER,BG);put(Body,LEFT+8*Body.w,w.y+w.text,h.keys[at+i].act,strlen(h.keys[at+i].act),IVORY,BG);
 }
 if(h.n>ROWS)footer("H","CLOSE","\3\4","MORE");else footer("H","CLOSE");
 done();
}
}
