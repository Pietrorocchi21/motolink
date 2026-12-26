// Host only. Feed the same normalized bytes and explicit point numbers to
// the firmware session and its parser, whose view exposes the stored indices.
#include "motolink/bench_route_session.hpp"
#include <iostream>
#include <string>

int main(int argc, char** argv) {
  using namespace motolink;
  if (argc != 2) return 1;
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
}
