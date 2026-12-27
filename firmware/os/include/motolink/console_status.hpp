#pragma once

#include <cstdio>
#include "motolink/ble.hpp"
#include "motolink/core.hpp"

namespace motolink {

inline const char* console_ble_state(BleState ble) {
  const char* ble_status = "off";
  switch (ble) {
    case BleState::starting: ble_status = "starting"; break;
    case BleState::advertising: ble_status = "advertising"; break;
    case BleState::connected: ble_status = "connected"; break;
    case BleState::pairing: ble_status = "pairing"; break;
    case BleState::failed: ble_status = "failed"; break;
    case BleState::off: break;
  }
  return ble_status;
}

// Console protocol 1: retain field names, value types and line framing.
inline void write_console_status(std::FILE* stream, const Status& status,
    std::uint32_t heap_free, bool gnss_enabled, bool fix, bool imu_active,
    BleState ble, bool storage_mounted, bool can_running,
    const std::uint8_t (&mac)[6]) {
  const char* ble_status = console_ble_state(ble);
  std::fprintf(stream, "{\"state\":%u,\"fault\":%u,\"uptime_ms\":%lu,"
              "\"heap_free\":%lu,\"gnss_enabled\":%s,\"fix\":%s,"
              "\"imu\":\"%s\",\"ble\":\"%s\",\"storage\":\"%s\",\"can\":\"%s\","
              "\"mac\":\"%02X%02X%02X%02X%02X%02X\"}\n",
              static_cast<unsigned>(status.state), static_cast<unsigned>(status.fault_code),
              static_cast<unsigned long>(status.uptime_ms), static_cast<unsigned long>(heap_free),
              gnss_enabled ? "true" : "false", fix ? "true" : "false",
              imu_active ? "active" : "off", ble_status,
              storage_mounted ? "mounted" : "off", can_running ? "running" : "off",
              static_cast<unsigned>(mac[0]), static_cast<unsigned>(mac[1]),
              static_cast<unsigned>(mac[2]), static_cast<unsigned>(mac[3]),
              static_cast<unsigned>(mac[4]), static_cast<unsigned>(mac[5]));
}

}  // namespace motolink
