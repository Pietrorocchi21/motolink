"""Export a complete V1 GNSS log as a GPX 1.1 track, offline."""

import argparse
from pathlib import Path
import shutil
import sys
import tempfile

from export_gnss_log_v1 import decimal
from gnss_log_timeline import MAX_FORWARD_MS, check_gap, timeline, validated_gnss
from validate_log_v1 import InvalidLog

GPX_NS = "http://www.topografix.com/GPX/1/1"


def export_gpx(source, output, gap_ms, *, recovered=False):
    check_gap(gap_ms)
    # Do not publish even an XML header if a later record is rejected.
    with validated_gnss(source) as (info, raw), tempfile.SpooledTemporaryFile(
            max_size=256 * 1024, mode="w+", encoding="utf-8", newline="") as staged:
        staged.write('<?xml version="1.0" encoding="UTF-8"?>\n'
                     f'<gpx xmlns="{GPX_NS}" version="1.1" creator="Omniriq OS">\n'
                     '  <trk>\n')
        segment = False
        if recovered:
            staged.write("    <name>Recovered - incomplete</name>\n")
        has_points = False
        for _, _, point, new_segment in timeline(info, raw, gap_ms):
            if (point is None or new_segment) and segment:
                staged.write("    </trkseg>\n")
                segment = False
            if point is None:
                continue
            lat, lon, altitude = point
            # GPX longitude has an exclusive upper bound; both represent the
            # same point on the date line. V1 and CSV remain unchanged.
            if lon == 1800000000:
                lon = -1800000000
            if not segment:
                staged.write("    <trkseg>\n")
                segment = True
            has_points = True
            staged.write(f'      <trkpt lat="{decimal(lat, 7)}" lon="{decimal(lon, 7)}">'
                         f'<ele>{altitude}</ele></trkpt>\n')
        if not has_points:
            raise InvalidLog("no valid GNSS points in this log")
        if segment:
            staged.write("    </trkseg>\n")
        staged.write("  </trk>\n</gpx>\n")
        staged.seek(0)
        shutil.copyfileobj(staged, output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--gap-ms", type=int, required=True,
                        help="start a new segment if adjacent records are farther apart in uptime")
    args = parser.parse_args()
    if not 1 <= args.gap_ms <= MAX_FORWARD_MS:
        parser.error(f"--gap-ms must be between 1 and {MAX_FORWARD_MS}")
    try:
        if args.file.suffix.lower() == ".part":
            raise InvalidLog("recording was not published as a completed log")
        with args.file.open("rb") as source:
            export_gpx(source, sys.stdout, args.gap_ms)
    except (OSError, InvalidLog) as exc:
        parser.exit(1, f"invalid GNSS log: {exc}\n")


if __name__ == "__main__":
    main()
