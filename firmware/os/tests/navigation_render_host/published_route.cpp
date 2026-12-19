#include "motolink/local_route_observation.hpp"
#include "motolink/navigation_presentation.hpp"

#include <cassert>
#include <cstdio>
#include <iostream>

using namespace motolink;

int main() {
  std::size_t count{}, turn{};
  uint32_t m6{}, m8{};
  uint32_t chainage[route_distance_max_vertices]{};
  if (!(std::cin >> count >> turn >> m6 >> m8) || count != 11 || turn != 9) return 2;
  for (std::size_t i = 0; i < count; ++i) if (!(std::cin >> chainage[i])) return 2;

  ManeuverTracker tracker;
  NavigationPresentation display;
  using Result = RouteObservationResult;
  using Status = NavigationFrameStatus;
  assert(tracker.begin_route(1));
  auto observe = [&](uint32_t seq, RoutePosition pos) {
    return apply_local_route_observation(tracker, 1, seq, 2, chainage, count,
                                         pos, turn, TurnCue::straight);
  };
  auto frame = [&](const char* name, uint32_t time, bool fix, Status expected, uint32_t meters, uint16_t arc) {
    const auto f = display.draw(tracker, fix, time, 500, true);
    assert(f.status == expected && f.cue.meters == meters && f.arc_permyriad == arc);
    const bool guide = expected == Status::guidance;
    assert(f.arc_visible == guide && f.cue.turn == (guide ? TurnCue::straight : TurnCue::none));
    if (!guide) assert(!f.minimap_opacity);
    std::printf("{\"label\":\"%s\",\"status\":\"%s\",\"turn\":\"%s\",\"valid\":%s,\"meters\":%u,\"arc\":%u,\"opacity\":%u}\n",
                name, guide ? "guidance" : expected == Status::gps_missing ? "gps" :
                expected == Status::matching ? "matching" : "idle",
                guide ? "straight" : "none", guide ? "true" : "false",
                static_cast<unsigned>(f.cue.meters), static_cast<unsigned>(f.arc_permyriad),
                static_cast<unsigned>(f.minimap_opacity));
  };
  assert(observe(1, {true, 6, 0, 100}) == Result::updated);
  frame("v6", 100, true, Status::guidance, m6, 0);
  assert(observe(2, {true, 8, 0, 200}) == Result::updated);
  const uint16_t progress = static_cast<uint16_t>((m6 - m8) * 100 / m6 * 100);
  frame("v8", 200, true, Status::guidance, m8, progress);
  // Change view without rendering an unrelated placeholder map.
  tracker.select(NavigationLayout::minimap);
  assert(display.draw(tracker, true, 200, 500, true).arc_permyriad == progress);
  tracker.select(NavigationLayout::arrow);

  frame("gps-lost", 201, false, Status::gps_missing, 0, 0);
  frame("waiting", 202, true, Status::matching, 0, 0);
  assert(observe(3, {true, 9, 0, 203}) == Result::updated);
  frame("v9", 203, true, Status::guidance, 0, 10000);

  // The trusted replay reached the final vertex. Arrival is not another turn.
  assert(tracker.end_route(1));
  assert(observe(4, {true, 8, 0, 204}) == Result::ignored);
  frame("arrival", 204, true, Status::idle, 0, 0);
}
