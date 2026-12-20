#include "motolink/bench_route_session.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using namespace motolink;

static void fix(Nmea& receiver, unsigned second, uint32_t now) {
  std::string body = "GNRMC,12000" + std::to_string(second) +
                     ",A,4500.015,N,01000.000,E,1,0,230324";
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
  stage(TurnCue::left);
  assert(session.publish(10));
  fix(receiver, 1, 20);
  auto left = session.snapshot(receiver, 20);
  assert(left.cue.turn == TurnCue::left && left.cue.meters == 84);
  const auto original = drain();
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
  std::printf("PASS: delayed map band and explicit replacement, %zu bytes on host\n", sizeof(session));
}
