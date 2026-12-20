#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
d="$(mktemp -d)"
trap 'rm -rf -- "$d"' EXIT
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/imu_notification_fixture.cpp src/imu_payload.cpp -o "$d/fixture"
"$d/fixture" > "$d/frames"
"${TSC:-tsc}" --strict --target ES2018 --module commonjs --outDir "$d" tests/imu_consumer_contract/decodeBenchImu.ts
TRACE_SYNTHETIC_IMU=1 bash tests/gap_host/run.sh > "$d/trace"
for peer in 7 8; do
  awk -v peer="$peer" '$1 == "IMU_HEX" && $2 == peer {print $3}' "$d/trace" > "$d/$peer.hex"
done
python3 -B tools/check_imu_notification_values.py --require-axis-change \
  --before "$d/7.hex" --after "$d/8.hex" > "$d/report.json"
node tests/imu_consumer_contract/check.cjs "$d/decodeBenchImu.js" "$d/frames" "$d"
