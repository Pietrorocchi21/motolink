// Fixed synthetic data only. No provider, routes, or locations are read.
#include "motolink/navigation_presentation.hpp"
#include <cassert>
#include <cstdio>

using namespace motolink;

int main() {
  ManeuverTracker track;
  NavigationPresentation ui;
  auto emit = [&](const char* label, uint32_t now, bool fix) {
    const auto f = ui.draw(track, fix, now, 500, false);
    const char* turn = f.cue.turn == TurnCue::left ? "left"
                     : f.cue.turn == TurnCue::right ? "right"
                     : f.cue.turn == TurnCue::straight ? "straight" : "none";
    const char* status = f.status == NavigationFrameStatus::gps_missing ? "gps"
                       : f.status == NavigationFrameStatus::matching ? "matching"
                       : f.status == NavigationFrameStatus::idle ? "idle"
                       : f.status == NavigationFrameStatus::guidance ? "guidance" : "unavailable";
    std::printf("{\"label\":\"%s\",\"status\":\"%s\",\"turn\":\"%s\",\"layout\":\"%s\",\"valid\":%s,\"meters\":%lu,\"arc\":%u,\"opacity\":%u}\n",
        label, status, turn, f.layout == NavigationLayout::minimap ? "map" : "arrow",
        f.arc_visible ? "true" : "false", static_cast<unsigned long>(f.cue.meters),
        static_cast<unsigned>(f.arc_permyriad), static_cast<unsigned>(f.minimap_opacity));
  };
  emit("idle", 1, false);
  assert(track.begin_route(0) && track.update(0, 0, 0, {TurnCue::left, 300, 10}));
  emit("initial", 10, true);
  assert(track.update(0, 1, 0, {TurnCue::left, 180, 90}));
  emit("start", 90, true);
  emit("mid-arrow", 210, true);
  track.select(NavigationLayout::minimap);
  emit("mid-map", 210, true);
  emit("settled", 330, true);
  emit("fully-map", 470, true);
  emit("no-fix", 471, false);
  emit("waiting-for-match", 480, true);
  assert(track.update(0, 2, 0, {TurnCue::left, 0, 490}));
  emit("at-turn", 490, true);
  assert(track.end_route(0));
  emit("stopped", 491, false);
  assert(track.begin_route(1));
  track.select(NavigationLayout::arrow);
  assert(track.update(1, 0, 0, {TurnCue::left, 100, 500}));
  emit("left", 500, true);
  assert(track.update(1, 1, 1, {TurnCue::right, 100, 501}));
  emit("right", 501, true);
  assert(track.update(1, 2, 2, {TurnCue::straight, 100, 502}));
  emit("straight", 502, true);
}
