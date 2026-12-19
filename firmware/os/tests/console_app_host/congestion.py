"""Compare simulated GATT API calls with the ordinary app_main trace."""
import json
import os
from pathlib import Path
import subprocess
import sys

root, logs = map(Path, sys.argv[1:])
reference = (root / "soak.events").read_text().splitlines()


def exercise(mode, blocked):
    env = dict(os.environ, SOAK="1", MAX_GPX="1", VERTEX_FIX="1",
               RECONNECT_GATT="1", GATT_BUSY=mode)
    run = subprocess.run([root / "soak", "trip-overflow"], env=env,
                         capture_output=True, text=True, timeout=15, check=True)
    actual = run.stderr.splitlines()
    for prefix in ("DEMO ", "paused "):
        assert [s for s in actual if s.startswith(prefix)] == [
            s for s in reference if s.startswith(prefix)]
    offline = {3, 4, 31, 32, 59, 60, 87, 88}
    expected = [f"GATT accepted {i*1000}" for i in range(1, 120) if i not in offline | blocked]
    assert [s for s in actual if s.startswith("GATT ")] == expected
    rows = [json.loads(s) for s in run.stdout.splitlines()]
    assert {"valid_samples": 117, "gyro_range_drops": 0, "notify_queued": len(expected)-2} in rows
    assert {"gnss_trip": "saved", "file": "gnss_0.bin", "dropped": 0} in rows
    assert (logs / "gnss_0.bin").read_bytes() == (root / "soak-logs/gnss_0.bin").read_bytes()
    logs.rename(root / ("busy-" + mode))
    print("PASS: congestion", mode, len(expected), "fresh simulated API accepts, identical frames and V1")


exercise("resume", set(range(6, 13)) | set(range(49, 55)))
exercise("disconnect", {29, 30, 33, 34, 35})
exercise("revoke", set(range(49, 55)))
