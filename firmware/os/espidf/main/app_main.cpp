#include <cstdio>
#include <cstring>
#include <cstdint>
#include "sdkconfig.h"
#if CONFIG_MOTOLINK_N16R8_CANDIDATE && CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
#include <atomic>
#define OMNIRIQ_WORKER_MOUNT 1
#endif
#if CONFIG_MOTOLINK_BENCH_BUILD_ID && CONFIG_MOTOLINK_IMU_POLL_STATS && CONFIG_MOTOLINK_BLE_ENABLED \
    && !CONFIG_MOTOLINK_GNSS_ENABLED && !CONFIG_MOTOLINK_STORAGE_ENABLED
#define OMNIRIQ_IMU_ONLY_CAPTURE 1
#endif
#if (CONFIG_MOTOLINK_N16R8_BLE_BENCH && CONFIG_MOTOLINK_GNSS_DEMO_ROUTE && CONFIG_MOTOLINK_BENCH_BUILD_ID) || defined(OMNIRIQ_IMU_ONLY_CAPTURE)
#include "esp_random.h"
#define MOTOLINK_USB_BOOT_MARKER 1
#endif
#if CONFIG_MOTOLINK_BENCH_INTERNAL_HEAP
#include "esp_heap_caps.h"
#endif
#include "driver/uart.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "motolink/core.hpp"
#include "motolink/console_line.hpp"
#include "motolink/console_status.hpp"
#include "motolink/display_state.hpp"
#include "motolink/nmea.hpp"
#if CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
#include "motolink/gnss_demo_route.hpp"
#ifdef TEST_NAV_LINK
#ifdef TEST_SOAK
bool demo_reset();
void observe_lcd(uint32_t, const motolink::NavigationFrame&, const motolink::MapObservation&);
#endif
bool demo_sink_ready(uint32_t, unsigned, const uint16_t*, std::size_t);
#endif
#include "motolink/navigation_band_commit.hpp"
#endif
#if CONFIG_MOTOLINK_N16R8_BLE_BENCH && CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
#include "motolink/gnss_uart.hpp"
#endif
#include "motolink/imu.hpp"
#include "motolink/imu_telemetry.hpp"
#include "motolink/ble.hpp"
#include "motolink/storage.hpp"
#if CONFIG_MOTOLINK_STORAGE_PROBE
#include "motolink/storage_probe.hpp"
#endif
#if CONFIG_MOTOLINK_GNSS_STORAGE_PROBE
#include "motolink/gnss_storage_probe.hpp"
#endif
#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
#include "motolink/bench_route_import.hpp"
#endif
#if defined(OMNIRIQ_WORKER_MOUNT) || CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
#define OMNIRIQ_TRIP_LIST 1
#ifndef MOTOLINK_STORAGE_MOUNT_PATH
#define MOTOLINK_STORAGE_MOUNT_PATH "/sdcard"
#endif
#include "motolink/bench_trip_list.hpp"
#endif
#include <mutex>
#include "motolink/gnss_trip_writer.hpp"
#include "motolink/trip_badge.hpp"
#include "motolink/local_route_observation.hpp"
#include "motolink/minimap_observation.hpp"
#if CONFIG_MOTOLINK_NAV_RASTER_BENCH
#include "motolink/navigation_band_commit.hpp"
#endif
#include "motolink/obd_fault_presentation.hpp"
#elif CONFIG_MOTOLINK_GNSS_TRIP_BENCH
#include "motolink/gnss_trip_session.hpp"
#endif
#include "motolink/can.hpp"
#include "motolink/status.hpp"
#include "motolink/board.hpp"
#include "motolink/board_readiness.hpp"

#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
#include "motolink/bench_lcd.hpp"
#include "motolink/bench_imu_timing.hpp"
#include "hal/spi_types.h"
extern "C" __attribute__((weak)) int motolink_bench_panel_spi_host() { return -1; }
#include "esp_attr.h"
extern "C" __attribute__((weak)) bool motolink_bench_panel(
    esp_lcd_panel_handle_t*, esp_lcd_panel_io_handle_t*) { return false; }
