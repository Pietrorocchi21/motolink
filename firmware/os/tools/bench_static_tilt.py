"""Offline static bench angles from individual USB IMU replies (BMI270 ±4 g)."""
import argparse
import json
import math
import sys

from compare_imu_snapshots import unique_keys

AXES = {sign + axis: tuple(scale if i == j else 0 for j in range(3))
        for i, axis in enumerate("xyz") for sign, scale in (("+", 1), ("-", -1))}
FIELDS = {"valid", "ax", "ay", "az", "gx", "gy", "gz"}


def angles(line, basis, tolerance):
    row = json.loads(line, object_pairs_hook=unique_keys)
    if row == {"valid": False} and row["valid"] is False:
        raise ValueError("no_fresh_sample")
    if (not isinstance(row, dict) or set(row) != FIELDS or row["valid"] is not True
            or any(type(row[k]) is not int or not -32768 <= row[k] <= 32767
                   for k in FIELDS - {"valid"})):
        raise ValueError("invalid_reply")
    raw = (row["ax"], row["ay"], row["az"])
    x, y, z = (sum(a*b for a, b in zip(axis, raw)) for axis in basis)
    if abs(math.hypot(x, y, z) / 8192 - 1) * 1000 > tolerance:
        raise ValueError("outside_gravity_band")
    if not (y or z):
        raise ValueError("undefined_roll")
    return (math.degrees(math.atan2(y, z)),
            math.degrees(math.atan2(-x, math.hypot(y, z))))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("forward", "up"):
        parser.add_argument("--" + name, required=True, choices=AXES)
    parser.add_argument("--tolerance-mg", required=True, type=int)
    args = parser.parse_args()
    if not 0 <= args.tolerance_mg < 1000:
        parser.error("expected 0..999 mg")
    forward, up = AXES[args.forward], AXES[args.up]
    left = tuple(up[j]*forward[k] - up[k]*forward[j]
                 for j, k in ((1, 2), (2, 0), (0, 1)))
    if not any(left):
        parser.error("forward and up must be perpendicular")
    failed = False
    count = 0
    for count, line in enumerate(sys.stdin, 1):
        try:
            roll, pitch = angles(line, (forward, left, up), args.tolerance_mg)
            status = "static_estimate"
        except (ValueError, RecursionError) as error:
            failed = True
            roll = pitch = None
            status = str(error) if str(error) in (
                "no_fresh_sample", "outside_gravity_band", "undefined_roll") else "invalid_reply"
        print(json.dumps(dict(line=count, status=status, roll_deg=roll, pitch_deg=pitch)))
    if not count:
        parser.error("no USB IMU replies")
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
