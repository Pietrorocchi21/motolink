#pragma once

#include <cstdint>
#include "motolink/navigation_presentation.hpp"
#include "motolink/route_distance.hpp"

namespace motolink {

// Local, already projected geometry. Neither format is a wire contract.
struct MapPointMm { int32_t east, north; };
struct MapObservation {
  uint32_t route, sequence, maneuver;
  RoutePosition match;
  const uint32_t* chainage_mm;
  const MapPointMm* vertices;
  std::size_t count, turn_vertex;
};

// Borrowed slice; valid only while the matching route buffer stays alive.
// The first point is the confirmed match; subsequent points are on the
// existing segments. Drawing the slice needs no allocation or full copy.
struct MapSlice {
  MapPointMm matched{};
  const MapPointMm* ahead = nullptr;
  std::size_t count = 0;
};

inline int32_t map_lerp(int32_t from, int32_t to, uint32_t offset, uint32_t length) {
  return static_cast<int32_t>(from + (static_cast<int64_t>(to) - from) * offset / length);
}

// Use the identity captured with the drawn cue, not a second snapshot.
inline bool make_map_slice(const NavigationFrame& frame, const MapObservation& obs, MapSlice& out) {
  out = MapSlice{};
  if (frame.status != NavigationFrameStatus::guidance || !frame.arc_visible ||
      !frame.minimap_opacity ||
      obs.route != frame.route || obs.sequence != frame.sequence || obs.maneuver != frame.maneuver ||
      obs.match.sampled_ms != frame.sampled_ms || !obs.vertices) return false;
  RouteCue check{};
  if (!make_route_distance_cue(obs.chainage_mm, obs.count, obs.match, obs.turn_vertex,
                               frame.cue.turn, check) ||
      !check.meters || check.meters != frame.cue.meters) return false;
  constexpr int32_t bound_mm = 100000000;
  for (std::size_t i = obs.match.segment; i <= obs.turn_vertex; ++i) {
    const auto p = obs.vertices[i];
    if (p.east < -bound_mm || p.east > bound_mm || p.north < -bound_mm || p.north > bound_mm)
      return false;
    if (i > obs.match.segment && p.east == obs.vertices[i - 1].east &&
        p.north == obs.vertices[i - 1].north) return false;
  }

  const auto segment = obs.match.segment;
  const auto span = obs.chainage_mm[segment + 1] - obs.chainage_mm[segment];
  const auto first = obs.vertices[segment], second = obs.vertices[segment + 1];
  out.matched = {map_lerp(first.east, second.east, obs.match.offset_mm, span),
                 map_lerp(first.north, second.north, obs.match.offset_mm, span)};
  const auto next = segment + ((obs.match.offset_mm == span) ? 2 : 1);
  if (next > obs.turn_vertex) { out = MapSlice{}; return false; }
  out.ahead = obs.vertices + next;
  out.count = obs.turn_vertex - next + 1;
  return true;
}
}  // namespace motolink
