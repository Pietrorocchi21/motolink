"""Decode explicit IMU notification hex before/after a no-reboot reconnect."""

import argparse
import json
from pathlib import Path
import re
import struct
from typing import NamedTuple

WIRE = struct.Struct("<I7h")
HEX_FRAME = re.compile(r"(?:[0-9a-fA-F]{36}|[0-9a-fA-F]{2}(?: [0-9a-fA-F]{2}){17})")


class Frame(NamedTuple):
    uptime_ms: int
    ax: int
    ay: int
    az: int
    gx: int
    gy: int
    gz: int
    temperature_centi_c: int


def decode(raw):
    if not HEX_FRAME.fullmatch(raw):
        raise ValueError("expected exactly 18 hex bytes")
    frame = Frame(*WIRE.unpack(bytes.fromhex(raw)))
    if any(not -4000 <= value <= 4000 for value in frame[1:4]):
        raise ValueError("acceleration outside the ±4 g bench range")
    if not -4100 <= frame.temperature_centi_c <= 8700:
        raise ValueError("temperature outside the supported encoding range")
    return frame


def forward(previous, current):
    elapsed = (current - previous) & 0xFFFFFFFF
    if not 1 <= elapsed < 0x80000000:
        raise ValueError("duplicate or non-forward uptime")
    return elapsed


def summarize(lines):
    first = last = None
    packets = 0
    span = 0
    max_interval = 0
    axis_changes = 0
    for number, line in enumerate(lines, 1):
        raw = line.strip()
        if not raw:
            continue
        try:
            frame = decode(raw)
            if last is not None:
                if last[1:7] != frame[1:7]:
                    axis_changes += 1
                interval = forward(last.uptime_ms, frame.uptime_ms)
                span += interval
                max_interval = max(max_interval, interval)
        except ValueError as exc:
            raise ValueError(f"line {number}: {exc}") from exc
        first = first or frame
        last = frame
        packets += 1
    if packets < 2:
        raise ValueError("need at least two distinct notifications")
    return {
        "packets": packets,
        "axis_changes": axis_changes,
        "span_ms": span,
        "max_sample_interval_ms": max_interval,
        "first": first._asdict(),
        "last": last._asdict(),
    }


def check(before, after):
    early = summarize(before)
    late = summarize(after)
    return {
        "wire_values_valid": True,
        "radio_receipt_verified": False,
        "capture_source_verified": False,
        "units": {"acceleration": "mg", "gyro": "milli-deg/s", "temperature_centi_c": "0.01 deg C"},
        "before": early,
        "after": late,
        "last_before_to_first_after_ms": forward(early["last"]["uptime_ms"], late["first"]["uptime_ms"]),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", type=Path, required=True)
    parser.add_argument("--after", type=Path, required=True)
    parser.add_argument("--require-axis-change", action="store_true",
                        help="require acceleration or gyro variation within each capture")
    args = parser.parse_args()
    try:
        if args.before.samefile(args.after):
            raise ValueError("before and after must be separate input files")
        with args.before.open(encoding="ascii") as before, args.after.open(encoding="ascii") as after:
            report = check(before, after)
        if args.require_axis_change:
            for phase in ("before", "after"):
                if not report[phase]["axis_changes"]:
                    raise ValueError(f"{phase}: no acceleration or gyro variation")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"invalid bench capture: {exc}\n")
    print(json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()
