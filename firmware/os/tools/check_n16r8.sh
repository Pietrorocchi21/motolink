#!/usr/bin/env bash
# Run alongside verify_bench_profile on the same trusted build.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
docs=${2:-$root/../../docs}
grep -Fxq '# Primo collaudo USB · n16r8-nav' "$docs/OMNIRIQ_USB.md"
grep -F 'DevKitC-1 N16R8 v1.1' "$docs/OMNIRIQ_USB.md" | grep -Fq '(OMNIRIQ_GPIO.md)'
for field in '| SCLK | GPIO12 | GPIO9,' '| MISO | GPIO13 | GPIO10,' 'MOSI 11, CS 5, INT 6' 'CLK 14, CMD 13 e D0 12' '| 4 | UART1 RX | UART1 RX |'; do
  grep -Fq "$field" "$docs/OMNIRIQ_GPIO.md" || { echo "GPIO mismatch: $field" >&2; exit 1; }
done
c++ -std=c++17 -fsyntax-only -x c++ -I"$root/include" -include "$1/config/sdkconfig.h" - <<'CPP'
#include "motolink/board_bus_pins.hpp"
using namespace motolink::board_bus_pins;
static_assert(CONFIG_MOTOLINK_N16R8_CANDIDATE && CONFIG_MOTOLINK_BLE_ENABLED);
static_assert(CONFIG_MOTOLINK_IMU_SPI_HOST == 2 && CONFIG_MOTOLINK_GNSS_RX == 4);
static_assert(CONFIG_MOTOLINK_IMU_CS == 5 && CONFIG_MOTOLINK_IMU_INT == 6);
static_assert(imu_sclk == 9 && imu_miso == 10 && imu_mosi == 11);
static_assert(sd_clk == 14 && sd_cmd == 13 && sd_d0 == 12);
CPP
