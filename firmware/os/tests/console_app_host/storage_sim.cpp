// Fake only the SD mount and one publication error. The real Storage writes
// to the temporary local directory; no card, SDK or hardware is touched.
#include "fake_idf.hpp"
#include "sdkconfig.h"
#include "esp_timer.h"
#include <cassert>
#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace {
sdmmc_card_t card{};
}
bool fail_snapshot_rename = false;
bool fail_sd_mount = false;

int esp_vfs_fat_sdmmc_mount(const char* path, sdmmc_host_t*, sdmmc_slot_config_t* slot,
                           esp_vfs_fat_mount_config_t* mount, sdmmc_card_t** out) {
  assert(std::strcmp(path, MOTOLINK_STORAGE_MOUNT_PATH) == 0);
  assert(slot->width == 1 && !mount->format_if_mount_failed);
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
  static unsigned mounts = 0;
  assert(++mounts == 1);
  if (const auto cold = std::getenv("COLD_SD")) {
    extern void hold_mount();
    hold_mount();
    std::fprintf(stderr, "mount released\n");
    if (!std::strcmp(cold, "missing")) return -1;
  }
#endif
  if (fail_sd_mount) return -1;
  *out = &card;
  return ESP_OK;
}
int esp_vfs_fat_sdcard_unmount(const char*, sdmmc_card_t* in) {
  assert(in == &card);
  return ESP_OK;
}
int esp_vfs_fat_info(const char*, uint64_t* total, uint64_t* free) {
  if (std::getenv("TRIP_QUIET")) std::fprintf(stderr, "capacity at %ld\n", static_cast<long>(esp_timer_get_time() / 1000));
#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
  *total = uint64_t{1} << 34;
#else
  *total = 4096;
#endif
  *free = 2048;
  return ESP_OK;
}
const char* esp_err_to_name(int) { return "test error"; }

extern "C" int __real_rename(const char*, const char*);
extern "C" int __wrap_rename(const char* from, const char* to) {
#ifdef TEST_SOAK
  const char* cut = std::getenv("SD_CUT");
  if (cut && !std::strcmp(cut, "before")) std::_Exit(82);
  const char* phase = std::getenv("SD_SPACE");
  if (phase && !std::strcmp(phase, "rename") && std::strstr(to, "/gnss_0_1.bin")) {
    std::fprintf(stderr, "ENOSPC rename\n");
    errno = ENOSPC;
    return -1;
  }
#endif
  if (!fail_snapshot_rename) {
    const int result = __real_rename(from, to);
#ifdef TEST_SOAK
    if (!result && cut && !std::strcmp(cut, "after")) std::_Exit(83);
#endif
#ifdef TEST_SD_NAV
    if (result == 0) std::fprintf(stderr, "published\n");
#endif
    return result;
  }
  fail_snapshot_rename = false;
  errno = EIO;
  return -1;
}
