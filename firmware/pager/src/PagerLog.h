#pragma once
// Received messages and unsent drafts. They survive a power cut: messages are appended one record at a
// time, each with a checksum, so a cut can only cost the record being written. Two files take turns.
#include <Arduino.h>
#include <FS.h>
#include <string.h>
namespace Pager {
constexpr size_t CONV=8;            // 'D' + the first 7 bytes of a contact's key, or 'C' + 7 bytes of a hash of the channel's
constexpr size_t TEXT=161,NAME=24;
struct Message{
 uint32_t id,senderTime,time,up;     // time: our clock; up: seconds since this power-on
 uint8_t conv[CONV];char from[NAME],text[TEXT];
 uint16_t boot;uint8_t hops;int8_t snr4;bool unread,sure; // sure: our clock was right when it arrived
};
struct Draft{uint8_t conv[CONV]{};char text[TEXT]{};};
class Log{
public:
 static constexpr unsigned KEEP=64,DRAFTS=6;
private:
 enum:uint8_t{Arrived=1,ReadUpTo=2};
 struct Record{uint8_t kind,pad[3];Message m;uint32_t sum;};
 struct DraftFile{uint32_t magic;Draft d[DRAFTS];uint32_t sum;};
 static constexpr uint32_t DRAFT_MAGIC=0x4E484431; // "NHD1"
 static constexpr unsigned SEGMENT=KEEP;          // records per file, arrivals and read marks
 fs::FS* fs=nullptr;Message ring[KEEP]{};unsigned first=0,n=0;uint32_t nextId=1;unsigned segment=0,used=0;
 static uint32_t sumOf(const void* p,size_t len){const uint8_t* b=static_cast<const uint8_t*>(p);uint32_t h=2166136261u;while(len--)h=(h^*b++)*16777619u;return h;}
 static const char* file(unsigned s){return s?"/pager1.log":"/pager0.log";}
 void put(const Message& m){unsigned i=(first+n)%KEEP;if(n==KEEP){i=first;first=(first+1)%KEEP;}else ++n;ring[i]=m;}
 void apply(const Record& r){if(r.kind==Arrived){if(r.m.id>=nextId){put(r.m);nextId=r.m.id+1;}}else if(r.kind==ReadUpTo){for(unsigned i=0;i<n;++i){Message& m=(*this)[i];if(m.id<=r.m.id&&!memcmp(m.conv,r.m.conv,CONV))m.unread=false;}}}
 // Returns true if the file ends in something that is not a whole, intact record.
 bool load(unsigned s,uint32_t& firstId,unsigned& count,bool use){
  count=0;firstId=0;File f=fs->open(file(s),"r");if(!f)return false;Record r;
  while(f.read(reinterpret_cast<uint8_t*>(&r),sizeof r)==sizeof r){ // stops at the first damaged record: nothing good follows it
   if(r.sum!=sumOf(&r,offsetof(Record,sum)))break;r.m.from[NAME-1]=r.m.text[TEXT-1]=0;if(!count)firstId=r.m.id;++count;if(use)apply(r);}
  const bool damaged=f.size()!=count*sizeof r;f.close();return damaged;
 }
 bool append(const Record& r){
  if(!fs)return false;if(used>=SEGMENT){segment^=1;used=0;fs->remove(file(segment));}
  File f=fs->open(file(segment),"a",true);if(!f)return false;const bool ok=f.write(reinterpret_cast<const uint8_t*>(&r),sizeof r)==sizeof r;f.close();if(ok)++used;else used=SEGMENT;return ok;
 }
 Record record(uint8_t kind,const Message& m){Record r;memset(&r,0,sizeof r);r.kind=kind;r.m=m;r.sum=sumOf(&r,offsetof(Record,sum));return r;}
public:
 static constexpr size_t RECORD=sizeof(Record),DRAFT_FILE=sizeof(DraftFile);
 Draft drafts[DRAFTS];bool failed=false; // failed: something could not be stored, and says so on screen
 void begin(fs::FS& f){
  fs=&f;uint32_t id0,id1;unsigned c0,c1;const bool bad0=load(0,id0,c0,false),bad1=load(1,id1,c1,false);
  const unsigned older=c0&&c1?(id0<id1?0:1):c0?1:0;uint32_t x;unsigned c;load(older,x,c,true);load(older^1,x,c,true);
  segment=older^1;used=c;
  // Nothing after a damaged record would ever be read again, so write what was read to a clean file.
  if(segment?bad1:bad0){fs->remove(file(segment));used=0;for(unsigned i=0;i<n;++i)if((*this)[i].id>=x&&c)append(record(Arrived,(*this)[i]));}
  DraftFile d;bool ok=false;for(const char* name:{"/drafts.dat","/drafts.new"}){File h=fs->open(name,"r");if(!h)continue;ok=h.read(reinterpret_cast<uint8_t*>(&d),sizeof d)==sizeof d&&d.magic==DRAFT_MAGIC&&d.sum==sumOf(&d,offsetof(DraftFile,sum));h.close();if(ok)break;}
  if(ok)for(unsigned i=0;i<DRAFTS;++i){drafts[i]=d.d[i];drafts[i].text[TEXT-1]=0;}
 }
 unsigned size()const{return n;}
 Message& operator[](unsigned i){return ring[(first+i)%KEEP];} // 0 is the oldest
 // Returns false for a copy: the sender repeats a direct message it got no acknowledgement for.
 bool add(Message m,bool direct){
  if(direct)for(unsigned i=0;i<n;++i){const Message& o=(*this)[i];if(o.senderTime==m.senderTime&&!memcmp(o.conv,m.conv,CONV)&&!strcmp(o.text,m.text))return false;}
  m.id=nextId++;m.unread=true;put(m);if(!append(record(Arrived,m)))failed=true;return true;
 }
 unsigned unread(const uint8_t* conv=nullptr){unsigned k=0;for(unsigned i=0;i<n;++i){const Message& m=(*this)[i];k+=m.unread&&(!conv||!memcmp(m.conv,conv,CONV));}return k;}
 bool markRead(const uint8_t* conv){Message last{};bool any=false;for(unsigned i=0;i<n;++i){Message& m=(*this)[i];if(m.unread&&!memcmp(m.conv,conv,CONV)){m.unread=false;last=m;any=true;}}if(any&&!append(record(ReadUpTo,last)))failed=true;return any;}
 // Our clock was just set: give everything from this power-on its real time.
 void clockSet(uint16_t boot,uint32_t now,uint32_t up){for(unsigned i=0;i<n;++i){Message& m=(*this)[i];if(m.boot==boot&&!m.sure){m.time=now-(up-m.up);m.sure=true;}}}
 Draft* draft(const uint8_t* conv,bool make=false){for(auto& d:drafts)if(d.conv[0]&&!memcmp(d.conv,conv,CONV))return &d;if(make)for(auto& d:drafts)if(!d.conv[0]||!d.text[0]){memcpy(d.conv,conv,CONV);d.text[0]=0;return &d;}return nullptr;}
 bool saveDrafts(){
  if(!fs)return false;for(auto& d:drafts)if(!d.text[0])memset(&d,0,sizeof d);
  DraftFile d;memset(&d,0,sizeof d);d.magic=DRAFT_MAGIC;for(unsigned i=0;i<DRAFTS;++i){memcpy(d.d[i].conv,drafts[i].conv,CONV);strcpy(d.d[i].text,drafts[i].text);}d.sum=sumOf(&d,offsetof(DraftFile,sum));
  File f=fs->open("/drafts.new","w",true);bool ok=f&&f.write(reinterpret_cast<const uint8_t*>(&d),sizeof d)==sizeof d;if(f)f.close();
  if(ok){fs->remove("/drafts.dat");ok=fs->rename("/drafts.new","/drafts.dat");}if(!ok)failed=true;return ok; // a cut in between leaves one good copy
 }
};
}
