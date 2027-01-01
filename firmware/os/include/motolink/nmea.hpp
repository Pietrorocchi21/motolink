#pragma once
#include <cstddef>
#include <cstdint>

namespace motolink {
constexpr std::uint32_t gnss_fix_max_age_ms = 3000;

struct Navigation {
  bool valid = false;
  double latitude = 0;
  double longitude = 0;
  double speed_kmh = 0;
  std::uint32_t updated_ms = 0;
};

// Optional measurements from the receiver, not inferred from RMC.
struct GnssFixDetails {
  double altitude_msl_m = 0;
  double hdop = 0;
  std::uint8_t quality = 0;
  std::uint8_t satellites = 0;
};

// Receiver-reported UTC fields, not an absolute timestamp. RMC does not
// supply a century. The value 86400000..86400999 denotes a reported 23:59:60.
struct GnssReportedTime {
  std::uint8_t year_2digit = 0;
  std::uint8_t month = 0;
  std::uint8_t day = 0;
  std::uint32_t time_of_day_ms = 0;
};

enum class NavigationFix : std::uint8_t { no_data, no_fix, current, stale };

// Bounded NMEA receiver. Only checksum-verified RMC affects navigation;
// GGA may provide optional details for that same fix.
class Nmea {
 public:
  void feed(char byte, std::uint32_t now_ms);
  void discard_partial();
  // For a confirmed receive discontinuity. The transport must discard its
  // backlog before forwarding new bytes; this cannot order driver events.
  void transport_discontinuity();
  // Called regularly by the receiver poll, including when no bytes arrive.
  // Discard expired fragments and remember fix expiry across clock rollover.
  void expire_measurements(std::uint32_t now_ms);
  Navigation navigation(std::uint32_t now_ms) const;
  NavigationFix fix_state(std::uint32_t now_ms) const;
  // Checksum-verified RMC V history, independent of the currently visible fix.
  struct ExplicitVoid { std::uint32_t sequence, observed_ms; };
  ExplicitVoid latest_explicit_void() const { return explicit_void_; }
  // False leaves out unchanged; missing data are not represented by zeros.
  bool fix_details(std::uint32_t now_ms, GnssFixDetails& out) const;
  // Same current fix and freshness requirements as fix_details. False leaves
  // out unchanged. February 29 in a year ending in 00 requires a century.
  bool reported_fix_time(std::uint32_t now_ms, GnssReportedTime& out) const;
  // Course over ground reported by RMC, not vehicle orientation.
  bool course_over_ground(std::uint32_t now_ms, double& out) const;
  std::uint32_t accepted() const { return accepted_; }
  std::uint32_t rejected() const { return rejected_; }
 private:
  friend class GnssDemoRoute;  // Compare RMC epochs without requiring optional GGA.
  void expire_partial(std::uint32_t now_ms);
  void parse(std::uint32_t now_ms);
  void parse_gga(char* const fields[], std::size_t count);
  bool current_rmc(std::uint32_t now_ms) const;
  bool matching_gga(std::uint32_t now_ms) const;
  char line_[128] = {};
  std::size_t length_ = 0;
  std::uint32_t frame_started_ms_ = 0;
  bool collecting_ = false;
  bool cr_seen_ = false;
  bool rmc_seen_ = false;
  Navigation nav_;
  ExplicitVoid explicit_void_{};
  template <std::size_t> friend class GnssTripWriter;
  struct RecordingBreak { std::uint32_t sequence, observed_ms; };
  RecordingBreak recording_break_{};
  std::uint32_t nav_frame_started_ms_ = 0;
  bool nav_expired_ = false;
  bool waiting_for_fresh_pair_ = false;
  double course_deg_ = 0;
  bool course_valid_ = false;
  GnssFixDetails gga_;
  double gga_latitude_ = 0;
  double gga_longitude_ = 0;
  bool gga_valid_ = false;
  char rmc_source_ = 0, gga_source_ = 0;
  std::uint32_t gga_utc_ms_ = 0;
  std::uint32_t gga_frame_started_ms_ = 0;
  std::uint32_t last_date_ = 0;
  std::uint32_t last_utc_ms_ = 0;
  std::uint32_t accepted_ = 0;
  std::uint32_t rejected_ = 0;
};
}
