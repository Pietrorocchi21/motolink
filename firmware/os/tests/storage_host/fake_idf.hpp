#pragma once
#include <cstdint>
using esp_err_t = int;
using gpio_num_t = int;
constexpr esp_err_t ESP_OK = 0;
constexpr int GPIO_NUM_NC = -1;
struct sdmmc_host_t { int slot; };
struct sdmmc_slot_config_t { int width, clk, cmd, d0, d1, d2, d3, cd, wp; };
#define SDMMC_HOST_DEFAULT() sdmmc_host_t{}
#define SDMMC_SLOT_CONFIG_DEFAULT() sdmmc_slot_config_t{}
struct sdmmc_card_t { struct { unsigned capacity; } csd; };
struct esp_vfs_fat_mount_config_t { bool format_if_mount_failed; int max_files; unsigned allocation_unit_size; };
int esp_vfs_fat_sdmmc_mount(const char*, sdmmc_host_t*, sdmmc_slot_config_t*,
                            esp_vfs_fat_mount_config_t*, sdmmc_card_t**);
int esp_vfs_fat_sdcard_unmount(const char*, sdmmc_card_t*);
int esp_vfs_fat_info(const char*, uint64_t*, uint64_t*);
int64_t esp_timer_get_time();
const char* esp_err_to_name(int value);
