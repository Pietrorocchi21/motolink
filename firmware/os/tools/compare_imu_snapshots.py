"""Compare two manually captured IMU bench console snapshots offline."""

import argparse
import json
from pathlib import Path

POLL_KEYS = ("attempts", "valid", "not_ready", "read_failed", "temperature_invalid", "inactive")
BLE_KEYS = ("valid_samples", "gyro_range_drops", "notify_queued")
LIMIT = 4096


def unique_keys(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate JSON key {key!r}")
        result[key] = value
    return result


def decode(line, keys):
    value = json.loads(line, object_pairs_hook=unique_keys)
    if not isinstance(value, dict) or set(value) != set(keys):
        raise ValueError("unexpected counter fields")
    if any(type(n) is not int or not 0 <= n <= 0xffffffff for n in value.values()):
        raise ValueError("counters must be unsigned 32-bit integers")
    return value


def validate(poll, ble):
    if poll["attempts"] != sum(poll[k] for k in POLL_KEYS[1:]):
        raise ValueError("poll outcome totals do not match attempts")
    if poll["valid"] != ble["valid_samples"]:
        raise ValueError("valid counts disagree")
    if ble["gyro_range_drops"] + ble["notify_queued"] > ble["valid_samples"]:
        raise ValueError("BLE outcome totals exceed valid samples")


def parse_snapshot(path):
    with path.open("rb") as file:
        raw = file.read(LIMIT + 1)
    if len(raw) > LIMIT:
        raise ValueError("snapshot too large")
    lines = raw.decode("utf-8").splitlines()
    return parse_rows(lines)


def parse_rows(lines):
    if len(lines) != 3:
        raise ValueError("expected three JSON responses: IMU_POLL_STATS, IMU_STATS, IMU_POLL_STATS")
    poll = decode(lines[0], POLL_KEYS)
    ble = decode(lines[1], BLE_KEYS)
    if poll != decode(lines[2], POLL_KEYS):
        raise ValueError("poll changed while reading snapshot; recapture the three responses")
    validate(poll, ble)
    return poll, ble


def compare(before, after):
    def deltas(a, b):
        result = {key: b[key] - a[key] for key in a}
        if any(value < 0 for value in result.values()):
            raise ValueError("counter decreased; use ordered snapshots without restart or wrap")
        return result

    poll, ble = (deltas(a, b) for a, b in zip(before, after))
    validate(poll, ble)
    return {
        "poll_delta": poll,
        "telemetry_delta": ble,
        "valid_not_queued_other": ble["valid_samples"] - ble["gyro_range_drops"] - ble["notify_queued"],
        "physical_source_verified": False,
        "ble_receipt_verified": False,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    try:
        result = compare(parse_snapshot(args.before), parse_snapshot(args.after))
    except (OSError, ValueError) as exc:
        parser.exit(1, f"invalid snapshot: {exc}\n")
    print(json.dumps(result, sort_keys=True))


if __name__ == "__main__":
    main()
