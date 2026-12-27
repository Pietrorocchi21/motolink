import io
from pathlib import Path
import struct
import subprocess
import tempfile
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_imu_notification_values import check, decode


def frame(uptime):
    return struct.pack("<I7h", uptime, -1000, 1000, -4000, 977, -977, 32715, 2200).hex()


def raw(*uptimes):
    return io.StringIO("\n".join(map(frame, uptimes)))


class CheckImuCapture(unittest.TestCase):
    def test_sample_spacing_excludes_reconnect(self):
        report = check(raw(0xFFFFFFF0, 9, 19), raw(500, 510, 520, 535))
        self.assertEqual(report["last_before_to_first_after_ms"], 481)
        self.assertEqual(report["before"]["max_sample_interval_ms"], 25)
        self.assertEqual(report["after"]["max_sample_interval_ms"], 15)

    def test_signed_and_rollover(self):
        report = check(raw(0xFFFFFFF0, 0xFFFFFFFA), raw(4, 14))
        self.assertEqual(report["last_before_to_first_after_ms"], 10)
        self.assertEqual(report["before"]["packets"], 2)
        self.assertEqual(report["after"]["span_ms"], 10)
        expected = [-1000, 1000, -4000, 977, -977, 32715, 2200]
        self.assertEqual(list(report["before"]["first"].values())[1:], expected)
        self.assertEqual(list(decode(bytes.fromhex(frame(1)).hex(" ")))[1:], expected)
        self.assertFalse(report["radio_receipt_verified"])
        self.assertFalse(report["capture_source_verified"])

    def test_axis_changes_ignore_time_and_temperature(self):
        def packet(t, gyro, temp):
            return struct.pack("<I7h", t, 0, 0, 0, 0, 0, gyro, temp).hex()
        report = check([packet(1, 0, 100), packet(2, 0, 101)],
                       [packet(3, 1, 101), packet(4, -1, 101), packet(5, 1, 101)])
        self.assertEqual(report["before"]["axis_changes"], 0)
        self.assertEqual(report["after"]["axis_changes"], 2)

    def test_cli_requires_variation_in_each_capture_only_when_requested(self):
        with tempfile.TemporaryDirectory() as directory:
            before, after = (Path(directory) / name for name in ("before", "after"))
            command = [sys.executable, "-B", str(Path(__file__).resolve().parents[1] /
                       "tools/check_imu_notification_values.py"), "--before", str(before),
                       "--after", str(after)]
            for phase in ("before", "after"):
                before.write_text(raw(1, 2).getvalue())
                after.write_text(raw(3, 4).getvalue())
                changing = after if phase == "before" else before
                changing.write_text(changing.read_text().replace("18fc", "0000", 1))
                subprocess.run(command, capture_output=True, check=True)
                result = subprocess.run(command + ["--require-axis-change"],
                                        capture_output=True, text=True)
                self.assertEqual(result.returncode, 1)
                self.assertIn(phase + ": no acceleration", result.stderr)
                self.assertEqual(result.stdout, "")

    def test_incomplete_or_wrong_values(self):
        for bad in (frame(1)[:-2], frame(1) + "ab", "notify: " + frame(1),
                    struct.pack("<I7h", 13, 4100, 0, 0, 0, 0, 0, 2300).hex(),
                    struct.pack("<I7h", 13, 0, 0, 0, 0, 0, 0, 8701).hex()):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                decode(bad)

    def test_rejects_repeated_reordered_and_incomplete_batches(self):
        for before, after in (((1, 1), (10, 11)), ((5, 1), (10, 11)), ((1, 2), (2, 3)),
                              ((1, 2), (1, 3)), ((1,), (2, 3)), ((1, 2), (3,)),
                              ((0, 0x80000000), (0x80000001, 0x80000002))):
            with self.subTest(before=before, after=after), self.assertRaises(ValueError):
                check(raw(*before), raw(*after))


if __name__ == "__main__":
    unittest.main()
