#pragma once
#include <cstdint>
using gpio_num_t = int;
enum { GPIO_INTR_DISABLE, GPIO_MODE_OUTPUT, GPIO_MODE_INPUT, GPIO_PULLDOWN_DISABLE,
       GPIO_PULLDOWN_ENABLE, GPIO_PULLUP_DISABLE, GPIO_PULLUP_ENABLE };
struct gpio_config_t { int intr_type, mode; uint64_t pin_bit_mask; int pull_down_en, pull_up_en; };
int gpio_config(const gpio_config_t*);
int gpio_get_level(gpio_num_t);
