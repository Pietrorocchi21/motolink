#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
struct SpiDevice {};
using spi_device_handle_t = SpiDevice*;
struct spi_transaction_t {
  std::size_t length = 0, rxlength = 0;
  const void* tx_buffer = nullptr;
  void* rx_buffer = nullptr;
};
constexpr int ESP_OK = 0, configTICK_RATE_HZ = 100;
#define ESP_LOGE(tag, ...) do { (void)(tag); std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); } while (0)
int spi_device_polling_transmit(spi_device_handle_t, spi_transaction_t*);
void esp_rom_delay_us(uint32_t);
void vTaskDelay(uint32_t);
