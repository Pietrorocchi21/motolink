"""Private, shared V1 GNSS validation and segmentation for offline tools."""

from contextlib import contextmanager
import shutil
import tempfile

from export_gnss_log_v1 import GNSS_RECORD
from validate_log_v1 import HEADER, InvalidLog, validate

MAX_FORWARD_MS = 0x7FFFFFFF


def elapsed_ms(earlier, later):
    return (later - earlier) & 0xFFFFFFFF


def check_gap(gap_ms):
    if not isinstance(gap_ms, int) or isinstance(gap_ms, bool) or not 1 <= gap_ms <= MAX_FORWARD_MS:
        raise ValueError(f"gap_ms must be between 1 and {MAX_FORWARD_MS}")


@contextmanager
def validated_gnss(source):
    # Parse the very same spooled bytes whose V1 record CRC was checked.
    with tempfile.TemporaryFile() as raw:
        shutil.copyfileobj(source, raw, length=64 * 1024)
        raw.seek(0)
        info = validate(raw)
        if info["type"] != "gnss":
            raise InvalidLog("expected a GNSS log")
        raw.seek(HEADER.size)
        yield info, raw


def recording_duration(info):
    duration = elapsed_ms(info["start_ms"], info["end_ms"])
    if duration > MAX_FORWARD_MS:
        raise InvalidLog("ambiguous time range in recording header")
    return duration


def timeline(info, raw, gap_ms):
    """Yield offsets from recording start, deltas and segment boundaries."""
    duration = recording_duration(info)
    check_gap(gap_ms)
    previous = None
    in_segment = False
    for index in range(1, info["records"] + 1):
        ts, lat, lon, speed, _, altitude, fix, _, _, _ = GNSS_RECORD.unpack(raw.read(GNSS_RECORD.size))
        offset = elapsed_ms(info["start_ms"], ts)
        if offset > duration:
            raise InvalidLog(f"record {index}: uptime outside recording range")
        delta = None if previous is None else offset - previous
        if delta is not None and delta <= 0:
            raise InvalidLog(f"record {index}: ambiguous or non-forward uptime")
        previous = offset
        if fix == 0:
            in_segment = False
            yield offset, delta, None, False
            continue
        if fix not in (1, 2):
            raise InvalidLog(f"record {index}: unsupported fix quality")
        if not (-900000000 <= lat <= 900000000 and -1800000000 <= lon <= 1800000000 and speed >= 0):
            raise InvalidLog(f"record {index}: coordinates or speed outside supported range")
        new_segment = not in_segment or (delta is not None and delta > gap_ms)
        in_segment = True
        yield offset, delta, (lat, lon, altitude), new_segment
