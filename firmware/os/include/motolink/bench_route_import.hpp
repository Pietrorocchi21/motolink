#pragma once
#include <cstdio>
#include <cerrno>
#include "motolink/bench_route_session.hpp"
#include "motolink/gnss_trip_writer.hpp"

namespace motolink {
// Experimental. One owner issues requests, polls, publishes and renders.
// One SD worker calls service() only. Reserve the writer's read API for
// this object exclusively. Keep both objects alive until the worker drains.
template <size_t Capacity>
class BenchRouteImport {
  using Writer = GnssTripWriter<Capacity>;
  using Step = typename Writer::ReadStep;

 public:
  enum class Result { stale, reading, failed, ready, display_pending, published };

  enum class Failure { missing, io, invalid, no_memory, no_handles };

  // Owner only, meaningful after Result::failed.
  Failure last_failure() const { return last_failure_; }

  BenchRouteImport(Writer& writer, unsigned size, uint16_t* band, size_t words)
      : writer_(writer), session_(size, band, words) {}

  // A single explicit maneuver for the first bench. Zero means refused.
  uint64_t request(size_t vertex, TurnCue cue) {
    if (ticket_ || serial_ == UINT64_MAX || vertex < 2 || vertex >= route_distance_max_vertices ||
        (cue != TurnCue::left && cue != TurnCue::right && cue != TurnCue::straight)) return 0;
    session_.begin();
    vertex_ = vertex;
    cue_ = cue;
    // Unlock in request_read publishes the inactive slot and request values.
    if (!writer_.request_read()) return 0;
    ticket_ = ++serial_;
    return ticket_;
  }

  // Worker-only. Path is local to the worker and never retained. At most
  // one 64-byte read per turn. No storage operation holds the writer lock.
  bool service(const char* local_path) {
    return writer_.service_read_step([&]() -> Step {
      if (!file_) {
        file_ = std::fopen(local_path, "rb");
        if (!file_) {
          const int error = errno;
          if (error == ENOMEM) worker_failure_ = Failure::no_memory;
          else if (error == ENFILE || error == EMFILE) worker_failure_ = Failure::no_handles;
          else worker_failure_ = error == ENOENT ? Failure::missing : Failure::io;
          return Step::failed;
        }
      }
      char chunk[64];
      const auto n = std::fread(chunk, 1, sizeof(chunk), file_);
      const bool io_error = std::ferror(file_) || (n < sizeof(chunk) && !std::feof(file_));
      const bool ok = !io_error && session_.feed(chunk, n);
      if (ok && n == sizeof(chunk)) return Step::more;
      const int closed = std::fclose(file_);
      file_ = nullptr;
      if (io_error || closed) worker_failure_ = Failure::io;
      else if (!ok || !session_.turn(vertex_, cue_) || !session_.finish()) worker_failure_ = Failure::invalid;
      else return Step::complete;
      return Step::failed;
    });
  }

  Result poll(uint64_t ticket) {
    if (!ticket || ticket != ticket_) return Result::stale;
    if (!ready_) {
      // Acquire the slot only after the worker has finished parsing and closed.
      if (!writer_.take_read_result(ready_)) return Result::reading;
    }
    // Drain the worker before reusing its slot, even after a newer selection.
    if (superseded_) {
      ready_ = superseded_ = false;
      ticket_ = 0;
      return Result::stale;
    }
    if (!ready_) {
      last_failure_ = worker_failure_;  // Synchronized by take_read_result.
      ticket_ = 0;
      return Result::failed;
    }
    return Result::ready;
  }

  // Consume a check without swapping the inactive route into the display.
  Result check_only(uint64_t ticket) {
    const auto state = poll(ticket);
    if (state == Result::ready) {
      ready_ = false;
      ticket_ = 0;
    }
    return state;
  }

  Result publish(uint64_t ticket, uint32_t now) {
    const auto state = poll(ticket);
    if (state != Result::ready) return state;
    if (!session_.publish(now)) return Result::display_pending;
    ready_ = false;
    ticket_ = 0;
    return Result::published;
  }

  void handle_button(ButtonEvent event, uint32_t now) {
    if (ticket_ && event == ButtonEvent::double_click) superseded_ = true;
    session_.handle_button(event, now);
  }
  void select_layout(NavigationLayout layout) { session_.select_layout(layout); }
  void toggle_layout() { session_.toggle_layout(); }
  NavigationFrame snapshot(const Nmea& receiver, uint32_t now) {
    return session_.snapshot(receiver, now);
  }
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  bool same_map(const NavigationFrame& last) const {
    return session_.same_map(last);
  }
  template<class Sink> auto draw(bool restart, Sink&& sink) {
    return session_.draw(restart, sink);
  }
#endif
  NavigationBandLease::Band acquire() { return session_.acquire(); }
  bool complete(uint64_t ticket, bool delivered) { return session_.complete(ticket, delivered); }

 private:
  Failure worker_failure_ = Failure::io, last_failure_ = Failure::io;
  Writer& writer_;
  BenchRouteSession session_;
  std::FILE* file_ = nullptr;  // Worker only.
  size_t vertex_ = 0;
  TurnCue cue_ = TurnCue::none;
  uint64_t serial_ = 0, ticket_ = 0;
  bool ready_ = false, superseded_ = false;
};
}  // namespace motolink
