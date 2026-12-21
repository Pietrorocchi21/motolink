"""Observe app_main while the simulated card mount is held across four samples."""
import csv
import io
import json
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])
for case in ("slow", "missing"):
    rows = [json.loads(line) for line in (root / (case + ".cold")).read_text().splitlines()]
    events = (root / (case + ".events")).read_text().splitlines()
    before = events[:events.index("mount released")]
    assert "button poll 2" in before
    assert [e for e in before if e.startswith("GATT ")] == [
        f"GATT accepted {i * 1000}" for i in range(1, 5)]
    assert "GATT accepted 5000" in events
    pending = {"recorder_ready": False, "reason": "sd_mounting"}
    assert rows[:2] == [pending, {"error": "sd_mounting"}]
    assert rows[3] == pending
    assert [(r["fix_state"], r["rmc_accepted"]) for r in rows if "fix_state" in r] == [
        ("current", 1), ("current", 3)]
    logs = root / (case + "-logs")
    if case == "missing":
        absent = {"recorder_ready": False, "reason": "sd_not_mounted"}
        assert rows[5:] == [absent, absent, {"error": "sd_not_mounted"},
                            {"error": "gnss_trip_not_accepting_stop"}]
        assert not list(logs.glob("gnss_*"))
        continue
    # Ready twice before a second explicit START. No request survived the mount.
    assert rows[5:] == [{"recorder_ready": True}, {"recorder_ready": True},
                        {"gnss_trip": "waiting_for_new_fix"}, {"gnss_trip": "draining"},
                        {"gnss_trip": "saved", "file": "gnss_6000.bin", "dropped": 0}]
    trip = logs / "gnss_6000.bin"
    assert list(logs.glob("gnss_*")) == [trip]
    data = subprocess.check_output([sys.executable, "-B", "tools/export_gnss_log_v1.py", trip], text=True)
    assert [int(p["uptime_ms"]) for p in csv.DictReader(io.StringIO(data))] == [7000]  # UART fixture ends at tick 8.
print("PASS: pending and failed SD mount, GNSS/button/GATT continuity and explicit fresh V1 start")
