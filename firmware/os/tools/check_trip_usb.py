"""Compare one asynchronous USB final result with a local V1 GNSS copy."""
import argparse
import json
import re
from pathlib import Path
import sys

from compare_imu_snapshots import unique_keys
from gnss_log_timeline import MAX_FORWARD_MS, timeline, validated_gnss


def check(row, path, expected, *, inspect_times=None, gap_ms=MAX_FORWARD_MS):
    if not isinstance(row, dict):
        raise ValueError("expected one USB result object")
    # START and GPX_LOAD share these errors. Neither reports a trip outcome.
    if row == {"error": "sd_mounting"}:
        raise ValueError("SD mount in progress, request refused, no trip outcome")
    if row == {"error": "sd_not_mounted"}:
        raise ValueError("SD not mounted, request refused, no trip outcome")
    if row == {"error": "gnss_trip_worker_unavailable"}:
        raise ValueError("recorder unavailable, start refused, no trip outcome; check GNSS_TRIP_READY")
    if row == {"error": "gnss_trip_restart_blocked"}:
        raise ValueError("restart blocked, not queued; check GNSS_TRIP_DISPLAY; "
                         "if still active request GNSS_TRIP_STOP, then await final trip result")
    if row == {"gnss_trip": "draining"}:
        raise ValueError("stop accepted, await final trip result before requesting restart")
    if row == {"gnss_trip": "empty"}:
        raise ValueError("empty trip, no file saved")
    if row == {"error": "gnss_trip_write_failed"}:
        raise ValueError("SD write or finalization failed, no saved trip confirmed")
    status = row.get("gnss_trip")
    if status not in ("saved", "saved_with_drops") or set(row) != {"gnss_trip", "file", "dropped"}:
        raise ValueError("expected a final asynchronous saved result")
    drops = row["dropped"]
    if type(drops) is not int or not 0 <= drops <= 0xffffffff or (drops == 0) != (status == "saved"):
        raise ValueError("inconsistent USB drop count")
    if path is None or path.name != row["file"] or path.suffix != ".bin":
        raise ValueError("expected the original published .bin filename")
    with path.open("rb") as source, validated_gnss(source) as (info, raw):
        pattern = rf"gnss_{info['start_ms']}(?:_(?:[1-9]|1[0-5]))?[.]bin"
        if not info["records"] or not re.fullmatch(pattern, path.name):
            raise ValueError("empty trip, invalid suffix or mismatched recording start")
        fixes = 0
        for offset, _, point, new_segment in timeline(info, raw, gap_ms):
            fixes += point is not None
            if inspect_times is not None:
                inspect_times(info["start_ms"], info["end_ms"], offset, point is not None, new_segment)
    if not fixes:
        raise ValueError("no positions in saved trip")
    if expected is not None and fixes + drops != expected:
        raise ValueError(f"{fixes} saved fixes + {drops} USB drops differs from expected {expected}")
    return dict(status=status, records=info["records"], fixes=fixes,
                fix_breaks=info["records"] - fixes, usb_dropped=drops,
                expected_checked=expected is not None)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, nargs="?")
    parser.add_argument("--expected-fixes", type=int, help="independent count of eligible position offers")
    args = parser.parse_args()
    try:
        print(json.dumps(check(json.load(sys.stdin, object_pairs_hook=unique_keys), args.log, args.expected_fixes)))
    except (ValueError, OSError) as exc:
        parser.exit(1, f"trip check: {exc}\n")
