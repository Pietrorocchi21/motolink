import io
from pathlib import Path
import struct
import sys
import unittest
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from validate_log_v1 import InvalidLog, validate


def log_blob(data=b"", *, magic=0x4D4F544C, version=1, record_size=12, count=None):
    if count is None:
        count = len(data) // record_size
    return struct.pack("<IHHIIII", magic, version, record_size, count, 10, 14,
                       zlib.crc32(data)) + data


class ValidatorTests(unittest.TestCase):
    def test_multiple_chunks_and_types(self):
        for size, name in [(12, "events"), (20, "imu"), (22, "gnss")]:
            payload = bytes(range(size)) * 6000
            info = validate(io.BytesIO(log_blob(payload, record_size=size)))
            self.assertEqual((info["type"], info["records"]), (name, 6000))
            self.assertEqual(info["crc32"], f"{zlib.crc32(payload):08x}")

    def test_empty(self):
        self.assertEqual(validate(io.BytesIO(log_blob()))["records"], 0)

    def test_wrong_magic_version_size(self):
        for blob, error in [
            (log_blob(magic=0), "magic"),
            (log_blob(version=2), "version"),
            (log_blob(record_size=7), "size"),
        ]:
            with self.assertRaisesRegex(InvalidLog, error):
                validate(io.BytesIO(blob))

    def test_corruption(self):
        blob = log_blob(bytes(range(12)))
        for corrupted, error in [
            (blob[:23], "truncated header"),
            (blob[:-1], "truncated record"),
            (blob + b"x", "trailing data"),
            (blob[:-1] + b"x", "CRC32 mismatch"),
            (log_blob(count=0xFFFFFFFF), "truncated record"),
        ]:
            with self.assertRaisesRegex(InvalidLog, error):
                validate(io.BytesIO(corrupted))


if __name__ == "__main__":
    unittest.main()
