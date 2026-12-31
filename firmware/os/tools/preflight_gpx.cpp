// Host only. Feed the same normalized bytes and explicit point numbers to
// the firmware session and its parser, whose view exposes the stored indices.
#include "motolink/bench_route_session.hpp"
#include <iostream>
#include <fstream>
#include <string>

static const char* status_name(motolink::NavigationFrameStatus status) {
  using Status = motolink::NavigationFrameStatus;
  switch (status) {
    case Status::guidance: return "guidance";
    case Status::gps_missing: return "gps_missing";
    case Status::matching: return "matching";
    case Status::unavailable: return "unavailable";
    case Status::idle: return "idle";
    case Status::off_route: return "off_route";
    case Status::final_leg: return "final_leg";
    case Status::arrived: return "arrived";
  }
  return "unknown";
}

int main(int argc, char** argv) {
  using namespace motolink;
  if (argc != 2 && argc < 4) return 1;
  const std::string codes(argv[1]);
  uint16_t band[240 * 16];
  BenchRouteSession session(240, band, 240 * 16);
  BenchGpx parser;
  session.begin();
  parser.begin();
  char chunk[512];
  while (std::cin.read(chunk, sizeof chunk) || std::cin.gcount()) {
    if (!session.feed(chunk, std::cin.gcount()) || !parser.feed(chunk, std::cin.gcount()))
      return 1;
  }
  if (!std::cin.eof() || std::cin.bad()) return 1;
  for (size_t i = 0; i < codes.size(); ++i) {
    if (codes[i] == 'N') continue;
    const auto cue = codes[i] == 'L' ? TurnCue::left : codes[i] == 'R' ? TurnCue::right :
                     codes[i] == 'S' ? TurnCue::straight : TurnCue::none;
    if (!session.turn(i + 1, cue) || !parser.turn(i + 1, cue)) return 1;
  }
  if (!parser.finish() || !session.finish() || !session.publish(0)) return 1;
  const auto route = parser.view();
  if (route.count != codes.size()) return 1;
  for (size_t i = 0; i < route.count; ++i) {
    const auto cue = route.turns[i];
    const char stored = cue == TurnCue::left ? 'L' : cue == TurnCue::right ? 'R' :
                        cue == TurnCue::straight ? 'S' : 'N';
    if (stored != codes[i]) return 1;
    std::cout << route.chain[i] << '\n';
  }
  if (argc == 2) return 0;
  std::ofstream pixels(argv[2], std::ios::binary);
  const bool map = std::string(argv[3]) == "--minimap";
  if (map) session.toggle_layout();
  const int first = map ? 4 : 3;
  if (first >= argc) return 2;
  Nmea rx;
  for (int i = first; i < argc; ++i) {
    const unsigned now = (i - first + 1) * 500;
    for (char ch : std::string(argv[i]) + "\r\n") rx.feed(ch, now);
    const auto fix = rx.navigation(now);
    // Each sentence gets a distinct nonzero tick. A previous V cannot excuse a bad line.
    if (!(fix.valid && fix.updated_ms == now) && rx.latest_explicit_void().observed_ms != now)
      return 2;
    const auto frame = session.snapshot(rx, now);
    const auto turn = frame.cue.turn;
    const char* name = turn == TurnCue::left ? "left" : turn == TurnCue::right ? "right" :
                       turn == TurnCue::straight ? "straight" : "none";
    std::cout << frame.maneuver << ' ' << name << ' ' << frame.cue.meters << ' '
              << status_name(frame.status) << '\n';
    for (unsigned y = 0; y < 240;) {
      const auto b = session.acquire();
      if (!b.ticket || b.row != y || !b.rows || b.words != b.rows * 240) return 3;
      for (size_t j = 0; j < b.words; ++j) {
        pixels.put(b.pixels[j] & 255);
        pixels.put(b.pixels[j] >> 8);
      }
      if (!session.complete(b.ticket, true)) return 3;
      y += b.rows;
    }
  }
  pixels.close();
  return pixels ? 0 : 3;
}
