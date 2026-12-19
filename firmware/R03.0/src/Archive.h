#pragma once
#include <SD.h>
#include "EdgeEvidence.h"
#include "BenchRadio.h"
// Local record format v1 (PHOSPHOR implementation brief 01, section A).
// Reuses BenchRadio's already-assigned shared HSPI bus (capSPI) and the SD
// chip select already wired to G12 everywhere else in this firmware (see
// BenchRadio::init and NfcArchive::save) -- this header never opens a second
// SPI instance. Callers (main.cpp) are responsible for checking fieldBusy()
// and the power guard before calling save()/storage(): this header only does
// the mechanical SD work and always leaves the bus released on every exit,
// success or failure, so a denied caller never needs special-case cleanup.
namespace NH {
enum class ArchiveState : uint8_t { Ram, Checking, SdReady, Busy, Saving, Verified, Error, NoCard };
inline const char* archiveStateName(ArchiveState s){
 switch(s){
  case ArchiveState::Ram:return "RAM";
  case ArchiveState::Checking:return "CHECKING";
  case ArchiveState::SdReady:return "SD READY";
  case ArchiveState::Busy:return "BUSY";
  case ArchiveState::Saving:return "SAVING";
  case ArchiveState::Verified:return "VERIFIED";
  case ArchiveState::NoCard:return "NO CARD";
  default:return "ERROR";
 }
}
struct ArchiveStore {
 bool busy=false;              // folded into fieldActive() by the caller: a save in
                                // progress blocks a competing instrument start, same
                                // as the reverse already blocks a save from starting.
 ArchiveState last=ArchiveState::Ram;
 char lastPath[56]{};  // "/evidence/logs/ev1-xxxxxxxx-xxxxxxxx-xxxx.csv" is 45 chars + NUL
 char lastError[24]{};

 // Deselect every other CS on the shared bus, then bring SD up at the frequency
 // and bus object every other SD user already shares. Mirrors NfcArchive::save's
 // startup exactly, so two call sites can't disagree about bus ownership.
 bool mount(){
  pinMode(5,OUTPUT);digitalWrite(5,HIGH);     // LoRa CS (BenchRadio::module)
  pinMode(12,OUTPUT);digitalWrite(12,HIGH);   // SD CS
  if(!BenchRadio::spiStarted){BenchRadio::capSPI.begin(40,39,14,5);BenchRadio::spiStarted=true;}
  if(!SD.begin(12,BenchRadio::capSPI,4000000)){SD.end();digitalWrite(12,HIGH);return false;}
  return true;
 }
 void unmount(){SD.end();digitalWrite(12,HIGH);}

 // One line of the v1 schema for a single frozen row, given the journal's
 // boot/generation/frozenDropped header fields alongside it. Shared by both
 // the writer and the read-back verifier so the two can never drift apart.
 static int line(char* b,size_t cap,uint32_t boot,uint32_t generation,uint32_t frozenDropped,const EvidenceRecord& r){
  return snprintf(b,cap,"1,%lu,%lu,%lu,%lu,%llu,%lu,%lu,%lu,%u,%u,%u,%u,%u\n",
   (unsigned long)boot,(unsigned long)generation,(unsigned long)frozenDropped,
   (unsigned long)r.seq,(unsigned long long)r.ms,(unsigned long)r.heap,(unsigned long)r.faults,
   (unsigned long)r.packets,r.adc,r.flags,r.satellites,r.c5Failures,r.surveyCount);
 }

