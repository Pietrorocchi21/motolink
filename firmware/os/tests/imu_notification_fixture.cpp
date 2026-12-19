#include "motolink/imu_payload.hpp"
#include <cassert>
#include <cstdio>

int main() {
  using namespace motolink;
  ImuSample sample{};
  sample.valid = true;
  sample.ax = -8192;
  sample.ay = 8192;
  sample.az = -32768;
  sample.gx = 16;
  sample.gy = -16;
  sample.gz = 536;
  sample.temperature = -512;
  const uint32_t times[] = {0xfffffff0u, 0xfffffffau, 4u, 14u};
  for (auto ts : times) {
    sample.timestamp_ms = ts;
    sample.ax = (ts == times[0] || ts == times[2]) ? 0 : -8192;
    ImuPayload payload{};
    assert(make_imu_payload(sample, payload) == ImuPayloadStatus::ok);
    for (std::size_t n = 0; n < sizeof(payload); ++n)
      std::printf("%02x", static_cast<unsigned>(reinterpret_cast<const unsigned char*>(&payload)[n]));
    std::putchar('\n');
  }
}
