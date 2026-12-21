"""Inspect a single copied .part recording; never publish or repair it."""

import argparse
import json
import shutil
import sys
import tempfile

from export_gnss_log_v1 import GNSS_RECORD, decimal
from gnss_log_timeline import check_gap, timeline
from recover_gnss_gpx_v1 import inspect_block
from validate_log_v1 import HEADER, InvalidLog
from pathlib import Path

from audit_log_directory_v1 import LOG_NAME, inspect


def inspect_copy(path):
    match = LOG_NAME.fullmatch(path.name)
    if not match or match[2].lower() != "part":
        raise ValueError("a named V1 .part copy is required")
    return dict(inspect(path, match, inspect_pending_copy=True), published=False)


def show_points(path, gap_ms):
    """Emit a summary then point rows from the same verified private snapshot."""
    check_gap(gap_ms)
    with tempfile.TemporaryFile() as block, tempfile.TemporaryFile(mode="w+", encoding="utf-8") as rows:
        report, size, info = inspect_block(path, block)
        records = points = segment = 0
        reason = report.get("reason")
        if report["status"] == "intact_unpublished":
            block.seek(HEADER.size)
            try:
                for offset, _, point, start in timeline(info, block, gap_ms):
                    records += 1
                    if point is None:
                        continue
                    points += 1
                    segment += int(start)
                    lat, lon, _ = point
                    print(json.dumps(dict(incomplete=True, record=records, segment=segment,
                                          offset_ms=offset, latitude_deg=decimal(lat, 7),
                                          longitude_deg=decimal(lon, 7))), file=rows)
                reason = "end of declared block" if block.tell() == size else "undeclared trailing bytes"
            except InvalidLog as exc:
                reason = str(exc)
        prefix = HEADER.size + records * GNSS_RECORD.size if records else 0
        print(json.dumps(dict(incomplete=True, published=False, gpx_ready=False,
                              verified_records=records, points=points, stop=reason,
                              excluded_bytes=None if size is None else size - prefix)))
        rows.seek(0)
        shutil.copyfileobj(rows, sys.stdout)
        return 2 if size is None else (0 if points else 1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--copied-part", required=True, type=Path,
                        help="local copy only; do not point at the recording SD")
    parser.add_argument("--gnss-points", action="store_true",
                        help="show incomplete GNSS prefix as JSON lines, requires --gap-ms")
    parser.add_argument("--gap-ms", type=int)
    args = parser.parse_args()
    if args.gnss_points != (args.gap_ms is not None):
        parser.error("use --gnss-points and --gap-ms together")
    try:
        if args.gnss_points:
            return show_points(args.copied_part, args.gap_ms)
        report = inspect_copy(args.copied_part)
    except ValueError as exc:
        parser.exit(2, f"{exc}\n")
    print(json.dumps(report, sort_keys=True))
    return {"intact_unpublished": 0, "invalid": 1, "inconclusive": 1,
            "unreadable": 2}[report["status"]]


if __name__ == "__main__":
    raise SystemExit(main())