 // Freezes the journal (oldest-to-newest, via EvidenceJournal::capture) and
 // exports it as one verified CSV segment. Never called with fieldBusy() true
 // or the power guard denying -- the caller checks both before and after
 // setting busy=true, this function only assumes the bus is currently free.
 ArchiveState save(EvidenceJournal& j){
  busy=true;
  j.capture();
  if(!j.frozenCount){strncpy(lastError,"NO SAMPLES",sizeof lastError-1);busy=false;return last=ArchiveState::Error;}
  if(!mount()){strncpy(lastError,"NO SD CARD",sizeof lastError-1);busy=false;return last=ArchiveState::NoCard;}
  last=ArchiveState::Saving;
  // Sized for the worst case "/evidence/logs/ev1-xxxxxxxx-xxxxxxxx-xxxx.csv"
  // (45 chars + NUL = 46); part adds ".part" (+5). Keep in sync with lastPath.
  char path[56],part[64];
  unsigned counter=0;bool free_=false;
  for(;counter<0x10000;++counter){
   snprintf(path,sizeof path,"/evidence/logs/ev1-%08lx-%08lx-%04x.csv",(unsigned long)j.boot,(unsigned long)j.generation,counter);
   snprintf(part,sizeof part,"%s.part",path);
   if(!SD.exists(path)&&!SD.exists(part)){free_=true;break;}
  }
  if(!(SD.exists("/evidence")||SD.mkdir("/evidence"))||!(SD.exists("/evidence/logs")||SD.mkdir("/evidence/logs"))||!free_){
   strncpy(lastError,"SD WRITE FAILED",sizeof lastError-1);unmount();busy=false;return last=ArchiveState::Error;
  }
  File f=SD.open(part,FILE_WRITE);
  if(!f){strncpy(lastError,"SD WRITE FAILED",sizeof lastError-1);unmount();busy=false;return last=ArchiveState::Error;}
  bool ok=true;size_t total=0;
  static const char* header="schema,boot,generation,frozen_dropped,seq,uptime_ms,heap_bytes,faults,packets,adc,flags,satellites,c5_failures,survey_count\n";
  size_t hn=strlen(header);
  if(f.write((const uint8_t*)header,hn)!=hn)ok=false;else total+=hn;
  char buf[160];
  for(unsigned i=0;ok&&i<j.frozenCount;++i){
   int n=line(buf,sizeof buf,j.boot,j.generation,j.frozenDropped,j.frozen[i]);
   if(n<=0||size_t(n)>=sizeof buf||f.write((const uint8_t*)buf,size_t(n))!=size_t(n)){ok=false;break;}
   total+=size_t(n);
  }
  f.flush();f.close();
  if(ok){
   // Reread and compare byte-for-byte against the same deterministic content,
   // rather than trusting the write() return values alone.
   File check=SD.open(part,FILE_READ);
   if(!check||check.size()!=total)ok=false;
   else{
    char back[160];size_t bn=check.read((uint8_t*)back,hn);
    ok=bn==hn&&!memcmp(back,header,hn);
    for(unsigned i=0;ok&&i<j.frozenCount;++i){
     int n=line(buf,sizeof buf,j.boot,j.generation,j.frozenDropped,j.frozen[i]);
     bn=check.read((uint8_t*)back,size_t(n));
     ok=bn==size_t(n)&&!memcmp(back,buf,size_t(n));
    }
   }
   if(check)check.close();
  }
  if(!ok){SD.remove(part);strncpy(lastError,"VERIFY FAILED",sizeof lastError-1);unmount();busy=false;return last=ArchiveState::Error;}
  if(!SD.rename(part,path)){SD.remove(part);strncpy(lastError,"RENAME FAILED",sizeof lastError-1);unmount();busy=false;return last=ArchiveState::Error;}
  File final=SD.open(path,FILE_READ);const bool sized=final&&final.size()==total;if(final)final.close();
  if(!sized){
   // Never leave unverified data under a name that looks like a verified
   // segment: quarantine it with a non-.csv suffix (invisible to the
   // free-slot scan above and to any future browse feature) and fall back
   // to an outright removal if even that rename fails.
   char quarantine[64];snprintf(quarantine,sizeof quarantine,"%s.badsize",path);
   if(!SD.rename(path,quarantine))SD.remove(path);
  }
  unmount();busy=false;
  if(!sized){strncpy(lastError,"RENAME SIZE MISMATCH",sizeof lastError-1);return last=ArchiveState::Error;}
  strncpy(lastPath,path,sizeof lastPath-1);lastError[0]=0;
  return last=ArchiveState::Verified;
 }

 // Usable total/free space, mount-only (no write). Unknown fields report as
 // such rather than a fabricated number, per spec.
 bool storage(uint64_t& total,uint64_t& used){
  busy=true;
  bool ok=mount();
  if(ok){total=SD.totalBytes();used=SD.usedBytes();}
  unmount();busy=false;return ok;
 }
};
}
