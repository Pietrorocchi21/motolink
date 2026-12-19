#pragma once

#include "motolink/maneuver_tracker.hpp"
#include "motolink/route_distance.hpp"

namespace motolink {

enum class RouteObservationResult {
  ignored,      // Wrong generation, inactive route or out-of-order sequence.
  suppressed,   // Current observation arrived but no direction is trustworthy.
  updated
};

// Local simulation/adapter boundary, not a BLE command or route source.
// Pass an unconfirmed match on ambiguity or loss of position. An observation
// with reliable fix data can follow it, but a delayed fix cannot bring back
// the old arrow. Use the original local sample time for matches and the
// time of observation for loss of fix. The renderer still checks freshness.
inline RouteObservationResult apply_local_route_observation(
    ManeuverTracker& tracker, uint32_t generation, uint32_t sequence, uint32_t maneuver,
    const uint32_t* cumulative_mm, std::size_t count, const RoutePosition& match,
    std::size_t maneuver_vertex, TurnCue turn) {
  RouteCue cue{TurnCue::none, 0, match.sampled_ms};
  const bool valid = make_route_distance_cue(cumulative_mm, count, match, maneuver_vertex, turn, cue);
  if (!tracker.update(generation, sequence, maneuver, cue, !match.confirmed)) return RouteObservationResult::ignored;
  return valid ? RouteObservationResult::updated : RouteObservationResult::suppressed;
}

}  // namespace motolink
