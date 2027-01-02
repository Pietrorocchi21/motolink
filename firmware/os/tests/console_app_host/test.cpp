// Run the ESP-IDF entry point on the host. SDK and hardware calls are fakes;
// the main loop, command handlers, formatting, and readiness are production code.
#include <cassert>
#ifdef TEST_PANEL_FRAME
#include "motolink/bench_imu_timing.hpp"
#endif
#include <cerrno>
#ifdef TEST_SOAK
#include <unistd.h>
#ifdef MEMORY_CYCLES
extern "C" size_t __sanitizer_get_current_allocated_bytes();
#endif
#endif
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include "driver/uart.h"
#include "esp_app_desc.h"
#include "esp_mac.h"
#include "motolink/board.hpp"
#include "freertos/task.h"
#ifdef OMNIRIQ_TEST_GNSS_ACTIVE
#include "motolink/gnss_uart.hpp"
#endif

#ifdef OMNIRIQ_TEST_GNSS_SD
#include <dirent.h>
#if defined(TEST_SD_BLE) && defined(TEST_NAV_LINK)
// ESP-IDF 5.4.1 FatFS reports FR_NO_PATH for a regular file, mapped to ENOENT.
extern "C" DIR* __real_opendir(const char*);
extern "C" DIR* __wrap_opendir(const char* path) {
  DIR* dir = __real_opendir(path);
  if (!dir && errno == ENOTDIR && !std::strcmp(path, MOTOLINK_STORAGE_MOUNT_PATH "/logs")) errno = ENOENT;
  return dir;
}
#endif
extern bool fail_snapshot_rename;
static inline bool ble_boot_failure() {
  return std::getenv("BOOT_NVS_FAIL") || std::getenv("BOOT_BLE_FAIL");
}
#endif

