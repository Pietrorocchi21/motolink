#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include "../imu_spi_host/driver/spi_master.h"
struct spi_transaction_t {
  std::size_t length = 0, rxlength = 0;
  const void* tx_buffer = nullptr;
  void* rx_buffer = nullptr;
};
constexpr int configTICK_RATE_HZ = 100;
#define ESP_LOGE(tag, ...) do { (void)(tag); std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); } while (0)
int spi_device_polling_transmit(spi_device_handle_t, spi_transaction_t*);
void esp_rom_delay_us(uint32_t);
void vTaskDelay(uint32_t);
