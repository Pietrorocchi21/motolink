import json
from pathlib import Path
import tempfile
import unittest
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from compare_imu_snapshots import compare, parse_snapshot


def sample(attempts, valid, queued, range_drops=0):
    return (
        dict(attempts=attempts, valid=valid, not_ready=attempts-valid,
             read_failed=0, temperature_invalid=0, inactive=0),
        dict(valid_samples=valid, notify_queued=queued, gyro_range_drops=range_drops),
    )


class Snapshots(unittest.TestCase):
    def parse(self, first, middle, last):
        return self.parse_text("\n".join(map(json.dumps, (first, middle, last))))

    def parse_text(self, text):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "snapshot.jsonl"
            path.write_text(text)
            return parse_snapshot(path)

    def test_valid(self):
        a, b = sample(10, 7, 3), sample(20, 12, 4, 2)
        result = compare(self.parse(*a, a[0]), self.parse(*b, b[0]))
        self.assertEqual(result["poll_delta"]["attempts"], 10)
        self.assertEqual(result["valid_not_queued_other"], 2)
        self.assertFalse(result["ble_receipt_verified"])
        self.assertFalse(result["physical_source_verified"])

    def test_changed_during_capture(self):
        a, b = sample(10, 7, 3), sample(11, 7, 3)
        with self.assertRaisesRegex(ValueError, "changed"):
            self.parse(*a, b[0])

    def test_reject_bad_inputs(self):
        a, b = sample(10, 7, 3)
        cases = [
            (dict(a, attempts=True), b, a),
            (dict(a, not_ready=2), b, dict(a, not_ready=2)),
            (a, dict(b, notify_queued=9), a),
            (a, dict(b, valid_samples=6), a),
            (dict(a, extra=0), b, a),
        ]
        for group in cases:
            with self.subTest(group=group), self.assertRaises(ValueError):
                self.parse(*group)
        with self.assertRaisesRegex(ValueError, "duplicate"):
            self.parse_text('{"valid":1,"valid":1}\n{}\n{}')
        with self.assertRaisesRegex(ValueError, "too large"):
            self.parse_text("a" * 4097)

    def test_reject_impossible_delta_and_reset(self):
        a, b = sample(10, 7, 3), sample(20, 12, 4, 2)
        with self.assertRaisesRegex(ValueError, "decreased"):
            compare(b, a)
        # Both endpoints alone are consistent, but queued cannot rise
        # on this interval faster than the newly valid readings.
        with self.assertRaisesRegex(ValueError, "exceed"):
            compare(sample(10, 7, 0), sample(11, 8, 3))
        self.assertEqual(compare(a, a)["poll_delta"]["attempts"], 0)


if __name__ == "__main__":
    unittest.main()
