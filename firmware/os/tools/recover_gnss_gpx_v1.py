"""Explicitly export only the CRC-covered block of a local GNSS .part copy."""

import argparse
from pathlib import Path
import shutil
import tempfile

from audit_log_directory_v1 import LOG_NAME, inspect
from export_gnss_gpx_v1 import export_gpx
from export_gnss_log_v1 import GNSS_RECORD
from validate_log_v1 import CHUNK_SIZE, HEADER, InvalidLog, validate


def inspect_block(path, block):
    match = LOG_NAME.fullmatch(path.name)
    if not match or match[1].lower() != "gnss" or match[2].lower() != "part":
        raise InvalidLog("expected a copied gnss_<number>.part")
    size_bytes = info = None

    def snapshot(stream):
        nonlocal size_bytes, info
        size_bytes = stream.seek(0, 2)
        stream.seek(0)
        header = stream.read(HEADER.size)
        if len(header) != HEADER.size:
            raise InvalidLog("truncated header")
        _, _, size, count, *_ = HEADER.unpack(header)
        if size != GNSS_RECORD.size or not count:
            raise InvalidLog("no declared GNSS block to verify")
        block.write(header)
        # V1 has one CRC. Never search for a shorter match or resume after a gap.
        left = count * size
        while left:
            chunk = stream.read(min(left, CHUNK_SIZE))
            if not chunk:
                raise InvalidLog("truncated block without a verifiable prefix")
            block.write(chunk)
            left -= len(chunk)
        block.seek(0)
        info = validate(block)
        return info

    report = inspect(path, match, inspect_pending_copy=True, validator=snapshot)
    if report["status"] == "unreadable":
        return report, None, None
    return report, size_bytes, info


def recover(path, output, gap_ms):
    if output.suffix.lower() != ".gpx":
        raise InvalidLog("choose a new .gpx file")

    with tempfile.TemporaryFile() as block, tempfile.TemporaryFile(mode="w+", encoding="utf-8") as xml:
        report, _, _ = inspect_block(path, block)
        if report["status"] != "intact_unpublished":
            raise InvalidLog(report["reason"])
        block.seek(0)
        export_gpx(block, xml, gap_ms, recovered=True)
        xml.seek(0)
        with output.open("x", encoding="utf-8", newline="") as dest:
            shutil.copyfileobj(xml, dest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--copied-part", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--gap-ms", required=True, type=int)
    args = parser.parse_args()
    try:
        recover(args.copied_part, args.output, args.gap_ms)
    except (ValueError, OSError) as exc:
        parser.exit(1, f"Recovery failed: {exc}\n")
