#include "motolink/bench_lcd.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>

struct Panel { Io io{}; };
static Panel device;

#include "hal/spi_types.h"
extern "C" int motolink_bench_panel_spi_host() {
  if (std::getenv("LCD_CONFLICT")) return SPI3_HOST;
  if (std::getenv("LCD_UNKNOWN")) return -1;
  return SPI2_HOST;
}

extern "C" bool motolink_bench_panel(Panel** panel, Io** io) {
  assert(!std::getenv("LCD_CONFLICT") && !std::getenv("LCD_UNKNOWN"));
#ifndef TEST_PANEL_FRAME
  if (std::getenv("LCD_BAD_IO")) {
    *panel = &device;
    return true;  // Factory returned without a usable IO handle.
  }
  if (!std::getenv("LCD_REJECT") && !std::getenv("ONE_WORKER")) return false;
  if (std::getenv("ONE_WORKER")) {
    std::atexit([] {
      assert(!device.io.callbacks.on_color_trans_done && !device.io.context);
    });
  }
#endif
  *panel = &device;
  *io = &device.io;
  return true;
}

#ifdef TEST_PANEL_FRAME
#include <cstring>
static const void* held;
static uint16_t snapshot[motolink::EspLcdBandBridge::words];
static int next_row;
static unsigned frames;
static uint32_t digest;
static unsigned tick;
extern "C" void finish_panel_band(unsigned now) {
  if (std::getenv("LCD_HOLD") && now >= 12 && now < 30 && held) return;
  if (now == 30 && std::getenv("LCD_HOLD")) assert(held && tick <= 13);
  tick = now;
  if (!held) return;
  // One main loop ran while the simulated driver retained these pixels.
  assert(!std::memcmp(held, snapshot, sizeof snapshot));
  held = nullptr;
  device.io.finish();
  if (next_row == 240) {
    next_row = 0;
    std::fprintf(stderr, "LCD callback %u %08x\n", ++frames, digest);
  }
}
#endif

int esp_lcd_panel_draw_bitmap(Panel* panel, int x, int y, int right, int bottom, const void* data) {
#ifdef TEST_PANEL_FRAME
  assert(panel == &device && data && !held && !x && right == 240);
  assert(y >= 0 && bottom == y + 16 && bottom <= 240);
  if (std::getenv("LCD_LAG") && tick >= 30) {
    static unsigned expected_row = 0;
    assert(y == int(expected_row));
    motolink::NavigationFrame lost{};
    lost.status = motolink::NavigationFrameStatus::gps_missing;
    uint16_t reference[motolink::EspLcdBandBridge::words];
    assert(motolink::NavigationBandRaster{}.render(lost, 240, y, 16, reference,
           motolink::EspLcdBandBridge::words, nullptr));
    assert(!std::memcmp(reference, data, sizeof reference));
    expected_row += 16;
    if (expected_row == 240) std::fprintf(stderr, "LCD latest GPS missing frame\n");
  }
  if (std::getenv("LCD_IDLE") || std::getenv("LCD_MAP_HOLD")) std::fprintf(stderr, "band %u %d\n", tick, y);
  if (y == 0) {
    // Supersession is legal until the reset forces a complete redraw.
    if (!std::getenv("LCD_IDLE")) assert(frames != 2 || next_row == 0);
    digest = 2166136261u;
  } else assert(y == next_row);
  next_row = bottom;
  held = data;
  std::memcpy(snapshot, data, sizeof snapshot);
  for (auto word : snapshot) {
    digest = (digest ^ (word & 255u)) * 16777619u;
    digest = (digest ^ (word >> 8)) * 16777619u;
  }
  if (!std::getenv("LCD_MAP_HOLD") && !std::getenv("LCD_IDLE") && !std::getenv("LCD_LAG") && frames == 1 && bottom == 240) motolink_bench_panel_reset();
  return ESP_OK;
#else
  assert(panel == &device && data && !x && !y && right == 240 && bottom == 16);
  std::fprintf(stderr, "LCD rejected first band\n");
  return -1;
#endif
}
