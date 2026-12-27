#include "motolink/nmea.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
static void check(bool value) { if (!value) std::abort(); }
static void send(motolink::Nmea& p, const std::string& body, std::uint32_t now) {
  unsigned sum = 0;
  for (char c : body) sum ^= static_cast<unsigned char>(c);
  char suffix[8];
  std::snprintf(suffix, sizeof(suffix), "*%02X\r\n", sum);
  for (char c : "$" + body + suffix) p.feed(c, now);
}
static void transport_recovery() {
  using namespace motolink;
  Nmea p;
  GnssFixDetails detail;
  GnssReportedTime clock;
  double course = 0;
  auto rmc = [&](const char* utc, uint32_t now) {
    send(p, std::string("GPRMC,") + utc + ",A,1200.000,N,17900.000,E,1,90,131226", now);
  };
  auto gga = [&](const char* utc, const char* latitude, uint32_t now) {
    send(p, std::string("GPGGA,") + utc + "," + latitude + ",N,17900.000,E,1,08,0.9,100,M", now);
  };
  constexpr uint32_t tick = UINT32_MAX - 100;
  rmc("101500", tick);
  gga("101500", "1200.000", tick);
  check(p.reported_fix_time(tick, clock) && p.course_over_ground(tick, course));
  // The GGA for a future fix was already in the parser before the gap.
  gga("101501", "1200.000", tick + 10);
  for (char c : std::string("$GPRMC,101501,A,1200")) p.feed(c, tick + 11);
  const auto accepted = p.accepted();
  p.transport_discontinuity();
  check(p.fix_state(tick + 12) == NavigationFix::stale && p.rejected() == 1);
  check(!p.reported_fix_time(tick + 12, clock) && !p.course_over_ground(tick + 12, course));
  for (char c : std::string(".000,N,17900.000,E,1,90,131226*00\r\n")) p.feed(c, tick + 13);
  check(p.accepted() == accepted && p.rejected() == 1);
  rmc("101500", tick + 14);
  gga("101500", "1200.000", tick + 15);
  check(!p.navigation(tick + 15).valid);  // Repeated pre-gap RMC cannot recover.
  rmc("101501", tick + 110);
  check(!p.navigation(tick + 110).valid && !p.fix_details(tick + 110, detail));
  gga("101501", "1200.100", tick + 120);
  check(!p.navigation(tick + 120).valid);
  gga("101501", "1200.000", tick + 130);
  check(p.navigation(tick + 130).valid && p.fix_details(tick + 130, detail));
  check(p.navigation(tick + 130).updated_ms == tick + 110);
  rmc("101502", tick + 140);
  check(p.navigation(tick + 140).valid && !p.fix_details(tick + 140, detail));
  // A second interruption re-arms the gate; matching GGA first also works.
  p.transport_discontinuity();
  gga("101503", "1200.000", tick + 150);
  check(!p.navigation(tick + 150).valid);
  rmc("101503", tick + 160);
  check(p.reported_fix_time(tick + 160, clock) && p.navigation(tick + 160).valid);
  // A receiver reporting no fix interrupts an otherwise matching pair.
  p.transport_discontinuity();
  gga("101504", "1200.000", tick + 170);
  send(p, "GNRMC,,V,,,,,,,,,,N", tick + 180);
  check(p.fix_state(tick + 180) == NavigationFix::no_fix);
  rmc("101504", tick + 190);
  check(!p.navigation(tick + 190).valid && !p.fix_details(tick + 190, detail));
  gga("101504", "1200.000", tick + 200);
  check(p.navigation(tick + 200).valid && p.fix_details(tick + 200, detail));
}

