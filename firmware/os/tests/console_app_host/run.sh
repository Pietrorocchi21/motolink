#!/usr/bin/env bash
set -euo pipefail
export OMNIRIQ_BENCH_ART="${OMNIRIQ_BENCH_ART:-synthetic}"
preview=
trip_gpx=
if [[ ${1:-} == --trip-preview ]]; then
  if [[ $# == 4 && $3 == --trip-gpx && -n $4 ]]; then
    trip_gpx=$(python3 -c 'import os,sys; print(os.path.abspath(sys.argv[1]))' "$4")
  elif [[ $# != 2 ]]; then exit 2; fi
  [[ -n "$2" ]] || exit 2
  preview=$(python3 -c 'import os,sys; print(os.path.abspath(sys.argv[1]))' "$2")
fi
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT
for profile in gnss gnss-active imu gnss-imu gnss-sd gnss-sd-async gnss-sd-nav gnss-sd-n16 gnss-sd-n16-ble gnss-sd-n16-nav; do
  if [[ -n "$preview" ]]; then
    [[ "$profile" == gnss-sd-n16-nav ]] || continue
    export BAND_TRACE="$tmp/trip.raw"
  fi
  config=()
  sanitize=()
  if [[ "$profile" == gnss-sd-n16-nav && ${OMNIRIQ_MEMORY_CHECK:-0} == 1 ]]; then
    sanitize=(-DMEMORY_CYCLES -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
    export ASAN_OPTIONS=detect_leaks=${OMNIRIQ_LSAN:-1}:halt_on_error=1
    export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
  fi
  if [[ "$profile" == imu ]]; then config+=(-DOMNIRIQ_TEST_IMU); fi
  extras=()
  if [[ "$profile" == gnss-imu ]]; then
    config+=(-DOMNIRIQ_TEST_IMU -DOMNIRIQ_TEST_GNSS_ACTIVE -DOMNIRIQ_TEST_GNSS_IMU)
    extras+=(src/gnss_uart.cpp)
  fi
  if [[ "$profile" == gnss-active || "$profile" == gnss-sd || "$profile" == gnss-sd-* ]]; then
    config+=(-DOMNIRIQ_TEST_GNSS_ACTIVE)
    extras+=(src/gnss_uart.cpp)
  fi
  if [[ "$profile" == gnss-sd || "$profile" == gnss-sd-* ]]; then
    mkdir -p "$tmp/driver" "$tmp/$profile"
    for h in esp_vfs_fat.h driver/sdmmc_host.h sdmmc_cmd.h; do
      printf '#include "fake_idf.hpp"\n' > "$tmp/$h"
    done
    config+=(-DOMNIRIQ_TEST_GNSS_SD "-DMOTOLINK_STORAGE_MOUNT_PATH=\"$tmp/$profile\"" -I"$tmp" -Itests/storage_host)
    extras+=(src/storage.cpp src/storage_log_writer.cpp tests/console_app_host/storage_sim.cpp -Wl,--wrap=rename)
  fi
  if [[ "$profile" == gnss-sd-* ]]; then config+=(-DOMNIRIQ_TEST_GNSS_ASYNC); fi
  if [[ "$profile" == gnss-sd-nav ]]; then config=(-Itests/console_app_host -DTEST_SD_NAV -DCONFIG_MOTOLINK_GNSS_DEMO_ROUTE=1 "${config[@]}"); fi
  if [[ "$profile" == gnss-sd-n16* ]]; then
    config+=(-DCONFIG_MOTOLINK_N16R8_CANDIDATE=1 -DCONFIG_MOTOLINK_IMU_ENABLED=1
             -DCONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH=1 -Wl,--wrap=fwrite)
  fi
  if [[ "$profile" == gnss-sd-n16-ble || "$profile" == gnss-sd-n16-nav ]]; then
    mkdir -p "$tmp/bt"
    for h in esp_bt.h esp_bt_main.h esp_gap_ble_api.h esp_gatts_api.h esp_err.h esp_log.h nvs_flash.h esp_timer.h; do
      echo '#include "fake_idf.hpp"' > "$tmp/bt/$h"
    done
    for src in src/ble.cpp tests/gap_host/test.cpp; do
      obj="$tmp/bt/$(basename "$src").o"
      c++ "${sanitize[@]}" -std=c++17 -Wall -Wextra -Wno-unused-parameter -DTEST_NAV_LINK -DTEST_SD_BLE \
          -I"$tmp/bt" -Itests/gap_host -Iinclude -c "$src" -o "$obj"
      extras+=("$obj")
    done
    config+=(-DTEST_SD_BLE -DCONFIG_MOTOLINK_BLE_ENABLED=1 -DCONFIG_MOTOLINK_N16R8_BLE_BENCH=1)
  fi
  if [[ "$profile" == gnss-sd-n16-nav ]]; then
    config=(-Wl,--wrap=opendir -DCONFIG_MOTOLINK_IMU_POLL_STATS=1 -Itests/console_app_host -DTEST_NAV_LINK -DCONFIG_MOTOLINK_GNSS_DEMO_ROUTE=1 "${config[@]}")
  fi
  compile=(c++ "${sanitize[@]}" -pthread -std=c++11 -Wall -Wextra -Wformat=2 -Werror "${config[@]}" -Itests/console_app_host -Itests/gnss_uart_host -Iinclude \
    tests/console_app_host/test.cpp espidf/main/app_main.cpp src/core.cpp src/nmea.cpp src/imu_payload.cpp "${extras[@]}")
  if [[ "$profile" == gnss-sd-nav ]]; then
    "${compile[@]}" -DCONFIG_MOTOLINK_TRIP_MARK_BENCH=1 -DTEST_TRIP_MARK -o "$tmp/mark"
    "${compile[@]}" -DCONFIG_MOTOLINK_TRIP_MARK_BENCH=1 -DTEST_TRIP_MARK \
      -DCONFIG_MOTOLINK_BOOT_MINIMAP=1 -o "$tmp/map-start"
    python3 -B tests/console_app_host/mark.py "$tmp/mark" "$tmp/$profile" "$tmp/map-start"
    "${compile[@]}" -DCONFIG_MOTOLINK_LOCAL_GPX_BENCH=1 -DTEST_LOCAL_GPX tests/console_app_host/gpx_fault.cpp -Wl,--wrap=fopen -o "$tmp/local"
    "$tmp/local" trip-overflow > "$tmp/missing" 2>&1
    grep -Fxq '{"error":"gpx_missing"}' "$tmp/missing"
    if grep -Fq '"gpx":"loaded"' "$tmp/missing"; then exit 1; fi
    cp tests/demo_track.gpx "$tmp/$profile/DEMO.GPX"
    BUTTON_VIEW=1 "$tmp/local" trip-overflow > "$tmp/button-view" 2>&1
    USB_VIEW=1 "$tmp/local" trip-overflow > "$tmp/usb-view" 2>&1
    python3 -B - "$tmp/button-view" "$tmp/usb-view" <<'VIEW_CHECK'
import json, sys
from pathlib import Path
button, usb = (Path(path).read_text().splitlines() for path in sys.argv[1:])
def guidance(lines):
    return [line for line in lines if line.startswith(("DEMO RGB565 ", "DEMO route "))]
assert guidance(button) == guidance(usb)
assert not any(line.startswith("Service button:") for line in usb)
assert [json.loads(line) for line in usb if line.startswith("{")] == [
    {"gpx": "queued"}, {"gpx": "loaded"}, {"nav_view": "minimap"},
    {"nav_view": "minimap"}, {"error": "unknown_command"},
    {"nav_view": "arrow"}, {"nav_view": "minimap"}]
# Same first frame at the switch, then the map fades in. No stale cue after expiry.
assert guidance(usb)[-8:] == [
    "DEMO RGB565 arrow 04617b2f", "DEMO route left 67 m",
    "DEMO RGB565 minimap 04617b2f", "DEMO RGB565 minimap f4abdad7",
    "DEMO RGB565 arrow bef2235f", "DEMO route none 0 m",
    "DEMO RGB565 arrow 790042e9", "DEMO RGB565 minimap 790042e9"]
print("PASS: active GPX USB selection matches button frames, invalid input and expired fix")
VIEW_CHECK
    # Select a different prepared geometry, then fail twice and return to the default.
    sed 's/45[.]0010/45.0012/g' tests/demo_track.gpx > "$tmp/second.gpx"
    python3 -B tools/prepare_bench_gpx.py "$tmp/second.gpx" "$tmp/$profile/DEMO1.GPX" --turn 3:left |
      grep -Fq 'Use DEMO1.GPX and issue GPX_LOAD 3 LEFT 1 explicitly.'
    printf '<gpx>' > "$tmp/$profile/DEMO2.GPX"
    mv "$tmp/$profile/DEMO.GPX" "$tmp/default.gpx"
    python3 -B - "$tmp/local" "$tmp/$profile" <<'VERIFY_INVENTORY'
import json, os, subprocess, sys
from pathlib import Path
root = Path(sys.argv[2])
def copies():
    return {p.name: p.read_bytes() for p in root.glob("*.GPX")}
before = copies()
for mode in ("first", "active"):
    lines = subprocess.check_output([sys.argv[1], "trip-overflow"], env=dict(os.environ, GPX_LIST_TEST=mode),
                                    stderr=subprocess.STDOUT, text=True).splitlines()
    rows = [json.loads(s) for s in lines if s.startswith("{")]
    assert [r for r in rows if "gpx_slot" in r] == [
        {"gpx_slot": i, "status": {1:"compatible", 2:"invalid"}.get(i, "missing")} for i in range(10)]
    assert [r["gpx_list"] for r in rows if "gpx_list" in r] == ["queued", "done"]
    assert rows.count({"gpx":"loaded"}) == 1
    if mode == "first":
        assert rows.index({"gpx_list":"done"}) < rows.index({"gpx":"loaded"}) < rows.index({"error":"gpx_invalid"})
        assert rows[-1] == {"error":"gpx_busy"} and {"error":"gnss_trip_busy"} in rows
    assert [s for s in lines if s.startswith("DEMO route")] == ["DEMO route left 90 m"]
    start = lines.index("DEMO route left 90 m")
    assert [s for s in lines[start:] if s.startswith("DEMO RGB565")] == ["DEMO RGB565 arrow a685ae43"] * (5 if mode == "first" else 21)
    assert copies() == before
VERIFY_INVENTORY
    mv "$tmp/default.gpx" "$tmp/$profile/DEMO.GPX"
    GPX_SLOTS=1 "$tmp/local" trip-overflow > "$tmp/slots" 2>&1
    python3 -B - "$tmp/slots" <<'VERIFY_SLOTS'
import json, sys
from pathlib import Path
lines = Path(sys.argv[1]).read_text().splitlines()
assert [next(iter(json.loads(s).values())) for s in lines if s.startswith("{")] == [
    "queued", "gpx_busy", "loaded", "queued", "loaded", "queued", "gpx_invalid",
    "queued", "gpx_missing", "unknown_command", "unknown_command", "unknown_command",
    "queued", "loaded"], lines
assert [s for s in lines if s.startswith("DEMO route")] == [
    "DEMO route left 67 m", "DEMO route none 0 m", "DEMO route left 90 m",
    "DEMO route none 0 m", "DEMO route left 67 m"]
frames = {}
for line in lines:
    if line.startswith("DEMO RGB565 "):
        digest = line.split()[-1]
    if line.startswith("end "):
        frames[int(line.split()[1])] = digest
assert frames[6] == frames[13] == frames[26] == "751f3d6f"  # Await a fresh position
assert frames[7] == frames[27] == "04617b2f"
assert all(frames[t] == "a685ae43" for t in range(14, 26))
VERIFY_SLOTS
    echo 'PASS: numbered GPX choice, retained route on failure and explicit default reload'
    # Tick 6 reads a distant fix before publishing the route in the same loop.
    GPX_DISTANT=1 "$tmp/local" trip-overflow > "$tmp/distant" 2>&1
    sed -n '/^end 5$/,/^end 8$/p' "$tmp/distant" | grep -E '^(end |DEMO |\{"gpx")' | diff -u - <(cat <<'DISTANT'
end 5
{"gpx":"loaded"}
DEMO RGB565 arrow 751f3d6f
end 6
end 7
DEMO RGB565 arrow a531265f
end 8
DISTANT
)
    GPX_COMMAND_CHECK=1 "$tmp/local" trip-overflow > "$tmp/load" 2>&1 || { cat "$tmp/load"; exit 1; }
    python3 -B - "$tmp/load" <<'VERIFY_LOAD'
import sys
from pathlib import Path
lines = Path(sys.argv[1]).read_text().splitlines()
assert [line for line in lines if line.startswith('{')] == [
    '{"error":"unknown_command"}', '{"gpx":"queued"}', '{"error":"gpx_busy"}', '{"gpx":"loaded"}']
expected = ['{"gpx":"queued"}', '{"error":"gpx_busy"}', '{"gpx":"loaded"}',
            'end 6', 'DEMO RGB565 arrow 04617b2f', 'DEMO route left 67 m', 'end 7']
indices = [lines.index(item) for item in expected]
assert indices == sorted(indices)
assert [line for line in lines if line.startswith("DEMO route")] == [
    "DEMO route left 67 m", "DEMO route none 0 m"]
VERIFY_LOAD
    python3 -B tests/bench_copy_flow.py "$tmp/local"
    GPX_FAULT=1 "$tmp/local" trip-overflow > "$tmp/fault" 2>&1 || { cat "$tmp/fault"; exit 1; }
    python3 -B tools/export_gnss_log_v1.py "$tmp/$profile"/logs/*.bin > "$tmp/points"
    python3 -B - "$tmp/fault" "$tmp/points" <<'VERIFY_RECOVERY'
import csv
import sys
from pathlib import Path
lines = Path(sys.argv[1]).read_text().splitlines()
events = [line for line in lines if line.startswith(('{', 'GPX ', 'DEMO route'))]
queued, loaded, busy = '{"gpx":"queued"}', '{"gpx":"loaded"}', '{"error":"gpx_busy"}'
assert events == [
    queued, loaded, 'DEMO route left 67 m', queued, busy,
    'GPX injected EIO', 'GPX reader closed', busy, '{"error":"gpx_io"}',
    '{"gnss_trip":"waiting_for_new_fix"}', 'DEMO route left 62 m',
    '{"gnss_trip":"draining"}', '{"gnss_trip":"saved","file":"gnss_13000.bin","dropped":0}',
    queued, loaded, 'DEMO route none 0 m', 'DEMO route left 62 m',
], events
# Same pixels until the next position, even across the failed import.
for tick in range(8, 13):
    assert lines[lines.index(f'end {tick}') - 1] == 'DEMO RGB565 arrow 04617b2f'
assert lines.index('DEMO route none 0 m') < lines.index('end 25') < lines.index('DEMO RGB565 arrow 67cb9e77')
points = list(csv.DictReader(Path(sys.argv[2]).read_text().splitlines()))
assert [int(p['uptime_ms']) for p in points] == [14000, 15000, 16000]
assert all(p['fix_quality'] == '1' and float(p['latitude_deg']) == 45.00045 and
           float(p['longitude_deg']) == 10 for p in points)
VERIFY_RECOVERY
    echo 'PASS: GPX missing, mid-read EIO, close, retained route, V1 points and same-boot retry'
    mv "$tmp/$profile/logs" "$tmp/gpx-fault-logs"
    GPX_FAULT=1 GPX_RESOURCES=1 "$tmp/local" trip-overflow > "$tmp/resources" 2>&1
    python3 -B tools/export_gnss_log_v1.py "$tmp/$profile/logs/gnss_14000.bin" > "$tmp/resource-points"
    python3 -B - "$tmp/resources" "$tmp/resource-points" <<'VERIFY_RESOURCES'
import csv
import sys
from pathlib import Path
lines = Path(sys.argv[1]).read_text().splitlines()
queued, loaded, io = '{"gpx":"queued"}', '{"gpx":"loaded"}', '{"error":"gpx_io"}'
limit = "GPX read not started: open file limit"
events = [line for line in lines if line.startswith(('{', 'GPX ', 'DEMO route'))]
assert events == [
    queued, loaded, 'DEMO route left 67 m',
    queued, 'GPX read not started: insufficient memory', io,
    queued, limit, io, queued, limit, io, 'DEMO route left 62 m',
    '{"gnss_trip":"waiting_for_new_fix"}', '{"error":"gpx_busy"}',
    '{"gnss_trip":"draining"}', '{"gnss_trip":"saved","file":"gnss_14000.bin","dropped":0}',
    queued, loaded, 'DEMO route none 0 m', 'DEMO route left 62 m',
], events
points = list(csv.DictReader(Path(sys.argv[2]).read_text().splitlines()))
assert [(p["uptime_ms"], p["fix_quality"]) for p in points] == [("15000", "1"), ("16000", "1")]
VERIFY_RESOURCES
    mv "$tmp/$profile/logs" "$tmp/resource-logs"
    echo 'PASS: GPX open resource failures preserve active guidance, recording and explicit retry'
    GPX_MOVING=reference "$tmp/local" trip-overflow > "$tmp/reference" 2>&1
    GPX_MOVING=load "$tmp/local" trip-overflow > "$tmp/moving" 2>&1
    python3 -B tools/export_gnss_log_v1.py "$tmp/$profile"/logs/*.bin > "$tmp/moving-points"
    python3 -B - "$tmp/reference" "$tmp/moving" "$tmp/moving-points" <<'VERIFY_MOVING'
import csv
import sys
from pathlib import Path

def frames(path):
    ticks, pending = [], []
    for line in Path(path).read_text().splitlines():
        if line.startswith("end "):
            assert line == f"end {len(ticks)}"
            ticks.append(pending)
            pending = []
        elif line.startswith(("DEMO ", "GPX ", "{")):
            pending.append(line)
    assert len(ticks) == 28
    return ticks

reference, moving = map(frames, sys.argv[1:3])
def display(tick):
    return [line for line in tick if line.startswith("DEMO ")]

# Compare every frame checksum and cue transition until the successful publication.
assert list(map(display, moving[:19])) == list(map(display, reference[:19]))
assert '{"gpx":"queued"}' in moving[5]
for tick, cue in [(5, "right 23"), (7, "left 90"), (8, "left 67"), (9, "none 0"), (10, "left 45")]:
    assert f"DEMO route {cue} m" in moving[tick]
assert display(moving[9]) == display(moving[3])
assert moving[12][:3] == ["GPX injected EIO", "GPX reader closed", '{"error":"gpx_io"}']
assert '{"gpx":"queued"}' in moving[13]
assert [i for i, tick in enumerate(moving) if '{"gpx":"loaded"}' in tick] == [19]
assert display(moving[19]) == ["DEMO RGB565 arrow 751f3d6f"]
assert "DEMO route left 67 m" in moving[20]
assert '{"gnss_trip":"saved","file":"gnss_21000.bin","dropped":0}' in moving[26]
points = csv.DictReader(Path(sys.argv[3]).read_text().splitlines())
assert [int(p["uptime_ms"]) for p in points] == [22000, 23000, 24000]
VERIFY_MOVING
    echo 'PASS: live turn and GPS loss during paused GPX read, EIO, fresh retry and V1 recording'
    mv "$tmp/$profile/logs" "$tmp/moving-logs"
    cmp tests/demo_track.gpx "$tmp/$profile/DEMO.GPX"
    printf '<gpx>' > "$tmp/$profile/DEMO.GPX"
    "$tmp/local" trip-overflow > "$tmp/bad" 2>&1
    grep -Fxq '{"error":"gpx_invalid"}' "$tmp/bad"
    LOAD_BUSY=1 "$tmp/local" trip-overflow > "$tmp/busy" 2>&1
    grep -Fxq '{"error":"gpx_busy"}' "$tmp/busy"
    grep -Fq '"gnss_trip":"saved"' "$tmp/busy"
    if grep -Fq '"gpx":"loaded"' "$tmp/bad" "$tmp/busy" || grep -Fq '"gpx":"queued"' "$tmp/busy"; then exit 1; fi
    # Consult the previous app_main run's actual final file. Even identical
    # bytes under a pending name must not appear as a second trip.
    python3 -B - "$tmp/local" "$tmp/$profile/logs" <<'VERIFY_LIST'
import json, os, subprocess, sys
from pathlib import Path
app, logs = sys.argv[1], Path(sys.argv[2])
data = (logs / "gnss_0.bin").read_bytes()
(logs / "gnss_1.part").write_bytes(data)
(logs / "gnss_2.bin").write_bytes(data[:-1] + bytes([data[-1] ^ 1]))
# A truncated long trip must not consume the worker until the next START.
sys.path.insert(0, "tools")
from export_gnss_log_v1 import GNSS_RECORD, HEADER
import zlib
truncated = list(HEADER.unpack_from(data))
payload = data[HEADER.size:] * 100
truncated[3] = len(payload) // GNSS_RECORD.size
truncated[-1] = zlib.crc32(payload)
(logs / "gnss_3.bin").write_bytes(HEADER.pack(*truncated) + payload[:-1])
(logs / "other.bin").write_bytes(data)
before = {p: p.read_bytes() for p in logs.iterdir()}
def consult(mode="1"):
    out = subprocess.check_output([app, "trip-overflow"], env=dict(os.environ, TRIP_LIST=mode),
                                  text=True, stderr=subprocess.PIPE)
    return [json.loads(line) for line in out.splitlines() if line.startswith("{")]

rows = consult()
assert rows == [
    {"trip_list":"queued"}, {"error":"gnss_trip_busy"}, {"error":"gpx_busy"},
    {"trip_v1":"gnss_0.bin","records":5}, {"trip_list":"done","rejected":2},
    {"gnss_trip":"waiting_for_new_fix"}, {"error":"gnss_trip_busy"},
    {"gnss_trip":"draining"}, {"gnss_trip":"saved","file":"gnss_15000.bin","dropped":0}
], rows
assert all(p.read_bytes() == raw for p, raw in before.items())
assert set(logs.iterdir()) == set(before) | {logs / "gnss_15000.bin"}
# Only the three fresh fixes between the accepted START and STOP belong here.
saved = (logs / "gnss_15000.bin").read_bytes()
assert [r[0] for r in GNSS_RECORD.iter_unpack(saved[HEADER.size:])] == [16000, 17000, 18000]
# Include explicit no-fix records across the worker's 16-record boundary.
header = list(HEADER.unpack_from(data))
point = list(GNSS_RECORD.unpack_from(data, HEADER.size))
assert point[6]
body = b"".join(GNSS_RECORD.pack(i * 1000, *([0]*9 if i in (4,16) else point[1:]))
                for i in range(18))
header[3:] = [18, 0, 17000, zlib.crc32(body)]
(logs / "gnss_4.bin").write_bytes(HEADER.pack(*header) + body)
before = {p: p.read_bytes() for p in logs.iterdir()}
rows = consult("detail")
details = [r for r in rows if "trip_v1" in r]
assert sorted(r["trip_v1"] for r in details) == ["gnss_0.bin", "gnss_15000.bin", "gnss_4.bin"], rows
for r in details:
    raw = before[logs / r["trip_v1"]]
    quality = [entry[6] for entry in GNSS_RECORD.iter_unpack(raw[HEADER.size:])]
    assert (r["records"], r["fixes"], r["no_fix_markers"]) == (
        len(quality), sum(map(bool, quality)), quality.count(0)), rows
assert {"trip_list":"done","rejected":2} in rows, rows
assert rows[-1] == {"gnss_trip":"saved","file":"gnss_15000_1.bin","dropped":0}, rows
assert all(p.read_bytes() == raw for p, raw in before.items())
from report_gnss_coverage_v1 import coverage
from validate_log_v1 import InvalidLog
for name, stamps in [("5", [0xffffff00, 744, 1745]), ("6", [1]), ("7", [2, 1, 3])]:
    body = b"".join(GNSS_RECORD.pack(t, *point[1:]) for t in stamps)
    header[3:] = [len(stamps), stamps[0], stamps[-1], zlib.crc32(body)]
    (logs / f"gnss_{name}.bin").write_bytes(HEADER.pack(*header) + body)
before = {p: p.read_bytes() for p in logs.iterdir()}
rows = consult("time")
assert rows[:4] == [{"error":"invalid_gap_ms"}]*2 + [
    {"trip_list":"queued"}, {"error":"gnss_trip_busy"}], rows
assert rows[-1] == {"trip_list":"done","rejected":2}, rows
timed = {r["trip_v1"]: r for r in rows if "trip_v1" in r}
assert len(timed) == 7 and timed["gnss_5.bin"]["observed_ms"] == 1000, rows
for name, r in timed.items():
    try:
        with (logs / name).open("rb") as stream:
            report = coverage(stream, 1000)
    except InvalidLog:
        assert name == "gnss_7.bin" and r["coverage"] == "invalid" and r["observed_ms"] is None
        continue
    assert r["gap_threshold_ms"] == 1000 and r["segments"] == report["segments"]
    assert r["long_intervals"] == report["adjacent_record_intervals_above_threshold"]
    assert r["observed_ms"] == (report["same_segment_point_intervals_ms"] or None)
    if r["observed_ms"] is None:
        assert r["coverage"] == "insufficient"
assert before == {p: p.read_bytes() for p in logs.iterdir()}
assert all("observed_distance_m" not in r for r in timed.values())
# Two measured legs, no bridge across the explicit break or the 1001 ms silence.
samples = [(0,0), (1000,10000), (1100,None), (1200,10000000), (2200,10020000), (3201,20000000)]
body = b"".join(GNSS_RECORD.pack(t, 0, lon or 0, 0, 0, 0, int(lon is not None), 0, 0, 0)
                for t, lon in samples)
header[3:] = [len(samples), 0, 3201, zlib.crc32(body)]
(logs / "gnss_8.bin").write_bytes(HEADER.pack(*header) + body)
rows = consult("distance")
dist = {r["trip_v1"]: r for r in rows if "trip_v1" in r}
assert set(dist) == set(timed) | {"gnss_8.bin"}, rows
assert dist["gnss_8.bin"]["observed_distance_m"] == 333.585
assert dist["gnss_5.bin"]["observed_distance_m"] == 0
scan = subprocess.run([sys.executable, "-B", "tools/audit_log_directory_v1.py", logs,
                       "--trips", "--gap-ms", "1000", "--distance"], capture_output=True)
assert scan.returncode == 1, scan  # mixed archive includes pending and invalid entries
history = {entry["file"]: entry for entry in json.loads(scan.stdout)["logs"]}
assert history["gnss_1.part"]["status"] == "pending"
assert "observed_distance_m" not in history["gnss_1.part"]
for name, r in dist.items():
    if name == "gnss_7.bin":
        assert r["coverage"] == "invalid" and r["observed_distance_m"] is None
        continue
    report = history[name]
    for key in ("coverage", "observed_distance_m", "segments"):
        assert r[key] == report[key], (r, report)
# Replay the same START schedule with a long file and a short final block.
body = b"".join(GNSS_RECORD.pack(i * 1000, *point[1:]) for i in range(513))
header[3:] = [513, 0, 512000, zlib.crc32(body)]
for corrupt in (False, True):
    logs.rename(logs.with_name("archive-" + str(corrupt)))
    logs.mkdir()
    raw = HEADER.pack(*header) + body
    if corrupt:
        raw = raw[:-1] + bytes([raw[-1] ^ 1])
    source = logs / "gnss_0.bin"
    source.write_bytes(raw)
    rows = consult()
    expected = [] if corrupt else [{"trip_v1":"gnss_0.bin","records":513}]
    assert rows[3:] == expected + [
        {"trip_list":"done","rejected":int(corrupt)},
        {"gnss_trip":"waiting_for_new_fix"}, {"error":"gnss_trip_busy"},
        {"gnss_trip":"draining"}, {"gnss_trip":"saved","file":"gnss_15000.bin","dropped":0}
    ], rows
    assert source.read_bytes() == raw
    assert (logs / "gnss_15000.bin").read_bytes() == saved
# Two real writer outputs. The first open fails once, regardless of directory order.
source.rename(logs.with_name("corrupt-copy"))
source.write_bytes(data)
files = {"gnss_0.bin": data, "gnss_15000.bin": saved}
for fault in ("denied", "disk"):
    rows = consult(fault)
    error = rows.index({"error": "trip_list_io"})
    assert rows[0] == rows[error + 1] == {"trip_list": "queued"}, rows
    assert rows[-1] == {"trip_list": "done", "rejected": 0}, rows
    retry = rows[error + 2:-1]
    assert len(retry) == 2 and {r["trip_v1"] for r in retry} == set(files), rows
    assert rows[1:error] == (retry[1:] if fault == "denied" else []), rows
    assert {p.name: p.read_bytes() for p in logs.iterdir()} == files
VERIFY_LIST
    python3 -B tools/validate_log_v1.py "$tmp/$profile/logs/gnss_15000.bin"
    echo 'PASS: USB V1 trip list, no pending or corrupt rows, exclusive read and subsequent recording'
    mv "$tmp/$profile/logs" "$tmp/load-logs"
    echo 'PASS: USB GPX worker, fresh GNSS to RGB565, invalid file and recording exclusion'
  fi
  "${compile[@]}" -o "$tmp/console_app"
  if [[ "$profile" == gnss-sd-n16-nav ]]; then
    "${compile[@]}" ${preview:+-DTRIP_PREVIEW} -std=c++17 -DTEST_LOCAL_GPX -DCONFIG_MOTOLINK_N16R8_GPX_BENCH=1 -o "$tmp/integrated"
    # One moving trip, including a short press between START and STOP.
    cp tests/demo_left.gpx "$tmp/$profile/DEMO.GPX"
    for mode in continuous gap reverse; do
      if [[ "$mode" != continuous && -n "$preview" ]]; then continue; fi
      TRIP_CASE="$mode" TRIP_DEMO=1 RECONNECT_GATT=1 VERTEX_FIX=1 "$tmp/integrated" trip-overflow > "$tmp/demo.out" 2> "$tmp/demo.events"
      mv "$tmp/$profile/logs" "$tmp/demo-$mode"
      python3 -B - "$tmp" "$preview" "$trip_gpx" "$mode" <<'DEMO'
import json, subprocess, sys
import xml.etree.ElementTree as ET
from pathlib import Path
sys.path.insert(0, "tools")
from validate_log_v1 import validate
root = Path(sys.argv[1])
rows = [json.loads(line) for line in (root / "demo.out").read_text().splitlines()]
assert [r.get("gpx") or r.get("gnss_trip") for r in rows if "gpx" in r or "gnss_trip" in r] == [
    "queued", "loaded", "waiting_for_new_fix", "draining", "saved"]
saved, = [r for r in rows if r.get("gnss_trip") == "saved"]
assert saved == {"gnss_trip":"saved", "file":"gnss_10000.bin", "dropped":0}
if sys.argv[4] == "reverse":
    events = (root / "demo.events").read_text().splitlines()
    frames = [line for line in events if line.startswith("DEMO RGB565")]
    assert frames[-2:] == ["DEMO RGB565 minimap a5ea5e4f", "DEMO RGB565 arrow d03f30f9"]
    assert [line for line in events if line.startswith("DEMO route left")] == [
        f"DEMO route left {m} m" for m in (54, 52, 49, 45)]
    print("PASS: two fixes beyond turn, no repeated cue on reverse approach, REC saved")
    sys.exit(0)
gap = sys.argv[4] == "gap"
source = root / ("demo-" + sys.argv[4]) / saved["file"]
with source.open("rb") as stream:
    info = validate(stream)
assert (info["start_ms"], info["end_ms"], info["records"]) == (10000, 26000, 7)
report = json.loads(subprocess.check_output([
    sys.executable, "-B", "tools/report_gnss_coverage_v1.py", source, "--gap-ms", "5000", "--distance"]))
# The four-second separation alone cannot split the track at this threshold.
assert report["explicit_no_fix_records"] == int(gap)
assert report["segments"] == (2 if gap else 1)
assert report["valid_points"] == (6 if gap else 7)
assert report["same_segment_point_intervals_ms"] == (8000 if gap else 12000)
assert report["observed_distance_m"] == (49.312 if gap else 130.52)
events = (root / "demo.events").read_text().splitlines()
frames = [line for line in events if line.startswith("DEMO RGB565")]
# Completed REC frames before the press and after the map fade.
assert frames[2] == "DEMO RGB565 arrow 4c4d4549"
assert frames[4] == "DEMO RGB565 minimap d48b24f5"
assert events.index(frames[2]) < events.index("Service button: short press") < events.index(frames[4])
assert [line for line in events if line.startswith("DEMO route left")] == [
    f"DEMO route left {m} m" for m in (54, 52, 49, 45, 23)]
# The real raster at 20 m remaining and at arrival, both with REC.
waiting = ["DEMO RGB565 arrow ae7ea23f"] if gap else []  # ATTESA GPS + REC
assert frames[5:] == waiting + ["DEMO RGB565 arrow 3e913faf", "DEMO RGB565 arrow 9f1dee4f"]
track = root / (sys.argv[4] + ".gpx")
export = [sys.executable, "-B", "tools/export_gnss_gpx_v1.py", source, "--gap-ms", "5000", "--output"]
subprocess.run([*export, track], check=True)
segments = [[(p.get("lat"), p.get("lon")) for p in segment.findall("{*}trkpt")]
            for segment in ET.parse(track).findall(".//{*}trkseg")]
points = [
    ("45.000" + suffix, "10.0000000") for suffix in ("5333", "5667", "6000", "8000")
] + [("45.0010000", lon) for lon in ("10.0000000", "9.9992500", "9.9990000")]
assert segments == ([points[:4], points[5:]] if gap else [points])
if sys.argv[3]:
    target = Path(sys.argv[3])
    if target.suffix.lower() != ".gpx" or target.exists() or target.is_symlink() or Path.cwd().parents[1] in target.resolve().parents:
        sys.exit("choose a new GPX outside the repository")
if sys.argv[2]:
    from preview_gnss import trip_sheet
    trip_sheet(root / "trip.raw", frames, report, Path(sys.argv[2]))
if sys.argv[3]:
    subprocess.run([*export, sys.argv[3]], check=True)
print("PASS: REC through arrival before STOP, V1 and GPX agree:", sys.argv[4])
DEMO
    done
    if [[ -n "$preview" ]]; then exit 0; fi
    # STOP, select a later turn, then START again in the same boot.
    sed 's/45[.]0010/45.0012/g' tests/demo_left.gpx > "$tmp/$profile/DEMO1.GPX"
    TRIP_CASE=reload RECONNECT_GATT=1 VERTEX_FIX=1 "$tmp/integrated" trip-overflow > "$tmp/reload.out" 2> "$tmp/reload.events"
    mv "$tmp/$profile/logs" "$tmp/reload-logs"
    mv "$tmp/$profile/DEMO1.GPX" "$tmp/reload.gpx"
    python3 -B - "$tmp" <<'RELOAD'
import json, sys
from pathlib import Path
sys.path.insert(0, "tools")
from export_gnss_log_v1 import GNSS_RECORD, HEADER
from validate_log_v1 import validate
root = Path(sys.argv[1])
rows = [json.loads(line) for line in (root / "reload.out").read_text().splitlines()]
assert [r.get("gpx") or r.get("gnss_trip") for r in rows if "gpx" in r or "gnss_trip" in r] == [
    "queued", "loaded", "waiting_for_new_fix", "draining", "saved"] * 2
routes = [line for line in (root / "reload.events").read_text().splitlines() if line.startswith("DEMO route")]
assert routes == ["DEMO route " + cue for cue in ("left 54 m", "left 38 m", "none 0 m", "left 60 m", "none 0 m")], routes
for start, ticks in [(10000, [11000, 13000]), (23000, [24000])]:
    path = root / "reload-logs" / f"gnss_{start}.bin"
    with path.open("rb") as stream:
        assert validate(stream)["records"] == len(ticks)
    assert [r[0] for r in GNSS_RECORD.iter_unpack(path.read_bytes()[HEADER.size:])] == ticks
RELOAD
    # Query before and after the failed mount. Never inspect a retiring task.
    echo '<gpx>' > "$tmp/$profile/bad.gpx"
    COLD_SD=missing RECONNECT_GATT=1 VERTEX_FIX=1 "$tmp/integrated" trip-overflow \
        > "$tmp/no-card.out" 2> "$tmp/no-card.events"
    test "$(grep -Fxc '{"task":"gnss_sd","min_free_stack_bytes":null}' "$tmp/no-card.out")" = 3
    cp tests/demo_track.gpx "$tmp/$profile/DEMO.GPX"
    echo '<gpx>' > "$tmp/$profile/bad.gpx"
    RECONNECT_GATT=1 VERTEX_FIX=1 "$tmp/integrated" trip-overflow > "$tmp/import.out" 2> "$tmp/import.events" || { cat "$tmp/import.events"; exit 1; }
    mv "$tmp/$profile/logs" "$tmp/import-logs"
    python3 -B tools/validate_log_v1.py "$tmp/import-logs/gnss_10000.bin"
    python3 -B - "$tmp" "$preview" <<'CHECK'
import json, struct, sys
from pathlib import Path

root = Path(sys.argv[1])
usb = [json.loads(line) for line in (root / "import.out").read_text().splitlines()]
memory = [row for row in usb if "task" in row]
assert memory == [row for main, heap, worker in [(1203,98765,875), (0,76543,321), (0,76543,321)]
                  for row in ({"task":"main", "min_free_stack_bytes":main,
                               "min_free_internal_heap_bytes":heap},
                              {"task":"gnss_sd", "min_free_stack_bytes":worker})]
sys.path.insert(0, "tools")
from bench_memory import compare_memory

groups = []
for phase, i in zip(("before", "during", "after"), [i for i, row in enumerate(usb) if "elf_sha256" in row]):
    groups.extend([dict(session="a"*32, phase=phase)] + usb[i-1:i+4])

def compare(rows):
    return compare_memory("\n".join(map(json.dumps, rows)).encode(), groups[2]["elf_sha256"])

sys.path.insert(0, "tests/console_app_host")
from worker_memory import check_cycle
report = compare(groups)
check_cycle("n16r8-gpx", groups, report)
assert report["boot_verified"] and report["drop_bytes"]["min_free_sd_stack_bytes"] == 554
for index, field, value in [(7, "boot_id", "b"*32), (10, "min_free_stack_bytes", None),
                            (16, "min_free_stack_bytes", 322)]:
    bad = list(groups)
    bad[index] = dict(bad[index], **{field: value})
    try:
        compare(bad)
    except ValueError:
        continue
    raise AssertionError(field)
queued, first, second, loaded, start, busy, stop, saved, retry, failed = [
    row for row in usb if not {"task", "boot_id", "elf_sha256"}.intersection(row)]
assert retry == queued and failed == {"error": "gpx_invalid"}
assert queued == {"gpx": "queued"} and loaded == {"gpx": "loaded"}
assert first["fix"] and second["fix"] and first["lat"] < second["lat"]
assert start == {"gnss_trip": "waiting_for_new_fix"} and busy == {"error": "gpx_busy"}
assert stop == {"gnss_trip": "draining"}
assert saved == {"gnss_trip": "saved", "file": "gnss_10000.bin", "dropped": 0}
data = (root / "import-logs" / saved["file"]).read_bytes()
assert [struct.unpack_from("<I", data, i)[0] for i in range(24, len(data), 22)] == [11000, 13000, 15000]
events = (root / "import.events").read_text().splitlines()
assert [e for e in events if e.startswith("GATT ")] == [
    f"GATT accepted {i * 1000}" for i in range(1, 28) if i not in (3, 4)]
assert [e for e in events if e.startswith("DEMO route")] == [
    "DEMO route left 54 m", "DEMO route left 38 m", "DEMO route none 0 m"]
frames = [e for e in events if e.startswith("DEMO RGB565")]
# Same guidance with pending start, recording and then a cleared strip.
assert [f.split()[-1] for f in frames[1:5]] == ["a0757921", "ab9d9f41", "ab9d9f41", "99bdf373"]
assert " minimap " in frames[1] and " arrow " in frames[-1]
assert events.index("DEMO route left 38 m") > events.index("GATT accepted 21000")
CHECK
    cp tests/demo_track.gpx "$tmp/$profile/DEMO.GPX"
    echo '<gpx>' > "$tmp/$profile/bad.gpx"
    # A short press and the same explicit USB selection arrive on tick 9.
    SAME_VIEW=1 RECONNECT_GATT=1 VERTEX_FIX=1 "$tmp/integrated" trip-overflow > "$tmp/same.out" 2> "$tmp/same.events"
    grep -Fxq '{"nav_view":"minimap"}' "$tmp/same.out"
    diff -u <(grep '^DEMO ' "$tmp/import.events") <(grep '^DEMO ' "$tmp/same.events")
    cmp "$tmp/import-logs/gnss_10000.bin" "$tmp/$profile/logs/gnss_10000.bin"
    mv "$tmp/$profile/logs" "$tmp/same-view-logs"
    cp tests/demo_track.gpx "$tmp/$profile/DEMO.GPX"
    echo '<gpx>' > "$tmp/$profile/bad.gpx"
    VIEW_DURING_STOP=1 RECONNECT_GATT=1 VERTEX_FIX=1 "$tmp/integrated" trip-overflow > "$tmp/view.out" 2> "$tmp/view.events"
    cmp "$tmp/import.out" "$tmp/view.out"
    cmp "$tmp/import-logs/gnss_10000.bin" "$tmp/$profile/logs/gnss_10000.bin"
    mv "$tmp/$profile/logs" "$tmp/view-logs"
    # Same trip, but double-click selects the westbound route at STOP.
    python3 -B - "$tmp/view.events" <<'VIEW'
import sys
from pathlib import Path
events = Path(sys.argv[1]).read_text().splitlines()
buttons = [e for e in events if e.startswith("Service button:")]
assert buttons == ["Service button: " + event for event in
                   ("short press", "double click", "short press", "very long press - no action")]
switch = events.index(buttons[1])
assert "DEMO route left 54 m" in events[:switch]
assert [e for e in events[switch:] if e.startswith("DEMO route")] == [
    "DEMO route none 0 m", "DEMO route left 112 m", "DEMO route none 0 m"]
fresh = events.index("DEMO route left 112 m")
assert switch < events.index("GATT accepted 17000") < fresh
frames = [e.split() for e in events[fresh:] if e.startswith("DEMO RGB565")]
assert frames[0][2] == "minimap" and frames[-1][2] == "arrow"
assert frames[0][3] != frames[-1][3]
VIEW
    "${compile[@]}" -std=c++17 -DTEST_LOCAL_GPX -DCONFIG_MOTOLINK_N16R8_GPX_BENCH=1 \
      -DCONFIG_MOTOLINK_N16R8_LCD_BENCH=1 -DCONFIG_MOTOLINK_LCD_POLL_BUDGET=2 -Itests/lcd_host tests/lcd_host/injected.cpp -o "$tmp/panel"
    check_lcd_stack() {
      local log=$1 first=1350 later=0
      if [[ $log == "$tmp/absent.out" || $log == "$tmp/conflict.out" || $log == "$tmp/unknown.out" || $log == "$tmp/bridge.out" || $log == "$tmp/task.out" ]]; then first=null; later=null; fi
      cmp "$tmp/import.out" <(grep -Ev 'bench_lcd|poll_gaps|lcd_state' "$log")
      printf '{"task":"bench_lcd","min_free_stack_bytes":%s}\n' "$first" "$later" "$later" |
        cmp - <(grep bench_lcd "$log")
    }
    for startup in absent:panel_unavailable conflict:imu_host_reserved unknown:host_unsupported \
                   bridge:bridge_attach_failed task:task_create_failed reject:task_started; do
      mode=${startup%%:*}
      cp tests/demo_track.gpx "$tmp/$profile/DEMO.GPX"
      echo '<gpx>' > "$tmp/$profile/bad.gpx"
      flags=()
      if [[ $mode == reject ]]; then flags=(LCD_REJECT=1); fi
      if [[ $mode == bridge ]]; then flags=(LCD_BAD_IO=1); fi
      if [[ $mode == task ]]; then flags=(ONE_WORKER=1); fi
      if [[ $mode == conflict ]]; then flags=(LCD_CONFLICT=1); fi
      if [[ $mode == unknown ]]; then flags=(LCD_UNKNOWN=1); fi
      env "${flags[@]}" RECONNECT_GATT=1 VERTEX_FIX=1 "$tmp/panel" trip-overflow \
        > "$tmp/$mode.out" 2> "$tmp/$mode.events"
      check_lcd_stack "$tmp/$mode.out"
      test "$(grep '^LCD startup ' "$tmp/$mode.events")" = "LCD startup ${startup#*:}"
      expected_state=unavailable
      if [[ $mode == reject ]]; then expected_state=rejected; fi
      grep -Fq "\"lcd_state\":\"$expected_state\"" "$tmp/$mode.out"
      cmp "$tmp/import-logs/gnss_10000.bin" "$tmp/$profile/logs/gnss_10000.bin"
      cmp <(grep -E '^(GATT|DEMO route)' "$tmp/import.events") <(grep -E '^(GATT|DEMO route)' "$tmp/$mode.events")
      mv "$tmp/$profile/logs" "$tmp/panel-$mode-logs"
    done
    test "$(grep -c '^LCD rejected first band' "$tmp/reject.events")" = 1
    cmp "$tmp/import.events" <(grep -v '^LCD startup ' "$tmp/absent.events")
    "${compile[@]}" -std=c++17 -DTEST_LOCAL_GPX -DCONFIG_MOTOLINK_N16R8_GPX_BENCH=1 \
      -DCONFIG_MOTOLINK_N16R8_LCD_BENCH=1 -DCONFIG_MOTOLINK_LCD_POLL_BUDGET=2 -DTEST_PANEL_FRAME -Itests/lcd_host tests/lcd_host/injected.cpp -o "$tmp/frame"
    cp tests/demo_track.gpx "$tmp/$profile/DEMO.GPX"
    echo '<gpx>' > "$tmp/$profile/bad.gpx"
    SOAK=1 RECONNECT_GATT=1 VERTEX_FIX=1 "$tmp/frame" trip-overflow > "$tmp/frame.out" 2> "$tmp/frame.events" || { tail "$tmp/frame.events"; exit 1; }
    check_lcd_stack "$tmp/frame.out"
    grep -Fxq 'LCD startup task_started' "$tmp/frame.events"
    python3 -B - "$tmp/frame.out" "$tmp/absent.out" <<'LCD'
import json, sys
from pathlib import Path
sys.path.insert(0, "tools")
from bench_memory import compare_memory

def compare(path):
    rows = [json.loads(line) for line in Path(path).read_text().splitlines()]
    groups = []
    for phase, i in zip(("before", "during", "after"),
                        [j for j, row in enumerate(rows) if "elf_sha256" in row]):
        groups.extend([dict(session="a"*32, phase=phase)] + rows[i-1:i+5])
    sys.path.insert(0, "tests/console_app_host")
    from worker_memory import check_cycle
    report = compare_memory("\n".join(map(json.dumps, groups)).encode(), groups[2]["elf_sha256"])
    check_cycle("n16r8-lcd", groups, report)
    return report

result = compare(sys.argv[1])
assert result["boot_verified"] and result["drop_bytes"]["min_free_lcd_stack_bytes"] == 1350
try:
    compare(sys.argv[2])
except ValueError as exc:
    assert "bench_lcd unavailable" in str(exc)
else:
    raise AssertionError("missing LCD task treated as measured")
LCD
    cmp "$tmp/import-logs/gnss_10000.bin" "$tmp/$profile/logs/gnss_10000.bin"
    mv "$tmp/$profile/logs" "$tmp/frame-logs"
    # Compare the actual driver words against the no-panel renderer. Reset
    # during the last band of frame two must suppress that confirmation.
    expected=$(awk '/^DEMO RGB565 arrow/ {hash=$4} END {print hash}' "$tmp/import.events")
    test -n "$expected"
    grep -E '^(LCD callback|DEMO RGB565)' "$tmp/frame.events" | tail -n 3 > "$tmp/completions"
    printf 'LCD callback 2 %s\nLCD callback 3 %s\nDEMO RGB565 arrow %s\n' \
      "$expected" "$expected" "$expected" | cmp - "$tmp/completions"
    echo 'PASS: retained RGB565 bands, last-band reset and complete redraw'
    cp tests/demo_track.gpx "$tmp/$profile/DEMO.GPX"
    echo '<gpx>' > "$tmp/$profile/bad.gpx"
    LCD_IDLE=1 SOAK=1 RECONNECT_GATT=1 VERTEX_FIX=1 "$tmp/frame" trip-overflow \
      > "$tmp/idle.out" 2> "$tmp/idle.events" || { tail "$tmp/idle.events"; exit 1; }
    mv "$tmp/$profile/logs" "$tmp/idle-logs"
    cmp "$tmp/frame-logs/gnss_10000.bin" "$tmp/idle-logs/gnss_10000.bin"
    cmp <(grep '^GATT ' "$tmp/frame.events") <(grep '^GATT ' "$tmp/idle.events")
    python3 -B - "$tmp/idle.events" "$expected" <<'IDLE'
from pathlib import Path
import sys

events = Path(sys.argv[1]).read_text().splitlines()
bands = [tuple(map(int, line.split()[1:])) for line in events if line.startswith("band ")]
waiting = [(t, y) for t, y in bands if 25 <= t < 65]
guided = [(t, y) for t, y in bands if 65 <= t < 120]
digests = [line.split()[-1] for line in events if line.startswith("LCD callback ")]
print("LCD bands: GPS missing", len(waiting), "reacquired", len(guided), "digests", digests, flush=True)
# One complete transfer per change, including the first available band.
for start, group in ((26, waiting), (65, guided)):
    assert group == [(start + 2*i, 16*i) for i in range(15)], group
assert (120, 0) in bands  # Expired fix must invalidate the steady arrow immediately.
assert len(digests) == 2 and digests[0] != digests[1] == sys.argv[2]
assert [line.split()[-1] for line in events if line.startswith("DEMO RGB565 ")] == digests
IDLE
    # Stay in map mode after the first press. The approach changes the arc,
    # then repeated fixes hold the same projection until expiry.
    cp tests/demo_track.gpx "$tmp/$profile/DEMO.GPX"
    # Parse a different geometry successfully before rejecting the trailing tag.
    sed 's/10.0000/10.0002/g; s|</gpx>|</gpx><invalid/>|' tests/demo_track.gpx > "$tmp/$profile/bad.gpx"
    LCD_MAP_HOLD=1 SOAK=1 RECONNECT_GATT=1 VERTEX_FIX=1 "$tmp/frame" trip-overflow > "$tmp/map.out" 2> "$tmp/map.events"
    grep -Fxq '{"error":"gpx_invalid"}' "$tmp/map.out"
    mv "$tmp/$profile/logs" "$tmp/map-logs"
    cmp "$tmp/frame-logs/gnss_10000.bin" "$tmp/map-logs/gnss_10000.bin"
    cmp <(grep '^GATT ' "$tmp/frame.events") <(grep '^GATT ' "$tmp/map.events")
    python3 -B - "$tmp/map.events" <<'MAP'
from pathlib import Path
import sys
events = Path(sys.argv[1]).read_text().splitlines()
assert [s.split()[-1] for s in events if s.startswith("LCD callback ")] == ["99bdf373", "5e6da42f"]
assert [s for s in events if s.startswith("DEMO RGB565")] == [
    "DEMO RGB565 minimap 99bdf373", "DEMO RGB565 minimap 5e6da42f"]
bands = [tuple(map(int, s.split()[1:])) for s in events if s.startswith("band ")]
# STOP invalidates REC at 16, then confirmed closure clears the pending mark.
assert bands[8:10] == [(16, 0), (18, 0)]
assert len(bands) == 40 and not any(77 < t < 120 for t, y in bands)
assert (120, 0) in bands
MAP
    for lag in queued held; do
      flags=()
      if [[ $lag == held ]]; then flags=(LCD_HOLD=1); fi
      cp tests/demo_track.gpx "$tmp/$profile/DEMO.GPX"
      echo '<gpx>' > "$tmp/$profile/bad.gpx"
      env "${flags[@]}" LCD_LAG=1 SOAK=1 RECONNECT_GATT=1 VERTEX_FIX=1 "$tmp/frame" trip-overflow \
        > "$tmp/lag.out" 2> "$tmp/lag.events" || { tail "$tmp/lag.events"; exit 1; }
      cmp <(grep -v lcd_state "$tmp/frame.out") <(grep -v lcd_state "$tmp/lag.out")
      python3 -B - "$tmp/lag.out" "$lag" <<'TIMING'
import json, sys
with open(sys.argv[1]) as stream:
    rows = [json.loads(line) for line in stream]
a, b = [row for row in rows if "poll_gaps" in row]
_, waiting, resumed = [row for row in rows if "lcd_state" in row]
assert waiting["last_late_ticket"] == 0
if sys.argv[2] == "held":
    assert waiting["lcd_state"] == "prolonged" and waiting["unanswered_polls"] >= 2
    assert resumed["last_late_ticket"] > 0
else:
    assert waiting["lcd_state"] == "queued" and not waiting["unanswered_polls"]
    assert resumed["last_late_ticket"] == 0
assert b["poll_gaps"] - a["poll_gaps"] == 12
assert b["gap_total_us"] - a["gap_total_us"] == 12000000 and b["gap_max_us"] == 1000000
assert b["spi_reads"] - a["spi_reads"] == 12
assert b["spi_total_us"] - a["spi_total_us"] == 480 and b["spi_max_us"] == 40
TIMING
      cmp "$tmp/frame-logs/gnss_10000.bin" "$tmp/$profile/logs/gnss_10000.bin"
      mv "$tmp/$profile/logs" "$tmp/$lag-logs"
      cmp <(grep '^GATT ' "$tmp/frame.events") <(grep '^GATT ' "$tmp/lag.events")
      grep -Fxq 'LCD latest GPS missing frame' "$tmp/lag.events"
    done
    echo 'PASS: integrated GPX and isolated LCD fallback'
    BOOT_NVS_FAIL=1 "$tmp/console_app" trip-overflow > "$tmp/nvs.out" 2> "$tmp/nvs.events"
    grep -Fq 'NVS init failed:' "$tmp/nvs.events"
    grep -Fxq '{"gnss_trip":"saved","file":"gnss_0.bin","dropped":0}' "$tmp/nvs.out"
    mv "$tmp/$profile/logs" "$tmp/nvs-logs"
    # Same input and V1 bytes with single-system NMEA talkers.
    for talker in GA GL; do
      GNSS_TALKER="$talker" RECONNECT_GATT=1 "$tmp/console_app" trip-overflow > "$tmp/system.out" 2> "$tmp/system.events"
      grep -Fxq 'DEMO route right 56 m' "$tmp/system.events"
      grep -Fxq '{"gnss_trip":"saved","file":"gnss_0.bin","dropped":0}' "$tmp/system.out"
      cmp "$tmp/nvs-logs/gnss_0.bin" "$tmp/$profile/logs/gnss_0.bin"
      mv "$tmp/$profile/logs" "$tmp/$talker-logs"
    done
    # Only the 5 s GGA belongs to a different constellation.
    GNSS_TALKER=GA OTHER_GGA=1 RECONNECT_GATT=1 "$tmp/console_app" trip-overflow > "$tmp/mixed.out" 2> "$tmp/mixed.events"
    python3 -B tools/export_gnss_log_v1.py "$tmp/$profile/logs/gnss_0.bin" > "$tmp/mixed.csv"
    diff -u <(printf '1000,1\n3000,0\n7000,1\n') <(tail -n +2 "$tmp/mixed.csv" | cut -d, -f1,2)
    mv "$tmp/$profile/logs" "$tmp/mixed-system-logs"
    for stage in 'controller enable' 'Bluedroid init' 'Bluedroid enable'; do
      BOOT_BLE_FAIL="$stage" "$tmp/console_app" trip-overflow > "$tmp/ble.out" 2> "$tmp/ble.events"
      grep -Fq '"ble":"init_failed"' "$tmp/ble.out"
      grep -Fxq '{"gnss_trip":"saved","file":"gnss_0.bin","dropped":0}' "$tmp/ble.out"
      cmp "$tmp/nvs-logs/gnss_0.bin" "$tmp/$profile/logs/gnss_0.bin"
      mv "$tmp/$profile/logs" "$tmp/$stage-logs"
      grep -Fq "BLE $stage failed:" "$tmp/ble.events"
    done
    BOOT_IMU_FAIL=1 "$tmp/console_app" trip-overflow > "$tmp/imu-init.out" 2> "$tmp/imu-init.events" || { cat "$tmp/imu-init.events"; exit 1; }
    mv "$tmp/$profile/logs" "$tmp/imu-init-logs"
    if grep -q '^GATT ' "$tmp/imu-init.events"; then exit 1; fi
    FAST_FIX=1 "$tmp/console_app" trip-overflow > "$tmp/fast.out" 2> "$tmp/fast.events" || { cat "$tmp/fast.events"; exit 1; }
    mv "$tmp/$profile/logs" "$tmp/fast-logs"
    python3 -B tools/validate_log_v1.py "$tmp/fast-logs/gnss_0.bin"
    # Loop starts 90 ms after the last read, board polling takes another 10 ms.
    IMU_DUE=1 FAST_FIX=1 "$tmp/console_app" trip-overflow > "$tmp/due.out" 2> "$tmp/due.events" || { cat "$tmp/due.events"; exit 1; }
    grep -Fxq 'GATT accepted 6100' "$tmp/due.events"
    mv "$tmp/$profile/logs" "$tmp/due-logs"
    cmp "$tmp/fast-logs/gnss_0.bin" "$tmp/due-logs/gnss_0.bin"
    # The same 250 ms delay before acquisition must not age the next read.
    BEFORE_IMU=1 FAST_FIX=1 "$tmp/console_app" trip-overflow > "$tmp/pre.out" 2> "$tmp/pre.events"
    mv "$tmp/$profile/logs" "$tmp/pre-logs"
    cmp "$tmp/fast-logs/gnss_0.bin" "$tmp/pre-logs/gnss_0.bin"
    diff -u <(grep '^GATT ' "$tmp/fast.events" | sed 's/^GATT accepted 7000$/GATT accepted 7250/') <(grep '^GATT ' "$tmp/pre.events")
    IMU_PAUSE=1 FAST_FIX=1 "$tmp/console_app" trip-overflow > "$tmp/pause.out" 2> "$tmp/pause.events" || { cat "$tmp/pause.events"; exit 1; }
    mv "$tmp/$profile/logs" "$tmp/pause-logs"
    cmp "$tmp/fast-logs/gnss_0.bin" "$tmp/pause-logs/gnss_0.bin"
    diff -u <(grep '^GATT ' "$tmp/fast.events" | grep -vx 'GATT accepted 7000') <(grep '^GATT ' "$tmp/pause.events")
    for cold in slow missing finalize; do
      COLD_SD="$cold" MAX_GPX=1 "$tmp/console_app" trip-overflow \
        > "$tmp/$cold.cold" 2> "$tmp/$cold.events" || { tail "$tmp/$cold.events"; exit 1; }
      if [[ -d "$tmp/$profile/logs" ]]; then mv "$tmp/$profile/logs" "$tmp/$cold-logs"; fi
    done
    python3 -B tests/console_app_host/cold.py "$tmp"
    for probe in unavailable recovery; do
      flags=()
      if [[ $probe == unavailable ]]; then flags=(UART1_FAIL=1); fi
      env "${flags[@]}" GNSS_PROBE=1 MAX_GPX=1 "$tmp/console_app" trip-overflow \
        > "$tmp/$probe.rx" 2> "$tmp/$probe.events" || { tail "$tmp/$probe.events"; exit 1; }
      if [[ -d "$tmp/$profile/logs" ]]; then mv "$tmp/$profile/logs" "$tmp/$probe-rx-logs"; fi
    done
    VOID_PAIR=1 GNSS_PROBE=1 MAX_GPX=1 "$tmp/console_app" trip-overflow \
      > "$tmp/pair.rx" 2> "$tmp/pair.events" || { tail "$tmp/pair.events"; exit 1; }
    mv "$tmp/$profile/logs" "$tmp/pair-logs"
    # A void without UTC cannot distinguish the buffered GGA from the lost fix.
    NO_VOID_TIME=1 VOID_PAIR=1 GNSS_PROBE=1 MAX_GPX=1 "$tmp/console_app" trip-overflow \
      > "$tmp/untimed.rx" 2> "$tmp/untimed.events"
    mv "$tmp/$profile/logs" "$tmp/untimed-logs"
    cmp "$tmp/pair-logs/gnss_0.bin" "$tmp/untimed-logs/gnss_0.bin"
    cmp "$tmp/pair.rx" "$tmp/untimed.rx"
    python3 -B tests/console_app_host/gnss_rx.py "$tmp"
    # Even with matching GGA, manual and estimated positions must not advance
    # guidance or join the recorded legs. Compare to the existing void at tick 3.
    for mode in M E S N; do
      RMC_MODE="$mode" RECONNECT_GATT=1 "$tmp/console_app" trip-overflow > "$tmp/mode.out" 2> "$tmp/mode.events"
      cmp "$tmp/nvs-logs/gnss_0.bin" "$tmp/$profile/logs/gnss_0.bin"
      mv "$tmp/$profile/logs" "$tmp/mode-$mode"
      grep -E "^(DEMO |GATT )" "$tmp/mode.events" > "$tmp/mode-$mode.events"
    done
    # A GGA already queued before a delayed estimated RMC can complete
    # the next satellite observation only if it belongs to a later epoch.
    EARLY_GGA=1 RMC_MODE=E RECONNECT_GATT=1 "$tmp/console_app" trip-overflow > "$tmp/early.out" 2> "$tmp/early.events"
    cmp "$tmp/mode-E/gnss_0.bin" "$tmp/$profile/logs/gnss_0.bin"
    diff -u "$tmp/mode-E.events" <(grep -E "^(DEMO |GATT )" "$tmp/early.events")
    mv "$tmp/$profile/logs" "$tmp/early-logs"
    SAME_GGA_TIME=1 EARLY_GGA=1 RMC_MODE=E RECONNECT_GATT=1 "$tmp/console_app" trip-overflow > "$tmp/same.out" 2> "$tmp/same.events"
    python3 -B tools/export_gnss_log_v1.py "$tmp/$profile/logs/gnss_0.bin" > "$tmp/same.csv"
    diff -u <(printf '1000,1\n3000,0\n7000,1\n') <(tail -n +2 "$tmp/same.csv" | cut -d, -f1,2)
    mv "$tmp/$profile/logs" "$tmp/same-logs"
    # A regular file at the directory path prevents both recording and listing.
    printf 'occupied' > "$tmp/$profile/logs"
    MAX_GPX=1 NAV_TRIPS=1 "$tmp/console_app" trip-overflow > "$tmp/blocked.out" 2> "$tmp/blocked.events"
    grep -Fxq '{"error":"gnss_trip_write_failed"}' "$tmp/blocked.out"
    test "$(grep -Fxc '{"error":"trip_list_io"}' "$tmp/blocked.out")" = 2
    if grep -Fq '"trip_list":"done"' "$tmp/blocked.out"; then exit 1; fi
    printf 'occupied' | cmp - "$tmp/$profile/logs"
    mv "$tmp/$profile/logs" "$tmp/occupied-file"
    # No GPX option: query this boot's own recording during and after the trip.
    NAV_TRIPS=1 "$tmp/console_app" trip-overflow > "$tmp/nav-trips.out" 2> "$tmp/nav-trips.events"
    cmp "$tmp/nvs-logs/gnss_0.bin" "$tmp/$profile/logs/gnss_0.bin"
    mv "$tmp/$profile/logs" "$tmp/nav-trips-logs"
    python3 -B - "$tmp/nav-trips.out" <<'TRIPS'
import json, sys
with open(sys.argv[1]) as stream:
    rows = [json.loads(line) for line in stream]
assert [r for r in rows if r.keys() & {"error", "gnss_trip", "trip_list", "trip_v1"}] == [
    {"gnss_trip": "waiting_for_new_fix"}, {"error": "gnss_trip_busy"},
    {"gnss_trip": "draining"}, {"gnss_trip": "saved", "file": "gnss_0.bin", "dropped": 0},
    {"trip_list": "queued"},
    {"trip_v1": "gnss_0.bin", "records": 4, "fixes": 3, "no_fix_markers": 1},
    {"trip_list": "done", "rejected": 0}], rows
TRIPS
    NAV_TRIPS=1 EDIT_TRIPS=1 "$tmp/console_app" trip-overflow > "$tmp/edited.out" 2> "$tmp/edited.events"
    cmp "$tmp/nav-trips.out" "$tmp/edited.out"
    cmp "$tmp/nav-trips-logs/gnss_0.bin" "$tmp/$profile/logs/gnss_0.bin"
    mv "$tmp/$profile/logs" "$tmp/edited-logs"
    USB_DEMO_VIEW=1 RECONNECT_GATT=1 "$tmp/console_app" trip-overflow > "$tmp/view.out" 2> "$tmp/view.events"
    grep -Fxq '{"nav_view":"minimap"}' "$tmp/view.out"
    grep -Fxq 'DEMO RGB565 minimap ef4baf67' "$tmp/view.events"
    cmp "$tmp/nvs-logs/gnss_0.bin" "$tmp/$profile/logs/gnss_0.bin"
    mv "$tmp/$profile/logs" "$tmp/view-logs"
    ADV_DELAY=1 RECONNECT_GATT=1 "$tmp/console_app" trip-overflow > "$tmp/delay.out" 2> "$tmp/delay.events" || { cat "$tmp/delay.events"; exit 1; }
    grep -qx "GATT accepted 9000" "$tmp/delay.events"
    mv "$tmp/$profile/logs" "$tmp/delay-logs"
    RECONNECT_GATT=1 "$tmp/console_app" trip-overflow > "$tmp/nav16.out" 2> "$tmp/nav16.events" || { cat "$tmp/nav16.events"; exit 1; }
    diff -u <(grep -E '^(DEMO route |GATT )' "$tmp/nav16.events") \
            <(grep -E '^(DEMO route |GATT )' "$tmp/view.events")
    for mode in M E S N; do
      diff -u "$tmp/mode-$mode.events" <(grep -E "^(DEMO |GATT )" "$tmp/nav16.events")
    done
    cmp "$tmp/nvs-logs/gnss_0.bin" "$tmp/$profile/logs/gnss_0.bin"
    cmp "$tmp/imu-init-logs/gnss_0.bin" "$tmp/$profile/logs/gnss_0.bin"
    for scenario in nvs nav16 imu-init; do
      grep '^DEMO route ' "$tmp/$scenario.events" > "$tmp/$scenario.routes"
    done
    cmp "$tmp/nvs.routes" "$tmp/nav16.routes"
    cmp "$tmp/imu-init.routes" "$tmp/nav16.routes"
    echo "PASS: NVS failure leaves integrated route transitions and V1 trip intact"
    python3 -B tools/export_gnss_gpx_v1.py "$tmp/$profile/logs/gnss_0.bin" --gap-ms 5000 > "$tmp/nav16.gpx"
    python3 -B - "$tmp" <<'PYINTEGRATED'
import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

root = Path(sys.argv[1])
fast = (root / "fast.events").read_text().splitlines()
# One observation per loop. Busy at row 128, then two refusals at row zero.
# Losing the fix cancels generation 3, even while its replacement is blocked.
assert [s for s in fast if s.startswith(("BUSY ", "DEMO "))] == [
    "DEMO route right 56 m", "BUSY 2 2 128", "DEMO RGB565 arrow 1ef08273",
    "DEMO route right 38 m", "BUSY 4 3 0", "BUSY 6 4 0", "DEMO route none 0 m",
    "DEMO RGB565 arrow 790042e9",
], fast
assert [s for s in fast if s.startswith("GATT ")] == [
    f"GATT accepted {tick * 1000}" for tick in range(1, 20)]
assert {"gnss_trip": "saved", "file": "gnss_0.bin", "dropped": 0} in [
    json.loads(s) for s in (root / "fast.out").read_text().splitlines()]
events = [s for s in (root / "nav16.events").read_text().splitlines()
          if s.startswith(("GATT ", "DEMO "))]
# The worker blocks after tick 1 and resumes at the end of tick 6.
assert events[:9] == [
    "GATT accepted 1000", "DEMO route right 56 m", "GATT accepted 2000",
    "DEMO RGB565 arrow 1ef08273", "DEMO route none 0 m", "DEMO RGB565 arrow 790042e9",
    "GATT accepted 5000", "DEMO route right 38 m", "GATT accepted 6000",
], events
assert events[9] == "DEMO RGB565 arrow 28c290df"
assert [e for e in events if e.startswith("GATT")] == [
    f"GATT accepted {tick * 1000}" for tick in range(1, 20) if tick not in (3, 4)]
rows = [json.loads(s) for s in (root / "nav16.out").read_text().splitlines()]
# Synthetic USB snapshots on the same simulated boot.
identity = {"elf_sha256": "00010f1080ff060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"}
offline = list(map(json.loads, (root / "imu-init.out").read_text().splitlines()))
i = next(i for i, row in enumerate(offline) if "fault" in row)
build, status, sample, counts = offline[i-1:i+3]
assert {"gnss_trip": "saved", "file": "gnss_0.bin", "dropped": 0} in offline
assert [row for row in offline if "valid_samples" in row] == [counts, counts]
assert offline[i-2]["bench_modules"]["imu"] == "init_failed"
assert any(json.loads(line).get("bench_modules", {}).get("ble") == "init_failed"
           for line in (root / "nvs.out").read_text().splitlines())
print("PASS: IMU startup failure distinct from disabled, no GATT attempts, identical route and trip")
assert build == identity and status["fault"] == 101 and status["imu"] == "off", status
assert sample == {"valid": False} and counts == dict(valid_samples=0, gyro_range_drops=0, notify_queued=0)
ready = {"recorder_ready": True}
assert rows[:3] == [identity, dict(task="main", min_free_stack_bytes=1203,
                                   min_free_internal_heap_bytes=98765), ready], rows
assert rows[-3:] == [identity, dict(task="main", min_free_stack_bytes=0,
                                    min_free_internal_heap_bytes=76543), ready], rows
assert [r["gnss_trip"] for r in rows if "gnss_trip" in r] == ["waiting_for_new_fix", "draining", "saved"]
assert {"gnss_trip": "saved", "file": "gnss_0.bin", "dropped": 0} in rows
segments = ET.parse(root / "nav16.gpx").findall(".//{*}trkseg")
assert [len(s) for s in segments] == [1, 2]
print("PASS: N16R8 bands, fix loss, GATT resubscription, SD stall, two GPX segments")
PYINTEGRATED
    python3 -B tests/sd_gpx_flow.py "$tmp/$profile/logs/gnss_0.bin"
    # Keep the default route and its saved log intact.
    mv "$tmp/$profile/logs" "$tmp/nav16-logs"
    MIXED_IMU=1 "$tmp/console_app" trip-overflow > "$tmp/mixed.out" 2> "$tmp/mixed.events" || { cat "$tmp/mixed.events"; exit 1; }
    mv "$tmp/$profile/logs" "$tmp/mixed-logs"
    cmp "$tmp/nav16-logs/gnss_0.bin" "$tmp/mixed-logs/gnss_0.bin"
    python3 -B tests/console_app_host/mixed.py "$tmp"
    for cause in read_failed not_ready temperature_invalid; do
    IMU_GAP="$cause" "$tmp/console_app" trip-overflow > "$tmp/gap.out" 2> "$tmp/gap.events" || { cat "$tmp/gap.events"; exit 1; }
    mv "$tmp/$profile/logs" "$tmp/gap-$cause"
    cmp "$tmp/nav16-logs/gnss_0.bin" "$tmp/gap-$cause/gnss_0.bin"
    python3 -B - "$tmp" "$cause" <<'PYGAP'
import json
from pathlib import Path
import sys

root = Path(sys.argv[1])
events = (root / "gap.events").read_text().splitlines()
assert [s for s in events if s.startswith("GATT ")] == [
    f"GATT accepted {i * 1000}" for i in range(1, 20) if not 2 <= i <= 9], events
assert [s for s in events if s.startswith("DEMO ")] == [
    s for s in (root / "nav16.events").read_text().splitlines() if s.startswith("DEMO ")]
rows = list(map(json.loads, (root / "gap.out").read_text().splitlines()))
status = [r for r in rows if "imu" in r]
assert len(status) == 4 and all(r["imu"] == "active" and r["ble"] == "connected" for r in status), status
# USB precedes each poll. At tick 2 the prior valid sample is already 1 s old.
assert [r for r in rows if set(r) == {"valid"}] == [{"valid": False}] * 4, rows
assert [r["imu_sample"] for r in rows if "imu_sample" in r] == ["stale"] * 4
polls = [r for r in rows if "attempts" in r]
expected = []
for attempts, valid in [(1, 1), (3, 1), (7, 1), (10, 2)]:
    counters = dict(attempts=attempts, valid=valid, read_failed=0, not_ready=0,
                    temperature_invalid=0, inactive=0)
    counters[sys.argv[2]] = attempts - valid
    expected.extend([counters, counters])
assert polls == expected, polls
assert [(r["valid_samples"], r["notify_queued"]) for r in rows if "valid_samples" in r] == [
    (1, 1), (1, 1), (1, 1), (2, 2), (9, 9)], rows
assert {"gnss_trip": "saved", "file": "gnss_0.bin", "dropped": 0} in rows
print("PASS: eight IMU", sys.argv[2], "outcomes, continuous GNSS and fresh GATT recovery")
PYGAP
    done
    cp -R include "$tmp/local-route"
    python3 -B tools/gpx_demo.py tests/demo_track.gpx --turn 3:left > "$tmp/local-route/motolink/demo_primary.inc"
    "${compile[0]}" -DTEST_LOCAL_GPX -I"$tmp/local-route" "${compile[@]:1}" -o "$tmp/local-app"
    RECONNECT_GATT=1 "$tmp/local-app" trip-overflow > "$tmp/local.out" 2> "$tmp/local.events"
    grep -Fxq "DEMO route left 84 m" "$tmp/local.events"
    grep -Fxq "DEMO route left 67 m" "$tmp/local.events"
    grep -Fxq "DEMO route none 0 m" "$tmp/local.events"
    cmp "$tmp/nav16.out" "$tmp/local.out"
    python3 -B tools/export_gnss_gpx_v1.py "$tmp/$profile/logs/gnss_0.bin" --gap-ms 5000 > "$tmp/local.gpx"
    python3 -B - "$tmp/local.gpx" <<'PYLOCAL'
import sys
from xml.etree import ElementTree as ET
segments = ET.parse(sys.argv[1]).findall(".//{*}trkseg")
assert [[p.get("lat") for p in s] for s in segments] == [["45.0002500"], ["45.0004000"] * 2]
print("PASS: integrated local GPX, explicit left turn, saved V1 and separate track segments")
PYLOCAL
    mv "$tmp/$profile/logs" "$tmp/local-logs"
    # Same GPX after its only turn. 60 m across two segments, then 20 m
    # or an unconfirmed endpoint if the last interior fix was skipped.
    for expected in aee097f9 751f3d6f; do
      extra=()
      if [[ $expected == 751f3d6f ]]; then extra=(SKIP_FINAL_INTERIOR=1); fi
      env "${extra[@]}" FINAL_STRETCH=1 RECONNECT_GATT=1 "$tmp/local-app" trip-overflow > "$tmp/stretch.out" 2> "$tmp/stretch.events"
      grep '^DEMO RGB565' "$tmp/stretch.events" | tail -3 > "$tmp/stretch.frames"
      diff -u "$tmp/stretch.frames" - <<STRETCH
DEMO RGB565 arrow fd85680f
DEMO RGB565 arrow $expected
DEMO RGB565 arrow 790042e9
STRETCH
      mv "$tmp/$profile/logs" "$tmp/stretch-$expected"
    done
    # On a bend, both approaches show 35 m. Only the whole RMC is still
    # current when the endpoint replaces it in the very next GNSS update.
    sed 's/45.0010" lon="10.0010/45.0015" lon="10.0010/' tests/demo_track.gpx > "$tmp/bend.gpx"
    cp -R include "$tmp/bend-route"
    python3 -B tools/gpx_demo.py "$tmp/bend.gpx" --turn 3:left > "$tmp/bend-route/motolink/demo_primary.inc"
    "${compile[0]}" -DTEST_LOCAL_GPX -I"$tmp/bend-route" "${compile[@]:1}" -o "$tmp/bend-app"
    for mode in whole split; do
      extra=()
      if [[ $mode == split ]]; then extra=(SPLIT_END=1); fi
      env "${extra[@]}" CURVED_END=1 "$tmp/bend-app" trip-overflow > "$tmp/bend-$mode.out" 2> "$tmp/bend-$mode.events" || { tail "$tmp/bend-$mode.events"; exit 1; }
      endpoint=b0c9d659 # confirmed arrival
      if [[ $mode == split ]]; then endpoint=751f3d6f; fi # check position
      grep '^DEMO RGB565' "$tmp/bend-$mode.events" | tail -3 > "$tmp/bend.frames"
      diff -u "$tmp/bend.frames" - <<BEND
DEMO RGB565 arrow a6e310cf
DEMO RGB565 arrow $endpoint
DEMO RGB565 arrow 790042e9
BEND
      mv "$tmp/$profile/logs" "$tmp/bend-$mode-logs"
    done
    FINAL_LEG=1 RECONNECT_GATT=1 "$tmp/local-app" trip-overflow > "$tmp/final.out" 2> "$tmp/final.events"
    grep '^DEMO ' "$tmp/final.events" > "$tmp/final.frames"
    diff -u "$tmp/final.frames" - <<'FINAL'
DEMO route left 84 m
DEMO RGB565 arrow a27ec80b
DEMO route none 0 m
DEMO RGB565 arrow 790042e9
DEMO RGB565 arrow aee097f9
DEMO RGB565 arrow b0c9d659
DEMO RGB565 arrow 790042e9
FINAL
    mv "$tmp/$profile/logs" "$tmp/final-logs"
    # Last fix at 7 s. A pause in poll 9 crosses the 10 s guidance deadline.
    FIX_EXPIRES_DURING_READ=1 RECONNECT_GATT=1 "$tmp/local-app" trip-overflow > "$tmp/expired.out" 2> "$tmp/expired.events" || { tail -20 "$tmp/expired.events"; exit 1; }
    # The same serial batch spans the fix deadline during the IMU group.
    grep -E '^\{"(screen|gnss_time|gga)"' "$tmp/expired.out" | diff -u <(cat <<'SCREENS'
{"screen":"dashboard","link":"connected","fault":0,"speed_kmh":1.85}
{"gnss_time":"receiver_reported","date_ddmmyy":"131226","time_of_day_ms":36907000}
{"gga":"current","quality":1,"satellites":9,"hdop":1.1}
{"gnss_time":"unavailable"}
{"gga":"no_current_fix","quality":null,"satellites":null,"hdop":null}
{"screen":"dashboard","link":"connected","fault":0,"speed_kmh":null}
SCREENS
    ) -
    grep -E "^(DEMO route|GATT accepted 10011)" "$tmp/expired.events" | tail -2 | diff -u <(printf "DEMO route none 0 m\nGATT accepted 10011\n") -
    grep -E "^(DEMO RGB565|GATT accepted 11000)" "$tmp/expired.events" | grep -B1 "^GATT accepted 11000$" | grep -Fxq "DEMO RGB565 arrow 790042e9"
    cmp "$tmp/local-logs/gnss_0.bin" "$tmp/$profile/logs/gnss_0.bin"
    mv "$tmp/$profile/logs" "$tmp/expired-logs"
    python3 -B tools/gpx_demo.py tests/demo_track.gpx --turn 3:straight > "$tmp/local-route/motolink/demo_primary.inc"
    "${compile[0]}" -DTEST_LOCAL_GPX -I"$tmp/local-route" "${compile[@]:1}" -o "$tmp/straight-app"
    RECONNECT_GATT=1 "$tmp/straight-app" trip-overflow > "$tmp/straight.out" 2> "$tmp/straight.events"
    grep '^DEMO route ' "$tmp/local.events" | sed 's/route left /route straight /' > "$tmp/straight.expected"
    grep '^DEMO route ' "$tmp/straight.events" | diff -u "$tmp/straight.expected" -
    cmp "$tmp/local.out" "$tmp/straight.out"
    python3 -B tests/gpx_preview_test.py "$tmp/local.events" "$tmp/straight.events"
    mv "$tmp/$profile/logs" "$tmp/straight-logs"
    VERTEX_FIX=1 "$tmp/local-app" trip-overflow > "$tmp/vertex.out" 2> "$tmp/vertex.events"
    python3 -B - "$tmp/vertex.events" <<'PYVERTEX'
import sys
from pathlib import Path
events = Path(sys.argv[1]).read_text().splitlines()
assert [e for e in events if e.startswith("DEMO route")] == [
    "DEMO route left 58 m", "DEMO route left 56 m", "DEMO route left 54 m",
    "DEMO route none 0 m"], events
assert [e.split()[-1] for e in events if e.startswith("DEMO RGB565")] == [
    "4265778f", "2ca426f7", "a5127743", "a5127743", "790042e9"]
print("PASS: integrated GPX straight vertex and both sides")
PYVERTEX
    mv "$tmp/$profile/logs" "$tmp/vertex-logs"
    # Earlier eastbound leg crosses the later northbound leg at 45.0004.
    python3 -B tools/gpx_demo.py tests/crossing_track.gpx --turn 2:right --turn 5:left > "$tmp/local-route/motolink/demo_primary.inc"
    "${compile[0]}" -DTEST_LOCAL_GPX -I"$tmp/local-route" "${compile[@]:1}" -o "$tmp/cross-app"
    for start in middle cross; do
      CROSSING_START=$start RECONNECT_GATT=1 "$tmp/cross-app" trip-overflow > "$tmp/$start.out" 2> "$tmp/$start.events"
      cmp "$tmp/local.out" "$tmp/$start.out"
      cmp <(grep '^GATT ' "$tmp/local.events") <(grep '^GATT ' "$tmp/$start.events")
      python3 -B tools/export_gnss_gpx_v1.py "$tmp/$profile/logs/gnss_0.bin" --gap-ms 5000 > "$tmp/$start.gpx"
      mv "$tmp/$profile/logs" "$tmp/$start-logs"
    done
    python3 -B - "$tmp" <<'PYCROSS'
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

root = Path(sys.argv[1])
# RGB565 digests distinguish checking position from missing GPS.
checking, missing = "751f3d6f", "790042e9"
for start in ("middle", "cross"):
    events = (root / (start + ".events")).read_text().splitlines()
    cues = [line for line in events if line.startswith("DEMO route")]
    frames = [line.split()[-1] for line in events if line.startswith("DEMO RGB565 arrow")]
    middle = start == "middle"
    prefix = ["DEMO route left 84 m", "DEMO route none 0 m"] if middle else []
    assert cues == prefix + ["DEMO route left 51 m", "DEMO route none 0 m"], events
    assert frames == ["a27ec80b" if middle else checking, missing, checking, "972d84a3", missing], events
    assert events.index("GATT accepted 7000") < events.index("DEMO route left 51 m") < events.index("GATT accepted 8000")
    segments = ET.parse(root / (start + ".gpx")).findall(".//{*}trkseg")
    latitudes = [[float(p.get("lat")) for p in segment] for segment in segments]
    assert [len(s) for s in segments] == [1, 2], latitudes
    expected = [45.00025 if middle else 45.0004, 45 + .025 / 60, 45.00055]
    assert all(abs(x-y) < 1e-7 for x, y in zip(latitudes[0]+latitudes[1], expected)), latitudes
print("PASS: mid-route and crossing starts, ambiguous recovery, fresh left cue and segmented V1")
PYCROSS
    python3 -B tools/gpx_demo.py tests/curve_track.gpx --turn 3:left > "$tmp/local-route/motolink/demo_primary.inc"
    "${compile[0]}" -DTEST_LOCAL_GPX -I"$tmp/local-route" "${compile[@]:1}" -o "$tmp/curve-app"
    VERTEX_FIX=1 "$tmp/curve-app" trip-overflow > "$tmp/curve.out" 2> "$tmp/curve.events"
    # Same rounded cues and arrow pixels despite a small change in heading.
    grep "^DEMO " "$tmp/vertex.events" > "$tmp/vertex.expected"
    grep "^DEMO " "$tmp/curve.events" | diff -u "$tmp/vertex.expected" -
    cmp "$tmp/vertex.out" "$tmp/curve.out"
    echo "PASS: integrated GPX gentle bend and both sides"
    mv "$tmp/$profile/logs" "$tmp/curve-logs"
    python3 -B tests/gpx_limit_test.py --emit > "$tmp/local-route/motolink/demo_primary.inc"
    # Instrument only the temporary host header.
    sed -i '/const auto a = vertices\[i\], b = vertices\[i + 1\];/a\    std::fprintf(stderr, "segment %zu\\n", i);' "$tmp/local-route/motolink/local_route_projection.hpp"
    "${compile[0]}" -include cstdio -DTEST_LOCAL_GPX -I"$tmp/local-route" "${compile[@]:1}" -o "$tmp/max-app"
    MAX_GPX=1 VERTEX_FIX=1 "$tmp/max-app" trip-overflow > "$tmp/max.out" 2> "$tmp/max.events"
    python3 -B tools/validate_log_v1.py "$tmp/$profile/logs/gnss_0.bin" > "$tmp/max.log"
    python3 -B - "$tmp" <<'PYMAX'
import json
import sys
from pathlib import Path
root = Path(sys.argv[1])
events = (root / "max.events").read_text().splitlines()
assert [int(s.split()[1]) for s in events if s.startswith("segment ")] == list(range(511)) * 4
assert [s for s in events if s.startswith("GATT ")] == [
    f"GATT accepted {i * 1000}" for i in range(1, 20)]
assert [s for s in events if s.startswith("DEMO ")] == [
    "DEMO route left 84 m", "DEMO RGB565 arrow a27ec80b",
    "DEMO route right 40 m", "DEMO RGB565 arrow 1a6f4893",
    "DEMO route left 56 m", "DEMO RGB565 arrow 28ddb3ab",
    "DEMO route left 23 m", "DEMO RGB565 arrow 409e2c9b",
    "DEMO route none 0 m", "DEMO RGB565 arrow 790042e9"]
assert json.loads((root / "max.log").read_text())["records"] == 4
rows = [json.loads(s) for s in (root / "max.out").read_text().splitlines()]
assert {"gnss_trip": "saved", "file": "gnss_0.bin", "dropped": 0} in rows
print("PASS: 512 points, 4 x 511 segment visits, 19 GATT accepts, 4 V1 records")
PYMAX
    mv "$tmp/$profile/logs" "$tmp/max-logs"
    objects=()
    if (( ${#sanitize[@]} )); then objects=(-save-temps=obj); fi
    "${compile[0]}" "${objects[@]}" -DTEST_SOAK -Wl,--wrap=printf -Itests/lcd_host -DTEST_LOCAL_GPX -I"$tmp/local-route" -include cstdio "${compile[@]:1}" -o "$tmp/soak"
    if (( ${#sanitize[@]} )); then
      for obj in "$tmp"/soak-*.o "$tmp"/bt/*.o; do
        case "${obj##*/}" in
          soak-test.o|soak-storage_sim.o|test.cpp.o) role=harness ;;
          *) role=firmware ;;
        esac
        nm -uC "$obj" | awk -v label="$role ${obj##*/}" '
          / U (malloc$|calloc$|realloc$|free$|operator new|operator delete|fopen|fdopen|fclose|strdup)/ {print label, $0}'
      done
    fi
    SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 "$tmp/soak" trip-overflow > "$tmp/soak.out" 2> "$tmp/soak.events" || { tail "$tmp/soak.events"; exit 1; }
    log="$tmp/$profile/logs/gnss_0.bin"
    python3 -B tools/validate_log_v1.py "$log" > "$tmp/soak.log"
    python3 -B tools/export_gnss_gpx_v1.py "$log" --gap-ms 30000 > "$tmp/soak.gpx"
    python3 -B - "$tmp" "$log" <<'PYSOAK'
import json
from pathlib import Path
import sys
from xml.etree import ElementTree as ET
root, log = map(Path, sys.argv[1:])
events = (root / "soak.events").read_text().splitlines()
assert [s for s in events if s.startswith("paused ")] == [
    f"paused {base+i}" for base in range(0, 112, 28) for i in range(1, 8)]
offline = {3, 4, 31, 32, 59, 60, 87, 88}
assert [s for s in events if s.startswith("GATT ")] == [
    f"GATT accepted {i*1000}" for i in range(1, 120) if i not in offline]
expected = []
for cue, digest, frames in [
        ("left 84", "a27ec80b", 14), ("right 40", "1a6f4893", 11),
        ("none 0", "790042e9", 1), ("left 56", "28ddb3ab", 13),
        ("left 23", "409e2c9b", 12), ("none 0", "790042e9", 1)]:
    expected.append(f"DEMO route {cue} m")
    expected.extend([f"DEMO RGB565 arrow {digest}"] * frames)
assert [s for s in events if s.startswith("DEMO ")] == expected
rows = [json.loads(s) for s in (root / "soak.out").read_text().splitlines()]
# IMU_STATS on tick 118 precedes the last two samples.
assert {"valid_samples": 117, "gyro_range_drops": 0, "notify_queued": 109} in rows
assert [r["gnss_trip"] for r in rows if "gnss_trip" in r] == [
    "waiting_for_new_fix", "draining", "saved"]
assert {"gnss_trip": "saved", "file": log.name, "dropped": 0} in rows
assert list(log.parent.iterdir()) == [log]
info = json.loads((root / "soak.log").read_text())
assert info["records"] == 51 and info["end_ms"] == 109000
# Gap threshold exceeds the outage. Only the explicit loss record can split it.
segments = ET.parse(root / "soak.gpx").findall(".//{*}trkseg")
assert [len(seg) for seg in segments] == [25, 25]
print("PASS: 512 points, 120 ticks, four SD pauses and BLE reconnects, 111 accepts, 25+25 fixes")
PYSOAK
    mv "$tmp/$profile/logs" "$tmp/soak-logs"
    if (( ${#sanitize[@]} )); then
      MULTI_TRIP=1 SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 "$tmp/soak" trip-overflow \
        >"$tmp/multi.out" 2>"$tmp/multi.events" || { tail -50 "$tmp/multi.events"; exit 1; }
      grep live_bytes "$tmp/multi.events"
      grep saved "$tmp/multi.out"
      for file in "$tmp/$profile/logs/"*.bin; do python3 -B tools/validate_log_v1.py "$file"; done
      mv "$tmp/$profile/logs" "$tmp/multi-logs"
      python3 - "$tmp" <<'PYMEM'
import json
from pathlib import Path
import sys
root = Path(sys.argv[1])
events = (root / "multi.events").read_text().splitlines()
baseline = (root / "soak.events").read_text().splitlines()
for prefix in ("GATT ", "DEMO "):
    assert [s for s in events if s.startswith(prefix)] == [s for s in baseline if s.startswith(prefix)]
sizes = [int(s.split()[1]) for s in events if s.startswith("live_bytes ")]
assert len(sizes) == 4 and len(set(sizes)) == 1, sizes
assert len(list((root / "multi-logs").glob("*.bin"))) == 4
saved = [json.loads(line) for line in (root / "multi.out").read_text().splitlines()]
assert [row for row in saved if row.get("gnss_trip") == "saved"] == [
    dict(gnss_trip="saved", file=f"gnss_{start}.bin", dropped=0) for start in (0, 27000, 58000, 83000)]
PYMEM
      echo "PASS: four trips in one instrumented process, identical GATT and display events"
      exit 0
    fi
    DETOUR=1 SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 "$tmp/soak" trip-overflow \
      > "$tmp/detour.out" 2> "$tmp/detour.events"
    python3 -B tools/export_gnss_gpx_v1.py "$log" --gap-ms 30000 > "$tmp/detour.gpx"
    python3 -B - "$tmp" <<'PYDETOUR'
import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET
root = Path(sys.argv[1])
segments = ET.parse(root / "detour.gpx").findall(".//{*}trkseg")
assert [len(s) for s in segments] == [25, 25]
assert [round(float(p.get("lon")) * 60000) for p in segments[0][:8]] == [
    600000, *([599980] * 6), 600000]
events = (root / "detour.events").read_text().splitlines()
assert [e for e in events if e.startswith("DEMO route")][:3] == [
    "DEMO route left 84 m", "DEMO route none 0 m", "DEMO route left 84 m"]
resumed = events.index("DEMO route left 84 m", events.index("DEMO route none 0 m"))
assert events.index("GATT accepted 15000") < resumed < events.index("GATT accepted 16000")
rows = [json.loads(line) for line in (root / "detour.out").read_text().splitlines()]
assert [r["nav_replay"] for r in rows if "nav_replay" in r] == ["synthetic"]
frames = [e for e in events[resumed:events.index("GATT accepted 17000")] if e.startswith("DEMO RGB565")]
assert frames == ["DEMO RGB565 arrow a27ec80b"], frames
assert {"gnss_trip": "saved", "file": "gnss_0.bin", "dropped": 0} in rows
print("PASS: valid detour retained, guidance resumed before STOP")
PYDETOUR
    mv "$tmp/$profile/logs" "$tmp/detour-logs"
    CAPTURE_MEMORY=1 SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 "$tmp/soak" trip-overflow \
      > "$tmp/memory.out" 2> "$tmp/memory.events" || { tail "$tmp/memory.events"; exit 1; }
    mv "$tmp/$profile/logs" "$tmp/memory-logs"
    for boot in first second missing; do
      USB_BOOT_CASE="$boot" CAPTURE_MEMORY=1 SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 \
        "$tmp/soak" trip-overflow > "$tmp/$boot.usb" 2> "$tmp/$boot.events" || { tail "$tmp/$boot.events"; exit 1; }
      mv "$tmp/$profile/logs" "$tmp/$boot-logs"
    done
    python3 -B tests/console_app_host/boot.py "$tmp"
    python3 -B tests/console_app_host/memory.py "$tmp"
    for boot in first second; do
      USB_BOOT_CASE="$boot" USB_IMU_CYCLE=1 SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 \
        "$tmp/soak" trip-overflow > "$tmp/$boot.cycle" 2> "$tmp/$boot.cycle.events" || { tail "$tmp/$boot.cycle.events"; exit 1; }
      mv "$tmp/$profile/logs" "$tmp/$boot-cycle-logs"
    done
    python3 -B tests/console_app_host/cycle.py "$tmp"
    PROBE_AGE=1 SLOW_GROUP=1 USB_SUMMARY=1 USB_BOOT_CASE=first USB_IMU_CYCLE=1 SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 \
      "$tmp/soak" trip-overflow > "$tmp/age.usb" 2> "$tmp/age.events" || { tail "$tmp/age.events"; exit 1; }
    SLOW_GROUP=1 USB_SUMMARY=1 USB_BOOT_CASE=first USB_IMU_CYCLE=1 SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 \
      "$tmp/soak" trip-overflow > "$tmp/summary.usb" 2> "$tmp/summary.events" || { tail "$tmp/summary.events"; exit 1; }
    grep -Fxq 'group read lag 0 ms' "$tmp/summary.events"
    python3 -B tests/console_app_host/summary.py "$tmp"
    USB_TIMELINE=1 SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 \
      "$tmp/soak" trip-overflow > "$tmp/time.usb" 2> "$tmp/time.events" || { tail "$tmp/time.events"; exit 1; }
    mv "$tmp/$profile/logs" "$tmp/time-logs"
    SPLIT_STOP=1 USB_TIMELINE=1 SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 \
      "$tmp/soak" trip-overflow > "$tmp/split.usb" 2> "$tmp/split.events" || { tail "$tmp/split.events"; exit 1; }
    mv "$tmp/$profile/logs" "$tmp/split-logs"
    cmp "$tmp/time-logs/gnss_0.bin" "$tmp/split-logs/gnss_0.bin"
    PYTHONPATH=tools python3 -B tests/console_app_host/timing.py "$tmp"
    python3 -B tests/console_app_host/congestion.py "$tmp" "$tmp/$profile/logs"
    python3 -B tests/console_app_host/panel.py "$tmp" "$tmp/$profile/logs"
    WRAP_MS=1 SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 "$tmp/soak" trip-overflow > "$tmp/wrap.out" 2> "$tmp/wrap.events" || { tail "$tmp/wrap.events"; exit 1; }
    PYTHONPATH=tools python3 -B - "$tmp" "$tmp/$profile/logs" <<'PYWRAP'
import json
from pathlib import Path
import sys
from gnss_log_timeline import validated_gnss, timeline
root, logs = map(Path, sys.argv[1:])
start = 2**32 - 85000
name = f"gnss_{start}.bin"
rows = [json.loads(s) for s in (root / "wrap.out").read_text().splitlines()]
assert {"gnss_trip": "saved", "file": name, "dropped": 0} in rows, rows
def trace(case):
    return [s for s in (root / (case + ".events")).read_text().splitlines()
            if s.startswith(("DEMO ", "GATT "))]
expected = [f"GATT accepted {(start + int(s.split()[-1])) % 2**32}"
            if s.startswith("GATT ") else s for s in trace("soak")]
# last_module_update starts at zero. At high uptime the first poll is due
# immediately, whereas the zero-based run first polls at tick one.
expected.insert(0, f"GATT accepted {start}")
assert trace("wrap") == expected, trace("wrap")
def records(path, origin):
    with path.open("rb") as f, validated_gnss(f) as (info, data):
        assert info["start_ms"] == origin and info["end_ms"] == (origin + 109000) % 2**32
        return list(timeline(info, data, 30000))
wrapped = records(logs / name, start)
assert wrapped == records(root / "soak-logs/gnss_0.bin", 0)
assert any(ms == 85000 and point for ms, _, point, _ in wrapped)
print("PASS: uptime zero at valid fix, unchanged cues, frames, GATT sequence and V1 timeline")
PYWRAP
    mv "$tmp/$profile/logs" "$tmp/wrap-logs"
    for mode in full fault; do
      (
        if [[ $mode == fault ]]; then export SD_FAIL=1; fi
        SD_RESTART=1 SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 "$tmp/soak" trip-overflow > "$tmp/$mode.out" 2> "$tmp/$mode.events"
      )
      mv "$tmp/$profile/logs" "$tmp/$mode-logs"
      grep -E '^(GATT |DEMO )' "$tmp/$mode.events" > "$tmp/$mode.trace"
      grep -E '^(GATT |DEMO )' "$tmp/soak.events" | diff -u - "$tmp/$mode.trace"
    done
    cmp "$tmp/full-logs/gnss_38000.bin" "$tmp/fault-logs/gnss_38000.bin"
    PYTHONPATH=tools python3 -B - "$tmp" <<'PYFAULT'
import json
from pathlib import Path
import sys
from gnss_log_timeline import validated_gnss, timeline
root = Path(sys.argv[1])
for mode in ("full", "fault"):
    rows = [json.loads(s) for s in (root / (mode + ".out")).read_text().splitlines()]
    events = (root / (mode + ".events")).read_text().splitlines()
    logs = root / (mode + "-logs")
    # The first outcome is queried again at tick 38, before the next START.
    badges = [r["trip_badge"] for r in rows if "trip_badge" in r]
    assert badges == ["waiting", "saving", "failed" if mode == "fault" else "incomplete",
                      "waiting", "recording", "recording", "saving", "saved"], badges
    first = {"gnss_trip": "saved_with_drops", "file": "gnss_0.bin", "dropped": 2}
    if mode == "fault":
        assert [s for s in events if s.startswith("failed append")] == ["failed append 22"]
        first = {"error": "gnss_trip_write_failed"}
        assert (logs / "gnss_0.part").is_file() and not (logs / "gnss_0.bin").exists()
    else:
        with (logs / "gnss_0.bin").open("rb") as f, validated_gnss(f) as (info, raw):
            assert info["records"] == 8
    start_stop = [{"gnss_trip": "waiting_for_new_fix"}, {"gnss_trip": "draining"}]
    assert [r for r in rows if "gnss_trip" in r or "error" in r] == (
        start_stop + [first] + start_stop +
        [{"gnss_trip": "saved", "file": "gnss_38000.bin", "dropped": 0}]), rows
    with (logs / "gnss_38000.bin").open("rb") as f, validated_gnss(f) as (info, raw):
        assert (info["start_ms"], info["end_ms"]) == (38000, 109000)
        assert [(ms + 38000, point is None) for ms, _, point, _ in timeline(info, raw, 30000)] == [
            (i * 1000, i == 51) for i in range(39, 108, 2) if not 51 < i < 59]
print("PASS: full queue, failed append, explicit restart, isolated V1, uninterrupted GATT and navigation")
PYFAULT
    # Use the serialized console results, including the two different endings.
    grep '"saved_with_drops"' "$tmp/full.out" > "$tmp/drops.json"
    grep '"gnss_trip_write_failed"' "$tmp/fault.out" > "$tmp/error.json"
    grep '"gnss_trip":"saved"' "$tmp/fault.out" > "$tmp/saved.json"
    check=(python3 -B tools/check_trip_usb.py)
    "${check[@]}" "$tmp/full-logs/gnss_0.bin" --expected-fixes 10 < "$tmp/drops.json" > "$tmp/drop-check"
    "${check[@]}" "$tmp/fault-logs/gnss_38000.bin" --expected-fixes 31 < "$tmp/saved.json" > "$tmp/save-check"
    grep -Fq '"records": 8, "fixes": 8, "fix_breaks": 0, "usb_dropped": 2' "$tmp/drop-check"
    grep -Fq '"records": 32, "fixes": 31, "fix_breaks": 1, "usb_dropped": 0' "$tmp/save-check"
    if "${check[@]}" < "$tmp/error.json" 2>"$tmp/reason"; then exit 1; fi
    grep -Fq 'SD write or finalization failed' "$tmp/reason"
    if "${check[@]}" "$tmp/full-logs/gnss_0.bin" --expected-fixes 8 < "$tmp/drops.json" 2>"$tmp/reason"; then exit 1; fi
    grep -Fq 'differs from expected' "$tmp/reason"
    if "${check[@]}" "$tmp/full-logs/gnss_0.bin" < "$tmp/saved.json" 2>"$tmp/reason"; then exit 1; fi
    grep -Fq 'original published' "$tmp/reason"
    cp "$tmp/full-logs/gnss_0.bin" "$tmp/gnss_0.bin"
    printf '\377' | dd of="$tmp/gnss_0.bin" bs=1 seek=24 conv=notrunc 2>/dev/null
    if "${check[@]}" "$tmp/gnss_0.bin" < "$tmp/drops.json" 2>"$tmp/reason"; then exit 1; fi
    grep -Fq 'CRC32 mismatch' "$tmp/reason"
    echo "PASS: USB result vs V1, drops, fix break, failed write, wrong file and CRC"
    # Check the last reachable suffix and the first impossible one with identical V1 bytes.
    for suffix in 15 16; do
      name="gnss_0_${suffix}.bin"
      cp "$tmp/full-logs/gnss_0.bin" "$tmp/$name"
      sed "s/gnss_0.bin/$name/" "$tmp/drops.json" > "$tmp/numbered.json"
      if [[ $suffix == 15 ]]; then
        "${check[@]}" "$tmp/$name" < "$tmp/numbered.json" > /dev/null
      elif "${check[@]}" "$tmp/$name" < "$tmp/numbered.json" 2>"$tmp/reason"; then
        exit 1
      else
        grep -Fq 'mismatched recording start' "$tmp/reason"
      fi
    done
    for phase in append header short rename collision; do
      logdir="$tmp/$profile/logs"
      mkdir "$logdir"
      cp "$tmp/full-logs/gnss_0.bin" "$logdir/gnss_0.bin"
      SD_SPACE="$phase" SOAK=1 MAX_GPX=1 VERTEX_FIX=1 RECONNECT_GATT=1 "$tmp/soak" trip-overflow > "$tmp/$phase.usb" 2> "$tmp/$phase.events"
      cmp "$tmp/full-logs/gnss_0.bin" "$logdir/gnss_0.bin"
      cmp "$tmp/full-logs/gnss_38000.bin" "$logdir/gnss_38000.bin"
      grep -E '^(GATT |DEMO )' "$tmp/$phase.events" | diff -u "$tmp/full.trace" -
      PYTHONPATH=tools python3 -B - "$tmp" "$phase" "$logdir" <<'PYSPACE'
import json
from pathlib import Path
import sys
from validate_log_v1 import HEADER, validate
root, phase, logs = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
events = (root / (phase + ".events")).read_text().splitlines()
expected = {"append": "ENOSPC append 9", "header": "ENOSPC header 20", "rename": "ENOSPC rename"}
expected["short"] = "short file at commit"
expected["collision"] = "occupied destination 19"
assert [e for e in events if e.startswith(("ENOSPC", "occupied destination", "short file"))] == [expected[phase]]
rows = [json.loads(s) for s in (root / (phase + ".usb")).read_text().splitlines()]
start = {"gnss_trip": "waiting_for_new_fix"}
stop = {"gnss_trip": "draining"}
failure = {"error": "gnss_trip_write_failed"}
first = [failure, {"error": "gnss_trip_not_accepting_stop"}] if phase == "append" else [stop, failure]
assert [r for r in rows if "gnss_trip" in r or "error" in r] == [
    start, *first, start, stop, {"gnss_trip": "saved", "file": "gnss_38000.bin", "dropped": 0}]
badges = [r["trip_badge"] for r in rows if "trip_badge" in r]
prefix = ["failed", "failed"] if phase == "append" else ["recording", "saving"]
assert badges == prefix + ["failed", "waiting", "recording", "recording", "saving", "saved"], badges
names = {"gnss_0.bin", "gnss_0_1.part", "gnss_38000.bin"}
if phase == "collision":
    names.add("gnss_0_1.bin")
    assert (logs / "gnss_0_1.bin").read_bytes() == (root / "full-logs/gnss_0.bin").read_bytes()
assert {p.name for p in logs.iterdir()} == names
pending = logs / "gnss_0_1.part"
if phase == "short":
    assert pending.stat().st_size == HEADER.size + 10 * 22 - 1
elif phase in ("rename", "collision"):
    # Complete bytes alone do not constitute publication.
    with pending.open("rb") as source:
        assert validate(source)["records"] == 10
else:
    data = pending.read_bytes()
    assert HEADER.unpack_from(data)[3:] == (0, 0, 0, 0)
    assert len(data) == HEADER.size + 22 * (1 if phase == "append" else 10)
print("PASS: SD", expected[phase], "USB failure, retained prior trip and valid subsequent save")
PYSPACE
      mv "$logdir" "$tmp/space-$phase"
    done
    python3 -B tests/console_app_host/reboot.py "$tmp" "$logdir"
    continue
  fi
  if [[ "$profile" == gnss-sd-n16-ble ]]; then
    for result in accepted rejected reconnect retry adv_busy boot_retry; do
      unset REJECT_GATT RECONNECT_GATT RESTART_REFUSED ADV_BUSY BOOT_REFUSED
      if [[ "$result" == reconnect ]]; then export RECONNECT_GATT=1; fi
      if [[ "$result" == retry ]]; then export RECONNECT_GATT=1 RESTART_REFUSED=1; fi
      if [[ "$result" == boot_retry ]]; then export BOOT_REFUSED=1; fi
      if [[ "$result" == adv_busy ]]; then export RECONNECT_GATT=1 ADV_BUSY=1; fi
      if [[ "$result" == rejected ]]; then export REJECT_GATT=1; fi
      outcome=accepted
      if [[ "$result" == rejected ]]; then outcome=rejected; fi
      "$tmp/console_app" trip-overflow > "$tmp/out" 2> "$tmp/events" || { cat "$tmp/events"; exit 1; }
      # First append waits through ticks 2..6. Reject stale or missing frames.
      for tick in {1..19}; do
        # Tick 3 disconnected, tick 4 connected without a subscription.
        if [[ "$result" == reconnect && ( "$tick" == 3 || "$tick" == 4 ) ]]; then continue; fi
        if [[ "$result" =~ ^(retry|adv_busy)$ && "$tick" -ge 3 && "$tick" -le 5 ]]; then continue; fi
        echo "GATT ${outcome} ${tick}000"
      done > "$tmp/expected-gatt"
      grep '^GATT ' "$tmp/events" | diff -u "$tmp/expected-gatt" -
      grep -Fxq '{"gnss_trip":"saved","file":"gnss_0.bin","dropped":0}' "$tmp/out"
      queued=0
      if [[ "$result" == reconnect ]]; then queued=15; fi
      if [[ "$result" =~ ^(retry|adv_busy)$ ]]; then queued=14; fi
      if [[ "$result" == accepted || "$result" == boot_retry ]]; then queued=17; fi
      # Console reads counters before the tick 18 sample.
      grep -Fxq '{"valid_samples":17,"gyro_range_drops":0,"notify_queued":'"$queued"'}' "$tmp/out"
      python3 -B tools/validate_log_v1.py "$tmp/$profile/logs/gnss_0.bin" | grep -q '"records": 8,'
      mv "$tmp/$profile/logs" "$tmp/$result"
    done
    unset REJECT_GATT RECONNECT_GATT RESTART_REFUSED ADV_BUSY BOOT_REFUSED
    cmp "$tmp/accepted/gnss_0.bin" "$tmp/rejected/gnss_0.bin"
    cmp "$tmp/accepted/gnss_0.bin" "$tmp/reconnect/gnss_0.bin"
    cmp "$tmp/accepted/gnss_0.bin" "$tmp/retry/gnss_0.bin"
    # A split invalid line must not turn into STOP after an idle UART poll.
    CUT_STOP=1 "$tmp/console_app" trip-overflow > "$tmp/cut.out" 2> "$tmp/cut.events"
    sed -n '3,7p' "$tmp/cut.out" > "$tmp/cut.sequence"
    diff -u "$tmp/cut.sequence" - <<'CUT'
{"error":"console_rx_lost"}
{"error":"invalid_line"}
{"reply":"PONG","protocol":1}
{"trip_badge":"recording"}
{"gnss_trip":"draining"}
CUT
    grep -Fxq '{"gnss_trip":"saved","file":"gnss_0.bin","dropped":0}' "$tmp/cut.out"
    mv "$tmp/$profile/logs" "$tmp/cut-logs"
    cmp "$tmp/accepted/gnss_0.bin" "$tmp/cut-logs/gnss_0.bin"
    cmp "$tmp/accepted/gnss_0.bin" "$tmp/boot_retry/gnss_0.bin"
    cmp "$tmp/accepted/gnss_0.bin" "$tmp/adv_busy/gnss_0.bin"
    echo "PASS: subscribed GATT accept/reject/reconnect during blocked SD append, identical V1 files"
    continue
  fi
  if [[ "$profile" == gnss-sd-n16 ]]; then
    "$tmp/console_app" trip-overflow > "$tmp/n16.out"
    # First append held at tick 4, released at 6. STOP is still later.
    test "$(grep trip_badge "$tmp/n16.out" | sed -n '2p')" = '{"trip_badge":"waiting"}'
    test "$(grep trip_badge "$tmp/n16.out" | sed -n '3p')" = '{"trip_badge":"recording"}'
    grep -Fq '"ble":"disabled"' "$tmp/n16.out"
    grep -Fxq '{"gnss_trip":"saved_with_drops","file":"gnss_0.bin","dropped":1}' "$tmp/n16.out"
    python3 -B tools/validate_log_v1.py "$tmp/$profile/logs/gnss_0.bin"
    mv "$tmp/$profile/logs" "$tmp/n16-overflow"
    QUEUE_BREAK=1 "$tmp/console_app" trip-overflow > "$tmp/recovery.out"
    grep -Fxq '{"gnss_trip":"saved","file":"gnss_0.bin","dropped":0}' "$tmp/recovery.out"
    python3 -B tools/export_gnss_log_v1.py "$tmp/$profile/logs/gnss_0.bin" > "$tmp/recovery.csv"
    python3 -B - "$tmp/recovery.csv" <<'RECOVERY'
import csv, sys
with open(sys.argv[1], newline="") as f:
    rows = list(csv.DictReader(f))
assert [(int(r["uptime_ms"]), int(r["fix_quality"])) for r in rows] == [
    (t * 1000, 0 if t == 9 else 1) for t in range(1, 11)], rows
RECOVERY
    echo "PASS: N16R8 app_main sampled IMU while first GNSS append was blocked"
    continue
  fi
  if [[ "$profile" == gnss-sd-nav ]]; then
    "$tmp/console_app" trip-overflow > "$tmp/nav.events" 2>&1 || { cat "$tmp/nav.events"; exit 1; }
    python3 -B tools/export_gnss_gpx_v1.py "$tmp/$profile/logs/gnss_0.bin" --gap-ms 5000 > "$tmp/nav.gpx"
    python3 -B - "$tmp" <<'PYNAV'
import json
import sys
from pathlib import Path
from xml.etree import ElementTree
root = Path(sys.argv[1])
events = (root / "nav.events").read_text().splitlines()
def cycle(tick):
    return events[events.index(f"end {tick-1}") + 1:events.index(f"end {tick}")]
blank = next(e for e in events if e.startswith("DEMO RGB565"))
assert "DEMO route right 56 m" in cycle(1)
assert blank in cycle(3) and "DEMO route none 0 m" in cycle(3)
assert "DEMO route right 38 m" in cycle(4)
assert [json.loads(e) for e in cycle(6) if e.startswith("{")] == [
    {"gnss_trip": "draining"}, {"trip_badge": "saving"}]
assert events.index("end 6") < events.index("published")
responses = [(i, json.loads(e)) for i, e in enumerate(events) if e.startswith("{")]
saved = [(i, row) for i, row in responses if row.get("gnss_trip", "").startswith("saved")]
badges = [(i, row["trip_badge"]) for i, row in responses if "trip_badge" in row]
assert [key for _, key in badges] == ["waiting", "waiting", "saving", "saved", "saved"], badges
assert events.index("published") < saved[0][0] < badges[-2][0]
assert len(saved) == 1 and saved[0][0] > events.index("published")
assert saved[0][1] == {"gnss_trip": "saved", "file": "gnss_0.bin", "dropped": 0}
# The two-second gap is shorter than the export threshold. Only a loss marker splits it.
segments = ElementTree.parse(root / "nav.gpx").findall(".//{*}trkseg")
assert [[p.get("lat") for p in seg.findall("{*}trkpt")] for seg in segments] == [
    ["0.0005000"] * 2, ["0.0006667"] * 2]
print("PASS: GNSS navigation during SD stall, fix gap, STOP before publication")
PYNAV
    continue
  fi
  if [[ "$profile" == gnss-sd ]]; then
    # At loop entry the split RMC is exactly 3000 ms old. Cross its
    # deadline before dispatching the completed USB command.
    CAPTURE_EXPIRED=1 "$tmp/console_app" > "$tmp/expired.out"
    mv "$tmp/$profile/logs" "$tmp/expired-logs"
    test ! -e "$tmp/expired-logs/gnss_2000.bin"
    test ! -e "$tmp/expired-logs/gnss_2000.part"
    sed -n '3,6p' "$tmp/expired.out" | diff -u - <(cat <<'EXPIRED'
{"error":"gnss_fix_incomplete"}
{"screen":"dashboard","link":"off","fault":0,"speed_kmh":null}
{"fix":false}
{"fix_state":"stale","rmc_accepted":1,"frames_rejected":0}
EXPIRED
    )
    python3 -B tools/validate_log_v1.py "$tmp/expired-logs/gnss_9001.bin"
  fi
  "$tmp/console_app" > "$tmp/replies"
  if [[ "$profile" == imu ]]; then
    python3 -B - "$tmp/console_app" "$tmp" <<'PAIR'
import json, os, subprocess, sys
from pathlib import Path
app, root = sys.argv[1], Path(sys.argv[2])
def capture(boot, cycle=False):
    env = dict(os.environ, USB_BOOT_CASE=boot)
    env["IMU_CYCLE" if cycle else "IMU_PAIR"] = "1"
    lines = subprocess.check_output([app], text=True, env=env).splitlines()
    marks = [i for i, line in enumerate(lines) if "boot_id" in line]
    assert len(marks) == (8 if cycle else 4), marks
    return ["\n".join(lines[a:b+1]) for a, b in zip(marks[::2], marks[1::2])]
before, after = capture("first")
a, b, manifest = (root / name for name in ("first", "last", "synthetic.json"))
a.write_text(before)
b.write_text(after)
commit = "a" * 40
manifest.write_text(json.dumps(dict(profile="imu", commit=commit, idf="ESP-IDF v5.4.1",
    bytes=1, sha256="b"*64, **json.loads(before.splitlines()[1]))))
args = [sys.executable, "-B", "tools/bench_manifest.py", "imu", commit, manifest,
        "--imu-snapshots", a, b, "--require-notify"]
report = json.loads(subprocess.check_output(args))["imu"]
assert report["boot_verified"] and not report["ble_receipt_verified"], report
assert report["notify_delta"]["notify_queued"] == report["notify_delta"]["not_connected"] == 1, report
b.write_text(capture("second")[1])
mixed = subprocess.run(args, text=True, capture_output=True)
assert mixed.returncode == 2 and "mixed boot identifiers" in mixed.stderr, mixed
groups = [root / f"group{i}" for i in range(4)]
for path, group in zip(groups, capture("first", True)):
    path.write_text(group)
cycle_args = args[:6] + ["--imu-cycle", *groups]
cycle = json.loads(subprocess.check_output(cycle_args))["imu"]
assert cycle["boot_verified"] and cycle["reconnect_pattern"] and cycle["iphone_receipt"] == "unverified"
assert cycle["gatt_accepts"] == {"before": 1, "offline": 0, "after": 1}
groups[-1].write_bytes(b.read_bytes())
mixed = subprocess.run(cycle_args, text=True, capture_output=True)
assert mixed.returncode == 2 and "mixed boot identifiers" in mixed.stderr, mixed
for path, group in zip(groups, capture("first", True)):
    path.write_text("\n".join(group.splitlines()[1:-1]))
unmarked = subprocess.run(cycle_args, text=True, capture_output=True)
assert unmarked.returncode == 2 and "BENCH_BOOT" in unmarked.stderr, unmarked
print("PASS: minimal IMU app_main paired groups, reconnect cycle and reboot rejection")
PAIR
    STATIC_TILT=1 "$tmp/console_app" | python3 -B tests/console_app_host/static_tilt.py
  fi
  if [[ "$profile" == gnss-imu ]]; then
    python3 -B - "$tmp/replies" tests/console_app_host/expected-imu.jsonl <<'PYJOINT'
import json
import sys
def load(name):
    with open(name) as file:
        return [json.loads(line) for line in file]
joint, imu = map(load, sys.argv[1:])
assert [row for row in joint if "imu_sample" in row] == [row for row in imu if "imu_sample" in row]
assert [row for row in joint if "elf_sha256" in row] == [imu[0]]
assert [row for row in joint if "task" in row] == [
    {"task": "main", "min_free_stack_bytes": 1203},
    {"task": "main", "min_free_stack_bytes": 0},
]
gps = [row for row in joint if "fix" in row and "state" not in row]
assert len(gps) == 4, gps
assert [r["fix"] for r in gps] == [True, False, False, True], gps
assert [r["lat"] for r in gps if r["fix"]] == [-12.0, -13.0], gps
def observations(rows):
    return [r for r in rows if any(k in r for k in ("valid", "valid_samples", "attempts", "notify_queued"))]
assert observations(joint) == observations(imu)
assert all(row["gnss_enabled"] and row["imu"] == "active" and row["storage"] == "off"
           for row in joint if "state" in row)
PYJOINT
  else
    diff -u "tests/console_app_host/expected-${profile}.jsonl" "$tmp/replies"
  fi
  if [[ "$profile" == gnss ]]; then
    "$tmp/console_app" console-loss > "$tmp/console-loss.jsonl"
    diff -u tests/console_app_host/expected-console-loss.jsonl "$tmp/console-loss.jsonl"
    CONSOLE_BREAK=1 "$tmp/console_app" console-loss > "$tmp/console-break.jsonl"
    diff -u tests/console_app_host/expected-console-loss.jsonl "$tmp/console-break.jsonl"
  fi
  if [[ "$profile" == gnss-sd-async ]]; then
    mv "$tmp/$profile/logs" "$tmp/ordinary-logs"
    "$tmp/console_app" batch-loss > "$tmp/batch-loss.jsonl"
    sed 's/"gps_gap"/"recording"/' "$tmp/replies" > "$tmp/batch-loss.expected"
    diff -u "$tmp/batch-loss.expected" "$tmp/batch-loss.jsonl"
    cmp "$tmp/ordinary-logs/gnss_11000.bin" "$tmp/$profile/logs/gnss_11000.bin"
    mv "$tmp/$profile/logs" "$tmp/batched-logs"
    # The writer stays open during the GNSS gap. No optional FAT refresh
    # between points, then a fresh capacity sample after closing.
    TRIP_QUIET=1 "$tmp/console_app" > "$tmp/quiet.jsonl" 2> "$tmp/quiet.events"
    # START at 11 s precedes the first append. Resume only after STOP at 15 s.
    grep -Fxq 'capacity at 10000' "$tmp/quiet.events"
    if grep -Eq '^capacity at 1[1-5]000$' "$tmp/quiet.events"; then exit 1; fi
    grep -Fxq 'capacity at 16000' "$tmp/quiet.events"
    grep -Fxq '{"storage_capacity":"stale","cached":true}' "$tmp/quiet.jsonl"
    grep -Fxq '{"gnss_trip":"saved","file":"gnss_11000.bin","dropped":0}' "$tmp/quiet.jsonl"
    grep -Fxq '{"free_bytes":2048,"total_bytes":17179869184,"cached":true}' "$tmp/quiet.jsonl"
    mv "$tmp/$profile/logs" "$tmp/quiet-logs"
    mv "$tmp/ordinary-logs" "$tmp/$profile/logs"
    "$tmp/console_app" capacity-age > "$tmp/capacity-age.jsonl"
    python3 -B - "$tmp/capacity-age.jsonl" <<'PYCAPACITY'
import json
import sys
with open(sys.argv[1]) as file:
    rows = [json.loads(line) for line in file]
fresh = {"free_bytes": 2048, "total_bytes": 17179869184, "cached": True}
stale = {"storage_capacity": "stale", "cached": True}
assert rows == [
    {"storage_capacity": "unavailable", "cached": True}, fresh, fresh,
    stale, {"free": 2048, "total": 4294967295, "present": True, "cached": True},
    {"reply": "PONG", "protocol": 1}, stale, fresh,
], rows
PYCAPACITY
    for kind in mount worker; do
      "$tmp/console_app" "sd-${kind}-failure" > "$tmp/sd-${kind}-failure.jsonl"
    done
    python3 -B - "$tmp/sd-mount-failure.jsonl" "$tmp/sd-worker-failure.jsonl" <<'PYREADY'
import json
import subprocess
import sys
for file, reason, mounted in zip(sys.argv[1:], ("sd_not_mounted", "worker_unavailable"), (False, True)):
    with open(file) as data:
        rows = [json.loads(line) for line in data]
    assert len(rows) == 7, rows
    readiness, start, gps, display, ping, info, capacity = rows
    assert capacity == {"storage_capacity": "unavailable", "cached": True}
    assert start == {"error": "gnss_trip_worker_unavailable"}
    check = subprocess.run([sys.executable, "-B", "tools/check_trip_usb.py"],
                           input=json.dumps(start), text=True, capture_output=True)
    assert check.returncode == 1 and not check.stdout
    assert "start refused, no trip outcome" in check.stderr and "GNSS_TRIP_READY" in check.stderr
    assert gps["fix"] is True and gps["lat"] == -12.0
    assert display["screen"] == "dashboard" and display["fault"] == 0
    assert ping == {"reply": "PONG", "protocol": 1}
    assert info == {"free": 0, "total": 0, "present": mounted, "cached": True}
    assert readiness == {"recorder_ready": False, "reason": reason}, rows
PYREADY
    mkdir "$tmp/guard-clean"
    mv "$tmp/$profile/logs" "$tmp/guard-clean/logs"
    "$tmp/console_app" restart-guard > "$tmp/guard.replies"
    mv "$tmp/$profile/logs" "$tmp/restart-guard-logs"
    mkdir "$tmp/$profile/logs"
    cp "$tmp/restart-guard-logs/gnss_11000.bin" "$tmp/$profile/logs/"
    GUARD_RENAME_ERROR=1 "$tmp/console_app" restart-guard > "$tmp/guard-error.replies"
    cmp "$tmp/restart-guard-logs/gnss_11000.bin" "$tmp/$profile/logs/gnss_11000.bin"
    test -s "$tmp/$profile/logs/gnss_11000_1.part"
    test ! -e "$tmp/$profile/logs/gnss_11000_1.bin"
    mv "$tmp/$profile/logs" "$tmp/guard-error-logs"
    mv "$tmp/guard-clean/logs" "$tmp/$profile/logs"
    python3 -B - "$tmp/guard.replies" "$tmp/guard-error.replies" <<'PYGUARD'
import json
import sys
with open(sys.argv[1]) as file:
    rows = [json.loads(line) for line in file]
blocked = [i for i, row in enumerate(rows) if row.get("error") == "gnss_trip_restart_blocked"]
assert len(blocked) == 4
waiting = rows.index({"gnss_trip": "waiting_for_new_fix"})
first_recording = rows.index({"trip_badge": "recording"})
draining = rows.index({"gnss_trip": "draining"})
saved = rows.index({"gnss_trip": "saved", "file": "gnss_11000.bin", "dropped": 0})
assert waiting < blocked[0] < first_recording < blocked[1] < draining < blocked[2] < blocked[3] < saved
assert rows[-2:] == [{"trip_badge": "empty"}, {"task": "main", "min_free_stack_bytes": 0}]
with open(sys.argv[2]) as file:
    failed = [json.loads(line) for line in file]
assert failed[:saved] == rows[:saved]
assert failed[saved] == {"error": "gnss_trip_write_failed"}
assert not any(row.get("gnss_trip", "").startswith("saved") for row in failed)
PYGUARD
    for pair in 'gnss_trip_restart_blocked:restart blocked, not queued.*GNSS_TRIP_STOP' \
                '"gnss_trip":"draining":stop accepted' '"gnss_trip":"empty":empty trip, no file saved' \
                'gnss_trip_write_failed:SD write or finalization failed'; do
      grep -m1 "${pair%:*}" "$tmp/guard-error.replies" > "$tmp/guard.row"
      if python3 -B tools/check_trip_usb.py < "$tmp/guard.row" > "$tmp/guard.out" 2>"$tmp/guard.err"; then exit 1; fi
      test ! -s "$tmp/guard.out"
      grep -q "${pair##*:}" "$tmp/guard.err"
    done
    # A duplicated status field must not let a later value override draining.
    prior="$tmp/restart-guard-logs/gnss_11000.bin"
    if printf '%s\n' '{"gnss_trip":"draining","gnss_trip":"saved","file":"gnss_11000.bin","dropped":0}' |
        python3 -B tools/check_trip_usb.py "$prior" 2>"$tmp/ambiguous.err"; then
      echo "Accepted conflicting trip results" >&2
      exit 1
    fi
    grep -q 'duplicate JSON key' "$tmp/ambiguous.err"
    for logdir in "$tmp/restart-guard-logs" "$tmp/$profile/logs"; do
      python3 -B tools/validate_log_v1.py "$logdir/gnss_11000.bin"
    done > "$tmp/guard-logs.jsonl"
    python3 -B - "$tmp/guard-logs.jsonl" <<'PYFILES'
import json
import sys
with open(sys.argv[1]) as file:
    guarded, normal = map(json.loads, file)
assert guarded["records"] == 3
assert guarded.pop("end_ms") == normal.pop("end_ms") + 1000  # one deferred worker tick
assert guarded == normal  # same validated metadata and payload CRC
PYFILES
    cmp <(python3 -B tools/export_gnss_log_v1.py "$tmp/restart-guard-logs/gnss_11000.bin") \
        <(python3 -B tools/export_gnss_log_v1.py "$tmp/$profile/logs/gnss_11000.bin")
    mv "$tmp/$profile/logs" "$tmp/async-normal-logs"
    "$tmp/console_app" trip-overflow > "$tmp/overflow.replies"
    mv "$tmp/$profile/logs" "$tmp/overflow-logs"
    # Same delayed worker and full queue, but the final rename returns EIO.
    "$tmp/console_app" trip-rename-error > "$tmp/rename-error.replies"
    mv "$tmp/$profile/logs" "$tmp/rename-error-logs"
    mv "$tmp/async-normal-logs" "$tmp/$profile/logs"
    log="$tmp/overflow-logs/gnss_0.bin"
    python3 -B tools/validate_log_v1.py "$log" > "$tmp/overflow.validation"
    python3 -B tools/export_gnss_log_v1.py "$log" > "$tmp/overflow.csv"
    python3 -B - "$tmp" <<'PYOVERFLOW'
import csv
import json
from pathlib import Path
import sys
root = Path(sys.argv[1])
rows = [json.loads(line) for line in (root / "overflow.replies").read_text().splitlines()]
assert rows == [
    {"gnss_trip": "waiting_for_new_fix"}, {"trip_badge": "waiting"},
    {"trip_badge": "waiting"}, {"gnss_trip": "draining"},
    {"trip_badge": "saving"}, {"trip_badge": "saving"},
    {"gnss_trip": "saved_with_drops", "file": "gnss_0.bin", "dropped": 2},
    {"trip_badge": "incomplete"}, {"reply": "PONG", "protocol": 1},
], rows
failed = [json.loads(line) for line in (root / "rename-error.replies").read_text().splitlines()]
assert failed == rows[:6] + [
    {"error": "gnss_trip_write_failed"}, {"trip_badge": "failed"},
    {"reply": "PONG", "protocol": 1},
], failed
pending, = (root / "rename-error-logs").iterdir()
assert pending.name == "gnss_0.part"
assert pending.read_bytes() == (root / "overflow-logs/gnss_0.bin").read_bytes()
assert sorted(p.name for p in (root / "overflow-logs").iterdir()) == ["gnss_0.bin"]
assert json.loads((root / "overflow.validation").read_text())["records"] == 8
with (root / "overflow.csv").open(newline="") as file:
    records = list(csv.DictReader(file))
assert [int(r["uptime_ms"]) for r in records] == list(range(1000, 9000, 1000))
PYOVERFLOW
    # Fresh process with the same deterministic uptime but a persisted SD.
    cp "$tmp/$profile/logs/gnss_11000.bin" "$tmp/previous.bin"
    printf 'unclean shutdown' > "$tmp/$profile/logs/gnss_11000_1.part"
    "$tmp/console_app" > "$tmp/restart.replies"
    sed 's/gnss_11000\.bin/gnss_11000_2.bin/' "$tmp/replies" > "$tmp/restart.expected"
    diff -u "$tmp/restart.expected" "$tmp/restart.replies"
    cmp "$tmp/previous.bin" "$tmp/$profile/logs/gnss_11000.bin"
    cmp "$tmp/previous.bin" "$tmp/$profile/logs/gnss_11000_2.bin"
    printf 'unclean shutdown' | cmp - "$tmp/$profile/logs/gnss_11000_1.part"
    test ! -e "$tmp/$profile/logs/gnss_11000_2.part"
  fi

  if [[ "$profile" == gnss-sd-async ]]; then
    python3 -B tests/navigation_render_host/render_trip_badge.py tools/Omniriq-One-Navigazione.html "${OMNIRIQ_TRIP_PREVIEW_DIR:-$tmp/trip-frames}" < "$tmp/replies"
  fi
  if [[ "$profile" == imu ]]; then
    grep -Ev '"(not_subscribed|imu_sample)"' "$tmp/replies" > "$tmp/imu-legacy.replies"
    tail -n 23 "$tmp/imu-legacy.replies" | head -n 3 > "$tmp/before.jsonl"
    tail -n 3 "$tmp/imu-legacy.replies" > "$tmp/after.jsonl"
    python3 -B tools/compare_imu_snapshots.py "$tmp/before.jsonl" "$tmp/after.jsonl" > "$tmp/delta.json"
    python3 -B - "$tmp/delta.json" <<'PYIMU'
import json
import sys
with open(sys.argv[1]) as file:
    report = json.load(file)
assert report["poll_delta"] == dict(attempts=5, valid=2, not_ready=0, read_failed=1, temperature_invalid=1, inactive=1)
assert report["telemetry_delta"] == dict(valid_samples=2, gyro_range_drops=1, notify_queued=0)
assert report["valid_not_queued_other"] == 1
assert report["ble_receipt_verified"] is report["physical_source_verified"] is False
PYIMU
    for setup in owned config-error install-error; do
      "$tmp/console_app" "$setup" > "$tmp/replies"
      test ! -s "$tmp/replies"
    done
  fi
done
printf '%s\n' gnss_11000.bin gnss_2000.bin gnss_7000.part gnss_9000.bin > "$tmp/expected-files"
find "$tmp/gnss-sd/logs" -maxdepth 1 -type f -printf '%f\n' | sort > "$tmp/files"
diff -u "$tmp/expected-files" "$tmp/files"
for record in 2000 9000; do
  python3 -B tools/export_gnss_log_v1.py "$tmp/gnss-sd/logs/gnss_${record}.bin" | tail -n +2
done > "$tmp/records"
printf '%s\n' '2000,2,-12.0000000,179.0000000,37.0,8' '9000,1,-12.0000000,179.0000000,0.0,9' > "$tmp/expected-records"
diff -u "$tmp/expected-records" "$tmp/records"

python3 -B tools/export_gnss_log_v1.py "$tmp/gnss-sd/logs/gnss_11000.bin" > "$tmp/trip.csv"
printf '%s\n' 'uptime_ms,fix_quality,latitude_deg,longitude_deg,speed_kmh,satellites' \
  '12000,1,-12.0000000,179.0000000,3.7,9' '14000,1,-12.0000000,179.0000000,5.6,9' > "$tmp/trip.expected"
diff -u "$tmp/trip.expected" "$tmp/trip.csv"

# The legacy synchronous writer must also produce a GPX-eligible time window.
python3 -B tools/export_gnss_gpx_v1.py "$tmp/gnss-sd/logs/gnss_11000.bin" --gap-ms 5000 > "$tmp/sync-trip.gpx"
python3 -B - "$tmp/sync-trip.gpx" <<'PYSYNCGPX'
import sys
import xml.etree.ElementTree as ET
ns = {"g": "http://www.topografix.com/GPX/1/1"}
root = ET.parse(sys.argv[1]).getroot()
segments = root.findall("g:trk/g:trkseg", ns)
assert [len(segment) for segment in segments] == [2]
assert not root.findall(".//g:time", ns)
PYSYNCGPX

printf '%s\n' gnss_11000.bin gnss_11000_1.part gnss_11000_2.bin > "$tmp/async.expected"
find "$tmp/gnss-sd-async/logs" -maxdepth 1 -type f -printf '%f\n' | sort > "$tmp/async.files"
diff -u "$tmp/async.expected" "$tmp/async.files"
python3 -B tools/export_gnss_log_v1.py "$tmp/gnss-sd-async/logs/gnss_11000.bin" > "$tmp/async.csv"
sed '/^12000,/a 13000,0,,,,0' "$tmp/trip.expected" > "$tmp/async.csv.expected"
diff -u "$tmp/async.csv.expected" "$tmp/async.csv"
python3 -B tools/export_gnss_gpx_v1.py "$tmp/gnss-sd-async/logs/gnss_11000.bin" --gap-ms 5000 > "$tmp/trip.gpx"
python3 -B - "$tmp/trip.gpx" <<'PYGPX'
import sys
import xml.etree.ElementTree as ET
ns = {"g": "http://www.topografix.com/GPX/1/1"}
root = ET.parse(sys.argv[1]).getroot()
segments = root.findall("g:trk/g:trkseg", ns)
assert [len(segment) for segment in segments] == [1, 1]
assert [point.attrib for segment in segments for point in segment] == [
    {"lat": "-12.0000000", "lon": "179.0000000"},
    {"lat": "-12.0000000", "lon": "179.0000000"},
]
assert not root.findall(".//g:time", ns)
PYGPX
python3 -B tools/report_gnss_coverage_v1.py "$tmp/gnss-sd-async/logs/gnss_11000.bin" --gap-ms 5000 > "$tmp/coverage.json"
python3 -B - "$tmp/coverage.json" <<'PYCOVERAGE'
import json
import sys
with open(sys.argv[1]) as file:
    report = json.load(file)
assert report == dict(gap_threshold_ms=5000, records=3, valid_points=2, segments=2,
    explicit_no_fix_records=1, adjacent_record_intervals_above_threshold=0,
    declared_recording_window_ms=4000, first_to_last_valid_point_ms=2000,
    same_segment_point_intervals_ms=0, between_segments_ms=2000,
    before_first_valid_point_ms=1000, after_last_valid_point_ms=1000), report
PYCOVERAGE
if [[ -n "${OMNIRIQ_GPX_SMOKE_OUT:-}" ]]; then
  cp -- "$tmp/trip.gpx" "$OMNIRIQ_GPX_SMOKE_OUT"
fi
