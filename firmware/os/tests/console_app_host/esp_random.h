#pragma once
#include <cassert>
#include <cstdlib>
#include <cstring>

// Deterministic host inputs only. Each app_main process models one boot.
inline void esp_fill_random(void* out, std::size_t count) {
  static bool called = false;
  assert(!called && count == 16);
  called = true;
  const char* mode = std::getenv("USB_BOOT_CASE");
  assert(!mode || std::strcmp(mode, "missing"));
  std::memset(out, mode && !std::strcmp(mode, "second") ? 0x42 : 0x31, count);
}
