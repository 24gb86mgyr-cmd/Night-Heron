#pragma once
// The Cardputer as the firmware sees it: a 240 x 135 panel and a keyboard. The panel also remembers which
// text run owns each pixel, so the checks can tell text that was replaced from text that was damaged.
#include <Arduino.h>
#include <utility/PI4IOE5V6408_Class.hpp>
namespace lgfx{struct rgb565_t{uint16_t raw;};}
struct Run{int x,y,w,cap,capTop,left;uint16_t fg,bg;bool clipped;std::string s;const uint8_t* bits;const uint8_t* adv;int cw,ch;};
struct Panel{
 static constexpr int W=240,H=135;
 uint16_t px[H][W]{};int owner[H][W]{};uint8_t bright=0;unsigned clears=0;std::vector<Run> runs;
 int width()const{return W;}int height()const{return H;}void setRotation(int){}void setBrightness(uint8_t b){bright=b;}void startWrite(){}void endWrite(){}
 void own(int x,int y,int id){int& o=owner[y][x];if(o==id)return;if(o)--runs[size_t(o-1)].left;o=id;}
 void dot(int x,int y,uint16_t c,int id=0){if(x<0||y<0||x>=W||y>=H)return;px[y][x]=c;own(x,y,id);}
 void fillScreen(uint16_t c){++clears;runs.clear();memset(owner,0,sizeof owner);for(auto& row:px)for(auto& p:row)p=c;}
 void fillRect(int x,int y,int w,int h,uint16_t c){for(int j=y;j<y+h;++j)for(int i=x;i<x+w;++i)dot(i,j,c);}
 void drawFastHLine(int x,int y,int w,uint16_t c){fillRect(x,y,w,1,c);}
 void drawRect(int x,int y,int w,int h,uint16_t c){fillRect(x,y,w,1,c);fillRect(x,y+h-1,w,1,c);fillRect(x,y,1,h,c);fillRect(x+w-1,y,1,h,c);}
 void drawRoundRect(int x,int y,int w,int h,int r,uint16_t c){fillRect(x+r,y,w-2*r,1,c);fillRect(x+r,y+h-1,w-2*r,1,c);fillRect(x,y+r,1,h-2*r,c);fillRect(x+w-1,y+r,1,h-2*r,c);}
 void drawLine(int x0,int y0,int x1,int y1,uint16_t c){const int n=std::max(std::abs(x1-x0),std::abs(y1-y0));for(int i=0;i<=n;++i)dot(x0+(n?((x1-x0)*i*2+(x1<x0?-n:n))/(2*n):0),y0+(n?((y1-y0)*i*2+(y1<y0?-n:n))/(2*n):0),c);}
 void drawCircle(int cx,int cy,int r,uint16_t c){for(int y=-r;y<=r;++y)for(int x=-r;x<=r;++x){const int d=x*x+y*y;if(d<=r*r+r&&d>r*r-r)dot(cx+x,cy+y,c);}}
 void fillCircle(int cx,int cy,int r,uint16_t c){for(int y=-r;y<=r;++y)for(int x=-r;x<=r;++x)if(x*x+y*y<=r*r+r)dot(cx+x,cy+y,c);}
 void fillTriangle(int ax,int ay,int bx,int by,int cx,int cy,uint16_t c){
  auto side=[](int px,int py,int qx,int qy,int x,int y){return (qx-px)*(y-py)-(qy-py)*(x-px);};
  for(int y=0;y<H;++y)for(int x=0;x<W;++x){const int p=side(ax,ay,bx,by,x,y),q=side(bx,by,cx,cy,x,y),r=side(cx,cy,ax,ay,x,y);if((p>=0&&q>=0&&r>=0)||(p<=0&&q<=0&&r<=0))dot(x,y,c);}
 }
 // Only native-order pixels: a plain uint16_t* is read byte-swapped by M5GFX and scrambled the boot image.
 void pushImage(int x,int y,int w,int h,const lgfx::rgb565_t* p){for(int j=0;j<h;++j)for(int i=0;i<w;++i,++p)if(x+i>=0&&y+j>=0&&x+i<W&&y+j<H){px[y+j][x+i]=p->raw;own(x+i,y+j,0);}}
 // PanelDraw.h calls this for every run of text, just after it pushes the strip that holds it.
 template<class Face> void text(const Face& f,int x,int y,const char* s,size_t n,uint16_t fg,uint16_t bg,int rows){
  if(!n)return;const int top=f.base-f.cap,w=NH::Type::wide(f,s,n);bool clipped=false;
  for(size_t i=0;i<n;++i){const uint8_t* g=f.bits+NH::Type::glyph(s[i])*((f.w*f.h+1u)/2);for(int q=0;q<f.w*f.h;++q)if(((g[q>>1]>>((q&1)?0:4))&15)>7&&(q/f.w>rows||y+q/f.w>H))clipped=true;} // one row of a comma's tail may go
  runs.push_back({x,y,w,f.cap,top,w*f.cap,fg,bg,clipped,std::string(s,n),f.bits,f.adv,f.w,f.h});const int current=int(runs.size());
  for(int j=0;j<f.cap;++j)for(int i=0;i<w;++i)if(x+i>=0&&x+i<W&&y+top+j>=0&&y+top+j<H)own(x+i,y+top+j,current);else --runs.back().left;
 }
};
#define NH_TEXT_PROBE(face,x,y,s,n,fg,bg,rows) M5Cardputer.Display.text(face,x,y,s,n,fg,bg,rows)
struct Point2D_t{int x,y;};
struct Keyboard_Class{
 struct KeysState{bool tab=false,fn=false,shift=false,ctrl=false,opt=false,alt=false,del=false,enter=false,space=false;std::vector<char> word;};
 struct KeyValue_t{char value_first,value_second;};
 KeyValue_t getKeyValue(const Point2D_t& p)const{static const char* a[]={"`1234567890-=\x2a","\x2bqwertyuiop[]\\","\xff\x81""asdfghjkl;'\x28","\x80\x01\x82zxcvbnm,./ "};static const char* b[]={"~!@#$%^&*()_+\x2a","\x2bQWERTYUIOP{}|","\xff\x81""ASDFGHJKL:\"\x28","\x80\x01\x82ZXCVBNM<>? "};return {a[p.y][p.x],b[p.y][p.x]};}
 bool capslocked()const{return false;}
 KeysState state;std::vector<Point2D_t> down;KeysState& keysState(){return state;}std::vector<Point2D_t>& keyList(){return down;}
};
struct SimPower{int getBatteryLevel(){return 76;}int getBatteryVoltage(){return 3921;}};
struct SimConfig{bool internal_mic,internal_spk;};
struct SimM5{SimConfig config(){return {};}};
struct SimCardputer{Panel Display;Keyboard_Class Keyboard;SimPower Power;void begin(SimConfig,bool){}void update(){}};
extern SimCardputer M5Cardputer;inline SimM5 M5;
