#pragma once
#include "motolink/gnss_demo_itineraries.hpp"
#include <cmath>
#include <cstring>

namespace motolink {
// Experimental, single owner. Parse into an unpublished slot. Only the
// canonical track subset documented in OMNIRIQ_NAV is accepted.
class BenchGpx {
 public:
  void begin() {
    phase_ = root;
    used_ = total_ = count_ = 0;
    has_turn_ = false;
  }

  bool feed(const char* bytes, size_t length) {
    if (!bytes || length > 65536 - total_ || phase_ == invalid || phase_ == ready)
      return reject();
    total_ += length;
    for (size_t i = 0; i < length; ++i) {
      const char ch = bytes[i];
      if (!used_ && (ch == ' ' || ch == '\r' || ch == '\n' || ch == '\t')) continue;
      if ((!used_ && ch != '<') || ch < 32 || ch > 126 || used_ >= sizeof(tag_) - 1)
        return reject();
      tag_[used_++] = ch;
      if (ch == '>') {
        tag_[used_] = 0;
        used_ = 0;
        if (!consume()) return reject();
      }
    }
    return true;
  }

  // One-based interior points, supplied separately as in gpx_demo.py.
  bool turn(size_t point, TurnCue cue) {
    if (phase_ != closed || used_ || point < 2 || point >= count_ ||
        (cue != TurnCue::left && cue != TurnCue::right && cue != TurnCue::straight) ||
        turns_[point - 1] != TurnCue::none) return reject();
    turns_[point - 1] = cue;
    has_turn_ = true;
    return true;
  }

  bool finish() {
    if (phase_ != closed || used_ || !has_turn_) return reject();
    phase_ = ready;
    return true;
  }

  bool valid() const { return phase_ == ready; }
  DemoItinerary view() const {
    if (!valid()) return {};
    return {points_, chain_, turns_, count_, lat_, lon_, scale_};
  }

 private:
  enum Phase { invalid, root, track, segment, points, end_track, end_root, closed, ready };
  bool reject() { phase_ = invalid; return false; }

  static bool token(const char*& p, const char* expected) {
    const auto n = std::strlen(expected);
    if (std::strncmp(p, expected, n)) return false;
    p += n;
    return true;
  }

  static bool decimal(const char*& p, double& out) {
    const bool negative = *p == '-';
    if (negative || *p == '+') ++p;
    const char* start = p;
    int64_t value = 0, divisor = 1;
    while (*p >= '0' && *p <= '9') {
      if (p - start >= 3) return false;
      value = value * 10 + (*p++ - '0');
    }
    if (p == start) return false;
    if (*p == '.') {
      ++p;
      while (*p >= '0' && *p <= '9') {
        if (divisor == 10000000) return false;
        divisor *= 10;
        value = value * 10 + (*p++ - '0');
      }
      if (divisor == 1) return false;
    }
    out = static_cast<double>(negative ? -value : value) / divisor;
    return true;
  }

  bool consume() {
    const char* p = tag_;
    switch (phase_) {
      case root:
        if (std::strcmp(p, "<gpx>")) {
          if (!token(p, "<gpx xmlns=\"http://www.topografix.com/GPX/1/1\" version=\"1.1\" creator=\""))
            return false;
          while (*p && *p != '"') {
            if (*p == '<' || *p == '&') return false;
            ++p;
          }
          if (std::strcmp(p, "\">")) return false;
        }
        phase_ = track;
        return true;
      case track: phase_ = segment; return !std::strcmp(p, "<trk>");
      case segment: phase_ = points; return !std::strcmp(p, "<trkseg>");
      case points:
        if (!std::strcmp(p, "</trkseg>")) {
          phase_ = end_track;
          return count_ >= 3;
        }
        return append(p);
      case end_track: phase_ = end_root; return !std::strcmp(p, "</trk>");
      case end_root: phase_ = closed; return !std::strcmp(p, "</gpx>");
      default: return false;
    }
  }

  bool append(const char* p) {
    double lat, lon;
    if (count_ >= route_distance_max_vertices || !token(p, "<trkpt lat=\"") ||
        !decimal(p, lat) || !token(p, "\" lon=\"") || !decimal(p, lon) ||
        std::strcmp(p, "\"/>") || std::abs(lat) >= 90 || std::abs(lon) > 180) return false;
    if (!count_) {
      lat_ = lat;
      lon_ = lon;
      scale_ = 111320000 * std::cos(lat * 0.017453292519943295);
      chain_[0] = 0;
    }
    if (std::abs(lon - lon_) > 180) return false;
    const double x = std::nearbyint((lon - lon_) * scale_);
    const double y = std::nearbyint((lat - lat_) * 111320000);
    if (std::abs(x) > 100000000 || std::abs(y) > 100000000) return false;
    if (count_) {
      const auto prev = points_[count_ - 1];
      const auto step = std::nearbyint(std::hypot(x - prev.east, y - prev.north));
      if (step < 1 || step > 1000000) return false;
      chain_[count_] = chain_[count_ - 1] + static_cast<uint32_t>(step);
    }
    points_[count_] = {static_cast<int32_t>(x), static_cast<int32_t>(y)};
    turns_[count_++] = TurnCue::none;
    return true;
  }

  MapPointMm points_[route_distance_max_vertices];
  uint32_t chain_[route_distance_max_vertices];
  TurnCue turns_[route_distance_max_vertices];
  double lat_, lon_, scale_;
  size_t used_ = 0, total_ = 0, count_ = 0;
  Phase phase_ = invalid;
  bool has_turn_ = false;
  char tag_[160];
};
static_assert(sizeof(BenchGpx) <= 8448, "GPX staging budget");
}  // namespace motolink
