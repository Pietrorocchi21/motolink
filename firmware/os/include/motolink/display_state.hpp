#pragma once

#include <cmath>
#include <cstdio>
#include "motolink/ble.hpp"
#include "motolink/core.hpp"
#include "motolink/nmea.hpp"

namespace motolink {

// View model only: no panel, navigation instructions, or rider controls.
enum class DisplayScreen { boot, fault, dashboard };
enum class DisplayLink { off, waiting, connected, unavailable };
enum class DisplayGps { disabled, unavailable, waiting, no_fix, stale, current };

inline DisplayGps display_gps_state(bool enabled, bool started, NavigationFix fix) {
  if (!enabled) return DisplayGps::disabled;
  if (!started) return DisplayGps::unavailable;
  switch (fix) {
    case NavigationFix::no_data: return DisplayGps::waiting;
    case NavigationFix::no_fix: return DisplayGps::no_fix;
    case NavigationFix::stale: return DisplayGps::stale;
    case NavigationFix::current: return DisplayGps::current;
  }
  return DisplayGps::unavailable;
}
struct DisplayState {
  DisplayScreen screen;
  DisplayLink link;
  DisplayGps gps;
  unsigned fault;
  bool has_speed;
  double speed_kmh;
};

inline DisplayState make_display_state(const Status& status, BleState ble,
                                       DisplayGps gps, const Navigation& nav) {
  const auto screen = status.state == State::fault ? DisplayScreen::fault :
                      status.state == State::ready ? DisplayScreen::dashboard : DisplayScreen::boot;
  const auto link = ble == BleState::connected ? DisplayLink::connected :
                    ble == BleState::failed ? DisplayLink::unavailable :
                    ble == BleState::off ? DisplayLink::off : DisplayLink::waiting;
  const bool show_speed = screen == DisplayScreen::dashboard &&
                          gps == DisplayGps::current && nav.valid && std::isfinite(nav.speed_kmh) && nav.speed_kmh >= 0;
  return {screen, link, gps, screen == DisplayScreen::fault ? static_cast<unsigned>(status.fault_code) : 0u,
          show_speed, show_speed && nav.speed_kmh > 0 ? nav.speed_kmh : 0.0};
}

inline void write_display_state(std::FILE* out, const DisplayState& view) {
  const char* screen = view.screen == DisplayScreen::fault ? "fault" :
                       view.screen == DisplayScreen::dashboard ? "dashboard" : "boot";
  const char* link = view.link == DisplayLink::connected ? "connected" :
                     view.link == DisplayLink::waiting ? "waiting" :
                     view.link == DisplayLink::unavailable ? "unavailable" : "off";
  std::fprintf(out, "{\"screen\":\"%s\",\"link\":\"%s\",\"fault\":%u,\"speed_kmh\":",
               screen, link, view.fault);
  if (view.has_speed) std::fprintf(out, "%.2f", view.speed_kmh);
  else std::fputs("null", out);
  std::fputs("}\n", out);
}
}  // namespace motolink
