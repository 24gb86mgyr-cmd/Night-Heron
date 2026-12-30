#include "../LinkSession.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

using namespace NHLink;
using Gate = InputSession<8, 8>;
static constexpr uint64_t id = 0x11223344;
static constexpr uint64_t other = 0x55667788;

template<typename G>
InputResult send(G& g, uint32_t seq, Kind kind, char value = 0,
                 uint32_t now = 1, uint64_t sid = id) {
  uint8_t frame[WireSize]{};
  assert(encode(Event{kind, seq, uint8_t(value)}, frame, sizeof frame));
  return g.receive(sid, frame, sizeof frame, now);
}
template<typename G>
void connect(G& g, uint32_t now = 0) {
  assert(g.offer(id, now));
  assert(g.approve(id, true, now));
}
struct Editor {
  std::string draft;
  std::vector<std::string> commands;
  size_t cursor = 0;
  void apply(Event e) {
    switch (e.kind) {
      case Kind::Text: draft.insert(cursor++, 1, char(e.text)); break;
      case Kind::Backspace: if (cursor) draft.erase(--cursor, 1); break;
      case Kind::Left: if (cursor) --cursor; break;
      case Kind::Right: if (cursor < draft.size()) ++cursor; break;
      case Kind::Enter: if (!draft.empty()) commands.push_back(draft);
        draft.clear(); cursor = 0; break;
      case Kind::Escape: draft.clear(); cursor = 0; break;
      default: assert(false);
    }
  }
  void clearRemote() { draft.clear(); cursor = 0; }
};
template<typename G>
void drain(G& g, Editor& ed, uint32_t now = 1) {
  Event e{};
  while (g.take(e, now)) ed.apply(e);
}
template<typename G>
void ended(G& g, EndReason reason) {
  assert(g.state() == SessionState::Cleanup);
  assert(g.reason() == reason);
  assert(!g.queued());
  Event e{};
  assert(!g.take(e, 1));
  assert(!g.offer(other, 1));
  assert(g.acknowledgeCleanup());
  assert(g.state() == SessionState::Idle);
}

