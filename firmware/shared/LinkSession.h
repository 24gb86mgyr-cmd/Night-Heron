#pragma once
#include "LinkInput.h"

namespace NHLink {

// Transport-independent, single-owner A1 input gate.
// This class does NOT authenticate peers or encrypt traffic. Only a verified,
// encrypted transport may offer a unique session id or deliver its frames.
// All calls belong to the foreground input/UI owner; never call from an ISR,
// socket worker or LVGL-external task. The adapter must deliver worker faults
// (including mailbox overflow) before draining any more remote events.
enum class SessionState : uint8_t { Idle, Pending, Active, Cleanup };
enum class EndReason : uint8_t {
  None, Rejected, LocalOverride, Disconnected, Expired, Protocol,
  Sequence, QueueFull, LineTooLong, AdapterFault
};
enum class InputResult : uint8_t { Accepted, Ignored, Ended };

template<size_t QueueCapacity = 32, size_t LineLimit = 127>
class InputSession {
  static_assert(QueueCapacity > 0 && LineLimit > 0, "nonzero bounds required");
  static_assert(LineLimit <= 512, "match or undercut the P4 command limit");

  SessionState state_ = SessionState::Idle;
  EndReason reason_ = EndReason::None;
  uint64_t session_ = 0;
  uint32_t activity_ = 0, last_ = 0;
  Event queue_[QueueCapacity]{};
  size_t head_ = 0, count_ = 0, length_ = 0, cursor_ = 0;

  void resetInput() {
    for (auto& event : queue_) event = Event{};
    head_ = count_ = length_ = cursor_ = 0;
    last_ = 0;
  }
  void end(EndReason reason) {
    const bool hadInput = state_ == SessionState::Active;
    if (state_ != SessionState::Pending && !hadInput) return;
    resetInput();
    reason_ = reason;
    // No new offer until the adapter clears *remote-owned* partial input,
    // restores local controls and acknowledges that cleanup.
    state_ = hadInput ? SessionState::Cleanup : SessionState::Idle;
    if (!hadInput) session_ = 0;
  }
  InputResult fail(EndReason reason) {
    end(reason);
    return InputResult::Ended;
  }
  bool activeFor(uint64_t id) const {
    return state_ == SessionState::Active && id != 0 && id == session_;
  }

public:
  static constexpr uint32_t PairWindowMs = 20000;
  static constexpr uint32_t LeaseMs = 15000;
  static constexpr size_t Capacity = QueueCapacity;
  static constexpr size_t MaxLine = LineLimit;

  SessionState state() const { return state_; }
  EndReason reason() const { return reason_; }
  uint64_t session() const { return session_; }
  size_t queued() const { return count_; }

  // A verified peer proposes a session. This does not grant input ownership.
  // The authenticated transport MUST generate a fresh, never-reused id
  // bound to this physical connection and reject all prior-session frames.
  bool offer(uint64_t id, uint32_t now) {
    poll(now);
    if (state_ != SessionState::Idle || id == 0) return false;
    state_ = SessionState::Pending;
    session_ = id;
    activity_ = now;
    reason_ = EndReason::None;
    return true;
  }

  // Invoke ONLY in the local physical consent handler for the displayed id.
  // eligible = terminal focused, no protected entry/job and empty local drafts.
  bool approve(uint64_t id, bool eligible, uint32_t now) {
    poll(now);
    if (state_ != SessionState::Pending || id != session_) return false;
    if (!eligible) { end(EndReason::Rejected); return false; }
    resetInput();
    state_ = SessionState::Active;
    activity_ = now;
    return true;
  }

  void poll(uint32_t now) {
    if (state_ == SessionState::Pending &&
        uint32_t(now - activity_) >= PairWindowMs) end(EndReason::Expired);
    else if (state_ == SessionState::Active &&
             uint32_t(now - activity_) >= LeaseMs) end(EndReason::Expired);
  }

  // Keepalive must also be verified within this exact encrypted session.
  bool heartbeat(uint64_t id, uint32_t now) {
    poll(now);
    if (!activeFor(id)) return false;
    activity_ = now;
    return true;
  }

  InputResult receive(uint64_t id, const uint8_t* wire, size_t size, uint32_t now) {
    poll(now);
    if (!activeFor(id)) return InputResult::Ignored;
    Event event{};
    if (!decode(wire, size, event)) return fail(EndReason::Protocol);
    // Unlike the generic SequenceGate, keyboard input must be contiguous:
    // a missing character followed by Enter is unsafe to execute.
    if (last_ == UINT32_MAX || event.sequence != last_ + 1u)
      return fail(EndReason::Sequence);
    if (count_ == QueueCapacity) return fail(EndReason::QueueFull);

    // Project the same bounded ASCII line/cursor state across queued events.
    // Unsupported navigation is fail-closed in A1, not silently ignored.
    switch (event.kind) {
      case Kind::Text:
        if (length_ == LineLimit) return fail(EndReason::LineTooLong);
        ++length_; ++cursor_; break;
      case Kind::Backspace:
        if (cursor_) { --length_; --cursor_; } break;
      case Kind::Left:
        if (cursor_) --cursor_;
        break;
      case Kind::Right:
        if (cursor_ < length_) ++cursor_;
        break;
      case Kind::Enter:
      case Kind::Escape:
        length_ = cursor_ = 0; break;
      default:
        return fail(EndReason::Protocol);
    }
    queue_[(head_ + count_) % QueueCapacity] = event;
    ++count_;
    last_ = event.sequence;
    activity_ = now;
    return InputResult::Accepted;
  }

  // Apply immediately in the foreground owner, after physical/USB override
  // and connection-fault checks. Never persist or asynchronously requeue it.
  // If the local editor cannot apply an event exactly, call adapterFault().
  bool take(Event& event, uint32_t now) {
    poll(now);
    if (state_ != SessionState::Active || !count_) return false;
    event = queue_[head_];
    queue_[head_] = Event{};
    head_ = (head_ + 1) % QueueCapacity;
    --count_;
    return true;
  }

  void localOverride() { end(EndReason::LocalOverride); }
  void disconnect(uint64_t id) {
    if (id != 0 && id == session_) end(EndReason::Disconnected);
  }
  void adapterFault(uint64_t id) {
    if (id != 0 && id == session_) end(EndReason::AdapterFault);
  }
  // Clear only the remote-owned draft, restore the touchscreen keyboard and
  // release the transport before this call. Local input must not be delayed.
  bool acknowledgeCleanup() {
    if (state_ != SessionState::Cleanup) return false;
    state_ = SessionState::Idle;
    session_ = 0;
    return true;
  }
};
}
