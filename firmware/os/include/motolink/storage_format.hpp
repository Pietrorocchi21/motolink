#pragma once
#include <cstdint>

namespace motolink {

enum class LogType : uint8_t {
  gnss = 0x01,
  imu = 0x02,
  events = 0x03,
  can = 0x04
};

struct LogHeader {
  uint32_t magic;        // V1 numeric marker 0x4D4F544C
  uint16_t version;      // 1
  uint16_t entry_size;   // Size of each entry
  uint32_t entry_count;  // Number of entries
  uint32_t start_time;   // Monotonic uptime in milliseconds, modulo 2^32
  uint32_t end_time;     // Monotonic uptime in milliseconds, modulo 2^32
  uint32_t crc32;        // CRC32 of all entries
} __attribute__((packed));

struct GnssEntry {
  uint32_t timestamp_ms;
  int32_t latitude_e7;
  int32_t longitude_e7;
  int16_t speed_kmh_x10;
  int16_t heading_x10;
  int16_t altitude_m;
  uint8_t fix_quality;
  uint8_t satellites;
  uint8_t hdop_x10;
  uint8_t reserved;
} __attribute__((packed));

struct ImuEntry {
  uint32_t timestamp_ms;
  int16_t ax, ay, az;
  int16_t gx, gy, gz;
  int16_t temperature;
  uint8_t reserved[2];
} __attribute__((packed));

struct EventEntry {
  uint32_t timestamp_ms;
  uint16_t event_code;
  uint16_t event_data;
  uint32_t extra;
} __attribute__((packed));

// Event codes
constexpr uint16_t EVT_BOOT = 0x0001;
constexpr uint16_t EVT_SHUTDOWN = 0x0002;
constexpr uint16_t EVT_GNSS_FIX = 0x0010;
constexpr uint16_t EVT_GNSS_LOST = 0x0011;
constexpr uint16_t EVT_BLE_CONNECT = 0x0020;
constexpr uint16_t EVT_BLE_DISCONNECT = 0x0021;
constexpr uint16_t EVT_IMU_CALIBRATED = 0x0030;
constexpr uint16_t EVT_CAN_MSG = 0x0040;
constexpr uint16_t EVT_ERROR = 0xFFFF;

}  // namespace motolink
