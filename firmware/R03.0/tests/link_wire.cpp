#include "../../shared/LinkWire.h"
#include <cassert>
#include <cstring>
using namespace NHLink;
static Record offer(uint64_t id,uint32_t code){Record r{};r.kind=RecordKind::Offer;r.session=id;r.comparison=code;return r;}
static Record input(uint64_t id,uint32_t seq,uint8_t c){Record r{};r.kind=RecordKind::Input;r.session=id;r.event={Kind::Text,seq,c};return r;}
int main(){
 // v2 framing is fixed and self-describing within an authenticated stream.
 assert(RecordSize==64 && WireVersion==2);
 uint8_t wire[RecordSize]{};
 Record back{};
 assert(encodeRecord(offer(7,424242),wire,sizeof wire));
 assert(wire[0]=='N'&&wire[1]=='H'&&wire[2]==2);
 assert(decodeRecord(wire,sizeof wire,back));
 assert(back.kind==RecordKind::Offer&&back.session==7&&back.comparison==424242);
 // Direction is enforced for every new kind.
 assert(from(RecordKind::Display,Sender::P4));
 assert(!from(RecordKind::Display,Sender::ADV));
 assert(from(RecordKind::Nav,Sender::ADV));
 assert(!from(RecordKind::Nav,Sender::P4));
 // Nav has a closed value set and no text payload.
 Record nav{};nav.kind=RecordKind::Nav;nav.session=9;nav.nav=NavAction::FocusNext;
 assert(encodeRecord(nav,wire,sizeof wire)&&decodeRecord(wire,sizeof wire,back));
 assert(back.nav==NavAction::FocusNext&&back.kind==RecordKind::Nav);
 nav.nav=static_cast<NavAction>(0);assert(!encodeRecord(nav,wire,sizeof wire));
 nav.nav=static_cast<NavAction>(8);assert(!encodeRecord(nav,wire,sizeof wire));
 // Display rows are bounded, printable and fully specified.
 Record row{};row.kind=RecordKind::Display;row.session=9;
 row.display.op=DisplayOp::Line;row.display.row=2;row.display.length=5;
 memcpy(row.display.text,"HELP>",5);
 assert(encodeRecord(row,wire,sizeof wire)&&decodeRecord(wire,sizeof wire,back));
 assert(back.display.row==2&&back.display.length==5&&!strcmp(back.display.text,"HELP>"));
 row.display.row=MirrorRows;assert(!encodeRecord(row,wire,sizeof wire));
 row.display.row=0;row.display.length=0;memset(row.display.text,0,sizeof row.display.text);
 assert(encodeRecord(row,wire,sizeof wire)); // a blank row clears mirror text
 row.display.length=MirrorText+1;assert(!encodeRecord(row,wire,sizeof wire));
 row.display.length=3;memset(row.display.text,0,sizeof row.display.text);
 row.display.text[0]=0x7f;assert(!encodeRecord(row,wire,sizeof wire));
 row.display.text[0]='A';row.display.text[1]='B';row.display.text[2]='C';
 assert(encodeRecord(row,wire,sizeof wire));
 wire[16]=0x01;assert(!decodeRecord(wire,sizeof wire,back)); // trailing junk
 assert(encodeRecord(row,wire,sizeof wire));
 wire[2]=1;assert(!decodeRecord(wire,sizeof wire,back));   // v1 rejected
 // Input keeps its contiguous-sequence contract and its wire identity.
 Record typed=input(11,1,'A');
 assert(encodeRecord(typed,wire,sizeof wire)&&decodeRecord(wire,sizeof wire,back));
 assert(back.event.kind==Kind::Text&&back.event.sequence==1&&back.event.text=='A');
 // Byte-at-a-time reader handles split reads and faults once, permanently.
 RecordReader reader;Record got{};
 uint8_t bytes[RecordSize];assert(encodeRecord(offer(3,9),bytes,sizeof bytes));
 for(unsigned i=0;i<RecordSize-1;++i) assert(reader.push(bytes[i],got)==RecordRead::Incomplete);
 assert(reader.push(bytes[RecordSize-1],got)==RecordRead::Complete);
 assert(got.session==3);
 assert(reader.boundary());
 uint8_t bad[RecordSize];assert(encodeRecord(offer(3,9),bad,sizeof bad));bad[40]=1;
 for(unsigned i=0;i<RecordSize-1;++i) reader.push(bad[i],got);
 assert(reader.push(bad[RecordSize-1],got)==RecordRead::Fault);
 assert(reader.faulted());
 uint8_t more[RecordSize]{};assert(reader.push(more[0],got)==RecordRead::Fault);
 // A zero session is never valid, and an all-zero record is not a record.
 Record zero{};zero.kind=RecordKind::Ready;assert(!encodeRecord(zero,wire,sizeof wire));
 uint8_t zeros[RecordSize]{};assert(!decodeRecord(zeros,sizeof zeros,back));
}
