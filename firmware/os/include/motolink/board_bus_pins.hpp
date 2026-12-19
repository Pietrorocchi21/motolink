#pragma once
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

namespace motolink {
namespace board_bus_pins {

// Fixed pin assignments used by the current ESP32-S3 drivers.
constexpr int imu_mosi = 11;
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
#if !CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
#error "N16R8 candidate requires asynchronous GNSS trip recording"
#endif
constexpr int imu_miso = 10;
constexpr int imu_sclk = 9;
#else
constexpr int imu_miso = 13;
constexpr int imu_sclk = 12;
#endif
constexpr int sd_clk = 14;
constexpr int sd_cmd = 13;
constexpr int sd_d0 = 12;

constexpr bool imu_spi_uses_pin(int pin) {
  return pin == imu_mosi || pin == imu_miso || pin == imu_sclk;
}

constexpr bool imu_pins_supported(bool enabled, int chip_select, int interrupt) {
  return !enabled || (chip_select >= 0 && chip_select <= 47 && interrupt >= 0 &&
                      interrupt <= 47 && chip_select != interrupt &&
                      !imu_spi_uses_pin(chip_select) && !imu_spi_uses_pin(interrupt));
}

constexpr bool gnss_imu_pins_supported(bool gnss_enabled, bool imu_enabled,
                                       int gnss_rx, int chip_select, int interrupt) {
  return !(gnss_enabled && imu_enabled &&
           (imu_spi_uses_pin(gnss_rx) || gnss_rx == chip_select || gnss_rx == interrupt));
}

constexpr bool sd_uses_pin(int pin) {
  return pin == sd_clk || pin == sd_cmd || pin == sd_d0;
}

// Only protect the shared resources of these two drivers; other pin
// restrictions and the physical wiring must still be checked separately.
constexpr bool gnss_sd_pins_supported(bool gnss_enabled, bool storage_enabled, int gnss_rx) {
  return !(gnss_enabled && storage_enabled && sd_uses_pin(gnss_rx));
}

constexpr bool profile_supported(bool imu_enabled, bool storage_enabled) {
  return !(imu_enabled && storage_enabled &&
           (sd_uses_pin(imu_mosi) || sd_uses_pin(imu_miso) || sd_uses_pin(imu_sclk)));
}

}  // namespace board_bus_pins
}  // namespace motolink
