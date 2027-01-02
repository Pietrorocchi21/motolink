"""Audit a local copy of Omniriq/MotoLink V1 logs without changing files."""

import argparse
from collections import Counter
import json
import os
from pathlib import Path
import re
import stat

from gnss_log_timeline import check_gap, timeline, validated_gnss
from validate_log_v1 import InvalidLog, validate

LOG_NAME = re.compile(r"(gnss|imu|evt)_[0-9]{1,10}(?:_(?:[1-9]|1[0-5]))?\.(bin|part)",
                      re.IGNORECASE | re.ASCII)
LOG_TYPES = {"gnss": "gnss", "imu": "imu", "evt": "events"}
STATUSES = ("valid", "pending", "invalid", "unreadable")


def fingerprint(info):
    return (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)


def inspect(path, match, *, inspect_pending_copy=False, validator=None):
    entry = {"file": path.name}
    try:
        before = path.lstat()
        if not stat.S_ISREG(before.st_mode):
            return dict(entry, status="unreadable", reason="not a regular file")
        if match[2].lower() == "part" and not inspect_pending_copy:
            # A directory scan never opens an apparently complete .part.
            return dict(entry, status="pending", reason="not published")
        flags = (os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0) |
                 getattr(os, "O_NONBLOCK", 0) | getattr(os, "O_BINARY", 0))
        fd = os.open(path, flags)
        try:
            opened = os.fstat(fd)
            if not stat.S_ISREG(opened.st_mode) or fingerprint(opened) != fingerprint(before):
                return dict(entry, status="unreadable", reason="changed during inspection")
            with os.fdopen(fd, "rb", closefd=False) as stream:
                try:
                    info = (validator or validate)(stream)
                    reason = None
                except InvalidLog as exc:
                    info = None
                    reason = str(exc)
            if (fingerprint(os.fstat(fd)) != fingerprint(before) or
                    fingerprint(path.lstat()) != fingerprint(before)):
                return dict(entry, status="unreadable", reason="changed during inspection")
        finally:
            os.close(fd)
    except OSError:
        return dict(entry, status="unreadable", reason="could not read file")
    if info is None:
        return dict(entry, status="invalid", reason=reason)
    if info["type"] != LOG_TYPES[match[1].lower()]:
        return dict(entry, status="invalid", reason="record type does not match filename")
    if match[2].lower() == "part":
        if not info["records"]:
            return dict(entry, status="inconclusive", reason="no records to verify")
        return dict(entry, status="intact_unpublished", type=info["type"], records=info["records"])
    result = dict(entry, status="valid", type=info["type"], records=info["records"])
    for key in ("gpx_ready", "points", "reason", "segments", "observed_ms", "coverage", "observed_distance_m"):
        if key in info:
            result[key] = info[key]
    return result


def gpx_check(stream, gap_ms):
    with validated_gnss(stream) as (info, raw):
        try:
            points = sum(point is not None for _, _, point, _ in timeline(info, raw, gap_ms))
        except InvalidLog as exc:
            return dict(info, gpx_ready=False, reason=str(exc))
        return dict(info, gpx_ready=True, points=points) if points else dict(
            info, gpx_ready=False, reason="no valid GNSS points")


def trip_entry(path, match, gap_ms, *, distance=False):
    if match[2].lower() == "part":
        from inspect_pending_log_v1 import summarize_copy
        summary = summarize_copy(path, gap_ms)
        status = "unreadable" if summary["excluded_bytes"] is None else "pending"
        return dict(summary, file=path.name, status=status,
                    consultable=bool(summary["points"]))

    def checked(stream):
        from report_gnss_coverage_v1 import coverage
        report = coverage(stream, gap_ms, distance=distance)
        points = report["valid_points"]
        summary = dict(type="gnss", records=report["records"], gpx_ready=bool(points),
                       points=points, segments=report["segments"],
                       observed_ms=report["same_segment_point_intervals_ms"])
        if distance:
            summary.update(coverage=report["coverage"], observed_distance_m=report["observed_distance_m"])
        return summary

    row = inspect(path, match, validator=checked)
    row.setdefault("gpx_ready", False)
    return row


def audit(directory, gap_ms=None, *, trips=False, distance=False):
    if trips:
        check_gap(gap_ms)
    if not stat.S_ISDIR(directory.lstat().st_mode):
        raise NotADirectoryError
    entries = []
    skipped = 0
    for path in sorted(directory.iterdir(), key=lambda p: p.name):
        match = LOG_NAME.fullmatch(path.name)
        if match is None or (trips and match[1].lower() != "gnss"):
            skipped += 1
        elif trips:
            entries.append(trip_entry(path, match, gap_ms, distance=distance))
        else:
            if gap_ms is not None and match[1].lower() == "gnss" and match[2].lower() == "bin":
                entries.append(inspect(path, match, validator=lambda stream: gpx_check(stream, gap_ms)))
            else:
                entries.append(inspect(path, match))
    counts = Counter(entry["status"] for entry in entries)
    return {"counts": {status: counts[status] for status in STATUSES},
            "skipped": skipped, "logs": entries}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="copied logs directory")
    parser.add_argument("--gap-ms", type=int, help="also check GNSS eligibility for GPX export")
    parser.add_argument("--trips", action="store_true",
                        help="GNSS only, including verified prefixes of copied .part files")
    parser.add_argument("--distance", action="store_true",
                        help="with --trips, include sampled distance for verified final files")
    args = parser.parse_args()
    if args.distance and not args.trips:
        parser.error("--distance requires --trips")
    if args.trips and args.gap_ms is None:
        parser.error("--trips requires --gap-ms")
    if args.gap_ms is not None:
        try:
            check_gap(args.gap_ms)
        except ValueError as exc:
            parser.error(str(exc))
    try:
        report = audit(args.directory, args.gap_ms, trips=args.trips, distance=args.distance)
    except OSError:
        parser.exit(2, "cannot inspect the supplied logs directory\n")
    print(json.dumps(report, indent=2))
    counts = report["counts"]
    return int(bool(counts["pending"] or counts["invalid"] or counts["unreadable"]))


if __name__ == "__main__":
    raise SystemExit(main())
