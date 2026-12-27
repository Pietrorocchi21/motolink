"""Validate an Omniriq/MotoLink V1 log without modifying or uploading it."""

import argparse
import json
from pathlib import Path
import struct
import zlib

HEADER = struct.Struct("<IHHIIII")
MAGIC = 0x4D4F544C
RECORD_TYPES = {22: "gnss", 20: "imu", 12: "events"}
CHUNK_SIZE = 64 * 1024


class InvalidLog(ValueError):
    """The input is not a complete log in the supported V1 layout."""


def require_published_path(path):
    """Check the publication suffix on both the selected name and its target."""
    try:
        pending = path.suffix.lower() == ".part" or path.resolve(strict=True).suffix.lower() == ".part"
    except RuntimeError as exc:
        raise InvalidLog("cannot resolve recording path") from exc
    if pending:
        raise InvalidLog("recording was not published as a completed log")


def validate(stream):
    raw_header = stream.read(HEADER.size)
    if len(raw_header) != HEADER.size:
        raise InvalidLog("truncated header")
    magic, version, record_size, records, start, end, recorded_crc = HEADER.unpack(raw_header)
    if magic != MAGIC:
        raise InvalidLog("unknown log magic")
    if version != 1:
        raise InvalidLog(f"unsupported log version: {version}")
    if record_size not in RECORD_TYPES:
        raise InvalidLog(f"unknown V1 record size: {record_size}")

    remaining = records * record_size
    crc = 0
    while remaining:
        block = stream.read(min(CHUNK_SIZE, remaining))
        if not block:
            raise InvalidLog("truncated record data")
        remaining -= len(block)
        crc = zlib.crc32(block, crc)
    if stream.read(1):
        raise InvalidLog("trailing data or an unfinished log")
    if crc != recorded_crc:
        raise InvalidLog("record CRC32 mismatch")

    return {
        "version": version,
        "type": RECORD_TYPES[record_size],
        "records": records,
        "start_ms": start,
        "end_ms": end,
        "crc32": f"{crc:08x}",
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    args = parser.parse_args()
    try:
        if args.file.suffix.lower() == ".part":
            raise InvalidLog("recording was not published as a completed log")
        with args.file.open("rb") as stream:
            info = validate(stream)
    except (OSError, InvalidLog) as exc:
        parser.exit(1, f"invalid log: {exc}\n")
    print(json.dumps(info, sort_keys=True))


if __name__ == "__main__":
    main()
