#include "motolink/navigation_band_raster.hpp"
#include <algorithm>
#include <cassert>
#include <vector>

using namespace motolink;

namespace {
constexpr uint16_t accent = 0xBAFE, text = 0xF79F;

std::vector<uint16_t> render(const NavigationFrame& frame, unsigned size, unsigned chunk,
                             const MapObservation* obs = nullptr) {
  NavigationBandRaster renderer;
  std::vector<uint16_t> pixels(size * size, 0xAAAA);
  for (unsigned row = 0; row < size; row += chunk) {
    const auto count = std::min(chunk, size - row);
    assert(renderer.render(frame, size, row, count, pixels.data() + row * size, count * size, obs));
  }
  return pixels;
}

void check_distance(NavigationLayout layout) {
  NavigationFrame f{};
  f.status = NavigationFrameStatus::guidance;
  f.arc_visible = true;
  f.arc_permyriad = 2500;
  f.layout = layout;
  f.minimap_opacity = layout == NavigationLayout::minimap ? 10000 : 0;
  f.route = 9; f.sequence = 4; f.maneuver = 3; f.sampled_ms = 80;
  const auto draw = [&](uint32_t meters) {
    const int half = static_cast<int>(meters) * 500;
    const uint32_t chain[] = {0, meters * 500, meters * 1000};
    const MapPointMm points[] = {{0, 0}, {0, half}, {-half, half}};
    MapObservation obs{9, 4, 3, {true, 0, 0, 80}, chain, points, 3, 2};
    f.cue = {TurnCue::left, meters};
    return render(f, 240, 16, &obs);
  };
  const auto base = draw(999);
  assert((std::count(base.begin(), base.end(), 0x7C39) > 0) ==
         (layout == NavigationLayout::minimap));
  for (auto m : {1u, 5u, 999u, 1000u, 1001u, 1050u, 12345u, 99949u, 99950u}) {
    const auto pixels = draw(m);
    int top = 240, bottom = 0;
    for (int i = 0; i < 240 * 240; ++i) {
      const int y = i / 240;
      if (y < 120 || y >= 170 || base[i] == accent || (base[i] != text && base[i] != 0x0822))
        assert(pixels[i] == base[i]);
      if (y >= 120 && pixels[i] == text) {
        top = std::min(top, y);
        bottom = std::max(bottom, y);
      }
    }
    assert(bottom - top + 1 == 33);
  }
  const auto km = draw(1000);
  assert(km != base && km == draw(1049) && km != draw(1050));
  f.status = NavigationFrameStatus::gps_missing;
  const auto lost = draw(1000);
  assert(lost == draw(5) && std::count(lost.begin(), lost.end(), text) == 0);
}

void check_map(unsigned size) {
  NavigationFrame f{};
  f.status = NavigationFrameStatus::guidance;
  f.cue = {TurnCue::left, 180};
  f.arc_visible = true;
  f.arc_permyriad = 2500;
  f.route = 9; f.sequence = 4; f.maneuver = 3; f.sampled_ms = 80;
  f.layout = NavigationLayout::minimap;
  const uint32_t chain[] = {0, 100000, 180000, 210000};
  const MapPointMm points[] = {{-10000, 0}, {-10000, 100000},
                               {-90000, 100000}, {-90000, 130000}};
  MapObservation obs{9, 4, 3, {true, 0, 0, 80}, chain, points, 4, 2};
  const auto base = render(f, size, 16, &obs);
  f.minimap_opacity = 10000;
  const auto full = render(f, size, 16, &obs);
  assert(full == render(f, size, 7, &obs) && full == render(f, size, 1, &obs));
  f.layout = NavigationLayout::arrow;
  f.minimap_opacity = 5000;  // Fade-out continues after the view was switched.
  const auto faded = render(f, size, 16, &obs);
  unsigned painted = 0;
  for (unsigned y = 0; y < size; ++y) {
    for (unsigned x = 0; x < size; ++x) {
      auto i = y * size + x;
      if (base[i] == full[i]) {
        assert(base[i] == faded[i]);
      } else {
        assert(y >= 184 * size / 256 && y <= 220 * size / 256);
        assert(x >= 76 * size / 256 && x <= 180 * size / 256);
        assert(base[i] == 0x0822 && faded[i] > base[i] && faded[i] < full[i]);
        ++painted;
      }
    }
  }
  constexpr uint16_t route_ink = 0x7C39, position_ink = 0xCEBF;
  assert(painted >= 60);
  if (size == 240) {
    // Midway along the straight approach, away from the position marker.
    const auto row = full.begin() + (202 * size / 256) * size;
    assert(std::count(row, row + size, route_ink) == 5);
  }
  assert(full[(216 * size / 256) * size + 139 * size / 256] == position_ink);
  assert(std::count(full.begin(), full.end(), position_ink) == (size < 192 ? 13 : 25));
  assert(std::count(full.begin(), full.end(), route_ink) > 40);
  f.minimap_opacity = 65535;  // Clamp corrupted visual opacity, no wrap.
  assert(full == render(f, size, 16, &obs));
  assert(base == render(f, size, 16));
  for (unsigned i = 0; i < 5; ++i) {
    auto stale = obs;
    if (i == 0) ++stale.sequence;
    if (i == 1) ++stale.route;
    if (i == 2) ++stale.maneuver;
    if (i == 3) ++stale.match.sampled_ms;
    if (i == 4) stale.match.confirmed = false;
    assert(base == render(f, size, 16, &stale));
  }
  for (auto status : {NavigationFrameStatus::gps_missing, NavigationFrameStatus::matching,
                      NavigationFrameStatus::idle}) {
    f.status = status;
    assert(render(f, size, 16, &obs) == render(f, size, 16));
  }
  f.status = NavigationFrameStatus::guidance;
  f.cue.meters = 0;
  assert(render(f, size, 16, &obs) == render(f, size, 16));

  // Worst-shape input at the existing route cap, with large signed bounds.
  // This stresses projection, line stepping and partial-band consistency.
  uint32_t max_chain[route_distance_max_vertices];
  MapPointMm max_points[route_distance_max_vertices];
  for (std::size_t n = 0; n < route_distance_max_vertices; ++n) {
    max_chain[n] = static_cast<uint32_t>(n) * 1000;
    max_points[n] = {n % 2 ? -100000000 : 100000000,
                     100000000 - static_cast<int32_t>(n) * 391000};
  }
  obs = {9, 4, 3, {true, 0, 0, 80}, max_chain, max_points,
         route_distance_max_vertices, route_distance_max_vertices - 1};
  f.cue.meters = route_distance_max_vertices - 1;
  assert(render(f, size, 16, &obs) != render(f, size, 16));
  assert(render(f, size, 16, &obs) == render(f, size, 1, &obs));
}

void check_states(unsigned size, NavigationLayout layout) {
  constexpr uint16_t status_ink = 0xB63A, arc_track = 0x29A7;
  using Status = NavigationFrameStatus;
  ManeuverTracker tracker;
  tracker.select(layout);
  NavigationPresentation ui;
  auto frame_at = [&](bool fix, uint32_t t) { return ui.draw(tracker, fix, t, 500, true); };
  auto state_raster = [&](const NavigationFrame& f, Status expected) {
    assert(f.status == expected);
    auto pixels = render(f, size, 16);
    assert(pixels == render(f, size, 7) && pixels == render(f, size, 1));
    return pixels;
  };
  auto count = [](const std::vector<uint16_t>& pixels, uint16_t color) {
    return std::count(pixels.begin(), pixels.end(), color);
  };
  const auto idle = state_raster(frame_at(false, 20), Status::idle);
  assert(count(idle, status_ink) > 40);
  assert(tracker.begin_route(0));
  assert(tracker.update(0, 0, 1, {TurnCue::left, 180, 50}));
  assert(tracker.update(0, 1, 1, {TurnCue::left, 90, 60}));
  auto active = state_raster(frame_at(true, 60), Status::guidance);
  assert(count(active, text) && count(active, accent) && !count(active, status_ink));
  const auto no_gps = state_raster(frame_at(false, 70), Status::gps_missing);
  const auto matching = state_raster(frame_at(true, 71), Status::matching);
  assert(tracker.update(0, 2, 1, {TurnCue::left, 60, 70}));  // Arrived late with old fix.
  assert(matching == state_raster(frame_at(true, 72), Status::matching));
  assert(tracker.update(0, 3, 1, {TurnCue::right, 45, 80}));
  auto recovered = state_raster(frame_at(true, 80), Status::guidance);
  assert(recovered != active && count(recovered, text) && !count(recovered, status_ink));
  const auto unavailable = state_raster(frame_at(true, 580), Status::unavailable);
  assert(tracker.end_route(0));
  assert(state_raster(frame_at(true, 581), Status::idle) == idle);
  assert(no_gps != matching && no_gps != unavailable && matching != unavailable);
  const auto blank = render(NavigationFrame{}, size, 16);  // No valid cue.
  assert(idle != no_gps && idle != matching && idle != unavailable);
  for (const auto* p : {&idle, &no_gps, &matching, &unavailable}) {
    assert(count(*p, status_ink) > 40);
    assert(!count(*p, text) && !count(*p, accent) && !count(*p, arc_track));
    for (unsigned y = 0; y < size; ++y) {
      for (unsigned x = 0; x < size; ++x) {
        const auto i = y * size + x;
        if ((*p)[i] != blank[i]) {
          assert((*p)[i] == status_ink);
          assert(y >= 103 * size / 256 && y < (160 * size + 255) / 256);
        }
      }
    }
  }
}

void check(unsigned size) {
  NavigationFrame f{};
  f.status = NavigationFrameStatus::guidance;
  f.cue = {TurnCue::left, 180};
  f.arc_visible = true;
  f.arc_permyriad = 2500;
  auto sample = [size](const std::vector<uint16_t>& pixels, unsigned x, unsigned y) {
    return pixels[(y * size / 256) * size + x * size / 256];
  };
  const auto left = render(f, size, 16);
  assert(left == render(f, size, 7) && left == render(f, size, 1));
  assert(left.front() == 0 && sample(left, 151, 110) == text && sample(left, 105, 76) == text);
  assert(sample(left, 212, 44) == accent && sample(left, 44, 44) != accent);
  const auto count = [](const std::vector<uint16_t>& p) { return std::count(p.begin(), p.end(), accent); };
  f.arc_permyriad = 0;
  assert(count(render(f, size, 16)) == 0);
  f.arc_permyriad = 5000;
  auto half = render(f, size, 16);
  assert(count(half) > count(left) && sample(half, 212, 212) == accent);
  assert(sample(half, 44, 212) != accent);
  f.arc_permyriad = 7500;
  auto three_quarters = render(f, size, 16);
  assert(count(three_quarters) > count(half) && sample(three_quarters, 44, 212) == accent);
  assert(sample(three_quarters, 44, 44) != accent);
  f.arc_permyriad = 10000;
  assert(count(render(f, size, 16)) > count(three_quarters));
  f.arc_permyriad = 2500;
  f.cue.turn = TurnCue::right;
  assert(sample(render(f, size, 16), 105, 110) == text);
  f.cue.turn = TurnCue::straight;
  assert(sample(render(f, size, 16), 128, 73) == text);
  f.cue.meters = 0;
  const auto now = render(f, size, 16);
  f.cue.meters = UINT32_MAX;
  const auto large = render(f, size, 16);
  assert(!std::equal(now.begin() + size * (size / 2), now.end(),
                     large.begin() + size * (size / 2)));
  f.status = NavigationFrameStatus::matching;
  const auto hidden = render(f, size, 16);
  assert(count(hidden) == 0 && std::find(hidden.begin(), hidden.end(), text) == hidden.end());

  NavigationBandRaster renderer;
  std::vector<uint16_t> out(size * 16 + 2, 0xDEAD);
  auto unchanged = [&] { return std::all_of(out.begin(), out.end(), [](uint16_t p) { return p == 0xDEAD; }); };
  assert(!renderer.render(f, size, 0, 0, out.data(), out.size()) && unchanged());
  assert(!renderer.render(f, size, size - 2, 3, out.data(), out.size()) && unchanged());
  assert(!renderer.render(f, size, 0, 17, out.data(), out.size()) && unchanged());
  assert(!renderer.render(f, size, 0, 16, out.data(), size * 16 - 1) && unchanged());
  assert(renderer.render(f, size, 1, 16, out.data() + 1, size * 16));
  assert(out.front() == 0xDEAD && out.back() == 0xDEAD);
}
}

int main() {
  check_distance(NavigationLayout::arrow);
  check_distance(NavigationLayout::minimap);
  check(128);
  check(240);
  check(256);
  for (auto size : {128u, 240u, 256u}) {
    check_map(size);
    check_states(size, NavigationLayout::arrow);
    check_states(size, NavigationLayout::minimap);
  }
}
