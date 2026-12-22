#pragma once
#include <stdint.h>
#include <cstdlib>
#include <cstring>
#include <cmath>
namespace NH {
// Parse checksum-verified GGA, RMC and GSV. Only satellite-derived GGA quality 1-5 is a live fix.
struct GnssFix {
 bool valid=false; unsigned quality=0,satellites=0; double lat=0,lon=0,hdop=0,alt=0; bool hasHdop=false,hasAlt=false; uint32_t at=0; char utc[16]{},date[8]{}; bool motion=false; double speedKnots=0,course=0; uint32_t motionAt=0; unsigned inView=0; uint32_t viewAt=0; bool cn0Seen=false; unsigned cn0Max=0,cn0Count=0; uint32_t cn0At=0;
 // Each constellation reports its own GSV group ($GPGSV, $GLGSV, $BDGSV...), and an empty one says 0.
 // inView/cn0Max above keep the last sentence for the CLI; these hold one slot per constellation, so
 // "BeiDou 0" can no longer hide "GPS 9" on the screen.
 struct View{char talker[2]={0,0};unsigned count=0,best=0;uint32_t at=0;bool seen=false,hasBest=false;} views[8];
 void view(const char* talker,unsigned message,const unsigned* total,const unsigned* best,uint32_t now){
  View* v=nullptr;for(auto& x:views)if(x.seen&&!memcmp(x.talker,talker,2)){v=&x;break;}
  if(!v)for(auto& x:views)if(!x.seen){v=&x;break;}
  if(!v)return;
  memcpy(v->talker,talker,2);v->seen=true;v->at=now;if(total)v->count=*total;
  if(message<=1){v->hasBest=false;v->best=0;}
  if(best&&(!v->hasBest||*best>v->best)){v->hasBest=true;v->best=*best;}
 }
 // Satellites in view across every constellation heard in the last 5 s; false if none was.
 bool viewTotal(uint32_t now,unsigned& total)const{total=0;bool any=false;for(const auto& v:views)if(v.seen&&uint32_t(now-v.at)<=5000){any=true;total+=v.count;}return any;}
 // Strongest C/N0 across the same constellations; false if none reported one.
 bool viewBest(uint32_t now,unsigned& best)const{best=0;bool any=false;for(const auto& v:views)if(v.seen&&v.hasBest&&uint32_t(now-v.at)<=5000){any=true;if(v.best>best)best=v.best;}return any;}
 static int hex(char c){return c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:c>='a'&&c<='f'?c-'a'+10:-1;}
 static bool number(const char* s,double& v){if(!*s)return false;char* end=nullptr;v=strtod(s,&end);return end!=s&&!*end&&std::isfinite(v);}
 static bool coord(const char* s,const char* h,bool latitude,double& out){double v;if(!number(s,v)||v<0||v>18000||strlen(h)!=1)return false;int d=int(v/100);double m=v-d*100;int max=latitude?90:180;if(m>=60||d>max||(d==max&&m>0))return false;if(latitude?(h[0]!='N'&&h[0]!='S'):(h[0]!='E'&&h[0]!='W'))return false;out=(d+m/60)*(h[0]=='S'||h[0]=='W'?-1:1);return true;}
 bool ingest(const char* line,uint32_t now){
  size_t n=strlen(line);if(n<10||n>=128||line[0]!='$')return false;const char* star=strchr(line,'*');if(!star||strlen(star)!=3)return false;int a=hex(star[1]),b=hex(star[2]);if(a<0||b<0)return false;unsigned sum=0;for(const char* p=line+1;p<star;++p)sum^=(uint8_t)*p;if(sum!=unsigned(a*16+b))return false;

  char body[128]{};memcpy(body,line+1,star-line-1);char* fields[20]{};unsigned count=1;fields[0]=body;for(char* p=body;*p;++p)if(*p==','&&count<20){*p=0;fields[count++]=p+1;}
  if(!strncmp(line+3,"RMC,",4)){
   motion=false;date[0]=0;if(count<10)return true;
   if(strcmp(fields[2],"A")){valid=false;return true;}
   double v,c;if(number(fields[7],v)&&v>=0&&number(fields[8],c)&&c>=0&&c<360){speedKnots=v;course=c;motionAt=now;motion=true;}
   if(strlen(fields[9])==6&&strspn(fields[9],"0123456789")==6)strcpy(date,fields[9]);
   return true;
  }
  if(!strncmp(line+3,"GSV,",4)){double v;if(count>=4&&number(fields[3],v)&&v>=0&&v<=99&&floor(v)==v){inView=unsigned(v);viewAt=now;}unsigned best=0,n=0;for(unsigned i=7;i<count;i+=4){double cn;if(number(fields[i],cn)&&cn>=0&&cn<=99&&floor(cn)==cn){if(unsigned(cn)>best)best=unsigned(cn);++n;}}if(n){cn0Seen=true;cn0Max=best;cn0Count=n;cn0At=now;}
   const bool haveTotal=count>=4&&number(fields[3],v)&&v>=0&&v<=99&&floor(v)==v;const unsigned total=haveTotal?unsigned(v):0;double m=1;if(count<3||!number(fields[2],m)||m<1||m>9)m=1;
   view(line+1,unsigned(m),haveTotal?&total:nullptr,n?&best:nullptr,now);return true;}
  if(strncmp(line+3,"GGA,",4))return true;
  valid=false;quality=satellites=0;hasHdop=hasAlt=false;utc[0]=0;if(count<10)return true;
  double q,s;if(!number(fields[6],q)||q<0||q>9||floor(q)!=q)return true;quality=unsigned(q);if(number(fields[7],s)&&s>=0&&s<=99&&floor(s)==s)satellites=unsigned(s);hasHdop=number(fields[8],hdop)&&hdop>=0;hasAlt=number(fields[9],alt)&&count>10&&!strcmp(fields[10],"M");if(strlen(fields[1])<sizeof utc&&strspn(fields[1],"0123456789.")==strlen(fields[1]))strcpy(utc,fields[1]);
  if(quality<1||quality>5||!coord(fields[2],fields[3],true,lat)||!coord(fields[4],fields[5],false,lon))return true;
  valid=true;at=now;return true;
 }
 bool motionFresh(uint32_t now)const{return fresh(now)&&motion&&uint32_t(now-motionAt)<=5000;}
 bool fresh(uint32_t now)const{return valid&&uint32_t(now-at)<=5000;}
};
}
