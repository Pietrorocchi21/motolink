#include "motolink/imu_payload.hpp"
#include <cassert>
#include <limits>

int main() {
  using namespace motolink;
  ImuSample sample{};
  ImuPayload out{};
  out.timestamp_ms = 31;
  assert(make_imu_payload(sample, out) == ImuPayloadStatus::invalid_sample);
  assert(out.timestamp_ms == 31);
  sample.valid = true;
  sample.timestamp_ms = 123;
  sample.ax = -8192;
  sample.ay = 8192;
  sample.az = -32768;
  sample.gx = 16;
  sample.gy = -16;
  sample.gz = 536;
  sample.temperature = -512;
  assert(make_imu_payload(sample, out) == ImuPayloadStatus::ok);
  assert(out.timestamp_ms == 123 && out.ax == -1000 && out.ay == 1000 && out.az == -4000);
  assert(out.gx == 977 && out.gy == -977 && out.gz == 32715 && out.temperature == 2200);
  sample.timestamp_ms = 130;
  sample.gz = 537;
  assert(make_imu_payload(sample, out) == ImuPayloadStatus::gyro_out_of_range);
  assert(out.timestamp_ms == 123 && out.gz == 32715);
  sample.gz = -32768;
  assert(make_imu_payload(sample, out) == ImuPayloadStatus::gyro_out_of_range);
  sample.gz = 0;
  sample.temperature = std::numeric_limits<int16_t>::min();
  assert(make_imu_payload(sample, out) == ImuPayloadStatus::invalid_sample);
}
