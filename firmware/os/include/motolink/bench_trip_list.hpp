#pragma once
#include <atomic>
#include <cmath>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include "motolink/gnss_trip_writer.hpp"

namespace motolink {
// One SD worker, one console. Publish a single verified row at a time.
template <typename Writer>
class BenchTripList {
  using Step = typename Writer::ReadStep;
  DIR* dir_ = nullptr;
  std::FILE* file_ = nullptr;
  char name_[24]{};
  LogHeader header_{};
  uint32_t remaining_ = 0, crc_ = 0;
  uint32_t markers_ = 0;  // Published together with the CRC-checked header.
  bool detail_ = false;  // Console only.
  bool distance_ = false;
  uint32_t gap_ms_ = 0;  // Set before publishing the request to the worker.
  // Streaming counterpart of tools/gnss_log_timeline.py, checked against coverage().
  struct Coverage {
    uint32_t previous = 0, within = 0, gaps = 0, segments = 0;
    bool seen = false, in_segment = false, valid = true;

    double meters = 0;
    int32_t lat = 0, lon = 0;

    // Same horizontal sphere as report_gnss_coverage_v1.arc_m.
    double arc(const GnssEntry& e) const {
      constexpr double radians = 0.017453292519943295;
      const double a = lat / 1e7 * radians, b = e.latitude_e7 / 1e7 * radians;
      const double dx = (static_cast<double>(e.longitude_e7) - lon) / 1e7 * radians;
      const double x = std::sin(dx / 2), y = std::sin((b - a) / 2);
      const double h = y * y + std::cos(a) * std::cos(b) * (x * x);
      return 12742000.0 * std::asin(std::sqrt(h > 1 ? 1 : h));
    }

    void add(const GnssEntry& e, const LogHeader& h, uint32_t gap, bool distance) {
      const uint32_t duration = h.end_time - h.start_time;
      const uint32_t offset = e.timestamp_ms - h.start_time;
      if (!valid || duration > INT32_MAX || offset > duration || (seen && offset <= previous) ||
          e.fix_quality > 2 || (e.fix_quality &&
          (e.latitude_e7 < -900000000 || e.latitude_e7 > 900000000 ||
           e.longitude_e7 < -1800000000 || e.longitude_e7 > 1800000000 || e.speed_kmh_x10 < 0))) {
        valid = false;
        return;
      }
      const uint32_t delta = offset - previous;
      const bool pause = seen && delta > gap;
      if (pause) ++gaps;
      if (e.fix_quality) {
        if (!in_segment || pause) ++segments;
        else {
          within += delta;
          if (distance) meters += arc(e);
        }
        lat = e.latitude_e7;
        lon = e.longitude_e7;
      }
      in_segment = e.fix_quality != 0;
      previous = offset;
      seen = true;
    }
  } coverage_;
  unsigned rejected_ = 0;
  bool access_denied_ = false;  // Worker only, scoped to one scan.
  bool active_ = false;  // Console only.
  std::atomic<bool> pending_{false};

  static bool candidate(const char* name) {
    if (std::strlen(name) >= 24 || strncasecmp(name, "gnss_", 5)) return false;
    const char* p = name + 5;
    uint64_t stamp = 0;
    do {
      if (*p < '0' || *p > '9') return false;
      stamp = stamp * 10 + (*p++ - '0');
      if (stamp > UINT32_MAX || p - name > 15) return false;
    } while (*p != '_' && *p != '.');
    if (*p == '_') {
      ++p;
      if (*p < '1' || *p > '9') return false;
      if (p[0] == '1' && p[1] >= '0' && p[1] <= '5') ++p;
      ++p;
    }
    return !strcasecmp(p, ".bin");
  }

  Step finish(bool ok) {
    if (file_ && std::fclose(file_)) ok = false;
    if (dir_ && closedir(dir_)) ok = false;
    file_ = nullptr;
    dir_ = nullptr;
    return ok ? Step::complete : Step::failed;
  }

  Step row(bool valid) {
    const bool error = std::ferror(file_);
    const int closed = std::fclose(file_);
    file_ = nullptr;
    if (closed || error) return finish(false);
    if (valid) pending_.store(true);
    else ++rejected_;
    return Step::more;
  }

