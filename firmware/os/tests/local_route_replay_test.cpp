#include "motolink/local_route_observation.hpp"
#include "motolink/navigation_presentation.hpp"
#include <cassert>

using namespace motolink;

int main() {
  using Result = RouteObservationResult;
  ManeuverTracker track;
  NavigationPresentation ui;
  const uint32_t hairpin[] = {0, 100000, 110000, 210000};
  auto observe_hairpin = [&](uint32_t seq, RoutePosition pos) {
    return apply_local_route_observation(track, 1, seq, 5, hairpin, 4, pos, 3, TurnCue::left);
  };
  auto view = [&](uint32_t now, bool fix = true) {
    return ui.draw(track, fix, now, 500, true);
  };
  assert(track.begin_route(1));
  assert(observe_hairpin(10, {true, 0, 10000, 50}) == Result::updated);
  assert(view(50).cue.meters == 200);
  assert(observe_hairpin(11, {false, 0, 0, 60}) == Result::suppressed);
  assert(!view(60).arc_visible && view(60).cue.turn == TurnCue::none);
  assert(observe_hairpin(10, {true, 0, 10000, 50}) == Result::ignored);
  // An asynchronous match may be sequenced at completion, after the loss.
  assert(observe_hairpin(12, {true, 0, 10000, 50}) == Result::ignored);
  assert(!view(61).arc_visible);
  assert(observe_hairpin(12, {true, 2, 50000, 70}) == Result::updated);
  assert(view(70).arc_permyriad == 7500);
  assert(!view(80, false).arc_visible);
  assert(observe_hairpin(13, {false, 0, 0, 80}) == Result::suppressed);
  assert(!view(81).arc_visible); // GPS back, but still no confirmed route match.
  assert(observe_hairpin(14, {true, 2, 60000, 82}) == Result::updated);
  assert(view(82).cue.meters == 40 && view(82).arc_permyriad == 8000);
  assert(observe_hairpin(15, {false, 0, 0, 81}) == Result::ignored);
  assert(view(83).cue.meters == 40);
  assert(!view(582).arc_visible);

  const uint32_t detour[] = {0, 80000, 140000};
  assert(track.begin_route(2));
  assert(observe_hairpin(15, {true, 2, 60000, 590}) == Result::ignored);
  assert(!view(590).arc_visible);
  assert(apply_local_route_observation(track, 2, 0, 5, detour, 3,
      {true, 0, 20000, 600}, 1, TurnCue::right) == Result::updated);
  track.select(NavigationLayout::minimap);
  assert(view(600).cue.turn == TurnCue::right && view(600).cue.meters == 60);
  assert(view(600).arc_permyriad == 0 && view(600).layout == NavigationLayout::minimap);
  assert(observe_hairpin(16, {false, 0, 0, 601}) == Result::ignored);
  assert(view(601).cue.turn == TurnCue::right);
  assert(apply_local_route_observation(track, 2, 1, 5, detour, 3,
      {true, 1, 1000, 602}, 1, TurnCue::right) == Result::suppressed);
  assert(!view(602).arc_visible); // Position is already beyond the missed turn.
  assert(track.end_route(2));
  assert(apply_local_route_observation(track, 2, 2, 5, detour, 3,
      {true, 0, 20000, 603}, 1, TurnCue::right) == Result::ignored);
  assert(track.begin_route(3));
  auto observe_wrap = [&](uint32_t seq, uint32_t sampled) {
    return apply_local_route_observation(track, 3, seq, 5, detour, 3,
        {true, 0, 20000, sampled}, 1, TurnCue::right);
  };
  assert(observe_wrap(0, UINT32_MAX) == Result::updated);
  assert(observe_wrap(1, 0) == Result::updated);
  assert(observe_wrap(2, UINT32_MAX) == Result::ignored);
  assert(observe_wrap(2, 0x80000000u) == Result::ignored);
  assert(view(1).cue.turn == TurnCue::right);
  // The producer sees loss, but the display skips it. An old callback using
  // the loss tick (and a new sequence) must not resurrect arrow or map.
  ManeuverTracker hidden_loss;
  NavigationPresentation slow_display;
  hidden_loss.select(NavigationLayout::minimap);
  auto observe_slow = [&](uint32_t route, uint32_t seq, bool valid, uint32_t sampled) {
    return apply_local_route_observation(hidden_loss, route, seq, 5, detour, 3,
        {valid, 0, 20000, sampled}, 1, TurnCue::right);
  };
  using Status = NavigationFrameStatus;
  assert(hidden_loss.begin_route(10));
  assert(observe_slow(10, 0, true, UINT32_MAX-1) == Result::updated);
  assert(slow_display.draw(hidden_loss, true, UINT32_MAX-1, 500, true).minimap_opacity == 10000);
  assert(observe_slow(10, 1, false, UINT32_MAX) == Result::suppressed);
  assert(observe_slow(10, 2, true, UINT32_MAX) == Result::ignored);
  assert(observe_slow(10, 2, true, UINT32_MAX-1) == Result::ignored);
  auto blocked = slow_display.draw(hidden_loss, true, 0, 500, true);
  assert(blocked.status == Status::matching && blocked.cue.turn == TurnCue::none &&
         !blocked.arc_visible && blocked.minimap_opacity == 0);
  assert(hidden_loss.begin_route(11));
  assert(observe_slow(11, 0, true, UINT32_MAX) == Result::ignored);
  assert(observe_slow(11, 0, false, UINT32_MAX-1) == Result::ignored);
  assert(slow_display.draw(hidden_loss, true, 0, 500, true).status == Status::matching);
  assert(observe_slow(11, 0, true, 0) == Result::updated);
  const auto recovered = slow_display.draw(hidden_loss, true, 0, 500, true);
  assert(recovered.status == Status::guidance && recovered.cue.turn == TurnCue::right &&
         recovered.arc_visible && recovered.minimap_opacity == 10000);
  // Same-tick corrections in ordinary guidance remain allowed.
  assert(observe_slow(11, 1, true, 0) == Result::updated);

}
