#pragma once
#include "PowerIntegrity.h"
#include "SharedSd.h"
#include <Preferences.h>
#include <cstdio>
#include <cstring>

namespace NH {
struct FaultStorage {
 enum Target:uint8_t { Ram, Flash, Card };
 static const char* name(Target t){return t==Flash?"FLASH":t==Card?"SD":"RAM";}
 struct Entry {uint32_t boot;FaultRecord fault;};
 struct History {
  uint32_t count=0;
  Entry rows[16]{};
  void append(Entry e){
   if(count==16){memmove(rows,rows+1,15*sizeof(Entry));--count;}
   rows[count++]=e;
  }
 };
 Target target=Ram, draft=Ram;
 const char* status="RAM ONLY";
 uint32_t saved=0,lastAttempt=0,missed=0;
 uint32_t cursors[3]{},losses[3]{};
 bool cardDamaged=false;
 void load(){
  Preferences p;
  if(!p.begin("nh-fault",true))return;
  uint8_t t=0;
  if(p.getBytesLength("dest")==1&&p.getBytes("dest",&t,1)==1&&t<=Card)target=draft=Target(t);
  p.end();
  status=target==Ram?"RAM ONLY":"WAITING FOR FAULTS";
 }
 void cycle(int step){draft=Target((int(draft)+step+3)%3);}
 bool apply(bool power){
  if(!power){status="POWER HOLD";return false;}
  if(target!=draft){
   Preferences p;
   if(!p.begin("nh-fault",false)){status="CONFIG OPEN FAILED";return false;}
   bool ok=p.putBytes("dest",&draft,1)==1;
   p.end();
   if(!ok){status="CONFIG WRITE FAILED";return false;}
   cursors[target]=saved;losses[target]=missed;
   target=draft;saved=cursors[target];missed=losses[target];
  }
  status=target==Ram?"RAM ONLY":"DESTINATION SET";
  return true;
 }
 static bool read(Preferences& p,History& h){
  if(!p.isKey("events"))return true;
  return p.getBytesLength("events")==sizeof h&&p.getBytes("events",&h,sizeof h)==sizeof h&&h.count<=16;
 }
 static bool history(History& h){
  Preferences p;
  if(!p.begin("nh-fault",true))return false;
  bool ok=read(p,h);p.end();return ok;
 }
 static bool flash(const FaultRing& ring,unsigned first,uint32_t boot){
  Preferences p;
  if(!p.begin("nh-fault",false))return false;
  History h{},check{};
  bool ok=read(p,h);
  if(ok){
   for(unsigned i=first;i<ring.count;++i){
    const auto& f=ring.at(i);
    if(h.count&&h.rows[h.count-1].boot==boot&&h.rows[h.count-1].fault.seq>=f.seq)continue;
    h.append({boot,f});
   }
   ok=p.putBytes("events",&h,sizeof h)==sizeof h&&read(p,check)&&!memcmp(&h,&check,sizeof h);
  }
  p.end();return ok;
 }
 bool card(const FaultRing& ring,unsigned first,uint32_t boot){
  if(cardDamaged){status="SD ROLLBACK FAILED";return false;}
  SharedSd sd;
  if(!sd.begin()){status="SD MOUNT FAILED";return false;}
  const char* path="/night-heron/faults.csv";
  status="SD WRITE FAILED";
  if(!SD.exists("/night-heron")&&!SD.mkdir("/night-heron"))return false;
  File f=SD.open(path,FILE_APPEND);
  if(!f)return false;
  const size_t offset=f.size();
  char buf[768]{};
  size_t used=0;
  // At most eight rows per pass. Never truncate a full log.
  unsigned end=first+8<ring.count?first+8:ring.count;
  for(unsigned i=first;i<end;++i){
   auto& r=ring.at(i);
   int n=snprintf(buf+used,sizeof buf-used,"%lu,%lu,%lu,%u,%u,%lu\n",
    (unsigned long)boot,(unsigned long)r.seq,(unsigned long)r.ms,unsigned(r.code),unsigned(r.mv),(unsigned long)r.detail);
   if(n<=0||size_t(n)>=sizeof buf-used){f.close();return false;}
   used+=n;
  }
  if(offset>256*1024-used){f.close();status="SD LOG FULL";return false;}
  // A short append must not stay on the card. The next pass only verifies
  // its own tail, so torn bytes would corrupt the previous row and still
  // be reported as WRITE VERIFIED.
  auto rollBack=[&](File& file){return file.seek(offset)&&file.truncate(uint32_t(offset));};
  size_t wrote=f.write((const uint8_t*)buf,used);
  f.flush();
  if(wrote!=used){
   bool rolled=rollBack(f);
   f.close();
   if(!rolled){cardDamaged=true;status="SD ROLLBACK FAILED";}
   else status="SD WRITE FAILED";
   return false;
  }
  f.close();
  File check=SD.open(path,FILE_READ);
  char back[sizeof buf];
  bool ok=check&&check.size()==offset+used&&check.seek(offset)&&
   check.read((uint8_t*)back,used)==used&&!memcmp(buf,back,used);
  if(check)check.close();
  if(!ok){
   File repair=SD.open(path,FILE_APPEND);
   bool rolled=repair&&rollBack(repair);
   if(repair)repair.close();
   if(!rolled){cardDamaged=true;status="SD ROLLBACK FAILED";}
   else status="SD VERIFY FAILED";
   return false;
  }
  saved=ring.at(end-1).seq;
  return true;
 }
 void tick(uint32_t now,const FaultRing& ring,uint32_t boot,bool safe){
  if(target==Ram||!ring.count||ring.seq==saved||!safe)return;
  if(uint32_t(now-lastAttempt)<10000)return;
  lastAttempt=now;
  unsigned first=0;
  while(first<ring.count&&ring.at(first).seq<=saved)++first;
  if(first==ring.count)return;
  const auto gap=ring.at(first).seq-saved-1;
  if(target==Flash){
   if(!flash(ring,first,boot)){status="FLASH WRITE FAILED";return;}
   saved=ring.seq;
  }else if(!card(ring,first,boot))return;
  missed+=gap;status="WRITE VERIFIED";
 }
};
}
