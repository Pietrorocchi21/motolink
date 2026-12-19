#pragma once
#include <cstdint>
constexpr int ESP_MAC_BT = 1;
int esp_read_mac(std::uint8_t*, int);
