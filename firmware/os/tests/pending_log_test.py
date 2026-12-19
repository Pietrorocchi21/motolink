import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from storage_log_audit_test import auditor, log_blob
from inspect_pending_log_v1 import inspect_copy


class PendingInspection(unittest.TestCase):
    def test_only_explicit_copy_is_examined(self):
        blob = log_blob(bytes(range(22)), record_size=22)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            copied = root / "gnss_10.part"
            copied.write_bytes(blob)
            with patch.object(auditor.os, "open", side_effect=AssertionError("opened")):
                self.assertEqual(auditor.audit(root)["logs"][0]["status"], "pending")
            self.assertEqual(inspect_copy(copied), dict(file=copied.name,
                status="intact_unpublished", type="gnss", records=1, published=False))
            self.assertEqual(copied.read_bytes(), blob)
            self.assertEqual(list(root.iterdir()), [copied])
            with self.assertRaises(ValueError):
                inspect_copy(root / "gnss_10.bin")
            for name, content, status in (
                ("gnss_10.part", blob[:-1], "invalid"),
                ("GNSS_10_15.PART", blob[:-1] + bytes([255]), "invalid"),
                ("imu_10.part", blob, "invalid"),
                ("gnss_20.part", log_blob(b"", record_size=22), "inconclusive"),
            ):
                candidate = root / name
                candidate.write_bytes(content)
                report = inspect_copy(candidate)
                self.assertEqual(report["status"], status)
                self.assertFalse(report["published"])
                self.assertNotIn("records", report)

    @unittest.skipUnless(hasattr(os, "mkfifo"), "requires POSIX special files")
    def test_refuses_link_and_pipe(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "gnss_1.part").symlink_to("/nonexistent")
            os.mkfifo(root / "gnss_2.part")
            with patch.object(auditor.os, "open", side_effect=AssertionError("opened")):
                for candidate in root.iterdir():
                    self.assertEqual(inspect_copy(candidate)["status"], "unreadable")

    def test_copy_replaced_during_validation(self):
        blob = log_blob(bytes(range(22)), record_size=22)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            copied = root / "gnss_1.part"
            copied.write_bytes(blob)
            original = auditor.validate
            def replaced(stream):
                info = original(stream)
                other = root / "replacement"
                other.write_bytes(blob)
                other.replace(copied)
                return info
            with patch.object(auditor, "validate", replaced):
                self.assertEqual(inspect_copy(copied), dict(file=copied.name,
                    status="unreadable", reason="changed during inspection", published=False))


if __name__ == "__main__":
    unittest.main()
