"""One simulated app_main clock, including RMC V and GATT reconnection."""
import json
from pathlib import Path
import sys
from gnss_log_timeline import MAX_FORWARD_MS, timeline, validated_gnss

root = Path(sys.argv[1])
usb = [json.loads(line) for line in (root / "time.usb").read_text().splitlines()]
events = (root / "time.events").read_text().splitlines()
accepted = {int(s.split()[-1]) for s in events if s.startswith("GATT accepted ")}
with (root / "time-logs/gnss_0.bin").open("rb") as source, validated_gnss(source) as (info, raw):
    assert info["start_ms"] == 0 and info["end_ms"] == 109000
    fixes = {ms: point is not None for ms, _, point, _ in timeline(info, raw, MAX_FORWARD_MS)}
assert usb[-2] == dict(gnss_trip="saved", dropped=0, file="gnss_0.bin"), usb[-5:]
assert len({r["boot_id"] for r in usb if "boot_id" in r}) == 1
times = {}
for i, row in enumerate(usb):
    if "imu_sample" not in row:
        continue
    tick = usb[i-1]["uptime_ms"]
    assert tick == usb[i+2]["uptime_ms"]
    # Commands precede this loop's poll. One-second host steps make the old poll stale.
    assert row == {"imu_sample": "stale", "last_poll_age_ms": 1000}, row
    times[tick] = usb[i+1]

# A logged fix during disconnection, then a fresh accepted sample after resubscription.
assert fixes[31000] and not ({31000, 32000} & accepted)
assert fixes[33000] and 33000 in accepted
assert times[49000] == times[50000] == dict(gnss_time="receiver_reported",
                                           date_ddmmyy="131226", time_of_day_ms=36949000)
assert fixes[49000] and 50000 not in fixes
assert not fixes[51000] and times[51000] == times[56000] == {"gnss_time": "unavailable"}
assert all(ms in accepted for ms in range(51000, 59000, 1000))
assert not any(51000 < ms < 59000 for ms in fixes)
assert fixes[59000] and not ({59000, 60000} & accepted) and 61000 in accepted
assert times[59000]["time_of_day_ms"] == 36959000
print("PASS: V1 fix during BLE gap, GATT through GNSS loss, repeated receiver time without new fix")

import subprocess


def assess(rows, expected):
    capture = root / "timing.jsonl"
    capture.write_text("\n".join(map(json.dumps, rows)))
    result = subprocess.run([sys.executable, "-B", "tools/check_trip_timing.py", capture,
                             root / "time-logs/gnss_0.bin"], capture_output=True, text=True)
    report = json.loads(result.stdout)
    assert report["result"] == expected, report
    assert result.returncode == int(expected == "inconclusive")
    return report


report = assess(usb, "compatible_windows")
assert not report["v1_boot_verified"] and not report["physical_sync_verified"]
assert {p["poll_min_ms"]: p["v1_at_poll"] for p in report["polls"]}[49000] == "fix"
assert report["polls"][-2]["v1_at_poll"] == "no_record"
for index, change in [(3, dict(boot_id="a"*32)), (-1, dict(boot_id=None)),
                      (4, dict(last_poll_age_ms=None)), (0, dict(uptime_ms=1))]:
    altered = list(usb)
    altered[index] = dict(usb[index], **change)
    assess(altered, "inconclusive")
assess(usb[:-1], "inconclusive")
assess([dict(row, boot_id=None) if "boot_id" in row else row for row in usb], "inconclusive")
wide = list(usb)
wide[6] = dict(usb[6], uptime_ms=usb[6]["uptime_ms"]+1)
assert assess(wide, "compatible_windows")["polls"][0]["v1_at_poll"] == "indeterminate"
print("PASS: boot-bound USB poll windows, ambiguous or missing references fail closed")
