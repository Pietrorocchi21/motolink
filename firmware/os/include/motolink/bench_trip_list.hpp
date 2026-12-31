#pragma once
#include <atomic>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <strings.h>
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
  unsigned rejected_ = 0;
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
      dir_ = opendir(root);
      if (!dir_) return finish(errno == ENOENT);
    }
    if (!file_) {
      errno = 0;
      const auto* item = readdir(dir_);
      if (!item) return finish(errno == 0);
      if (item->d_type != DT_REG || !candidate(item->d_name)) return Step::more;
      std::strcpy(name_, item->d_name);  // Validated writer name, at most 22 bytes.
      char path[sizeof(root) + sizeof(name_)];
      std::snprintf(path, sizeof(path), "%s/%s", root, name_);
      file_ = std::fopen(path, "rb");
      if (!file_) return finish(false);
      if (!std::fread(&header_, sizeof(header_), 1, file_) ||
          header_.magic != 0x4D4F544Cu || header_.version != 1 ||
          header_.entry_size != sizeof(GnssEntry) || !header_.entry_count) return row(false);
      markers_ = 0;
      remaining_ = header_.entry_count;
      crc_ = UINT32_MAX;
    }
    GnssEntry block[16];
    const auto count = remaining_ > 16 ? 16u : remaining_;
    if (std::fread(block, sizeof(GnssEntry), count, file_) != count) return row(false);
    for (unsigned i = 0; i < count; ++i)
      if (!block[i].fix_quality) ++markers_;
    crc_ = update_log_crc(crc_, block, count * sizeof(GnssEntry));
    remaining_ -= count;
    if (remaining_) return Step::more;
    return row(~crc_ == header_.crc32 && std::fgetc(file_) == EOF && std::feof(file_));
  }

 public:
  bool request(Writer& writer, bool detail = false) {
    if (active_ || !writer.request_read(Writer::Reader::trips)) return false;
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
      if (detail_) {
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
