#include "motolink/maneuver_tracker.hpp"
#include <cassert>

using namespace motolink;

int main() {
  ManeuverTracker track;
  assert(!track.update(1, 0, 1, {TurnCue::left, 300, 10}));
  assert(track.begin_route(1));
  assert(!track.progress(true, 10, 500).visible);
  assert(track.update(1, UINT32_MAX, 11, {TurnCue::left, 300, 10}));
  assert(track.progress(true, 10, 500).percent == 0);
  assert(track.update(1, 0, 11, {TurnCue::left, 180, 90}));
  assert(track.progress(true, 90, 500).percent == 40);
  assert(!track.begin_route(1));  // Retry must not clear the original 300 m.
  assert(!track.begin_route(0));
  assert(track.progress(true, 90, 500).percent == 40);
  track.select(NavigationLayout::minimap);
  assert(track.layout() == NavigationLayout::minimap);
  assert(track.progress(true, 90, 500).percent == 40);
  assert(!track.update(1, 0, 11, {TurnCue::left, 290, 100}));
  assert(!track.update(1, UINT32_MAX, 11, {TurnCue::left, 290, 110}));
  assert(!track.update(2, 1, 11, {TurnCue::right, 500, 120}));
  assert(!track.progress(true, 590, 500).visible);  // Expiry at exact boundary.
  assert(!track.progress(false, 91, 500).visible);
  assert(track.update(1, 1, 11, {TurnCue::none, 0, 150}));
  assert(!track.progress(true, 150, 500).visible);
  assert(track.update(1, 2, 11, {TurnCue::left, 30, 200}));
  assert(track.progress(true, 200, 500).percent == 90);
  assert(track.update(1, 3, 11, {TurnCue::left, 0, 250}));
  assert(track.progress(true, 250, 500).percent == 100);
  assert(track.update(1, 4, 12, {TurnCue::right, 600, 300}));
  assert(track.progress(true, 300, 500).percent == 0);
  assert(track.view(true, 300, 500).turn == TurnCue::right);
  assert(track.end_route(1));
  assert(!track.end_route(1));
  assert(!track.progress(true, 301, 500).visible);
  assert(!track.update(1, 5, 12, {TurnCue::right, 500, 301}));
  assert(!track.begin_route(1));  // A stopped route must stay stopped.
  assert(!track.update(1, 6, 12, {TurnCue::right, 500, 301}));
  assert(track.begin_route(2));
  assert(!track.begin_route(1));
  assert(!track.update(1, 6, 12, {TurnCue::right, 480, 302}));
  assert(track.update(2, 0, 12, {TurnCue::none, 0, 303}));
  assert(!track.progress(true, 303, 500).visible);
  assert(track.update(2, 1, 12, {TurnCue::straight, 80, 310}));
  assert(track.layout() == NavigationLayout::minimap);
  assert(track.progress(true, 310, 500).percent == 0);
  assert(track.update(2, 2, 12, {TurnCue::straight, 40, 350}));
  assert(!track.end_route(1));  // A delayed stop must not hide a new route.
  assert(track.progress(true, 350, 500).percent == 50);
  assert(!track.begin_route(0x80000002u));  // Ambiguous half-range jump.
  ManeuverTracker rollover;
  assert(rollover.begin_route(UINT32_MAX));
  assert(rollover.end_route(UINT32_MAX));
  assert(rollover.begin_route(0));
  assert(!rollover.begin_route(UINT32_MAX));
  assert(rollover.update(0, 0, 42, {TurnCue::right, 170, 400}));
  assert(rollover.view(true, 400, 500).turn == TurnCue::right);
}