#ifdef TEST_NAV_LINK
#include "esp_heap_caps.h"
void subscribe_demo_peer();
#endif
#ifdef TEST_SD_BLE
void reconnect_during_append(uint32_t now);
void subscribe_demo_peer();
#endif
namespace {
struct Read { const char* bytes; int length; };
template <std::size_t N>
constexpr Read bytes(const char (&value)[N]) {
  return {value, static_cast<int>(N - 1)};
}
#ifdef OMNIRIQ_TEST_IMU
constexpr Read imu_status = bytes("IMU\nIMU_HEALTH\nIMU_POLL_STATS\nIMU_STATS\nIMU_POLL_STATS\n");
const Read input[] = {
    bytes("BENCH_INFO\nSTATUS\nDISPLAY_STATUS\nIMU\nIMU_HEALTH\nIMU_NOTIFY_STATS\n"), bytes("STATUS\n"),
    bytes("STATUS\n"), bytes(""), bytes(""), bytes(""), bytes(""),
    bytes(""), bytes(""), bytes(""), bytes("IMU_STATS\nIMU_POLL_STATS\n"),
    bytes("STATUS\nIMU\nIMU_HEALTH\nIMU_STATS\nIMU_POLL_STATS\n"), bytes("STATUS\nDISPLAY_STATUS\n"),
    bytes("STATUS\n"), bytes("STATUS\nPING\n"),
    bytes(""), imu_status, bytes(""), imu_status, bytes(""), imu_status,
    bytes(""), imu_status, bytes(""), imu_status, bytes(""),
    bytes("IMU\nIMU_HEALTH\nIMU_POLL_STATS\nIMU_STATS\nIMU_POLL_STATS\nIMU_NOTIFY_STATS\n"),
};
unsigned sampled = 0;
#ifndef TEST_NAV_LINK
unsigned notify_attempts = 0;
#endif
#ifdef OMNIRIQ_TEST_GNSS_IMU
motolink::GnssUart gps_uart{motolink::GnssUart::ResumePolicy::monitor_discontinuities};
bool joint_fifo_overflow = false;
bool gps_installed = false;
std::size_t next_gps_read = 0;
Read joint_gps(std::size_t tick) {
#ifdef TEST_NAV_LINK
  if (std::getenv("NAV_STREAM") && tick >= 8 && tick < 17) {
    static char sentence[80];
    char body[64];
    std::snprintf(body, sizeof(body), "GNRMC,120000.%02u,A,0000.030,N,00000.000,E,1,0,230324", unsigned(tick - 8));
    unsigned checksum = 0;
    for (const char* c = body; *c; ++c) checksum ^= *c;
    std::snprintf(sentence, sizeof(sentence), "$%s*%02X\r\n", body, checksum);
    return bytes(sentence);
  }
  if (tick == 8) return bytes("$GNRMC,120000,A,0000.030,N,00000.000,E,1,0,230324*06\r\n");
  if (tick == 17 && !std::getenv("NAV_SILENCE")) return bytes("$GNRMC,,V,,,,,,,,,,N*4D\r\n");
  return bytes("");
#else
  switch (tick) {
    case 8: return bytes("$GPRMC,101530,A,1200.000,S,17900.000,E,0,0,131226*0F\r\n");
    case 9:
      joint_fifo_overflow = true; // During read: the bytes must not renew the fix.
      return bytes("$GPRMC,101533,A,1400.000,S,17900.000,E,3,0,131226*09\r\n$GPGGA,101533,1400.000,S,17900.000,E,1,09,1.1,100,M*15\r\n");
    case 21: return bytes("$GPRMC,101536,A,1300.000,S,17900.000,E,2,0,131226*0A\r\n");
    case 25: return bytes("$GPGGA,101536,1300.000,S,17900.000,E,1,09,1.1,100,M*17\r\n");
    default: return bytes("");
  }
#endif
}
#endif
#elif defined(OMNIRIQ_TEST_GNSS_ACTIVE)
#ifdef OMNIRIQ_TEST_GNSS_SD
constexpr Read capture = bytes("GNSS_SD_CAPTURE\n");
const Read input[] = {
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
    bytes("NAV_REPLAY\nNAV_REPLAY ARROW\nNAV_REPLAY MINIMAP\nNAV_REPLAY OTHER\nGNSS_TIME\nGNSS_TRIP_READY\nGNSS_SD_CAPTURE\n"),
#else
    capture,
#endif
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
    bytes("BENCH_INFO\nBENCH_STACK\nDTC_REPLAY\nNAV_RASTER\n"), bytes("GNSS_TIME\nGNSS_SD_CAPTURE\n"),
    bytes("GNSS_TIME\nGNSS_SD_"), bytes("CAPTURE\r\n"), capture,
    bytes("GNSS_TIME\nGNSS_SD_CAPTURE\n"), capture, capture, capture,
    bytes("GNSS_TIME\nGNSS_SD_CAPTURE\n"),
#else
    bytes(""), capture, bytes("GNSS_SD_"), bytes("CAPTURE\r\n"), capture,
    capture, capture, capture, capture, capture,
#endif
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
    bytes("GNSS_TRIP_START\nGNSS_TRIP_DISPLAY\nNAV_RASTER\n"),
    bytes("GNSS_TRIP_READY\nGNSS_TRIP_START\nGNSS_SD_CAPTURE\n"),
    bytes("GNSS_TRIP_DISPLAY\n"), bytes("GNSS_TRIP_DISPLAY\n"),
    bytes("GNSS_TRIP_DISPLAY\nGNSS_TRIP_STOP\nGNSS_TRIP_DISPLAY\n"),
    bytes("GNSS_TRIP_DISPLAY\nGNSS_TRIP_STOP\n"),
    bytes("GNSS_TRIP_START\nGNSS_TRIP_STOP\n"),
    bytes("STORAGE_INFO\nSTORAGE_CAPACITY\nGNSS_TRIP_DISPLAY\nBENCH_STACK\n"), bytes(""),
#else
    bytes("GNSS_TRIP_START\n"), bytes("GNSS_TRIP_START\nGNSS_SD_CAPTURE\n"),
    bytes(""), bytes(""), bytes("GNSS_TRIP_STOP\n"), bytes("GNSS_TRIP_STOP\n"),
    bytes("GNSS_TRIP_START\nGNSS_TRIP_STOP\n"),
#endif
};
const Read gnss_input[] = {
    bytes(""),
    bytes("$GPRMC,101530,A,120"),
    bytes("0.000,S,17900.000,E,20,45.25,131226*25\r\n"),
    bytes("$GPGGA,101530,1200.000,S,17900.000,E,2,08,0.9,-12.5,M*1F\r\n"),
    bytes(""), bytes(""), bytes(""),
    bytes("$GPRMC,101537,A,1200.000,S,17900.000,E,0,45.25,131226*10\r\n" "$GPGGA,101537,1200.000,S,17900.000,E,1,09,1.1,100,M*17\r\n"),
    bytes(""),
    bytes("$GPRMC,101539,A,1200.000,S,17900.000,E,0,45.25,131226*1E\r\n" "$GPGGA,101539,1200.000,S,17900.000,E,1,09,1.1,100,M*19\r\n"),
    bytes("$GNRMC,101540,V,,,,,,,131226,,,N*49\r\n"),
    bytes("$GPRMC,101541,A,1200.000,S,17900.000,E,1,45.25,131226*10\r\n" "$GPGGA,101541,1200.000,S,17900.000,E,1,09,1.1,100,M*16\r\n"),
    bytes("$GPRMC,101542,A,1200.000,S,17900.000,E,2,45.25,131226*10\r\n" "$GPGGA,101542,1200.000,S,17900.000,E,1,09,1.1,100,M*15\r\n"),
    bytes("$GNRMC,101543,V,,,,,,,131226,,,N*4A\r\n"),
    bytes("$GPRMC,101544,A,1200.000,S,17900.000,E,3,45.25,131226*17\r\n" "$GPGGA,101544,1200.000,S,17900.000,E,1,09,1.1,100,M*13\r\n"),
    bytes("$GPRMC,101545,A,1200.000,S,17900.000,E,4,45.25,131226*11\r\n" "$GPGGA,101545,1200.000,S,17900.000,E,1,09,1.1,100,M*12\r\n"),
    bytes(""), bytes(""),
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
    bytes(""), bytes(""),
#endif
};
#else
constexpr Read gnss_query = bytes("GNSS_STATS\nGNSS\nDISPLAY_STATUS\n");
const Read input[] = {
    gnss_query, gnss_query, gnss_query, gnss_query,
    gnss_query, gnss_query, gnss_query, gnss_query,
};
const Read gnss_input[] = {
    bytes("$GPRMC,101530,A,12"),
    bytes("00.000,S,17900.000,E,0,0,131226*0F\r\n"),
    bytes("$GNRMC,101530.000,A,1200.010,S,17900.000,E,4,0,131226*0A\r\n"),
    bytes("$GPRMC,101533,"),
    {nullptr, -1},
    bytes(""),
    bytes("$GNRMC,101535,V,,,,,,,131226,,,N*4B\r\n"),
    bytes("$GNRMC,101536,A,1300.000,S,17900.000,E,2,0,131226*14\r\n"),
};
#endif
static_assert(sizeof(input) / sizeof(*input) == sizeof(gnss_input) / sizeof(*gnss_input), "one UART script step per loop");
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
motolink::GnssUart gps_uart{motolink::GnssUart::ResumePolicy::monitor_discontinuities};
#else
motolink::GnssUart gps_uart;
#endif
bool gps_installed = false;
std::size_t next_gps_read = 0;
#else
const Read input[] = {
    bytes("PI"), bytes(""), bytes("NG\r"), bytes("\nSTATUS\n"),
    bytes("LED 5"), {nullptr, -1}, bytes("\r\nPING\n"),
    bytes("LED\0 3\n"), bytes("GNSS_STATS\nDISPLAY_STATUS\nVERSION\nBENCH_STACK\nBENCH_INFO\nIMU_HEALTH\n"),
    bytes("LED 5"), bytes("\r\nPING\n"),
};
#endif
#ifdef TEST_TRIP_MARK
constexpr unsigned read_count = 34;
#elif defined(TEST_SOAK)
constexpr unsigned read_count = 120;
#elif defined(TEST_PANEL_FRAME)
constexpr unsigned read_count = 122;
#elif CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
constexpr unsigned read_count = 28;
#else
constexpr auto read_count = sizeof(input) / sizeof(*input);
#endif
std::size_t next_read = 0;
unsigned delays = 0;
unsigned resets = 0;
enum class UartSetup { normal, owned, config_error, install_error };
UartSetup uart_setup = UartSetup::normal;
unsigned config_calls = 0;
unsigned install_calls = 0;
bool test_console_loss = false;
unsigned console_events = 0;
uart_event_type_t console_event_type = UART_DATA;
struct Done {};
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
bool test_restart_guard = false;
bool test_trip_overflow = false;
bool test_capacity_age = false;
bool test_batch_loss = false;
// Ten complete fixes before the first worker step: eight can queue and
// two must be refused. Then hold STOP long enough for drain and publication.
#ifdef TEST_TRIP_MARK
constexpr unsigned overflow_first = 1, overflow_last = 33, overflow_stop = 12;
#elif defined(TEST_SOAK)
constexpr unsigned overflow_first = 1, overflow_last = 108, overflow_stop = 109;
#elif defined(TEST_SD_NAV)
constexpr unsigned overflow_first = 1, overflow_last = 5, overflow_stop = 6;
#elif defined(TEST_SD_BLE)
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
constexpr unsigned overflow_first = 1, overflow_last = read_count - 4, overflow_stop = 16;
#else
constexpr unsigned overflow_first = 1, overflow_last = 8, overflow_stop = 9;
#endif
#else
constexpr unsigned overflow_first = 1, overflow_last = 10, overflow_stop = 11;
#endif
static_assert(read_count >= 20, "overflow fixture needs time to observe the result");
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
static bool trip_case(const char* name) {
  const auto* mode = std::getenv("TRIP_CASE");
  return mode && !std::strcmp(mode, name);
}
#endif
Read overflow_console(std::size_t tick) {
  if (tick == 9 && std::getenv("FIX_EXPIRES_DURING_READ"))
    return bytes("DISPLAY_STATUS\nGNSS_TIME\nGNSS_QUALITY\n"
                 "BENCH_IMU_GROUP\nGNSS_TIME\nGNSS_QUALITY\nDISPLAY_STATUS\nGNSS_TRIP_STOP\nGNSS_TRIP_DISPLAY\n");
  if (std::getenv("CUT_STOP")) {
    if (tick == 3) {
      console_events = 1;
      console_event_type = UART_FIFO_OVF;
      return bytes("BAD_");
    }
    if (tick == 4) return bytes("");
    if (tick == 5) return bytes("GNSS_TRIP_STOP\r\nPING\n");
  }
#if CONFIG_MOTOLINK_N16R8_CANDIDATE && !CONFIG_MOTOLINK_BLE_ENABLED
  if (tick == 2) return bytes("BENCH_MODULES\n");
#endif
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  if (std::getenv("TRIP_DEMO")) {
    if (tick == 16 || tick == 18) return bytes("");
    if (tick == 26) return bytes("GNSS_TRIP_STOP\n");
  }
  if (trip_case("reload")) {
    if (tick == 14) return bytes("GNSS_TRIP_STOP\n");
    if (tick == 18) return bytes("");
    if (tick == 16) return bytes("GPX_LOAD 3 LEFT 1\n");
    if (tick == 23) return bytes("GNSS_TRIP_START\n");
    if (tick == 25) return bytes("GNSS_TRIP_STOP\n");
  }
  if (tick == 9 && std::getenv("SAME_VIEW")) return bytes("NAV_VIEW MINIMAP\n");
  switch (tick) {
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
#ifdef TEST_PANEL_FRAME
    case 14: case 26: return bytes("IMU_TIMING\n");
#endif
    case 8: case 22: case 34: return bytes("BENCH_LCD\n");
    case 0: case 13: case 27: return bytes("BENCH_BOOT\nBENCH_INFO\nBENCH_STACK\nBENCH_STACK_SD\nBENCH_STACK_LCD\nBENCH_BOOT\n");
#else
    case 0: case 13: case 27: return bytes("BENCH_BOOT\nBENCH_INFO\nBENCH_STACK\nBENCH_STACK_SD\nBENCH_BOOT\n");
#endif
    case 2: case 12: return bytes("GPX_LOAD 3 LEFT\n");
    case 4: case 6: return bytes("GNSS\n");
    case 10: return bytes("GNSS_TRIP_START\n");
    case 18:
      // Replace only the disposable fixture after the trip has closed.
      assert(std::rename(MOTOLINK_STORAGE_MOUNT_PATH "/bad.gpx",
                         MOTOLINK_STORAGE_MOUNT_PATH "/DEMO.GPX") == 0);
      return bytes("GPX_LOAD 3 LEFT\n");
    case overflow_stop: return bytes("GNSS_TRIP_STOP\n");
    default: return bytes("");
  }
#endif
#ifdef TEST_TRIP_MARK
  if (std::getenv("MARK_EMPTY")) {
    if (tick == 1) return bytes("GNSS_TRIP_STOP\n");
    if (tick == overflow_stop) return bytes("");
  }
  if (tick == 24) return bytes("GNSS_TRIP_DISPLAY\nGNSS_TRIP_START\nGNSS_TRIP_DISPLAY\n");
  if (tick == 28) return bytes("GNSS_TRIP_STOP\n");
  if (tick == 33) return bytes("GNSS_TRIP_DISPLAY\n");
#endif
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH
  if (std::getenv("BUTTON_VIEW")) return tick ? bytes("") : bytes("GPX_LOAD 3 LEFT\n");
  if (std::getenv("USB_VIEW")) {
    switch (tick) {
      case 0: return bytes("GPX_LOAD 3 LEFT\n");
      case 8: case 13: return bytes("NAV_VIEW MINIMAP\n");
      case 9: return bytes("NAV_VIEW MINIMAP\nNAV_VIEW ARROW extra\n");
      case 10: return bytes("NAV_VIEW ARROW\n");
      default: return bytes("");
    }
  }
  if (const char* listing = std::getenv("GPX_LIST_TEST")) {
    if (!std::strcmp(listing, "active")) {
      if (!tick) return bytes("GPX_LOAD 3 LEFT 1\n");
      if (tick == 8) return bytes("GPX_LIST\n");
      return bytes("");
    }
    switch (tick) {
      case 0: return bytes("GPX_LIST\nGPX_LOAD 3 LEFT 1\nGNSS_TRIP_START\n");
      case 16: return bytes("GPX_LOAD 3 LEFT 1\n");
      case 23: return bytes("GPX_LOAD 3 LEFT 2\n");
      case 27: return bytes("GNSS_TRIP_START\nGPX_LIST\n");
      default: return bytes("");
    }
  }
  if (std::getenv("GPX_SLOTS")) {
    switch (tick) {
      case 0: return bytes("GPX_LOAD 3 LEFT\nGPX_LOAD 3 LEFT 1\n");
      case 8: return bytes("GPX_LOAD 3 LEFT 1\n");
      case 15: return bytes("GPX_LOAD 3 LEFT 2\n");
      case 17: return bytes("GPX_LOAD 3 LEFT 9\n");
      case 19: return bytes("GPX_LOAD 3 LEFT 0\nGPX_LOAD 3 LEFT 10\nGPX_LOAD 3 LEFT ../x\n");
      case 20: return bytes("GPX_LOAD 3 LEFT\n");
      default: return bytes("");
    }
  }
  if (std::getenv("TRIP_LIST")) {
    if (!std::strcmp(std::getenv("TRIP_LIST"), "denied") || !std::strcmp(std::getenv("TRIP_LIST"), "disk"))
      return tick == 0 || tick == 12 ? bytes("GNSS_TRIP_LIST\n") : bytes("");
    if (!std::strcmp(std::getenv("TRIP_LIST"), "distance"))
      return tick ? bytes("") : bytes("GNSS_TRIP_LIST DETAIL 1000 DISTANCE\n");
    if (!std::strcmp(std::getenv("TRIP_LIST"), "time")) {
      if (!tick) return bytes("GNSS_TRIP_LIST DETAIL 0\nGNSS_TRIP_LIST DETAIL 2147483648\n");
      if (tick == 1) return bytes("GNSS_TRIP_LIST DETAIL 1000\nGNSS_TRIP_START\n");
      return bytes("");
    }
    if (!tick && !std::strcmp(std::getenv("TRIP_LIST"), "detail"))
      return bytes("GNSS_TRIP_LIST DETAIL\nGNSS_TRIP_START\nGPX_LOAD 3 LEFT\n");
    if (!tick) return bytes("GNSS_TRIP_LIST\nGNSS_TRIP_START\nGPX_LOAD 3 LEFT\n");
    if (tick == 15) return bytes("GNSS_TRIP_START\nGNSS_TRIP_LIST\n");
    if (tick == 19) return bytes("GNSS_TRIP_STOP\n");
    return bytes("");
  }
  if (const auto moving = std::getenv("GPX_MOVING")) {
    if (std::strcmp(moving, "load")) return bytes("");
    if (tick == 5) return bytes("GPX_LOAD 3 LEFT\n");
    if (tick == 13) return bytes("GPX_LOAD 3 LEFT\n");
    if (tick == 21) return bytes("GNSS_TRIP_START\n");
    if (tick == 25) return bytes("GNSS_TRIP_STOP\n");
    return bytes("");
  }
  if (std::getenv("BENCH_COPY"))
    return tick == 0 || tick == 8 || tick == 12 ? bytes("GPX_LOAD 3 LEFT\n") : bytes("");
  if (std::getenv("GPX_FAULT")) {
    if (std::getenv("GPX_RESOURCES")) {
      if (tick == 13) return bytes("");
      if (tick == 14) return bytes("GNSS_TRIP_START\n");
      if (tick == 15) return bytes("GPX_LOAD 3 LEFT\n");
    }
    switch (tick) {
      case 0: case 8: case 10: case 12: case 19: return bytes("GPX_LOAD 3 LEFT\n");
      case 13: return bytes("GNSS_TRIP_START\n");
      case 17: return bytes("GNSS_TRIP_STOP\n");
      default: return bytes("");
    }
  }
  if (!tick && std::getenv("GPX_COMMAND_CHECK"))
    return bytes("GPX_LOAD 3 LEFT 4 RIGHT\nGPX_LOAD 3 LEFT\n");
  if (!tick && std::getenv("LOAD_BUSY")) return bytes("GNSS_TRIP_START\nGPX_LOAD 3 LEFT\n");
  if (!std::getenv("LOAD_BUSY"))
    return tick == 0 || tick == 1 ? bytes("GPX_LOAD 3 LEFT\n") : bytes("");
#endif
#if defined(TEST_SD_BLE) && defined(TEST_NAV_LINK)
  if (const auto cold = std::getenv("COLD_SD")) {
    if (!tick || tick == 6) return bytes("BENCH_MODULES\nGNSS_TRIP_READY\nGNSS_TRIP_START\nGNSS_TRIP_DISPLAY\n");
    if (tick == 2 || tick == 5) return bytes("BENCH_MODULES\nGNSS_STATS\nGNSS_TRIP_READY\n");
    if (tick == 10) {
      if (!std::strcmp(cold, "finalize")) fail_snapshot_rename = true;
      return bytes("GNSS_TRIP_STOP\n");
    }
    if (tick == 13 || tick == read_count - 1) return bytes("GNSS_TRIP_READY\nGNSS_TRIP_DISPLAY\n");
    return bytes("");
  }
  if (std::getenv("GNSS_PROBE")) {
    if (!tick) return bytes("BENCH_MODULES\nGNSS_RX\nGNSS_STATS\nGNSS_QUALITY\nGNSS_TRIP_START\n");
    if (tick <= 5) return bytes("BENCH_MODULES\nGNSS_RX\nGNSS_STATS\nGNSS_QUALITY\n");
    if (std::getenv("VOID_PAIR") && tick >= 6 && tick <= 8)
      return bytes("GNSS_QUALITY\nGNSS_STATS\nGNSS_TIME\n");
    if (tick == 6 || tick == 7 || tick == 11) return bytes("GNSS_QUALITY\nGNSS_STATS\n");
    if (tick == 9 && !std::getenv("UART1_FAIL")) return bytes("GNSS_TRIP_STOP\n");
    if (tick == 12) return bytes("IMU_STATS\n");
    return bytes("");
  }
  if (std::getenv("MIXED_IMU") && (tick == 2 || tick == 11))
    return bytes("BENCH_INFO\nIMU_POLL_STATS\nIMU_STATS\nIMU_NOTIFY_STATS\nIMU_POLL_STATS\n");
  if (std::getenv("IMU_GAP") && (tick == 2 || tick == 4 || tick == 8 || tick == 11))
    return bytes("STATUS\nIMU\nIMU_POLL_STATS\nIMU_STATS\nIMU_POLL_STATS\nIMU_HEALTH\n");
  if (ble_boot_failure() && tick == 2) return bytes("BENCH_MODULES\n");
  if (std::getenv("BOOT_IMU_FAIL") && tick == 2) return bytes("BENCH_MODULES\nBENCH_INFO\nSTATUS\nIMU\nIMU_STATS\n");
#ifdef TEST_SOAK
#ifdef MEMORY_CYCLES
  if (std::getenv("MULTI_TRIP")) {
    if (tick == 18 || tick == 46 || tick == 74) return bytes("GNSS_TRIP_STOP\n");
    if (tick == 27 || tick == 58 || tick == 83) return bytes("GNSS_TRIP_START\n");
    if (tick == 25 || tick == 54 || tick == 81 || tick == 117) {
      std::fprintf(stderr, "live_bytes %zu\n", __sanitizer_get_current_allocated_bytes());
      return bytes("GNSS_TRIP_DISPLAY\n");
    }
  }
#endif
  if (tick == 6 && std::getenv("DETOUR")) return bytes("NAV_REPLAY MINIMAP\n");
  if (std::getenv("USB_TIMELINE")) {
    if (tick == 0) return bytes("BENCH_BOOT\nGNSS_TRIP_START\nBENCH_BOOT\n");
    if (std::getenv("SPLIT_STOP")) {
      if (tick == 109) return bytes("BENCH_BOOT\nGNSS_TRIP_STOP\n");
      if (tick == 118) return bytes("BENCH_BOOT\n");
    }
    if (tick == 109) return bytes("BENCH_BOOT\nGNSS_TRIP_STOP\nBENCH_BOOT\n");
    if (tick == 119) return bytes("BENCH_BOOT\n");
    if (tick == 31 || tick == 32 || tick == 33 || tick == 34 ||
        tick == 49 || tick == 50 || tick == 51 || tick == 56 || tick == 59 || tick == 60)
      return bytes("BENCH_BOOT\nIMU_HEALTH\nGNSS_TIME\nBENCH_BOOT\n");
    return bytes("");
  }
  if (std::getenv("USB_SUMMARY")) {
    if (std::getenv("PROBE_AGE") && (tick == 24 || tick == 33))
      return bytes("BENCH_BOOT\nBENCH_INFO\nBENCH_IMU_GROUP\nBENCH_STACK\nBENCH_BOOT\nIMU\nIMU_HEALTH\nBENCH_MODULES\n");
    if (tick == 24 || tick == 33 || tick == 41)
      return bytes("BENCH_BOOT\nBENCH_INFO\nBENCH_IMU_GROUP\nBENCH_STACK\nBENCH_BOOT\n");
    if (tick == 31) return bytes("BENCH_BOOT\nBENCH_INFO\nBENCH_IMU_GROUP\nBENCH_BOOT\n");
    return bytes("");
  }
  if (std::getenv("USB_IMU_CYCLE") && (tick == 24 || tick == 31 || tick == 33 || tick == 41))
    return bytes("BENCH_BOOT\nBENCH_INFO\nIMU_POLL_STATS\nIMU_STATS\nIMU_NOTIFY_STATS\nIMU_POLL_STATS\nBENCH_BOOT\n");
  if (std::getenv("CAPTURE_MEMORY")) {
    if (std::getenv("USB_BOOT_CASE")) {
      if (!tick) return bytes("BENCH_BOOT\nBENCH_INFO\nBENCH_STACK\nBENCH_BOOT\nGNSS_TRIP_START\n");
      if (tick == 40 || tick == read_count - 1)
        return bytes("BENCH_BOOT\nBENCH_INFO\nBENCH_STACK\nBENCH_BOOT\n");
    }
    if (!tick) return bytes("BENCH_INFO\nSTATUS\nBENCH_STACK\nGNSS_TRIP_START\n");
    if (tick == 40 || tick == read_count - 1) return bytes("BENCH_INFO\nSTATUS\nBENCH_STACK\n");
  }
  if (std::getenv("BOOT_IDLE")) return tick == 0 ? bytes("GNSS_TIME\nGNSS_TRIP_READY\nGNSS_TRIP_DISPLAY\n") : bytes("");
  if (tick == 0 && std::getenv("BOOT_START")) return bytes("GNSS_TIME\nBENCH_STACK\nGNSS_TRIP_START\n");
  if (std::getenv("SD_RESTART") || std::getenv("SD_SPACE")) {
    if (tick == 20) return bytes("GNSS_TRIP_STOP\nGNSS_TRIP_DISPLAY\n");
    if (tick == 38) return bytes("GNSS_TRIP_DISPLAY\nGNSS_TRIP_START\nGNSS_TRIP_DISPLAY\n");
    if (tick == 48) return bytes("GNSS_TRIP_DISPLAY\n");
  }
#endif
  if (std::getenv("EDIT_TRIPS")) {
    if (tick == 12) return bytes("GNSS_TRIP_LIX");
    if (tick == 13) return bytes("\bST DETAZ\177IL\r\n");
  }
  if (std::getenv("NAV_TRIPS") && (tick == 4 || tick == 12)) return bytes("GNSS_TRIP_LIST DETAIL\n");
  if (tick == 0 && std::getenv("USB_DEMO_VIEW")) return bytes("BENCH_STACK\nNAV_VIEW MINIMAP\nGNSS_TRIP_START\n");
  if (tick == 0) return bytes("BENCH_INFO\nBENCH_STACK\nGNSS_TRIP_READY\nGNSS_TRIP_START\n");
  if (tick == read_count - 1) return bytes("BENCH_INFO\nBENCH_STACK\nGNSS_TRIP_READY\n");
#endif
#if CONFIG_MOTOLINK_N16R8_CANDIDATE && !defined(TEST_SD_BLE)
  if (tick == 4 || tick == 7) return bytes("GNSS_TRIP_DISPLAY\n");
#endif
  switch (tick) {
    case 0: return bytes("GNSS_TRIP_START\nGNSS_TRIP_DISPLAY\n");
    case overflow_last: return bytes("GNSS_TRIP_DISPLAY\n");
    case overflow_stop: return bytes("GNSS_TRIP_STOP\nGNSS_TRIP_DISPLAY\n");
#ifdef TEST_SD_BLE
    case read_count - 2: return bytes("GNSS_TRIP_DISPLAY\nIMU_STATS\n");
#else
    case 18: return bytes("GNSS_TRIP_DISPLAY\n");
#endif
    case 19: return bytes("GNSS_TRIP_DISPLAY\nPING\n");
    default: return bytes("");
  }
}
int overflow_gps(std::size_t tick, char* dst, unsigned cap) {
#ifdef TEST_TRIP_MARK
  // No new navigation frame to trigger the failure or restart redraw.
  if (tick == 22 || tick == 24) return 0;
#endif
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH
  const unsigned last = (std::getenv("GPX_LIST_TEST") || std::getenv("GPX_SLOTS") || std::getenv("TRIP_LIST") || std::getenv("GPX_MOVING") || std::getenv("GPX_FAULT") || std::getenv("BENCH_COPY"))
                            ? 27u : (std::getenv("GPX_DISTANT") ? 8u : 7u);
  if (tick < overflow_first || tick > last) return 0;
#else
  if (tick < overflow_first || tick > overflow_last) return 0;
#endif
  auto sentence = [&](const char* body) {
    char system[128];
    if (const char* talker = std::getenv("GNSS_TALKER")) {
      assert(!std::strcmp(talker, "GA") || !std::strcmp(talker, "GL"));
      if (tick == 5 && std::getenv("OTHER_GGA") && !std::strncmp(body + 2, "GGA", 3)) talker = "GL";
      const int length = std::snprintf(system, sizeof system, "%s%s", talker, body + 2);
      assert(length > 0 && length < int(sizeof system));
      body = system;
    }
    unsigned checksum = 0;
    for (auto c = body; *c; ++c) checksum ^= static_cast<unsigned char>(*c);
    const int n = std::snprintf(dst, cap, "$%s*%02X\r\n", body, checksum);
    assert(n > 0 && static_cast<unsigned>(n) < cap);
    dst += n;
    cap -= n;
    return n;
  };
#ifdef TEST_LOCAL_GPX
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  if (trip_case("reload")) {
    if (tick == 24) {
      const int n = sentence("GPRMC,101524,A,4500.040,N,01000.000,E,1,0,131226");
      return n + sentence("GPGGA,101524,4500.040,N,01000.000,E,1,09,1.1,100,M");
    }
    if (tick == 22) { *dst = '$'; return 1; }
    if (tick == 23) {
      char* const start = dst;
      const int length = sentence("GPRMC,101523,A,4500.048,N,01000.000,E,1,0,131226");
      std::memmove(start, start + 1, length - 1);
      return length - 1;
    }
  }
#endif
  if (std::getenv("CURVED_END")) {
    if (tick == 4 && std::getenv("SPLIT_END")) { *dst = '$'; return 1; }
    if (tick == 5) {
      char* const start = dst;
      const int length = sentence("GPRMC,101505,A,4500.075,N,01000.045,E,1,0,131226");
      if (!std::getenv("SPLIT_END")) return length;
      std::memmove(start, start + 1, length - 1);
      return length - 1;
    }
    if (tick == 7) return sentence("GPRMC,101507,A,4500.090,N,01000.060,E,1,0,131226");
  }
#endif
  if (tick == 9 && std::getenv("QUEUE_BREAK")) return sentence("GNRMC,101509,V,,,,,,,131226,,,N");
#if defined(TEST_SD_BLE) && defined(TEST_NAV_LINK)
#ifdef TEST_SOAK
  if (tick == 51) return sentence("GNRMC,101551,V,,,,,,,131226,,,N");
  if (tick > 51 && tick < 59) return 0;
#endif
  if (std::getenv("GNSS_PROBE")) {
    if (tick == 1) { std::memcpy(dst, "noise", 5); return 5; }
    if (tick == 2) return sentence("GPRMC,broken");
    if (std::getenv("VOID_PAIR")) {
      if (tick == 6) {
        const int n = sentence("GPGGA,101507,0000.040,N,00000.000,E,1,04,2.5,900,M");
        if (std::getenv("NO_VOID_TIME")) return n + sentence("GNRMC,,V,,,,,,,131226,,,N");
        return n + sentence("GNRMC,101507,V,,,,,,,131226,,,N");
      }
      if (tick == 7) return sentence("GPRMC,101507,A,0000.040,N,00000.000,E,1,0,131226");
      if (tick == 8) return sentence("GPGGA,101507,0000.040,N,00000.000,E,2,12,0.85,100,M");
    }
    // Same epoch as the previous fix, but HDOP is missing.
    if (tick == 6) return sentence("GPGGA,101505,0000.040,N,00000.000,E,1,09,,100,M");
  }
  if (std::getenv("FAST_FIX")) {
    if (tick == 6) return sentence("GNRMC,101506,V,,,,,,,131226,,,N");
    if (tick > 6) return 0;
  } else if (tick % 2 == 0) return 0; // Two loop iterations per position.
#endif
#if defined(TEST_SD_NAV) || defined(TEST_NAV_LINK)
#ifdef TEST_PANEL_FRAME
  if ((std::getenv("LCD_LAG") || (std::getenv("LCD_IDLE") && tick < 65)) && tick >= 25)
    return sentence("GNRMC,101525,V,,,,,,,131226,,,N");
#endif
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  if (tick == 19 && trip_case("gap")) return sentence("GNRMC,101519,V,,,,,,,131226,,,N");
#endif
  if (tick == 3 && !std::getenv("FAST_FIX") && !std::getenv("VERTEX_FIX")) {
    if (std::getenv("RMC_MODE")) {
      char body[80];
      const char* time = std::getenv("SAME_GGA_TIME") ? "101505" : "101503";
      std::snprintf(body, sizeof body, "GNRMC,%s,A,0000.040,N,00000.000,E,1,0,131226,,,%s", time, std::getenv("RMC_MODE"));
      if (std::getenv("EARLY_GGA")) {
        const int next = sentence("GPGGA,101505,0000.040,N,00000.000,E,1,09,1.1,100,M");
        return next + sentence(body);
      }
      const int n = sentence(body);
      return n + sentence("GPGGA,101503,0000.040,N,00000.000,E,1,09,1.1,100,M");
    }
    return sentence("GNRMC,101503,V,,,,,,,131226,,,N");
  }
#ifdef TEST_LOCAL_GPX
  const char* position = tick < 3 ? "4500.015,N,01000.000,E" : "4500.024,N,01000.000,E";
  if (std::getenv("GPX_MOVING") && tick < 18) {
    if (tick == 9) return sentence("GNRMC,101509,V,,,,,,,131226,,,N");
    position = tick < 5 ? "0000.036,N,00000.000,E" :
               tick == 5 ? "0000.048,N,00000.000,E" :
               tick == 6 ? "0000.060,N,00000.000,E" :
               tick == 7 ? "0000.060,N,00000.012,E" :
               tick == 8 ? "0000.060,N,00000.024,E" : "0000.060,N,00000.036,E";
  }
  if (const auto start = std::getenv("CROSSING_START")) {
    if (tick == 1 && !std::strcmp(start, "cross")) position = "4500.024,N,01000.000,E";
    // First recovery is 1.86 m north of the crossing, still ambiguous.
    if (tick == 5) position = "4500.025,N,01000.000,E";
    if (tick >= 7) position = "4500.033,N,01000.000,E";
  }
  if (std::getenv("MAX_GPX")) {
#ifdef TEST_SOAK
    position = tick < 29 ? "4500.015,N,01000.000,E" :
               tick < 59 ? "4500.060,N,01001.536,E" :
               tick < 85 ? "4458.560,N,01001.566,E" : "4458.542,N,01001.566,E";
    if (std::getenv("DETOUR") && tick >= 3 && tick <= 13)
      position = "4500.015,N,00959.980,E";  // West of the route, still a valid fix.

#else
    position = tick == 1 ? "4500.015,N,01000.000,E" :
               tick == 3 ? "4500.060,N,01001.536,E" :
               tick == 5 ? "4458.560,N,01001.566,E" : "4458.542,N,01001.566,E";
#endif
  } else if (std::getenv("FINAL_STRETCH") && tick >= 5) {
    position = tick == 5 ? "4500.060,N,01000.015,E" : "4500.060,N,01000.045,E";
    if (tick >= 7 && std::getenv("SKIP_FINAL_INTERIOR")) position = "4500.060,N,01000.060,E";
  } else if (std::getenv("FINAL_LEG") && tick >= 5) {
    position = tick == 5 ? "4500.060,N,01000.045,E" : "4500.060,N,01000.060,E";
  } else if (std::getenv("VERTEX_FIX")) {
    position = tick == 1 ? "4500.029,N,01000.000,E" :
               tick == 3 ? "4500.030,N,01000.000,E" : "4500.031,N,01000.000,E";
  }
#else
  const char* position = tick < 3 ? "0000.030,N,00000.000,E" : "0000.040,N,00000.000,E";
#endif
#else
  const char* position = "1200.000,S,17900.000,E";
#endif
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH
  if (std::getenv("GPX_DISTANT") && tick >= 6) position = "4500.024,N,00959.980,E";
  if (std::getenv("GPX_FAULT") && tick >= 13) position = "4500.027,N,01000.000,E";
#endif
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  if (std::getenv("TRIP_DEMO") && tick >= 11)
    position = tick < 13 ? "4500.032,N,01000.000,E" :
               tick < 15 ? "4500.034,N,01000.000,E" :
               tick < 17 ? "4500.036,N,01000.000,E" :
               tick < 19 ? "4500.048,N,01000.000,E" :
               tick < 21 ? "4500.060,N,01000.000,E" :
               tick < 23 ? "4500.060,N,00959.955,E" : "4500.060,N,00959.940,E";
  else if (tick >= 21) position = "4500.040,N,01000.000,E";
  // Pass the turn westbound, then retrace the incoming leg southbound.
  if (trip_case("reverse") && tick >= 17)
    position = tick < 19 ? "4500.060,N,00959.990,E" :
               tick < 21 ? "4500.060,N,00959.980,E" :
               tick < 23 ? "4500.050,N,01000.000,E" : "4500.040,N,01000.000,E";
  if (std::getenv("VIEW_DURING_STOP") && tick >= 17)
    position = "0000.030,N,00000.000,E";
#endif
  char body[80];
  std::snprintf(body, sizeof body, "GPRMC,10%04u,A,%s,1,0,131226",
                static_cast<unsigned>(1500 + tick / 60 * 100 + tick % 60), position);
  const auto rmc = sentence(body);
  if (tick == 5 && std::getenv("EARLY_GGA")) return rmc;
  if (tick == 7 && std::getenv("GNSS_PROBE"))
    return rmc + sentence("GPGGA,101507,0000.040,N,00000.000,E,2,12,0.85,100,M");
  std::snprintf(body, sizeof body, "GPGGA,10%04u,%s,1,09,1.1,100,M",
                static_cast<unsigned>(1500 + tick / 60 * 100 + tick % 60), position);
  return rmc + sentence(body);
}
bool fail_sd_worker = false;
unsigned worker_attempts = 0;
struct Restart {};
#endif
}

