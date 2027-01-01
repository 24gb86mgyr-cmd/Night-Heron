#include "../src/AdvUplink.h"
#include "../src/AdvUplink.cpp"
#include <cassert>
#include <cstring>
#include <vector>
using namespace NHAdv;
using namespace NHLink;
struct FakeChannel : Channel {
 std::vector<uint8_t> in,out;size_t pos=0;bool authed=true;
 bool authenticated()const override{return authed;}
 int read(uint8_t* b,size_t n)override{
  if(!authed||pos>=in.size())return 0;
  size_t k=in.size()-pos;if(k>n)k=n;
  memcpy(b,in.data()+pos,k);pos+=k;return int(k);
 }
 bool write_all(const uint8_t* b,size_t n)override{out.insert(out.end(),b,b+n);return true;}
 void close()override{authed=false;}
 void feed(const Record& r){
  uint8_t bytes[RecordSize]{};assert(encodeRecord(r,bytes,sizeof bytes));
  in.insert(in.end(),bytes,bytes+sizeof bytes);
 }
};
struct FakeConsent : Consent {
 uint32_t shown=0;bool ok=false,no=false;unsigned clears=0;
 void show(uint32_t code)override{shown=code;ok=false;}
 bool approved()override{return ok;}
 bool rejected()override{return no;}
 void clear()override{shown=0;ok=false;++clears;}
};
static Record offer(uint64_t id,uint32_t code){Record r{};r.kind=RecordKind::Offer;r.session=id;r.comparison=code;return r;}
static Record ready(uint64_t id){Record r{};r.kind=RecordKind::Ready;r.session=id;return r;}
int main(){
 FakeChannel ch;FakeConsent ui;Client client(ch,ui);
 client.start(1000);assert(client.state()==State::WaitingOffer);
 ch.feed(offer(0x1122334455667788ull,123456));
 client.poll(1000,false);
 assert(client.state()==State::PendingConsent&&ui.shown==123456);
 ui.ok=true;client.poll(1100,false);assert(client.state()==State::WaitingReady);
 ch.feed(ready(0x1122334455667788ull));client.poll(1200,false);
 assert(client.state()==State::Active);
 // Input records carry the shared contiguous sequence from one.
 assert(client.key(Kind::Text,'A'));
 Record sent{};
 assert(ch.out.size()==RecordSize);
 assert(decodeRecord(ch.out.data(),RecordSize,sent));
 assert(sent.kind==RecordKind::Input&&sent.event.sequence==1&&sent.event.text=='A');
 assert(client.key(Kind::Text,'B'));
 assert(decodeRecord(ch.out.data()+RecordSize,RecordSize,sent));
 assert(sent.event.sequence==2&&sent.event.text=='B');
 // Navigation shares the authenticated session but consumes no sequence.
 const size_t before=ch.out.size();
 assert(client.nav(NavAction::FocusNext));
 assert(ch.out.size()==before+RecordSize);
 assert(decodeRecord(ch.out.data()+before,RecordSize,sent));
 assert(sent.kind==RecordKind::Nav&&sent.nav==NavAction::FocusNext);
 assert(client.key(Kind::Enter));
 assert(decodeRecord(ch.out.data()+ch.out.size()-RecordSize,RecordSize,sent));
 assert(sent.event.sequence==3);
 // A bounded mirror row is delivered to the foreground exactly once.
 Record mirror{};mirror.kind=RecordKind::Display;mirror.session=0x1122334455667788ull;
 mirror.display.op=DisplayOp::Line;mirror.display.row=1;mirror.display.length=6;
 memcpy(mirror.display.text,"HIZ> 1",6);
 ch.feed(mirror);client.poll(1300,false);
 Display row{};
 assert(client.takeDisplay(row)&&row.row==1&&!strcmp(row.text,"HIZ> 1"));
 assert(!client.takeDisplay(row));
 // A mirror row from another session is a protocol fault.
 mirror.session=42;ch.feed(mirror);client.poll(1400,false);
 assert(client.state()==State::Fault&&!ch.authed);
 // Local revocation closes the channel and clears consent without sending.
 FakeChannel ch2;FakeConsent ui2;Client c2(ch2,ui2);
 c2.start(0);ch2.feed(offer(7,99));c2.poll(0,false);assert(ui2.shown==99);
 c2.poll(10,true);assert(c2.state()==State::Fault&&!ch2.authed);
 // A reconnected peer replays an old session id: refused, no replay of input.
 FakeChannel ch3;FakeConsent ui3;Client c3(ch3,ui3);
 c3.start(0);ch3.feed(offer(7,99));c3.poll(0,false);ui3.ok=true;c3.poll(1,false);
 ch3.feed(ready(7));c3.poll(2,false);assert(c3.state()==State::Active);
 assert(c3.key(Kind::Text,'X'));
 c3.start(5000);ch3.feed(offer(7,99));c3.poll(5000,false);
 assert(c3.state()==State::Fault);
}
