#include "motolink/local_route_projection.hpp"
#include "motolink/local_route_observation.hpp"
#include <cassert>
#include <initializer_list>

using namespace motolink;

int main() {
  using Status = LocalProjectionStatus;
  using Result = RouteObservationResult;
  const MapPointMm hairpin[] = {{0, 0}, {100000, 0}, {100000, 10000}, {0, 10000}};
  const uint32_t chain[] = {0, 100000, 110000, 210000};
  auto project = [&](MapPointMm p, uint32_t time) {
    return project_local_route(hairpin, chain, 4, p, time, 8000, 3000);
  };
  auto first = project({10000, 0}, 10);
  assert(first.status == Status::unique && first.position.segment == 0 &&
         first.position.offset_mm == 10000);
  auto near_tie = project({10000, 3500}, 20);
  assert(near_tie.status == Status::ambiguous && !near_tie.position.confirmed &&
         near_tie.position.sampled_ms == 20);
  assert(project({10000, 5000}, 20).status == Status::ambiguous);
  assert(project({100000, 0}, 20).status == Status::ambiguous);
  assert(project({50000, -8000}, 20).status == Status::unique);
  assert(project({50000, -8001}, 20).status == Status::too_far);
  const MapPointMm cross[] = {{-10000,-10000},{10000,10000},{-10000,10000},{10000,-10000}};
  assert(project_local_route(cross, chain, 4, {0,0}, 30, 8000, 3000).status == Status::ambiguous);
  const MapPointMm split[] = {{-10000,0},{0,0},{10000,0},{10000,10000},{-10000,-10000}};
  const uint32_t lengths[] = {0,10000,20000,30000,58284};
  for (int x : {-1, 0, 1}) {
    auto pos = project_local_route(split, lengths, 3, {x,0}, 30, 8000, 3000);
    assert(pos.status == Status::unique);
    assert(lengths[pos.position.segment] + pos.position.offset_mm == unsigned(10000 + x));
    // Same straight vertex, but a third, non-adjacent segment crosses it.
    assert(project_local_route(split, lengths, 5, {x,0}, 30, 8000, 3000).status == Status::ambiguous);
  }
  const MapPointMm bend[] = {{-10000,0},{0,0},{10000,1000}};
  auto curved = [&](MapPointMm p) {
    return project_local_route(bend, lengths, 3, p, 30, 8000, 3000);
  };
  assert(curved({-1000,0}).status == Status::unique);
  assert(curved({0,0}).status == Status::unique);
  assert(curved({1000,100}).status == Status::unique);
  assert(curved({-50,1000}).status == Status::ambiguous); // two interior projections
  const MapPointMm folded[] = {{-10000,0},{0,0},{-10000,1000}};
  assert(project_local_route(folded, lengths, 3, {-1000,50}, 30, 8000, 3000).status == Status::ambiguous);
  const MapPointMm reverse[] = {{0,0},{10000,0},{0,0}};
  assert(project_local_route(reverse, lengths, 3, {9900,0}, 30, 8000, 3000).status == Status::ambiguous);
  const MapPointMm duplicate[] = {{0,0},{1000,0},{1000,0}};
  assert(project_local_route(duplicate, chain, 3, {0,0}, 30, 8000, 3000).status == Status::invalid);
  const uint32_t backwards[] = {0, 100, 50, 200};
  assert(project_local_route(hairpin, backwards, 4, {0,0}, 30, 8000, 3000).status == Status::invalid);
  assert(project({INT32_MIN, 0}, 30).status == Status::invalid);
  assert(project_local_route(hairpin, chain, 513, {0,0}, 30, 8000, 3000).status == Status::invalid);
  auto endpoint = project_local_route(hairpin, chain, 2, {100100, 0}, 30, 8000, 3000);
  assert(endpoint.status == Status::unique && endpoint.position.offset_mm == 100000);

  ManeuverTracker track;
  NavigationPresentation ui;
  assert(track.begin_route(1));
  track.select(NavigationLayout::minimap);
  auto observe = [&](uint32_t seq, LocalProjection p) {
    return apply_local_route_observation(track, 1, seq, 1, chain, 4, p.position, 3, TurnCue::left);
  };
  auto frame = [&](uint32_t time) { return ui.draw(track, true, time, 500, true); };
  assert(observe(1, first) == Result::updated);
  assert(frame(10).cue.meters == 200);
  assert(observe(2, near_tie) == Result::suppressed);
  auto lost = frame(20);
  assert(lost.cue.turn == TurnCue::none && !lost.arc_visible && !lost.minimap_opacity);
  assert(observe(3, first) == Result::ignored);
  assert(observe(3, project({50000,10000}, 30)) == Result::updated);
  assert(frame(30).cue.meters == 50);
}
