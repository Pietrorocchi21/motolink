"""Export a complete Omniriq/MotoLink V1 GNSS log to CSV, offline."""

import argparse
import csv
from pathlib import Path
import shutil
import struct
import sys
import tempfile

from validate_log_v1 import HEADER, InvalidLog, validate

GNSS_RECORD = struct.Struct("<IiihhhBBBB")
FIELDS = ("uptime_ms", "fix_quality", "latitude_deg", "longitude_deg", "speed_kmh", "satellites")


def decimal(value, digits):
    whole, fraction = divmod(abs(value), 10 ** digits)
    return f"{'-' if value < 0 else ''}{whole}.{fraction:0{digits}d}"


def export(source, output):
    # Work from one private temporary snapshot. The exact bytes validated
    # are the same ones subsequently exported, even if the input changes.
    with tempfile.TemporaryFile() as raw:
        shutil.copyfileobj(source, raw, length=64 * 1024)
        raw.seek(0)
        info = validate(raw)
        if info["type"] != "gnss":
            raise InvalidLog("expected a GNSS log")
        raw.seek(HEADER.size)
        with tempfile.SpooledTemporaryFile(max_size=256 * 1024, mode="w+",
                                           encoding="utf-8", newline="") as staged:
            csv_out = csv.writer(staged, lineterminator="\n")
            csv_out.writerow(FIELDS)
            for index in range(1, info["records"] + 1):
                ts, lat, lon, speed, _, _, fix, satellites, _, _ = GNSS_RECORD.unpack(raw.read(GNSS_RECORD.size))
                if fix == 0:
                    csv_out.writerow((ts, fix, "", "", "", satellites))
                    continue
                if not (-900000000 <= lat <= 900000000 and -1800000000 <= lon <= 1800000000 and speed >= 0):
                    raise InvalidLog(f"record {index}: coordinates or speed outside supported range")
                csv_out.writerow((ts, fix, decimal(lat, 7), decimal(lon, 7), decimal(speed, 1), satellites))
            staged.seek(0)
            shutil.copyfileobj(staged, output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    args = parser.parse_args()
    try:
        if args.file.suffix.lower() == ".part":
            raise InvalidLog("recording was not published as a completed log")
        with args.file.open("rb") as source:
            export(source, sys.stdout)
    except (OSError, InvalidLog) as exc:
        parser.exit(1, f"invalid GNSS log: {exc}\n")


if __name__ == "__main__":
    main()