#ifdef OMNIRIQ_TEST_GNSS_ASYNC
extern bool fail_sd_mount;
#endif

bool uart_is_driver_installed(int port) {
#ifdef OMNIRIQ_TEST_GNSS_ACTIVE
  if (port == UART_NUM_1) return gps_installed;
#endif
  assert(port == UART_NUM_0);
  return uart_setup == UartSetup::owned;
}
esp_err_t uart_param_config(int port, const uart_config_t* config) {
#ifdef OMNIRIQ_TEST_GNSS_ACTIVE
  if (port == UART_NUM_1) {
    assert(!gps_installed && config->baud_rate == 9600);
    return ESP_OK;
  }
#endif
  ++config_calls;
  assert(port == UART_NUM_0 && config->baud_rate == 115200 && uart_setup != UartSetup::owned);
  return uart_setup == UartSetup::config_error ? ESP_ERR_INVALID_STATE : ESP_OK;
}
int xQueueReceive(void* queue, void* event, int ticks) {
  assert(queue && ticks == 0);
  if (queue == &console_events) {
    if (!console_events) return 0;
    --console_events;
    static_cast<uart_event_t*>(event)->type = console_event_type;
    return 1;
  }
#ifdef OMNIRIQ_TEST_GNSS_IMU
  if (joint_fifo_overflow) {
    joint_fifo_overflow = false;
    static_cast<uart_event_t*>(event)->type = UART_FIFO_OVF;
    return 1;
  }
#else
  (void)event;
#endif
  return 0;
}

