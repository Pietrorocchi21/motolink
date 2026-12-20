#include "motolink/imu_spi.hpp"
#include <cassert>
#include <cstring>

static SpiDevice device;
static SpiDevice panel;
static bool panel_registered;
static spi_device_handle_t bound;
static bool bus, registered, sensor_ok;
static int bus_error, add_error, remove_error, free_error;
static int remove_calls, free_calls, end_calls;

int spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t* cfg, int dma) {
  assert(host == SPI3_HOST && !bus && dma == SPI_DMA_CH_AUTO);
#ifdef TEST_DEVKITC_V11
  assert(cfg->sclk_io_num == 9 && cfg->miso_io_num == 10 && cfg->mosi_io_num == 11);
#else
  assert(cfg->sclk_io_num == 12 && cfg->miso_io_num == 13 && cfg->mosi_io_num == 11);
#endif
  if (!bus_error) bus = true;
  return bus_error;
}
int spi_bus_add_device(spi_host_device_t host, const spi_device_interface_config_t* cfg,
                       spi_device_handle_t* result) {
  if (host == SPI2_HOST) {
    assert(!panel_registered);
    *result = &panel;
    panel_registered = true;
    return ESP_OK;
  }
  assert(host == SPI3_HOST && bus && !registered);
  assert(cfg->mode == 0 && cfg->clock_speed_hz == 1000000 && cfg->spics_io_num == 5);
  if (!add_error) { *result = &device; registered = true; }
  return add_error;
}
int spi_bus_remove_device(spi_device_handle_t handle) {
  if (handle == &panel) {
    assert(panel_registered);
    panel_registered = false;
    return ESP_OK;
  }
  assert(handle == &device && !bound && registered);
  ++remove_calls;
  if (!remove_error) registered = false;
  return remove_error;
}
int spi_bus_free(spi_host_device_t host) {
  assert(host == SPI3_HOST && bus && !registered);
  ++free_calls;
  if (!free_error) bus = false;
  return free_error;
}

void motolink::imu_set_spi_handle(void* handle) {
  bound = static_cast<spi_device_handle_t>(handle);
}
bool motolink::Imu::begin(uint32_t now) { assert(bound && now == 100); return sensor_ok; }
void motolink::Imu::end() { assert(bound && registered); ++end_calls; }

int main() {
  motolink::Imu imu;
  motolink::ImuSpi spi;
  motolink::ImuSpi::BeginReport report;
  auto at = [&](const char* stage, int cleanup = ESP_OK) {
    assert(std::strcmp(report.stage, stage) == 0 && report.cleanup == cleanup);
  };
  assert(spi.begin(imu, 100, SPI1_HOST, 5, &report) == ESP_ERR_INVALID_ARG);
  at("host_configuration");
  bus_error = 4;
  assert(spi.begin(imu, 100, SPI3_HOST, 5, &report) == 4 && !free_calls);
  at("bus_initialize");
  bus_error = 0;
  add_error = 5;
  assert(spi.begin(imu, 100, SPI3_HOST, 5, &report) == 5 && free_calls == 1 && !bus);
  at("device_add");
  add_error = 0;
  assert(spi.begin(imu, 100, SPI3_HOST, 5, &report) == ESP_FAIL && free_calls == 2 && !bus && !bound);
  at("sensor_initialize");
  // If cleanup itself fails, do not lose the original startup failure, or
  // pretend the bus is available to be acquired again.
  remove_error = 6;
  assert(spi.begin(imu, 100, SPI3_HOST, 5, &report) == ESP_FAIL && registered && !bound);
  at("sensor_initialize", 6);
  assert(spi.begin(imu, 100, SPI3_HOST, 5, &report) == ESP_ERR_INVALID_STATE);
  at("bus_already_owned");
  remove_error = 0;
  assert(spi.end() == ESP_OK && !registered && !bus);
  assert(!end_calls);
  sensor_ok = true;
  assert(spi.begin(imu, 100, SPI3_HOST, 5, &report) == ESP_OK);
  at("ready");
  // Model panel IO deletion on an independently initialized host.
  spi_device_handle_t lcd = nullptr;
  spi_device_interface_config_t cfg{};
  assert(spi_bus_add_device(SPI2_HOST, &cfg, &lcd) == ESP_OK);
  assert(spi_bus_remove_device(lcd) == ESP_OK && !panel_registered);
  assert(registered && bound == &device && bus);
  assert(spi_bus_add_device(SPI2_HOST, &cfg, &lcd) == ESP_OK);
  assert(spi.begin(imu, 100, SPI3_HOST, 5) == ESP_OK);
  assert(spi.begin(imu, 100, SPI3_HOST, 6) == ESP_ERR_INVALID_STATE);
  remove_error = 6;
  assert(spi.end() == 6 && end_calls == 1 && !bound && bus && registered);
  assert(spi.begin(imu, 100, SPI3_HOST, 5) == ESP_ERR_INVALID_STATE);
  remove_error = 0;
  free_error = 7;
  assert(spi.end() == 7 && !registered && bus && end_calls == 1);
  free_error = 0;
  assert(spi.end() == ESP_OK && !bus && spi.end() == ESP_OK);
  assert(panel_registered && spi_bus_remove_device(lcd) == ESP_OK);
  assert(spi.begin(imu, 100, SPI3_HOST, 5) == ESP_OK && spi.end() == ESP_OK);
}
