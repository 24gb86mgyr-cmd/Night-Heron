#include "AdvUplink.h"
namespace NHAdv {
void Client::fault(){state_=State::Fault;session_=0;have_deadline_=partial_active_=false;inbox_count_=0;ui_.clear();ch_.close();}
void Client::disconnect(){if(state_==State::Active&&ch_.authenticated())send(NHLink::RecordKind::End);fault();}
void Client::start(uint32_t now){session_=0;next_=1;reader_=NHLink::RecordReader{};have_deadline_=partial_active_=false;state_=State::WaitingOffer;deadline_=now+10000;have_deadline_=true;last_heartbeat_=now;ui_.clear();if(!ch_.authenticated())fault();}
bool Client::send(NHLink::RecordKind kind,NHLink::Event e){if(!session_||!ch_.authenticated())return false;NHLink::Record r{};r.kind=kind;r.session=session_;r.event=e;uint8_t wire[NHLink::RecordSize];return NHLink::from(kind,NHLink::Sender::ADV)&&NHLink::encodeRecord(r,wire,sizeof wire)&&ch_.write_all(wire,sizeof wire);}
void Client::poll(uint32_t now,bool revoked){
 if(state_==State::Offline||state_==State::Fault)return;
 // Revocation is checked independently of available TLS records.
 if(revoked||!ch_.authenticated()){fault();return;}
 if(have_deadline_&&uint32_t(now-deadline_)<0x80000000u){fault();return;}
 if(partial_active_&&uint32_t(now-partial_since_)>=3000){fault();return;}
 if(state_==State::PendingConsent){if(ui_.rejected()){fault();return;}if(ui_.approved()){state_=State::WaitingReady;}}
 // Nonblocking transport read: 0 = no bytes, negative = EOF/error.
 uint8_t bytes[64];int n=ch_.read(bytes,sizeof bytes);if(n<0||n>int(sizeof bytes)){fault();return;}
 for(int i=0;i<n;++i){NHLink::Record r{};if(reader_.boundary()){partial_since_=now;partial_active_=true;}auto rr=reader_.push(bytes[i],r);if(rr==NHLink::RecordRead::Complete)partial_active_=false;if(rr==NHLink::RecordRead::Fault){fault();return;}if(rr!=NHLink::RecordRead::Complete)continue;
  if(!NHLink::from(r.kind,NHLink::Sender::P4)){fault();return;}
  if(state_==State::WaitingOffer&&r.kind==NHLink::RecordKind::Offer){if(!history_->accept(r.session)){fault();return;}session_=r.session;ui_.show(r.comparison);state_=State::PendingConsent;deadline_=now+20000;have_deadline_=true;}
  else if(state_==State::WaitingReady&&r.kind==NHLink::RecordKind::Ready&&r.session==session_){state_=State::Active;have_deadline_=false;last_heartbeat_=now;}
  else if(r.kind==NHLink::RecordKind::End&&r.session==session_){fault();return;}
  else if(r.kind==NHLink::RecordKind::Display){
   // Mirror rows are advisory and bounded; the oldest is dropped if the
   // foreground has not drained them yet. No input authority is granted.
   if(state_!=State::Active||r.session!=session_){fault();return;}
   if(inbox_count_==sizeof inbox_/sizeof inbox_[0]){
    for(unsigned i=1;i<inbox_count_;++i)inbox_[i-1]=inbox_[i];
    --inbox_count_;}
   inbox_[inbox_count_++]=r.display;
  }
  else {fault();return;}
 }
 if(state_==State::Active&&uint32_t(now-last_heartbeat_)>=5000){if(!send(NHLink::RecordKind::Heartbeat)){fault();return;}last_heartbeat_=now;}
}
bool Client::nav(NHLink::NavAction action){
 if(state_!=State::Active||!ch_.authenticated()||!NHLink::navValid(action))return false;
 NHLink::Record r{};r.kind=NHLink::RecordKind::Nav;r.session=session_;r.nav=action;
 uint8_t wire[NHLink::RecordSize];
 return NHLink::encodeRecord(r,wire,sizeof wire)&&ch_.write_all(wire,sizeof wire);
}
bool Client::takeDisplay(NHLink::Display& out){
 if(!inbox_count_)return false;
 out=inbox_[0];
 for(unsigned i=1;i<inbox_count_;++i)inbox_[i-1]=inbox_[i];
 --inbox_count_;return true;
}
bool Client::key(NHLink::Kind kind,uint8_t ascii){
 if(state_!=State::Active||!ch_.authenticated())return false;
 if(next_==0||next_==UINT32_MAX){fault();return false;}
 NHLink::Event e{kind,next_,ascii};if(!NHLink::valid(e)){fault();return false;}
 if(!send(NHLink::RecordKind::Input,e)){fault();return false;}
 ++next_;return true;
}
}
