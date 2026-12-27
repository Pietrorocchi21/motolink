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
    assert len(rx) == len(states) == 6
    assert all(set(r) == {"uart_started", "rx_bytes", "discarded_bytes", "read_errors", "rmc_void"}
               and not r["discarded_bytes"] and not r["read_errors"] for r in rx)
    assert dict(valid_samples=11, gyro_range_drops=0, notify_queued=11) in rows
    events = (root / (case + ".events")).read_text().splitlines()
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
