import csv
import io
from pathlib import Path
import struct
import sys
import unittest
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from export_gnss_log_v1 import export
from validate_log_v1 import InvalidLog


def record(ts, lat, lon, speed, fix):
    # Independent byte fixture: no reuse of manufacturer's format helper.
    return b"".join((ts.to_bytes(4, "little"), lat.to_bytes(4, "little", signed=True),
                     lon.to_bytes(4, "little", signed=True), speed.to_bytes(2, "little", signed=True),
                     b"\x00\x00\x00\x00", bytes((fix, 7, 0, 0))))


def log(records, size=22, *, start=0xFFFFFF00, stop=50):
    body = b"".join(records)
    return struct.pack("<IHHIIII", 0x4D4F544C, 1, size, len(records), start, stop, zlib.crc32(body)) + body


class GnssExport(unittest.TestCase):
    def test_signed_units_no_fix_and_rollover(self):
        source = log([
            record(0xFFFFFFA0, -1, 1800000000, 41, 1),
            record(20, 2147483647, 2147483647, -1, 0),
            record(30, 0, 0, 0, 1),
        ])
        output = io.StringIO()
        export(io.BytesIO(source), output)
        self.assertEqual(list(csv.reader(output.getvalue().splitlines()))[1:], [
            ["4294967200", "1", "-0.0000001", "180.0000000", "4.1", "7"],
            ["20", "0", "", "", "", "7"],
            ["30", "1", "0.0000000", "0.0000000", "0.0", "7"],
        ])

    def test_invalid_is_never_partially_exported(self):
        a = record(1, 0, 1, 0, 1)
        full = log([a])
        for bad in (full[:-1], full + b"x", full[:-1] + b"\x01", log([bytes(20)], 20),
                    log([a, record(2, 900000001, 0, 1, 1)]),
                    log([a, record(2, 0, -1800000001, 1, 1)]),
                    log([a, record(2, 0, 0, -1, 1)])):
            with self.subTest(bad=bad):
                output = io.StringIO()
                with self.assertRaises(InvalidLog):
                    export(io.BytesIO(bad), output)
                self.assertEqual(output.getvalue(), "")


if __name__ == "__main__":
    unittest.main()
