"""Synthetic console counters, no hardware."""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_bench_usb import compare


def run(values):
    return compare([json.dumps(dict(valid_samples=v, gyro_range_drops=0, notify_queued=q))
                    for v, q in values])


base = [(2, 0), (6, 3), (8, 3)]
ok = run(base + [(12, 5)])
assert ok["samples_progress"] and ok["gatt_pattern"] and ok["iphone_receipt"] == "unverified"
assert not run(base + [(12, 3)])["gatt_pattern"]
assert not run(base[:2] + [(8, 4), (12, 5)])["gatt_pattern"]
gap = run(base[:2] + [(6, 3), (12, 5)])
assert not gap["samples_progress"] and not gap["gatt_pattern"]
dropped = compare([json.dumps(dict(valid_samples=v, gyro_range_drops=d, notify_queued=q))
                   for v, d, q in [(2, 0, 0), (6, 0, 3), (8, 2, 3), (12, 2, 5)]])
assert dropped["samples_progress"] and not dropped["gatt_pattern"]
for bad in [(1, 0), (9, 6)]:
    try:
        run(base + [bad])
    except ValueError:
        continue
    raise AssertionError(bad)
