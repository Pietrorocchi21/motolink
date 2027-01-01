"""Compare four IMU_STATS readings in one uninterrupted boot."""
import json
import re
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


def init_events(lines):
    """Decode only driver startup events, never infer the current session state."""
    # Values from third_party/bmi270/bmi2_defs.h and bmi2_sec_init.
    causes = {-3: "chip_id_mismatch", -2: "communication_failed", -9: "config_load_failed"}
    for number, line in enumerate(lines, 1):
        text = re.sub(r"\x1b\[[0-9;]*m", "", line.rstrip())
        text = re.sub(r"^(?:E +\([^)]+\) +)?imu: ", "", text)
        match = re.fullmatch(r"BMI270 (initialization|motion configuration|motion readback) failed: (-?[0-9]{1,3})", text)
        if match:
            code = int(match[2])
            yield dict(line=number, stage=match[1], code=code, cause=causes.get(code, "unknown"))
        elif text == "BMI270 motion configuration did not latch":
            yield dict(line=number, stage="motion readback", cause="configuration_not_retained")
        elif re.fullmatch(r"BMI270 motion status: (?:0|[2-9]|1[0-5])", text):
            code = int(text.split()[-1])
            yield dict(line=number, stage="motion status", code=code,
                       cause="sensor_stopped" if code == 4 else "unknown")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--imu-init":
        try:
            with Path(sys.argv[2]).open(encoding="utf-8") as stream:
                events = list(init_events(stream))
        except (OSError, UnicodeError) as error:
            sys.exit(str(error))
        print(json.dumps(dict(imu_init_errors=events, current_state="unknown")))
        sys.exit(0 if events else 1)
    if len(sys.argv) != 2:
        sys.exit("usage: check_bench_usb.py stats.jsonl | --imu-init boot.log")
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
