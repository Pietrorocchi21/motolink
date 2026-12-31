"""One unedited stream from simulated n16r8-nav app_main."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys

root = Path(sys.argv[1])
source = root / "summary.usb"
cmd = [sys.executable, "-B", "tools/bench_manifest.py", "n16r8-nav", "b"*40,
       root / "memory.json", "--usb-cycle"]


def check(path, code, *extra):
    before = path.read_bytes()
    run = subprocess.run(cmd + [path, *extra], capture_output=True)
    assert run.returncode == code, run
    assert before == path.read_bytes() and b"boot_id" not in run.stdout
    report = json.loads(run.stdout)
    assert report["manifest_sha256"] == hashlib.sha256((root / "memory.json").read_bytes()).hexdigest()
    assert report["capture_sha256"] == hashlib.sha256(before).hexdigest()
    assert report["checks"]["iphone_receipt"] == "unknown" and not report["physical_source_verified"]
    return report


assert "simulated UART delay 250 ms" in (root / "summary.events").read_text()
# These extra queries arrive in the same RX batch as each selected group.
probe = (root / "age.usb").read_bytes().splitlines()
assert probe[:8] + probe[11:26] + probe[29:] == source.read_bytes().splitlines()
sample, health, modules = map(json.loads, probe[8:11])
assert sample == {"valid": False}
assert health == {"imu_sample": "stale", "last_poll_age_ms": 250}
assert modules["bench_modules"]["imu"] == "no_fresh_sample"
sample, health, modules = map(json.loads, probe[26:29])
assert sample["valid"] and health == {"imu_sample": "fresh", "last_poll_age_ms": 0}
assert modules["bench_modules"]["imu"] == "fresh"
positive = check(source, 0)
assert positive["zero_minimum"] and positive["memory_drop_bytes"]["min_free_internal_heap_bytes"] == 22222
assert positive["gatt_accepts"]["offline"] == 0
rows = source.read_bytes().splitlines()
# Compare all four complete counter groups to the unblocked individual commands.
baseline = (root / "first.cycle").read_bytes().splitlines()
groups = [baseline[i+1:i+5] for i, line in enumerate(baseline)
          if b"elf_sha256" in line and i and b"boot_id" in baseline[i-1]]
assert groups == [rows[i:i+4] for i in (2, 10, 17, 25)]
original = rows.copy()
bad = root / "mixed.usb"
bad.write_bytes(b"\n".join(rows[:-1]))
assert set(check(bad, 1)["checks"].values()) == {"unknown"}
# Lose the last poll row of group one, keeping the next three groups intact.
assert json.loads(rows[2]) == json.loads(rows[5])
bad.write_bytes(b"\n".join(rows[:5] + rows[6:]))
assert set(check(bad, 1)["checks"].values()) == {"unknown"}
# Model one immediate FIFO write with no drain, followed by the next
# synchronous reply. Neither a missing group nor a prefix is evidence.
group = b"\n".join(rows[2:6]) + b"\n"
assert len(group) > 128
for room in (0, 128):
    bad.write_bytes(b"\n".join(rows[:2]) + b"\n" + group[:room] + b"\n".join(rows[6:]))
    assert subprocess.run(cmd + [bad], capture_output=True).returncode in (1, 2)
marker = json.loads(rows[-1])
marker["boot_id"] = "e"*32 if marker["boot_id"] != "e"*32 else "d"*32
rows[-1] = json.dumps(marker).encode()
bad.write_bytes(b"\n".join(rows))
mixed = check(bad, 1)["checks"]
assert mixed["boot"] == "failed" and mixed["gatt_reconnect"] == "unknown"
original[1] = json.dumps({"elf_sha256": "f"*64}).encode()
bad.write_bytes(b"\n".join(original))
wrong = check(bad, 1)["checks"]
assert wrong["build"] == "failed" and wrong["imu_valid_progress"] == "unknown"
print("PASS: single USB capture, interrupted and mixed-boot rejection")

# Synthetic phone-format values cannot certify their physical source.
def values(path, start):
    path.write_text("\n".join(struct.pack("<I7h", start + 1000*i, i, 0, 1000, 0, 0, 0, 2400).hex()
                              for i in range(2)))


early, late = root / "summary-before.hex", root / "summary-after.hex"
args = ["--phone-values", early, late]
values(early, 25000)
values(late, 90000)
failed = check(source, 1, *args)
assert not failed["phone_values"]["consistent"] and failed["checks"] == positive["checks"]
assert failed["reason"] == "after: phone values inconsistent with cycle (outside USB interval)"
values(late, 35000)
values(early, 1)
assert check(source, 1, *args)["reason"].startswith("before:")
values(early, 25000)
paired = check(source, 0, *args)
assert paired["phone_values"] == dict(consistent=True, source_verified=False,
                                      timing_checked=True, packets=[2, 2])
assert paired["gatt_accepts"] == positive["gatt_accepts"]

# Keep the actual app_main counters but splice in a second group only 1 ms
# after the first. Several poll attempts cannot fit between those markers.
fast = [json.loads(line) for line in source.read_bytes().splitlines()]
assert fast[10]["attempts"] - fast[2]["attempts"] > 1
for index in (8, 14):
    fast[index]["uptime_ms"] = fast[7]["uptime_ms"] + 1
bad.write_text("\n".join(map(json.dumps, fast)))
impossible = check(bad, 1)
assert impossible["checks"]["gatt_reconnect"] == "unknown"
assert impossible["checks"]["memory_readings"] == "verified"
assert impossible["reason"] == "IMU attempts exceed USB time window"
print("PASS: impossible poll count cannot confirm a GATT reconnection")
