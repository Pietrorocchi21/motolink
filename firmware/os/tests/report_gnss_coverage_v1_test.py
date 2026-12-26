import io
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

from export_gnss_log_v1_test import log, record
from export_gnss_gpx_v1 import export_gpx
from report_gnss_coverage_v1 import coverage
from validate_log_v1 import InvalidLog

SCRIPT = Path(__file__).resolve().parents[1] / "tools/report_gnss_coverage_v1.py"
NS = {"g": "http://www.topografix.com/GPX/1/1"}


def recording(records, start=0, stop=1000):
    data = bytearray(log(records))
    struct.pack_into("<II", data, 12, start, stop)
    return bytes(data)


class CoverageTests(unittest.TestCase):
    def test_rollover_threshold_no_fix_and_gpx_agreement(self):
        points = [
            record(0xFFFFFFA0, 0, 0, 0, 1),
            record(4, 1, 0, 0, 1),   # exactly 100 ms through wrap
            record(105, 2, 0, 0, 2),  # 101 ms: split
            record(106, 2147483647, 0, -1, 0),  # split regardless of threshold
            record(107, 3, 0, 0, 1),
        ]
        data = recording(points, 0xFFFFFF90, 150)
        info = coverage(io.BytesIO(data), 100)
        self.assertEqual(info, {
            "gap_threshold_ms": 100, "records": 5, "valid_points": 4, "segments": 3,
            "explicit_no_fix_records": 1, "adjacent_record_intervals_above_threshold": 1,
            "declared_recording_window_ms": 262, "first_to_last_valid_point_ms": 203,
            "same_segment_point_intervals_ms": 100, "between_segments_ms": 103,
            "before_first_valid_point_ms": 16, "after_last_valid_point_ms": 43,
        })
        out = io.StringIO()
        export_gpx(io.BytesIO(data), out, 100)
        gpx = ET.fromstring(out.getvalue())
        self.assertEqual([len(s) for s in gpx.findall(".//g:trkseg", NS)], [2, 1, 1])

    def test_no_fix_is_not_zero_duration_and_single_point(self):
        for points in ([], [record(12, 0, 0, 0, 0)]):
            info = coverage(io.BytesIO(recording(points)), 100)
            self.assertEqual(info["valid_points"], 0)
            self.assertIsNone(info["first_to_last_valid_point_ms"])
            self.assertIsNone(info["between_segments_ms"])
        info = coverage(io.BytesIO(recording([record(12, 0, 0, 0, 2)])), 100)
        self.assertEqual((info["segments"], info["first_to_last_valid_point_ms"],
                          info["same_segment_point_intervals_ms"]), (1, 0, 0))

    def test_observed_distance(self):
        def measure(*rows):
            return coverage(io.BytesIO(recording(rows)), 100, distance=True)

        a = record(10, 0, 1799999000, 0, 1)
        b = record(110, 0, -1799999000, 0, 1)
        far = record(211, 450000000, 0, 0, 1)
        self.assertEqual(measure(a, far)["coverage"], "insufficient")
        self.assertIsNone(measure(a, far)["observed_distance_m"])
        self.assertEqual(measure(a, b)["coverage"], "observed_only")
        self.assertEqual(measure(a, b, far)["coverage"], "partial")
        self.assertAlmostEqual(measure(a, b, far)["observed_distance_m"], 22.239, places=3)
        self.assertEqual(measure(a, record(11, 0, 1799999000, 0, 1))["observed_distance_m"], 0)

    def test_distance_excludes_both_breaks(self):
        data = recording([record(t, 0, lon, 0, fix) for t, lon, fix in [
            (10, 0, 1), (110, 10000, 1), (120, 0, 0), (130, 10000000, 1),
            (230, 10020000, 1), (331, 20000000, 1)]])
        info = coverage(io.BytesIO(data), 100, distance=True)
        self.assertEqual(info.pop("observed_distance_m"), 333.585)
        self.assertEqual(info.pop("coverage"), "partial")
        self.assertEqual(info, coverage(io.BytesIO(data), 100))
        self.assertEqual((info["segments"], info["same_segment_point_intervals_ms"],
                          info["between_segments_ms"]), (3, 200, 121))

    def test_invalid_timeline(self):
        a = record(10, 0, 0, 0, 1)
        for data in (recording([a, a]), recording([a], 11, 100),
                     recording([a], 0, 9), recording([a], 0, 0x80000000),
                     recording([a, record(9, 0, 0, 0, 1)]),
                     recording([a, record(11, 900000001, 0, 0, 1)]),
                     recording([a])[:-1]):
            with self.subTest(data=data), self.assertRaises(InvalidLog):
                coverage(io.BytesIO(data), 100)

    def test_gpx_also_rejects_bad_recording_window(self):
        a = record(10, 0, 0, 0, 1)
        b = record(20, 1, 0, 0, 1)
        for data in (recording([a, b], 11, 100),
                     recording([a, b], 0, 19),  # reject the later record atomically
                     recording([a, b], 0, 0x80000000),
                     recording([a, record(20, 0, 0, 0, 0)], 0, 19)):
            with self.subTest(data=data):
                output = io.StringIO()
                with self.assertRaises(InvalidLog):
                    export_gpx(io.BytesIO(data), output, 100)
                self.assertEqual(output.getvalue(), "")
        output = io.StringIO()
        export_gpx(io.BytesIO(recording([a, b], 10, 20)), output, 100)
        self.assertEqual(len(ET.fromstring(output.getvalue()).findall(".//g:trkpt", NS)), 2)

    def test_cli_no_partial_output(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "pending.PART"
            path.write_bytes(recording([record(1, 0, 0, 0, 1)]))
            def run():
                return subprocess.run([sys.executable, "-B", str(SCRIPT), str(path),
                                       "--gap-ms", "100"], capture_output=True)
            result = run()
            self.assertEqual(result.returncode, 1)
            self.assertIn(b"not published", result.stderr)
            self.assertEqual(result.stdout, b"")
            path = Path(temp) / "corrupt.bin"
            path.write_bytes(recording([record(1, 0, 0, 0, 1)])[:-1])
            result = run()
            self.assertEqual(result.returncode, 1)
            self.assertEqual(result.stdout, b"")


if __name__ == "__main__":
    unittest.main()
