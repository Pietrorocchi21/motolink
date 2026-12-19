#pragma once
#include <cstddef>
#include <cstdint>
#define MALLOC_CAP_INTERNAL (1u << 11)
#define MALLOC_CAP_8BIT (1u << 2)
std::size_t heap_caps_get_minimum_free_size(std::uint32_t caps);
