#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
d="$(mktemp -d)"
trap 'rm -rf -- "$d"' EXIT
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/imu_notification_fixture.cpp src/imu_payload.cpp -o "$d/fixture"
"$d/fixture" > "$d/frames"
"${TSC:-tsc}" --strict --target ES2018 --module commonjs --outDir "$d" tests/imu_consumer_contract/decodeBenchImu.ts
node tests/imu_consumer_contract/check.cjs "$d/decodeBenchImu.js" "$d/frames"
