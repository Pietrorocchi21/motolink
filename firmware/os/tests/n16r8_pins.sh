#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
mkdir "$tmp/config"
cp ../../docs/OMNIRIQ_{USB,GPIO}.md "$tmp"
sed -nE 's/^(CONFIG_MOTOLINK_(IMU_CS|IMU_INT|GNSS_RX|IMU_SPI_HOST))=([0-9]+)$/#define \1 \3/p' espidf/sdkconfig.defaults > "$tmp/config/sdkconfig.h"
for key in N16R8_CANDIDATE BLE_ENABLED GNSS_TRIP_ASYNC_BENCH; do
  echo "#define CONFIG_MOTOLINK_$key 1" >> "$tmp/config/sdkconfig.h"
done
check() { bash tools/check_n16r8.sh "$tmp" "$tmp"; }
check
sed -i 's/GPIO9,/GPIO12,/' "$tmp/OMNIRIQ_GPIO.md"
if check 2>"$tmp/error"; then exit 1; fi
grep 'GPIO mismatch' "$tmp/error"
cp ../../docs/OMNIRIQ_GPIO.md "$tmp"
sed -i 's/CANDIDATE 1/CANDIDATE 0/' "$tmp/config/sdkconfig.h"
if check 2>"$tmp/error"; then exit 1; fi
grep -q 'static assertion failed' "$tmp/error"
