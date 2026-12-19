#include "driver/gpio.h"
#include "driver/ledc.h"
#include "motolink/status.hpp"
#include <cassert>
#include <limits>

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
  s.end();
  assert(idle == 0);
}
