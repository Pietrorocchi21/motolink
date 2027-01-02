"""USB evidence from simulated UART1 startup and subsequent NMEA input."""
import csv
import io
import json
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])
for case in ("unavailable", "recovery"):
    rows = [json.loads(line) for line in (root / (case + ".rx")).read_text().splitlines()]
    gps = [r["bench_modules"]["gnss"] for r in rows if "bench_modules" in r]
    assert gps == (["init_failed"] * 6 if case == "unavailable" else
                   ["uart_no_current_fix"] * 5 + ["current"]), gps
    rx = [r for r in rows if "uart_started" in r]
    states = [r for r in rows if "fix_state" in r]
    quality = [r for r in rows if "gga" in r]
    assert len(rx) == 6 and len(states) == len(quality) == 9
    missing = dict(gga="no_current_fix", quality=None, satellites=None, hdop=None)
    if case == "unavailable":
        assert quality == [dict(missing, gga="uart_unavailable")] * 9
    else:
        assert quality == [missing] * 5 + [
            dict(gga="current", quality=1, satellites=9, hdop=1.1),
            dict(missing, gga="no_matching_gga"),
            dict(gga="current", quality=2, satellites=12, hdop=0.85),
            missing], quality
        assert [r["fix_state"] for r in states[6:]] == ["current", "current", "stale"]
    states = states[:6]
    assert all(set(r) == {"uart_started", "rx_bytes", "discarded_bytes", "read_errors", "rmc_void"}
               and not r["discarded_bytes"] and not r["read_errors"] for r in rx)
    assert dict(valid_samples=11, gyro_range_drops=0, notify_queued=11) in rows
    events = (root / (case + ".events")).read_text().splitlines()
    frames = [e for e in events if e.startswith("DEMO RGB565")]
    if case == "unavailable":
        assert frames == ["DEMO RGB565 arrow bef2235f"], frames  # GUIDA NON DISP.
        assert not any(e.startswith("DEMO route ") for e in events)
    else:
        assert frames[0] == "DEMO RGB565 arrow 790042e9"  # ATTESA GPS
        assert "DEMO route right 38 m" in events
    assert [e for e in events if e.startswith("GATT ")][:11] == [
        f"GATT accepted {t*1000}" for t in range(1, 12)]
    logs = root / (case + "-rx-logs")
    if case == "unavailable":
        assert all(not r["uart_started"] and not r["rx_bytes"] for r in rx)
        assert {"error": "gnss_unavailable"} in rows and not list(logs.glob("gnss_*"))
        continue
    assert all(r["uart_started"] for r in rx)
    assert [r["rx_bytes"] for r in rx] == [0, 5, 23, 60, 60, 170]
    assert [r["rmc_void"] for r in rx] == [0, 0, 0, 1, 1, 1]
    assert [s["fix_state"] for s in states] == ["no_data", "no_data", "no_fix", "no_fix", "no_fix", "current"]
    assert [s["rmc_accepted"] for s in states] == [0, 0, 0, 1, 1, 2]
    assert [s["frames_rejected"] for s in states] == [0, 0, 1, 1, 1, 1]
    assert [r["gnss_trip"] for r in rows if "gnss_trip" in r] == ["waiting_for_new_fix", "draining", "saved"]
    assert {"gnss_trip": "saved", "file": "gnss_0.bin", "dropped": 0} in rows
    data = subprocess.check_output([sys.executable, "-B", "tools/export_gnss_log_v1.py",
                                    logs / "gnss_0.bin"], text=True)
    fixes = list(csv.DictReader(io.StringIO(data)))
    assert [int(r["uptime_ms"]) for r in fixes] == [5000, 7000], fixes
print("PASS: UART1 unavailable, silence, noise, malformed RMC, void and fresh fixes with GATT and V1")

# A cached GGA for the epoch declared void must not supply recovery data.
rows = [json.loads(line) for line in (root / "pair.rx").read_text().splitlines()]
data = subprocess.check_output([sys.executable, "-B", "tools/export_gnss_log_v1.py",
                                root / "pair-logs/gnss_0.bin"], text=True)
fixes = list(csv.DictReader(io.StringIO(data)))
assert [(r["uptime_ms"], r["fix_quality"], r["satellites"]) for r in fixes] == [
    ("5000", "1", "9"), ("6000", "0", "0"), ("7000", "2", "12")], fixes
assert [r["gga"] for r in rows if "gga" in r][6:9] == [
    "no_current_fix", "no_matching_gga", "current"]
assert [r["gnss_time"] for r in rows if "gnss_time" in r] == [
    "unavailable", "unavailable", "receiver_reported"]
print("PASS: only post-void GGA details reach USB and V1")
