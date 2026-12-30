#include "AdvUplink.h"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace NHAdv;
struct T:Channel {bool auth=true;uint8_t in[32]{};size_t n=0;bool authenticated()const override{return auth;}int read(uint8_t*out,size_t cap)override{size_t m=n<cap?n:cap;std::memcpy(out,in,m);n=0;return int(m);}bool write_all(const uint8_t*,size_t)override{return true;}void close()override{auth=false;}void push(const NHLink::Record&r){assert(NHLink::encodeRecord(r,in,19));n=19;}};
struct U:Consent {bool yes=false;void show(uint32_t)override{}bool approved()override{return yes;}bool rejected()override{return false;}void clear()override{}};
int main(){
 NHLink::Record offer{};offer.kind=NHLink::RecordKind::Offer;offer.session=123;offer.comparison=42;
 T t;U u;Client c(t,u);c.start(0);t.push(offer);c.poll(1,false);assert(c.state()==State::PendingConsent);
 // Incoming INPUT from P4 violates direction and must close.
 NHLink::Record input{};input.kind=NHLink::RecordKind::Input;input.session=123;input.event={NHLink::Kind::Text,1,'A'};
 t.push(input);c.poll(2,false);assert(c.state()==State::Fault);
 T t2;U u2;Client c2(t2,u2);c2.start(0);t2.push(offer);c2.poll(1,false);u2.yes=true;c2.poll(2,false);
 NHLink::Record ready{};ready.kind=NHLink::RecordKind::Ready;ready.session=999;t2.push(ready);c2.poll(3,false);assert(c2.state()==State::Fault);
 T t3;U u3;Client c3(t3,u3);c3.start(0);t3.push(offer);c3.poll(1,false);assert(c3.state()==State::PendingConsent);
 // Partial TLS application record remains incomplete, then times out.
 t3.in[0]='N';t3.n=1;c3.poll(2,false);c3.poll(3003,false);assert(c3.state()==State::Fault);
 T t4;U u4;Client c4(t4,u4);c4.start(0);t4.push(offer);c4.poll(1,false);u4.yes=true;c4.poll(2,false);ready.session=123;t4.push(ready);c4.poll(3,false);assert(c4.state()==State::Active);
 c4.disconnect();assert(c4.state()==State::Fault);assert(!c4.key(NHLink::Kind::Text,'Z'));
 std::cout<<"PASS: wrong direction, mismatched READY, partial record timeout, disconnect invalidation\n";
}
