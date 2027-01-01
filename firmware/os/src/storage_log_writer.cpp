#include "motolink/storage_log_writer.hpp"
#include <unistd.h>
#include <sys/stat.h>

namespace motolink {

#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "V1 packed log records require a little-endian target."
#endif

static_assert(sizeof(LogHeader) == 24, "V1 header changed");
static_assert(sizeof(GnssEntry) == 22, "V1 GNSS entry changed");
static_assert(sizeof(ImuEntry) == 20, "V1 IMU entry changed");
static_assert(sizeof(EventEntry) == 12, "V1 event entry changed");

bool StorageLogWriter::begin(std::FILE* file, LogType type, uint32_t start_ms) {
  if (file_ || !file) return false;
  uint16_t size = 0;
  switch (type) {
    case LogType::gnss: size = sizeof(GnssEntry); break;
    case LogType::imu: size = sizeof(ImuEntry); break;
    case LogType::events: size = sizeof(EventEntry); break;
    default: return false;
  }
  // Reject append/overwrite of an existing log, or a nonseekable stream.
  if (std::fseek(file, 0, SEEK_END) != 0 || std::ftell(file) != 0) return false;
  header_ = LogHeader{0x4D4F544Cu, 1, size, 0, start_ms, 0, 0};
  if (std::fwrite(&header_, sizeof(header_), 1, file) != 1) return false;
  file_ = file;
  type_ = type;
  failed_ = false;
  crc_ = UINT32_MAX;
  return true;
}

bool StorageLogWriter::append_entry(LogType type, const void* entry, uint16_t size) {
  if (!file_ || failed_ || type != type_ || size != header_.entry_size ||
      header_.entry_count == UINT32_MAX) return false;
  if (std::ferror(file_) || std::fwrite(entry, size, 1, file_) != 1) {
    failed_ = true;
    return false;
  }
  crc_ = update_log_crc(crc_, entry, size);
  ++header_.entry_count;
  return true;
}

bool StorageLogWriter::append(const GnssEntry& entry) {
  return append_entry(LogType::gnss, &entry, sizeof(entry));
}
bool StorageLogWriter::append(const ImuEntry& entry) {
  return append_entry(LogType::imu, &entry, sizeof(entry));
}
bool StorageLogWriter::append(const EventEntry& entry) {
  return append_entry(LogType::events, &entry, sizeof(entry));
}

bool StorageLogWriter::sync() {
  if (!file_ || failed_) return false;
  if (std::ferror(file_) || std::fflush(file_) != 0) failed_ = true;
  return !failed_;
}

bool StorageLogWriter::sync_to_media() {
  if (!sync()) return false;
  const int fd = ::fileno(file_);
  if (fd < 0 || ::fsync(fd) != 0) failed_ = true;
  return !failed_;
}

bool StorageLogWriter::finish(uint32_t end_ms) {
  if (!file_) return false;
  const bool flushed = sync();
  auto* file = file_;
  file_ = nullptr;
  if (!flushed) return false;
  header_.end_time = end_ms;
  header_.crc32 = ~crc_;
  if (std::fseek(file, 0, SEEK_SET) != 0 ||
      std::fwrite(&header_, sizeof(header_), 1, file) != 1 ||
      std::fflush(file) != 0 || std::ferror(file) ||
      std::ftell(file) != static_cast<long>(sizeof(header_))) return false;
  // The cursor only confirms the header rewrite. Check the open file
  // against the V1 record count before Storage can publish it.
  struct stat info {};
  const auto expected = sizeof(header_) + uint64_t(header_.entry_count) * header_.entry_size;
  return ::fstat(::fileno(file), &info) == 0 && info.st_size >= 0 &&
         static_cast<uint64_t>(info.st_size) == expected;
}

}  // namespace motolink
