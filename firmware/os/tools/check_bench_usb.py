"""Compare four IMU_STATS readings in one uninterrupted boot."""
import json
import sys
from pathlib import Path

from compare_imu_snapshots import BLE_KEYS, decode


def compare(lines):
    if len(lines) != 4:
        raise ValueError("expected four IMU_STATS lines")
    rows = [decode(line, BLE_KEYS) for line in lines]
    result = {"iphone_receipt": "unverified"}
    previous = dict.fromkeys(BLE_KEYS, 0)
    for phase, row in zip(("baseline", "before", "offline", "after"), rows):
        delta = {k: row[k] - previous[k] for k in BLE_KEYS}
        if min(delta.values()) < 0 or delta["notify_queued"] + delta["gyro_range_drops"] > delta["valid_samples"]:
            raise ValueError(f"{phase}: inconsistent counters or reset")
        if phase != "baseline":
            result[phase] = delta
        previous = row
    result["samples_progress"] = all(result[p]["valid_samples"] for p in ("before", "offline", "after"))
    result["gatt_pattern"] = (result["before"]["notify_queued"] > 0
                              and result["offline"]["valid_samples"] > result["offline"]["gyro_range_drops"]
                              and result["offline"]["notify_queued"] == 0
                              and result["after"]["notify_queued"] > 0)
    return result


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_bench_usb.py stats.jsonl")
    try:
        report = compare(Path(sys.argv[1]).read_text().splitlines())
    except (ValueError, OSError) as error:
        sys.exit(str(error))
    for phase in ("before", "offline", "after"):
        counts = report[phase]
        if not counts["valid_samples"]:
            print(f"{phase}: no new valid IMU samples; BLE outcome inconclusive", file=sys.stderr)
        elif counts["valid_samples"] == counts["gyro_range_drops"]:
            print(f"{phase}: all samples outside gyro range; BLE outcome inconclusive", file=sys.stderr)
    print(json.dumps(report))
    sys.exit(0 if report["samples_progress"] and report["gatt_pattern"] else 1)
