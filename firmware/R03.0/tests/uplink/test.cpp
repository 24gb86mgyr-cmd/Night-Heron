#include "AdvUplink.h"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace NHAdv;
struct Transport:Channel {bool auth=true;bool fail=false;uint8_t in[64]{};size_t in_len=0;int sent=0;NHLink::Record last{};bool authenticated()const override{return auth;}int read(uint8_t*out,size_t cap)override{if(!in_len)return 0;size_t n=in_len<cap?in_len:cap;std::memcpy(out,in,n);std::memmove(in,in+n,in_len-n);in_len-=n;return int(n);}bool write_all(const uint8_t*b,size_t n)override{if(fail)return false;assert(NHLink::decodeRecord(b,n,last));++sent;return true;}void close()override{auth=false;}void push(const NHLink::Record&r){uint8_t b[19];assert(NHLink::encodeRecord(r,b,19));std::memcpy(in+in_len,b,19);in_len+=19;}};
struct UI:Consent {bool yes=false,no=false;int shows=0;void show(uint32_t n)override{assert(n==123456);++shows;}bool approved()override{return yes;}bool rejected()override{return no;}void clear()override{yes=no=false;}};
int main(){
 Transport t;UI u;Client c(t,u);c.start(0);assert(!c.key(NHLink::Kind::Text,'H'));
 NHLink::Record offer{};offer.kind=NHLink::RecordKind::Offer;offer.session=123;offer.comparison=123456;t.push(offer);c.poll(1,false);assert(c.state()==State::PendingConsent);
 assert(!c.key(NHLink::Kind::Text,'H'));u.yes=true;c.poll(2,false);assert(c.state()==State::WaitingReady);
 NHLink::Record ready{};ready.kind=NHLink::RecordKind::Ready;ready.session=123;t.push(ready);c.poll(3,false);assert(c.state()==State::Active);
 assert(c.key(NHLink::Kind::Text,'H'));assert(t.last.kind==NHLink::RecordKind::Input&&t.last.event.sequence==1);
 c.poll(5004,false);assert(t.last.kind==NHLink::RecordKind::Heartbeat);
 c.poll(5005,true);assert(c.state()==State::Fault);assert(!c.key(NHLink::Kind::Enter));
 Transport t2;UI u2;Client c2(t2,u2);c2.start(0);t2.push(ready);c2.poll(1,false);assert(c2.state()==State::Fault);
 Transport t3;UI u3;Client c3(t3,u3);c3.start(0);t3.push(offer);c3.poll(1,false);c3.poll(20002,false);assert(c3.state()==State::Fault);
 std::cout<<"PASS canonical 19-byte records, consent/READY, keyboard sequence, heartbeat, revocation, premature READY, timeout\n";
}