namespace {
DMA_ATTR uint16_t lcd_pixels[motolink::EspLcdBandBridge::words];
motolink::BenchLcd lcd(lcd_pixels, CONFIG_MOTOLINK_LCD_POLL_BUDGET);
bool lcd_active = false;
TaskHandle_t lcd_handle = nullptr;  // Task remains alive after a rejected draw.
void lcd_worker(void*) {
  for (;;) {
    lcd.service();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
const char* init_lcd() {
  // Reserve the configured IMU host even if its first initialization failed.
  const int host = motolink_bench_panel_spi_host();
  if (host != SPI2_HOST && host != SPI3_HOST) return "host_unsupported";
  if (host == CONFIG_MOTOLINK_IMU_SPI_HOST) return "imu_host_reserved";
  esp_lcd_panel_handle_t panel = nullptr;
  esp_lcd_panel_io_handle_t io = nullptr;
  if (!motolink_bench_panel(&panel, &io)) return "panel_unavailable";
  if (!lcd.attach(panel, io)) return "bridge_attach_failed";
  if (xTaskCreate(lcd_worker, "bench_lcd", 4096, nullptr, 3, &lcd_handle) != pdPASS) {
    lcd_handle = nullptr;
    // Exclusive IO, just attached. No worker or producer has submitted a band.
    const esp_lcd_panel_io_callbacks_t empty{};
    const auto err = esp_lcd_panel_io_register_event_callbacks(io, &empty, nullptr);
    if (err != ESP_OK) ESP_LOGE("motolink", "LCD callback cleanup failed (0x%x)", static_cast<unsigned>(err));
    return "task_create_failed";
  }
  lcd_active = true;
  return "task_started";
}
}
extern "C" void motolink_bench_panel_reset() { lcd.reset(); }
#endif

#ifdef TEST_TRIP_MARK
void capture_trip_band(unsigned, unsigned, const uint16_t*, bool);
#endif
namespace {
#ifdef MOTOLINK_USB_BOOT_MARKER
// Generated once while the BLE controller supplies entropy. RAM only.
char boot_marker[33]{};
void init_boot_marker() {
  uint8_t bytes[16];
  esp_fill_random(bytes, sizeof bytes);
  constexpr char hex[] = "0123456789abcdef";
  bool nonzero = false;
  for (unsigned i = 0; i < sizeof bytes; ++i) {
    nonzero |= bytes[i] != 0;
    boot_marker[2*i] = hex[bytes[i] >> 4];
    boot_marker[2*i+1] = hex[bytes[i] & 15];
  }
  if (!nonzero) boot_marker[0] = 0;
}
#endif
constexpr char tag[] = "motolink";
motolink::Core core;
motolink::Nmea gnss;
motolink::Imu imu;
motolink::ImuSample last_imu_sample;
motolink::ImuTelemetry imu_telemetry;
#if CONFIG_MOTOLINK_IMU_POLL_STATS
motolink::ImuPollStats imu_poll_stats;
motolink::ImuNotifyStats imu_notify_stats;
bool imu_poll_seen = false;
#endif
motolink::Ble ble;
motolink::Storage storage;
#if CONFIG_MOTOLINK_GNSS_STORAGE_PROBE
motolink::GnssStorageProbe gnss_storage_probe;
#endif
#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
using AsyncTrip = motolink::GnssTripWriter<8>;
AsyncTrip async_trip{storage};
#ifdef OMNIRIQ_TRIP_LIST
motolink::BenchTripList<AsyncTrip> trip_list;
#endif
motolink::TripBadge trip_badge;
struct CachedCapacity {
  motolink::Storage::Capacity bytes;
  uint32_t started_ms = 0;
  bool valid = false;
};
std::mutex sd_capacity_lock;
CachedCapacity cached_sd;
CachedCapacity sd_capacity_snapshot() {
  std::lock_guard<std::mutex> lock(sd_capacity_lock);
  return cached_sd;
}
unsigned long legacy_capacity(uint64_t bytes) {
  return static_cast<unsigned long>(bytes > UINT32_MAX ? UINT32_MAX : bytes);
}
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
TaskHandle_t sd_worker_handle = nullptr;  // Only a successfully mounted worker lives until reboot.
#endif
#ifdef OMNIRIQ_WORKER_MOUNT
enum class Mount { pending, failed, ready };
std::atomic<Mount> mount_result{Mount::pending};
Mount console_mount = Mount::pending;
#endif
bool sd_worker_ready = false;  // Console task only.
#else
#if CONFIG_MOTOLINK_GNSS_TRIP_BENCH
using GnssTrip = motolink::GnssTripSession<1>;
GnssTrip gnss_trip{storage};
uint32_t gnss_trip_start_ms = 0;
#endif
#endif
motolink::Can can;
motolink::MotoCanClient motocan;
motolink::PowerMonitor power;
motolink::StatusLed status_led;
motolink::ServiceButton service_btn;

std::uint32_t now_ms() {
  return static_cast<std::uint32_t>(esp_timer_get_time() / 1000);
}

#if CONFIG_MOTOLINK_GNSS_DEMO_ROUTE && !(CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH)
static motolink::GnssDemoRoute demo;
#endif

#if CONFIG_MOTOLINK_NAV_RASTER_BENCH || CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
constexpr unsigned raster_size = 240;
constexpr unsigned raster_band_rows = motolink::NavigationBandRaster::max_rows;
// One static band, no full framebuffer, not DMA memory. Only the main task
// uses this buffer, on request or when the demo frame changes.
uint16_t raster_scratch[raster_size * raster_band_rows];
#if CONFIG_MOTOLINK_TRIP_MARK_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
// Both digest sinks consume the main task's scratch synchronously.
void mark_trip_band(unsigned row, unsigned rows) {
  static_assert(raster_size == 240, "Recorder strip requires the bench dial");
#ifdef TEST_TRIP_MARK
  capture_trip_band(row, rows, raster_scratch, false);
#endif
  motolink::NavigationBandRaster::trip_mark(trip_badge.mark(), row, rows, raster_scratch);
#ifdef TEST_TRIP_MARK
  capture_trip_band(row, rows, raster_scratch, true);
#endif
}
#endif
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
using LocalImport = motolink::BenchRouteImport<8>;
LocalImport local_route(async_trip, raster_size, raster_scratch, raster_size * raster_band_rows);
uint64_t local_request = 0;  // Main task only.
constexpr char load_command[] = "GPX_LOAD 3 LEFT";
// Main writes before request_read releases the writer lock. The worker
// dereferences this stable address only inside service_read_step.
char local_path[sizeof(MOTOLINK_STORAGE_MOUNT_PATH "/DEMO1.GPX")];

bool is_local_load(const char* line) {
  constexpr auto n = sizeof(load_command) - 1;
  return !std::strncmp(line, load_command, n) &&
         (!line[n] || (line[n] == ' ' && line[n + 1] >= '1' && line[n + 1] <= '9' && !line[n + 2]));
}

constexpr unsigned slot_count = 10;
unsigned checking_slot = slot_count;  // Console only, slot_count means idle.

bool queue_local_load(unsigned slot) {
  if (local_request) return false;  // Never redirect an outstanding read.
  if (slot >= slot_count) return false;
  if (slot) std::snprintf(local_path, sizeof(local_path), "%s/DEMO%c.GPX", MOTOLINK_STORAGE_MOUNT_PATH, '0' + int(slot));
  else std::strcpy(local_path, MOTOLINK_STORAGE_MOUNT_PATH "/DEMO.GPX");
  local_request = local_route.request(3, motolink::TurnCue::left);
  return local_request != 0;
}

void poll_slot_list() {
  const auto state = local_route.check_only(local_request);
  if (state == LocalImport::Result::reading) return;
  local_request = 0;
  if (state != LocalImport::Result::stale) {
    using Failure = LocalImport::Failure;
    const auto failure = local_route.last_failure();
    const char* status = state == LocalImport::Result::ready ? "compatible" :
                         failure == Failure::missing ? "missing" :
                         failure == Failure::invalid ? "invalid" : "unverified";
    std::printf("{\"gpx_slot\":%u,\"status\":\"%s\"}\n", checking_slot, status);
    if (++checking_slot == slot_count) {
      std::puts("{\"gpx_list\":\"done\"}");
      return;
    }
    if (queue_local_load(checking_slot)) return;
  }
  checking_slot = slot_count;
  std::puts("{\"error\":\"gpx_list_incomplete\"}");
}

#if !CONFIG_MOTOLINK_IMU_ENABLED
bool local_digest(uint32_t& hash) {
  hash = 2166136261u;
  for (unsigned row = 0; row < raster_size;) {
    const auto band = local_route.acquire();
    if (!band.ticket) return false;
    const bool valid = band.row == row && band.rows && band.rows <= raster_band_rows &&
                       band.words == band.rows * raster_size;
    if (valid) {
#if CONFIG_MOTOLINK_TRIP_MARK_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
      mark_trip_band(row, band.rows);
#endif
      for (size_t i = 0; i < band.words; ++i) {
        hash = (hash ^ (band.pixels[i] & 255u)) * 16777619u;
        hash = (hash ^ (band.pixels[i] >> 8)) * 16777619u;
      }
    }
    if (!local_route.complete(band.ticket, valid) || !valid) return false;
    row += band.rows;
  }
  return true;
}
#endif
#endif

#if CONFIG_MOTOLINK_GNSS_DEMO_ROUTE && CONFIG_MOTOLINK_IMU_ENABLED
motolink::DisplayCommitResult pump_demo(const motolink::NavigationFrame& frame,
                                       const motolink::MapObservation& obs,
                                       bool changed, uint32_t& digest) {
  static motolink::NavigationBandCommit output(raster_size, raster_scratch,
                                                raster_size * raster_band_rows);
  static uint32_t generation = 0, hash = 0;
  if (changed) {
    ++generation;
    hash = 2166136261u;
  }
#ifdef TEST_SOAK
  observe_lcd(generation, frame, obs);
#endif
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
  if (lcd_active) {
    using Result = motolink::EspLcdBandBridge::Result;
    const auto state = lcd.poll(generation, frame, obs, [](const auto& band) {
      motolink::NavigationBandRaster::trip_mark(trip_badge.mark(), band.row, band.rows, lcd_pixels);
      for (std::size_t i = 0; i < band.words; ++i) {
        hash = (hash ^ (lcd_pixels[i] & 255u)) * 16777619u;
        hash = (hash ^ (lcd_pixels[i] >> 8)) * 16777619u;
      }
    });
    if (state == Result::rejected || state == Result::unavailable) {
      lcd_active = false;  // Quarantine the DMA band. Resume with independent scratch.
      return motolink::DisplayCommitResult::interrupted;
    }
    digest = hash;
    return lcd.confirmed() ? motolink::DisplayCommitResult::committed
                           : motolink::DisplayCommitResult::busy;
  }
#endif
  // A bounded amount of work per loop, even with an always-ready sink.
  const auto result = output.try_present(generation, frame, &obs, 8,
      [&](unsigned row, unsigned, const uint16_t* pixels, std::size_t count) {
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
        mark_trip_band(row, count / raster_size);
#endif
#ifdef TEST_NAV_LINK
        if (!demo_sink_ready(generation, row, pixels, count)) return false;
#ifdef TEST_SOAK
        if (demo_reset()) output.invalidate();
#endif
#else
        (void)row;
#endif
        for (std::size_t i = 0; i < count; ++i) {
          hash = (hash ^ (pixels[i] & 0xffu)) * 16777619u;
          hash = (hash ^ (pixels[i] >> 8)) * 16777619u;
        }
        return true;
      });
  digest = hash;
  return result;
}
#endif

#if CONFIG_MOTOLINK_NAV_RASTER_BENCH || !CONFIG_MOTOLINK_IMU_ENABLED
bool raster_digest(const motolink::NavigationFrame& frame,
                   const motolink::MapObservation& obs, uint32_t& digest, bool live = false) {
  (void)live;
  motolink::NavigationBandCommit render(raster_size, raster_scratch,
                                        raster_size * raster_band_rows);
  unsigned next_row = 0;
  uint32_t hash = 2166136261u;
  const auto status = render.present(frame, &obs, [&](unsigned row, unsigned rows,
      const uint16_t* pixels, std::size_t count) {
    if (row != next_row || rows == 0 || rows > raster_band_rows ||
        count != rows * raster_size) return false;
#if CONFIG_MOTOLINK_TRIP_MARK_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
    if (live) mark_trip_band(row, rows);
#endif
    for (std::size_t i = 0; i < count; ++i) {
      hash = (hash ^ (pixels[i] & 0xffu)) * 16777619u;
      hash = (hash ^ (pixels[i] >> 8)) * 16777619u;
    }
    next_row += rows;
    return true;
  });
  digest = hash;
  return status == motolink::DisplayCommitResult::committed && next_row == raster_size;
}
#endif
#endif

#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
void sd_task(void*) {
#ifdef OMNIRIQ_WORKER_MOUNT
  // Keep even a stalled mount off the input loop. No retry or media polling.
  if (mount_result.load() == Mount::pending) {
    const bool mounted = storage.begin(now_ms());
    mount_result.store(mounted ? Mount::ready : Mount::failed);
    if (!mounted) {
      ESP_LOGE(tag, "SD mount failed");
      // No open trip or queued work before ready. FreeRTOS reclaims this task.
      vTaskDelete(nullptr);
      return;
    }
  }
#endif
  static uint32_t last_sync = now_ms();
  static uint32_t last_cache = last_sync - 1000;
  while (true) {
    const auto now = now_ms();
    if (now - last_sync >= 1000) {
      last_sync = now;
      if (!async_trip.sync_open_log()) ESP_LOGE(tag, "Storage flush failed");
    }
    bool operated = async_trip.service_one();
#ifdef OMNIRIQ_TRIP_LIST
    if (!operated) operated = trip_list.service(async_trip);
#endif
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
    if (!operated) operated = local_route.service(local_path);
#endif
    // START reserves the worker even before the first fix opens a file.
    // Check ownership without holding the queue lock during the FAT query.
    if (!operated && now - last_cache >= 1000 && !async_trip.busy()) {
      last_cache = now;
      CachedCapacity sample;
      sample.started_ms = now_ms();  // A slow FAT query must not look newly sampled.
      sample.valid = storage.read_capacity(sample.bytes);
      std::lock_guard<std::mutex> lock(sd_capacity_lock);
      cached_sd = sample;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// Uses local objects and synthetic chainage. Never touches live GNSS,
// routing, trip state, persistent storage, or a display.
void print_navigation_replay(uint32_t tick, motolink::NavigationLayout selected,
                             bool demonstrate_switch = false, bool render_raster = false) {
  using namespace motolink;
  ManeuverTracker tracker;
  NavigationPresentation display;
  tracker.begin_route(1);
  tracker.select(demonstrate_switch
      ? (selected == NavigationLayout::arrow ? NavigationLayout::minimap : NavigationLayout::arrow)
      : selected);
  constexpr uint32_t path[] = {0, 90000, 180000};
  constexpr MapPointMm vertices[] = {{0, 0}, {90000, 0}, {90000, 90000}};
  const MapObservation approach_geometry{
      1, 1, 1, {true, 0, 60000, tick + 200}, path, vertices, 3, 2};
  const MapObservation resumed_geometry{
      1, 3, 1, {true, 1, 30000, tick + 820}, path, vertices, 3, 2};
  const auto point_count = [](const NavigationFrame& frame, const MapObservation& obs) {
    MapSlice slice;
    return make_map_slice(frame, obs, slice) ? static_cast<unsigned>(1 + slice.count) : 0u;
  };
  auto sample = [&](uint32_t sequence, const RoutePosition& position) {
    return apply_local_route_observation(tracker, 1, sequence, 1, path, 3,
                                         position, 2, TurnCue::left);
  };
  sample(0, {true, 0, 0, tick});
  const auto initial = display.draw(tracker, true, tick, 1000, false);
  sample(1, {true, 0, 60000, tick + 200});
  const auto approaching = display.draw(tracker, true, tick + 200, 1000, false);
  const auto settled = display.draw(tracker, true, tick + 460, 1000, false);
  tracker.select(selected);
  const auto switch_start = display.draw(tracker, true, tick + 460, 1000, false);
  const auto switch_middle = display.draw(tracker, true, tick + 590, 1000, false);
  const auto switch_end = display.draw(tracker, true, tick + 720, 1000, false);
  const auto same_cue_and_arc = [&](const NavigationFrame& frame) {
    return frame.arc_visible && frame.cue.turn == settled.cue.turn &&
        frame.cue.meters == settled.cue.meters && frame.arc_permyriad == settled.arc_permyriad;
  };
  sample(2, {false, 0, 0, tick + 800});
  const auto late = sample(3, {true, 0, 60000, tick + 800});
  // No draw was made with fix_current=false, as can happen on a slow panel.
  const auto waiting = display.draw(tracker, true, tick + 810, 1000, true);
  sample(3, {true, 1, 30000, tick + 820});
  const auto resumed = display.draw(tracker, true, tick + 820, 1000, true);
#if CONFIG_MOTOLINK_NAV_RASTER_BENCH
  if (render_raster) {
    uint32_t arrow = 0, fade = 0, map = 0, lost = 0, recovered = 0;
    if (!raster_digest(settled, approach_geometry, arrow) ||
        !raster_digest(switch_middle, approach_geometry, fade) ||
        !raster_digest(switch_end, approach_geometry, map) ||
        !raster_digest(waiting, approach_geometry, lost) ||
        !raster_digest(resumed, resumed_geometry, recovered)) {
      std::puts("{\"error\":\"nav_raster_failed\"}");
      return;
    }
    std::printf("{\"nav_raster\":\"synthetic\",\"size\":%u,\"band_rows\":%u,"
                "\"scratch_bytes\":%u,\"fnv1a_rgb565le\":{\"arrow\":\"%08lx\","
                "\"fade\":\"%08lx\",\"map\":\"%08lx\","
                "\"waiting\":\"%08lx\",\"recovered\":\"%08lx\"}}\n",
                raster_size, raster_band_rows, static_cast<unsigned>(sizeof(raster_scratch)),
                static_cast<unsigned long>(arrow), static_cast<unsigned long>(fade),
                static_cast<unsigned long>(map), static_cast<unsigned long>(lost),
                static_cast<unsigned long>(recovered));
    return;
  }
#else
  (void)render_raster;
#endif
  std::printf(
      "{\"nav_replay\":\"synthetic\",\"start_m\":%lu,\"approach_m\":%lu,"
      "\"approach_arc_before\":%u,\"approach_arc_settled\":%u,\"approach_map\":%u,"
      "\"old_match_rejected\":%s,\"waiting_for_match\":%s,\"waiting_cue_hidden\":%s,"
      "\"resume_m\":%lu,\"resume_arc\":%u,\"resume_left\":%s,"
      "\"selected_view\":\"%s\",\"map_at_switch\":%u,\"map_mid_fade\":%u,"
      "\"map_after_fade\":%u,\"cue_and_arc_unchanged\":%s,",
      static_cast<unsigned long>(initial.cue.meters),
      static_cast<unsigned long>(approaching.cue.meters),
      static_cast<unsigned>(approaching.arc_permyriad),
      static_cast<unsigned>(settled.arc_permyriad),
      static_cast<unsigned>(settled.minimap_opacity),
      late == RouteObservationResult::ignored ? "true" : "false",
      waiting.status == NavigationFrameStatus::matching ? "true" : "false",
      waiting.cue.turn == TurnCue::none && !waiting.arc_visible && waiting.minimap_opacity == 0 ? "true" : "false",
      static_cast<unsigned long>(resumed.cue.meters),
      static_cast<unsigned>(resumed.arc_permyriad),
      resumed.cue.turn == TurnCue::left ? "true" : "false",
      switch_end.layout == NavigationLayout::arrow ? "arrow" : "minimap",
      static_cast<unsigned>(switch_start.minimap_opacity),
      static_cast<unsigned>(switch_middle.minimap_opacity),
      static_cast<unsigned>(switch_end.minimap_opacity),
      same_cue_and_arc(switch_start) && same_cue_and_arc(switch_middle) &&
      same_cue_and_arc(switch_end) ? "true" : "false");
  // The trace follows the same observation as the cue, including a fade
  // out while arrow view is selected. Zero means no permitted geometry.
  std::printf(
      "\"map_points_at_switch\":%u,\"map_points_mid_fade\":%u,"
      "\"map_points_after_fade\":%u,\"map_points_waiting\":%u,"
      "\"map_points_resumed\":%u,\"map_points_old_after_resume\":%u}\n",
      point_count(switch_start, approach_geometry),
      point_count(switch_middle, approach_geometry),
      point_count(switch_end, approach_geometry),
      point_count(waiting, approach_geometry),
      point_count(resumed, resumed_geometry),
      point_count(resumed, approach_geometry));

}

// No bus access, vehicle identity, or catalog. This checks presentation
// against synthetic test inputs only; all output is tagged synthetic.
void print_dtc_replay() {
  using namespace motolink;
  using State = ObdFaultViewState;
  ObdFaultSession session;
  constexpr uint32_t source = 1;
  using Ticket = ObdFaultSession::Ticket;
  auto read = [&](Ticket ticket, uint64_t tick) {
    return ObdFaultPresentation::read(session, ticket, source, tick,
                                      {ticket, source, nullptr});
  };
  auto state_is = [&](Ticket ticket, uint64_t tick, State expected) {
    const auto view = read(ticket, tick);
    return view.state() == expected && view.count() == 0;
  };
  auto ticket = session.begin(source, 0, 25);
  const bool waiting = state_is(ticket, 0, State::waiting);
  const bool no_reply = session.complete(ticket, source, 5, ObdFaultInput::no_response, nullptr, 0) &&
                        state_is(ticket, 5, State::no_response);

  ticket = session.begin(source, 30, 25);
  const bool zero_codes = session.complete(ticket, source, 31, ObdFaultInput::complete, nullptr, 0) &&
                          state_is(ticket, 31, State::no_codes);
  ticket = session.begin(source, 60, 25);
  constexpr ObdFaultCode fixture[] = {{"U3FFE", 5}};
  ObdFaultRow row;
  bool unassociated = false;
  if (session.complete(ticket, source, 61, ObdFaultInput::complete, fixture, 1)) {
    const auto view = read(ticket, 61);
    unassociated = view.state() == State::codes && view.count() == 1 &&
                   view.row(0, nullptr, 0, row) && !row.circuit && !row.document_ref;
  }
  const bool expired = state_is(ticket, 85, State::expired);
  session.invalidate();
  const bool unavailable = state_is(ticket, 86, State::unavailable);
  auto flag = [](bool value) { return value ? "true" : "false"; };
  std::printf(
      "{\"dtc_replay\":\"synthetic\",\"waiting\":%s,\"no_response\":%s,"
      "\"complete_without_codes\":%s,\"unassociated_code\":",
      flag(waiting), flag(no_reply), flag(zero_codes));
  if (unassociated) std::printf("\"%s\"", row.code.data());
  else std::printf("null");
  std::printf(",\"expired\":%s,\"after_invalidate_unavailable\":%s}\n",
              flag(expired), flag(unavailable));
}

void report_async_trip(uint32_t now) {
  AsyncTrip::Result result{};
  if (!async_trip.take_result(result)) return;
  using End = motolink::TripBadge::End;
  if (result.outcome == AsyncTrip::Outcome::empty) {
    trip_badge.finish(End::empty, now);
    std::printf("{\"gnss_trip\":\"empty\"}\n");
  } else if (result.outcome == AsyncTrip::Outcome::failed) {
    trip_badge.finish(End::failed, now);
    std::printf("{\"error\":\"gnss_trip_write_failed\"}\n");
  } else {
    trip_badge.finish(result.outcome == AsyncTrip::Outcome::saved ? End::saved : End::incomplete, now);
    std::printf("{\"gnss_trip\":\"%s\",\"file\":\"%s\",\"dropped\":%lu}\n",
        result.outcome == AsyncTrip::Outcome::saved ? "saved" : "saved_with_drops",
        result.file.name, static_cast<unsigned long>(result.dropped));
  }
  std::fflush(stdout);
}
#endif

constexpr int console_events_per_poll = 8;

// A full queue cannot prove continuity: the driver's ISR can drop an
// event when the queue is full. Ring pressure alone is not data loss.
bool console_input_lost(QueueHandle_t queue) {
  uart_event_t event{};
  bool loss = false;
  for (int i = 0; i < console_events_per_poll; ++i) {
    if (xQueueReceive(queue, &event, 0) != pdTRUE) return loss;
    loss |= event.type == UART_BREAK || event.type == UART_FIFO_OVF ||
            event.type == UART_FRAME_ERR || event.type == UART_PARITY_ERR;
  }
  return true;
}

bool init_command_console(QueueHandle_t& events) {
  // Console uses the DevKit USB-to-UART connector (UART0, 115200).
  if (uart_is_driver_installed(UART_NUM_0)) {
    ESP_LOGE(tag, "UART0 command console disabled: driver already installed");
    return false;
  }
  uart_config_t console_config = {};
  console_config.baud_rate = 115200;
  console_config.data_bits = UART_DATA_8_BITS;
  console_config.parity = UART_PARITY_DISABLE;
  console_config.stop_bits = UART_STOP_BITS_1;
  console_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  console_config.source_clk = UART_SCLK_DEFAULT;
  const auto config_error = uart_param_config(UART_NUM_0, &console_config);
  if (config_error != ESP_OK) {
    ESP_LOGE(tag, "UART0 command console configuration failed (0x%x)", static_cast<unsigned>(config_error));
    return false;
  }
  const auto install_error = uart_driver_install(UART_NUM_0, 2048, 0, console_events_per_poll, &events, 0);
  if (install_error != ESP_OK) {
    ESP_LOGE(tag, "UART0 command console driver unavailable (0x%x)", static_cast<unsigned>(install_error));
    return false;
  }
  if (!events) {
    ESP_LOGE(tag, "UART0 command console driver has no event queue");
    uart_driver_delete(UART_NUM_0);
    return false;
  }
  return true;
}

void update_readiness(uint32_t modules) {
  const auto previous = core.status().state;
  motolink::check_board_readiness(core, modules, CONFIG_MOTOLINK_GNSS_ENABLED,
      CONFIG_MOTOLINK_IMU_ENABLED, CONFIG_MOTOLINK_IMU_ENABLED && CONFIG_MOTOLINK_BLE_ENABLED,
      ble.state());
  const auto current = core.status();
  if (previous != motolink::State::fault && current.state == motolink::State::fault) {
    ESP_LOGE(tag, "Required module unavailable; fault=%u", static_cast<unsigned>(current.fault_code));
  }
}

void print_json_status(uint32_t now, uint32_t modules) {
  const auto status = core.status();
  const auto nav = gnss.navigation(now);
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_BT);
#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
  const bool card = (modules & motolink::MOD_STORAGE) != 0;
#else
  const bool card = storage.is_card_present();
#endif
  motolink::write_console_status(stdout, status, esp_get_free_heap_size(),
      CONFIG_MOTOLINK_GNSS_ENABLED, nav.valid, (modules & motolink::MOD_IMU) != 0,
      ble.state(), card, can.state() == motolink::CanState::running, mac);
  std::fflush(stdout);
}

void print_imu_stats(const decltype(imu_telemetry)& stats = imu_telemetry) {
  std::printf("{\"valid_samples\":%lu,\"gyro_range_drops\":%lu,\"notify_queued\":%lu}\n",
      static_cast<unsigned long>(stats.valid_samples), static_cast<unsigned long>(stats.gyro_range_drops),
      static_cast<unsigned long>(stats.notify_queued));
}

#if CONFIG_MOTOLINK_IMU_POLL_STATS
void print_notify_stats(const decltype(imu_notify_stats)& stats = imu_notify_stats) {
  std::printf("{\"notify_queued\":%lu,\"not_connected\":%lu,\"not_subscribed\":%lu,"
              "\"congested\":%lu,\"stack_rejected\":%lu,\"unavailable\":%lu}\n",
              static_cast<unsigned long>(stats.queued), static_cast<unsigned long>(stats.not_connected),
              static_cast<unsigned long>(stats.not_subscribed), static_cast<unsigned long>(stats.congested),
              static_cast<unsigned long>(stats.stack_rejected), static_cast<unsigned long>(stats.unavailable));
}

void print_poll_stats(const decltype(imu_poll_stats)& stats = imu_poll_stats) {
  std::printf("{\"attempts\":%lu,\"valid\":%lu,\"not_ready\":%lu,\"read_failed\":%lu,"
              "\"temperature_invalid\":%lu,\"inactive\":%lu}\n",
              static_cast<unsigned long>(stats.attempts), static_cast<unsigned long>(stats.valid),
              static_cast<unsigned long>(stats.not_ready), static_cast<unsigned long>(stats.read_failed),
              static_cast<unsigned long>(stats.temperature_invalid), static_cast<unsigned long>(stats.inactive));
}

#endif

template <typename Poll>
void command(const char* line, uint32_t now, uint32_t modules, const Poll& poll_imu_if_due) {
  (void)now;
  (void)poll_imu_if_due;
  // SD operations or an IMU poll can outlast a fix within one batch of commands.
#if CONFIG_MOTOLINK_GNSS_STORAGE_PROBE || CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
  const auto observation_ms = now_ms();
#else
  const auto observation_ms = now;
#endif
  const auto nav = gnss.navigation(observation_ms);
  const auto& imu_sample = last_imu_sample;

  if (std::strcmp(line, "PING") == 0) {
    std::printf("{\"reply\":\"PONG\",\"protocol\":1}\n");
#ifdef OMNIRIQ_WORKER_MOUNT
  } else if (std::strcmp(line, "BENCH_MODULES") == 0) {
    // Use the same loop snapshot as STATUS. Never probe the card from UART.
    const char* sensor = !CONFIG_MOTOLINK_IMU_ENABLED ? "disabled"
                       : !(modules & motolink::MOD_IMU) ? "init_failed"
                       : motolink::imu_sample_is_fresh(imu_sample, now_ms()) ? "fresh" : "no_fresh_sample";
    const char* gps = !CONFIG_MOTOLINK_GNSS_ENABLED ? "disabled"
                    : !(modules & motolink::MOD_GNSS) ? "init_failed"
                    : nav.valid ? "current" : "uart_no_current_fix";
    const char* radio = !CONFIG_MOTOLINK_BLE_ENABLED ? "disabled"
                      : !(modules & motolink::MOD_BLE) ? "init_failed"
                      : motolink::console_ble_state(ble.state());
    const char* sd = !CONFIG_MOTOLINK_STORAGE_ENABLED ? "disabled"
                   : !sd_worker_ready ? "worker_unavailable"
                   : console_mount == Mount::pending ? "mounting"
                   : console_mount == Mount::failed ? "mount_failed" : "mounted";
    std::printf("{\"bench_modules\":{\"imu\":\"%s\",\"gnss\":\"%s\",\"ble\":\"%s\",\"sd\":\"%s\"}}\n",
                sensor, gps, radio, sd);
#endif
  } else if (std::strcmp(line, "STATUS") == 0) {
    print_json_status(observation_ms, modules);
  } else if (std::strcmp(line, "DISPLAY_STATUS") == 0) {
    const auto gps = motolink::display_gps_state(CONFIG_MOTOLINK_GNSS_ENABLED,
        (modules & motolink::MOD_GNSS) != 0, gnss.fix_state(observation_ms));
    motolink::write_display_state(stdout, motolink::make_display_state(core.status(), ble.state(), gps, nav));
  } else if (std::strcmp(line, "GNSS") == 0) {
    if (!nav.valid) std::printf("{\"fix\":false}\n");
    else std::printf("{\"fix\":true,\"lat\":%.7f,\"lon\":%.7f,\"speed_kmh\":%.2f}\n",
                     nav.latitude, nav.longitude, nav.speed_kmh);
#if CONFIG_MOTOLINK_GNSS_ENABLED
#if CONFIG_MOTOLINK_N16R8_BLE_BENCH && CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
  } else if (std::strcmp(line, "GNSS_QUALITY") == 0) {
    motolink::GnssFixDetails details{};
    if ((modules & motolink::MOD_GNSS) && gnss.fix_details(observation_ms, details)) {
      std::printf("{\"gga\":\"current\",\"quality\":%u,\"satellites\":%u,\"hdop\":%.9g}\n",
                  static_cast<unsigned>(details.quality),
                  static_cast<unsigned>(details.satellites), details.hdop);
    } else {
      const char* reason = !(modules & motolink::MOD_GNSS) ? "uart_unavailable"
                         : nav.valid ? "no_matching_gga" : "no_current_fix";
      std::printf("{\"gga\":\"%s\",\"quality\":null,\"satellites\":null,\"hdop\":null}\n", reason);
    }
  } else if (std::strcmp(line, "GNSS_RX") == 0) {
    const auto& rx = motolink::bench_gnss_rx();
    std::printf("{\"uart_started\":%s,\"rx_bytes\":%llu,\"discarded_bytes\":%llu,"
                "\"read_errors\":%llu,\"rmc_void\":%lu}\n",
                modules & motolink::MOD_GNSS ? "true" : "false",
                static_cast<unsigned long long>(rx.bytes),
                static_cast<unsigned long long>(rx.discarded),
                static_cast<unsigned long long>(rx.errors),
                static_cast<unsigned long>(gnss.latest_explicit_void().sequence));
#endif
  } else if (std::strcmp(line, "GNSS_STATS") == 0) {
    const char* fix = "no_data";
    switch (gnss.fix_state(observation_ms)) {
      case motolink::NavigationFix::no_data: break;
      case motolink::NavigationFix::no_fix: fix = "no_fix"; break;
      case motolink::NavigationFix::current: fix = "current"; break;
      case motolink::NavigationFix::stale: fix = "stale"; break;
    }
    std::printf("{\"fix_state\":\"%s\",\"rmc_accepted\":%lu,\"frames_rejected\":%lu}\n", fix,
                static_cast<unsigned long>(gnss.accepted()), static_cast<unsigned long>(gnss.rejected()));
#endif
#if CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
  } else if (std::strcmp(line, "NAV_VIEW ARROW") == 0 ||
             std::strcmp(line, "NAV_VIEW MINIMAP") == 0) {
    const bool map = std::strcmp(line, "NAV_VIEW MINIMAP") == 0;
    const auto layout = map ? motolink::NavigationLayout::minimap : motolink::NavigationLayout::arrow;
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
    local_route.select_layout(layout);
#else
    demo.select_layout(layout);
#endif
    std::puts(map ? "{\"nav_view\":\"minimap\"}" : "{\"nav_view\":\"arrow\"}");
#endif
#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
  } else if (std::strcmp(line, "DTC_REPLAY") == 0) {
    print_dtc_replay();
#if CONFIG_MOTOLINK_NAV_RASTER_BENCH
  } else if (std::strcmp(line, "NAV_RASTER") == 0) {
    if (async_trip.busy()) std::puts("{\"error\":\"nav_raster_trip_busy\"}");
    else print_navigation_replay(now, motolink::NavigationLayout::minimap, true, true);
#endif
#ifdef OMNIRIQ_TRIP_LIST
  } else if (std::strcmp(line, "GNSS_TRIP_LIST") == 0 ||
             std::strcmp(line, "GNSS_TRIP_LIST DETAIL") == 0 ||
             std::strncmp(line, "GNSS_TRIP_LIST DETAIL ", sizeof("GNSS_TRIP_LIST DETAIL ") - 1) == 0) {
    const bool detail = std::strcmp(line, "GNSS_TRIP_LIST") != 0;
    uint32_t gap = 0;
    bool distance = false;
    if (detail && line[sizeof("GNSS_TRIP_LIST DETAIL") - 1]) {
      for (const char* p = line + sizeof("GNSS_TRIP_LIST DETAIL"); *p; ++p) {
        if (*p == ' ' && std::strcmp(p, " DISTANCE") == 0) {
          distance = true;
          break;
        }
        if (*p < '0' || *p > '9' || gap > (2147483647u - (*p - '0')) / 10) {
          gap = 0;
          break;
        }
        gap = gap * 10 + (*p - '0');
      }
      if (!gap) {
        std::puts("{\"error\":\"invalid_gap_ms\"}");
        return;
      }
    }
    if (!sd_worker_ready) std::puts("{\"error\":\"gnss_trip_worker_unavailable\"}");
#ifdef OMNIRIQ_WORKER_MOUNT
    else if (console_mount != Mount::ready)
      std::puts(console_mount == Mount::pending ? "{\"error\":\"sd_mounting\"}" : "{\"error\":\"sd_not_mounted\"}");
#endif
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
    else if (local_request) std::puts("{\"error\":\"gnss_trip_busy\"}");
#endif
    else if (!trip_list.request(async_trip, detail, gap, distance)) std::puts("{\"error\":\"gnss_trip_busy\"}");
    else std::puts("{\"trip_list\":\"queued\"}");
#endif
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
  } else if (is_local_load(line) || !std::strcmp(line, "GPX_LIST")) {
    if (!sd_worker_ready) std::puts("{\"error\":\"gpx_worker_unavailable\"}");
#ifdef OMNIRIQ_WORKER_MOUNT
    else if (console_mount != Mount::ready)
      std::puts(console_mount == Mount::pending ? "{\"error\":\"sd_mounting\"}" : "{\"error\":\"sd_not_mounted\"}");
#endif
    else if (!std::strcmp(line, "GPX_LIST")) {
      if (!queue_local_load(0)) std::puts("{\"error\":\"gpx_busy\"}");
      else {
        checking_slot = 0;
        std::puts("{\"gpx_list\":\"queued\"}");
      }
    } else if (!queue_local_load(line[sizeof(load_command) - 1] ? line[sizeof(load_command)] - '0' : 0))
      std::puts("{\"error\":\"gpx_busy\"}");
    else std::puts("{\"gpx\":\"queued\"}");
#endif
  } else if (std::strcmp(line, "NAV_REPLAY") == 0) {
    print_navigation_replay(now, motolink::NavigationLayout::minimap);
  } else if (std::strcmp(line, "NAV_REPLAY ARROW") == 0) {
    print_navigation_replay(now, motolink::NavigationLayout::arrow, true);
  } else if (std::strcmp(line, "NAV_REPLAY MINIMAP") == 0) {
    print_navigation_replay(now, motolink::NavigationLayout::minimap, true);
  } else if (std::strcmp(line, "GNSS_TIME") == 0) {
    motolink::GnssReportedTime reported;
    if (!(modules & motolink::MOD_GNSS) || !gnss.reported_fix_time(observation_ms, reported)) {
      std::printf("{\"gnss_time\":\"unavailable\"}\n");
    } else {
      std::printf("{\"gnss_time\":\"receiver_reported\",\"date_ddmmyy\":\"%02u%02u%02u\","
                  "\"time_of_day_ms\":%lu}\n",
                  static_cast<unsigned>(reported.day), static_cast<unsigned>(reported.month),
                  static_cast<unsigned>(reported.year_2digit),
                  static_cast<unsigned long>(reported.time_of_day_ms));
    }
  } else if (std::strcmp(line, "GNSS_TRIP_READY") == 0) {
    // Boot prerequisites, not a media/latency check. No SD access from UART.
    const char* reason = !(modules & motolink::MOD_GNSS) ? "gnss_unavailable"
#ifdef OMNIRIQ_WORKER_MOUNT
                       : !sd_worker_ready ? "worker_unavailable"
                       : console_mount == Mount::pending ? "sd_mounting"
#endif
                       : !(modules & motolink::MOD_STORAGE) ? "sd_not_mounted"
                       : !sd_worker_ready ? "worker_unavailable"
                       : async_trip.busy() ? "trip_busy" : nullptr;
    if (reason) std::printf("{\"recorder_ready\":false,\"reason\":\"%s\"}\n", reason);
    else std::printf("{\"recorder_ready\":true}\n");
  } else if (std::strcmp(line, "GNSS_TRIP_DISPLAY") == 0) {
#if CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
    const auto badge = trip_badge.current(nav.valid);
#else
    const auto badge = trip_badge.key(now, nav.valid);
#endif
    std::printf("{\"trip_badge\":\"%s\"}\n", badge);
  } else if (std::strcmp(line, "GNSS_TRIP_START") == 0) {
    if (!(modules & motolink::MOD_GNSS)) {
      std::printf("{\"error\":\"gnss_unavailable\"}\n");
    } else if (!sd_worker_ready) {
      std::printf("{\"error\":\"gnss_trip_worker_unavailable\"}\n");
#ifdef OMNIRIQ_WORKER_MOUNT
    } else if (console_mount != Mount::ready) {
      std::puts(console_mount == Mount::pending ? "{\"error\":\"sd_mounting\"}" : "{\"error\":\"sd_not_mounted\"}");
#endif
    } else if (!async_trip.start(now)) {
      std::printf("{\"error\":\"gnss_trip_busy\"}\n");
    } else {
      trip_badge.start();
      std::printf("{\"gnss_trip\":\"waiting_for_new_fix\"}\n");
    }
  } else if (std::strcmp(line, "GNSS_TRIP_STOP") == 0) {
    if (async_trip.request_stop()) {
      trip_badge.stop();
      std::printf("{\"gnss_trip\":\"draining\"}\n");
    } else std::printf("{\"error\":\"gnss_trip_not_accepting_stop\"}\n");
#elif CONFIG_MOTOLINK_GNSS_TRIP_BENCH
  } else if (std::strcmp(line, "GNSS_TRIP_START") == 0) {
    if (gnss_trip.state() != GnssTrip::State::idle) {
      std::printf("{\"error\":\"gnss_trip_busy\"}\n");
    } else if (!(modules & motolink::MOD_GNSS)) {
      std::printf("{\"error\":\"gnss_unavailable\"}\n");
    } else if (!gnss_trip.start(now)) {
      std::printf("{\"error\":\"storage_not_mounted\"}\n");
    } else {
      gnss_trip_start_ms = now;
      std::printf("{\"gnss_trip\":\"waiting_for_new_fix\"}\n");
    }
  } else if (std::strcmp(line, "GNSS_TRIP_STOP") == 0) {
    switch (gnss_trip.stop()) {
      case GnssTrip::Stop::not_started:
        std::printf("{\"error\":\"gnss_trip_not_started\"}\n"); break;
      case GnssTrip::Stop::empty:
        std::printf("{\"gnss_trip\":\"empty\"}\n"); break;
      case GnssTrip::Stop::saved:
      case GnssTrip::Stop::saved_with_overflow:
        std::printf("{\"gnss_trip\":\"saved\",\"file\":\"gnss_%lu.bin\"}\n",
                    static_cast<unsigned long>(gnss_trip_start_ms)); break;
      case GnssTrip::Stop::draining:
        std::printf("{\"gnss_trip\":\"draining\"}\n"); break;
      case GnssTrip::Stop::failed:
        std::printf("{\"error\":\"gnss_trip_write_failed\"}\n"); break;
    }
#endif
#if CONFIG_MOTOLINK_GNSS_STORAGE_PROBE
  } else if (std::strcmp(line, "GNSS_SD_CAPTURE") == 0) {
#if CONFIG_MOTOLINK_GNSS_TRIP_BENCH
    if (gnss_trip.state() != GnssTrip::State::idle) {
      std::printf("{\"error\":\"gnss_trip_busy\"}\n");
      std::fflush(stdout);
      return;
    }
#endif
    uint32_t published_timestamp = 0;
    if (const char* error = gnss_storage_probe.capture(gnss, storage, observation_ms, published_timestamp)) {
      std::printf("{\"error\":\"%s\"}\n", error);
    } else {
      std::printf("{\"gnss_sd_capture\":true,\"file\":\"gnss_%lu.bin\"}\n",
                  static_cast<unsigned long>(published_timestamp));
    }
#endif
  } else if (std::strcmp(line, "IMU") == 0) {
    if (!motolink::imu_sample_is_fresh(imu_sample, now_ms())) std::printf("{\"valid\":false}\n");
    else std::printf("{\"valid\":true,\"ax\":%d,\"ay\":%d,\"az\":%d,\"gx\":%d,\"gy\":%d,\"gz\":%d}\n",
                     imu_sample.ax, imu_sample.ay, imu_sample.az,
                     imu_sample.gx, imu_sample.gy, imu_sample.gz);
  } else if (std::strcmp(line, "IMU_STATS") == 0) {
    print_imu_stats();
#if CONFIG_MOTOLINK_IMU_POLL_STATS
  } else if (std::strcmp(line, "IMU_HEALTH") == 0) {
    const bool online = (modules & motolink::MOD_IMU) != 0;
    if (!online || !imu_poll_seen) {
      std::printf("{\"imu_sample\":\"%s\",\"last_poll_age_ms\":null}\n",
                  online ? "waiting_first_poll" : "not_initialized");
    } else {
      using Read = motolink::Imu::ReadState;
      const uint32_t age = now_ms() - imu_sample.timestamp_ms;
      const char* state = "stale";
      if (age < 2 * motolink::imu_bench_poll_ms) {
        switch (imu.last_read_state()) {
          case Read::inactive: state = "inactive"; break;
          case Read::not_ready: state = "not_ready"; break;
          case Read::read_failed: state = "read_failed"; break;
          case Read::temperature_invalid: state = "temperature_invalid"; break;
          case Read::valid: state = imu_sample.valid ? "fresh" : "unavailable"; break;
        }
      }
      std::printf("{\"imu_sample\":\"%s\",\"last_poll_age_ms\":%lu}\n",
                  state, static_cast<unsigned long>(age));
    }
  } else if (std::strcmp(line, "IMU_NOTIFY_STATS") == 0) {
    print_notify_stats();
  } else if (std::strcmp(line, "IMU_POLL_STATS") == 0) {
    print_poll_stats();
#if (CONFIG_MOTOLINK_N16R8_BLE_BENCH && CONFIG_MOTOLINK_GNSS_DEMO_ROUTE) || defined(OMNIRIQ_IMU_ONLY_CAPTURE)
  } else if (std::strcmp(line, "BENCH_IMU_GROUP") == 0) {
    // Preserve the request boundary even if the due poll changes delivery state.
    const auto before = imu_poll_stats;
    const auto samples = imu_telemetry;
    const auto notifications = imu_notify_stats;
    const auto after = imu_poll_stats;
    poll_imu_if_due();
    print_poll_stats(before);
    print_imu_stats(samples);
    print_notify_stats(notifications);
    print_poll_stats(after);
#endif
#endif
#if CONFIG_MOTOLINK_BENCH_STACK_STATS
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
  } else if (std::strcmp(line, "IMU_TIMING") == 0) {
    const auto& t = motolink::bench_imu_timing();
    std::printf("{\"poll_gaps\":%llu,\"gap_total_us\":%llu,\"gap_max_us\":%llu,"
                "\"spi_reads\":%llu,\"spi_total_us\":%llu,\"spi_max_us\":%llu}\n",
                (unsigned long long)t.gaps.count, (unsigned long long)t.gaps.total,
                (unsigned long long)t.gaps.maximum, (unsigned long long)t.reads.count,
                (unsigned long long)t.reads.total, (unsigned long long)t.reads.maximum);
  } else if (std::strcmp(line, "BENCH_LCD") == 0) {
    const auto d = lcd.diagnostic();
    std::printf("{\"lcd_state\":\"%s\",\"unanswered_polls\":%lu,\"last_late_ticket\":%llu}\n",
                lcd_handle ? d.state : "unavailable", (unsigned long)d.polls, (unsigned long long)d.last_late);
  } else if (std::strcmp(line, "BENCH_STACK_LCD") == 0) {
    if (!lcd_handle) {
      std::puts("{\"task\":\"bench_lcd\",\"min_free_stack_bytes\":null}");
    } else {
      const auto minimum = uxTaskGetStackHighWaterMark(lcd_handle) * sizeof(StackType_t);
      std::printf("{\"task\":\"bench_lcd\",\"min_free_stack_bytes\":%lu}\n",
                  static_cast<unsigned long>(minimum));
    }
#endif
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
  } else if (std::strcmp(line, "BENCH_STACK_SD") == 0) {
    // A null handle would measure main instead of the worker.
    // While mounting, the worker could still self-delete on failure.
    if (!(modules & motolink::MOD_STORAGE) || !sd_worker_ready || !sd_worker_handle) {
      std::puts("{\"task\":\"gnss_sd\",\"min_free_stack_bytes\":null}");
    } else {
      const auto minimum = uxTaskGetStackHighWaterMark(sd_worker_handle) * sizeof(StackType_t);
      std::printf("{\"task\":\"gnss_sd\",\"min_free_stack_bytes\":%lu}\n",
                  static_cast<unsigned long>(minimum));
    }
#endif
  } else if (std::strcmp(line, "BENCH_STACK") == 0) {
    // Measured on the calling task (the main loop), not on the writer.
    // The pinned ESP32-S3 port uses byte-sized StackType_t.
    const auto minimum = uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t);
#if CONFIG_MOTOLINK_BENCH_INTERNAL_HEAP
    // IDF sums per-region minima, which need not occur simultaneously.
    const auto heap = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    std::printf("{\"task\":\"main\",\"min_free_stack_bytes\":%lu,\"min_free_internal_heap_bytes\":%lu}\n",
                static_cast<unsigned long>(minimum), static_cast<unsigned long>(heap));
#else
    std::printf("{\"task\":\"main\",\"min_free_stack_bytes\":%lu}\n",
                static_cast<unsigned long>(minimum));
#endif
#endif
#ifdef MOTOLINK_USB_BOOT_MARKER
  } else if (std::strcmp(line, "BENCH_BOOT") == 0) {
    if (boot_marker[0])
      std::printf("{\"boot_id\":\"%s\",\"uptime_ms\":%lu}\n", boot_marker, static_cast<unsigned long>(now));
    else
      std::printf("{\"boot_id\":null,\"uptime_ms\":%lu}\n", static_cast<unsigned long>(now));
#endif
#if CONFIG_MOTOLINK_BENCH_BUILD_ID
  } else if (std::strcmp(line, "BENCH_INFO") == 0) {
    // Use the entire embedded digest, not the SDK's configurable log prefix.
    const volatile auto& digest = esp_app_get_description()->app_elf_sha256;
    static_assert(sizeof(digest) == 32, "ESP-IDF ELF SHA-256 descriptor");
    constexpr char hex[] = "0123456789abcdef";
    char value[65]{};
    for (std::size_t i = 0; i < sizeof(digest); ++i) {
      value[2 * i] = hex[digest[i] >> 4];
      value[2 * i + 1] = hex[digest[i] & 15];
    }
    std::printf("{\"elf_sha256\":\"%s\"}\n", value);
#endif
  } else if (std::strcmp(line, "VERSION") == 0) {
    std::printf("{\"firmware\":\"MotoLink\",\"version\":\"%s\",\"protocol\":1}\n",
                esp_app_get_description()->version);
  } else if (std::strncmp(line, "LED ", 4) == 0) {
    const int pattern = motolink::parse_led_pattern(line + 4);
    if (pattern >= 0) {
      status_led.set_pattern(static_cast<motolink::LedPattern>(pattern));
      std::printf("{\"led_pattern\":%d}\n", pattern);
    } else {
      std::printf("{\"error\":\"invalid_pattern\"}\n");
    }
#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
  } else if (std::strcmp(line, "STORAGE_CAPACITY") == 0) {
    const auto sample = sd_capacity_snapshot();
    // Take the clock after copying: a worker update may be newer than the
    // main loop's command tick. Preserve the legacy STORAGE_INFO behavior.
    constexpr uint32_t max_age_ms = 3000;
    if (!sample.valid) std::puts("{\"storage_capacity\":\"unavailable\",\"cached\":true}");
    else if (now_ms() - sample.started_ms >= max_age_ms)
      std::puts("{\"storage_capacity\":\"stale\",\"cached\":true}");
    else std::printf("{\"free_bytes\":%llu,\"total_bytes\":%llu,\"cached\":true}\n",
                     static_cast<unsigned long long>(sample.bytes.free),
                     static_cast<unsigned long long>(sample.bytes.total));
#endif
  } else if (std::strcmp(line, "STORAGE_INFO") == 0) {
#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
    const auto sample = sd_capacity_snapshot();
    std::printf("{\"free\":%lu,\"total\":%lu,\"present\":%s,\"cached\":true}\n",
                legacy_capacity(sample.bytes.free), legacy_capacity(sample.bytes.total),
                modules & motolink::MOD_STORAGE ? "true" : "false");
#else
    std::printf("{\"free\":%lu,\"total\":%lu,\"present\":%s}\n",
                static_cast<unsigned long>(storage.free_bytes()),
                static_cast<unsigned long>(storage.total_bytes()),
                storage.is_card_present() ? "true" : "false");
#endif
#if CONFIG_MOTOLINK_STORAGE_PROBE
  } else if (std::strcmp(line, "SD_TEST") == 0) {
    if (const char* error = motolink::write_storage_probe(storage, now)) {
      std::printf("{\"error\":\"%s\"}\n", error);
    } else {
      std::printf("{\"sd_test\":true,\"synthetic\":true,\"file\":\"evt_%lu.bin\"}\n",
                  static_cast<unsigned long>(now));
    }
#endif
  } else if (std::strncmp(line, "CAN_FILTER ", 11) == 0) {
    unsigned idx, id, mask;
    if (std::sscanf(line + 11, "%u %u %u", &idx, &id, &mask) == 3) {
      motolink::CanFilter filter = {};
      filter.id = id;
      filter.mask = mask;
      filter.format = motolink::CanFormat::standard;
      filter.enabled = true;
      if (can.set_filter(idx, filter)) {
        std::printf("{\"filter\":%u,\"id\":%u,\"mask\":%u}\n", idx, id, mask);
      } else {
        std::printf("{\"error\":\"filter_failed\"}\n");
      }
    } else {
      std::printf("{\"error\":\"usage: CAN_FILTER <idx> <id> <mask>\"}\n");
    }
  } else {
    std::printf("{\"error\":\"unknown_command\"}\n");
  }
  std::fflush(stdout);
}
}

extern "C" void app_main() {
  const uint32_t boot_time = now_ms();
  core.begin(boot_time);

  // Optional diagnostic input must not abort startup of the other modules.
  QueueHandle_t console_events = nullptr;
  const bool console_ready = init_command_console(console_events);
  ESP_ERROR_CHECK(esp_task_wdt_add(nullptr));

  // Board configuration from Kconfig
  motolink::BoardConfig board_cfg = {};
  board_cfg.gnss_rx = CONFIG_MOTOLINK_GNSS_RX;
  board_cfg.gnss_baud = CONFIG_MOTOLINK_GNSS_BAUD;
  board_cfg.imu_spi_host = CONFIG_MOTOLINK_IMU_SPI_HOST;
  board_cfg.imu_cs = CONFIG_MOTOLINK_IMU_CS;
  board_cfg.imu_int = CONFIG_MOTOLINK_IMU_INT;
  board_cfg.ble_name = CONFIG_MOTOLINK_BLE_DEVICE_NAME;
  board_cfg.storage_slot = CONFIG_MOTOLINK_STORAGE_SLOT;
  board_cfg.can_tx = CONFIG_MOTOLINK_CAN_TX;
  board_cfg.can_rx = CONFIG_MOTOLINK_CAN_RX;
  board_cfg.can_bitrate = CONFIG_MOTOLINK_CAN_BITRATE;
  board_cfg.led_gpio = CONFIG_MOTOLINK_LED_GPIO;
  board_cfg.led_active_high = CONFIG_MOTOLINK_LED_ACTIVE_HIGH;
  board_cfg.btn_gpio = CONFIG_MOTOLINK_BTN_GPIO;
  board_cfg.btn_active_low = CONFIG_MOTOLINK_BTN_ACTIVE_LOW;

  // Initialize board peripherals
#ifdef OMNIRIQ_WORKER_MOUNT
  auto* boot_storage = static_cast<motolink::Storage*>(nullptr);
#else
  auto* boot_storage = &storage;
#endif
  uint32_t modules = motolink::board_init(board_cfg, boot_time,
                                          &gnss, &imu, &ble, boot_storage, &can,
                                          &motocan, &power, &status_led, &service_btn);
#ifdef MOTOLINK_USB_BOOT_MARKER
  if (modules & motolink::MOD_BLE) init_boot_marker();
#endif

#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
#ifdef OMNIRIQ_WORKER_MOUNT
  if (CONFIG_MOTOLINK_STORAGE_ENABLED) {
#else
  if (modules & motolink::MOD_STORAGE) {
#endif
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
    auto* handle = &sd_worker_handle;
#else
    constexpr auto handle = nullptr;
#endif
    sd_worker_ready = xTaskCreate(sd_task, "gnss_sd", 4096, nullptr, 4, handle) == pdPASS;
    if (!sd_worker_ready) ESP_LOGE(tag, "GNSS SD worker unavailable");
  }
  auto* loop_storage = static_cast<motolink::Storage*>(nullptr);
#else
  auto* loop_storage = &storage;
#endif

#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
  // Give the recorder first claim on task memory before optional panel setup.
  const char* lcd_startup = init_lcd();
  ESP_LOGI(tag, "LCD startup %s", lcd_startup);
#endif

  // Track which modules are online
  bool imu_online = (modules & motolink::MOD_IMU) != 0;

  update_readiness(modules);
  ESP_LOGI(tag, "MotoLink 0.1.0; modules: 0x%02lX", (unsigned long)modules);
  if (console_ready) {
    ESP_LOGI(tag, "Commands: PING STATUS DISPLAY_STATUS GNSS IMU IMU_STATS VERSION LED STORAGE_INFO CAN_FILTER");
#if CONFIG_MOTOLINK_STORAGE_PROBE
    ESP_LOGI(tag, "Optional diagnostic command: SD_TEST");
#endif
  }
  motolink::ConsoleLine console;
  bool draining_console = false;
  bool truncated_line = false;
  std::uint8_t bytes[128];
  uint32_t last_module_update = 0;
  constexpr uint32_t button_feedback_ms = 450; // One triple pulse, not its 2 s repeat interval.
  bool button_feedback = false;
  uint32_t button_feedback_started = 0;

#if CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
#if CONFIG_MOTOLINK_BOOT_MINIMAP
  // Both owners start in arrow view. Select once, without a button event.
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
  local_route.toggle_layout();
#else
  demo.toggle_layout();
#endif
#endif
#endif

  while (true) {
    const uint32_t now = now_ms();
#ifdef OMNIRIQ_WORKER_MOUNT
    if (sd_worker_ready && console_mount == Mount::pending) {
      console_mount = mount_result.load();
      if (console_mount == Mount::ready) modules |= motolink::MOD_STORAGE;
    }
#endif
    core.tick(now);

    // Board update (LED, button, BLE, CAN, storage sync)
    motolink::board_update(now, &gnss, &imu, &ble, loop_storage, &can,
                           &motocan, &power, &status_led, &service_btn);
    update_readiness(modules);

    // Handle button events
    auto evt = service_btn.poll(now);
    if (evt == motolink::ButtonEvent::short_press) {
#if CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
      // Apply the earlier toggle before acknowledging an explicit USB selection.
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
      local_route.handle_button(evt, now);
#else
      demo.handle_button(evt, now);
#endif
#endif
      if (core.status().state == motolink::State::ready) {
        button_feedback = true;
        button_feedback_started = now;
      }
      ESP_LOGI(tag, "Service button: short press");
    } else if (evt == motolink::ButtonEvent::long_press) {
#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
      if (async_trip.busy()) {
        ESP_LOGI(tag, "Service restart blocked: GNSS trip active or finalizing");
        if (console_ready) {
          std::printf("{\"error\":\"gnss_trip_restart_blocked\"}\n");
          std::fflush(stdout);
        }
      } else
#endif
      {
        ESP_LOGI(tag, "Service button: long press - restart");
        esp_restart();
      }
    } else if (evt == motolink::ButtonEvent::very_long_press) {
      ESP_LOGI(tag, "Service button: very long press - no action");
    } else if (evt == motolink::ButtonEvent::double_click) {
      ESP_LOGI(tag, "Service button: double click");
    }

#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
    report_async_trip(now);
    if (async_trip.recording()) trip_badge.accepted();
#endif
    // A grouped diagnostic reply can occupy UART0 beyond a poll deadline.
    // Board work can cross the deadline. Check and date the read together,
    // at most once per loop even when a diagnostic group triggers the poll.
    bool polled = false;
    const auto poll_imu_if_due = [&]() {
      if (polled) return;
      const auto poll_ms = imu_online ? now_ms() : now;
      if (poll_ms - last_module_update >= motolink::imu_bench_poll_ms) {
        polled = true;
        last_module_update = poll_ms;
        if (imu_online) {
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
          motolink::bench_imu_timing().begin(esp_timer_get_time());
#endif
          last_imu_sample = imu.read(last_module_update);
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
          motolink::bench_imu_timing().end();
#endif
#if CONFIG_MOTOLINK_IMU_POLL_STATS
          imu_poll_seen = true;
          imu_poll_stats.count(imu.last_read_state());
#endif
          // A pause during acquisition can outlive the same freshness window
          // used by the console. Keep the valid read, but do not queue stale data.
          if (last_imu_sample.valid && !motolink::imu_sample_is_fresh(last_imu_sample, now_ms())) {
            ++imu_telemetry.valid_samples;
          } else {
#if CONFIG_MOTOLINK_IMU_POLL_STATS
            imu_notify_stats.count(imu_telemetry.publish(last_imu_sample, ble));
#else
            imu_telemetry.publish(last_imu_sample, ble);
#endif
          }
        }
      }
    };

    // Console input
    if (console_ready) {
      console.expire(now);
      const bool loss_before = console_input_lost(console_events);
      const int received = uart_read_bytes(UART_NUM_0, bytes, sizeof(bytes), 0);
      const bool loss_after = console_input_lost(console_events);
      const bool lost = loss_before || loss_after || received > static_cast<int>(sizeof(bytes));
      if (lost && !draining_console) {
        draining_console = true;
        console = motolink::ConsoleLine{};
        std::puts("{\"error\":\"console_rx_lost\"}");
        std::fflush(stdout);
      }
      if (draining_console) {
        // An empty poll drains the backlog but cannot terminate a line.
        // Never execute a delayed suffix of a discarded command.
        if (received > 0 && received <= static_cast<int>(sizeof(bytes))) {
          const auto tail = bytes[received - 1];
          truncated_line = tail != '\r' && tail != '\n';
        } else if (received == 0 && !lost) {
          if (truncated_line) console.read_failed();
          draining_console = false;
        } else {
          truncated_line = true;
        }
      } else if (received < 0) {
        console.read_failed();
      } else {
        for (int i = 0; i < received; ++i) {
          switch (console.feed(bytes[i], now)) {
            case motolink::ConsoleLine::Result::ready:
              command(console.text(), now, modules, poll_imu_if_due);
              break;
            case motolink::ConsoleLine::Result::invalid:
              std::printf("{\"error\":\"invalid_line\"}\n");
              std::fflush(stdout);
              break;
            case motolink::ConsoleLine::Result::pending: break;
          }
        }
      }
    }

#if CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
    async_trip.offer(gnss, now);
#ifdef OMNIRIQ_TRIP_LIST
    trip_list.poll(async_trip);
#endif
#elif CONFIG_MOTOLINK_GNSS_TRIP_BENCH
    // Serialized bench only: at most one synchronous append per loop.
    // Commands run first so STOP cannot include a fix received on its tick.
    gnss_trip.offer(gnss, now);
    gnss_trip.write_next();
#endif
    poll_imu_if_due();

    // Acquisition can outlast the fix. Check freshness at presentation time.
#if CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
    const auto display_now = now_ms();
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
    bool published = false;
    if (evt == motolink::ButtonEvent::double_click) local_route.handle_button(evt, now);
    if (checking_slot < slot_count) poll_slot_list();
    else if (local_request) {
      const auto result = local_route.publish(local_request, now);
      if (result == LocalImport::Result::stale) {
        local_request = 0;
      } else if (result == LocalImport::Result::published || result == LocalImport::Result::failed) {
        published = result == LocalImport::Result::published;
        if (published) std::puts("{\"gpx\":\"loaded\"}");
        else {
          const auto failure = local_route.last_failure();
          using Failure = LocalImport::Failure;
          // Preserve the console error contract. No GPX bytes were parsed.
          if (failure == Failure::no_memory)
            ESP_LOGI(tag, "GPX read not started: insufficient memory");
          else if (failure == Failure::no_handles)
            ESP_LOGI(tag, "GPX read not started: open file limit");
          const char* reason = failure == Failure::missing ? "gpx_missing" :
                               failure == Failure::invalid ? "gpx_invalid" : "gpx_io";
          std::printf("{\"error\":\"%s\"}\n", reason);
        }
        local_request = 0;
      }
    }
    auto frame = local_route.snapshot(gnss, display_now);
#else
    if (evt == motolink::ButtonEvent::double_click) demo.handle_button(evt, now);
    auto frame = demo.update(gnss, display_now);
#endif
    // A failed UART cannot acquire a fix. Only a started receiver can be waiting.
    const bool receiver_started = (modules & motolink::MOD_GNSS) != 0;
    if (!receiver_started) frame.status = motolink::NavigationFrameStatus::unavailable;
    static motolink::NavigationFrame last{};
    static bool rendered = false;
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
    const bool panel_reset = lcd_active && lcd.consumeReset();
    if (panel_reset) rendered = false;
#endif
#if CONFIG_MOTOLINK_TRIP_MARK_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
    static auto last_mark = motolink::TripBadge::Mark::none;
    const bool mark_changed = last_mark != trip_badge.mark();
    if (mark_changed) rendered = false;
    last_mark = trip_badge.mark();
#endif
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
    if (published) rendered = false;
#endif
    bool new_sample = frame.sequence != last.sequence;
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
    // Compare the visible slice against the confirmed drawing, never a pending band.
    if (new_sample && lcd_active && rendered && lcd.confirmed() &&
        frame.layout == last.layout && frame.route == last.route &&
        frame.minimap_opacity == last.minimap_opacity &&
        frame.maneuver == last.maneuver && frame.cue.turn == last.cue.turn &&
        frame.cue.meters == last.cue.meters && frame.arc_visible == last.arc_visible &&
        frame.arc_permyriad == last.arc_permyriad &&
        (!frame.minimap_opacity || local_route.same_map(last)))
      new_sample = false;
#endif
    const bool changed = frame.status != last.status || frame.layout != last.layout ||
                         frame.route != last.route || frame.final_meters != last.final_meters || new_sample;
    // Opacity advances between fixes. Finish a partial frame before refreshing it.
    if (!rendered || changed || frame.minimap_opacity != last.minimap_opacity) {
      uint32_t digest = 0;
#if CONFIG_MOTOLINK_IMU_ENABLED
      static bool started = false;
      // Finish a bounded transfer across position updates of the same maneuver.
      // A status change (especially loss of fix) supersedes it immediately.
      // Both layouts have identical GPS-wait pixels. Finish clearing the
      // previous cue even if the rider switches views halfway through.
      if (started && !rendered && frame.status == last.status &&
          frame.status == motolink::NavigationFrameStatus::gps_missing)
        last.layout = frame.layout;
      const bool restart =
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
                           panel_reset ||
#endif
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
                           published || mark_changed ||
#endif
                           !started || rendered || frame.status != last.status ||
                           frame.layout != last.layout || frame.route != last.route ||
                           frame.maneuver != last.maneuver || frame.cue.turn != last.cue.turn;
#if CONFIG_MOTOLINK_N16R8_GPX_BENCH
      if (restart) last = frame;
      const auto result = local_route.draw(restart, [&](const motolink::MapObservation& obs) {
        return pump_demo(last, obs, restart, digest);
      });
#else
      static motolink::MapObservation drawing{};
      if (restart) {
        last = frame;
        drawing = demo.geometry(); // The route arrays have static lifetime.
      }
      const auto result = pump_demo(last, drawing, restart, digest);
#endif
      // A reset discards the partial transfer, including its accumulated digest.
      started = result != motolink::DisplayCommitResult::interrupted;
      rendered = result == motolink::DisplayCommitResult::committed;
      const bool pending = result == motolink::DisplayCommitResult::busy;
#else
#if CONFIG_MOTOLINK_LOCAL_GPX_BENCH || CONFIG_MOTOLINK_N16R8_GPX_BENCH
      // The synchronous session caches its own frame before the board check.
      rendered = receiver_started ? local_digest(digest) : raster_digest(frame, {}, digest, true);
#else
      rendered = raster_digest(frame, demo.geometry(), digest, true);
#endif
      const bool pending = false;
#endif
      if (rendered) {
#if !CONFIG_MOTOLINK_IMU_ENABLED
        last = frame;
#endif
        ESP_LOGI(tag, "DEMO RGB565 %s %08lx",
                 frame.layout == motolink::NavigationLayout::arrow ? "arrow" : "minimap",
                 static_cast<unsigned long>(digest));
      } else if (!pending) {
        ESP_LOGE(tag, "DEMO raster failed");
      }
    }
    static motolink::NavigationView previous{motolink::TurnCue::none, 0};
    const auto cue = frame.cue;
    if (cue.turn != previous.turn || cue.meters != previous.meters) {
      const char* direction = cue.turn == motolink::TurnCue::right ? "right" :
                              cue.turn == motolink::TurnCue::left ? "left" :
                              cue.turn == motolink::TurnCue::straight ? "straight" : "none";
      ESP_LOGI(tag, "DEMO route %s %lu m", direction, static_cast<unsigned long>(cue.meters));
      previous = cue;
    }
#endif
    // Update LED pattern based on system state
#if CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
    const auto nav = gnss.navigation(display_now);
#elif CONFIG_MOTOLINK_GNSS_STORAGE_PROBE
    const auto nav = gnss.navigation(now_ms());
#else
    const auto nav = gnss.navigation(now);
#endif
    if (core.status().state == motolink::State::fault) {
      button_feedback = false;
      status_led.set_pattern(motolink::LedPattern::fast_blink);
    } else if (core.status().state == motolink::State::ready) {
      if (button_feedback && now - button_feedback_started >= button_feedback_ms) {
        button_feedback = false;
      }
      if (button_feedback && evt == motolink::ButtonEvent::short_press) {
        status_led.begin_button_feedback();
      } else if (button_feedback || (nav.valid && ble.state() == motolink::BleState::advertising)) {
        status_led.set_pattern(motolink::LedPattern::triple_blink);
      } else if (nav.valid) {
        status_led.set_pattern(motolink::LedPattern::heartbeat);
      } else {
        status_led.set_pattern(motolink::LedPattern::breathing);
      }
    }

    ESP_ERROR_CHECK(esp_task_wdt_reset());
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
