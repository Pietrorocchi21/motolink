#pragma once

#include "motolink/ble.hpp"
#include "motolink/board.hpp"
#include "motolink/core.hpp"

namespace motolink {

// Numeric values exposed by the existing STATUS fault field.
constexpr std::uint16_t fault_gnss_init = 100;
constexpr std::uint16_t fault_imu_init = 101;
constexpr std::uint16_t fault_imu_ble = 102;

inline void check_board_readiness(Core& core, std::uint32_t modules, bool gnss_required,
                                  bool imu_required, bool ble_for_imu_required, BleState ble) {
  if (gnss_required && !(modules & MOD_GNSS)) {
    core.fail(fault_gnss_init);
    return;
  }
  if (imu_required && !(modules & MOD_IMU)) {
    core.fail(fault_imu_init);
    return;
  }
  if (ble_for_imu_required) {
    if (!(modules & MOD_BLE) || ble == BleState::failed || ble == BleState::off) {
      core.fail(fault_imu_ble);
      return;
    }
    // begin() can succeed before GATT and advertising are ready. A normal
    // disconnect/re-advertise after boot must not send Core back to booting.
    if (ble != BleState::advertising && ble != BleState::connected) return;
  }
  core.initialization_complete();
}

}  // namespace motolink
