#include "motolink/navigation_presentation.hpp"
#include <cassert>

using namespace motolink;

int main() {
  ManeuverTracker track;
  NavigationPresentation ui;
  auto frame = ui.draw(track, false, 0, 500, false);
  assert(frame.status == NavigationFrameStatus::idle);
  assert(!frame.arc_visible && frame.cue.turn == TurnCue::none);
  assert(track.begin_route(0) && track.update(0, 0, 7, {TurnCue::left, 300, 10}));
  assert(ui.draw(track, true, 10, 500, false).arc_permyriad == 0);
  assert(track.update(0, 1, 7, {TurnCue::left, 180, 90}));
  frame = ui.draw(track, true, 90, 500, false);
  assert(frame.arc_visible && frame.cue.turn == TurnCue::left && frame.cue.meters == 180);
  assert(frame.arc_permyriad == 0 && frame.layout == NavigationLayout::arrow);
  frame = ui.draw(track, true, 210, 500, false);
  assert(frame.arc_permyriad == 3000);
  track.select(NavigationLayout::minimap);
  frame = ui.draw(track, true, 210, 500, false);
  assert(frame.arc_permyriad == 3000 && frame.layout == NavigationLayout::minimap);
  assert(frame.cue.turn == TurnCue::left && frame.cue.meters == 180);
  assert(ui.draw(track, true, 330, 500, false).arc_permyriad == 4000);

  assert(track.update(0, 2, 7, {TurnCue::left, 150, 400}));
  assert(ui.draw(track, true, 400, 500, false).arc_permyriad == 4000);
  assert(track.update(0, 3, 7, {TurnCue::left, 240, 520}));
  frame = ui.draw(track, true, 520, 500, false);
  assert(frame.arc_permyriad == 4750 && frame.cue.meters == 240);
  assert(ui.draw(track, true, 640, 500, false).arc_permyriad < 4750);
  assert(ui.draw(track, true, 760, 500, false).arc_permyriad == 2000);
  assert(track.update(0, 4, 7, {TurnCue::left, 0, 800}));
  assert(ui.draw(track, true, 800, 500, false).arc_permyriad == 10000);

  assert(track.update(0, 5, 8, {TurnCue::right, 500, 810}));
  assert(ui.draw(track, true, 810, 500, false).arc_permyriad == 0);
  assert(track.update(0, 6, 8, {TurnCue::right, 250, 820}));
  assert(ui.draw(track, true, 820, 500, true).arc_permyriad == 5000);
  frame = ui.draw(track, false, 821, 500, false);
  assert(!frame.arc_visible && frame.arc_permyriad == 0 && frame.cue.turn == TurnCue::none);
  frame = ui.draw(track, true, 822, 500, false);
  assert(!frame.arc_visible && frame.minimap_opacity == 0 && frame.cue.turn == TurnCue::none);
  assert(track.update(0, 7, 8, {TurnCue::right, 240, 821}));
  assert(!ui.draw(track, true, 823, 500, false).arc_visible); // During last lost fix.
  assert(track.update(0, 8, 8, {TurnCue::right, 240, 824}));
  assert(ui.draw(track, true, 824, 500, false).arc_permyriad == 5200);
  assert(!ui.draw(track, true, 1324, 500, false).arc_visible);
  assert(track.begin_route(1) && track.update(1, 0, 8, {TurnCue::straight, 300, 1325}));
  assert(ui.draw(track, true, 1325, 500, false).arc_permyriad == 0);
  assert(track.update(1, 1, 8, {TurnCue::straight, 210, 1326}));
  assert(ui.draw(track, true, 1326, 500, true).arc_permyriad == 3000);
  assert(track.begin_route(2) && track.update(2, 0, 8, {TurnCue::left, 100, 1327}));
  assert(ui.draw(track, true, 1327, 500, false).arc_permyriad == 0);

  assert(ui.draw(track, false, 1330, 500, false).status == NavigationFrameStatus::gps_missing);
  assert(track.end_route(2));
  frame = ui.draw(track, true, 1331, 500, false);
  assert(frame.status == NavigationFrameStatus::idle && !frame.arc_visible);
  assert(!track.update(2, 1, 8, {TurnCue::left, 90, 1331}));
  assert(track.begin_route(3) && track.update(3, 0, 8, {TurnCue::left, 90, 1330}));
  assert(ui.draw(track, true, 1331, 500, false).status == NavigationFrameStatus::matching);
  assert(track.update(3, 1, 8, {TurnCue::left, 85, 1332}));
  assert(ui.draw(track, true, 1332, 500, false).status == NavigationFrameStatus::guidance);

  ManeuverTracker fade;
  NavigationPresentation fade_ui;
  constexpr auto near_wrap = UINT32_MAX - 100u;
  assert(fade.begin_route(0) && fade.update(0, 0, 2, {TurnCue::left, 100, near_wrap}));
  assert(fade_ui.draw(fade, true, near_wrap, 1000, false).minimap_opacity == 0);
  fade.select(NavigationLayout::minimap);
  assert(fade_ui.draw(fade, true, near_wrap, 1000, false).minimap_opacity == 0);
  const auto mid_fade = fade_ui.draw(fade, true, near_wrap + 130u, 1000, false);
  assert(mid_fade.minimap_opacity == 7500 && mid_fade.arc_permyriad == 0 && mid_fade.cue.meters == 100);
  fade.select(NavigationLayout::arrow);
  assert(fade_ui.draw(fade, true, near_wrap + 130u, 1000, false).minimap_opacity == 7500);
  assert(fade_ui.draw(fade, true, near_wrap + 260u, 1000, false).minimap_opacity == 1875);
  assert(fade_ui.draw(fade, true, near_wrap + 390u, 1000, false).minimap_opacity == 0);
  fade.select(NavigationLayout::minimap);
  assert(fade_ui.draw(fade, true, near_wrap + 400u, 1000, true).minimap_opacity == 10000);
  assert(fade_ui.draw(fade, false, near_wrap + 410u, 1000, false).minimap_opacity == 0);
  assert(!fade_ui.draw(fade, true, near_wrap + 419u, 1000, false).arc_visible);
  assert(fade.update(0, 1, 2, {TurnCue::left, 90, near_wrap + 420u}));
  assert(fade_ui.draw(fade, true, near_wrap + 420u, 1000, false).minimap_opacity == 0);
  assert(fade_ui.draw(fade, true, near_wrap + 680u, 1000, false).minimap_opacity == 10000);

  ManeuverTracker wrap;
  NavigationPresentation wrap_ui;
  assert(wrap.begin_route(0) && wrap.update(0, 0, 0, {TurnCue::right, 100, UINT32_MAX-200}));
  assert(wrap_ui.draw(wrap, true, UINT32_MAX-200, 500, false).arc_permyriad == 0);
  assert(wrap.update(0, 1, 0, {TurnCue::right, 50, UINT32_MAX-99}));
  assert(wrap_ui.draw(wrap, true, UINT32_MAX-99, 500, false).arc_permyriad == 0);
  assert(wrap_ui.draw(wrap, true, 20, 500, false).arc_permyriad == 3750);
  assert(wrap_ui.draw(wrap, true, 140, 500, false).arc_permyriad == 5000);
  assert(!wrap_ui.draw(wrap, false, 141, 500, false).arc_visible);
  assert(!wrap_ui.draw(wrap, true, 142, 500, false).arc_visible);
  assert(wrap.update(0, 2, 0, {TurnCue::right, 49, 143}));
  assert(wrap_ui.draw(wrap, true, 143, 500, false).arc_permyriad == 5100);
  ManeuverTracker lost_at_wrap;
  NavigationPresentation lost_ui;
  assert(lost_at_wrap.begin_route(0));
  assert(lost_at_wrap.update(0, 0, 0, {TurnCue::right, 100, UINT32_MAX-1}));
  assert(lost_ui.draw(lost_at_wrap, true, UINT32_MAX-1, 500, false).arc_visible);
  assert(!lost_ui.draw(lost_at_wrap, false, UINT32_MAX, 500, false).arc_visible);
  assert(!lost_ui.draw(lost_at_wrap, true, 0, 500, false).arc_visible);
  assert(lost_at_wrap.update(0, 1, 0, {TurnCue::right, 95, 0}));
  assert(lost_ui.draw(lost_at_wrap, true, 0, 500, false).arc_visible);
}
