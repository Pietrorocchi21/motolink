#pragma once
#include "motolink/minimap_observation.hpp"

namespace motolink {
// Borrow immutable arrays for the life of the bench. turns[i] is at vertex i.
struct DemoItinerary {
  const MapPointMm* points;
  const uint32_t* chain;
  const TurnCue* turns;
  std::size_t count;
  double latitude, longitude, east_scale;
};

#include "demo_primary.inc"

inline const DemoItinerary& demo_itinerary(bool west) {
  static constexpr MapPointMm points[] = {{0,0}, {0,166980}, {-111320,166980}, {-111320,278300}};
  static constexpr uint32_t chain[] = {0,166980,278300,389620};
  static constexpr TurnCue turns[] = {TurnCue::none, TurnCue::left, TurnCue::right, TurnCue::none};
  static constexpr DemoItinerary westbound = {points, chain, turns, 4, 0, 0, 111320000};
  return west ? westbound : demo_primary();
}
}  // namespace motolink
