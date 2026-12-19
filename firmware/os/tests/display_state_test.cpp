#include "motolink/display_state.hpp"
#include <cassert>
#include <cstring>
#include <limits>
#include <string>

using namespace motolink;
static void feed(Nmea& nmea, const char* body, uint32_t now) {
  unsigned checksum = 0;
  for (const char* p = body; *p; ++p) checksum ^= static_cast<unsigned char>(*p);
  char tail[8];
  std::snprintf(tail, sizeof(tail), "*%02X\r\n", checksum);
  for (char c : "$" + std::string(body) + tail) nmea.feed(c, now);
}

int main(int argc, char** argv) {
  const Status boot{State::booting, 0, 0}, ready{State::ready, 0, 125}, fault{State::fault, 102, 126};
  Nmea nmea;
  const auto empty = nmea.navigation(50);
  const auto gps = [&](uint32_t now) { return display_gps_state(true, true, nmea.fix_state(now)); };
  assert(display_gps_state(false, false, NavigationFix::current) == DisplayGps::disabled);
  assert(display_gps_state(true, false, NavigationFix::current) == DisplayGps::unavailable);
  const auto wait = make_display_state(ready, BleState::advertising, gps(50), empty);
  assert(wait.screen == DisplayScreen::dashboard && wait.link == DisplayLink::waiting && wait.gps == DisplayGps::waiting && !wait.has_speed);
  feed(nmea, "GPRMC,101530.00,A,4345.00,N,01112.00,E,26.50,000.0,121226,,,A", 100);
  const auto nav = nmea.navigation(125);
  assert(nav.valid);
  const auto live = make_display_state(ready, BleState::connected, gps(125), nav);
  assert(live.has_speed && live.speed_kmh > 49 && live.speed_kmh < 50);
  const auto start = make_display_state(boot, BleState::starting, gps(125), nav);
  assert(start.screen == DisplayScreen::boot && start.link == DisplayLink::waiting && !start.has_speed);
  const auto failed = make_display_state(fault, BleState::failed, gps(125), nav);
  assert(failed.screen == DisplayScreen::fault && failed.link == DisplayLink::unavailable && !failed.has_speed && failed.fault == 102);
  const auto stale = make_display_state(ready, BleState::off, gps(3101), nmea.navigation(3101));
  assert(stale.gps == DisplayGps::stale && !stale.has_speed);
  assert(!make_display_state(ready, BleState::off, DisplayGps::disabled, nav).has_speed);
  assert(!make_display_state(ready, BleState::off, DisplayGps::unavailable, nav).has_speed);
  feed(nmea, "GNRMC,,V,,,,,,,,,,N", 3200);
  assert(gps(3200) == DisplayGps::no_fix);
  assert(!make_display_state(ready, BleState::off, gps(3200), nmea.navigation(3200)).has_speed);
  auto invalid = nav;
  for (double speed : {-1.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()}) {
    invalid.speed_kmh = speed;
    assert(!make_display_state(ready, BleState::off, DisplayGps::current, invalid).has_speed);
  }
  invalid.speed_kmh = 0;
  const auto stopped = make_display_state(ready, BleState::off, DisplayGps::current, invalid);
  assert(stopped.has_speed && stopped.speed_kmh == 0 && stopped.link == DisplayLink::off);
  if (argc == 2 && std::strcmp(argv[1], "--fixtures") == 0) {
    // Independent simulated states for a renderer: not one hardware profile.
    for (const auto& view : {start, wait, make_display_state(ready, BleState::off, DisplayGps::current, nav), failed}) {
      write_display_state(stdout, view);
    }
  }
}
