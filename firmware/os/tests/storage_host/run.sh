#!/usr/bin/env bash
set -euo pipefail
t=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$t/../.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
mkdir -p "$tmp/driver" "$tmp/mount"
for h in esp_vfs_fat.h driver/sdmmc_host.h sdmmc_cmd.h esp_timer.h; do
  printf '#include "fake_idf.hpp"\n' > "$tmp/$h"
done
c++ -pthread -std=c++11 -Wall -Wextra -Werror -Wno-unused-parameter -I"$tmp" -I"$t" -I"$root/include" \
  "-DMOTOLINK_STORAGE_MOUNT_PATH=\"$tmp/mount\"" "$root/src/storage.cpp" "$root/src/storage_log_writer.cpp" "$root/src/storage_probe.cpp" "$root/src/nmea.cpp" \
  "$t/test.cpp" -Wl,--wrap=fwrite,--wrap=fflush,--wrap=fsync,--wrap=fclose,--wrap=rename -o "$tmp/storage_bridge"
mkdir -p "$tmp/mount/config"
cp "$root/tests/demo_track.gpx" "$tmp/mount/config/demo.gpx"
sed 's/10.0010/bad/' "$root/tests/demo_track.gpx" > "$tmp/mount/config/bad.gpx"
"$tmp/storage_bridge"
python3 -B - "$root/tools" "$tmp/mount/logs" <<'PY'
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

tools, logs = map(Path, sys.argv[1:])
# The export gap threshold alone would join these points.
for start in (90000, 100000, 110000):
    xml = subprocess.check_output([sys.executable, "-B", tools / "export_gnss_gpx_v1.py",
                                   logs / f"gnss_{start}.bin", "--gap-ms", "5000"])
    segments = ET.fromstring(xml).findall(".//{*}trkseg")
    assert [len(seg.findall("{*}trkpt")) for seg in segments] == [1, 1]
print("PASS: clock rollback after void or expiry preserves separate V1 segments")
with tempfile.TemporaryDirectory() as folder:
    copy = Path(folder)
    for suffix in ("20000.bin", "20000_2.bin", "50000.bin", "60000.bin", "4100.part", "50.part"):
        shutil.copyfile(logs / ("gnss_" + suffix), copy / ("gnss_" + suffix))

    def snapshot():
        return {p.name: (p.read_bytes(), p.stat().st_mtime_ns) for p in copy.iterdir()}

    before = snapshot()
    scan = subprocess.run([sys.executable, "-B", tools / "audit_log_directory_v1.py",
                           copy, "--trips", "--gap-ms", "2000"], capture_output=True)
    assert scan.returncode == 1, scan
    rows = json.loads(scan.stdout)["logs"]
    ready = {row["file"]: row for row in rows if row["gpx_ready"]}
    assert list(ready) == ["gnss_20000.bin", "gnss_20000_2.bin", "gnss_50000.bin", "gnss_60000.bin"]
    assert {r["file"]: r["consultable"] for r in rows if r["status"] == "pending"} == {
        "gnss_4100.part": True, "gnss_50.part": False}
    # Select by exact filename even when two starts share the same uptime.
    for name, sizes in (("gnss_20000.bin", [3]), ("gnss_20000_2.bin", [1]),
                        ("gnss_60000.bin", [2, 2])):
        selected = ready[name]
        xml = subprocess.check_output([sys.executable, "-B", tools / "export_gnss_gpx_v1.py",
                                       copy / selected["file"], "--gap-ms", "2000"])
        segments = ET.fromstring(xml).findall(".//{*}trkseg")
        assert [len(seg.findall("{*}trkpt")) for seg in segments] == sizes
        assert (selected["segments"], selected["points"]) == (len(sizes), sum(sizes))
    assert snapshot() == before
    print("PASS: select distinct V1 trips across name collisions and preserve copied logs")

