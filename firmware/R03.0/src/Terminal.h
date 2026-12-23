#pragma once
#include "CommandDictionary.h"
namespace NH {
// Fixed-size volatile scrollback, no heap allocation or persistence.
template<size_t R=96,size_t V=13,size_t C=37> struct BasicScrollback {
 static constexpr size_t COLS=C, ROWS=R, VIEW=V;
 char rows[ROWS][COLS+1]{};bool inputRow[ROWS]{};size_t first=0,count=0,offset=0;
 uint32_t appended=0; // rows ever added, so a caller can tell how long an answer is
 void clear(){first=count=offset=0;}
 void row(const char* s,size_t n,bool input=false){size_t i=(first+count)%ROWS;if(count==ROWS){i=first;first=(first+1)%ROWS;}else ++count;if(n>COLS)n=COLS;memcpy(rows[i],s,n);rows[i][n]=0;inputRow[i]=input;++appended;if(offset)offset=offset<maxOffset()?offset+1:maxOffset();}
 // Long lines break at a space, else after - / , ; or :, else mid-word. Nothing is dropped.
 void append(const char* text,bool input=false){
  char b[COLS+1]{};size_t n=0;
  for(;*text;++text){
   unsigned char c=*text;if(c=='\r')continue;
   if(c=='\n'){row(b,n,input);n=0;continue;}
   if(n==COLS){
    size_t k=n;
    if(c!=' '){size_t i=n;while(i>COLS/3&&b[i-1]!=' ')--i;if(i<=COLS/3){i=n;while(i>COLS/3&&!strchr("-/,;:",b[i-1]))--i;}if(i>COLS/3)k=i;}
    size_t e=k;while(e&&b[e-1]==' ')--e;row(b,e,input);n-=k;memmove(b,b+k,n);
    if(c==' ')continue;
   }
   b[n++]=(c>=32&&c<=126)?char(c):'?';
  }
  if(n)row(b,n,input);
 }
 size_t maxOffset()const{return count>VIEW?count-VIEW:0;}
 void older(){size_t m=maxOffset();offset=offset<m?offset+1:m;}
 void newer(){if(offset)--offset;}
 size_t start()const{return count>VIEW+offset?count-VIEW-offset:0;}
 bool isInput(size_t i)const{return i<count&&inputRow[(first+i)%ROWS];}
 const char* at(size_t i)const{return i<count?rows[(first+i)%ROWS]:"";}
};
using Scrollback=BasicScrollback<>;
// Views match PanelText.h: 6 terminal rows above the prompt, and 4 panel rows, of 23 columns.
using LargeScrollback=BasicScrollback<128,6,23>;
using PanelScrollback=BasicScrollback<48,4,23>;
struct KeyboardLine {
 static constexpr size_t LIMIT=127, HISTORY=12;
 char draft[LIMIT+1]{}, saved[LIMIT+1]{}, commands[HISTORY][LIMIT+1]{};size_t n=0,count=0,cursor=0,pos=0;
 void edit(){cursor=count;}
 void add(char c){if(c>=32&&c<=126&&n<LIMIT){memmove(draft+pos+1,draft+pos,n-pos+1);draft[pos++]=c;++n;edit();}}
 void del(){if(pos){memmove(draft+pos-1,draft+pos,n-pos+1);--pos;--n;edit();}}
 void reset(){n=pos=0;draft[0]=saved[0]=0;cursor=count;}
 void clear(){count=0;reset();}
 void remember(){if(!n)return;if(!count||strcmp(draft,commands[count-1])){if(count==HISTORY){memmove(commands,commands+1,(HISTORY-1)*sizeof commands[0]);--count;}memcpy(commands[count++],draft,n+1);}reset();}
 void load(const char* s){snprintf(draft,sizeof draft,"%s",s);n=strlen(draft);pos=n;}
 void left(){if(pos)--pos;}
 void right(){if(pos<n)++pos;}
 void previous(){if(!count||!cursor)return;if(cursor==count)snprintf(saved,sizeof saved,"%s",draft);load(commands[--cursor]);}
 void next(){if(cursor>=count)return;++cursor;load(cursor==count?saved:commands[cursor]);}
};
}
