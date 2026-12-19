#include "motolink/maneuver_tracker.hpp"
#include "motolink/route_distance.hpp"
#include <cassert>

using namespace motolink;

int main() {
  // Synthetic U-shaped road: (0,0) -> (100,0) -> (100,10) -> (0,10).
  // At (10,0) the target is about 14 m away as the crow flies and 200 m
  // along the roadway. The trusted route adapter supplies segment/offset.
  const uint32_t route[] = {0, 100000, 110000, 210000};
  RouteCue cue{TurnCue::none, 0, 0};
  ManeuverTracker tracker;
  assert(tracker.begin_route(1));
  assert(make_route_distance_cue(route, 4, {true, 0, 10000, 50}, 3, TurnCue::left, cue));
  assert(cue.turn == TurnCue::left && cue.meters == 200 && cue.sampled_ms == 50);
  assert(tracker.update(1, 0, 5, cue));
  assert(tracker.progress(true, 50, 500).percent == 0);

  // The matcher has not resolved these two parallel legs. Do not invent
  // a new cue from a nearest point; leave the last cue timestamp alone.
  assert(!make_route_distance_cue(route, 4, {false, 2, 90000, 60}, 3, TurnCue::left, cue));
  assert(cue.meters == 200 && cue.sampled_ms == 50);
  assert(!tracker.progress(true, 550, 500).visible);
  assert(!tracker.progress(false, 60, 500).visible);

  assert(make_route_distance_cue(route, 4, {true, 2, 50000, 600}, 3, TurnCue::left, cue));
  assert(cue.meters == 50 && tracker.update(1, 1, 5, cue));
  assert(tracker.progress(true, 600, 500).percent == 75);
  assert(make_route_distance_cue(route, 4, {true, 2, 99999, 601}, 3, TurnCue::left, cue));
  assert(cue.meters == 1);
  assert(make_route_distance_cue(route, 4, {true, 2, 100000, 602}, 3, TurnCue::left, cue));
  assert(cue.meters == 0);
  assert(!make_route_distance_cue(route, 4, {true, 2, 1, 603}, 2, TurnCue::left, cue));
  assert(!make_route_distance_cue(route, 4, {true, 2, 100001, 603}, 3, TurnCue::left, cue));
  assert(!make_route_distance_cue(route, 4, {true, 3, 0, 603}, 3, TurnCue::left, cue));
  assert(!make_route_distance_cue(route, 4, {true, 0, 0, 603}, 4, TurnCue::left, cue));
  assert(!make_route_distance_cue(route, 4, {true, 0, 0, 603}, 1, TurnCue::none, cue));
  assert(!make_route_distance_cue(nullptr, 4, {true, 0, 0, 603}, 1, TurnCue::left, cue));
  assert(!make_route_distance_cue(route, 0, {true, 0, 0, 603}, 1, TurnCue::left, cue));
  assert(!make_route_distance_cue(route, route_distance_max_vertices + 1, {true, 0, 0, 603}, 1, TurnCue::left, cue));

  const uint32_t duplicate[] = {0, 10, 10};
  assert(!make_route_distance_cue(duplicate, 3, {true, 0, 0, 603}, 2, TurnCue::left, cue));
  const uint32_t reversed[] = {0, 10, 8};
  assert(!make_route_distance_cue(reversed, 3, {true, 0, 0, 603}, 2, TurnCue::left, cue));
  const uint32_t long_route[] = {0, UINT32_MAX-1, UINT32_MAX};
  assert(make_route_distance_cue(long_route, 3, {true, 0, 0, 603}, 2, TurnCue::right, cue));
  assert(cue.meters == 4294968);
  assert(tracker.begin_route(2));
  assert(!tracker.update(1, 2, 5, cue)); // Late update from the replaced route.
  assert(!tracker.progress(true, 604, 500).visible);
}
