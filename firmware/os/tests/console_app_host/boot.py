"""Three independent simulated boots of the same app_main executable."""
import json
from pathlib import Path
import sys

root = Path(sys.argv[1])
baseline = [json.loads(line) for line in (root / "memory.out").read_text().splitlines()]
for case, expected in (("first", "31"*16), ("second", "42"*16), ("missing", None)):
    rows = [json.loads(line) for line in (root / (case + ".usb")).read_text().splitlines()]
    markers = [row for row in rows if "boot_id" in row]
    assert len(markers) == 6
    assert all(set(row) == {"boot_id", "uptime_ms"} and row["boot_id"] == expected
               for row in markers)
    assert [m["uptime_ms"] for m in markers] == sorted(m["uptime_ms"] for m in markers)
    assert [r for r in rows if "boot_id" not in r] == [r for r in baseline if "mac" not in r]
print("PASS: simulated boot markers stable per run, distinct across runs, null without BLE readiness")
