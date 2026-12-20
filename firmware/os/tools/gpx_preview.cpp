// PC only. The temporary include binds demo_primary() to a single host session.
#include "motolink/gnss_demo_route.hpp"
#include "motolink/navigation_band_raster.hpp"
#include <array>

namespace {
using namespace motolink;
std::array<MapPointMm, 512> points;
std::array<uint32_t, 512> chain;
std::array<TurnCue, 512> turns;
GnssDemoRoute demo;
Nmea receiver;
uint32_t tick;
}

// Python validates the entire GPX first. No asynchronous consumers on this host.
extern "C" bool activate(unsigned count, const int32_t* xy, const uint32_t* distances,
                         const char* directions, double lat, double lon, double scale) {
  if (count < 3 || count > points.size()) return false;
  for (unsigned i = 0; i < count; ++i) {
    points[i] = {xy[2*i], xy[2*i+1]};
    chain[i] = distances[i];
    turns[i] = directions[i] == 'L' ? TurnCue::left :
               directions[i] == 'R' ? TurnCue::right :
               directions[i] == 'S' ? TurnCue::straight : TurnCue::none;
  }
  host_route = {points.data(), chain.data(), turns.data(), count, lat, lon, scale};
  demo = GnssDemoRoute{};
  receiver = Nmea{};
  tick = 0;
  return true;
}

extern "C" const char* render_fix(const char* sentence, uint16_t* pixels, uint32_t* meters) {
  if (!host_route.count) return nullptr;
  tick += 100;  // Synthetic replay clock only.
  for (auto p = sentence; *p; ++p) receiver.feed(*p, tick);
  const auto fix = receiver.navigation(tick);
  if (!fix.valid || fix.updated_ms != tick) return nullptr;
  const auto frame = demo.update(receiver, tick);
  if (frame.status != NavigationFrameStatus::guidance) return nullptr;
  NavigationBandRaster raster;
  for (unsigned row = 0; row < 240; row += 16)
    if (!raster.render(frame, 240, row, 16, pixels + row*240, 16*240,
                       &demo.geometry())) return nullptr;
  *meters = frame.cue.meters;
  return frame.cue.turn == TurnCue::left ? "left" :
         frame.cue.turn == TurnCue::right ? "right" : "straight";
}
