#include "motolink/gnss_log_entry.hpp"
#include "motolink/storage_log_writer.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

using namespace motolink;

static void send(Nmea& parser, const std::string& body, uint32_t now) {
  unsigned checksum = 0;
  for (unsigned char c : body) checksum ^= c;
  char suffix[8];
  std::snprintf(suffix, sizeof(suffix), "*%02X\r\n", checksum);
  for (char c : "$" + body + suffix) parser.feed(c, now);
}

int main(int argc, char** argv) {
  assert(argc == 2);
  Nmea parser;
  GnssEntry entry{};
  entry.timestamp_ms = 123;
  const std::string first = "GPRMC,101530,A,1200.000,S,17900.000,E,20,";
  const std::string gga = "GNGGA,101530,1200.000,S,17900.000,E,2,08,0.9,-12.5,M,0,M,,";
  send(parser, first + "45.25,131226", 100);
  assert(!make_gnss_log_entry(parser, 100, entry) && entry.timestamp_ms == 123);
  send(parser, gga, 105);
  assert(make_gnss_log_entry(parser, 106, entry));
  assert(entry.timestamp_ms == 100 && entry.latitude_e7 == -120000000 && entry.longitude_e7 == 1790000000);
  assert(entry.speed_kmh_x10 == 370 && entry.heading_x10 == 453 && entry.altitude_m == -13);
  assert(entry.fix_quality == 2 && entry.satellites == 8 && entry.hdop_x10 == 9 && entry.reserved == 0);
  assert(!make_gnss_log_entry(parser, 3101, entry) && entry.timestamp_ms == 100);
  std::FILE* file = std::fopen(argv[1], "wb");
  assert(file);
  StorageLogWriter writer;
  assert(writer.begin(file, LogType::gnss, 90));
  assert(writer.append(entry) && writer.finish(110));
  assert(std::fclose(file) == 0);

  const std::string rmc = "GNRMC,101531,A,1200.000,S,17900.000,E,2,";
  const std::string next = "GPGGA,101531,1200.000,S,17900.000,E,1,09,";
  Nmea absent;
  send(absent, rmc + ",131226", 200);
  send(absent, next + "1.1,100,M", 205);
  assert(absent.navigation(205).valid && !make_gnss_log_entry(absent, 205, entry));
  Nmea invalid;
  send(invalid, rmc + "360,131226", 200);
  send(invalid, next + "1.1,100,M", 205);
  assert(invalid.navigation(205).valid && !make_gnss_log_entry(invalid, 205, entry));

  send(parser, rmc + "359.99,131226", 200);
  assert(!make_gnss_log_entry(parser, 200, entry));  // Don't mix epochs.
  send(parser, next + "1.1,40000,M", 205);
  assert(!make_gnss_log_entry(parser, 205, entry));
  send(parser, next + "25.6,100,M", 206);
  assert(!make_gnss_log_entry(parser, 206, entry));
  send(parser, "GPGGA,101531,1200.000,S,17900.000,E,4,09,1.1,100,M", 207);
  assert(!make_gnss_log_entry(parser, 207, entry));
  send(parser, next + "1.1,100,M", 208);
  assert(make_gnss_log_entry(parser, 208, entry) && entry.heading_x10 == 0);
  send(parser, "GNRMC,,V,,,,,,,,,,N", 210);
  assert(!make_gnss_log_entry(parser, 210, entry));
}
