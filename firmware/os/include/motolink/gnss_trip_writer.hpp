#pragma once

#include <array>
#include <cstddef>
#include <limits>
#include <mutex>
#include "motolink/gnss_log_entry.hpp"
#include "motolink/storage.hpp"

namespace motolink {

// Private integration prototype: one acquisition caller and one writer.
// All accesses to Storage, including sync/probe/unmount, must be scheduled
// by the writer or while it is quiescent. Never call service_one in parallel.
template <std::size_t Capacity>
class GnssTripWriter {
 public:
  static_assert(Capacity > 0, "GNSS writer needs at least one queue slot");
  enum class Offer { ignored, queued, full, skipped_same_tick };
  enum class Outcome { empty, saved, saved_with_drops, failed };
  struct Result { Outcome outcome; uint32_t start_ms; uint32_t dropped; Storage::PublishedLog file; };

  explicit GnssTripWriter(Storage& storage) : storage_(storage) {}

  // Optional exclusive read slot. The single SD
  // owner supplies one bounded step per turn, retaining its own cursor.
  enum class ReadStep { more, complete, failed };

  enum class Reader { route, trips };

  bool request_read(Reader reader = Reader::route) {
    std::lock_guard<std::mutex> guard(lock_);
    if (phase_ != Phase::idle) return false;
    reader_ = reader;
    phase_ = Phase::read_pending;
    return true;
  }

  template <typename Step>
  bool service_read_step(Step&& step, Reader reader = Reader::route) {
    {
      std::lock_guard<std::mutex> guard(lock_);
      if (phase_ != Phase::read_pending || reader != reader_) return false;
      phase_ = Phase::reading;
    }
    // As for writes, never hold the acquisition lock during I/O.
    // The owner must close its source before returning a terminal result.
    const auto result = step();
    std::lock_guard<std::mutex> guard(lock_);
    phase_ = result == ReadStep::more ? Phase::read_pending :
             result == ReadStep::complete ? Phase::read_done : Phase::read_failed;
    return true;
  }

  // Completion only reports byte transfer. The caller must validate before use.
  bool take_read_result(bool& complete) {
    std::lock_guard<std::mutex> guard(lock_);
    if (phase_ != Phase::read_done && phase_ != Phase::read_failed) return false;
    complete = phase_ == Phase::read_done;
    phase_ = Phase::idle;
    return true;
  }

  bool start(uint32_t now_ms) {
    std::lock_guard<std::mutex> guard(lock_);
    if (phase_ != Phase::idle) return false;
    start_ms_ = last_seen_ms_ = now_ms;
    head_ = count_ = dropped_ = 0;
    first_written_ = false;
    have_position_ = break_pending_ = check_break_tick_ = false;
    phase_ = Phase::running;
    return true;
  }

  bool recording() {
    std::lock_guard<std::mutex> guard(lock_);
    return phase_ == Phase::running && first_written_;
  }

  Offer offer(const Nmea& receiver, uint32_t now_ms) {
    GnssEntry entry{};
    const bool loggable = make_gnss_log_entry(receiver, now_ms, entry);
    GnssReportedTime stamp{};
    const bool timed = loggable && receiver.reported_fix_time(now_ms, stamp);
    const auto state = receiver.fix_state(now_ms);
    const bool position_lost = state == NavigationFix::no_fix || state == NavigationFix::stale;
    std::lock_guard<std::mutex> guard(lock_);
    if (phase_ != Phase::running) return Offer::ignored;
    const auto reported = receiver.recording_break_;
    const bool new_break = reported.sequence != seen_break_sequence_;
    seen_break_sequence_ = reported.sequence;
    const auto mark = [&](uint32_t tick) {
      if (!have_position_ || !is_forward(tick, last_seen_ms_)) return false;
      break_ms_ = last_seen_ms_ = tick;
      break_pending_ = true;
      have_position_ = false;
      return true;
    };
    // A void or expiry can be followed by a valid RMC in the same poll.
    // The local poll tick is shared; do not fabricate sub-tick ordering.
    // GGA can complete the recovery fix after the worker consumes the
    // break. Keep the timestamp check independent of the queue lifetime.
    if (new_break && mark(reported.observed_ms)) check_break_tick_ = true;
    if (!loggable) {
      if (position_lost) mark(now_ms);
      return Offer::ignored;
    }
    if (check_break_tick_ && entry.timestamp_ms == break_ms_) {
      check_break_tick_ = false;
      count_drop();
      return Offer::skipped_same_tick;
    }
    if (!is_forward(entry.timestamp_ms, last_seen_ms_)) return Offer::ignored;
    check_break_tick_ = false;
    // V1 retains uptime only. Reject reordered fixes while the previous
    // epoch is fresh, before a late point can add a false return leg.
    if (have_position_ && timed && have_stamp_ &&
        entry.timestamp_ms - last_seen_ms_ <= gnss_fix_max_age_ms &&
        !later(stamp, stamp_)) return Offer::ignored;
    have_stamp_ = timed;
    stamp_ = stamp;
    last_seen_ms_ = entry.timestamp_ms;
    // Reserve queue capacity for fixes. A break travels with the first
    // accepted fix after it, or drains on its own if no fix fits yet.
    if (count_ == Capacity) {
      count_drop();
      return Offer::full;
    }
    push(entry);
    have_position_ = true;
    return Offer::queued;
  }

