#include "../LinkWire.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace NHLink;

int main() {
    constexpr uint64_t id=0x0102030405060708ULL;
    Record r{};uint8_t b[RecordSize]{};
    Record offer{RecordKind::Offer,id,123456,{}};
    assert(encodeRecord(offer,b,sizeof b));
    assert(b[0]=='N' && b[1]=='H' && b[2]==1 && b[4]==1 && b[11]==8);
    assert(decodeRecord(b,sizeof b,r) && r.session==id && r.comparison==123456);
    assert(from(r.kind,Sender::P4) && !from(r.kind,Sender::ADV));
    assert(!decodeRecord(b,RecordSize-1,r));
    b[18]=1;assert(!decodeRecord(b,sizeof b,r));b[18]=0;
    b[2]=2;assert(!decodeRecord(b,sizeof b,r));b[2]=1;
    offer.comparison=1000000;assert(!encodeRecord(offer,b,sizeof b));
    offer.comparison=0;assert(encodeRecord(offer,b,sizeof b));

    Record input{RecordKind::Input,id,0,{Kind::Text,1,'H'}};
    assert(encodeRecord(input,b,sizeof b));
    assert(decodeRecord(b,sizeof b,r)&&r.event.sequence==1&&r.event.text=='H');
    assert(from(r.kind,Sender::ADV)&&!from(r.kind,Sender::P4));
    RecordReader reader;
    for(size_t i=0;i<RecordSize-1;++i) assert(reader.push(b[i],r)==RecordRead::Incomplete);
    assert(!reader.boundary());
    assert(reader.push(b[RecordSize-1],r)==RecordRead::Complete && reader.boundary());
    assert(r.event.text=='H');

    for(RecordKind kind:{RecordKind::Ready,RecordKind::Heartbeat,RecordKind::End}) {
        Record control{kind,id,0,{}};
        assert(encodeRecord(control,b,sizeof b));
        for(size_t i=12;i<RecordSize;++i) assert(!b[i]);
        assert(decodeRecord(b,sizeof b,r)&&r.kind==kind);
        for(size_t i=0;i<RecordSize;++i)
            assert(reader.push(b[i],r)==(i+1==RecordSize?RecordRead::Complete:RecordRead::Incomplete));
        assert(reader.boundary());
        control.session=0;assert(!encodeRecord(control,b,sizeof b));
    }
    Record ready{RecordKind::Ready,id,0,{}};
    assert(encodeRecord(ready,b,sizeof b));b[18]=1;
    for(size_t i=0;i<RecordSize-1;++i) assert(reader.push(b[i],r)==RecordRead::Incomplete);
    assert(reader.push(b[RecordSize-1],r)==RecordRead::Fault);
    assert(reader.faulted()&&!reader.boundary());
    assert(encodeRecord(ready,b,sizeof b));
    assert(reader.push(b[0],r)==RecordRead::Fault);
    // A partial record at EOF is a fault at the caller's TLS boundary.
    RecordReader truncated;
    assert(truncated.push(b[0],r)==RecordRead::Incomplete&&!truncated.boundary());
    puts("link_wire: PASS (canonical encoding, direction, fragmentation, malformed/truncated)");
}
