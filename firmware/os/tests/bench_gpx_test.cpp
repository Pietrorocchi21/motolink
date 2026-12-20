#include "motolink/bench_gpx.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

using namespace motolink;

int main() {
  std::ifstream source("tests/demo_track.gpx");
  std::string xml((std::istreambuf_iterator<char>(source)), {});
  assert(!xml.empty());
  BenchGpx candidate;
  auto parse = [&](const std::string& input) {
    candidate.begin();
    for (char c : input)
      if (!candidate.feed(&c, 1)) return false;
    return candidate.turn(3, TurnCue::left) && candidate.finish();
  };
  assert(parse(xml));
  const auto route = candidate.view();
  assert(route.count == 5 && route.turns[2] == TurnCue::left);
  assert(route.chain[2] == 111320 && route.points[3].east == 39358);
  for (const auto& bad : {xml.substr(0, xml.size()-3), xml + "<trk/>",
                          std::string("<!DOCTYPE gpx>") + xml, std::string(65537, ' ') + xml,
                          std::string("<") + std::string(159, 'x') + ">" + xml}) {
    assert(!parse(bad) && !candidate.view().count);
  }
  auto broken = xml;
  broken.replace(broken.find("45.0005"), 7, "45.0000");
  assert(!parse(broken));
  broken = xml;
  broken.insert(broken.find("</trk>"), "<trkseg/>");
  assert(!parse(broken));
  std::string track = "<gpx><trk><trkseg>";
  for (int i = 0; i < 513; ++i) {
    char point[80];
    std::snprintf(point, sizeof(point), "<trkpt lat=\"0.%05d\" lon=\"0\"/>", i);
    track += point;
    if (i >= 511) assert(parse(track + "</trkseg></trk></gpx>") == (i == 511));
  }
  candidate.begin();
  assert(candidate.feed(xml.data(), xml.size()));
  assert(!candidate.finish());
  candidate.begin();
  assert(candidate.feed(xml.data(), xml.size()));
  assert(candidate.turn(3, TurnCue::left) && !candidate.turn(3, TurnCue::right));
  assert(!candidate.finish());
  std::printf("PASS: bounded GPX, %zu bytes per slot on host\n", sizeof(candidate));
}
