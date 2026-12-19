"""Report intervals between GPS samples from a local completed V1 log."""

import argparse
import json
from pathlib import Path

from gnss_log_timeline import MAX_FORWARD_MS, check_gap, recording_duration, timeline, validated_gnss
from validate_log_v1 import InvalidLog


def coverage(source, gap_ms):
    check_gap(gap_ms)
    with validated_gnss(source) as (info, raw):
        duration = recording_duration(info)

        first = last = None
        points = segments = no_fix = gaps = within = 0
        for offset, delta, point, new_segment in timeline(info, raw, gap_ms):
            if delta is not None and delta > gap_ms:
                gaps += 1
            if point is None:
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
        span = None if first is None else last - first
        return {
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--gap-ms", type=int, required=True,
                        help="same threshold as GPX export")
    args = parser.parse_args()
    if not 1 <= args.gap_ms <= MAX_FORWARD_MS:
        parser.error(f"--gap-ms must be between 1 and {MAX_FORWARD_MS}")
    try:
        if args.file.suffix.lower() == ".part":
            raise InvalidLog("recording was not published as a completed log")
        with args.file.open("rb") as source:
            report = coverage(source, args.gap_ms)
    except (OSError, InvalidLog) as exc:
        parser.exit(1, f"invalid GNSS log: {exc}\n")
    print(json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()
