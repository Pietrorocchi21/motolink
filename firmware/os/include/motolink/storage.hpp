#pragma once
#include <cstdint>
#include <cstddef>
#include "motolink/storage_log_writer.hpp"

namespace motolink {

enum class StorageState : uint8_t {
  unmounted,
  mounting,
  mounted,
  error
};

class Storage {
 public:
  bool begin(uint32_t now_ms);
  void end();
  StorageState state() const { return state_; }

  // File operations; all calls must be serialized by the board task.
  bool create_log(LogType type, uint32_t now_ms);
  struct PublishedLog { char name[24] = {}; };
  // Opt-in allocation for the private async recorder. Other callers keep
  // their legacy names and collision behavior.
  bool create_numbered_log(LogType type, uint32_t now_ms);
  bool close_log(LogType type, PublishedLog* published = nullptr);
  bool write_gnss(const GnssEntry& entry);
  bool write_imu(const ImuEntry& entry);
  bool write_event(uint16_t code, uint16_t data, uint32_t extra = 0);

  // Maintenance
  // Flush stdio and request filesystem sync. Failed logs remain pending;
  // this does not guarantee persistence through abrupt power loss.
  bool sync();
  struct Capacity { uint64_t free = 0, total = 0; };
  bool read_capacity(Capacity& result) const;
  uint32_t free_bytes() const;
  uint32_t total_bytes() const;
  bool is_card_present() const;

  // File system info
  bool list_files();

 private:
  StorageState state_ = StorageState::unmounted;
  bool initialized_ = false;
  bool card_present_ = false;
  bool requires_reboot_ = false;

  struct Slot {
    std::FILE* file = nullptr;
    uint32_t start_ms = 0;
    unsigned suffix = 0;
    StorageLogWriter writer;
  };
  Slot* slot(LogType type);
  bool create_log_impl(LogType type, uint32_t now_ms, unsigned max_suffix);
  template <typename Entry> bool write_record(LogType type, const Entry& entry);
  Slot gnss_log_;
  Slot imu_log_;
  Slot event_log_;
};

}  // namespace motolink
