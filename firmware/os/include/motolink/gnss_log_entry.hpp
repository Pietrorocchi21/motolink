#pragma once

#include <cmath>
#include <limits>
#include "motolink/nmea.hpp"
#include "motolink/storage_format.hpp"

namespace motolink {

// Conversion only. Does not start recording or write a file. Skip incomplete
// or out-of-range fixes rather than inventing fields or clipping values.
inline bool make_gnss_log_entry(const Nmea& receiver, uint32_t now_ms, GnssEntry& out) {
  const auto fix = receiver.navigation(now_ms);
  GnssFixDetails details;
  double course = 0;
  if (!fix.valid || !receiver.fix_details(now_ms, details) ||
      !receiver.course_over_ground(now_ms, course)) return false;
  // The initial bridge only supports the established GNSS and DGPS
  // quality codes. RTK details stay available internally without mapping.
  if (details.quality != 1 && details.quality != 2) return false;

  const double speed = std::round(fix.speed_kmh * 10);
  const double altitude = std::round(details.altitude_msl_m);
  const double hdop = std::round(details.hdop * 10);
  const double lo = std::numeric_limits<int16_t>::min();
  const double hi = std::numeric_limits<int16_t>::max();
  // Positive comparisons also exclude NaN and infinity.
  if (!(speed >= 0 && speed <= hi && altitude >= lo && altitude <= hi &&
        hdop >= 1 && hdop <= std::numeric_limits<uint8_t>::max())) return false;

  // Nmea validates latitude, longitude and course before exposing them.
  GnssEntry entry{};
  entry.timestamp_ms = fix.updated_ms;
  entry.latitude_e7 = static_cast<int32_t>(std::round(fix.latitude * 1e7));
  entry.longitude_e7 = static_cast<int32_t>(std::round(fix.longitude * 1e7));
  entry.speed_kmh_x10 = static_cast<int16_t>(speed);
  entry.heading_x10 = static_cast<int16_t>(static_cast<unsigned>(std::round(course * 10)) % 3600u);
  entry.altitude_m = static_cast<int16_t>(altitude);
  entry.fix_quality = details.quality;
  entry.satellites = details.satellites;
  entry.hdop_x10 = static_cast<uint8_t>(hdop);
  out = entry;
  return true;
}

}  // namespace motolink
