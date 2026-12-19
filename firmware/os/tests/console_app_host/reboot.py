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

# Restart with uptime zero and no receiver time. The first trip stops at tick 20.
# Use a different length from the interrupted 120-tick run to detect stale data.
rows = boot(BOOT_START="1", SD_SPACE="normal")
assert rows[0] == {"gnss_time": "unavailable"}
start_stop = [{"gnss_trip": "waiting_for_new_fix"}, {"gnss_trip": "draining"}]
expected = []
for name, control in (("gnss_0_4.bin", root / "space-rename/gnss_0_1.part"),
                      ("gnss_38000.bin", root / "full-logs/gnss_38000.bin")):
    expected.extend(start_stop)
    expected.append({"gnss_trip": "saved", "file": name, "dropped": 0})
    old[name] = control.read_bytes()
assert [r for r in rows if "gnss_trip" in r or "error" in r] == expected, rows
assert snapshot() == old
print("PASS: explicit start before GNSS time, four occupied names and two independent trips")

# Fill the remaining candidates with mixed finalized and interrupted trips.
for suffix in range(5, 16):
    extension, content = ("part", old["gnss_0_1.part"]) if suffix % 2 else ("bin", prior)
    path = logs / f"gnss_0_{suffix}.{extension}"
    with path.open("xb") as output:
        output.write(content)
old = snapshot()
rows = boot(BOOT_START="1", SD_SPACE="normal")
assert [r for r in rows if "gnss_trip" in r or "error" in r] == [
    start_stop[0], {"error": "gnss_trip_write_failed"},
    {"error": "gnss_trip_not_accepting_stop"}, *start_stop,
    {"gnss_trip": "saved", "file": "gnss_38000_1.bin", "dropped": 0}], rows
old["gnss_38000_1.bin"] = old["gnss_38000.bin"]
assert snapshot() == old
print("PASS: all 16 names occupied, USB failure, no overwrite, explicit restart")
