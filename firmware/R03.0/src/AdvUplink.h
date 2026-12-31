#pragma once
#include "../../shared/LinkWire.h"
#include <stdint.h>
namespace NHAdv {
enum class State:uint8_t {Offline,WaitingOffer,PendingConsent,WaitingReady,Active,Fault};
// Transport has authenticated peer before any record; read/write are TLS application bytes.
struct Channel {virtual ~Channel()=default;virtual bool authenticated()const=0;virtual int read(uint8_t*,size_t)=0;virtual bool write_all(const uint8_t*,size_t)=0;virtual void close()=0;};
struct Consent {virtual ~Consent()=default;virtual void show(uint32_t)=0;virtual bool approved()=0;virtual bool rejected()=0;virtual void clear()=0;};
// Defense-in-depth across reconnects; TLS binds the actual stream.
class SessionHistory {
 uint64_t seen_[32]{};unsigned next_=0;
public:
 bool accept(uint64_t id){
  if(!id)return false;
  for(auto s:seen_)if(s==id)return false;
  seen_[next_++%32]=id;return true;
 }
};
class Client {
 Channel& ch_;Consent& ui_;NHLink::RecordReader reader_{};
 State state_=State::Offline;uint64_t session_=0;SessionHistory ownedHistory_{};SessionHistory* history_;uint32_t next_=1,deadline_=0,last_heartbeat_=0,partial_since_=0;
 bool have_deadline_=false,partial_active_=false;
 void fault();bool send(NHLink::RecordKind,NHLink::Event={});
 // Bounded mirror inbox. Display records carry no input authority and are
 // dropped (oldest first) rather than faulting when the foreground lags.
 NHLink::Display inbox_[4]{};unsigned inbox_count_=0;
public:
 Client(Channel& ch,Consent& ui,SessionHistory* history=nullptr):ch_(ch),ui_(ui),history_(history?history:&ownedHistory_){}
 void start(uint32_t now);
 void poll(uint32_t now,bool revoked);
 bool key(NHLink::Kind kind,uint8_t ascii=0);
 bool nav(NHLink::NavAction action);
 bool takeDisplay(NHLink::Display& out);
 void disconnect();
 State state()const{return state_;}
};
}