tracks = []
for start, status, meters, within, lengths in (
        (50000, "observed_only", 44.478, 4000, [4]),
        (70000, "observed_only", 44.478, 4000, [4]),
        (60000, "partial", 22.239, 2000, [2, 2]),
        (80000, "observed_only", 66.717, 4000, [5])):
    def run(script, *args):
        return subprocess.check_output([
            sys.executable, "-B", Path(sys.argv[1]) / script,
            Path(sys.argv[2]) / f"gnss_{start}.bin", "--gap-ms", "2000", *args])
    r = json.loads(run("report_gnss_coverage_v1.py", "--distance"))
    assert (r["coverage"], r["observed_distance_m"]) == (status, meters), r
    assert (r["same_segment_point_intervals_ms"], r["between_segments_ms"]) == (within, 4000 - within)
    segments = ET.fromstring(run("export_gnss_gpx_v1.py")).findall(".//{*}trkseg")
    assert len(segments) == r["segments"] == len(lengths)
    assert [len(seg.findall("{*}trkpt")) for seg in segments] == lengths
    tracks.append([point.attrib for seg in segments for point in seg.findall("{*}trkpt")])
assert tracks[0] == tracks[1] == tracks[2]
print("PASS: V1 distance and GPX agree on continuous and interrupted recordings")
PY
cmp "$root/tests/demo_track.gpx" "$tmp/mount/config/demo.gpx"
python3 -B "$t/read_gpx.py" "$tmp/storage_bridge"
for expected in evt:events gnss:gnss imu:imu; do
  prefix=${expected%:*}; type=${expected#*:}
  python3 -B "$root/tools/validate_log_v1.py" "$tmp/mount/logs/${prefix}_10.bin" > "$tmp/info.json"
  python3 -B - "$tmp/info.json" "$type" <<'PY'
import json
import sys
with open(sys.argv[1], encoding="utf-8") as file:
    info = json.load(file)
assert (info["type"], info["records"], info["start_ms"], info["end_ms"]) == (sys.argv[2], 1, 10, 15)
PY
done
python3 -B "$root/tools/validate_log_v1.py" "$tmp/mount/logs/evt_25.bin" > "$tmp/probe.json"
python3 -B - "$tmp/probe.json" "$tmp/mount/logs/evt_25.bin" <<'PYPROBE'
import json
from pathlib import Path
import struct
import sys
info = json.loads(Path(sys.argv[1]).read_text())
assert (info["type"], info["records"], info["start_ms"], info["end_ms"]) == ("events", 1, 25, 26)
data = Path(sys.argv[2]).read_bytes()
assert struct.unpack("<IHHI", data[24:]) == (26, 0x7F01, 0, 0x54455354)
PYPROBE
python3 -B "$root"/tools/validate_log_v1.py "$tmp/mount/logs/gnss_51.bin" > "$tmp/next-gnss.json"
python3 -B "$root"/tools/validate_log_v1.py "$tmp/mount/logs/evt_50.bin" > "$tmp/continued-events.json"
python3 -B - "$tmp/next-gnss.json" "$tmp/continued-events.json" <<'PYRECOVERY'
import json
import sys
for path, expected in zip(sys.argv[1:], [("gnss", 1, 51, 52), ("events", 2, 50, 52)]):
    with open(path, encoding="utf-8") as file:
        info = json.load(file)
    assert (info["type"], info["records"], info["start_ms"], info["end_ms"]) == expected
PYRECOVERY
python3 -B "$root/tools/validate_log_v1.py" "$tmp/mount/logs/evt_72.bin" > "$tmp/recovered-final-flush.json"
python3 -B - "$tmp/recovered-final-flush.json" <<'PYFINAL'
import json
import sys
with open(sys.argv[1], encoding="utf-8") as file:
    info = json.load(file)
assert (info["type"], info["records"], info["start_ms"], info["end_ms"]) == ("events", 1, 72, 73)
PYFINAL
cp "$tmp/mount/logs/evt_25.bin" "$tmp/valid-bytes.part"
if python3 -B "$root/tools/validate_log_v1.py" "$tmp/valid-bytes.part" > "$tmp/pending.out" 2> "$tmp/pending.err"; then
  echo "pending recording incorrectly accepted" >&2
  exit 1
fi
grep -q 'not published' "$tmp/pending.err"
printf '%s\n' 'PASS: Storage mount, collision protection, pending files, flush/close/rename failures and validated final logs'
python3 -B "$root/tools/export_gnss_log_v1.py" "$tmp/mount/logs/gnss_10.bin" > "$tmp/gnss.csv"
printf 'uptime_ms,fix_quality,latitude_deg,longitude_deg,speed_kmh,satellites\n12,1,-12.3456789,179.0000000,12.5,8\n' > "$tmp/expected.csv"
diff -u "$tmp/expected.csv" "$tmp/gnss.csv"
if python3 -B "$root/tools/export_gnss_log_v1.py" "$tmp/mount/logs/gnss_50.part" > "$tmp/bad.csv" 2> "$tmp/bad.err"; then
  echo 'unfinished GNSS export incorrectly succeeded' >&2
  exit 1
fi
test ! -s "$tmp/bad.csv"
python3 -B "$root/tools/export_gnss_log_v1.py" "$tmp/mount/logs/gnss_100.bin" > "$tmp/snapshot.csv"
printf 'uptime_ms,fix_quality,latitude_deg,longitude_deg,speed_kmh,satellites\n100,2,-12.0000000,179.0000000,37.0,8\n' > "$tmp/snapshot.expected"
diff -u "$tmp/snapshot.expected" "$tmp/snapshot.csv"
python3 -B "$root/tools/validate_log_v1.py" "$tmp/mount/logs/imu_61.bin" > "$tmp/next-imu.json"
python3 -B "$root/tools/validate_log_v1.py" "$tmp/mount/logs/evt_60.bin" > "$tmp/ongoing-event.json"
python3 -B - "$tmp/next-imu.json" "$tmp/ongoing-event.json" <<'PYAPPEND'
import json
import sys
for path, expected in zip(sys.argv[1:], [("imu", 1, 61, 62), ("events", 2, 60, 62)]):
    with open(path, encoding="utf-8") as file:
        info = json.load(file)
    assert (info["type"], info["records"], info["start_ms"], info["end_ms"]) == expected
PYAPPEND
python3 -B "$root/tools/validate_log_v1.py" "$tmp/mount/logs/imu_81.bin" > "$tmp/media-sync-imu.json"
python3 -B "$root/tools/validate_log_v1.py" "$tmp/mount/logs/evt_80.bin" > "$tmp/media-sync-events.json"
python3 -B - "$tmp/media-sync-imu.json" "$tmp/media-sync-events.json" <<'PYMEDIASYNC'
import json
import sys
for path, expected in zip(sys.argv[1:], [("imu", 1, 81, 82), ("events", 2, 80, 82)]):
    with open(path, encoding="utf-8") as file:
        info = json.load(file)
    assert (info["type"], info["records"], info["start_ms"], info["end_ms"]) == expected
PYMEDIASYNC
python3 -B "$root/tools/export_gnss_log_v1.py" "$tmp/mount/logs/gnss_8000.bin" > "$tmp/trip.csv"
printf 'uptime_ms,fix_quality,latitude_deg,longitude_deg,speed_kmh,satellites\n8010,1,-12.0000000,179.0000000,0.0,9\n9000,1,-12.0000000,179.0000000,18.5,9\n' > "$tmp/trip.expected"
diff -u "$tmp/trip.expected" "$tmp/trip.csv"
python3 -B "$root/tools/export_gnss_log_v1.py" "$tmp/mount/logs/gnss_14000.bin" > "$tmp/buffered-trip.csv"
printf 'uptime_ms,fix_quality,latitude_deg,longitude_deg,speed_kmh,satellites\n14010,1,-12.0000000,179.0000000,1.9,9\n14020,1,-12.0000000,179.0000000,3.7,9\n' > "$tmp/buffered-trip.expected"
diff -u "$tmp/buffered-trip.expected" "$tmp/buffered-trip.csv"

python3 -B "$root/tools/export_gnss_log_v1.py" "$tmp/mount/logs/gnss_20000.bin" > "$tmp/async.csv"
printf '%s\n' 'uptime_ms,fix_quality,latitude_deg,longitude_deg,speed_kmh,satellites' \
  '20001,1,-12.0000000,179.0000000,1.9,9' '20002,1,-12.0000000,179.0000000,3.7,9' \
  '20003,1,-12.0000000,179.0000000,5.6,9' > "$tmp/async.expected"
diff -u "$tmp/async.expected" "$tmp/async.csv"
python3 -B "$root/tools/export_gnss_log_v1.py" "$tmp/mount/logs/gnss_20000_2.bin" > "$tmp/restart.csv"
printf '%s\n' 'uptime_ms,fix_quality,latitude_deg,longitude_deg,speed_kmh,satellites' \
  '20001,1,-12.0000000,179.0000000,38.9,9' > "$tmp/restart.expected"
diff -u "$tmp/restart.expected" "$tmp/restart.csv"
python3 -B "$root/tools/validate_log_v1.py" "$tmp/mount/logs/gnss_20000_2.bin" > "$tmp/restarted.json"
python3 -B - "$tmp/restarted.json" <<'PYRESTART'
import json
import sys
with open(sys.argv[1]) as file:
    report = json.load(file)
assert (report["start_ms"], report["end_ms"], report["records"]) == (20000, 20002, 1)
PYRESTART

printf '%s\n' 'PASS: GNSS acquisition and STOP during blocked SD append, bounded queue, finalization and write failure recovery'

python3 -B "$root/tools/audit_log_directory_v1.py" "$tmp/mount/logs" > "$tmp/audit.json" && status=0 || status=$?
test "$status" -eq 1
python3 -B - "$tmp/audit.json" <<'PYAUDIT'
import json
import sys
with open(sys.argv[1]) as file:
    report = json.load(file)
logs = {entry["file"]: entry for entry in report["logs"]}
assert logs["gnss_20000_2.bin"] == {
    "file": "gnss_20000_2.bin", "status": "valid", "type": "gnss", "records": 1}
assert logs["gnss_20000.bin"]["records"] == 3
assert logs["gnss_20000_1.part"]["status"] == "pending"
assert logs["gnss_21000.part"]["status"] == "pending"
assert logs["evt_35.bin"]["status"] == "invalid"
PYAUDIT
# Inspect copies, never the active mock mount. A failed publish may leave
# a complete payload, while a write failure leaves no certified recording.
mkdir "$tmp/part-copies"
for id in 4100 50; do
  cp "$tmp/mount/logs/gnss_$id.part" "$tmp/part-copies/"
done
python3 -B "$root/tools/inspect_pending_log_v1.py" \
  --copied-part "$tmp/part-copies/gnss_4100.part" > "$tmp/intact.json"
status=0
python3 -B "$root/tools/inspect_pending_log_v1.py" \
  --copied-part "$tmp/part-copies/gnss_50.part" > "$tmp/unintact.json" || status=$?
test "$status" -eq 1
python3 -B - "$tmp/intact.json" "$tmp/unintact.json" <<'PY'
import json
from pathlib import Path
import sys
intact, damaged = (json.loads(Path(p).read_text()) for p in sys.argv[1:])
assert intact == dict(file="gnss_4100.part", published=False,
                      status="intact_unpublished", type="gnss", records=1)
assert damaged["status"] == "invalid" and damaged["published"] is False
PY
python3 -B - "$root" "$tmp/part-copies" <<'PYPOINTS'
import json, subprocess, sys
from pathlib import Path

tools = Path(sys.argv[1]) / "tools"
copies = Path(sys.argv[2])
def points(path, expected):
    cmd = [sys.executable, "-B", tools / "inspect_pending_log_v1.py",
           "--copied-part", path, "--gnss-points", "--gap-ms", "5000"]
    result = subprocess.run(cmd, capture_output=True)
    assert result.returncode == expected, result
    summary, *rows = map(json.loads, result.stdout.splitlines())
    assert summary["incomplete"] and not summary["published"] and not summary["gpx_ready"]
    assert summary["points"] == len(rows)
    return summary, rows

failed = copies / "gnss_50.part"
summary, rows = points(failed, 1)
assert not rows and summary["verified_records"] == 0 and summary["stop"]
assert summary["excluded_bytes"] == failed.stat().st_size
source = copies / "gnss_4100.part"
summary, rows = points(source, 0)
assert summary["verified_records"] == 1 and summary["excluded_bytes"] == 0
assert rows == [dict(incomplete=True, record=1, segment=1, offset_ms=0,
                     latitude_deg="-12.0000000", longitude_deg="179.0000000")], rows
raw = source.read_bytes()
extra = copies / "gnss_4101.part"
extra.write_bytes(raw + b"tail")
summary, recovered = points(extra, 0)
assert rows == recovered and summary["excluded_bytes"] == 4
assert summary["stop"] == "undeclared trailing bytes"
for i, bad in enumerate((raw[:-1], raw[:-1] + bytes([raw[-1] ^ 1]) + raw)):
    path = copies / f"gnss_{4200+i}.part"
    path.write_bytes(bad)
    summary, rows = points(path, 1)
    assert not rows and summary["excluded_bytes"] == len(bad)
    assert ("truncated" if i == 0 else "CRC32") in summary["stop"]
    assert path.read_bytes() == bad
print("PASS: copied .part points after rename failure, no guesses after flush failure or CRC loss")
PYPOINTS
test ! -e "$tmp/part-copies/gnss_4100.bin"
cmp "$tmp/mount/logs/gnss_4100.part" "$tmp/part-copies/gnss_4100.part"
cmp "$tmp/mount/logs/gnss_50.part" "$tmp/part-copies/gnss_50.part"
python3 -B "$root/tools/export_gnss_log_v1.py" "$tmp/mount/logs/gnss_25000.bin" > "$tmp/ordered-break.csv"
python3 -B - "$tmp/ordered-break.csv" <<'PYBREAK'
import csv
import sys
with open(sys.argv[1], newline="") as file:
    rows = list(csv.DictReader(file))
assert [(r["uptime_ms"], r["fix_quality"]) for r in rows] == [
    ("25002", "1"), ("25003", "1"), ("25004", "0"), ("25007", "1"), ("25008", "1"),
], rows
assert all(not rows[2][k] for k in ("latitude_deg", "longitude_deg", "speed_kmh")), rows
PYBREAK
python3 -B "$root/tools/export_gnss_log_v1.py" "$tmp/mount/logs/gnss_26000.bin" > "$tmp/same-tick-break.csv"
python3 -B "$root/tools/export_gnss_log_v1.py" "$tmp/mount/logs/gnss_27000.bin" > "$tmp/delayed-gga.csv"
python3 -B - "$tmp/same-tick-break.csv" "$tmp/delayed-gga.csv" <<'PYSAMETICK'
import csv
import sys
with open(sys.argv[1], newline="") as file:
    rows = list(csv.DictReader(file))
assert [(r["uptime_ms"], r["fix_quality"]) for r in rows] == [
    ("26001", "1"), ("26002", "0"), ("26004", "1"),
], rows
with open(sys.argv[2], newline="") as file:
    rows = list(csv.DictReader(file))
assert [(r["uptime_ms"], r["fix_quality"]) for r in rows] == [
    ("27001", "1"), ("27002", "0"), ("27005", "1"),
], rows
PYSAMETICK
