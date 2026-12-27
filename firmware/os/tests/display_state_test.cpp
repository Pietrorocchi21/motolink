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

// One simulated RMC stream. Only publish a measurement on a new fix.
// A rejected frame (including bad checksum) need not clear the parser's cache.
static void speed_preview(bool print) {
  Nmea receiver;
  const auto step = [&](uint32_t now, const char* body, const char* expected, double kmh = -1) {
    receiver.expire_measurements(now);
    const auto previous = receiver.navigation(now);
    const auto rejected = receiver.rejected();
    const auto lost = receiver.latest_explicit_void().sequence;
    if (body) feed(receiver, body, now);
    const auto nav = receiver.navigation(now);
    const auto gps = display_gps_state(true, true, receiver.fix_state(now));
    const auto view = make_display_state({State::ready, 0, now}, BleState::off, gps, nav);
    const char* event;
    if (receiver.rejected() != rejected) event = "rejected";
    else if (receiver.latest_explicit_void().sequence != lost) event = "fix_lost";
    else if (gps == DisplayGps::stale) event = "expired";
    else if (!view.has_speed) event = "unavailable";
    else if (previous.valid && nav.updated_ms == previous.updated_ms) event = "unchanged";
    else event = "measurement";
    const bool publish = std::strcmp(event, "measurement") == 0;
    assert(std::strcmp(event, expected) == 0 && publish == (kmh >= 0));
    if (publish) assert(std::fabs(view.speed_kmh - kmh) < 1e-6);
    if (print) {
      std::printf("%u %s ", static_cast<unsigned>(now), event);
      if (publish) std::printf("%.2f km/h\n", view.speed_kmh);
      else std::puts("--");
    }
  };
  step(0, nullptr, "unavailable");
  step(100, "GPRMC,120000,A,0000.00,N,00000.00,E,10,,010126", "measurement", 18.52);
  step(200, "GNRMC,120000,A,0000.00,N,00000.00,E,20,,010126", "unchanged");
  step(300, "GPRMC,120001,A,0000.00,N,00000.00,E,,,010126", "rejected");
  step(400, "GPRMC,120002,A,0000.00,N,00000.00,E,0,,010126", "measurement", 0);
  step(500, "GPRMC,120003,A,0000.00,N,00000.00,E,-1,,010126", "rejected");
  step(600, "GPRMC,120004,A,0000.00,N,00000.00,E,5,,010126", "measurement", 9.26);
  step(700, "GPRMC,120005,V,,,,,,,010126", "fix_lost");
  step(800, "GPRMC,120006,A,0000.00,N,00000.00,E,15,,010126", "measurement", 27.78);
  step(3800, nullptr, "unchanged");
  step(3801, nullptr, "expired");
  if (!print) {
    step(3810, "GPGGA,120010,0001.00,N,00000.00,E,1,08,0.9,100,M", "expired");
    step(3820, "GPRMC,120006,A,0000.00,N,00000.00,E,15,,010126", "expired");
  }
  step(3900, "GPRMC,120010,A,0000.00,N,00000.00,E,25,,010126", "measurement", 46.30);
  GnssFixDetails details;
  assert(!receiver.fix_details(3900, details));  // Same UTC, conflicting latitude.
}

int main(int argc, char** argv) {
  speed_preview(argc == 2 && std::strcmp(argv[1], "--speed") == 0);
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
