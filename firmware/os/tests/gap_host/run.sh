#!/usr/bin/env bash
set -eu
t=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$t/../.." && pwd)
vendor="$root/third_party/bmi270"
spi="$root/tests/bmi270_host"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/gap" "$tmp/spi/driver" "$tmp/spi/freertos"
for h in esp_bt.h esp_bt_main.h esp_gap_ble_api.h esp_gatts_api.h esp_err.h esp_log.h nvs_flash.h esp_timer.h; do
  printf '#include "fake_idf.hpp"\n' > "$tmp/gap/$h"
done
for h in driver/spi_master.h esp_log.h esp_rom_sys.h freertos/FreeRTOS.h freertos/task.h; do
  printf '#include "fake_esp.hpp"\n' > "$tmp/spi/$h"
done
for f in bmi2 bmi270; do
  cc -std=c99 -I"$vendor" -c "$vendor/$f.c" -o "$tmp/$f.o"
done
c++ -std=c++17 -Wall -Wextra -Werror -I"$tmp/spi" -I"$spi" -I"$root/include" -I"$vendor" \
    -DOMNIRIQ_IMU_GATT_INTEGRATION -c "$spi/test.cpp" -o "$tmp/spi-fixture.o"
c++ -std=c++17 -Wall -Wextra -Werror -I"$tmp/spi" -I"$spi" -I"$root/include" -I"$vendor" \
    -c "$root/src/imu.cpp" -o "$tmp/imu.o"
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -I"$tmp/gap" -I"$t" -I"$root/include" \
    "$root/src/ble.cpp" "$root/src/imu_payload.cpp" "$t/test.cpp" \
    "$tmp/imu.o" "$tmp/spi-fixture.o" "$tmp/bmi2.o" "$tmp/bmi270.o" -o "$tmp/gap_test"
"$tmp/gap_test"
