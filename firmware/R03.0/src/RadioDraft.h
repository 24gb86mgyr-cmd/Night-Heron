#pragma once
#include "RadioPolicy.h"

namespace NH {
struct RadioDraft {
 static constexpr size_t limit=56;
 char data[limit+1]{};
 size_t length=0;
 bool editing=false;
 void edit(TxGuard& guard){guard.clear();editing=true;}
 void review(TxGuard& guard){guard.clear();editing=false;}
 void append(char c){
  if(editing && c>=32 && c<=126 && length<limit){data[length++]=c;data[length]=0;}
 }
 void erase(){if(editing && length)data[--length]=0;}
 bool ready() const {
  if(editing)return false;
  for(size_t i=0;i<length;++i)if(data[i]!=' ')return true;
  return false;
 }
 // Use the same single-use guard as CLI. No text is interpreted as a command.
 bool stage(TxGuard& guard,uint32_t now,const RadioProfile& profile,bool blocked,
            uint8_t* dst,size_t capacity){
  if(blocked||!profile.txProfile()||!ready()||length>capacity||!guard.consume(now))return false;
  memcpy(dst,data,length);
  return true;
 }
};
}
