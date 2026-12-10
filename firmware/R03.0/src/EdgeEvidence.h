#pragma once
#include <stdint.h>
namespace NH {
constexpr char EDGE_VERSION[]="R03.2-EDGE-WEXP";
enum EvidenceFlag:uint16_t {PowerCaution=1,WifiUp=2,C5Online=4,FieldBusy=8,GnssLive=16,NfcResult=32,NfcFault=64,RadioRx=128,RadioFault=256,BleActive=512,SurveyActive=1024,PeerFresh=2048,PeerKnown=4096};
struct EvidenceSample {uint64_t ms=0;uint32_t heap=0,faults=0,packets=0;uint16_t adc=0,flags=0;uint8_t satellites=255,c5Failures=0,surveyCount=0;};
struct EvidenceRecord {uint64_t ms;uint32_t seq,heap,faults,packets;uint16_t adc,flags;uint8_t satellites,c5Failures,surveyCount;};
static_assert(sizeof(EvidenceRecord)<=32,"record budget");
struct EvidenceJournal {
 static constexpr unsigned CAP=64,PAGE=8;
 EvidenceRecord rows[CAP]{},frozen[CAP]{};
 uint32_t sequence=0,dropped=0,generation=0,frozenDropped=0,boot=0;
 unsigned first=0,count=0,frozenCount=0;
 const EvidenceRecord& at(unsigned i)const{return rows[(first+i)%CAP];}
 bool sample(const EvidenceSample& s){
  if(count){const auto& last=at(count-1);if(s.ms<last.ms)return false;const auto dt=s.ms-last.ms;if(dt<250||(dt<5000&&s.flags==last.flags&&s.faults==last.faults))return false;}
  unsigned i=(first+count)%CAP;if(count==CAP){i=first;first=(first+1)%CAP;if(dropped!=UINT32_MAX)++dropped;}else ++count;
  rows[i]={s.ms,++sequence,s.heap,s.faults,s.packets,s.adc,s.flags,s.satellites,s.c5Failures,s.surveyCount};return true;
 }
 void capture(){for(unsigned i=0;i<count;++i)frozen[i]=at(i);frozenCount=count;frozenDropped=dropped;if(++generation==0)++generation;}
 unsigned pages()const{return (frozenCount+PAGE-1)/PAGE;}
 const EvidenceRecord* pageRow(unsigned page,unsigned row)const{if(!generation||!page||page>pages()||row>=PAGE)return nullptr;unsigned i=(page-1)*PAGE+row;return i<frozenCount?&frozen[i]:nullptr;}
};
static_assert(sizeof(EvidenceJournal)<4300,"journal budget");
inline bool evidencePage(const char* s,unsigned& p){if(!s||s[0]<'1'||s[0]>'8'||s[1])return false;p=unsigned(s[0]-'0');return true;}
}
