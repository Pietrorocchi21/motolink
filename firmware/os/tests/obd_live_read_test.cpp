#include "motolink/obd_live_read.hpp"
#include <cassert>

using namespace motolink;

int main() {
  using S = ObdReadState;
  const auto rpm = ObdMetric::engine_speed;
  const auto temp = ObdMetric::coolant;
  const uint8_t both[] = {0x41, 0, 0x08, 0x10, 0, 0};
  const uint8_t coolant[] = {0x41, 5, 130};
  const uint8_t stationary[] = {0x41, 0x0C, 0, 0};
  const uint8_t running[] = {0x41, 0x0C, 0x13, 0x89};
  const uint8_t nope[] = {0x7F, 1, 0x12};
  const uint8_t not_supported[] = {0x41, 0, 0, 0x10, 0, 0};
  const uint8_t subzero[] = {0x41, 5, 33};
  auto support = obd_support(both, sizeof both);
  assert(support.known && support.mask == 0x08100000u);
  auto read = obd_live_read(temp, support, coolant, sizeof coolant);
  assert(read.state == S::decoded && read.value == 90);
  assert(obd_live_read(temp, support, subzero, sizeof subzero).value == -7);
  read = obd_live_read(rpm, support, stationary, sizeof stationary);
  assert(read.state == S::decoded && read.value == 0);
  read = obd_live_read(rpm, support, running, sizeof running);
  assert(read.state == S::decoded && read.value == 5001); // 1250.25 rpm
  assert(obd_live_read(rpm, support, nullptr, 0).state == S::absent);
  assert(obd_live_read(rpm, support, nullptr, 4).state == S::invalid);
  assert(obd_live_read(rpm, support, running, 3).state == S::invalid);
  assert(obd_live_read(temp, support, running, sizeof running).state == S::invalid);
  assert(obd_live_read(temp, support, nope, sizeof nope).state == S::invalid);
  support = obd_support(not_supported, sizeof not_supported);
  assert(obd_live_read(temp, support, coolant, sizeof coolant).state == S::unsupported);
  assert(obd_live_read(rpm, support, running, sizeof running).state == S::decoded);
  assert(obd_live_read(rpm, obd_support(both, 5), running, sizeof running).state == S::capability_unknown);
  assert(!obd_support(coolant, sizeof coolant).known);
}