int main() {
  { // Consent, wrong-session isolation, A1 exact once.
    Gate g; Editor e;
    assert(!g.offer(0, 0));
    assert(g.offer(id, 0));
    assert(!g.offer(other, 0));
    assert(send(g, 1, Kind::Text, 'X') == InputResult::Ignored);
    assert(!g.approve(other, true, 1));
    assert(g.approve(id, true, 1));
    assert(send(g, 1, Kind::Text, 'X', 1, other) == InputResult::Ignored);
    uint32_t seq = 0;
    for (char c : std::string("HELP")) assert(send(g, ++seq, Kind::Text, c) == InputResult::Accepted);
    assert(send(g, ++seq, Kind::Enter) == InputResult::Accepted);
    drain(g, e);
    assert(e.commands == std::vector<std::string>{"HELP"});
    assert(send(g, seq, Kind::Enter) == InputResult::Ended);
    ended(g, EndReason::Sequence);
    assert(e.commands.size() == 1);
  }
  { // No silent input corruption after loss.
    Gate g; Editor e; connect(g);
    assert(send(g, 1, Kind::Text, 'H') == InputResult::Accepted);
    drain(g, e);
    assert(e.draft == "H");
    assert(send(g, 3, Kind::Enter) == InputResult::Ended);
    assert(e.commands.empty());
    e.clearRemote();
    ended(g, EndReason::Sequence);
    assert(e.draft.empty());
  }
  { // Queue overflow flushes queued Enter before it can execute.
    InputSession<2, 8> g; Editor e; connect(g);
    assert(send(g, 1, Kind::Text, 'H') == InputResult::Accepted);
    assert(send(g, 2, Kind::Enter) == InputResult::Accepted);
    assert(send(g, 3, Kind::Text, 'X') == InputResult::Ended);
    drain(g, e);
    assert(e.commands.empty());
    ended(g, EndReason::QueueFull);
  }
  { // Line limit, exact boundary and editing cursor.
    InputSession<16, 4> g; Editor e; connect(g);
    assert(send(g, 1, Kind::Text, 'H') == InputResult::Accepted);
    assert(send(g, 2, Kind::Text, 'E') == InputResult::Accepted);
    assert(send(g, 3, Kind::Text, 'P') == InputResult::Accepted);
    assert(send(g, 4, Kind::Left) == InputResult::Accepted);
    assert(send(g, 5, Kind::Text, 'L') == InputResult::Accepted);
    assert(send(g, 6, Kind::Right) == InputResult::Accepted);
    assert(send(g, 7, Kind::Enter) == InputResult::Accepted);
    drain(g, e);
    assert(e.commands == std::vector<std::string>{"HELP"});
    for (uint32_t s = 8; s <= 11; ++s)
      assert(send(g, s, Kind::Text, 'X') == InputResult::Accepted);
    assert(send(g, 12, Kind::Text, 'Y') == InputResult::Ended);
    ended(g, EndReason::LineTooLong);
    assert(e.commands.size() == 1);
  }
  { // Escape/backspace clear projected state, ring wrap after drains.
    InputSession<3, 2> g; Editor e; connect(g);
    assert(send(g, 1, Kind::Text, 'X') == InputResult::Accepted);
    assert(send(g, 2, Kind::Text, 'Y') == InputResult::Accepted);
    assert(send(g, 3, Kind::Backspace) == InputResult::Accepted);
    drain(g, e); assert(e.draft == "X");
    assert(send(g, 4, Kind::Text, 'Z') == InputResult::Accepted);
    assert(send(g, 5, Kind::Escape) == InputResult::Accepted);
    assert(send(g, 6, Kind::Text, 'A') == InputResult::Accepted);
    drain(g, e); assert(e.draft == "A");
    assert(send(g, 7, Kind::Enter) == InputResult::Accepted);
    drain(g, e); assert(e.commands == std::vector<std::string>{"A"});
  }
  { // local override drops incomplete draft and queued Enter.
    Gate g; Editor e; connect(g);
    assert(send(g, 1, Kind::Text, 'H') == InputResult::Accepted);
    drain(g, e); assert(e.draft == "H");
    assert(send(g, 2, Kind::Enter) == InputResult::Accepted);
    g.localOverride(); e.clearRemote();
    drain(g, e);
    assert(e.commands.empty());
    ended(g, EndReason::LocalOverride);
    assert(g.offer(other, 2) && g.approve(other, true, 2));
    assert(send(g, 3, Kind::Enter, 0, 2) == InputResult::Ignored);
    assert(send(g, 1, Kind::Text, 'O', 2, other) == InputResult::Accepted);
  }
  { // disconnect and stale connection events.
    Gate g; connect(g);
    g.disconnect(other); assert(g.state() == SessionState::Active);
    g.disconnect(id); ended(g, EndReason::Disconnected);
    assert(g.offer(other, 1) && g.approve(other, true, 1));
    g.disconnect(id); assert(g.state() == SessionState::Active);
    g.adapterFault(other); ended(g, EndReason::AdapterFault);
  }
  { // Reject local protected entry / dirty draft.
    Gate g; assert(g.offer(id, 0));
    assert(!g.approve(id, false, 1));
    assert(g.state() == SessionState::Idle);
    assert(g.reason() == EndReason::Rejected);
    assert(!g.approve(id, true, 2));
  }
  { // Expired pairing and deadline at millis wrap.
    Gate g; uint32_t start = UINT32_MAX - 20;
    assert(g.offer(id, start));
    assert(!g.approve(id, true, start + Gate::PairWindowMs));
    assert(g.state() == SessionState::Idle);
    assert(g.reason() == EndReason::Expired);
    connect(g, start);
    assert(g.heartbeat(id, start + Gate::LeaseMs - 1));
    assert(!g.heartbeat(other, start + Gate::LeaseMs));
    g.poll(start + 2 * Gate::LeaseMs - 1);
    ended(g, EndReason::Expired);
  }
  { // Timeout before drain cannot submit queued command.
    Gate g; Editor e; connect(g);
    assert(send(g, 1, Kind::Text, 'H') == InputResult::Accepted);
    assert(send(g, 2, Kind::Enter) == InputResult::Accepted);
    drain(g, e, 1 + Gate::LeaseMs);
    assert(e.commands.empty());
    ended(g, EndReason::Expired);
  }
  { // Malformed length, wire revision, nonprintable, unsupported events.
    Gate g; connect(g); uint8_t wire[WireSize]{};
    assert(g.receive(other, wire, 0, 1) == InputResult::Ignored);
    assert(g.receive(id, wire, 0, 1) == InputResult::Ended);
    ended(g, EndReason::Protocol);
    assert(g.offer(other, 2) && g.approve(other, true, 2));
    assert(send(g, 1, Kind::Home, 0, 2, other) == InputResult::Ended);
    ended(g, EndReason::Protocol);
  }
  { // A session cannot start mid-sequence.
    Gate g; connect(g);
    assert(send(g, 3, Kind::Text, 'H') == InputResult::Ended);
    ended(g, EndReason::Sequence);
  }
  puts("link_session: 12 scenarios PASS");
}