int main() {
  transport_recovery();
  using motolink::NavigationFix;
  motolink::Nmea p;
  check(p.fix_state(0) == NavigationFix::no_data);
  check(!p.navigation(0).valid);
  send(p, "GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W", 100);
  auto n = p.navigation(100);
  check(n.valid);
  check(std::fabs(n.latitude - 48.1173) < 0.000001);
  check(std::fabs(n.longitude - 11.516666667) < 0.000001);
  check(std::fabs(n.speed_kmh - 41.4848) < 0.000001);
  check(p.fix_state(3100) == NavigationFix::current);
  check(p.fix_state(3101) == NavigationFix::stale && !p.navigation(3101).valid);
  send(p, "GNRMC,123519,V,,,,,,,230394,,,N", 200);
  check(p.fix_state(200) == NavigationFix::no_fix && !p.navigation(200).valid);
  send(p, "GNRMC,123520,A,4807.038,S,01131.000,W,0,0,230394,,,A", 300);
  check(p.navigation(300).valid && p.navigation(300).latitude < 0);
  const auto accepted = p.accepted();
  for (char c : std::string("$GPRMC,bad*01\n")) p.feed(c, 400);
  check(p.accepted() == accepted && p.rejected() > 0);
  auto rejected = p.rejected();
  send(p, "GPGGA,ignored", 405);
  check(p.rejected() == rejected && p.fix_state(405) == NavigationFix::current);
  for (char c : std::string("$GPRMC,123519,\rA,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A\n")) p.feed(c, 410);
  check(p.rejected() == rejected + 1 && p.fix_state(410) == NavigationFix::current);
  rejected = p.rejected();
  for (char c : std::string("$GPRMC,truncated")) p.feed(c, 420);
  send(p, "GNRMC,123519,V,,,,,,,230394,,,N", 421);
  check(p.rejected() == rejected + 1 && p.fix_state(421) == NavigationFix::no_fix);
  send(p, "GPRMC,123519,A,4860.000,N,01131.000,E,1,0,230394", 500);
  check(!p.navigation(500).valid);
  send(p, "GPRMC,123519,A,9000.001,N,01131.000,E,1,0,230394", 600);
  check(!p.navigation(600).valid);
  send(p, "GPRMC,123519,A,4807.038,N,01131.000,E,nan,0,230394", 700);
  check(!p.navigation(700).valid);
  p.feed('$', 800);
  for (int i = 0; i < 200; ++i) p.feed('a', 800);
  p.feed('\n', 800);
  send(p, "GPRMC,123519,A,4807.038,N,01131.000,E,1,0,230394", 0xfffffff0u);
  check(p.navigation(0x10u).valid);
  check(!p.navigation(0x1000u).valid);
  // Checksummed RMC with impossible UTC must not advertise a valid position.
  {
    motolink::Nmea q;
    send(q, "GNRMC,000000.125,A,4807.038,N,01131.000,E,1,0,290224", 10);
    check(q.navigation(10).valid);
    send(q, "GNRMC,250000,A,4807.038,N,01131.000,E,1,0,290224", 20);
    check(q.fix_state(20) == NavigationFix::no_fix);
    send(q, "GNRMC,103000,A,4807.038,N,01131.000,E,1,0,290223", 30);
    check(q.fix_state(30) == NavigationFix::no_fix);
    send(q, "GNRMC,103000.,A,4807.038,N,01131.000,E,1,0,010323", 40);
    check(q.fix_state(40) == NavigationFix::no_fix);
    send(q, "GNRMC,123460,A,4807.038,N,01131.000,E,1,0,311216", 50);
    check(q.fix_state(50) == NavigationFix::no_fix);
    send(q, "GNRMC,235960.50,A,4807.038,N,01131.000,E,1,0,311216", 60);
    check(q.navigation(60).valid);
    send(q, "GNRMC,000000,A,4807.038,N,01131.000,E,1,0,010117", 70);
    check(q.navigation(70).valid);
    send(q, "GNRMC,,V,,,,,,,,,,N", 80);
    check(q.fix_state(80) == NavigationFix::no_fix);
    check(q.accepted() == 4 && q.rejected() == 4);
  }

  // A checksummed RMC with too many fields must clear a previous fix.
  // Excess fields in unrelated sentences must not affect navigation.
  {
    motolink::Nmea q;
    const std::string valid = "GPRMC,101530,A,4807.038,N,01131.000,E,1,0,121226";
    send(q, valid, 100);
    const std::string excess(12, ',');
    send(q, "GPRMCX," + excess + excess, 110);
    check(q.fix_state(110) == NavigationFix::current);
    send(q, valid + excess, 120);
    check(q.fix_state(120) == NavigationFix::no_fix && !q.navigation(120).valid);
    check(q.accepted() == 1 && q.rejected() == 2);
    send(q, valid, 130);  // Same timestamp is still not a new measurement.
    check(q.fix_state(130) == NavigationFix::no_fix);
    send(q, "GPRMC,101531,A,4807.038,N,01131.000,E,1,0,121226", 140);
    check(q.fix_state(140) == NavigationFix::current);
    motolink::Nmea x;
    send(x, valid + excess, 100);
    check(x.fix_state(100) == NavigationFix::no_fix);
  }

  // Receiving valid frames is not sufficient if the GPS timestamp is frozen.
  {
    motolink::Nmea q;
    send(q, "GPRMC,101530.1,A,4807.038,N,01131.000,E,1,0,121226", 100);
    send(q, "GNRMC,101530.1000,A,4807.040,N,01131.000,E,2,0,121226", 2900);
    check(q.accepted() == 2 && q.navigation(2900).updated_ms == 100);
    check(q.fix_state(3101) == NavigationFix::stale);
    send(q, "GNRMC,101530.101,A,4807.040,N,01131.000,E,2,0,121226", 3200);
    check(q.fix_state(3200) == NavigationFix::current && q.navigation(3200).updated_ms == 3200);
    send(q, "GNRMC,,V,,,,,,,,,,N", 3210);
    send(q, "GNRMC,101530.101,A,4807.040,N,01131.000,E,2,0,121226", 3220);
    check(q.fix_state(3220) == NavigationFix::no_fix);
    send(q, "GNRMC,101530.101,A,4807.040,N,01131.000,E,2,0,131226", 3230);
    check(q.fix_state(3230) == NavigationFix::current);
  }

  // GGA supplies measurements only along with a current RMC of the same
  // receiver time. GGA does not replace the RMC parser's validity or counters.
  {
    motolink::Nmea q;
    motolink::GnssFixDetails details;
    details.altitude_msl_m = 123;
    const std::string rmc = "GPRMC,101530.1,A,4807.038,N,01131.000,E,0,0,131226";
    const std::string gga = "GNGGA,101530.100,4807.038,N,01131.000,E,2,08,0.9,-12.5,M,0,M,,";
    send(q, gga, 100);
    check(q.fix_state(100) == NavigationFix::no_data);
    check(!q.fix_details(100, details) && details.altitude_msl_m == 123);
    send(q, rmc, 120);
    check(q.fix_details(120, details));
    check(details.quality == 2 && details.satellites == 8 && details.hdop == 0.9);
    check(details.altitude_msl_m == -12.5 && q.navigation(120).speed_kmh == 0);
    check(q.accepted() == 1 && q.rejected() == 0);
    check(q.fix_details(3100, details));
    check(q.fix_state(3101) == NavigationFix::current && !q.fix_details(3101, details));
  }
  {
    motolink::Nmea q;
    motolink::GnssFixDetails details;
    send(q, "GPRMC,101530,A,4807.038,N,01131.000,E,0,0,131226", UINT32_MAX - 100);
    const std::string gga = "GPGGA,101530,4807.038,N,01131.000,E,4,10,1.25,499.6,M,48,M,,";
    const std::string invalid[] = {
        "GPGGA,101530,4807.238,N,01131.000,E,4,10,1.25,499.6,M", // Other position.
        "GPGGA,101531,4807.038,N,01131.000,E,4,10,1.25,499.6,M", // Other epoch.
        "GPGGA,101530,,,,,0,00,,,,,,,", // Receiver says no fix.
        "GPGGA,101530,4807.038,N,01131.000,E,6,10,1.25,499.6,M", // Estimate.
        "GPGGA,101530,4807.038,N,01131.000,E,1,00,1.25,499.6,M",
        "GPGGA,101530,4807.038,N,01131.000,E,1,10,0,499.6,M",
        "GPGGA,101530,4807.038,N,01131.000,E,1,10,1.0,,M",
        "GPGGA,101530,4807.038,N,01131.000,E,1,10,1.0,12,F",
    };
    for (const auto& sentence : invalid) {
      send(q, gga, 0);
      check(q.fix_details(0, details) && details.quality == 4 && details.altitude_msl_m == 499.6);
      send(q, sentence, 0);
      check(!q.fix_details(0, details) && q.navigation(0).valid);
    }
    send(q, gga, 1);
    check(q.fix_details(1, details) && q.accepted() == 1 && q.rejected() == 0);
    send(q, "GNRMC,,V,,,,,,,,,,N", 10);
    check(!q.fix_details(10, details) && q.fix_state(10) == NavigationFix::no_fix);
  }
  {
    motolink::Nmea q;
    motolink::GnssFixDetails details;
    // Rounding tolerance on both axes, including across the antimeridian.
    send(q, "GPRMC,101530,A,1200.0000,N,17959.9994,E,0,0,131226", 100);
    send(q, "GPGGA,101530,1200.0012,N,17959.9994,W,1,08,0.9,100,M", 105);
    check(q.fix_details(105, details) && details.altitude_msl_m == 100);
    send(q, "GPGGA,101530,1200.0012,N,17959.9900,W,1,07,0.9,150,M", 110);
    check(!q.fix_details(110, details) && details.altitude_msl_m == 100 && q.navigation(110).valid);
  }
  {
    motolink::Nmea q;
    motolink::GnssFixDetails details;
    send(q, "GPRMC,101530,A,1200.000,N,17900.000,E,0,0,131226", 100);
    send(q, "GPGGA,101530,1200.000,N,17900.000,E,1,08,0.9,100,M", 105);
    check(q.fix_details(105, details) && details.altitude_msl_m == 100);
    // The receiver corrects the date but repeats the UTC time-of-day.
    send(q, "GPRMC,101530,A,1200.000,N,17900.000,E,0,0,141226", 110);
    check(q.navigation(110).updated_ms == 110 && !q.fix_details(110, details));
    send(q, "GPGGA,101530,1200.000,N,17900.000,E,1,08,0.9,200,M", 115);
    check(q.fix_details(115, details) && details.altitude_msl_m == 200);
  }
  {
    motolink::Nmea q;
    motolink::GnssFixDetails details;
    send(q, "GPRMC,235959,A,1200.000,N,17900.000,E,0,0,131226", 100);
    send(q, "GPGGA,000000,1200.000,N,17900.000,E,1,08,0.9,101,M", 105);
    send(q, "GPRMC,000000,A,1200.000,N,17900.000,E,0,0,141226", 110);
    check(q.fix_details(110, details) && details.altitude_msl_m == 101);
  }

  {
    motolink::Nmea q;
    motolink::GnssReportedTime time;
    time.year_2digit = 99; time.month = 12; time.day = 31; time.time_of_day_ms = 123;
    const auto rmc = [&](const char* clock, const char* date, std::uint32_t tick) {
      send(q, std::string("GPRMC,") + clock + ",A,1200.000,N,17900.000,E,0,0," + date, tick);
    };
    const auto gga = [&](const char* clock, std::uint32_t tick) {
      send(q, std::string("GPGGA,") + clock + ",1200.000,N,17900.000,E,1,08,0.9,100,M", tick);
    };
    gga("235959.875", 10);
    check(!q.reported_fix_time(10, time) && time.year_2digit == 99 &&
          time.month == 12 && time.day == 31 && time.time_of_day_ms == 123);
    rmc("235959.875", "280224", 20);
    check(q.reported_fix_time(20, time) && time.year_2digit == 24 &&
          time.month == 2 && time.day == 28 && time.time_of_day_ms == 86399875);
    rmc("000000.125", "290224", 30);
    check(q.navigation(30).valid && !q.reported_fix_time(30, time) && time.day == 28);
    // An unfinished GGA cannot qualify the new fix.
    for (char c : std::string("$GPGGA,000000.125")) q.feed(c, 35);
    check(!q.reported_fix_time(35, time));
    gga("000000.1250", 40);
    check(q.reported_fix_time(40, time) && time.day == 29 && time.time_of_day_ms == 125);
    check(q.reported_fix_time(3030, time) && !q.reported_fix_time(3031, time));
    rmc("000000.125", "010324", 3040);
    check(!q.reported_fix_time(3040, time)); // Same clock, corrected date: discard old GGA.
    gga("000000.125", 3041);
    check(q.reported_fix_time(3041, time) && time.day == 1 && time.month == 3);
    rmc("000001", "290200", 3042);
    gga("000001", 3043);
    check(q.navigation(3043).valid && !q.reported_fix_time(3043, time) && time.month == 3);
    rmc("235960.500", "311216", 3044);
    gga("235960.5", 3045);
    check(q.reported_fix_time(3045, time) && time.year_2digit == 16 &&
          time.month == 12 && time.day == 31 && time.time_of_day_ms == 86400500);
    rmc("235961", "311216", 3046);
    check(!q.navigation(3046).valid && !q.reported_fix_time(3046, time));
    rmc("000002", "", 3047);
    gga("000002", 3048);
    check(!q.navigation(3048).valid && !q.reported_fix_time(3048, time));
  }

}
