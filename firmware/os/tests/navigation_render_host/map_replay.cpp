#include "motolink/minimap_observation.hpp"
#include "motolink/local_route_observation.hpp"
#include <cassert>
#include <cstdio>

using namespace motolink;

int main() {
  const uint32_t lengths[] = {0, 12000, 122000, 180000};
  const MapPointMm first[] = {{0, 0}, {12000, 0}, {12000, 110000}, {-46000, 110000}};
  const MapPointMm reroute[] = {{0, 0}, {0, -12000}, {-110000, -12000}, {-110000, -70000}};
  ManeuverTracker tracker;
  NavigationPresentation display;
  tracker.select(NavigationLayout::minimap);
  assert(tracker.begin_route(10));
  MapObservation obs{10, 5, 23, {true, 0, 0, 100}, lengths, first, 4, 3};
  auto observe = [&](const MapObservation& sample) {
    return apply_local_route_observation(tracker, sample.route, sample.sequence,
        sample.maneuver, sample.chainage_mm, sample.count, sample.match, sample.turn_vertex, TurnCue::left);
  };
  auto emit = [&](const char* label, uint32_t now, bool fix, const MapObservation& candidate,
                  uint32_t meters, bool visible) {
    const auto frame = display.draw(tracker, fix, now, 500, true);
    assert(frame.cue.meters == meters);
    MapSlice selected;
    assert(make_map_slice(frame, candidate, selected) == visible);
    if (!visible) assert(selected.count == 0 && !selected.ahead);
    const char* status = frame.status == NavigationFrameStatus::guidance ? "guidance"
        : frame.status == NavigationFrameStatus::gps_missing ? "gps"
        : frame.status == NavigationFrameStatus::matching ? "matching"
        : frame.status == NavigationFrameStatus::idle ? "idle" : "unavailable";
    std::printf("{\"label\":\"%s\",\"status\":\"%s\",\"turn\":\"%s\",\"valid\":%s,\"meters\":%u,\"arc\":%u,\"opacity\":%u,\"vertices\":[",
                label, status, frame.arc_visible ? "left" : "none", frame.arc_visible ? "true" : "false",
                static_cast<unsigned>(meters), static_cast<unsigned>(frame.arc_permyriad),
                static_cast<unsigned>(frame.minimap_opacity));
    if (visible) {
      auto point = [](const MapPointMm& p) {
        std::printf("[%ld,%ld]", static_cast<long>(p.east), static_cast<long>(p.north));
      };
      point(selected.matched);
      for (std::size_t i = 0; i < selected.count; ++i) {
        std::putchar(',');
        point(selected.ahead[i]);
      }
    }
    std::puts("]}");
  };
  assert(observe(obs) == RouteObservationResult::updated);
  emit("initial", 100, true, obs, 180, true);
  auto advanced = obs;
  advanced.sequence = 6;
  advanced.match = {true, 1, 20000, 200};
  assert(observe(advanced) == RouteObservationResult::updated);
  emit("advanced", 200, true, advanced, 148, true);
  emit("old-sample", 200, true, obs, 148, false);
  auto same_tick = advanced;
  same_tick.sequence = 7; // A corrected match can share timestamp and distance.
  assert(observe(same_tick) == RouteObservationResult::updated);
  emit("old-sequence", 200, true, advanced, 148, false);
  emit("gps-lost", 201, false, same_tick, 0, false);
  emit("waiting", 202, true, same_tick, 0, false);
  same_tick.sequence = 8;
  same_tick.match = {true, 1, 110000, 203};
  assert(observe(same_tick) == RouteObservationResult::updated);
  emit("recovered-on-vertex", 203, true, same_tick, 58, true);
  tracker.select(NavigationLayout::arrow);
  emit("arrow-only", 204, true, same_tick, 58, false);
  tracker.select(NavigationLayout::minimap);
  assert(tracker.begin_route(11));
  emit("rerouting", 205, true, same_tick, 0, false);
  MapObservation changed{11, 1, 23, {true, 0, 0, 206}, lengths, reroute, 4, 3};
  assert(observe(changed) == RouteObservationResult::updated);
  auto previous_generation = changed;
  previous_generation.route = 10;
  previous_generation.vertices = first;
  emit("late-old-route", 206, true, previous_generation, 180, false);
  emit("new-route", 206, true, changed, 180, true);
  changed.sequence++;
  changed.match = {true, 2, 58000, 207};
  assert(observe(changed) == RouteObservationResult::updated);
  emit("at-turn", 207, true, changed, 0, false);
  assert(tracker.end_route(11));
  emit("ended", 208, true, changed, 0, false);
}
