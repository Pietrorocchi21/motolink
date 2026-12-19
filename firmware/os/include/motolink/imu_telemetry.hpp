#pragma once

#include "motolink/imu_payload.hpp"

namespace motolink {

// Read outcomes are separate from conversion and BLE delivery. Hardware
// configured at 100 Hz does not imply the firmware observes every sample.
struct ImuPollStats {
  uint32_t attempts = 0;
  uint32_t not_ready = 0;
  uint32_t read_failed = 0;
  uint32_t temperature_invalid = 0;
  uint32_t inactive = 0;
  uint32_t valid = 0;

  void count(Imu::ReadState outcome) {
    ++attempts;
    switch (outcome) {
      case Imu::ReadState::not_ready: ++not_ready; break;
      case Imu::ReadState::read_failed: ++read_failed; break;
      case Imu::ReadState::temperature_invalid: ++temperature_invalid; break;
      case Imu::ReadState::inactive: ++inactive; break;
      case Imu::ReadState::valid: ++valid; break;
    }
  }
};

// Optional bench-local categories for payloads that reached BLE.
struct ImuNotifyStats {
  uint32_t unavailable = 0, not_connected = 0, not_subscribed = 0;
  uint32_t congested = 0, stack_rejected = 0, queued = 0;
  void count(ImuNotifyResult result) {
    switch (result) {
      case ImuNotifyResult::not_attempted: break;
      case ImuNotifyResult::unavailable: ++unavailable; break;
      case ImuNotifyResult::not_connected: ++not_connected; break;
      case ImuNotifyResult::not_subscribed: ++not_subscribed; break;
      case ImuNotifyResult::congested: ++congested; break;
      case ImuNotifyResult::stack_rejected: ++stack_rejected; break;
      case ImuNotifyResult::queued: ++queued; break;
    }
  }
};

// Counters exposed by the existing IMU_STATS console command. Queued
// means accepted by the BLE stack, not received by the remote device.
struct ImuTelemetry {
  uint32_t valid_samples = 0;
  uint32_t gyro_range_drops = 0;
  uint32_t notify_queued = 0;

  ImuNotifyResult publish(const ImuSample& sample, Ble& ble) {
    if (!sample.valid) return ImuNotifyResult::not_attempted;
    ++valid_samples;
    ImuPayload payload{};
    const auto status = make_imu_payload(sample, payload);
    if (status == ImuPayloadStatus::gyro_out_of_range) ++gyro_range_drops;
    if (status != ImuPayloadStatus::ok) return ImuNotifyResult::not_attempted;
    const auto result = ble.try_notify_imu(payload);
    if (result == ImuNotifyResult::queued) ++notify_queued;
    return result;
  }
};

}  // namespace motolink
