#pragma once
#include "LinkInput.h"
#include <cstring>

namespace NHLink {

// UPLINK A1/A2 application records inside an independently authenticated,
// encrypted, connection-bound stream. NOT a TLS implementation. No raw
// TCP/UDP use, no fallback to plaintext, no authentication by comparison.
//
// Wire version 2 adds two bounded record kinds to the working A1 transport:
//   Nav     ADV -> P4  one navigation action, mapped to an existing P4 action
//   Display P4 -> ADV  one terminal mirror row, printable ASCII only
// Version 1 records are not accepted. Both endpoints carry this exact header
// and must be updated together; see docs/UPLINK-A2.md for the rollback pair.
enum class RecordKind : uint8_t { Offer=1, Ready, Input, Heartbeat, End, Nav, Display };
enum class Sender : uint8_t { P4, ADV };

// Navigation is deliberately a closed set. Each action is handled by the
// existing P4 module surface or existing terminal; no interpreter is added.
enum class NavAction : uint8_t {
    FocusPrev=1, FocusNext, Open, Home, Terminal, MirrorOn, MirrorOff
};
constexpr uint8_t NavCount = 7;

// Bounded mirror geometry. Rows are the tail of P4 terminal output; text is
// printable ASCII and never exceeds one ADV text line. Nothing here carries
// credentials, Wi-Fi state, file content or logs.
constexpr uint8_t MirrorRows = 5;
constexpr uint8_t MirrorText = 38;
enum class DisplayOp : uint8_t { Clear=1, Line=2 };

struct Display {
    DisplayOp op = DisplayOp::Clear;
    uint8_t row = 0;
    uint8_t length = 0;
    char text[MirrorText + 1]{};
};

struct Record {
    RecordKind kind{};
    uint64_t session = 0;
    uint32_t comparison = 0; // six decimal digits, Offer only
    Event event{};           // existing LinkInput v1, Input only
    NavAction nav = NavAction::FocusPrev; // Nav only
    Display display{};       // Display only
};
constexpr size_t RecordSize = 64;
constexpr uint8_t WireVersion = 2;

inline bool from(RecordKind kind, Sender peer) {
    switch(kind) {
    case RecordKind::Offer:
    case RecordKind::Ready:
    case RecordKind::Display: return peer == Sender::P4;
    case RecordKind::Input:
    case RecordKind::Heartbeat:
    case RecordKind::Nav: return peer == Sender::ADV;
    case RecordKind::End: return true;
    default: return false;
    }
}
inline bool emptyEvent(const Event& event) {
    return uint8_t(event.kind)==0 && event.sequence==0 && event.text==0;
}
inline bool navValid(NavAction action) {
    const auto value = uint8_t(action);
    return value >= 1 && value <= NavCount;
}
inline bool displayValid(const Display& display) {
    if (display.op == DisplayOp::Clear)
        return display.row==0 && display.length==0 && display.text[0]==0;
    if (display.op != DisplayOp::Line) return false;
    if (display.row >= MirrorRows || display.length > MirrorText) return false;
    for (uint8_t i = 0; i < display.length; ++i) {
        const uint8_t c = uint8_t(display.text[i]);
        if (c < 32 || c > 126) return false;
    }
    for (uint8_t i = display.length; i <= MirrorText; ++i)
        if (display.text[i]) return false;
    return true;
}
inline bool validRecord(const Record &record) {
    if (!record.session) return false;
    switch(record.kind) {
    case RecordKind::Offer:
        return record.comparison<=999999 && emptyEvent(record.event);
    case RecordKind::Input:
        return record.comparison==0 && valid(record.event);
    case RecordKind::Nav:
        return record.comparison==0 && emptyEvent(record.event) &&
               navValid(record.nav);
    case RecordKind::Display:
        return record.comparison==0 && emptyEvent(record.event) &&
               displayValid(record.display);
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
    out[0]='N';out[1]='H';out[2]=WireVersion;out[3]=uint8_t(record.kind);
    for(unsigned i=0;i<8;++i) out[4+i]=uint8_t(record.session>>(56-8*i));
    switch(record.kind) {
    case RecordKind::Offer:
        for(unsigned i=0;i<4;++i) out[12+i]=uint8_t(record.comparison>>(24-8*i));
        break;
    case RecordKind::Input:
        return encode(record.event,out+12,WireSize);
    case RecordKind::Nav:
        out[12]=uint8_t(record.nav);
        break;
    case RecordKind::Display:
        out[12]=uint8_t(record.display.op);
        out[13]=record.display.row;
        out[14]=record.display.length;
        memcpy(out+15,record.display.text,record.display.length);
        break;
    default: break;
    }
    return true;
}

inline bool decodeRecord(const uint8_t *in,size_t size,Record &out) {
    if(!in || size!=RecordSize || in[0]!='N' || in[1]!='H' ||
       in[2]!=WireVersion) return false;
    Record r{};
    r.kind=static_cast<RecordKind>(in[3]);
    for(unsigned i=0;i<8;++i) r.session=(r.session<<8)|in[4+i];
    if(!r.session) return false;
    switch(r.kind) {
    case RecordKind::Offer:
        for(unsigned i=0;i<4;++i) r.comparison=(r.comparison<<8)|in[12+i];
        for(unsigned i=16;i<RecordSize;++i) if(in[i]) return false;
        break;
    case RecordKind::Input:
        if(!decode(in+12,WireSize,r.event)) return false;
        for(unsigned i=19;i<RecordSize;++i) if(in[i]) return false;
        break;
    case RecordKind::Nav:
        r.nav=static_cast<NavAction>(in[12]);
        if(!navValid(r.nav)) return false;
        for(unsigned i=13;i<RecordSize;++i) if(in[i]) return false;
        break;
    case RecordKind::Display: {
        r.display.op=static_cast<DisplayOp>(in[12]);
        r.display.row=in[13];
        r.display.length=in[14];
        if(r.display.op==DisplayOp::Clear) {
            for(unsigned i=13;i<RecordSize;++i) if(in[i]) return false;
        } else if(r.display.op==DisplayOp::Line) {
            if(r.display.length>MirrorText) return false;
            for(unsigned i=0;i<r.display.length;++i) {
                const uint8_t c=in[15+i];
                if(c<32||c>126) return false;
                r.display.text[i]=char(c);
            }
            for(unsigned i=15u+r.display.length;i<RecordSize;++i)
                if(in[i]) return false;
        } else return false;
        break;
    }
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