  Step next() {
    if (pending_.load()) return Step::more;
    constexpr char root[] = MOTOLINK_STORAGE_MOUNT_PATH "/logs";
    if (!dir_) {
      rejected_ = 0;
      access_denied_ = false;
      dir_ = opendir(root);
      if (!dir_) {
        // FatFS f_opendir also returns FR_NO_PATH for an existing regular file.
        if (errno != ENOENT) return finish(false);
        struct stat entry {};
        return finish(::stat(root, &entry) != 0 && errno == ENOENT);
      }
    }
    if (!file_) {
      errno = 0;
      const auto* item = readdir(dir_);
      if (!item) return finish(errno == 0 && !access_denied_);
      if (item->d_type != DT_REG || !candidate(item->d_name)) return Step::more;
      std::strcpy(name_, item->d_name);  // Validated writer name, at most 22 bytes.
      char path[sizeof(root) + sizeof(name_)];
      std::snprintf(path, sizeof(path), "%s/%s", root, name_);
      file_ = std::fopen(path, "rb");
      if (!file_) {
        // IDF FatFS maps FR_LOCKED and FR_DENIED to EACCES. Continue
        // with other entries, but never report a complete inventory.
        if (errno != EACCES) return finish(false);
        access_denied_ = true;
        return Step::more;
      }
      if (!std::fread(&header_, sizeof(header_), 1, file_) ||
          header_.magic != 0x4D4F544Cu || header_.version != 1 ||
          header_.entry_size != sizeof(GnssEntry) || !header_.entry_count) return row(false);
      // ESP-IDF FatFS exposes the open file size without scanning its data.
      // Fall back to streaming if unavailable or outside signed off_t range.
      struct stat info{};
      const uint64_t expected = sizeof(header_) + uint64_t(header_.entry_count) * sizeof(GnssEntry);
      if (::fstat(::fileno(file_), &info) == 0 && info.st_size >= 0 &&
          static_cast<uint64_t>(info.st_size) != expected) return row(false);
      coverage_ = {};
      markers_ = 0;
      remaining_ = header_.entry_count;
      crc_ = UINT32_MAX;
    }
    GnssEntry block[16];
    // Amortize the worker delay within this file only. Keep the original
    // single block for summaries that compute intervals or spherical arcs.
    const unsigned blocks = gap_ms_ ? 1u : 4u;
    for (unsigned n = 0; n < blocks && remaining_; ++n) {
      const auto count = remaining_ > 16 ? 16u : remaining_;
      if (std::fread(block, sizeof(GnssEntry), count, file_) != count) return row(false);
      for (unsigned i = 0; i < count; ++i) {
        if (!block[i].fix_quality) ++markers_;
        if (gap_ms_) coverage_.add(block[i], header_, gap_ms_, distance_);
      }
      crc_ = update_log_crc(crc_, block, count * sizeof(GnssEntry));
      remaining_ -= count;
    }
    if (remaining_) return Step::more;
    return row(~crc_ == header_.crc32 && std::fgetc(file_) == EOF && std::feof(file_));
  }

 public:
  bool request(Writer& writer, bool detail = false, uint32_t gap_ms = 0, bool distance = false) {
    if (active_) return false;
    distance_ = distance;
    gap_ms_ = gap_ms;
    if (!writer.request_read(Writer::Reader::trips)) return false;
    detail_ = detail;
    active_ = true;
    return true;
  }

  bool service(Writer& writer) {
    return writer.service_read_step([this] { return next(); }, Writer::Reader::trips);
  }

  void poll(Writer& writer) {
    if (!active_) return;
    if (pending_.load()) {
      const auto records = static_cast<unsigned long>(header_.entry_count);
      if (gap_ms_) {
        std::printf("{\"trip_v1\":\"%s\",\"records\":%lu,\"fixes\":%lu,\"no_fix_markers\":%lu,"
                    "\"gap_threshold_ms\":%lu,", name_, records, records - markers_,
                    static_cast<unsigned long>(markers_), static_cast<unsigned long>(gap_ms_));
        if (distance_) {
          if (coverage_.valid && coverage_.within)
            std::printf("\"observed_distance_m\":%.3f,\"coverage\":\"%s\",", coverage_.meters,
                        markers_ || coverage_.gaps ? "partial" : "observed_only");
          else std::printf("\"observed_distance_m\":null,");
        }
        if (!coverage_.valid) {
          std::puts("\"observed_ms\":null,\"coverage\":\"invalid\"}");
        } else {
          std::printf("\"segments\":%lu,\"long_intervals\":%lu,",
                      static_cast<unsigned long>(coverage_.segments),
                      static_cast<unsigned long>(coverage_.gaps));
          if (coverage_.within)
            std::printf("\"observed_ms\":%lu}\n", static_cast<unsigned long>(coverage_.within));
          else std::puts("\"observed_ms\":null,\"coverage\":\"insufficient\"}");
        }
      } else if (detail_) {
        std::printf("{\"trip_v1\":\"%s\",\"records\":%lu,\"fixes\":%lu,\"no_fix_markers\":%lu}\n",
                    name_, records, records - markers_, static_cast<unsigned long>(markers_));
      } else {
        std::printf("{\"trip_v1\":\"%s\",\"records\":%lu}\n", name_, records);
      }
      pending_.store(false);
    }
    bool ok = false;
    if (!writer.take_read_result(ok)) return;
    active_ = false;
    if (ok) std::printf("{\"trip_list\":\"done\",\"rejected\":%u}\n", rejected_);
    else std::puts("{\"error\":\"trip_list_io\"}");
  }
};
}  // namespace motolink
