#include "AdvUplink.h"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace NHAdv;
struct TestChannel : Channel {
 bool auth=true, fail_write=false; uint8_t rx[64]{}; size_t pending=0; int sent=0, closes=0;
 NHLink::Record last_sent{};
 bool authenticated() const override {return auth;}
 int read(uint8_t* dst,size_t cap) override {
  size_t n=pending<cap?pending:cap;
  if(n){std::memcpy(dst,rx,n);std::memmove(rx,rx+n,pending-n);pending-=n;}
  return int(n);
 }
 bool write_all(const uint8_t* data,size_t n) override {
  if(fail_write)return false;
  if(!NHLink::decodeRecord(data,n,last_sent))return false;
  ++sent;return true;
 }
 void close() override {auth=false;pending=0;++closes;}
 void reconnect(){auth=true;pending=0;fail_write=false;}
 void enqueue(NHLink::Record r){
  assert(pending+NHLink::RecordSize<=sizeof(rx));
  assert(NHLink::encodeRecord(r,rx+pending,NHLink::RecordSize));pending+=NHLink::RecordSize;
 }
};
struct TestConsent : Consent {
 bool yes=false,no=false;int shown=0,clears=0;uint32_t code=0;
 void show(uint32_t c) override {code=c;++shown;}
 bool approved() override {return yes;}
 bool rejected() override {return no;}
 void clear() override {yes=no=false;++clears;}
};
NHLink::Record offer(uint64_t id,uint32_t code=123456){NHLink::Record r{};r.kind=NHLink::RecordKind::Offer;r.session=id;r.comparison=code;return r;}
NHLink::Record ready(uint64_t id){NHLink::Record r{};r.kind=NHLink::RecordKind::Ready;r.session=id;return r;}
int main(){
 TestChannel wire;TestConsent ui;Client client(wire,ui);
 client.start(0);wire.enqueue(offer(111));client.poll(1,false);
 assert(client.state()==State::PendingConsent&&ui.code==123456);
 assert(!client.key(NHLink::Kind::Text,'A'));
 ui.yes=true;client.poll(2,false);assert(client.state()==State::WaitingReady);
 wire.enqueue(ready(111));client.poll(3,false);assert(client.state()==State::Active);
 assert(client.key(NHLink::Kind::Text,'A'));
 assert(wire.last_sent.event.sequence==1);
 client.disconnect();assert(client.state()==State::Fault);
 assert(!client.key(NHLink::Kind::Text,'B'));
 // Reconnect with same client object: old session must not be resumed.
 wire.reconnect();client.start(100);wire.enqueue(offer(111));client.poll(101,false);
 assert(client.state()==State::Fault);
 wire.reconnect();client.start(200);wire.enqueue(offer(222,654321));client.poll(201,false);
 assert(client.state()==State::PendingConsent&&ui.code==654321);
 assert(!client.key(NHLink::Kind::Text,'C'));
 ui.yes=true;client.poll(202,false);
 wire.enqueue(ready(111));client.poll(203,false);
 assert(client.state()==State::Fault); // stale READY fails closed
 wire.reconnect();client.start(300);wire.enqueue(offer(333));client.poll(301,false);
 ui.yes=true;client.poll(302,false);wire.enqueue(ready(333));client.poll(303,false);
 assert(client.state()==State::Active);
 assert(client.key(NHLink::Kind::Text,'D'));
 assert(wire.last_sent.session==333&&wire.last_sent.event.sequence==1);
 // Even with an empty mailbox, revocation must close the session.
 client.poll(304,true);assert(client.state()==State::Fault);
 assert(!client.key(NHLink::Kind::Enter));
 // A -> B -> A and initial offer deadline; cache is only defense-in-depth.
 wire.reconnect();client.start(400);wire.enqueue(offer(111));client.poll(401,false);assert(client.state()==State::Fault);
 wire.reconnect();client.start(500);client.poll(10499,false);assert(client.state()==State::WaitingOffer);
 client.poll(10500,false);assert(client.state()==State::Fault);
 wire.reconnect();client.start(0xfffffff0u);client.poll(9983,false);assert(client.state()==State::WaitingOffer);
 client.poll(9984,false);assert(client.state()==State::Fault);
 std::cout<<"PASS pairing recovery: new session, old-offer rejection, stale READY, READY gate, sequence reset, empty-mailbox revocation\n";
}
