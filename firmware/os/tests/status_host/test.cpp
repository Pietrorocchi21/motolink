#include "driver/gpio.h"
#include "driver/ledc.h"
#include "motolink/status.hpp"
#include <cassert>
#include <limits>
#include <vector>
#include "motolink/gnss_demo_route.hpp"
#include "motolink/navigation_band_raster.hpp"

using namespace motolink;
namespace {
int level = 1;
uint32_t duty = 0, idle = 2;
int reads = 0;
int gpio_error = 0, timer_error = 0, channel_error = 0;
int gpio_calls = 0, timer_calls = 0, channel_calls = 0, duty_calls = 0, stop_calls = 0;
}
int gpio_config(const gpio_config_t*) { ++gpio_calls; return gpio_error; }
int gpio_get_level(gpio_num_t) { ++reads; return level; }
int ledc_timer_config(const ledc_timer_config_t* c) {
  assert(c->freq_hz == 5000 && c->duty_resolution == LEDC_TIMER_8_BIT);
  ++timer_calls;
  return timer_error;
}
int ledc_channel_config(const ledc_channel_config_t* c) { ++channel_calls; if (!channel_error) duty = c->duty; return channel_error; }
int ledc_set_duty(int, int, uint32_t value) { ++duty_calls; duty = value; return 0; }
int ledc_update_duty(int, int) { return 0; }
int ledc_stop(int, int, uint32_t value) { ++stop_calls; idle = value; return 0; }

static void sample(ServiceButton& b, int raw, uint32_t t, ButtonEvent expected = ButtonEvent::none) {
  level = raw;
  assert(b.poll(t) == expected);
}

static void check_view_button() {
  ServiceButton button;
  button.begin(0);
  GnssDemoRoute demo;
  Nmea receiver;
  auto poll = [&](int raw, unsigned now, ButtonEvent expected = ButtonEvent::none) {
    level = raw;
    auto event = button.poll(now);
    assert(event == expected);
    demo.handle_button(event, now);
  };
  auto screen = [&](unsigned now, NavigationLayout layout, TurnCue turn) {
    auto frame = demo.update(receiver, now);
    assert(frame.layout == layout && frame.cue.turn == turn);
    if (turn == TurnCue::none) assert(!frame.arc_visible && !frame.minimap_opacity);
    NavigationBandRaster raster;
    std::vector<uint16_t> pixels(240 * 240);
    for (unsigned row = 0; row < 240; row += 16)
      assert(raster.render(frame, 240, row, 16, pixels.data() + row * 240,
                           16 * 240, &demo.geometry()));
    return pixels;
  };
  const auto arrow = NavigationLayout::arrow, map = NavigationLayout::minimap;
  poll(1, 0);
  auto waiting = screen(0, arrow, TurnCue::none);
  poll(0, 20); poll(0, 40);
  poll(1, 80); poll(1, 100);
  // Second down edge stabilizes exactly when the first event is due.
  poll(0, 480); poll(0, 500, ButtonEvent::short_press);
  assert(screen(500, map, TurnCue::none) == waiting);
  poll(1, 510); poll(1, 530);
  for (char c : "$GNRMC,120001,A,0000.030,N,00000.000,E,1,0,230324*07\r\n")
    if (c) receiver.feed(c, 540);
  auto full = screen(540, map, TurnCue::right);
  poll(1, 929); poll(1, 930, ButtonEvent::short_press);
  assert(screen(930, arrow, TurnCue::right) == full);
  poll(1, 1190);
  auto plain = screen(1190, arrow, TurnCue::right);
  assert(full != plain);
  for (unsigned i = 0; i < plain.size(); ++i)
    if (plain[i] != full[i]) assert(i / 240 >= 170 && i / 240 <= 209 && plain[i] == 0x0822);
  assert(screen(3600, arrow, TurnCue::none) == waiting);
}

