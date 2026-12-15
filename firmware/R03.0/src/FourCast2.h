#pragma once
// 4C2: bounded record and HTTP framing. No Arduino or heap dependency.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <errno.h>
namespace NHWeather {
inline bool integer(const char* s,long lo,long hi,long& out){
 if(!s||!*s||(*s!='-'&&(*s<'0'||*s>'9')))return false;
 char* end=nullptr;errno=0;long v=strtol(s,&end,10);
 if(errno||*end||v<lo||v>hi)return false;
 out=v;return true;
}
inline bool zipValid(const char* s){if(!s||strlen(s)!=5)return false;for(unsigned i=0;i<5;++i)if(s[i]<'0'||s[i]>'9')return false;return true;}
inline unsigned split(char* s,char delim,char** f,unsigned cap){
 if(!cap)return 0;
 unsigned n=1;f[0]=s;
 for(char* p=s;*p;++p)if(*p==delim){if(n==cap)return 0;*p=0;f[n++]=p+1;}
 return n;
}
template<size_t N> bool copy(char (&out)[N],const char* s){
 const size_t n=strlen(s);if(n>=N)return false;memcpy(out,s,n+1);return true;
}
struct View {
 struct Hour {uint8_t hour=0;int16_t t=0;int8_t pop=-1;char wind[4]{};};
 struct Day {char name[4]{};int16_t hi=0,lo=INT16_MIN;int8_t pop=-1;char sky[19]{};};
 struct Warn {char event[27]{},until[26]{};};
 char location[11]{},grid[16]{},place[18]{},units='F',wind[14]{},sky[25]{};
 int16_t temp=0,alertCount=-1;
 int32_t alertAge=-1;
 uint32_t age=0,received=0;
 bool stale=false,valid=false,hasNear=false,hasAlerts=false,alertsStale=false;
 Hour h[12]{};Day d[7]{};Warn w[3]{};uint8_t nh=0,nd=0,nw=0;
 uint32_t ageSeconds(uint32_t now)const{uint64_t a=uint64_t(age)+uint32_t(now-received)/1000u;return a>UINT32_MAX?UINT32_MAX:uint32_t(a);}
 bool old(uint32_t now)const{return !valid||stale||ageSeconds(now)>10800u;}
 bool parse(const char* rec,size_t len,uint32_t now){
  View next;
  if(!next.decode(rec,len))return false;
  next.received=now;next.valid=true;*this=next;return true;
 }
 private:
 bool decode(const char* rec,size_t len){
  if(!rec||!len||len>1024||rec[len-1]!='\n')return false;
  bool header=false,ended=false,alertRow=false;
  char line[96];
  for(size_t i=0;i<len;){
   size_t j=i;
   while(j<len&&rec[j]!='\n'){unsigned char c=rec[j];if(c<32||c>126)return false;++j;}
   if(j==len||j-i>=sizeof line||j==i)return false;
   memcpy(line,rec+i,j-i);line[j-i]=0;i=j+1;
   char* f[7]{};long v=0;
   if(!header){
    if(split(line,' ',f,7)!=7||strcmp(f[0],"4C2")||strncmp(f[1],"Z=",2)||strncmp(f[2],"G=",2)||strncmp(f[3],"L=",2)||strncmp(f[4],"A=",2)||strncmp(f[5],"U=",2)||strncmp(f[6],"S=",2))return false;
    if(!copy(location,f[1]+2)||(!zipValid(location)&&strcmp(location,"GPS"))||!copy(grid,f[2]+2)||!grid[0]||!copy(place,f[3]+2)||!integer(f[4]+2,0,604800,v))return false;
    age=uint32_t(v);if(strcmp(f[5]+2,"C")&&strcmp(f[5]+2,"F"))return false;units=f[5][2];
    if(strcmp(f[6]+2,"STALE")&&strcmp(f[6]+2,"FRESH"))return false;
    stale=!strcmp(f[6]+2,"STALE");header=true;continue;
   }
   if(!strcmp(line,"E")){ended=i==len;break;}
   if(line[1]!=' '||!line[2])return false;
   unsigned n=split(line+2,'|',f,7);
   if(line[0]=='N'){
    if(n!=3||hasNear||!integer(f[0],-200,200,v)||!copy(wind,f[1])||!copy(sky,f[2]))return false;
    temp=int16_t(v);hasNear=true;
   }else if(line[0]=='H'){
    if(n!=4||nh>=12||!integer(f[0],0,23,v))return false;
    Hour& a=h[nh++];a.hour=uint8_t(v);if(!integer(f[1],-200,200,v))return false;a.t=int16_t(v);
    if(!integer(f[2],-1,100,v)||!copy(a.wind,f[3]))return false;
    a.pop=int8_t(v);
   }else if(line[0]=='D'){
    if(n!=5||nd>=7||!copy(d[nd].name,f[0])||!d[nd].name[0]||!integer(f[1],-200,200,v))return false;
    Day& a=d[nd++];a.hi=int16_t(v);
    if(*f[2]){if(!integer(f[2],-200,200,v))return false;a.lo=int16_t(v);}
    if(!integer(f[3],-1,100,v)||!copy(a.sky,f[4]))return false;
    a.pop=int8_t(v);
   }else if(line[0]=='Q'){
    if(n!=3||alertRow||!integer(f[1],-1,10000,v))return false;
    alertCount=int16_t(v);if(!integer(f[2],-1,86400,v))return false;alertAge=int32_t(v);
    if(!strcmp(f[0],"UNKNOWN")){if(alertCount!=-1||alertAge!=-1)return false;}
    else if(!strcmp(f[0],"OK")||!strcmp(f[0],"STALE")){
     if(alertCount<0||alertAge<0)return false;
     hasAlerts=true;alertsStale=!strcmp(f[0],"STALE");
    }else return false;
    alertRow=true;
   }else if(line[0]=='W'){
    if(n!=2||!hasAlerts||nw>=3||nw>=alertCount||!copy(w[nw].event,f[0])||!copy(w[nw].until,f[1]))return false;
    ++nw;
   }else return false;
  }
  return header&&ended&&hasNear&&alertRow&&(!hasAlerts||nw==(alertCount>3?3:alertCount));
 }
};
struct HttpFrame {
 static constexpr size_t CAP=2048,HEADER_MAX=768;
 char buf[CAP+1]{};
 size_t used=0,bodyAt=0,expected=0;
 bool done=false,bad=false;
 bool push(const char* data,size_t n){
  if(bad||done||n>CAP-used){bad=true;return false;}
  memcpy(buf+used,data,n);used+=n;buf[used]=0;
  if(!bodyAt){
   const char* end=strstr(buf,"\r\n\r\n");
   if(!end){if(used>HEADER_MAX)bad=true;return !bad;}
   bodyAt=size_t(end-buf)+4;
   if(bodyAt>HEADER_MAX||(strncmp(buf,"HTTP/1.0 200 ",13)&&strncmp(buf,"HTTP/1.1 200 ",13))){bad=true;return false;}
   const char* p=strstr(buf,"\r\n");
   bool length=false;
   while(p&&p<end){
    p+=2;if(p>=end)break;
    const char* e=strstr(p,"\r\n");if(!e||e>end){bad=true;return false;}
    if(!strncasecmp(p,"Transfer-Encoding:",18)){bad=true;return false;}
    if(!strncasecmp(p,"Content-Length:",15)){
     if(length){bad=true;return false;}
     const char* a=p+15;while(a<e&&*a==' ')++a;
     char digits[8]{};size_t k=size_t(e-a);
     if(!k||k>=sizeof digits){bad=true;return false;}
     memcpy(digits,a,k);long v=0;
     if(!integer(digits,1,1024,v)){bad=true;return false;}
     length=true;expected=size_t(v);
    }
    p=e;
   }
   if(!length){bad=true;return false;}
  }
  if(used-bodyAt>expected){bad=true;return false;}
  done=used-bodyAt==expected;return true;
 }
 const char* body()const{return buf+bodyAt;}
};
}
