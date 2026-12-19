#pragma once

#include <array>
#include <cstddef>
#include "motolink/gnss_log_entry.hpp"
#include "motolink/storage.hpp"

namespace motolink {

// Private bench only. Calls must be serialized: this separates I/O from
// capture, but is not a thread-safe queue or real-time scheduling policy.
// Own the Storage GNSS slot while recording; finish before unmounting.
template <std::size_t Capacity>
class GnssTripSession {
 public:
  static_assert(Capacity > 0, "GNSS trip buffer cannot be empty");
  enum class State { idle, waiting, recording, failed };
  enum class Offer { ignored, queued, full };
  enum class Stop { not_started, draining, empty, saved, saved_with_overflow, failed };
  explicit GnssTripSession(Storage& storage) : storage_(storage) {}
  GnssTripSession(const GnssTripSession&) = delete;
  GnssTripSession& operator=(const GnssTripSession&) = delete;

  bool start(uint32_t now_ms) {
    if (state_ != State::idle || storage_.state() != StorageState::mounted) return false;
    start_ms_ = now_ms;
    head_ = count_ = 0;
    have_sample_ = overflow_ = false;
    accepting_ = true;
    state_ = State::waiting;
    return true;
  }

  // Capture and validate on offer; no filesystem access in this path.
  Offer offer(const Nmea& receiver, uint32_t now_ms) {
    if (!accepting_ || state_ == State::failed) return Offer::ignored;
    GnssEntry entry{};
    if (!make_gnss_log_entry(receiver, now_ms, entry)) return Offer::ignored;
    const auto elapsed = entry.timestamp_ms - (have_sample_ ? last_ms_ : start_ms_);
    if (elapsed >= 0x80000000u || !elapsed) return Offer::ignored;
    if (count_ == Capacity) {
      overflow_ = true;
      return Offer::full;
    }
    queue_[(head_ + count_) % Capacity] = entry;
    ++count_;
    have_sample_ = true;
    last_ms_ = entry.timestamp_ms;
    return Offer::queued;
  }

  // Service at most one queued copy, independent of the current receiver fix.
  bool write_next() {
    if (!count_) return false;
    if (state_ == State::waiting && !storage_.create_log(LogType::gnss, start_ms_)) return fail();
    if (!storage_.write_gnss(queue_[head_])) return fail();
    head_ = (head_ + 1) % Capacity;
    --count_;
    state_ = State::recording;
    return true;
  }

  // A stop request freezes intake immediately. Drain accepted work before
  // finalization; a successful but overflowed file gets a distinct outcome.
  Stop stop() {
    accepting_ = false;
    if (count_) return Stop::draining;
    const auto prior = state_;
    state_ = State::idle;
    switch (prior) {
      case State::idle: return Stop::not_started;
      case State::waiting: return Stop::empty;
      case State::recording:
        if (!storage_.close_log(LogType::gnss)) return Stop::failed;
        return overflow_ ? Stop::saved_with_overflow : Stop::saved;
      case State::failed: return Stop::failed;
    }
    return Stop::failed;
  }

  State state() const { return state_; }

 private:
  bool fail() {
    // The failed writer is quarantined by Storage; do not retry in background.
    count_ = 0;
    accepting_ = false;
    state_ = State::failed;
    return false;
  }

  Storage& storage_;
  std::array<GnssEntry, Capacity> queue_{};
  std::size_t head_ = 0;
  std::size_t count_ = 0;
  State state_ = State::idle;
  uint32_t start_ms_ = 0;
  uint32_t last_ms_ = 0;
  bool have_sample_ = false;
  bool overflow_ = false;
  bool accepting_ = false;
};
}  // namespace motolink
