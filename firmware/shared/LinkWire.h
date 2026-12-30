#pragma once
#include "LinkInput.h"
#include <cstring>

namespace NHLink {

// UPLINK A1 application records inside an independently authenticated,
// encrypted, connection-bound stream. NOT a TLS implementation. No raw
// TCP/UDP use, no fallback to plaintext, no authentication by comparison.
enum class RecordKind : uint8_t { Offer=1, Ready, Input, Heartbeat, End };
enum class Sender : uint8_t { P4, ADV };
struct Record {
    RecordKind kind{};
    uint64_t session = 0;
    uint32_t comparison = 0; // six decimal digits, Offer only
    Event event{};          // existing LinkInput v1, Input only
};
constexpr size_t RecordSize = 19;

inline bool from(RecordKind kind, Sender peer) {
    switch(kind) {
    case RecordKind::Offer:
    case RecordKind::Ready: return peer == Sender::P4;
    case RecordKind::Input:
    case RecordKind::Heartbeat: return peer == Sender::ADV;
    case RecordKind::End: return true;
    default: return false;
    }
}
inline bool emptyEvent(const Event& event) {
    return uint8_t(event.kind)==0 && event.sequence==0 && event.text==0;
}
inline bool validRecord(const Record &record) {
    if (!record.session) return false;
    switch(record.kind) {
    case RecordKind::Offer:
        return record.comparison<=999999 && emptyEvent(record.event);
    case RecordKind::Input:
        return record.comparison==0 && valid(record.event);
    case RecordKind::Ready:
    case RecordKind::Heartbeat:
    case RecordKind::End:
        return record.comparison==0 && emptyEvent(record.event);
    default: return false;
    }
}

inline bool encodeRecord(const Record &record, uint8_t *out, size_t size) {
    if (!out || size!=RecordSize || !validRecord(record)) return false;
    memset(out,0,RecordSize);
    out[0]='N';out[1]='H';out[2]=1;out[3]=uint8_t(record.kind);
    for(unsigned i=0;i<8;++i) out[4+i]=uint8_t(record.session>>(56-8*i));
    if(record.kind==RecordKind::Offer) {
        for(unsigned i=0;i<4;++i) out[12+i]=uint8_t(record.comparison>>(24-8*i));
    } else if(record.kind==RecordKind::Input) {
        return encode(record.event,out+12,WireSize);
    }
    return true;
}

inline bool decodeRecord(const uint8_t *in,size_t size,Record &out) {
    if(!in || size!=RecordSize || in[0]!='N' || in[1]!='H' || in[2]!=1) return false;
    Record r{};
    r.kind=static_cast<RecordKind>(in[3]);
    for(unsigned i=0;i<8;++i) r.session=(r.session<<8)|in[4+i];
    switch(r.kind) {
    case RecordKind::Offer:
        for(unsigned i=0;i<4;++i) r.comparison=(r.comparison<<8)|in[12+i];
        for(unsigned i=16;i<RecordSize;++i) if(in[i]) return false;
        break;
    case RecordKind::Input:
        if(!decode(in+12,WireSize,r.event)) return false;
        break;
    case RecordKind::Ready:
    case RecordKind::Heartbeat:
    case RecordKind::End:
        for(unsigned i=12;i<RecordSize;++i) if(in[i]) return false;
        break;
    default: return false;
    }
    if(!validRecord(r)) return false;
    out=r;
    return true;
}

enum class RecordRead : uint8_t { Incomplete, Complete, Fault };

// Fixed-size stream decoder. TCP/TLS read boundaries are not record
// boundaries. Malformed records permanently fault this instance: close
// the channel, revoke the session, never scan for a new magic prefix.
class RecordReader {
    uint8_t buffer_[RecordSize]{};
    size_t used_=0;
    bool fault_=false;
public:
    RecordRead push(uint8_t byte,Record &out) {
        if(fault_) return RecordRead::Fault;
        buffer_[used_++]=byte;
        if(used_!=RecordSize) return RecordRead::Incomplete;
        bool ok=decodeRecord(buffer_,used_,out);
        memset(buffer_,0,sizeof buffer_);
        used_=0;
        if(!ok) { fault_=true;return RecordRead::Fault; }
        return RecordRead::Complete;
    }
    bool boundary() const { return !fault_ && used_==0; }
    bool faulted() const { return fault_; }
};
}
