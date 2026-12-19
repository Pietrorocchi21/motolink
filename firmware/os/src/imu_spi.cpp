#include "motolink/imu_spi.hpp"
#include "motolink/board_bus_pins.hpp"

namespace motolink {

esp_err_t ImuSpi::begin(Imu& imu, std::uint32_t now_ms, int host, int cs, BeginReport* report) {
  if (report) *report = BeginReport{};
  const auto stage = [report](const char* name) { if (report) report->stage = name; };
  const auto unwind = [&]() {
    const auto cleanup = end();
    if (report) report->cleanup = cleanup;
  };
  if (owns_bus_) {
    const bool same = active_ == &imu && host_ == host && cs_ == cs;
    stage(same ? "ready" : "bus_already_owned");
    return same ? ESP_OK : ESP_ERR_INVALID_STATE;
  }
  stage("host_configuration");
  if (host != SPI2_HOST && host != SPI3_HOST) return ESP_ERR_INVALID_ARG;
  host_ = static_cast<spi_host_device_t>(host);
  spi_bus_config_t bus{};
  bus.mosi_io_num = board_bus_pins::imu_mosi;
  bus.miso_io_num = board_bus_pins::imu_miso;
  bus.sclk_io_num = board_bus_pins::imu_sclk;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = 4096;
  bus.flags = SPICOMMON_BUSFLAG_MASTER;
  stage("bus_initialize");
  auto error = spi_bus_initialize(host_, &bus, SPI_DMA_CH_AUTO);
  if (error != ESP_OK) return error;
  owns_bus_ = true;

  spi_device_interface_config_t config{};
  config.clock_speed_hz = 1000000;
  config.mode = 0;
  config.spics_io_num = cs;
  config.queue_size = 4;
  spi_device_handle_t handle = nullptr;
  stage("device_add");
  error = spi_bus_add_device(host_, &config, &handle);
  if (error != ESP_OK) {
    unwind();
    return error;
  }

  handle_ = handle;
  imu_set_spi_handle(handle_);
  stage("sensor_initialize");
  if (!imu.begin(now_ms)) {
    unwind();
    return ESP_FAIL;
  }
  cs_ = cs;
  active_ = &imu;
  stage("ready");
  return ESP_OK;
}

esp_err_t ImuSpi::end() {
  if (active_) {
    active_->end();  // Sensor still has its working SPI handle here.
    active_ = nullptr;
  }
  if (handle_) {
    imu_set_spi_handle(nullptr);
    const auto error = spi_bus_remove_device(handle_);
    if (error != ESP_OK) return error;
    handle_ = nullptr;
  }
  if (owns_bus_) {
    const auto error = spi_bus_free(host_);
    if (error != ESP_OK) return error;
    owns_bus_ = false;
  }
  return ESP_OK;
}

}  // namespace motolink
