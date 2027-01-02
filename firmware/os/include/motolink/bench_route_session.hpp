#pragma once
#include "motolink/bench_gpx.hpp"
#include "motolink/gnss_demo_route.hpp"
#include "motolink/navigation_band_lease.hpp"

namespace motolink {
// By default serialize on one owner. BenchRouteImport delegates only feed,
// turn and finish on the inactive slot while begin and publish are excluded.
// Snapshot and acquire use only the active slot. No route pointers escape.
// Keep the session and its caller-owned band alive through transport completion.
class BenchRouteSession {
 public:
  BenchRouteSession(unsigned size, uint16_t* scratch, size_t words)
      : output_(size, scratch, words) {}

  void begin() { slots_[next_].begin(); }
  bool feed(const char* bytes, size_t n) { return slots_[next_].feed(bytes, n); }
  bool turn(size_t point, TurnCue cue) { return slots_[next_].turn(point, cue); }
  bool finish() { return slots_[next_].finish(); }

  // Retry explicitly after completion. No implicit publication on release.
  bool publish(uint32_t now) {
    if (!slots_[next_].valid() || output_.pending()) return false;
    output_.invalidate();
    have_frame_ = false;
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
    drawing_ = {};  // Drop references before returning the old slot to the worker.
#endif
    progress_ = {};
    demo_.reset_route(now);
    next_ ^= 1;
    slots_[next_].begin();
    active_ = true;
    return true;
  }

  void handle_button(ButtonEvent event, uint32_t now) {
    // The existing double click explicitly selects a built-in itinerary.
    if (event == ButtonEvent::double_click) active_ = false;
    demo_.handle_button(event, now);
  }
  void select_layout(NavigationLayout layout) { demo_.select_layout(layout); }
  void toggle_layout() { demo_.toggle_layout(); }

  // Snapshot once per requested redraw, not once per band.
  NavigationFrame snapshot(const Nmea& receiver, uint32_t now) {
    frame_ = active_ ? demo_.update_for(receiver, now, slots_[next_ ^ 1].view(), &progress_)
                     : demo_.update(receiver, now);
    ++generation_;
    have_frame_ = true;
    return frame_;
  }

#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  bool same_map(const NavigationFrame& last) const {
    // Route storage is immutable until publication (which forces a redraw).
    // Avoid walking the polyline on each poll of an unchanged fix.
    const auto& a = drawing_;
    const auto& b = demo_.geometry();
    return a.vertices && a.vertices == b.vertices && a.chainage_mm == b.chainage_mm &&
           a.count == b.count && a.turn_vertex == b.turn_vertex &&
           a.route == last.route && b.route == frame_.route &&
           a.maneuver == last.maneuver && b.maneuver == frame_.maneuver &&
           a.sequence == last.sequence && b.sequence == frame_.sequence &&
           a.match.sampled_ms == last.sampled_ms && b.match.sampled_ms == frame_.sampled_ms &&
           a.match.confirmed && b.match.confirmed && a.match.segment == b.match.segment &&
           a.match.offset_mm == b.match.offset_mm;
  }
  template<class Sink> auto draw(bool restart, Sink&& sink) {
    // Retain only the projection for the current bounded redraw. The sink
    // consumes each band synchronously and must not retain route references.
    if (restart) drawing_ = demo_.geometry();
    return sink(drawing_);
  }
#endif
  NavigationBandLease::Band acquire() {
    if (!have_frame_) return {};
    return output_.acquire(generation_, frame_, &demo_.geometry());
  }

  bool complete(uint64_t ticket, bool delivered) { return output_.complete(ticket, delivered); }

 private:
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  MapObservation drawing_{};
#endif
  BenchGpx slots_[2];
  GnssDemoRoute::RouteProgress progress_{};
  GnssDemoRoute demo_;
  NavigationBandLease output_;
  NavigationFrame frame_{};
  uint32_t generation_ = 0;
  unsigned next_ = 0;
  bool active_ = false, have_frame_ = false;
};
}  // namespace motolink
