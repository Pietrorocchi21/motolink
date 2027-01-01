#include "motolink/nmea.hpp"
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {
// Local epoch consistency check, not position accuracy. Tolerate rounding
// of one measurement into RMC and GGA with different decimal precision.
constexpr double fix_coordinate_tolerance_deg = 0.00005;
// Local framing budget, not part of NMEA. A full bounded line at the
// minimum supported 9600 baud takes far less, leaving scheduling margin.
constexpr uint32_t frame_max_duration_ms = 1500;

int hex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}
bool number(const char* s, double& result) {
  if (!*s) return false;
  // Reject whitespace, signed, exponent and non-decimal NMEA fields.
  bool dot = false;
  bool digit = false;
  for (const char* p = s; *p; ++p) {
    if (*p == '.' && !dot) { dot = true; continue; }
    if (*p < '0' || *p > '9') return false;
    digit = true;
  }
  if (!digit) return false;
  char* end = nullptr;
  result = std::strtod(s, &end);
  return *end == '\0' && std::isfinite(result);
}
bool digit(char c) { return c >= '0' && c <= '9'; }
unsigned decimal_pair(const char* p) {
  return static_cast<unsigned>((p[0] - '0') * 10 + p[1] - '0');
}
bool parse_clock(const char* time, uint32_t& millis) {
  if (std::strlen(time) < 6) return false;
  for (int i = 0; i < 6; ++i) {
    if (!digit(time[i])) return false;
  }
  if (time[6] != '\0') {
    if (time[6] != '.' || time[7] == '\0') return false;
    for (const char* p = time + 7; *p; ++p) {
      if (!digit(*p)) return false;
    }
  }
  const auto hour = decimal_pair(time);
  const auto minute = decimal_pair(time + 2);
  const auto second = decimal_pair(time + 4);
  if (hour >= 24 || minute >= 60 || second > 60 ||
      (second == 60 && (hour != 23 || minute != 59))) return false;

  unsigned fraction_ms = 0;
  if (time[6] == '.') {
    unsigned scale = 100;
    for (const char* p = time + 7; *p && scale; ++p, scale /= 10)
      fraction_ms += static_cast<unsigned>(*p - '0') * scale;
  }
  millis = ((hour * 60 + minute) * 60 + second) * 1000 + fraction_ms;
  return true;
}
bool parse_utc(const char* time, const char* date, uint32_t& day_key, uint32_t& millis) {
  if (!parse_clock(time, millis) || std::strlen(date) != 6) return false;
  for (int i = 0; i < 6; ++i) {
    if (!digit(date[i])) return false;
  }
  const auto day = decimal_pair(date);
  const auto month = decimal_pair(date + 2);
  const auto year = decimal_pair(date + 4);
  static constexpr unsigned days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (!day || !month || month > 12) return false;
  // RMC has no century field; accept Feb 29 for years ending in 00.
  const unsigned limit = days[month - 1] + (month == 2 && year % 4 == 0 ? 1u : 0u);
  if (day > limit) return false;
  day_key = year * 10000 + month * 100 + day;
  return true;
}
bool satellite_count(const char* field, std::uint8_t& out) {
  const size_t size = std::strlen(field);
  if (size == 0 || size > 2 || !digit(field[0]) || (size == 2 && !digit(field[1]))) return false;
  const auto count = size == 2 ? decimal_pair(field) : static_cast<unsigned>(field[0] - '0');
  if (count == 0) return false;
  out = static_cast<std::uint8_t>(count);
  return true;
}
bool coordinate(const char* s, const char* hemisphere, bool latitude,
                double& result) {
  const std::size_t digits = latitude ? 4 : 5;
  const char* dot = std::strchr(s, '.');
  if ((dot ? static_cast<std::size_t>(dot - s) : std::strlen(s)) != digits)
    return false;
  double raw;
  if (!number(s, raw) || std::strlen(hemisphere) != 1) return false;
  const double degrees = std::floor(raw / 100);
  const double minutes = raw - degrees * 100;
  const double limit = latitude ? 90 : 180;
  if (minutes >= 60 || degrees > limit || (degrees == limit && minutes != 0))
    return false;
  const char h = *hemisphere;
  if (latitude ? (h != 'N' && h != 'S') : (h != 'E' && h != 'W')) return false;
  result = degrees + minutes / 60;
  if (h == 'S' || h == 'W') result = -result;
  return true;
}
}

