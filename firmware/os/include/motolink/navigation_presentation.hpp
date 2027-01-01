#pragma once

#include "motolink/maneuver_tracker.hpp"

namespace motolink {

enum class NavigationFrameStatus { guidance, gps_missing, matching, unavailable, idle, off_route, arrived, final_leg };

struct NavigationFrame {
  NavigationFrameStatus status;
  NavigationView cue;
  NavigationLayout layout;
  bool arc_visible;
  uint16_t arc_permyriad;  // 0..10000, independent of panel geometry.
  uint16_t minimap_opacity;  // 0..10000; never changes the cue geometry.
  uint32_t route, sequence, maneuver, sampled_ms;  // Same observation as the cue.
  uint32_t final_meters;  // Only for a confirmed final leg. Zero means unavailable.
};

// Local display model, called repeatedly by a renderer. The arc and map
// animate independently; the latest validated arrow and distance are never delayed.
class NavigationPresentation {
 public:
  static constexpr uint32_t arc_duration_ms = 240;
  static constexpr uint32_t minimap_duration_ms = 260;

  NavigationFrame draw(const ManeuverTracker& tracker, bool fix_current,
                       uint32_t now, uint32_t max_age, bool reduced_motion,
                       bool fade_layout_only = false) {
    const auto state = tracker.snapshot(fix_current, now, max_age);
    if (!fix_current) {
      waiting_for_rematch_ = true;
      last_no_fix_ms_ = now;
    }
    // GPS may recover before the route matcher. Require a new confirmed
    // sample after the last observed loss; compare relative ages across wrap.
    if (waiting_for_rematch_ && state.progress.visible &&
        now - state.sampled_ms < now - last_no_fix_ms_) waiting_for_rematch_ = false;
    if (!state.progress.visible || waiting_for_rematch_) {
      visible_ = running_ = false;
      minimap_to_ = minimap_from_ = 0;
      const auto status = !state.route_active ? NavigationFrameStatus::idle
                         : !fix_current ? NavigationFrameStatus::gps_missing
                         : (waiting_for_rematch_ || state.position_match_pending) ? NavigationFrameStatus::matching
                                               : NavigationFrameStatus::unavailable;
      return {status, {TurnCue::none, 0}, state.layout, false, 0, 0, 0, 0, 0, 0, 0};
    }
    const auto desired = static_cast<uint16_t>(state.progress.percent * 100u);
    if (!visible_ || route_ != state.route || maneuver_ != state.maneuver ||
        reduced_motion || state.cue.meters == 0) {
      running_ = false;
      target_ = desired;
    } else if (desired != target_) {
      from_ = current(now);
      started_ = now;
      target_ = desired;
      running_ = from_ != target_;
    }
    route_ = state.route;
    maneuver_ = state.maneuver;
    const bool continuing = visible_;
    visible_ = true;
    const uint16_t next_map = state.layout == NavigationLayout::minimap ? 10000 : 0;
    if (reduced_motion && !(fade_layout_only && continuing)) {
      minimap_from_ = minimap_to_ = next_map;
    } else if (minimap_to_ != next_map) {
      minimap_from_ = minimap_at(now);
      minimap_to_ = next_map;
      minimap_started_ = now;
    }
    const auto opacity = minimap_at(now);
    if (opacity == minimap_to_) minimap_from_ = minimap_to_;
    return {NavigationFrameStatus::guidance, state.cue, state.layout, true, current(now), opacity,
            state.route, state.sequence, state.maneuver, state.sampled_ms, 0};
  }

 private:
  uint16_t current(uint32_t now) {
    if (!running_) return target_;
    const uint32_t elapsed = now - started_;
    if (elapsed >= arc_duration_ms) {
      running_ = false;
      return target_;
    }
    // Quadratic ease-out over a bounded interval, with signed interpolation
    // so a corrected distance can move the ring backwards without overflow.
    constexpr int32_t total = arc_duration_ms * arc_duration_ms;
    const auto remaining = static_cast<int32_t>(arc_duration_ms - elapsed);
    const int32_t advanced = total - remaining * remaining;
    const int32_t delta = static_cast<int32_t>(target_) - from_;
    return static_cast<uint16_t>(from_ + delta * advanced / total);
  }

  uint16_t minimap_at(uint32_t now) const {
    const uint32_t elapsed = now - minimap_started_;
    if (minimap_from_ == minimap_to_ || elapsed >= minimap_duration_ms) return minimap_to_;
    constexpr int32_t total = minimap_duration_ms * minimap_duration_ms;
    const auto remaining = static_cast<int32_t>(minimap_duration_ms - elapsed);
    const auto delta = static_cast<int32_t>(minimap_to_) - minimap_from_;
    return static_cast<uint16_t>(minimap_from_ + delta * (total - remaining * remaining) / total);
  }

  uint16_t minimap_from_ = 0;
  uint16_t minimap_to_ = 0;
  uint32_t minimap_started_ = 0;
  bool visible_ = false;
  bool waiting_for_rematch_ = false;
  uint32_t last_no_fix_ms_ = 0;
  bool running_ = false;
  uint16_t from_ = 0;
  uint16_t target_ = 0;
  uint32_t started_ = 0;
  uint32_t route_ = 0;
  uint32_t maneuver_ = 0;
};
}  // namespace motolink
