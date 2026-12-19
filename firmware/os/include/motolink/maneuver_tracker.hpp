#pragma once

#include "motolink/navigation_view.hpp"

namespace motolink {

struct ManeuverSnapshot {
  NavigationView cue;
  NavigationLayout layout;
  ApproachProgress progress;
  uint32_t route;
  uint32_t maneuver;
  uint32_t sampled_ms;
  bool route_active;
  uint32_t sequence;
  bool position_match_pending;
};

// In-memory presentation state, not a wire format. The local adapter assigns
// an increasing generation to every new route or reroute. Within one route,
// updates must be ordered, sampled on the same monotonic clock, and maneuver
// tokens stable. A suppression event carries its own observation time.
class ManeuverTracker {
 public:
  bool begin_route(uint32_t token) {
    // Repeated or delayed starts must not clear current progress or revive
    // a finished route. Keep the last local generation even while inactive.
    if (have_route_ && !newer(token, route_token_)) return false;
    have_route_ = true;
    route_active_ = true;
    route_token_ = token;
    have_update_ = false;
    reference_meters_ = 0;
    return true;
  }
  bool end_route(uint32_t token) {
    if (!route_active_ || token != route_token_) return false;
    route_active_ = false;
    have_update_ = false;
    return true;
  }
  void select(NavigationLayout layout) { layout_ = layout; }
  NavigationLayout layout() const { return layout_; }

  // The producer can invalidate a match even between two rendered frames.
  // While re-matching, a sample stamped on the loss tick is ambiguous.
  bool update(uint32_t route, uint32_t sequence, uint32_t maneuver, const RouteCue& cue,
              bool position_unconfirmed = false) {
    if (!route_active_ || route_token_ != route) return false;
    if (have_update_ && !newer(sequence, sequence_)) return false;
    // A slow route match can complete after a more recent observation (e.g.
    // loss of GPS) even when the adapter assigns it a higher sequence number.
    if (have_update_ && cue.sampled_ms != cue_.sampled_ms &&
        !newer(cue.sampled_ms, cue_.sampled_ms)) return false;
    if (position_match_pending_ && !newer(cue.sampled_ms, unconfirmed_ms_) &&
        (!position_unconfirmed || cue.sampled_ms != unconfirmed_ms_)) return false;
    const auto turn = position_unconfirmed ? TurnCue::none : cue.turn;
    const bool supported = turn == TurnCue::straight || turn == TurnCue::left || turn == TurnCue::right;
    if (!have_update_ || maneuver != maneuver_) reference_meters_ = supported ? cue.meters : 0;
    else if (supported && reference_meters_ == 0) reference_meters_ = cue.meters;
    sequence_ = sequence;
    maneuver_ = maneuver;
    cue_ = {turn, turn == TurnCue::none ? 0u : cue.meters, cue.sampled_ms};
    if (position_unconfirmed) {
      // Loss of position remains relevant if the route changes before recovery.
      position_match_pending_ = true;
      unconfirmed_ms_ = cue.sampled_ms;
    } else if (supported) {
      position_match_pending_ = false;
    }
    have_update_ = true;
    return true;
  }
  NavigationView view(bool fix_current, uint32_t now, uint32_t max_age) const {
    return navigation_view(cue_, route_active_ && have_update_, fix_current, now, max_age);
  }
  ApproachProgress progress(bool fix_current, uint32_t now, uint32_t max_age) const {
    return approach_progress(view(fix_current, now, max_age), reference_meters_);
  }

  ManeuverSnapshot snapshot(bool fix_current, uint32_t now, uint32_t max_age) const {
    const auto cue = view(fix_current, now, max_age);
    return {cue, layout_, approach_progress(cue, reference_meters_), route_token_, maneuver_, cue_.sampled_ms, route_active_, sequence_, position_match_pending_};
  }

 private:
  // Unsigned half-range rule handles a wrap without treating a replay as new.
  static bool newer(uint32_t candidate, uint32_t previous) {
    const auto delta = candidate - previous;
    return delta != 0 && delta < 0x80000000u;
  }
  bool have_route_ = false;
  bool route_active_ = false;
  bool have_update_ = false;
  uint32_t route_token_ = 0;
  uint32_t sequence_ = 0;
  uint32_t maneuver_ = 0;
  uint32_t reference_meters_ = 0;
  bool position_match_pending_ = false;
  uint32_t unconfirmed_ms_ = 0;
  RouteCue cue_{TurnCue::none, 0, 0};
  NavigationLayout layout_ = NavigationLayout::arrow;
};

}  // namespace motolink