esp_err_t uart_driver_install(int port, int rx, int tx, int queue, void* handle, int flags) {
#ifdef OMNIRIQ_TEST_GNSS_ACTIVE
  if (port == UART_NUM_1) {
    assert(!gps_installed && rx == 2048 && tx == 0 && flags == 0);
#if defined(OMNIRIQ_TEST_GNSS_ASYNC) || defined(OMNIRIQ_TEST_GNSS_IMU)
    assert(queue == 8 && handle);
    *static_cast<void**>(handle) = &gps_installed;
#else
    assert(queue == 0 && !handle);
#endif
    if (std::getenv("UART1_FAIL")) return ESP_ERR_INVALID_STATE;
    gps_installed = true;
    return ESP_OK;
  }
#endif
  ++install_calls;
  assert(port == UART_NUM_0 && rx == 2048 && tx == 0 && queue == 8 && handle && flags == 0);
  *static_cast<void**>(handle) = &console_events;
  assert(uart_setup == UartSetup::normal || uart_setup == UartSetup::install_error);
  return uart_setup == UartSetup::install_error ? ESP_ERR_INVALID_STATE : ESP_OK;
}
#ifdef OMNIRIQ_TEST_GNSS_ACTIVE
esp_err_t uart_set_pin(int port, int tx, int rx, int rts, int cts) {
  assert(port == UART_NUM_1 && gps_installed && rx == CONFIG_MOTOLINK_GNSS_RX);
  assert(tx == UART_PIN_NO_CHANGE && rts == UART_PIN_NO_CHANGE && cts == UART_PIN_NO_CHANGE);
  return ESP_OK;
}
#endif
esp_err_t uart_driver_delete(int port) {
  if (port == UART_NUM_0) return ESP_OK;
#ifdef OMNIRIQ_TEST_GNSS_ACTIVE
  assert(port == UART_NUM_1 && gps_installed);
  gps_installed = false;
  return ESP_OK;
#else
  std::abort();
#endif
}
int uart_read_bytes(int port, void* dst, unsigned cap, int wait) {
#ifdef OMNIRIQ_TEST_GNSS_ACTIVE
  if (port == UART_NUM_1) {
    assert(gps_installed && cap == 128 && wait == 0 && next_gps_read < read_count);
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
    if (std::getenv("TRIP_QUIET") && next_gps_read >= 14) { ++next_gps_read; return 0; }
    if (test_trip_overflow) return overflow_gps(next_gps_read++, static_cast<char*>(dst), cap);
#endif
#ifdef OMNIRIQ_TEST_GNSS_IMU
    const auto read = joint_gps(next_gps_read++);
#else
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
    const auto read = test_batch_loss && next_gps_read == 13 ? bytes("$GNRMC,101543,V,,,,,,,131226,,,N*4A\r\n" "$GPRMC,101543.50,A,1200.000,S,17900.000,E,3,45.25,131226*3B\r\n") :
        gnss_input[next_gps_read];
    ++next_gps_read;
#else
    const auto& read = gnss_input[next_gps_read++];
#endif
#endif
    if (read.length > 0) {
      assert(static_cast<unsigned>(read.length) <= cap);
      std::memcpy(dst, read.bytes, read.length);
    }
    return read.length;
  }
#endif
  assert(uart_setup == UartSetup::normal);
  assert(port == UART_NUM_0 && cap == 128 && wait == 0 && next_read < read_count);
  if (test_console_loss) {
    const auto tick = next_read++;
    if (tick == 1 || tick == 3 || tick == 7) {
      console_events = tick == 7 ? 8 : 1;
      console_event_type = tick == 7 ? UART_DATA : UART_FIFO_OVF;
      if (tick == 1 && std::getenv("CONSOLE_BREAK")) console_event_type = UART_BREAK;
    }
    const auto read = tick == 0 ? bytes("PI") : tick == 1 ? bytes("NG\n") :
        tick == 2 || tick == 4 || tick == 6 || tick == 7 || tick == 9 ? bytes("PING\n") : bytes("");
    if (read.length) std::memcpy(dst, read.bytes, read.length);
    return read.length;
  }
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
  const auto failure_fixture = fail_sd_mount || fail_sd_worker;
  const auto query = bytes("GNSS_TRIP_READY\nGNSS_TRIP_START\nGNSS\nDISPLAY_STATUS\nPING\nSTORAGE_INFO\nSTORAGE_CAPACITY\n");
  const auto read = test_capacity_age ? (next_read == 3 ? bytes("STORAGE_CAPACITY\nSTORAGE_INFO\nPING\n") :
      next_read < 6 ? bytes("STORAGE_CAPACITY\n") : bytes("")) :
      test_trip_overflow ? overflow_console(next_read) :
      std::getenv("TRIP_QUIET") && next_read == 15 ? bytes("STORAGE_CAPACITY\nGNSS_TRIP_STOP\nGNSS_TRIP_DISPLAY\n") :
      failure_fixture ? (next_read == 3 ? query : bytes("")) : input[next_read];
  ++next_read;
#else
#ifdef OMNIRIQ_TEST_GNSS_IMU
  const auto tick = next_read++;
  const bool query_gps = tick == 8 || tick == 9 || tick == 21 || tick == 25;
  assert(!query_gps || input[tick].length == 0);
  assert((tick != 3 && tick != 23) || input[tick].length == 0);
  const auto read = (tick == 3 || tick == 23) ? bytes("BENCH_STACK\n") :
      query_gps ? bytes("GNSS\n") : input[tick];
#else
#ifdef OMNIRIQ_TEST_GNSS_SD
  if (next_read == 4 && std::getenv("CAPTURE_EXPIRED")) {
    const auto batch = bytes("CAPTURE\r\nDISPLAY_STATUS\nGNSS\nGNSS_STATS\n");
    ++next_read;
    assert(static_cast<unsigned>(batch.length) <= cap);
    std::memcpy(dst, batch.bytes, batch.length);
    return batch.length;
  }
#endif
#ifdef OMNIRIQ_TEST_IMU
  const bool cycle = std::getenv("IMU_CYCLE");
  if (((cycle || std::getenv("IMU_PAIR")) && (next_read == 3 || next_read == 24)) ||
      (cycle && (next_read == 11 || next_read == 26))) {
    const auto batch = bytes("BENCH_BOOT\nBENCH_INFO\nBENCH_IMU_GROUP\nBENCH_BOOT\n");
    ++next_read;
    assert(static_cast<unsigned>(batch.length) <= cap);
    std::memcpy(dst, batch.bytes, batch.length);
    return batch.length;
  }
#endif
  const auto& read = input[next_read++];
#endif
#endif
  if (read.length > 0) {
    assert(static_cast<unsigned>(read.length) <= cap);
    std::memcpy(dst, read.bytes, read.length);
  }
  return read.length;
}
const esp_app_desc_t* esp_app_get_description() {
  static const esp_app_desc_t desc{"fixture", {0x00, 0x01, 0x0f, 0x10, 0x80, 0xff, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f}};
  return &desc;
}
std::uint32_t esp_get_free_heap_size() { return 123; }
[[noreturn]] void esp_restart() {
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
  if (test_restart_guard) throw Restart{};
#endif
  std::abort();
}
int esp_task_wdt_add(void*) { return 0; }
int esp_task_wdt_reset() { ++resets; return 0; }
#if defined(OMNIRIQ_TEST_GNSS_ACTIVE) && !defined(OMNIRIQ_TEST_IMU)
static unsigned paused_after_read;
static bool capture_expired;
#endif
#ifdef TEST_SOAK
#include <cstdarg>
static unsigned delayed_tick;
extern "C" int __wrap_printf(const char* format, ...) {
  if (!delayed_tick && delays == 24 && std::getenv("SLOW_GROUP") && std::strstr(format, "\"attempts\"")) {
    delayed_tick = delays;
    std::fprintf(stderr, "simulated UART delay 250 ms\n");
  }
  va_list args;
  va_start(args, format);
  const int result = std::vprintf(format, args);
  va_end(args);
  return result;
}
#endif
std::int64_t esp_timer_get_time() {
#if defined(OMNIRIQ_TEST_IMU)
  // Last streamed RMC at 210 ms. Resume the loop at 3211 ms, just past expiry.
  if (delays >= 17 && std::getenv("NAV_SILENCE"))
    return (3211 + (delays - 17) / 2 * 100 + (delays - 17) % 2 * 10) * 1000LL;
  // Keep the first 15 iterations intact, then sample at each 100 ms
  // boundary and query on the following loop rather than waiting on a PC.
  if (delays >= 15) return ((200 + (delays - 15) / 2 * 100) + (delays - 15) % 2 * 10) * 1000LL;
  return delays * 10000LL;
#elif defined(OMNIRIQ_TEST_GNSS_ACTIVE)
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
  if (test_capacity_age) return (UINT32_MAX - 1500LL + delays * 1000LL) * 1000LL;
#endif
#ifdef TEST_SOAK
  if (delayed_tick && delayed_tick == delays) return delays * 1000000LL + 250000;
  if (std::getenv("WRAP_MS")) return ((1LL << 32) - 85000 + delays * 1000LL) * 1000LL;
#endif
#ifdef TEST_LOCAL_GPX
  // The endpoint at 7 s replaces an approach begun at 3.9 s or 5 s.
  if (delays == 4 && std::getenv("CURVED_END")) return 3900000;
#endif
  // Cross the fix deadline inside poll 9. Keep the next loop monotonic.
  if (std::getenv("FIX_EXPIRES_DURING_READ")) {
    if (delays == 9 && paused_after_read == 9) return 10001000;
    if (delays == 10) return 10011000;
  }
  if (delays == 7 && std::getenv("IMU_DUE")) return paused_after_read == 7 ? 6100000 : 6090000;
  if (capture_expired) return delays * 1000000LL + 1000;
  return delays * 1000000LL + (paused_after_read && delays == paused_after_read ? 250000 : 0);  // Advance simulated clock without waiting.
#else
  return delays * 10000LL + (delays >= 10 ? 5000000LL : 0);
#endif
}
int esp_read_mac(std::uint8_t* mac, int kind) {
  assert(kind == ESP_MAC_BT);
  const std::uint8_t value[] = {2, 0, 0, 0, 0, 1};
  std::memcpy(mac, value, sizeof(value));
  return 0;
}
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
static void (*lcd_entry)(void*);
#ifdef TEST_PANEL_FRAME
extern "C" void finish_panel_band(unsigned);
#endif
#endif
static void (*sd_entry)(void*);
static thread_local bool worker_running;
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
#include <future>
#include <thread>
static std::promise<void> blocked, resume;
static unsigned stalled_samples;
static bool schedule_each_tick() {
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  return true;
#else
  return std::getenv("MAX_GPX");
#endif
}
extern "C" size_t __real_fwrite(const void*, size_t, size_t, FILE*);
extern "C" size_t __wrap_fwrite(const void* ptr, size_t size, size_t n, FILE* file) {
#ifdef TEST_SOAK
  const char* cut = std::getenv("SD_CUT");
  if (worker_running && size == 24 && delays >= 109 && cut && !std::strcmp(cut, "header"))
    std::_Exit(81);
  const char* phase = std::getenv("SD_SPACE");
  if (worker_running && phase && !std::strcmp(phase, "short") && size == 24 && delays == 20) {
    // Simulate a backing file missing the last byte at header rewrite.
    const auto end = ::lseek(::fileno(file), 0, SEEK_END);
    assert(end == 24 + 10 * 22);
    assert(::ftruncate(::fileno(file), end - 1) == 0);
    assert(::lseek(::fileno(file), 0, SEEK_SET) == 0);
    std::fprintf(stderr, "short file at commit\n");
  }
  if (worker_running && phase && delays < 38 &&
      ((size == 22 && delays >= 9 && !std::strcmp(phase, "append")) ||
       (size == 24 && delays >= 20 && !std::strcmp(phase, "header")))) {
    std::fprintf(stderr, "ENOSPC %s %u\n", phase, delays);
    errno = ENOSPC;
    return 0;
  }
  static unsigned writes = 0;
  if (worker_running && size == 22 && std::getenv("SD_FAIL") && ++writes == 2) {
    std::fprintf(stderr, "failed append %u\n", delays);
    return 0;
  }
#endif
  static bool first = true;
  if (worker_running && size == 22 && first && !schedule_each_tick()) {
    first = false;
    blocked.set_value();
    assert(resume.get_future().wait_for(std::chrono::seconds(5)) == std::future_status::ready);
  }
  return __real_fwrite(ptr, size, n, file);
}
#endif
struct WorkerYield {};
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
static std::thread mounting;
static bool worker_deleted = false;
void vTaskDelete(void* handle) {
  assert(worker_running && !handle && !worker_deleted);
  worker_deleted = true;
  throw WorkerYield{};
}
void hold_mount() {
  assert(worker_running);
  blocked.set_value();
  resume.get_future().wait();
}
#endif
int xTaskCreate(void (*entry)(void*), const char* name, unsigned stack, void* arg,
                unsigned priority, void* handle) {
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
  // Model a shared allocation limit, independent of which task starts first.
  if (std::getenv("ONE_WORKER") && (lcd_entry || sd_entry)) return 0;
  if (!std::strcmp(name, "bench_lcd")) {
    assert(!lcd_entry && !arg && handle && stack == 4096);
    *static_cast<void**>(handle) = &lcd_entry;
    lcd_entry = entry;
    return pdPASS;
  }
#endif
  assert(!sd_entry && std::strcmp(name, "gnss_sd") == 0 && stack >= 4096 &&
         !arg && priority > 0);
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  assert(handle);
  *static_cast<void**>(handle) = &worker_attempts;
#else
  assert(!handle);
#endif
  ++worker_attempts;
  if (fail_sd_worker) return 0;
  sd_entry = entry;
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
  auto step = [] {
    worker_running = true;
    try { sd_entry(nullptr); std::abort(); } catch (const WorkerYield&) {}
    worker_running = false;
  };
  if (std::getenv("COLD_SD")) {
    mounting = std::thread(step);
    assert(blocked.get_future().wait_for(std::chrono::seconds(5)) == std::future_status::ready);
  } else step();
#endif
  return 1;
}
#endif
void vTaskDelay(int ticks) {
  assert(ticks == 10 || (ticks == 1000 && std::getenv("COLD_SD")));
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
  // Deterministic alternate scheduling; concurrent stalled I/O is tested
  // separately against the same writer and Storage in storage_host.
  if (worker_running) throw WorkerYield{};
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
  // Test a descheduled worker separately from a held transfer.
  if (lcd_entry && !(std::getenv("LCD_LAG") && !std::getenv("LCD_HOLD") &&
                     delays >= 12 && delays < 30)) {
#ifdef TEST_PANEL_FRAME
    finish_panel_band(delays);
#endif
    worker_running = true;
    try { lcd_entry(nullptr); std::abort(); }
    catch (const WorkerYield&) { worker_running = false; }
  }
#endif
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
  if (!mounting.joinable() && worker_deleted) assert(!sd_entry);
  else
#endif
    assert(bool(sd_entry) == (!fail_sd_mount && !fail_sd_worker));
#ifdef TEST_SD_NAV
  std::fprintf(stderr, "end %u\n", delays);
  constexpr unsigned resume_writer = overflow_stop;
#else
  constexpr unsigned resume_writer = overflow_last;
#endif
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
  if (mounting.joinable()) {
    if (delays == 4) {
      resume.set_value();
      mounting.join();
      assert(worker_deleted == (std::strcmp(std::getenv("COLD_SD"), "missing") == 0));
      if (worker_deleted) sd_entry = nullptr;
    }
    ++delays;
    return;
  }
  static std::thread writer;
  if (!schedule_each_tick() && delays == 1) {
    writer = std::thread([] {
      worker_running = true;
      try { sd_entry(nullptr); std::abort(); } catch (const WorkerYield&) {}
    });
    assert(blocked.get_future().wait_for(std::chrono::seconds(5)) == std::future_status::ready);
  }
  if (!schedule_each_tick() && delays == 6) {
    assert(stalled_samples == (std::getenv("BOOT_IMU_FAIL") ? 0u : 5u));
    resume.set_value();
    writer.join();
  }
#endif
#ifdef TEST_SOAK
  // Place a previously finalized trip at the destination after open, before STOP.
  const char* scenario = std::getenv("SD_SPACE");
  if (delays == 19 && scenario && !std::strcmp(scenario, "collision")) {
    assert(access(MOTOLINK_STORAGE_MOUNT_PATH "/logs/gnss_0_1.part", F_OK) == 0);
    assert(link(MOTOLINK_STORAGE_MOUNT_PATH "/logs/gnss_0.bin",
                MOTOLINK_STORAGE_MOUNT_PATH "/logs/gnss_0_1.bin") == 0);
    std::fprintf(stderr, "occupied destination 19\n");
  }
  // Withhold worker scheduling during four bursts, including resubscription.
  if ((std::getenv("SD_RESTART") && delays >= 1 && delays <= 20) ||
      (delays < 100 && delays % 28 >= 1 && delays % 28 <= 7)) {
    std::fprintf(stderr, "paused %u\n", delays);
  } else
#endif
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH
  // Leave the proposed route half read through the turn and the invalid RMC.
  if (std::getenv("GPX_MOVING") && delays >= 7 && delays <= 9) {
    assert(sd_entry);
  } else
#endif
  if (sd_entry && (!test_capacity_age || delays == 0 || delays >= 4) &&
      (!test_restart_guard || delays != 15) &&
      (!test_trip_overflow ||
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
       schedule_each_tick() ||
#endif
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH
       !std::getenv("LOAD_BUSY") ||
#endif
       delays >= resume_writer)) {
    // Allow one extra writer step after STOP for the separate V1 marker.
    const int steps = delays == overflow_stop && std::getenv("QUEUE_BREAK") ? 2 : 1;
    for (int step = 0; step < steps; ++step) {
      worker_running = true;
      try { sd_entry(nullptr); std::abort(); }
      catch (const WorkerYield&) { worker_running = false; }
    }
  }
#endif
  if (++delays == read_count) throw Done{};
}