namespace motolink {
void Nmea::expire_partial(std::uint32_t now_ms) {
  if (collecting_ && now_ms - frame_started_ms_ > frame_max_duration_ms) discard_partial();
}

void Nmea::feed(char byte, std::uint32_t now_ms) {
  expire_partial(now_ms);
  if (byte == '$') {
    if (collecting_ && length_) ++rejected_;
    collecting_ = true;
    frame_started_ms_ = now_ms;
    cr_seen_ = false;
    length_ = 0;
    return;
  }
  if (!collecting_) return;
  if (byte == '\r' && !cr_seen_) {
    cr_seen_ = true;
    return;
  }
  if (byte == '\n') {
    line_[length_] = '\0';
    collecting_ = false;
    parse(now_ms);
    if (waiting_for_fresh_pair_ && current_rmc(now_ms) && matching_gga(now_ms)) {
      waiting_for_fresh_pair_ = false;
    }
    return;
  }
  if (cr_seen_ || byte < 32 || byte > 126 || length_ >= sizeof(line_) - 1) {
    collecting_ = false;
    ++rejected_;
    return;
  }
  line_[length_++] = byte;
}

void Nmea::discard_partial() {
  if (collecting_ && length_) ++rejected_;
  collecting_ = false;
  cr_seen_ = false;
  length_ = 0;
}

void Nmea::transport_discontinuity() {
  discard_partial();
  nav_expired_ = true;
  gga_valid_ = false;
  waiting_for_fresh_pair_ = true;
}

void Nmea::parse(std::uint32_t now_ms) {
  char* star = std::strchr(line_, '*');
  if (!star || std::strlen(star) != 3 || hex(star[1]) < 0 || hex(star[2]) < 0) {
    ++rejected_; return;
  }
  unsigned checksum = 0;
  for (char* p = line_; p != star; ++p) checksum ^= static_cast<unsigned char>(*p);
  if (checksum != static_cast<unsigned>(hex(star[1]) * 16 + hex(star[2]))) {
    ++rejected_; return;
  }
  *star = '\0';
  // Preserve mixed GP/GN pairs. Galileo and GLONASS single-system
  // sentences must each supply their own matching GGA.
  if (line_[0] != 'G' || !line_[1] || !std::strchr("PNAL", line_[1])) return;
  const char source = line_[1] == 'N' ? 'P' : line_[1];
  const bool rmc = std::strncmp(line_ + 2, "RMC", 3) == 0 &&
                   (line_[5] == ',' || line_[5] == '\0');
  const bool gga = std::strncmp(line_ + 2, "GGA", 3) == 0 &&
                   (line_[5] == ',' || line_[5] == '\0');
  if (rmc) rmc_seen_ = true;
  char* fields[20] = {line_};
  std::size_t count = 1;
  for (char* p = line_; *p; ++p) {
    if (*p == ',') {
      if (count == 20) {
        if (rmc) nav_.valid = false;
        if (gga) gga_valid_ = false;
        ++rejected_;
        return;
      }
      *p = '\0'; fields[count++] = p + 1;
    }
  }
  if (gga) {
    gga_source_ = source;
    parse_gga(fields, count);
    return;
  }
  if (!rmc) return;
  // An incomplete or invalid RMC must never preserve a previously valid fix.
  if (count < 10) { nav_.valid = false; ++rejected_; return; }
  if (std::strcmp(fields[2], "V") == 0) {
    // A void invalidates GGA details for that epoch. A different epoch
    // may already be queued for the next RMC. Without a usable void time
    // we cannot establish that distinction, so require a new GGA.
    uint32_t void_ms;
    if (waiting_for_fresh_pair_ ||
        (gga_valid_ && (!parse_clock(fields[1], void_ms) || void_ms == gga_utc_ms_)))
      gga_valid_ = false;
    nav_.valid = false;
    ++explicit_void_.sequence;
    explicit_void_.observed_ms = now_ms;
    recording_break_ = {recording_break_.sequence + 1u, now_ms};
    ++accepted_; return;
  }
  // An active status alone does not establish a satellite observation.
  // Manual, estimated, simulated and invalid modes cannot feed a V1 leg.
  if (count > 12 && std::strcmp(fields[2], "A") == 0 &&
      std::strlen(fields[12]) == 1 && std::strchr("MESN", fields[12][0])) {
    if (nav_.valid) recording_break_ = {recording_break_.sequence + 1u, now_ms};
    nav_.valid = false;
    // A delayed non-satellite RMC must not erase a later GGA already
    // buffered for recovery. Keep the strict UART reset barrier and
    // discard same-time, earlier or unorderable details.
    uint32_t rejected_ms;
    if (waiting_for_fresh_pair_ || !parse_clock(fields[1], rejected_ms) ||
        gga_utc_ms_ <= rejected_ms) gga_valid_ = false;
    ++rejected_;
    return;
  }
  Navigation next;
  double knots;
  uint32_t date_key, utc_ms;
  if (std::strcmp(fields[2], "A") != 0 ||
      !parse_utc(fields[1], fields[9], date_key, utc_ms) ||
      !coordinate(fields[3], fields[4], true, next.latitude) ||
      !coordinate(fields[5], fields[6], false, next.longitude) ||
      !number(fields[7], knots) || knots > 1000) {
    nav_.valid = false;
    ++rejected_; return;
  }
  ++accepted_;
  // A repeated receiver timestamp is not a newer measurement, including
  // records from a different talker or formatted with more trailing zeros.
  if (date_key == last_date_ && utc_ms == last_utc_ms_) return;
  // GGA has no date. When a date correction repeats the previous
  // time-of-day, an already received GGA may belong to the previous day.
  // Keep the new RMC, but wait for a subsequent GGA.
  if (last_date_ != 0 && date_key != last_date_ && utc_ms == last_utc_ms_ &&
      gga_valid_ && gga_utc_ms_ == utc_ms) gga_valid_ = false;
  last_date_ = date_key;
  last_utc_ms_ = utc_ms;
  next.speed_kmh = knots * 1.852;
  next.valid = true;
  next.updated_ms = now_ms;
  course_valid_ = number(fields[8], course_deg_) && course_deg_ < 360.0;
  rmc_source_ = source;
  nav_ = next;
  // Stay conservative about the age of a split frame without changing the
  // local acceptance timestamp used by the V1 log and existing callers.
  nav_frame_started_ms_ = frame_started_ms_;
  nav_expired_ = false;
}

void Nmea::parse_gga(char* const fields[], std::size_t count) {
  gga_valid_ = false;
  if (count < 11 || std::strlen(fields[6]) != 1 || std::strcmp(fields[10], "M") != 0) return;
  const char quality = fields[6][0];
  // Retain the source code, rejecting no-fix, estimated or unknown quality.
  if (quality != '1' && quality != '2' && quality != '4' && quality != '5') return;
  GnssFixDetails details;
  double latitude, longitude;
  uint32_t utc;
  const bool negative_altitude = fields[9][0] == '-';
  if (!parse_clock(fields[1], utc) ||
      !coordinate(fields[2], fields[3], true, latitude) ||
      !coordinate(fields[4], fields[5], false, longitude) ||
      !satellite_count(fields[7], details.satellites) ||
      !number(fields[8], details.hdop) || details.hdop <= 0 ||
      !number(fields[9] + (negative_altitude ? 1 : 0), details.altitude_msl_m)) return;
  if (negative_altitude) details.altitude_msl_m = -details.altitude_msl_m;
  details.quality = static_cast<std::uint8_t>(quality - '0');
  gga_ = details;
  gga_latitude_ = latitude;
  gga_longitude_ = longitude;
  gga_frame_started_ms_ = frame_started_ms_;
  gga_utc_ms_ = utc;
  gga_valid_ = true;
}

bool Nmea::current_rmc(std::uint32_t now_ms) const {
  return rmc_seen_ && nav_.valid && !nav_expired_ &&
      now_ms - nav_frame_started_ms_ <= gnss_fix_max_age_ms;
}

bool Nmea::matching_gga(std::uint32_t now_ms) const {
  if (!gga_valid_ || gga_source_ != rmc_source_ || gga_utc_ms_ != last_utc_ms_ ||
      now_ms - gga_frame_started_ms_ > gnss_fix_max_age_ms) return false;
  double longitude_delta = std::fabs(gga_longitude_ - nav_.longitude);
  if (longitude_delta > 180.0) longitude_delta = 360.0 - longitude_delta;
  if (std::fabs(gga_latitude_ - nav_.latitude) > fix_coordinate_tolerance_deg ||
      longitude_delta > fix_coordinate_tolerance_deg) return false;
  return true;
}

bool Nmea::fix_details(std::uint32_t now_ms, GnssFixDetails& out) const {
  if (fix_state(now_ms) != NavigationFix::current || !matching_gga(now_ms)) return false;
  out = gga_;
  return true;
}

bool Nmea::reported_fix_time(std::uint32_t now_ms, GnssReportedTime& out) const {
  GnssFixDetails details;
  if (!fix_details(now_ms, details)) return false;
  const auto year = static_cast<std::uint8_t>(last_date_ / 10000u);
  const auto month = static_cast<std::uint8_t>(last_date_ / 100u % 100u);
  const auto day = static_cast<std::uint8_t>(last_date_ % 100u);
  if (year == 0 && month == 2 && day == 29) return false;
  out.year_2digit = year;
  out.month = month;
  out.day = day;
  out.time_of_day_ms = last_utc_ms_;
  return true;
}

bool Nmea::course_over_ground(std::uint32_t now_ms, double& out) const {
  if (!course_valid_ || fix_state(now_ms) != NavigationFix::current) return false;
  out = course_deg_;
  return true;
}

void Nmea::expire_measurements(std::uint32_t now_ms) {
  expire_partial(now_ms);
  if (nav_.valid && !nav_expired_ && now_ms - nav_frame_started_ms_ > gnss_fix_max_age_ms) {
    nav_expired_ = true;
    // UART can replace the expired fix before the recorder runs.
    recording_break_ = {recording_break_.sequence + 1u, now_ms};
  }
  if (gga_valid_ && now_ms - gga_frame_started_ms_ > gnss_fix_max_age_ms) gga_valid_ = false;
}

NavigationFix Nmea::fix_state(std::uint32_t now_ms) const {
  if (!rmc_seen_) return NavigationFix::no_data;
  if (!nav_.valid) return NavigationFix::no_fix;
  return (!current_rmc(now_ms) || waiting_for_fresh_pair_)
      ? NavigationFix::stale : NavigationFix::current;
}

Navigation Nmea::navigation(std::uint32_t now_ms) const {
  Navigation result = nav_;
  result.valid = fix_state(now_ms) == NavigationFix::current;
  return result;
}
}
