#include "motolink/board_readiness.hpp"
#include <cassert>

using namespace motolink;

int main() {
  Core core;
  constexpr auto imu_ble = MOD_IMU | MOD_BLE;

  core.begin(0);
  check_board_readiness(core, imu_ble, false, true, true, BleState::starting);
  assert(core.status().state == State::booting && core.status().fault_code == 0);
  check_board_readiness(core, imu_ble, false, true, true, BleState::advertising);
  assert(core.status().state == State::ready && core.status().fault_code == 0);
  check_board_readiness(core, imu_ble, false, true, true, BleState::connected);
  check_board_readiness(core, imu_ble, false, true, true, BleState::starting);
  assert(core.status().state == State::ready);
  check_board_readiness(core, imu_ble, false, true, true, BleState::failed);
  assert(core.status().state == State::fault && core.status().fault_code == fault_imu_ble);
  check_board_readiness(core, imu_ble, false, true, true, BleState::advertising);
  assert(core.status().state == State::fault);

  core.begin(1);
  check_board_readiness(core, imu_ble, false, true, true, BleState::connected);
  assert(core.status().state == State::ready);

  core.begin(2);
  check_board_readiness(core, imu_ble, false, true, true, BleState::starting);
  check_board_readiness(core, imu_ble, false, true, true, BleState::failed);
  assert(core.status().state == State::fault && core.status().fault_code == fault_imu_ble);

  core.begin(3);
  check_board_readiness(core, MOD_IMU, false, true, true, BleState::failed);
  assert(core.status().fault_code == fault_imu_ble);

  core.begin(4);
  check_board_readiness(core, MOD_BLE, false, true, true, BleState::starting);
  assert(core.status().fault_code == fault_imu_init);
  check_board_readiness(core, MOD_BLE, false, true, true, BleState::failed);
  assert(core.status().fault_code == fault_imu_init);

  core.begin(5);
  check_board_readiness(core, MOD_GNSS, true, false, false, BleState::off);
  assert(core.status().state == State::ready);

  core.begin(6);
  check_board_readiness(core, 0, true, false, false, BleState::off);
  assert(core.status().fault_code == fault_gnss_init);

  core.begin(7);
  check_board_readiness(core, MOD_STORAGE, false, false, false, BleState::failed);
  assert(core.status().state == State::ready);

  core.begin(8);
  check_board_readiness(core, MOD_IMU, false, true, false, BleState::off);
  assert(core.status().state == State::ready);
}
