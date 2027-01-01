#pragma once
#include <cstdint>

namespace motolink {
// Main loop only. Events come from accepted commands, the GNSS queue
// and actual Storage results; the display never takes a filesystem lock.
class TripBadge {
 public:
  enum class End { saved, incomplete, empty, failed };
  enum class Mark { none, recording, unsaved, partial, saving, waiting, empty };
  Mark mark() const {
    switch (state_) {
      case State::waiting: return Mark::waiting;
      case State::recording: return Mark::recording;
      case State::saving: return Mark::saving;
      case State::empty: return Mark::empty;
      case State::failed: return Mark::unsaved;
      case State::incomplete: return Mark::partial;
      default: return Mark::none;
    }
  }

  void start() { state_ = State::waiting; }
  void accepted() { if (state_ == State::waiting) state_ = State::recording; }
  void stop() { state_ = State::saving; }

  void finish(End end, uint32_t now) {
    switch (end) {
      case End::saved: state_ = State::saved; break;
      case End::incomplete: state_ = State::incomplete; break;
      case End::empty: state_ = State::empty; break;
      case End::failed: state_ = State::failed; break;
    }
    finished_at_ = now;
  }

  const char* key(uint32_t now, bool fix_available) {
    if (state_ >= State::saved && now - finished_at_ >=
        (state_ == State::saved || state_ == State::empty ? 4000u : 8000u))
      state_ = State::idle;
    return current(fix_available);
  }

  // For on-demand queries instead of the timed badge. START replaces the
  // previous result only after the writer has accepted the next trip.
  const char* current(bool fix_available) const {
    switch (state_) {
      case State::idle: return "idle";
      case State::waiting: return "waiting";
      case State::recording: return fix_available ? "recording" : "gps_gap";
      case State::saving: return "saving";
      case State::saved: return "saved";
      case State::incomplete: return "incomplete";
      case State::empty: return "empty";
      case State::failed: return "failed";
    }
    return "idle";
  }

 private:
  enum class State { idle, waiting, recording, saving, saved, incomplete, empty, failed };
  State state_ = State::idle;
  uint32_t finished_at_ = 0;
};
}  // namespace motolink
