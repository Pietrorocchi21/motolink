#pragma once

#include <cstdint>

namespace motolink {

// UI-only model. An external route source must supply a verified maneuver,
// its remaining distance and its freshness. GPS position alone is not a route.
// Both GPX slots retain one UI cue per vertex. Keep each entry to one byte.
enum class TurnCue : std::uint8_t { none, straight, left, right };
struct RouteCue {
  TurnCue turn;
  uint32_t meters;
  uint32_t sampled_ms;
};
struct NavigationView {
  TurnCue turn;
  uint32_t meters;
};
inline NavigationView navigation_view(const RouteCue& cue, bool route_active,
                                     bool position_current, uint32_t now_ms,
                                     uint32_t max_age_ms) {
  const bool supported = cue.turn == TurnCue::straight || cue.turn == TurnCue::left ||
                         cue.turn == TurnCue::right;
  if (!route_active || !position_current || !supported ||
      now_ms - cue.sampled_ms >= max_age_ms) return {TurnCue::none, 0};
  return {cue.turn, cue.meters};
}
enum class NavigationLayout { arrow, minimap };
struct ApproachProgress {
  bool visible;
  uint8_t percent;
};

// Reference distance captured at the start of this maneuver. Reset that
// reference on the next maneuver, not when switching the screen layout.
inline ApproachProgress approach_progress(const NavigationView& view,
                                          uint32_t reference_meters) {
  if (view.turn == TurnCue::none) return {false, 0};
  if (view.meters == 0) return {true, 100};
  if (reference_meters == 0 || view.meters >= reference_meters) return {true, 0};
  const auto covered = static_cast<uint64_t>(reference_meters - view.meters);
  return {true, static_cast<uint8_t>(covered * 100u / reference_meters)};
}
}  // namespace motolink
