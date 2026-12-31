#pragma once

#include <cstdio>

#include "motolink/storage_format.hpp"

namespace motolink {

inline uint32_t update_log_crc(uint32_t crc, const void* entry, uint16_t size) {
  const auto* bytes = static_cast<const uint8_t*>(entry);
  for (uint16_t i = 0; i < size; ++i) {
    crc ^= bytes[i];
    for (unsigned bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
    }
  }
  return crc;
}

// Writes the existing packed little-endian V1 layout to an empty, seekable
// binary output stream opened as wb or w+b, never append. The caller owns it.
class StorageLogWriter {
 public:
  StorageLogWriter() = default;
  StorageLogWriter(const StorageLogWriter&) = delete;
  StorageLogWriter& operator=(const StorageLogWriter&) = delete;

  bool begin(std::FILE* file, LogType type, uint32_t start_ms);
  bool append(const GnssEntry& entry);
  bool append(const ImuEntry& entry);
  bool append(const EventEntry& entry);
  bool sync();
  // Flush stdio, then ask the filesystem to sync this descriptor.
  bool sync_to_media();
  bool io_failed() const { return failed_; }
  // Finalizes the header and flushes stdio; no guarantee of power-loss safety.
  bool finish(uint32_t end_ms);

 private:
  bool append_entry(LogType type, const void* entry, uint16_t size);

  std::FILE* file_ = nullptr;
  LogType type_ = LogType::can;
  LogHeader header_{};
  uint32_t crc_ = UINT32_MAX;
  bool failed_ = false;
};

}  // namespace motolink
