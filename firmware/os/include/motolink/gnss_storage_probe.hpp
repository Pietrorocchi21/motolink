#pragma once

#include "motolink/gnss_log_entry.hpp"
#include "motolink/storage.hpp"

namespace motolink {

// Private serial bench only. No continuous recording and no writes without
// a request. One attempt per local measurement, even when a write fails.
class GnssStorageProbe {
 public:
  const char* capture(const Nmea& receiver, Storage& storage, uint32_t now_ms,
                      uint32_t& published_timestamp) {
    if (storage.state() != StorageState::mounted) return "storage_not_mounted";
    GnssEntry entry{};
    if (!make_gnss_log_entry(receiver, now_ms, entry)) return "gnss_fix_incomplete";
    if (attempted_ && entry.timestamp_ms == last_attempt_) return "gnss_already_attempted";
    attempted_ = true;
    last_attempt_ = entry.timestamp_ms;
    if (!storage.create_log(LogType::gnss, entry.timestamp_ms)) return "storage_create_failed";
    const bool written = storage.write_gnss(entry);
    const bool finalized = storage.close_log(LogType::gnss);
    if (!written) return "storage_write_failed";
    if (!finalized) return "storage_close_failed";
    published_timestamp = entry.timestamp_ms;
    return nullptr;
  }

 private:
  bool attempted_ = false;
  uint32_t last_attempt_ = 0;
};

}  // namespace motolink