  // Main-loop callers own start/stop and restart. The worker can only
  // finish a trip; it cannot start one between this check and restart.
  bool busy() {
    std::lock_guard<std::mutex> guard(lock_);
    // Includes a result not yet announced, even if the file is closed.
    return phase_ != Phase::idle;
  }

  // Freezes intake without waiting for any filesystem operation.
  bool request_stop() {
    std::lock_guard<std::mutex> guard(lock_);
    if (phase_ != Phase::running) return false;
    phase_ = Phase::draining;
    return true;
  }

  bool take_result(Result& result) {
    std::lock_guard<std::mutex> guard(lock_);
    if (phase_ != Phase::done) return false;
    result = result_;
    phase_ = Phase::idle;
    return true;
  }

  // At most one buffered write, or the final close, per invocation.
  bool service_one() {
    GnssEntry entry{};
    uint32_t start_ms;
    bool finalize = false;
    {
      std::lock_guard<std::mutex> guard(lock_);
      if (phase_ != Phase::running && phase_ != Phase::draining) return false;
      start_ms = start_ms_;
      if (count_) {
        auto& next = queue_[head_];
        if (next.break_before) {
          entry.timestamp_ms = next.break_ms;  // V1 quality zero, no position.
          next.break_before = false;
        } else {
          entry = next.fix;
          head_ = (head_ + 1) % Capacity;
          --count_;
        }
      } else if (break_pending_) {
        entry = take_break();
      } else if (phase_ == Phase::draining) {
        finalize = true;
      } else {
        return false;
      }
    }

    // Only the writer touches Storage or file_open_. The lock above is
    // released before create/write/close, including flush and rename.
    if (finalize) {
      Storage::PublishedLog published;
      const auto outcome = !file_open_ ? Outcome::empty :
          storage_.close_log(LogType::gnss, &published) ? Outcome::saved : Outcome::failed;
      finish(outcome, published);
      return true;
    }
    const bool first = !file_open_;
    if (first) file_open_ = storage_.create_numbered_log(LogType::gnss, start_ms);
    // A pending header alone is not a recorded point. Keep I/O outside the lock.
    if (!file_open_ || !storage_.write_gnss(entry)) {
      finish(Outcome::failed);
    } else if (first) {
      std::lock_guard<std::mutex> guard(lock_);
      first_written_ = true;
    }
    return true;
  }

  // SD worker only. STOP may switch to draining before the file is closed.
  bool writer_file_open() const { return file_open_; }

  // Same owner as service_one. On sync failure Storage discards its
  // open slot; surface failure now rather than waiting to append again.
  bool sync_open_log() {
    if (!file_open_ || storage_.sync()) return true;
    finish(Outcome::failed);
    return false;
  }

 private:
  static bool later(const GnssReportedTime& a, const GnssReportedTime& b) {
    if (a.year_2digit != b.year_2digit)
      return a.year_2digit == (b.year_2digit + 1) % 100;
    if (a.month != b.month) return a.month > b.month;
    if (a.day != b.day) return a.day > b.day;
    return a.time_of_day_ms > b.time_of_day_ms;
  }
  static bool is_forward(uint32_t now, uint32_t previous) {
    const auto delta = now - previous;
    return delta && delta < 0x80000000u;
  }
  void count_drop() {
    if (dropped_ != std::numeric_limits<uint32_t>::max()) ++dropped_;
  }
  void push(const GnssEntry& entry) {
    queue_[(head_ + count_) % Capacity] = {entry, break_ms_, break_pending_};
    break_pending_ = false;
    ++count_;
  }
  GnssEntry take_break() {
    break_pending_ = false;
    GnssEntry marker{};  // V1 quality=0 means no coordinates or speed.
    marker.timestamp_ms = break_ms_;
    return marker;
  }
  enum class Phase { idle, running, draining, done, read_pending, reading, read_done, read_failed };
  void finish(Outcome outcome, Storage::PublishedLog published = {}) {
    file_open_ = false;
    std::lock_guard<std::mutex> guard(lock_);
    if (outcome == Outcome::saved && dropped_) outcome = Outcome::saved_with_drops;
    result_ = {outcome, start_ms_, dropped_, published};
    count_ = 0;
    phase_ = Phase::done;
  }

  Storage& storage_;
  std::mutex lock_;
  struct QueuedFix {
    GnssEntry fix;
    uint32_t break_ms;
    bool break_before;
  };
  std::array<QueuedFix, Capacity> queue_{};
  std::size_t head_ = 0, count_ = 0;
  uint32_t start_ms_ = 0, last_seen_ms_ = 0, dropped_ = 0;
  Reader reader_ = Reader::route;
  Phase phase_ = Phase::idle;
  bool first_written_ = false;
  Result result_{Outcome::empty, 0, 0, {}};
  GnssReportedTime stamp_{};
  bool have_stamp_ = false;
  bool file_open_ = false;
  bool have_position_ = false, break_pending_ = false, check_break_tick_ = false;
  uint32_t break_ms_ = 0, seen_break_sequence_ = 0;
};
}  // namespace motolink
