"""Observe app_main while the simulated card mount is held across four samples."""
import csv
import io
import json
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])

def rejected(row, reason):
    result = subprocess.run([sys.executable, "-B", "tools/check_trip_usb.py"],
                            input=json.dumps(row), text=True, capture_output=True)
    assert result.returncode == 1 and not result.stdout and reason in result.stderr, result.stderr


for case in ("slow", "missing", "finalize"):
    rows = [json.loads(line) for line in (root / (case + ".cold")).read_text().splitlines()]
    modules = [r["bench_modules"] for r in rows if "bench_modules" in r]
    rows = [r for r in rows if "bench_modules" not in r]
    end = "mount_failed" if case == "missing" else "mounted"
    assert [m["sd"] for m in modules] == ["mounting", "mounting", end, end], modules
    assert modules[0]["imu"] == "no_fresh_sample"
    assert modules[0]["gnss"] == "uart_no_current_fix"
    assert modules[1]["gnss"] == modules[-1]["gnss"] == "current"
    assert all(m["ble"] == "connected" for m in modules)
    events = (root / (case + ".events")).read_text().splitlines()
    before = events[:events.index("mount released")]
    assert "button poll 2" in before
    assert [e for e in before if e.startswith("GATT ")] == [
        f"GATT accepted {i * 1000}" for i in range(1, 5)]
    assert "GATT accepted 5000" in events
    pending = {"recorder_ready": False, "reason": "sd_mounting"}
    assert rows[:2] == [pending, {"error": "sd_mounting"}]
    rejected(rows[1], "SD mount in progress")
    outcome = {"slow": "saved", "missing": "idle", "finalize": "failed"}[case]
    assert rows[2] == {"trip_badge": "idle"}
    assert rows[9] == {"trip_badge": "idle" if case == "missing" else "waiting"}
    ready = ({"recorder_ready": False, "reason": "sd_not_mounted"}
             if case == "missing" else {"recorder_ready": True})
    # Availability and the last trip outcome are independent, even after 8 s.
    assert rows[-4:] == [ready, {"trip_badge": outcome}] * 2
    rows = [r for r in rows[:-4] if "trip_badge" not in r]
    assert rows[3] == pending
    assert [(r["fix_state"], r["rmc_accepted"]) for r in rows if "fix_state" in r] == [
        ("current", 1), ("current", 3)]
    logs = root / (case + "-logs")
    if case == "missing":
        absent = {"recorder_ready": False, "reason": "sd_not_mounted"}
        assert rows[5:] == [absent, absent, {"error": "sd_not_mounted"},
                            {"error": "gnss_trip_not_accepting_stop"}]
        rejected(rows[7], "SD not mounted")
        assert not list(logs.glob("gnss_*"))
        continue
    # Ready twice before a second explicit START. No request survived the mount.
    assert rows[5:-1] == [ready, ready, {"gnss_trip": "waiting_for_new_fix"}, {"gnss_trip": "draining"}]
    if case == "finalize":
        assert rows[-1] == {"error": "gnss_trip_write_failed"}
        rejected(rows[-1], "SD write or finalization failed")
        assert not list(logs.glob("*.bin"))
        continue
    assert rows[-1] == {"gnss_trip": "saved", "file": "gnss_6000.bin", "dropped": 0}
    trip = logs / "gnss_6000.bin"
    assert list(logs.glob("gnss_*")) == [trip]
    data = subprocess.check_output([sys.executable, "-B", "tools/export_gnss_log_v1.py", trip], text=True)
    assert [int(p["uptime_ms"]) for p in csv.DictReader(io.StringIO(data))] == [7000]  # UART fixture ends at tick 8.
print("PASS: pending and failed SD mount, GNSS/button/GATT continuity and explicit fresh V1 start")
