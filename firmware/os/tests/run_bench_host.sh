#!/usr/bin/env bash
# Host regressions only. Does not talk to hardware or use the network.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
case "${1:-}" in
  "") export OMNIRIQ_BENCH_ART=synthetic ;;
  --private-preview)
    export OMNIRIQ_BENCH_ART=private
    if [[ ! -f tools/Omniriq-One-Navigazione.html ]]; then
      echo "Missing private preview: tools/Omniriq-One-Navigazione.html" >&2
      exit 1
    fi ;;
  *) echo "Usage: bash tests/run_bench_host.sh [--private-preview]" >&2; exit 2 ;;
esac
if (( $# > 1 )); then exit 2; fi
echo "Navigation test artwork: $OMNIRIQ_BENCH_ART"
tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT

bash tests/bmi270_host/run.sh
bash tests/gap_host/run.sh
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/board_bus_pins_test.cpp -o "$tmp/board_bus_pins"
"$tmp/board_bus_pins"
c++ -std=c++17 -Wall -Wextra -Werror -Iinclude tests/imu_payload_test.cpp src/imu_payload.cpp -o "$tmp/imu_payload"
"$tmp/imu_payload"
python3 -B tests/check_imu_notification_values_test.py
c++ -std=c++17 -Wall -Wextra -Wformat=2 -Werror -Iinclude tests/imu_notification_fixture.cpp src/imu_payload.cpp -o "$tmp/imu_notification_fixture"
"$tmp/imu_notification_fixture" > "$tmp/imu-values"
head -n 2 "$tmp/imu-values" > "$tmp/before-notification.txt"
tail -n 2 "$tmp/imu-values" > "$tmp/after-notification.txt"
python3 -B tools/check_imu_notification_values.py --require-axis-change --before "$tmp/before-notification.txt" --after "$tmp/after-notification.txt" > "$tmp/imu-capture.json"
python3 -B - "$tmp/imu-capture.json" <<'PYIMUCAPTURE'
import json
import sys
with open(sys.argv[1]) as file:
    report = json.load(file)
assert report["before"]["axis_changes"] == report["after"]["axis_changes"] == 1
assert report["last_before_to_first_after_ms"] == 10
assert report["after"]["last"] == dict(uptime_ms=14, ax=-1000, ay=1000, az=-4000,
                                       gx=977, gy=-977, gz=32715, temperature_centi_c=2200)
assert report["wire_values_valid"] and not report["radio_receipt_verified"]
PYIMUCAPTURE
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/storage_log_writer_test.cpp src/storage_log_writer.cpp -o "$tmp/storage_log_writer"
"$tmp/storage_log_writer" "$tmp/events.bin"
python3 -B tests/storage_log_validator_test.py
python3 -B tests/storage_log_audit_test.py
python3 -B tests/pending_log_test.py
python3 -B tests/recover_gnss_gpx_v1_test.py
python3 -B tests/export_gnss_log_v1_test.py
python3 -B tests/export_gnss_gpx_v1_test.py
python3 -B tests/report_gnss_coverage_v1_test.py
python3 -B tools/validate_log_v1.py "$tmp/events.bin" > "$tmp/events.json"
python3 -B - "$tmp/events.json" <<'PYTEST'
import json
import sys
with open(sys.argv[1], encoding="utf-8") as file:
    info = json.load(file)
assert (info["type"], info["records"], info["start_ms"], info["end_ms"]) == ("events", 2, 10, 14)
PYTEST
bash tests/storage_host/run.sh
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/nmea_test.cpp src/nmea.cpp -o "$tmp/nmea"
"$tmp/nmea"
c++ -std=c++11 -Wall -Wextra -Wformat=2 -Werror -Iinclude tests/gnss_v1_bridge_test.cpp src/nmea.cpp src/storage_log_writer.cpp -o "$tmp/gnss_v1_bridge"
"$tmp/gnss_v1_bridge" "$tmp/gnss-bridge.bin"
python3 -B tests/historical_v1_test.py "$tmp/gnss-bridge.bin"
python3 -B tools/export_gnss_log_v1.py "$tmp/gnss-bridge.bin" > "$tmp/gnss-bridge.csv"
printf 'uptime_ms,fix_quality,latitude_deg,longitude_deg,speed_kmh,satellites\n100,2,-12.0000000,179.0000000,37.0,8\n' > "$tmp/gnss-bridge.expected"
diff -u "$tmp/gnss-bridge.expected" "$tmp/gnss-bridge.csv"
python3 -B - "$tmp/gnss-bridge.bin" <<'PYGPS'
import struct
import sys
from pathlib import Path
assert struct.unpack("<IiihhhBBBB", Path(sys.argv[1]).read_bytes()[24:]) == (100, -120000000, 1790000000, 370, 453, -13, 2, 8, 9, 0)
PYGPS
c++ -std=c++11 -Wall -Wextra -Wformat=2 -Werror -Iinclude tests/display_state_test.cpp src/nmea.cpp -o "$tmp/display_state"
"$tmp/display_state"
c++ -std=c++11 -Wall -Wextra -Wformat=2 -Werror -Iinclude tests/navigation_view_test.cpp -o "$tmp/navigation_view"
"$tmp/navigation_view"
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/maneuver_tracker_test.cpp -o "$tmp/maneuver_tracker"
"$tmp/maneuver_tracker"
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/navigation_presentation_test.cpp -o "$tmp/navigation_presentation"
"$tmp/navigation_presentation"
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/navigation_band_raster_test.cpp -o "$tmp/navigation_band_raster"
"$tmp/navigation_band_raster"
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/navigation_band_commit_test.cpp -o "$tmp/navigation_band_commit"
"$tmp/navigation_band_commit"
c++ -std=c++11 -Wall -Wextra -Werror -Itests/lcd_host -Iinclude tests/lcd_host/test.cpp src/nmea.cpp -o "$tmp/lcd_bridge"
"$tmp/lcd_bridge"
python3 -B tests/lcd_pattern_test.py
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/bench_imu_timing_test.cpp -o "$tmp/imu_timing"
"$tmp/imu_timing"
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/route_distance_test.cpp -o "$tmp/route_distance"
"$tmp/route_distance"
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/local_route_replay_test.cpp -o "$tmp/local_route_replay"
"$tmp/local_route_replay"
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/local_route_projection_test.cpp -o "$tmp/local_route_projection"
"$tmp/local_route_projection"
python3 -B tools/render_native_navigation.py "$tmp/native_navigation.png"
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/trip_badge_test.cpp -o "$tmp/trip_badge"
"$tmp/trip_badge"
bash tools/render_navigation_frames.sh "$tmp/navigation_frames"
bash tools/render_minimap_replay.sh "$tmp/minimap_replay"
c++ -std=c++11 -Wall -Wextra -Wformat=2 -Werror -Iinclude tests/display_row_updates_test.cpp -o "$tmp/display_row_updates"
"$tmp/display_row_updates"
c++ -std=c++11 -Wall -Wextra -Wformat=2 -Werror -Iinclude tests/display_frame_commit_test.cpp -o "$tmp/display_frame_commit"
"$tmp/display_frame_commit"
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/console_line_test.cpp -o "$tmp/console_line"
"$tmp/console_line"
c++ -std=c++11 -Wall -Wextra -Werror -DCONFIG_MOTOLINK_N16R8_CANDIDATE=1 -Iinclude tests/console_line_test.cpp -o "$tmp/console_edit"
"$tmp/console_edit"
python3 -B tests/imu_snapshot_test.py
bash tests/console_app_host/run.sh
bash tests/console_app_host/nav_link.sh
c++ -std=c++11 -Wall -Wextra -Wformat=2 -Werror -Iinclude tests/console_status_test.cpp -o "$tmp/console_status"
"$tmp/console_status"
c++ -std=c++11 -Wall -Wextra -Werror -Itests/gnss_uart_host -Iinclude tests/gnss_uart_host/test.cpp src/gnss_uart.cpp src/nmea.cpp -o "$tmp/gnss_uart"
"$tmp/gnss_uart"
c++ -std=c++11 -Wall -Wextra -Werror -Itests/imu_spi_host -Iinclude tests/imu_spi_host/test.cpp src/imu_spi.cpp -o "$tmp/imu_spi"
"$tmp/imu_spi"
c++ -std=c++11 -Wall -Wextra -Werror -Itests/status_host -Iinclude tests/status_host/test.cpp src/status.cpp src/nmea.cpp -o "$tmp/status"
"$tmp/status"
# Board readiness uses the public module mask; host cases supply all flags explicitly.
touch "$tmp/sdkconfig.h"
c++ -std=c++11 -Wall -Wextra -Werror -I"$tmp" -Iinclude tests/board_readiness_test.cpp src/core.cpp -o "$tmp/board_readiness"
"$tmp/board_readiness"
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/bench_gpx_test.cpp -o "$tmp/bench_gpx"
"$tmp/bench_gpx"
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/bench_route_session_test.cpp src/nmea.cpp -o "$tmp/route_session"
"$tmp/route_session"
python3 -B tests/gpx_demo_test.py
python3 -B tests/prepare_bench_gpx_test.py
python3 -B tests/gpx_limit_test.py
python3 -B tests/bench_profile_test.py
python3 -B tests/bench_manifest_test.py
python3 -B tests/ota_contract_test.py
printf '%s\n' 'PASS: BMI270/SPI, BLE, board bus configuration, IMU payload, console, NMEA/UART, LED/button, board readiness, and V1 log file round trip'

c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/obd_live_read_test.cpp -o "$tmp/obd_live_read"
"$tmp/obd_live_read"
printf '%s\n' 'PASS: offline OBD capability, RPM and coolant decoding (synthetic only)'

c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/obd_fault_report_test.cpp -o "$tmp/obd_fault_report"
"$tmp/obd_fault_report"
printf '%s\n' 'PASS: offline OBD fault report states and code preservation (synthetic only)'

c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/obd_fault_session_test.cpp -o "$tmp/obd_fault_session"
"$tmp/obd_fault_session"
printf '%s\n' 'PASS: offline OBD fault response ticket, source, timeout and disconnect'
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/obd_fault_presentation_test.cpp -o "$tmp/obd_fault_presentation"
"$tmp/obd_fault_presentation"
printf '%s\n' 'PASS: offline fault presentation preserves unknown codes and requires an exact cited profile'
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tools/dtc_replay.cpp -o "$tmp/dtc_replay"
"$tmp/dtc_replay" > "$tmp/dtc.out"
diff -u tests/dtc_replay.expected "$tmp/dtc.out"
printf '%s\n' 'PASS: synthetic DTC exact vehicle, no cross-model references, silence distinct from empty reply'
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/service_interval_test.cpp -o "$tmp/service_interval"
"$tmp/service_interval"
printf '%s\n' 'PASS: offline service schedule distinguishes incomplete evidence and does not use GPX mileage'

c++ -std=c++11 -Wall -Wextra -Wformat=2 -Werror -Iinclude tests/service_history_test.cpp -o "$tmp/service_history"
"$tmp/service_history"
printf '%s\n' 'PASS: offline service history separates vehicles and service scopes, rejects conflicts, and respects missing odometer'

c++ -std=c++11 -Wall -Wextra -Wformat=2 -Werror -Iinclude tests/service_backup_test.cpp -o "$tmp/service_backup"
"$tmp/service_backup"
"$tmp/service_backup" save-fixture "$tmp/maintenance.backup"
"$tmp/service_backup" restore-fixture "$tmp/maintenance.backup"
head -c -1 "$tmp/maintenance.backup" > "$tmp/maintenance-truncated.backup"
if "$tmp/service_backup" restore-fixture "$tmp/maintenance-truncated.backup"; then
  echo 'truncated maintenance snapshot unexpectedly accepted' >&2
  exit 1
fi
printf '%s\n' 'PASS: offline maintenance snapshot round trip and conflict rollback'