#ifdef TEST_TRIP_MARK
void capture_trip_band(unsigned row, unsigned rows, const uint16_t* pixels, bool marked) {
  assert(rows == 16);
  static FILE* file = std::fopen(std::getenv("MARK_FILE"), "wb");
  assert(file);
  if (!row && !marked) std::fputc(delays, file);
  const auto written = std::fwrite(pixels, sizeof(uint16_t), rows * 240, file);
  assert(written == rows * 240);
}
#endif

namespace motolink {
#ifdef OMNIRIQ_TEST_IMU
#ifndef TEST_NAV_LINK
bool Ble::begin(uint32_t, const char*) {
  state_ = BleState::starting;
  return true;
}
void Ble::process(uint32_t now) {
  switch (now) {
    case 20: state_ = BleState::advertising; break;
    case 100: state_ = BleState::connected; break;
    case 120: state_ = BleState::starting; break;
    case 130: state_ = BleState::failed; break;
    case 700: if (std::getenv("IMU_CYCLE")) state_ = BleState::connected; break;
    case 140: state_ = BleState::advertising; break; // Force a state to check the fault latch.
    default: break;
  }
}
#endif
ImuSample Imu::read(uint32_t now) {
  ++sampled;
  assert(now == sampled * 100u + (std::getenv("NAV_SILENCE") && sampled >= 3 ? 2911u : 0u));
  ImuSample sample{};
  sample.timestamp_ms = now;
#ifdef TEST_NAV_LINK
  sample.valid = true;
  sample.az = 8192;
  sample.ax = sampled * 1024;
  last_read_state_ = ReadState::valid;
  return sample;
#else
  switch (now) {
    case 200: last_read_state_ = ReadState::not_ready; return sample;
    case 300: last_read_state_ = ReadState::read_failed; return sample;
    case 400: last_read_state_ = ReadState::temperature_invalid; return sample;
    case 500: last_read_state_ = ReadState::inactive; return sample;
    default: break;
  }
  sample.valid = true;
  last_read_state_ = ReadState::valid;
  sample.az = 8192; // Synthetic 1g in native counts.
  if (std::getenv("STATIC_TILT") && now != 700) {
    sample.ay = now == 100 ? 4096 : -4096;
    sample.az = 7094;
  }
  if (now == 700 && !std::getenv("IMU_CYCLE")) sample.gx = 600; // Above the legacy wire field's range.
  return sample;
#endif
}
#ifndef TEST_NAV_LINK
ImuNotifyResult Ble::try_notify_imu(const ImuPayload& frame) {
  ++notify_attempts;
  assert(frame.az == (std::getenv("STATIC_TILT") ? 866 : 1000));
  if (frame.timestamp_ms == 100) {
    assert(notify_attempts == 1 && state() == BleState::connected);
    return ImuNotifyResult::queued; // Accepted locally, not received over radio.
  }
  if (frame.timestamp_ms == 700 && std::getenv("IMU_CYCLE")) {
    assert(notify_attempts == 3 && state() == BleState::connected);
    return ImuNotifyResult::queued;
  }
  assert(frame.timestamp_ms == 600 && notify_attempts == 2 && state() == BleState::advertising);
  return ImuNotifyResult::not_connected;
}
#endif
#endif

uint32_t board_init(const BoardConfig& config, uint32_t now, Nmea*, Imu*, Ble* ble, Storage* storage,
                    Can*, MotoCanClient*, PowerMonitor*, StatusLed*, ServiceButton*) {
  (void)storage;
#ifdef OMNIRIQ_TEST_IMU
  if (!ble->begin(now)) std::abort();
#ifdef OMNIRIQ_TEST_GNSS_IMU
  assert(gps_uart.begin(config.gnss_rx, config.gnss_baud) == ESP_OK);
  return MOD_GNSS | MOD_IMU | MOD_BLE;
#else
  (void)config;
  return MOD_IMU | MOD_BLE;
#endif
#elif defined(OMNIRIQ_TEST_GNSS_ACTIVE)
  (void)now;
  (void)ble;
  const uint32_t gps = gps_uart.begin(config.gnss_rx, config.gnss_baud) == ESP_OK ? MOD_GNSS : 0u;
#ifdef OMNIRIQ_TEST_GNSS_SD
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
  assert(!storage);
#else
  const bool mounted = storage->begin(now);
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
  assert(mounted == !fail_sd_mount);
#else
  assert(mounted);
#endif
#endif
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
#ifdef TEST_SD_BLE
  if (ble_boot_failure()) {
    assert(!ble->begin(now) && ble->state() == BleState::failed);
    return gps | MOD_IMU;
  }
  assert(ble->begin(now));
  subscribe_demo_peer();
  // Keep the fake peer running but withhold board readiness from diagnostics.
  if (std::getenv("USB_BOOT_CASE") && !std::strcmp(std::getenv("USB_BOOT_CASE"), "missing"))
    return gps | MOD_IMU;
  if (std::getenv("BOOT_IMU_FAIL")) return gps | MOD_BLE;
  return gps | MOD_IMU | MOD_BLE;
#else
  return gps | MOD_IMU;
#endif
#else
  return gps | (mounted ? MOD_STORAGE : 0u);
#endif
#else
  return gps;
#endif
#else
  (void)config;
  // Emulate failed GNSS initialization without a receiver or ESP-IDF.
  (void)now;
  (void)ble;
  return 0;
#endif
}
void board_update(uint32_t now, Nmea* nmea, Imu*, Ble* ble, Storage* sd, Can*,
                  MotoCanClient*, PowerMonitor*, StatusLed*, ServiceButton*) {
  (void)sd;
#ifdef OMNIRIQ_TEST_IMU
#ifdef OMNIRIQ_TEST_GNSS_IMU
  gps_uart.poll(*nmea, now);
#ifdef TEST_NAV_LINK
  if (now == 20) subscribe_demo_peer();
#else
  if (now == 100) assert(!nmea->navigation(now).valid);
#endif
#else
  (void)nmea;
#endif
  ble->process(now);
#elif defined(OMNIRIQ_TEST_GNSS_ACTIVE)
#ifdef TEST_SD_BLE
  if (delays == 7 && std::getenv("IMU_DUE")) paused_after_read = delays;
  if (delays == 7 && std::getenv("BEFORE_IMU")) paused_after_read = delays;
  if (std::getenv("ADV_DELAY")) {
    // Board work advances the clock 250 ms between loop entry and GAP submission.
    if (now == 3000) {
      paused_after_read = delays;
      reconnect_during_append(now);
    }
    ble->process(now);
    if (now == 8000) {
      // Only 4750 ms elapsed since submission. Deliver completion now.
      assert(ble->state() == BleState::starting);
      reconnect_during_append(4000);
    } else if (now == 9000) {
      assert(ble->state() == BleState::connected);
      reconnect_during_append(5000);
    }
  } else {
    if (!ble_boot_failure()) reconnect_during_append(now + (std::getenv("WRAP_MS") ? 85000u : 0u));
    ble->process(now);
  }
#else
  (void)ble;
#endif
  gps_uart.poll(*nmea, now);
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
  assert(sd == nullptr);
#endif
#if defined(OMNIRIQ_TEST_GNSS_SD) && !defined(OMNIRIQ_TEST_GNSS_ASYNC)
  if (delays == 3) {
    // Even after a complete fix, nothing is recorded while the command
    // remains incomplete (the fixture supplies its final bytes next tick).
    DIR* logs = opendir(MOTOLINK_STORAGE_MOUNT_PATH "/logs");
    assert(logs);
    unsigned entries = 0;
    while (const auto* e = readdir(logs)) {
      if (std::strcmp(e->d_name, ".") != 0 && std::strcmp(e->d_name, "..") != 0) ++entries;
    }
    assert(closedir(logs) == 0 && entries == 0);
  }
  if (delays == 4 && std::getenv("CAPTURE_EXPIRED")) capture_expired = true;
  if (delays == 7) fail_snapshot_rename = true;
  if (delays == 8) assert(!fail_snapshot_rename);
#endif
#else
  (void)nmea;
  (void)now;
  (void)ble;
#endif
}
#ifndef OMNIRIQ_TEST_IMU
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
ImuSample Imu::read(uint32_t now) {
  assert(!std::getenv("BOOT_IMU_FAIL"));
#ifdef TEST_SOAK
  if (delays == 24 && std::getenv("SLOW_GROUP"))
    std::fprintf(stderr, "group read lag %u ms\n", unsigned(esp_timer_get_time() / 1000 - now));
#endif
#ifdef TEST_PANEL_FRAME
  uint64_t us = esp_timer_get_time();
  assert(bench_imu_timing().read([&] { return us; }, [&] { us += 40; return 0; }) == 0);
#endif
  if (delays >= 2 && delays <= 6) {
    assert(now + (delays == 4 && std::getenv("CURVED_END") ? 100u : 0u) + (std::getenv("WRAP_MS") ? 85000u : 0u) == (stalled_samples + 2) * 1000u +
           (delays == 3 && std::getenv("ADV_DELAY") ? 250u : 0u));
    ++stalled_samples;
  }
  ImuSample sample{};
  sample.timestamp_ms = now;
  sample.valid = true;
  if (std::getenv("MIXED_IMU") && (delays == 2 || delays == 5)) {
    last_read_state_ = ReadState::read_failed;
    sample.valid = false;
    return sample;
  }
  if (std::getenv("IMU_GAP") && delays >= 2 && delays <= 9) {
    const auto cause = std::getenv("IMU_GAP");
    last_read_state_ = !std::strcmp(cause, "not_ready") ? ReadState::not_ready :
                       !std::strcmp(cause, "temperature_invalid") ? ReadState::temperature_invalid :
                       ReadState::read_failed;
    sample.valid = false;
    return sample;
  }
  last_read_state_ = ReadState::valid;
  sample.ax = (delays % 32) * 1024;
  if (delays == 9 && std::getenv("FIX_EXPIRES_DURING_READ")) paused_after_read = delays;
  if (delays == 7 && std::getenv("IMU_PAUSE")) paused_after_read = delays;
  return sample;
}
#ifndef TEST_SD_BLE
ImuNotifyResult Ble::try_notify_imu(const ImuPayload&) { return ImuNotifyResult::unavailable; }
#endif
#else
ImuSample Imu::read(uint32_t) { std::abort(); }
ImuNotifyResult Ble::try_notify_imu(const ImuPayload&) { std::abort(); }
#endif
#endif
#ifndef OMNIRIQ_TEST_GNSS_SD
uint32_t Storage::free_bytes() const { return 0; }
uint32_t Storage::total_bytes() const { return 0; }
bool Storage::is_card_present() const { return false; }
#endif
bool Can::set_filter(uint8_t, const CanFilter&) { std::abort(); }
#ifdef TEST_SOAK
static bool view_press() {
  if (std::getenv("MAP_ONLY")) return delays == 1;
  return std::getenv("VIEW_BURST") && (delays == 27 || delays == 28 || delays == 29 ||
                                      delays == 33 || delays == 85 || delays == 89);
}
#endif
ButtonEvent ServiceButton::poll(uint32_t) {
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH
  if (std::getenv("BUTTON_VIEW") && (delays == 8 || delays == 10 || delays == 13))
    return ButtonEvent::short_press;
#endif
  if (std::getenv("COLD_SD") && delays == 2) std::fprintf(stderr, "button poll 2\n");
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  if (std::getenv("VIEW_DURING_STOP")) {
    if (delays == overflow_stop) return ButtonEvent::double_click;
    if (delays == 23) return ButtonEvent::very_long_press;
  }
  if (delays == (std::getenv("TRIP_DEMO") ? 14u : 9u) || (delays == 20 && !std::getenv("LCD_MAP_HOLD"))) return ButtonEvent::short_press;
#endif
#ifdef TEST_TRIP_MARK
  if (!delays && std::getenv("MARK_MAP")) return ButtonEvent::short_press;
#endif
#ifdef TEST_SOAK
  if (view_press()) return ButtonEvent::short_press;
#endif
#if defined(OMNIRIQ_TEST_GNSS_ASYNC)
  if (test_restart_guard && delays == 15 && std::getenv("GUARD_RENAME_ERROR"))
    fail_snapshot_rename = true;
  if (test_restart_guard && (delays == 12 || delays == 15 ||
                            delays == 16 || delays == 17 || delays == 19))
    return ButtonEvent::long_press;
#elif defined(OMNIRIQ_TEST_IMU)
#ifdef TEST_NAV_LINK
  if (delays == 15) return ButtonEvent::short_press;
#else
  if (delays == 6 || delays == 13) return ButtonEvent::short_press;
#endif
#elif defined(OMNIRIQ_TEST_GNSS_ACTIVE) && !defined(OMNIRIQ_TEST_GNSS_SD)
  if (delays == 1) return ButtonEvent::short_press;
#endif
  return ButtonEvent::none;
}
void StatusLed::set_pattern(LedPattern pattern) {
#ifdef OMNIRIQ_TEST_IMU
#ifdef TEST_NAV_LINK
  assert(pattern != LedPattern::fast_blink);
#else
  const auto expected = delays >= 13 ? LedPattern::fast_blink
      : delays >= 6 ? LedPattern::triple_blink : LedPattern::breathing;
  assert(delays >= 2 && pattern == expected);
#endif
#elif defined(OMNIRIQ_TEST_GNSS_SD)
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
  if (test_trip_overflow) {
#if defined(TEST_SD_BLE) && defined(TEST_NAV_LINK)
    if (std::getenv("USB_BOOT_CASE") && !std::strcmp(std::getenv("USB_BOOT_CASE"), "missing")) {
      assert(pattern == LedPattern::fast_blink);
      return;
    }
    if (std::getenv("GNSS_PROBE")) {
      const auto expected = std::getenv("UART1_FAIL") ? LedPattern::fast_blink :
          delays >= 5 && delays <= 10 && !(delays == 6 && std::getenv("VOID_PAIR")) ? LedPattern::heartbeat : LedPattern::breathing;
      assert(pattern == expected);
      return;
    }
    if (std::getenv("BOOT_IMU_FAIL") || ble_boot_failure()) { assert(pattern == LedPattern::fast_blink); return; }
#ifdef TEST_SOAK
    const bool live = (delays >= 1 && delays < 51) || (delays >= 59 && delays <= 110);
#else
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
    if (delays == (std::getenv("TRIP_DEMO") ? 14u : 9u) || (delays == 20 && !std::getenv("LCD_MAP_HOLD"))) { assert(pattern == LedPattern::triple_blink); return; }
    const bool live = delays >= 1 && delays <= (std::getenv("LCD_LAG") ? 24u : trip_case("reload") ? 27u : overflow_last + 2) &&
                      !(trip_case("gap") && delays == 19) &&
                      !(std::getenv("LCD_IDLE") && delays >= 25 && delays < 65);
#else
    const bool live = std::getenv("VERTEX_FIX") ? delays >= 1 && delays <= 10 :
                      std::getenv("FAST_FIX") ? delays >= 1 && delays < 6 : (delays >= 1 && delays <= 2) || (delays >= 5 && delays <= 10);
#endif
#endif
#elif defined(TEST_SD_NAV)
#ifdef TEST_TRIP_MARK
    if (!delays && std::getenv("MARK_MAP")) { assert(pattern == LedPattern::triple_blink); return; }
    const bool live = delays >= 1 && delays != 3;
#elif CONFIG_MOTOLINK_LOCAL_GPX_BENCH
    if (std::getenv("BUTTON_VIEW") && (delays == 8 || delays == 10 || delays == 13)) { assert(pattern == LedPattern::triple_blink); return; }
    const bool live = std::getenv("GPX_MOVING") ?
        delays >= 1 && delays != 3 && delays != 9 :
        delays >= 1 && (std::getenv("GPX_FAULT") || std::getenv("GPX_LIST_TEST") || std::getenv("GPX_SLOTS") || std::getenv("TRIP_LIST") || std::getenv("BENCH_COPY") || delays <= (std::getenv("GPX_DISTANT") ? 11u : 10u)) && delays != 3;
#else
    const bool live = delays >= 1 && delays <= 8 && delays != 3;
#endif
#else
    const bool live = delays >= overflow_first && delays <= overflow_last + 3 &&
                      !(delays == 9 && std::getenv("QUEUE_BREAK"));
#endif
#ifdef TEST_SOAK
    if (view_press()) { assert(pattern == LedPattern::triple_blink); return; }
#endif
    const bool expired = (delays == 9 || delays == 10) && std::getenv("FIX_EXPIRES_DURING_READ");
    assert(pattern == (live && !expired ? LedPattern::heartbeat : LedPattern::breathing));
    return;
  }
#endif
  const bool fix = (delays >= 2 && delays <= 4 && !(delays == 4 && capture_expired)) || (delays >= 7 && delays <= 9) ||
                   (delays >= 11 && delays <= 18 && delays != 13 && (!std::getenv("TRIP_QUIET") || delays < 13))
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
                   || (test_batch_loss && delays == 13)
#endif
                   ;
  assert(pattern == (fix ? LedPattern::heartbeat : LedPattern::breathing));
#elif defined(OMNIRIQ_TEST_GNSS_ACTIVE)
  const bool fix = (delays >= 1 && delays <= 3) || delays == 7;
  const auto expected = delays == 1 ? LedPattern::triple_blink
      : fix ? LedPattern::heartbeat : LedPattern::breathing;
  assert(pattern == expected);
#else
  // A truncated or corrupt LED command must not actuate any other pattern.
  assert(pattern == LedPattern::fast_blink);
#endif
}
}

