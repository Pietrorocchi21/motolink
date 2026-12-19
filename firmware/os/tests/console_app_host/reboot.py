"""Terminate app_main at publication boundaries, then boot on the same host files."""
import json
import os
from pathlib import Path
import subprocess
import sys

root, logs = map(Path, sys.argv[1:])
reference = (root / "soak-logs/gnss_0.bin").read_bytes()
prior = (root / "full-logs/gnss_0.bin").read_bytes()


def boot(code=0, **flags):
    env = dict(os.environ, SOAK="1", MAX_GPX="1", VERTEX_FIX="1", RECONNECT_GATT="1", **flags)
    run = subprocess.run([root / "soak", "trip-overflow"], env=env, capture_output=True, timeout=15)
    assert run.returncode == code, run.stderr[-500:]
    return [json.loads(line) for line in run.stdout.splitlines()]


def snapshot():
    return {p.name: p.read_bytes() for p in logs.iterdir()}


logs.mkdir()
(logs / "gnss_0.bin").write_bytes(prior)
for i, phase in enumerate(("header", "before", "after"), 1):
    old = snapshot()
    rows = boot(80 + i, SD_CUT=phase)
    assert [r["gnss_trip"] for r in rows if "gnss_trip" in r] == ["waiting_for_new_fix", "draining"]
    name = f"gnss_0_{i}." + ("bin" if phase == "after" else "part")
    data = (logs / name).read_bytes()
    if phase == "header":
        assert data[24:] == reference[24:] and data[8:24] == bytes(16)
    else:
        assert data == reference
    old[name] = data
    assert snapshot() == old
    idle = boot(BOOT_IDLE="1")
    assert idle == [{"gnss_time": "unavailable"}, {"recorder_ready": True}, {"trip_badge": "idle"}], idle
    assert snapshot() == old
    print("PASS: process restart", phase, "retains pending and published files")
