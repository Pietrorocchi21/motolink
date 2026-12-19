#pragma once
#include <cstdint>
#include <cstdlib>
#define ESP_ERROR_CHECK(call) do { if ((call) != 0) std::abort(); } while (false)
std::uint32_t esp_get_free_heap_size();
[[noreturn]] void esp_restart();
