#pragma once

#include <cstddef>
#include "motolink/navigation_view.hpp"

namespace motolink {

// Local input only: positions expressed as chainage along a single ordered
// route. A future adapter must resolve the match and attach the right route
// generation before calling. GNSS coordinates alone do not identify a lane
// or a segment, especially near parallel roads and hairpins.
struct RoutePosition {
  bool confirmed;
  std::size_t segment;
  uint32_t offset_mm;
  uint32_t sampled_ms;
};

constexpr std::size_t route_distance_max_vertices = 512;

// cumulative_mm grows from zero along the geometry, not along a chord.
// Failure leaves the previous output untouched; never reuse it as a new cue.
inline bool make_route_distance_cue(const uint32_t* cumulative_mm, std::size_t size,
                                    const RoutePosition& match, std::size_t maneuver_vertex,
                                    TurnCue turn, RouteCue& out) {
  if (!match.confirmed || !cumulative_mm || size < 2 || size > route_distance_max_vertices ||
      match.segment >= size - 1 || maneuver_vertex >= size ||
      (turn != TurnCue::straight && turn != TurnCue::left && turn != TurnCue::right) ||
      cumulative_mm[0] != 0) return false;
  for (std::size_t i = 1; i < size; ++i) {
    if (cumulative_mm[i] <= cumulative_mm[i - 1]) return false;
  }
  const uint32_t start = cumulative_mm[match.segment];
  if (match.offset_mm > cumulative_mm[match.segment + 1] - start) return false;
  const uint32_t current = start + match.offset_mm;
  const uint32_t turn_mm = cumulative_mm[maneuver_vertex];
  if (current > turn_mm) return false;
  const uint32_t remaining_mm = turn_mm - current;
  // Round up without overflow. A nonzero remainder must never say "Ora".
  out = {turn, remaining_mm / 1000u + (remaining_mm % 1000u != 0), match.sampled_ms};
  return true;
}
}  // namespace motolink
