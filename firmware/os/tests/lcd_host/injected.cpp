#include "motolink/bench_lcd.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>

struct Panel { Io io{}; };
static Panel device;

extern "C" bool motolink_bench_panel(Panel** panel, Io** io) {
  if (!std::getenv("LCD_REJECT")) return false;
  *panel = &device;
  *io = &device.io;
  return true;
}

int esp_lcd_panel_draw_bitmap(Panel* panel, int x, int y, int right, int bottom, const void* data) {
  assert(panel == &device && data && !x && !y && right == 240 && bottom == 16);
  std::fprintf(stderr, "LCD rejected first band\n");
  return -1;
}
