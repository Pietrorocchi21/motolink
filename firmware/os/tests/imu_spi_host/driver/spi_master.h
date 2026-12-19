#pragma once
using esp_err_t = int;
constexpr int ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_INVALID_STATE = 2, ESP_ERR_INVALID_ARG = 3;
enum spi_host_device_t { SPI1_HOST, SPI2_HOST, SPI3_HOST };
struct SpiDevice {};
using spi_device_handle_t = SpiDevice*;
struct spi_bus_config_t {
  int mosi_io_num, miso_io_num, sclk_io_num, quadwp_io_num, quadhd_io_num, max_transfer_sz, flags;
};
struct spi_device_interface_config_t { int clock_speed_hz, mode, spics_io_num, queue_size; };
constexpr int SPICOMMON_BUSFLAG_MASTER = 1, SPI_DMA_CH_AUTO = 3;
int spi_bus_initialize(spi_host_device_t, const spi_bus_config_t*, int);
int spi_bus_add_device(spi_host_device_t, const spi_device_interface_config_t*, spi_device_handle_t*);
int spi_bus_remove_device(spi_device_handle_t);
int spi_bus_free(spi_host_device_t);