#if defined(OMNIRIQ_TEST_GNSS_IMU) || defined(OMNIRIQ_TEST_GNSS_ASYNC)
#ifdef TEST_NAV_LINK
static unsigned heap_queries;
std::size_t heap_caps_get_minimum_free_size(std::uint32_t caps) {
  assert(caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
#ifdef TEST_SD_BLE
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  assert(next_read == (heap_queries == 0 ? 1u : heap_queries == 1 ? 14u : 28u));
#else
  if (std::getenv("USB_SUMMARY")) {
    assert(next_read == (heap_queries == 0 ? 25u : heap_queries == 1 ? 34u : 42u));
  } else if (std::getenv("CAPTURE_MEMORY")) {
    assert(next_read == (heap_queries == 0 ? 1u : heap_queries == 1 ? 41u : read_count));
  } else {
    assert(next_read == (heap_queries == 0 ? 1u : read_count));
  }
#endif
#else
  assert(next_read == (heap_queries == 0 ? 4u : 24u));
#endif
  ++heap_queries;
  return heap_queries == 1 ? 98765u : 76543u; // Simulated bytes.
}
#endif
unsigned uxTaskGetStackHighWaterMark(void* handle) {
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
  if (handle == &lcd_entry) return next_read < 10 ? 1350u : 0u;
#endif
  if (handle == &worker_attempts) return next_read < 10 ? 875u : 321u;
#endif
  assert(handle == nullptr);
  return next_read < 10 ? 1203u : 0u; // Faked byte counts, zero is not "unavailable".
}
#endif

#ifdef TEST_NAV_LINK
#ifdef TEST_SOAK
static bool reset_sink;
bool demo_reset() { return reset_sink; }
#endif
bool demo_sink_ready(uint32_t generation, unsigned row, const uint16_t* pixels, std::size_t count) {
  static unsigned tick = 0, calls = 0, expected_row = 0, previous = 0;
  if (tick != delays) { tick = delays; calls = 0; }
  assert(++calls <= 8);
  if (previous != generation) {
    assert(generation > previous);
    previous = generation;
    expected_row = 0;
  }
  assert(row == expected_row && count == 240 * 16);
  if (std::getenv("FAST_FIX") && (delays == 2 || delays == 4 || delays == 6)) {
    std::fprintf(stderr, "BUSY %u %u %u\n", delays, generation, row);
    return false;
  }
#ifdef TEST_SOAK
  if ((delays >= 51 && delays < 59) || delays >= 111) {
#elif CONFIG_MOTOLINK_N16R8_GPX_BENCH
  if (delays >= 27) {  // Last fix on tick 23, then two band batches for no fix.
#else
  if (delays >= 17) {
    assert(generation == (std::getenv("NAV_STREAM") ? 7u : 4u));
#endif
    for (std::size_t i = 0; i < count; ++i)
      assert(pixels[i] != 0xF79F && pixels[i] != 0xBAFE && pixels[i] != 0xCEBF);
  }
  if (std::getenv("TEST_BUSY") && delays >= 15 && delays < 20 &&
      (delays >= 17 || row >= 64)) {
    std::fprintf(stderr, "BUSY %u %u %u\n", delays, generation, row);
    return false;
  }
#if defined(TEST_SOAK) || defined(TRIP_PREVIEW)
  if (const char* path = std::getenv("BAND_TRACE")) {
    static auto* trace = std::fopen(path, "wb");
    assert(trace);
    const uint32_t header[] = {delays, row};
    assert(std::fwrite(header, sizeof(header), 1, trace) == 1);
    assert(std::fwrite(pixels, sizeof(*pixels), count, trace) == count);
#ifdef TEST_SOAK
    reset_sink = std::getenv("RESET_PANEL") && delays == 51 && row == 64;
    if (std::getenv("RESET_SERIES")) {
      reset_sink = ((delays >= 27 && delays <= 30) || (delays >= 49 && delays <= 52) ||
                    delays == 85 || delays == 86) && row == (delays % 4 + 3) * 16;
    }
    if (reset_sink) { expected_row = 0; return true; }
#endif
  }
#endif
  expected_row += 16;
  return true;
}
#endif

extern "C" void app_main();
int main(int argc, char** argv) {
#ifdef TEST_SD_NAV
  std::setbuf(stdout, nullptr); // Preserve ordering with the simulated writer trace.
#endif
  if (argc == 2) {
    if (std::strcmp(argv[1], "owned") == 0) uart_setup = UartSetup::owned;
    else if (std::strcmp(argv[1], "config-error") == 0) uart_setup = UartSetup::config_error;
    else if (std::strcmp(argv[1], "console-loss") == 0) test_console_loss = true;
    else if (std::strcmp(argv[1], "install-error") == 0) uart_setup = UartSetup::install_error;
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
    else if (std::strcmp(argv[1], "batch-loss") == 0) test_batch_loss = true;
    else if (std::strcmp(argv[1], "capacity-age") == 0) test_capacity_age = true;
    else if (std::strcmp(argv[1], "trip-rename-error") == 0) {
      test_trip_overflow = true;
      fail_snapshot_rename = true;
    }
    else if (std::strcmp(argv[1], "trip-overflow") == 0) test_trip_overflow = true;
    else if (std::strcmp(argv[1], "restart-guard") == 0) test_restart_guard = true;
    else if (std::strcmp(argv[1], "sd-mount-failure") == 0) fail_sd_mount = true;
    else if (std::strcmp(argv[1], "sd-worker-failure") == 0) fail_sd_worker = true;
#endif
    else return 2;
  } else if (argc != 1) return 2;
  try {
    app_main();
    return 1;
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
  } catch (const Restart&) {
    if (delays != 19 || next_read != 19) {
      std::fprintf(stderr, "unexpected restart on tick %u\n", delays);
      return 43;
    }
    return 0;
#endif
  } catch (const Done&) {
#ifdef OMNIRIQ_TEST_GNSS_ASYNC
    if (test_restart_guard) return 44;
    assert(worker_attempts == (fail_sd_mount ? 0u : 1u));
#endif
    assert(resets == read_count);
    assert(next_read == (uart_setup == UartSetup::normal ? read_count : 0));
    assert(config_calls == (uart_setup == UartSetup::owned ? 0u : 1u));
    assert(install_calls == (uart_setup == UartSetup::owned || uart_setup == UartSetup::config_error ? 0u : 1u));
#ifdef OMNIRIQ_TEST_IMU
#ifdef TEST_NAV_LINK
    assert(heap_queries == 2);
    assert(sampled == 7);
#else
    assert(sampled == 7 && notify_attempts == (std::getenv("IMU_CYCLE") ? 3u : 2u));
#endif
#endif
#ifdef OMNIRIQ_TEST_GNSS_ACTIVE
    assert(next_gps_read == (std::getenv("UART1_FAIL") ? 0u : read_count));
    if (gps_uart.end() != ESP_OK || gps_installed) return 1;
#endif
  }
}

#ifdef TEST_SOAK
#include "motolink/esp_lcd_band_bridge.hpp"

using Lcd = motolink::EspLcdBandBridge;
struct Panel {
  Io io{};
  unsigned calls = 0;
  int row = -1;
  const void* data = nullptr;
};

int esp_lcd_panel_draw_bitmap(Panel* panel, int x, int y, int end, int bottom, const void* data) {
  assert(x == 0 && end == 240 && bottom == y + 16);
  panel->row = y;
  panel->data = data;
  ++panel->calls;
  return ESP_OK;
}

// Shadow the synchronous reference sink with an independent display task step.
void observe_lcd(uint32_t generation, const motolink::NavigationFrame& frame,
                 const motolink::MapObservation& map) {
  const char* path = std::getenv("LATE_LCD_TRACE");
  if (!path || delays < 27 || delays > 111) return;
  alignas(4) static uint16_t pixels[Lcd::words], held[Lcd::words];
  static Panel panel;
  static Lcd lcd(pixels, 2);  // Synthetic polling budget, no elapsed-time claim.
  using State = Lcd::State;
  auto poll = [&] { return lcd.poll(generation, frame, &map); };
  if (!panel.calls) {
    assert(delays == 27 && lcd.attach(&panel, &panel.io));
    for (int row = 0; row <= 96; row += 16) {
      if (row) panel.io.finish();
      assert(poll() == Lcd::Result::pending && panel.row == row);
    }
    assert(panel.data == pixels);
    std::memcpy(held, pixels, sizeof held);
  }
  assert(poll() == Lcd::Result::pending && !lcd.confirmed());
  const auto snapshot = lcd.status();
  assert(snapshot.state == (delays == 27 ? State::in_flight : State::prolonged));
  assert(snapshot.unanswered_polls == lcd.status().unanswered_polls);
  assert(!snapshot.last_late_ticket);
  assert(panel.calls == 7 && !std::memcmp(held, pixels, sizeof held));
  if (delays != 111) return;
  auto* out = std::fopen(path, "wb");
  assert(out);
  panel.io.finish();  // Only one late callback for the borrowed row.
  assert(lcd.status().state == State::late && lcd.status().state == State::late);
  for (int row = 0; row < 240; row += 16) {
    assert(poll() == Lcd::Result::pending && panel.row == row);
    assert(lcd.status().last_late_ticket == 7 && lcd.status().unanswered_polls == 0);
    assert(lcd.status().state == State::in_flight);
    assert(std::fwrite(panel.data, sizeof pixels, 1, out) == 1);
    panel.io.finish();
  }
  assert(poll() == Lcd::Result::idle && lcd.confirmed() && panel.calls == 22);
  assert(std::fclose(out) == 0);
}
#endif
