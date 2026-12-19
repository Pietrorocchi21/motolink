#include "motolink/imu_payload.hpp"
#include <limits>

namespace motolink {
namespace {
constexpr int32_t raw_span = 32768;

int32_t scaled(int16_t raw, int32_t numerator, int32_t denominator) {
  const int32_t product = static_cast<int32_t>(raw) * numerator;
  const int32_t half = denominator / 2;
  return (product + (product < 0 ? -half : half)) / denominator;
}

bool within_int16(int32_t value) {
  return value >= std::numeric_limits<int16_t>::min() &&
         value <= std::numeric_limits<int16_t>::max();
}
}

static_assert(sizeof(ImuPayload) == 18, "Keep the legacy BLE frame size");

ImuPayloadStatus make_imu_payload(const ImuSample& sample, ImuPayload& output) {
  if (!sample.valid || sample.temperature == std::numeric_limits<int16_t>::min()) {
    return ImuPayloadStatus::invalid_sample;
  }

  // (2000 dps * 1000 mdps/dps) / 32768 counts = 15625 / 256 exactly.
  const int32_t gx = scaled(sample.gx, 15625, 256);
  const int32_t gy = scaled(sample.gy, 15625, 256);
  const int32_t gz = scaled(sample.gz, 15625, 256);
  if (!within_int16(gx) || !within_int16(gy) || !within_int16(gz)) {
    return ImuPayloadStatus::gyro_out_of_range;
  }

  ImuPayload frame{};
  frame.timestamp_ms = sample.timestamp_ms;
  frame.ax = static_cast<int16_t>(scaled(sample.ax, 4000, raw_span));
  frame.ay = static_cast<int16_t>(scaled(sample.ay, 4000, raw_span));
  frame.az = static_cast<int16_t>(scaled(sample.az, 4000, raw_span));
  frame.gx = static_cast<int16_t>(gx);
  frame.gy = static_cast<int16_t>(gy);
  frame.gz = static_cast<int16_t>(gz);
  // Bosch BMI270: deg C = 23 + temperature_counts / 512.
  frame.temperature = static_cast<int16_t>(2300 + scaled(sample.temperature, 100, 512));
  output = frame;
  return ImuPayloadStatus::ok;
}
}  // namespace motolink
