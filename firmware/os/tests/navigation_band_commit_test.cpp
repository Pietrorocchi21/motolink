#include "motolink/navigation_band_commit.hpp"

#include "motolink/navigation_band_lease.hpp"
#include <algorithm>
#include <cassert>
#include <vector>

using namespace motolink;
using Result = DisplayCommitResult;

void exercise(unsigned size) {
  constexpr unsigned band = NavigationBandRaster::max_rows;
  const unsigned transfers = (size + band - 1) / band;
  std::vector<uint16_t> scratch(band * size + 2, 0xDEAD);
  NavigationBandCommit output(size, scratch.data() + 1, band * size);
  unsigned next = 0;
  bool stall = true;
  auto sink = [&](unsigned row, unsigned rows, const uint16_t*, std::size_t) {
    assert(row == next);
    if (stall && row == band) { stall = false; return false; }
    next += rows;
    return true;
  };
  assert(output.try_present(1, {}, nullptr, transfers, sink) == Result::busy);
  assert(!output.confirmed() && next == band);
  assert(output.try_present(1, {}, nullptr, transfers, sink) == Result::committed);
  assert(output.confirmed() && next == size);
  output.invalidate();
  NavigationBandCommit too_small(size, scratch.data() + 1, band * size - 1);
  NavigationFrame guiding{};
  guiding.status = NavigationFrameStatus::guidance;
  guiding.cue = {TurnCue::left, 180};
  guiding.arc_visible = true;
  guiding.arc_permyriad = 7500;
  guiding.minimap_opacity = 10000;
  guiding.layout = NavigationLayout::minimap;
  guiding.route = 9; guiding.sequence = 4; guiding.maneuver = 3; guiding.sampled_ms = 80;
  const uint32_t chain[] = {0, 100000, 180000};
  const MapPointMm points[] = {{-10000, 0}, {-10000, 100000}, {-90000, 100000}};
  MapObservation map{9, 4, 3, {true, 0, 0, 80}, chain, points, 3, 2};
  auto waiting = guiding;  // Even contradictory stale fields cannot draw guidance.
  waiting.status = NavigationFrameStatus::gps_missing;
  std::vector<uint16_t> panel(size * size, 0xFFFF);
  auto expected = [&](const NavigationFrame& f, const MapObservation* obs) {
    std::vector<uint16_t> pixels(size * size);
    for (unsigned row = 0; row < size; ++row)
      assert(NavigationBandRaster{}.render(f, size, row, 1, pixels.data() + row * size, size, obs));
    return pixels;
  };
  const auto arrow_and_map = expected(guiding, &map);
  const auto no_gps = expected(waiting, &map);
  assert(arrow_and_map != no_gps);
  unsigned calls = 0;
  const auto write_all = [&](unsigned row, unsigned rows, const uint16_t* pixels, std::size_t words) {
    assert(!output.confirmed() && row == calls++ * band && row + rows <= size);
    assert(rows == std::min(band, size - row) && words == rows * size);
    assert(pixels == scratch.data() + 1);
    std::copy_n(pixels, words, panel.data() + row * size);
    return true;
  };
  assert(too_small.present(waiting, &map, write_all) == Result::invalid && !calls);
  const auto redraw = [&](const NavigationFrame& f, const std::vector<uint16_t>& pixels) {
    calls = 0;
    assert(output.present(f, &map, write_all) == Result::committed);
    assert(output.confirmed() && calls == transfers && panel == pixels);
  };
  redraw(guiding, arrow_and_map);
  // A loss frame fails after partially changing each possible band in turn.
  // The next latest frame must start at zero even if it equals an old base.
  for (unsigned fail = 0; fail < transfers; ++fail) {
    calls = 0;
    assert(output.present(waiting, &map, [&](unsigned row, unsigned rows,
                                             const uint16_t* pixels, std::size_t words) {
      if (calls != fail) return write_all(row, rows, pixels, words);
      ++calls;
      std::copy_n(pixels, words / 2, panel.data() + row * size);
      return false;
    }) == Result::interrupted);
    assert(!output.confirmed() && calls == fail + 1);
    redraw(guiding, arrow_and_map);
  }
  // With the old route visible, a reset during the very last write matters.
  calls = 0;
  assert(output.present(waiting, &map, [&](unsigned row, unsigned rows,
                                           const uint16_t* pixels, std::size_t words) {
    assert(output.present(guiding, &map, write_all) == Result::busy);
    const auto ok = write_all(row, rows, pixels, words);
    if (calls == transfers) { std::fill(panel.begin(), panel.end(), 0xFFFF); output.invalidate(); }
    return ok;
  }) == Result::interrupted && !output.confirmed() && calls == transfers);
  redraw(waiting, no_gps);
  // Fake transport reads the borrowed pointer only at completion.
  NavigationBandLease lease(size, scratch.data() + 1, size * band);
  static_assert(sizeof(lease) <= 64, "keep only transfer metadata");
  auto deliver = [&](NavigationBandLease::Band held) {
    assert(held.ticket && held.pixels == scratch.data() + 1);
    assert(held.words == size * held.rows && held.row + held.rows <= size);
    std::copy_n(held.pixels, held.words, panel.data() + held.row * size);
    assert(lease.complete(held.ticket, true));
  };
  // Leave an arrow-bearing band in flight across two new generations.
  const unsigned stop = (size / 3 / band) * band;
  for (unsigned row = 0; row < stop; row += band)
    deliver(lease.acquire(0xfffffffeu, guiding, &map));
  auto held = lease.acquire(0xfffffffeu, guiding, &map);
  assert(held.row == stop && held.ticket);
  const auto frozen = scratch;
  auto opposite = guiding;
  opposite.cue.turn = TurnCue::right;
  assert(!lease.acquire(0xffffffffu, opposite, nullptr).ticket);
  assert(!lease.complete(held.ticket - 1, true));
  assert(!lease.acquire(0, waiting, nullptr).ticket);
  assert(scratch == frozen && lease.pending() && !lease.confirmed());
  deliver(held);
  assert(!lease.confirmed() && !lease.pending() && panel != no_gps);
  assert(!lease.acquire(0xffffffffu, opposite, nullptr).ticket);
  for (unsigned row = 0; row < size; row += band) {
    auto latest = lease.acquire(0, waiting, nullptr);
    assert(latest.row == row && latest.rows == std::min(band, size - row));
    assert(!lease.complete(held.ticket, true) && lease.pending() && !lease.confirmed());
    deliver(latest);
  }
  assert(lease.confirmed() && panel == no_gps);
  assert(!lease.acquire(0, waiting, nullptr).ticket);
  auto failed = lease.acquire(1, opposite, nullptr);
  assert(failed.ticket && lease.complete(failed.ticket, false) && !lease.confirmed());
  for (unsigned row = 0; row < size; row += band) {
    auto retry = lease.acquire(1, opposite, nullptr);
    assert(retry.row == row);
    deliver(retry);
  }
  assert(lease.confirmed() && panel == expected(opposite, nullptr));
  assert(scratch.front() == 0xDEAD && scratch.back() == 0xDEAD);
}

int main() {
  exercise(128);
  exercise(240);
  exercise(250);  // Short final band.
  exercise(256);
}
