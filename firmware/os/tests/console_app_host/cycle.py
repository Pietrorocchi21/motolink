"""Two simulated boots, with real firmware counters around a fake GATT reconnect."""
import json
from pathlib import Path
import struct
import subprocess
import sys

root = Path(sys.argv[1])


def groups(case):
    rows = (root / (case + ".cycle")).read_text().splitlines()
    result = [rows[i-1:i+6] for i, row in enumerate(rows) if "IMU" not in row and
              "elf_sha256" in row and "boot_id" in rows[i-1]]
    assert len(result) == 4
    return result


first, second = groups("first"), groups("second")
assert first[0][1] == second[0][1]
files = [root / f"phase-{i}" for i in range(4)]
manifest = root / "memory.json"
cmd = [sys.executable, "-B", "tools/bench_manifest.py", "n16r8-nav", "b"*40,
       manifest, "--imu-cycle", *files]


def run(parts, *extra, error=None):
    for path, rows in zip(files, parts):
        path.write_text("\n".join(rows))
    result = subprocess.run(cmd + list(extra), text=True, capture_output=True)
    if error:
        assert result.returncode == 2 and error in result.stderr and not result.stdout, result
        return
    assert result.returncode == 0, result.stderr
    return json.loads(result.stdout)["imu"]


report = run(first)
assert report["boot_verified"] and report["reconnect_pattern"], report
assert report["valid_samples_progress"] and report["gatt_accepts"]["offline"] == 0
assert report["iphone_receipt"] == "unverified" and report["phone_values"] == "absent"
run(first[:2] + second[2:], error="mixed boot")
run(first[:3] + [first[3][:-1] + second[3][-1:]], error="mixed boot")
legacy = run([g[1:-1] for g in first])
assert legacy["reconnect_pattern"] is None and legacy["boot_evidence"] == "legacy"
phone = [root / "early.hex", root / "late.hex"]
for path, start in zip(phone, (25000, 35000)):
    path.write_text("\n".join(struct.pack("<I7h", start + 1000*i, i, 0, 1000, 0, 0, 0, 2400).hex()
                              for i in range(2)))
result = run(first, "--phone-values", *phone)
assert result["phone_values"]["timing_checked"] and result["iphone_receipt"] == "unverified"
assert not result["phone_values"]["source_verified"]
phone[1].write_text("\n".join(struct.pack("<I7h", 90000+i, i, 0, 1000, 0, 0, 0, 2400).hex()
                             for i in range(2)))
run(first, "--phone-values", *phone, error="inconsistent with cycle")
print("PASS: integrated GATT reconnect, reboot rejection, synthetic hex cannot certify phone receipt")
