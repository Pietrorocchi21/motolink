"""Compare a bounded, boot-marked USB capture to one saved V1 file offline."""
import argparse
import json
from pathlib import Path

from bench_boot import BootContinuity
from check_trip_usb import check
from gnss_log_timeline import MAX_FORWARD_MS
from compare_imu_snapshots import unique_keys


def compare(rows, path, gap_ms=None):
    if len(rows) < 12 or (len(rows) - 8) % 4 or not all(isinstance(r, dict) for r in rows):
        raise ValueError("incomplete USB groups")
    start, waiting, started = rows[:3]
    stop, draining, stopped, saved, final = rows[-5:]
    # Completion can precede the reply to the post-STOP boot query.
    early_result = stopped.get("gnss_trip") in ("saved", "saved_with_drops")
    if early_result:
        stopped, saved = saved, stopped
    if waiting != {"gnss_trip": "waiting_for_new_fix"} or draining != {"gnss_trip": "draining"}:
        raise ValueError("missing trip transitions")
    boot = BootContinuity()
    boot.observe(start, started)
    polls = []
    earliest = 0
    for i in range(3, len(rows)-5, 4):
        left, health, gnss, right = rows[i:i+4]
        boot.observe(left, right)
        age = health.get("last_poll_age_ms")
        state = health.get("imu_sample")
        if (type(age) is not int or not 0 <= age <= left["uptime_ms"] or
                state not in ("fresh", "stale", "inactive", "not_ready", "read_failed",
                              "temperature_invalid", "unavailable")):
            raise ValueError("missing or invalid IMU poll reference")
        # A repeated poll is possible, but no ordering can explain a window
        # ending before the greatest lower bound of all earlier polls.
        earliest = max(earliest, left["uptime_ms"] - age)
        if right["uptime_ms"] - age < earliest:
            raise ValueError("IMU poll windows out of order")
        reported = gnss.get("gnss_time")
        if reported not in ("receiver_reported", "unavailable"):
            raise ValueError("missing GNSS observation")
        if reported == "receiver_reported":
            ms = gnss.get("time_of_day_ms")
            if type(ms) is not int or not 0 <= ms <= 86400999:
                raise ValueError("missing GNSS time of day")
        polls.append(dict(poll_min_ms=left["uptime_ms"]-age, poll_max_ms=right["uptime_ms"]-age,
                          imu=state, gnss_at_query=reported))
    boot.observe(stop, stopped)
    boot.observe(final, final)
    if not boot.report()["boot_verified"]:
        raise ValueError("no boot evidence")
    end_bound = stopped if early_result else final
    # Only compare equal loop timestamps. No nearest-neighbour position assignment.
    exact = {p["poll_min_ms"]: "no_record" for p in polls if p["poll_min_ms"] == p["poll_max_ms"]}

    segments, gaps = [], []
    first_break = None
    trip_start = trip_end = None

    def observe(begin, end, offset, fix, new_segment):
        nonlocal first_break, trip_start, trip_end
        if not (start["uptime_ms"] <= begin <= started["uptime_ms"] and
                stop["uptime_ms"] <= end <= end_bound["uptime_ms"]):
            raise ValueError("V1 outside USB trip bounds")
        trip_start, trip_end = begin, end
        tick = begin + offset
        if not fix:
            if first_break is None:
                first_break = tick
        elif new_segment:
            previous = segments[-1]["last_fix_ms"] if segments else begin
            if tick > previous:
                reason = "explicit_break" if first_break is not None else (
                    "above_threshold" if segments else "before_first_fix")
                gaps.append(dict(from_ms=previous, to_ms=tick, reason=reason, break_ms=first_break))
            first_break = None
            segments.append(dict(first_fix_ms=tick, last_fix_ms=tick, fixes=1))
        else:
            segments[-1]["last_fix_ms"] = tick
            segments[-1]["fixes"] += 1
        if begin + offset in exact:
            exact[begin + offset] = "fix" if fix else "break"

    trip = check(saved, path, None, inspect_times=observe,
                 gap_ms=MAX_FORWARD_MS if gap_ms is None else gap_ms)
    last = segments[-1]["last_fix_ms"]
    if trip_end > last:
        gaps.append(dict(from_ms=last, to_ms=trip_end, break_ms=first_break,
                         reason="explicit_break" if first_break is not None else "after_last_fix"))
    unplaced = []
    for index, poll in enumerate(polls):
        low, high = poll["poll_min_ms"], poll["poll_max_ms"]
        poll["v1_at_poll"] = exact[low] if low == high else "indeterminate"
        if low != high:
            reason = "uncertain_poll_time"
        elif not trip_start <= low <= trip_end:
            reason = "outside_trip"
        elif poll["imu"] != "fresh":
            reason = "no_fresh_sample"
        elif poll["v1_at_poll"] != "fix":
            reason = "no_matching_fix"
        else:
            continue
        unplaced.append(dict(poll_index=index, reason=reason))
    return dict(gps_segments=segments, gaps=gaps, gap_threshold_ms=gap_ms,
                unplaced_polls=unplaced, result="compatible_windows", usb_boot_matched=True, v1_boot_verified=False,
                physical_sync_verified=False, trip=trip, polls=polls)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("usb", type=Path)
    parser.add_argument("log", type=Path)
    parser.add_argument("--gap-ms", type=int, help="same split threshold as GPX, default explicit breaks only")
    args = parser.parse_args()
    try:
        with args.usb.open("rb") as source:
            raw = source.read(65537)
        if len(raw) > 65536:
            raise ValueError("capture exceeds 64 KiB")
        rows = [json.loads(line, object_pairs_hook=unique_keys) for line in raw.decode().splitlines()]
        print(json.dumps(compare(rows, args.log, args.gap_ms)))
    except (ValueError, OSError) as exc:
        print(json.dumps(dict(result="inconclusive", reason=str(exc))))
        raise SystemExit(1)
