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
    if mode == "stack":
        env["FAIL_ONCE"] = "1"
    run = subprocess.run([root / "soak", "trip-overflow"], env=env,
                         capture_output=True, text=True, timeout=15, check=True)
    actual = run.stderr.splitlines()
    for prefix in ("DEMO ", "paused "):
        assert [s for s in actual if s.startswith(prefix)] == [
            s for s in reference if s.startswith(prefix)]
    offline = {3, 4, 31, 32, 59, 60, 87, 88}
    expected = [f"GATT accepted {i*1000}" for i in range(1, 120) if i not in offline | blocked]
    if mode == "stack":
        expected[expected.index("GATT accepted 45000")] = "GATT rejected 45000"
    assert [s for s in actual if s.startswith("GATT ")] == expected
    accepted = [s for s in expected if s.startswith("GATT accepted ")]
    # USB reads IMU_STATS before the last two accepted polls.
    rows = [json.loads(s) for s in run.stdout.splitlines()]
    assert {"valid_samples": 117, "gyro_range_drops": 0, "notify_queued": len(accepted) - 2} in rows
    assert {"gnss_trip": "saved", "file": "gnss_0.bin", "dropped": 0} in rows
    assert (logs / "gnss_0.bin").read_bytes() == (root / "soak-logs/gnss_0.bin").read_bytes()
    logs.rename(root / ("busy-" + mode))
    print("PASS: GATT", mode, len(accepted), "fresh simulated API accepts, identical frames and V1")


exercise("resume", set(range(6, 13)) | set(range(49, 55)))
exercise("disconnect", {29, 30, 33, 34, 35})
exercise("revoke", set(range(49, 55)))
exercise("stack", set())
