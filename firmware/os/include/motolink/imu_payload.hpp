#pragma once
#include "motolink/ble.hpp"
#include "motolink/imu.hpp"

namespace motolink {
enum class ImuPayloadStatus { ok, invalid_sample, gyro_out_of_range };

// Convert the fixed BMI270 bench ranges (+/-4 g, +/-2000 dps) to the
// existing BLE units. Leave the output unchanged on error so the caller
// can drop the sample rather than publish a wrapped or clipped value.
ImuPayloadStatus make_imu_payload(const ImuSample& sample, ImuPayload& output);
}  // namespace motolink