int main() {
  const auto max = std::numeric_limits<uint32_t>::max();
  ServiceButton b;
  b.begin(1);
  // A released active-low button must not report a release of a phantom press.
  sample(b, 1, 20000);
  sample(b, 1, 20020);
  sample(b, 1, 20420);
  // Bounce, then a short click.
  sample(b, 0, 20500);
  sample(b, 1, 20505);
  sample(b, 0, 20510);
  sample(b, 0, 20530);
  sample(b, 1, 20600);
  sample(b, 1, 20620);
  sample(b, 1, 21019);
  sample(b, 1, 21020, ButtonEvent::short_press);
  sample(b, 1, 21021);
  // Two debounced releases within 400ms.
  sample(b, 0, 21100); sample(b, 0, 21120);
  sample(b, 1, 21150); sample(b, 1, 21170);
  sample(b, 0, 21200); sample(b, 0, 21220);
  sample(b, 1, 21250); sample(b, 1, 21270, ButtonEvent::double_click);
  sample(b, 1, 21700);
  // The second press starts in the window, but its release falls outside.
  sample(b, 0, 21800); sample(b, 0, 21820);
  sample(b, 1, 21850); sample(b, 1, 21870);
  sample(b, 0, 22000); sample(b, 0, 22020);
  sample(b, 0, 22270, ButtonEvent::short_press);
  sample(b, 1, 22300); sample(b, 1, 22320);
  sample(b, 1, 22720, ButtonEvent::short_press);
  ServiceButton clicks;
  clicks.begin(1);
  sample(clicks, 1, 22750);
  // A second release stabilizes exactly when the first click expires.
  // The next poll already sees a third press. None lasted a full second.
  sample(clicks, 0, 22800); sample(clicks, 0, 22820);
  sample(clicks, 1, 22860); sample(clicks, 1, 22880);
  sample(clicks, 0, 22960); sample(clicks, 0, 22980);
  sample(clicks, 1, 23260); sample(clicks, 1, 23280, ButtonEvent::short_press);
  sample(clicks, 0, 23290); sample(clicks, 0, 23310);
  sample(clicks, 0, 23680, ButtonEvent::short_press);
  sample(clicks, 1, 24190); sample(clicks, 1, 24210);
  sample(clicks, 1, 24610, ButtonEvent::short_press);

  // Exact hold thresholds and no repeated events.
  sample(b, 0, 23000); sample(b, 0, 23020);
  sample(b, 1, 24000); sample(b, 1, 24020, ButtonEvent::long_press);
  sample(b, 0, 25000); sample(b, 0, 25020);
  sample(b, 1, 28000); sample(b, 1, 28020, ButtonEvent::very_long_press);
  sample(b, 1, 28500);
  b.end();
  const int count = reads;
  sample(b, 0, 29000);
  assert(reads == count);
  b.begin(1, false);
  sample(b, 0, max - 200);
  sample(b, 1, max - 100); sample(b, 1, max - 80);
  sample(b, 0, max - 55); sample(b, 0, max - 35);
  sample(b, 0, 363);
  sample(b, 0, 364, ButtonEvent::short_press);

  check_view_button();

  // Boot during a release bounce: one idle poll must not arm a held key.
  for (uint32_t duration : {80u, 1200u}) {
    ServiceButton boot;
    boot.begin(1);
    sample(boot, 1, 0);
    sample(boot, 0, 10); sample(boot, 0, 30);
    sample(boot, 1, duration); sample(boot, 1, duration + 20);
    sample(boot, 1, duration + 420);
    sample(boot, 0, 1800); sample(boot, 0, 1820);
    sample(boot, 1, 1900); sample(boot, 1, 1920);
    sample(boot, 1, 2320, ButtonEvent::short_press);
  }

  ServiceButton held;
  held.begin(1);
  sample(held, 0, 100);
  sample(held, 0, 120);
  sample(held, 1, 1500);
  sample(held, 1, 1520);  // Releasing a boot-time hold must not restart.
  sample(held, 1, 1920);  // Nor can it generate a delayed short click.
  sample(held, 0, 1950); sample(held, 0, 1970);
  sample(held, 1, 2950); sample(held, 1, 2970, ButtonEvent::long_press);

  ServiceButton held_high;
  held_high.begin(1, false);
  sample(held_high, 1, max - 30);
  sample(held_high, 0, max - 5);
  sample(held_high, 1, 5); // Release bounce before debounce across rollover.
  sample(held_high, 0, 10); sample(held_high, 0, 30);
  sample(held_high, 1, 40); sample(held_high, 1, 60);
  sample(held_high, 0, 80); sample(held_high, 0, 100);
  sample(held_high, 0, 500, ButtonEvent::short_press);

  StatusLed s;
  // Bad configuration is not a working peripheral: don't read GPIO or
  // touch PWM when its setup failed, and allow a later successful begin.
  ServiceButton unavailable;
  const int gp_before = gpio_calls;
  const int reads_before = reads;
  unavailable.begin(64);
  s.begin(64);
  assert(!s.initialized() && !unavailable.initialized() && gpio_calls == gp_before);
  gpio_error = 1;
  unavailable.begin(1);
  assert(!unavailable.initialized());
  sample(unavailable, 0, 1000);
  assert(reads == reads_before);
  s.begin(1);
  assert(!s.initialized() && timer_calls == 0);
  gpio_error = 0;
  timer_error = 1;
  s.begin(1);
  assert(!s.initialized() && timer_calls == 1 && channel_calls == 0);
  timer_error = 0;
  channel_error = 1;
  s.begin(1);
  assert(!s.initialized() && channel_calls == 1);
  s.update(1000);
  s.end();
  assert(duty_calls == 0 && stop_calls == 0);
  channel_error = 0;
  unavailable.begin(1);
  assert(unavailable.initialized());
  unavailable.end();
  assert(!unavailable.initialized());

  s.begin(1, false);
  assert(s.initialized() && duty == 255);
  s.set_brightness(100);
  s.set_pattern(LedPattern::solid_on);
  s.update(900);
  assert(duty == 155);
  s.set_pattern(LedPattern::slow_blink);
  s.update(901);
  assert(duty == 155);
  s.set_pattern(LedPattern::slow_blink);  // Reapplying state must not restart it.
  s.update(1401);
  assert(duty == 255);
  s.set_pattern(LedPattern::fast_blink);
  s.update(max - 99);
  assert(duty == 155);
  s.update(24);
  assert(duty == 155);
  s.update(25);
  assert(duty == 255);  // Exactly 125ms elapsed across uint32_t rollover.
  s.end();
  assert(idle == 1);
  s.begin(1, true);
  assert(duty == 0);
  // GPS fix + advertising already selects triple blink. Press during its dark tail.
  s.set_brightness(100);
  s.set_pattern(LedPattern::triple_blink);
  s.update(1000);
  assert(duty == 100);
  s.update(1800);
  assert(duty == 0);
  s.begin_button_feedback();
  for (unsigned dt = 0; dt < 450; dt += 10) {
    s.set_pattern(LedPattern::triple_blink);
    s.update(1810 + dt);
    const bool lit = dt < 80 || (dt > 160 && dt < 240) || (dt > 320 && dt < 400);
    assert(duty == (lit ? 100u : 0u));
  }
  s.begin_button_feedback();
  s.set_pattern(LedPattern::fast_blink);
  s.update(2260);
  assert(duty == 100);
  s.update(2385);
  assert(duty == 0);
  s.set_pattern(LedPattern::heartbeat);
  s.update(2395);
  assert(duty == 100);
  s.end();
  assert(idle == 0);
}
