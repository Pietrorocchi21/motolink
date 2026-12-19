#include "motolink/storage_probe.hpp"

namespace motolink {

const char* write_storage_probe(Storage& storage, uint32_t now_ms) {
  constexpr uint16_t diagnostic_event = 0x7F01;
  constexpr uint32_t diagnostic_marker = 0x54455354;  // "TEST" as a numeric tag
  if (storage.state() != StorageState::mounted) return "storage_not_mounted";
  if (!storage.create_log(LogType::events, now_ms)) return "storage_create_failed";
  const bool written = storage.write_event(diagnostic_event, 0, diagnostic_marker);
  const bool finalized = storage.close_log(LogType::events);
  if (!written) return "storage_write_failed";
  if (!finalized) return "storage_close_failed";
  return nullptr;
}

}  // namespace motolink
