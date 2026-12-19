#!/usr/bin/env bash
# Host checks for the opt-in n16r8-async profile.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
candidate=(-DCONFIG_MOTOLINK_N16R8_CANDIDATE=1 -DCONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH=1)
cat > "$tmp/check.cpp" <<'CPP'
#include "motolink/board_bus_pins.hpp"
using namespace motolink::board_bus_pins;
static_assert(imu_sclk == 9 && imu_miso == 10 && imu_mosi == 11, "candidate SPI");
static_assert(sd_clk == 14 && sd_cmd == 13 && sd_d0 == 12, "unchanged SDMMC");
static_assert(profile_supported(true, true), "shared SPI/SD pin");
static_assert(imu_pins_supported(true, 5, 6) && !sd_uses_pin(5) && !sd_uses_pin(6), "CS/INT");
static_assert(gnss_imu_pins_supported(true, true, 4, 5, 6) &&
              gnss_sd_pins_supported(true, true, 4), "GNSS RX");
CPP
flags=(-std=c++11 -Wall -Wextra -Werror)
c++ "${flags[@]}" -Iinclude -fsyntax-only tests/board_bus_pins_test.cpp
c++ "${flags[@]}" "${candidate[@]}" -Iinclude -fsyntax-only "$tmp/check.cpp"
# Reject the old overlay specifically because the SPI and SD pins overlap.
if c++ "${flags[@]}" -Iinclude -fsyntax-only "$tmp/check.cpp" 2>"$tmp/rejected"; then
  exit 1
fi
grep -q 'static assertion failed: shared SPI/SD pin' "$tmp/rejected"
if c++ "${flags[@]}" -DCONFIG_MOTOLINK_N16R8_CANDIDATE=1 -Iinclude -fsyntax-only "$tmp/check.cpp" 2>"$tmp/rejected"; then
  exit 1
fi
grep -q 'requires asynchronous GNSS trip recording' "$tmp/rejected"
for variant in original candidate; do
  extra=()
  if [[ "$variant" == candidate ]]; then extra=("${candidate[@]}" -DTEST_DEVKITC_V11); fi
  c++ "${flags[@]}" "${extra[@]}" -Itests/imu_spi_host -Iinclude \
    tests/imu_spi_host/test.cpp src/imu_spi.cpp -o "$tmp/$variant"
  "$tmp/$variant"
done
echo "PASS: DevKitC-1 v1.1 host candidate and original SPI mapping"
