#include <cstdio>
#include "motolink/nmea.hpp"
#include "motolink/esp_lcd_band_bridge.hpp"
#include <algorithm>
#include <cassert>
using namespace motolink;
using Bridge = EspLcdBandBridge;
using Result = Bridge::Result;

struct Panel {
  Io io{};
  const void* borrowed = nullptr;
  int calls = 0, row = -1;
  bool fail = false, immediate = false;
};

int esp_lcd_panel_draw_bitmap(Panel* p, int x, int y, int end, int bottom, const void* data) {
  assert(x == 0 && end == 240 && bottom == y + 16);
  p->borrowed = data;
  p->row = y;
  ++p->calls;
  if (p->immediate) p->io.finish();
  return p->fail ? -1 : ESP_OK;
}

int main() {
  alignas(4) uint16_t pixels[Bridge::words], held[Bridge::words];
  static_assert(sizeof pixels == 7680, "one band");
  Bridge bridge(pixels);
  Panel p;
  assert(bridge.attach(&p, &p.io));
  assert(!bridge.attach(&p, &p.io));
  NavigationFrame guide{};
  guide.status = NavigationFrameStatus::guidance;
  guide.cue.turn = TurnCue::left;
  assert(bridge.poll(1, guide, nullptr) == Result::pending);
  assert(p.borrowed == pixels && p.row == 0);
  std::copy_n(pixels, Bridge::words, held);
  assert(bridge.poll(2, {}, nullptr) == Result::pending);
  assert(!bridge.releaseRejectedAfterDrain());
  p.io.finish();
  assert(p.calls == 1 && std::equal(held, held + Bridge::words, pixels));
  assert(bridge.poll(2, {}, nullptr) == Result::pending && p.row == 0);
  p.io.finish();
  p.fail = true;
  assert(bridge.poll(2, {}, nullptr) == Result::rejected && p.row == 16);
  std::copy_n(pixels, Bridge::words, held);
  NavigationFrame next = guide;
  next.cue.turn = TurnCue::right;
  NavigationBandRaster independent;
  Nmea receiver;
  uint16_t expected[Bridge::words];
  for (unsigned row = 0; row < 240; row += 16) {
    assert(bridge.poll(3, next, nullptr) == Result::rejected);
    char body[80], sentence[88];
    std::snprintf(body, sizeof body, "GPRMC,1235%02u,A,4807.038,N,01131.000,E,1,90,131226", row / 16);
    unsigned check = 0;
    for (const char* c = body; *c; ++c) check ^= *c;
    std::snprintf(sentence, sizeof sentence, "$%s*%02X\r\n", body, check);
    const unsigned now = 1000 * (row / 16 + 1);
    for (const char* c = sentence; *c; ++c) receiver.feed(*c, now);
    assert(receiver.navigation(now).valid && receiver.navigation(now).updated_ms == now);
    assert(independent.render(next, 240, row, 16, expected, Bridge::words));
  }
  assert(p.calls == 3 && std::equal(held, held + Bridge::words, pixels));
  p.io.finish();  // A late event during external drain cannot retire the retry.
  assert(bridge.releaseRejectedAfterDrain());
  p.fail = false;
  assert(bridge.poll(3, next, nullptr) == Result::pending && p.row == 0);
  assert(bridge.poll(3, next, nullptr) == Result::pending && p.calls == 4);
  p.io.finish();
  p.immediate = true;
  for (int row = 16; row < 240; row += 16) {
    assert(bridge.poll(3, next, nullptr) == Result::pending && p.row == row);
    assert(independent.render(next, 240, row, 16, expected, Bridge::words));
    assert(std::equal(expected, expected + Bridge::words, pixels));
  }
  assert(!bridge.confirmed());
  assert(bridge.poll(3, next, nullptr) == Result::idle && bridge.confirmed());
}
