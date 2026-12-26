"""Report intervals between GPS samples from a local completed V1 log."""

import argparse
import json
import math
from pathlib import Path

from gnss_log_timeline import MAX_FORWARD_MS, check_gap, recording_duration, timeline, validated_gnss
from validate_log_v1 import InvalidLog


def arc_m(a, b):
    """Horizontal spherical distance between two validated E7 points."""
    lat1, lat2 = math.radians(a[0] / 1e7), math.radians(b[0] / 1e7)
    dlon = math.radians((b[1] - a[1]) / 1e7)
    h = (math.sin((lat2 - lat1) / 2)**2 +
         math.cos(lat1) * math.cos(lat2) * math.sin(dlon / 2)**2)
    return 2 * 6371000 * math.asin(math.sqrt(min(1.0, h)))


def coverage(source, gap_ms, *, distance=False):
    check_gap(gap_ms)
    with validated_gnss(source) as (info, raw):
        duration = recording_duration(info)

        first = last = previous = None
        meters = 0.0
        points = segments = no_fix = gaps = within = 0
        for offset, delta, point, new_segment in timeline(info, raw, gap_ms):
            if delta is not None and delta > gap_ms:
                gaps += 1
            if point is None:
                previous = None
                no_fix += 1
                continue
            if first is None:
                first = offset
            last = offset
            points += 1
            if new_segment:
                segments += 1
            else:
                within += delta
                if distance:
                    meters += arc_m(previous, point)
            previous = point
        span = None if first is None else last - first
        report = {
            "gap_threshold_ms": gap_ms,
            "records": info["records"],
            "valid_points": points,
            "segments": segments,
            "explicit_no_fix_records": no_fix,
            "adjacent_record_intervals_above_threshold": gaps,
            "declared_recording_window_ms": duration,
            "first_to_last_valid_point_ms": span,
            "same_segment_point_intervals_ms": within,
            "between_segments_ms": None if span is None else span - within,
            "before_first_valid_point_ms": first,
            "after_last_valid_point_ms": None if last is None else duration - last,
        }
        if distance:
            report["observed_distance_m"] = round(meters, 3) if within else None
            report["coverage"] = ("insufficient" if not within else
                                  "partial" if no_fix or gaps else "observed_only")
        return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--gap-ms", type=int, required=True,
                        help="same threshold as GPX export")
    parser.add_argument("--distance", action="store_true",
                        help="estimate horizontal meters only within observed segments")
    args = parser.parse_args()
    if not 1 <= args.gap_ms <= MAX_FORWARD_MS:
        parser.error(f"--gap-ms must be between 1 and {MAX_FORWARD_MS}")
    try:
        if args.file.suffix.lower() == ".part":
            raise InvalidLog("recording was not published as a completed log")
        with args.file.open("rb") as source:
            report = coverage(source, args.gap_ms, distance=args.distance)
    except (OSError, InvalidLog) as exc:
        parser.exit(1, f"invalid GNSS log: {exc}\n")
    print(json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()
