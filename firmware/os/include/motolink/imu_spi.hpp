#pragma once

#include <cstdint>
#include "driver/spi_master.h"
#include "motolink/imu.hpp"

namespace motolink {

// Owns the dedicated IMU bus and device. Call only from the board task.
class ImuSpi {
 public:
  ImuSpi() = default;
  ImuSpi(const ImuSpi&) = delete;
  ImuSpi& operator=(const ImuSpi&) = delete;

  struct BeginReport {
    const char* stage = "pin_configuration";
    esp_err_t cleanup = ESP_OK;
  };

  // Optional report preserves the failed stage and cleanup result while
  // the return value stays the original initialization error.
  esp_err_t begin(Imu& imu, std::uint32_t now_ms, int host, int cs, BeginReport* report = nullptr);
  esp_err_t end();

 private:
  spi_host_device_t host_ = SPI2_HOST;
  int cs_ = -1;
  bool owns_bus_ = false;
  spi_device_handle_t handle_ = nullptr;
  Imu* active_ = nullptr;
};

}  // namespace motolink
