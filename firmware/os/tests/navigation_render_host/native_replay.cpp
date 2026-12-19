#include "motolink/local_route_projection.hpp"
#include "motolink/local_route_observation.hpp"
#include "motolink/navigation_band_commit.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <fstream>
#include <string>

using namespace motolink;

int main(int argc, char** argv) {
  if (argc != 2) return 2;
  const std::string destination = argv[1];
  constexpr unsigned size = 240, band = NavigationBandRaster::max_rows;
  std::array<uint16_t, size * band> scratch{};
  std::array<uint16_t, size * size> panel{};
  NavigationBandCommit commit(size, scratch.data(), scratch.size());
  ManeuverTracker tracker;
  NavigationPresentation ui;
  constexpr MapPointMm vertices[] = {{0, 0}, {100000, 0}, {100000, 10000}, {20000, 10000}, {20000, 30000}};
  constexpr uint32_t chain[] = {0, 100000, 110000, 190000, 210000};
  assert(tracker.begin_route(1));
  MapObservation obs{1, 0, 1, {}, chain, vertices, 5, 4};
  auto observe = [&](MapPointMm pos, uint32_t t, bool succeeds) {
    ++obs.sequence;
    obs.match = project_local_route(vertices, chain, 5, pos, t, 8000, 3000).position;
    const auto observed = apply_local_route_observation(tracker, 1, obs.sequence, 1,
        chain, 5, obs.match, 4, TurnCue::left);
    assert(observed == (succeeds ? RouteObservationResult::updated : RouteObservationResult::suppressed));
  };
  auto draw = [&](uint32_t t) { return ui.draw(tracker, true, t, 2000, false); };
  auto show = [&](const char* name, NavigationFrame frame) {
    unsigned written = 0, writes = 0;
    const auto result = commit.present(frame, &obs, [&](unsigned row, unsigned rows,
        const uint16_t* pixels, std::size_t words) {
      assert(row == written && rows <= band && words == rows * size);
      std::copy_n(pixels, words, panel.data() + row * size);
      written += rows;
      ++writes;
      return true;
    });
    assert(result == DisplayCommitResult::committed && commit.confirmed());
    assert(written == size && writes == 15);
    std::ofstream out(destination + "/" + name + ".rgb565le", std::ios::binary);
    for (auto v : panel) {
      const unsigned char pair[] = {static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8)};
      out.write(reinterpret_cast<const char*>(pair), sizeof(pair));
    }
    out.close();
    assert(out.good());
  };

  observe({10000, 0}, 10, true);
  assert(draw(10).cue.meters == 200);
  observe({50000, 10000}, 300, true);
  auto approaching = draw(300);
  assert(approaching.cue.meters == 50 && approaching.arc_permyriad == 0);
  assert(draw(420).arc_permyriad > 0);
  auto arrow = draw(540);
  assert(arrow.arc_permyriad == 7500 && !arrow.minimap_opacity);
  show("01-freccia", arrow);
  tracker.select(NavigationLayout::minimap);
  assert(!draw(540).minimap_opacity);
  auto mid = draw(670);
  assert(mid.minimap_opacity == 7500 && mid.arc_permyriad == arrow.arc_permyriad);
  show("02-transizione", mid);
  auto map = draw(800);
  assert(map.minimap_opacity == 10000 && map.cue.meters == arrow.cue.meters);
  show("03-minimappa", map);
  observe({50000, 5000}, 810, false);
  auto ambiguous = draw(810);
  assert(ambiguous.status == NavigationFrameStatus::matching && !ambiguous.arc_visible);
  show("04-posizione-ambigua", ambiguous);
  observe({30000, 10000}, 820, true);
  assert(draw(820).cue.meters == 30);
  auto resume = draw(1080);
  assert(resume.minimap_opacity == 10000 && resume.arc_permyriad == 8500);
  show("05-ripresa", resume);
}
