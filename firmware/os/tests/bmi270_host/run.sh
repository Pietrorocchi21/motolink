#!/usr/bin/env bash
set -eu
t=$(cd "$(dirname "$0")" && pwd); root=$(cd "$t/../.." && pwd)
vendor="$root/third_party/bmi270"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for h in driver/spi_master.h esp_log.h esp_rom_sys.h freertos/FreeRTOS.h freertos/task.h; do
  mkdir -p "$(dirname "$tmp/$h")"
  printf '#include "fake_esp.hpp"\n' > "$tmp/$h"
done
for f in bmi2 bmi270; do
  cc -std=c99 -I"$vendor" -c "$vendor/$f.c" -o "$tmp/$f.o"
done
c++ -std=c++17 -Wall -Wextra -I"$tmp" -I"$t" -I"$root/include" -I"$vendor" \
    "$root/src/imu.cpp" "$root/src/imu_payload.cpp" "$t/test.cpp" "$tmp/bmi2.o" "$tmp/bmi270.o" -o "$tmp/test"
"$tmp/test"
