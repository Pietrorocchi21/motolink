#pragma once
#include <cstdint>
enum { LEDC_LOW_SPEED_MODE, LEDC_TIMER_8_BIT, LEDC_TIMER_0, LEDC_CHANNEL_0, LEDC_INTR_DISABLE };
struct ledc_timer_config_t { int speed_mode, duty_resolution, timer_num, freq_hz; };
struct ledc_channel_config_t { int gpio_num, speed_mode, channel, intr_type, timer_sel; uint32_t duty; int hpoint; };
int ledc_timer_config(const ledc_timer_config_t*);
int ledc_channel_config(const ledc_channel_config_t*);
int ledc_set_duty(int, int, uint32_t);
int ledc_update_duty(int, int);
int ledc_stop(int, int, uint32_t);
