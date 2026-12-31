#include "motolink/bench_route_session.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using namespace motolink;

static void fix(Nmea& receiver, unsigned second, uint32_t now,
                const char* position = "4500.015,N,01000.000,E") {
  std::string body = "GNRMC,12000" + std::to_string(second) +
                     ",A," + position + ",1,0,230324";
  unsigned checksum = 0;
  for (char ch : body) checksum ^= ch;
  char line[100];
  std::snprintf(line, sizeof(line), "$%s*%02X\r\n", body.c_str(), checksum);
  for (const char* p = line; *p; ++p) receiver.feed(*p, now);
}

int main() {
  std::ifstream source("tests/demo_track.gpx");
  const std::string xml((std::istreambuf_iterator<char>(source)), {});
  uint16_t scratch[240 * 16];
  BenchRouteSession session(240, scratch, 240 * 16);
  session.toggle_layout();
  auto stage = [&](TurnCue turn) {
    session.begin();
    assert(session.feed(xml.data(), xml.size()));
    assert(session.turn(3, turn) && session.finish());
  };
  auto drain = [&]() {
    std::vector<uint16_t> pixels;
    for (unsigned row = 0; row < 240; row += 16) {
      auto band = session.acquire();
      assert(band.ticket && band.row == row);
      pixels.insert(pixels.end(), band.pixels, band.pixels + band.words);
      assert(session.complete(band.ticket, true));
    }
    return pixels;
  };
  Nmea receiver;
  std::ifstream west("tests/demo_left.gpx");
  const std::string demo((std::istreambuf_iterator<char>(west)), {});
  BenchGpx parsed;
  parsed.begin();
  assert(parsed.feed(demo.data(), demo.size()) && parsed.turn(3, TurnCue::left) && parsed.finish());
  const auto route = parsed.view();
  assert(route.count == 5);
  const auto* v = route.points;
  assert(v[1].north < v[2].north && v[1].east == v[2].east);
  assert(v[2].east > v[3].east && v[3].east > v[4].east);
  assert(v[2].north == v[3].north && v[3].north == v[4].north);
  session.begin();
  assert(session.feed(demo.data(), demo.size()) && session.turn(3, TurnCue::left) && session.finish());
  assert(session.publish(10));
  fix(receiver, 1, 20);
  auto left = session.snapshot(receiver, 20);
  assert(left.cue.turn == TurnCue::left && left.cue.meters == 84);
  assert(left.sampled_ms == 20 && left.layout == NavigationLayout::minimap && left.minimap_opacity == 10000);
  const auto original = drain();
  // Left arrow stem and the highlighted approach to the turn.
  assert(original[100 * 240 + 141] == 0xF79F && original[100 * 240 + 99] != 0xF79F);
  assert(std::find(original.begin() + 172 * 240, original.end(), 0x7C39) != original.end());
  session.begin();
  assert(session.feed(xml.data(), xml.size()-10) && !session.finish());
  assert(!session.publish(21));
  session.snapshot(receiver, 21);
  assert(drain() == original);

  session.snapshot(receiver, 22);
  auto held = session.acquire();
  while (held.row < 176) {
    assert(session.complete(held.ticket, true));
    held = session.acquire();
  }
  const std::vector<uint16_t> borrowed(held.pixels, held.pixels + held.words);
  stage(TurnCue::right);
  assert(!session.publish(30) && !session.complete(held.ticket + 1, true));
  assert(!session.publish(31) && !session.acquire().ticket);
  assert(std::equal(borrowed.begin(), borrowed.end(), held.pixels));
  assert(session.complete(held.ticket, true));
  assert(session.snapshot(receiver, 32).cue.turn == TurnCue::left);
  assert(session.publish(40) && !session.acquire().ticket);
  // Reuse the retired slot before drawing. Cached and same-tick fixes are stale.
  auto replacement = xml;
  replacement.replace(replacement.find("45.0010"), 7, "45.0009");
  session.begin();
  assert(session.feed(replacement.data(), replacement.size()));
  assert(session.turn(3, TurnCue::straight) && session.finish());
  assert(session.snapshot(receiver, 40).cue.turn == TurnCue::none);
  const auto waiting = drain();
  fix(receiver, 2, 40);
  assert(session.snapshot(receiver, 41).cue.turn == TurnCue::none && drain() == waiting);
  fix(receiver, 3, 50);
  const auto right = session.snapshot(receiver, 50);
  assert(right.cue.turn == TurnCue::right && right.cue.meters == 84 && right.route != left.route);
  auto pixels = drain();
  assert(pixels != original && pixels != waiting);
  // Compare the whole redraw against an independent session without a pending band.
  uint16_t reference_band[240 * 16];
  BenchRouteSession reference(240, reference_band, 240 * 16);
  reference.toggle_layout();
  reference.begin();
  assert(reference.feed(xml.data(), xml.size()) && reference.turn(3, TurnCue::right));
  assert(reference.finish() && reference.publish(40));
  reference.snapshot(receiver, 50);
  for (unsigned row = 0; row < 240; row += 16) {
    auto band = reference.acquire();
    assert(band.row == row && band.ticket);
    assert(std::equal(band.pixels, band.pixels + band.words, pixels.begin() + row * 240));
    assert(reference.complete(band.ticket, true));
  }
  assert(session.publish(60));
  assert(session.snapshot(receiver, 60).cue.turn == TurnCue::none);
  fix(receiver, 4, 70);
  assert(session.snapshot(receiver, 70).cue.turn == TurnCue::straight);
  // North, east, north. Supply explicit turns in reverse order to verify
  // that the session follows vertex order, independent of the input order.
  auto bends = xml;
  const std::string last = "45.0010\" lon=\"10.0010";
  bends.replace(bends.find(last), last.size(), "45.0015\" lon=\"10.0005");
  auto propose = [&] {
    session.begin();
    assert(session.feed(bends.data(), bends.size()));
    assert(session.turn(4, TurnCue::left));
  };
  propose();
  assert(session.turn(3, TurnCue::right) && session.finish() && session.publish(80));
  assert(session.snapshot(receiver, 80).cue.turn == TurnCue::none);
  fix(receiver, 5, 90);
  const auto first = session.snapshot(receiver, 90);
  assert(first.cue.turn == TurnCue::right && first.cue.meters == 84);
  const auto before = drain();
  for (unsigned index : {0u, 1u, 4u, 5u, 6u}) {
    propose();
    assert(!session.turn(index, TurnCue::right));
    assert(!session.finish() && !session.publish(91));
    assert(session.snapshot(receiver, 91).route == first.route);
    assert(drain() == before);
  }
  fix(receiver, 6, 100, "4500.060,N,01000.015,E");
  const auto second = session.snapshot(receiver, 100);
  assert(second.route == first.route && second.maneuver != first.maneuver);
  assert(second.cue.turn == TurnCue::left && second.cue.meters == 20);
  const auto after = drain();
  // Compare the arrow region with known single-maneuver images from above.
  const auto arrow = [](const std::vector<uint16_t>& image, const std::vector<uint16_t>& ref) {
    for (int y = 58; y < 112; ++y)
      for (int x = 76; x < 164; ++x) assert(image[y*240+x] == ref[y*240+x]);
  };
  arrow(before, pixels);
  arrow(after, original);
  std::puts("PASS: two explicit turns, rejected replacements and RGB565 arrow sequence");
  std::printf("PASS: delayed map band and explicit replacement, %zu bytes on host\n", sizeof(session));
}
