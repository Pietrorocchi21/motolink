import os
from pathlib import Path
import json
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from storage_log_validator_test import log_blob

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import audit_log_directory_v1 as auditor


class AuditTests(unittest.TestCase):
    def test_mix_and_no_changes(self):
        blob = log_blob(bytes(range(22)), record_size=22)
        source = {
            "gnss_10.bin": blob,
            "GNSS_10_2.BIN": blob,
            "gnss_10_1.part": blob,
            "gnss_20.bin": blob[:-1] + b"\xff",
            "gnss_30.bin": blob[:-1],
            "gnss_40.bin": log_blob(record_size=22, version=2),
            "evt_10.bin": blob,
            "gnss_20_15.bin": blob,
            "README.txt": b"not ours",
        }
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            for name, content in source.items():
                (path / name).write_bytes(content)
            (path / "nested").mkdir()
            (path / "gnss_99.bin").mkdir()
            result = auditor.audit(path)
            self.assertEqual(result["counts"], dict(valid=3, pending=1, invalid=4, unreadable=1))
            self.assertEqual(result["skipped"], 2)
            records = {e["file"]: e for e in result["logs"]}
            self.assertEqual(records["gnss_10_1.part"]["status"], "pending")
            self.assertNotIn("records", records["gnss_10_1.part"])
            self.assertEqual(records["gnss_20_15.bin"]["records"], 1)
            self.assertIn("CRC32", records["gnss_20.bin"]["reason"])
            self.assertIn("version", records["gnss_40.bin"]["reason"])
            self.assertIn("type", records["evt_10.bin"]["reason"])
            self.assertEqual({name: (path / name).read_bytes() for name in source}, source)
            self.assertEqual(set(source) | {"nested", "gnss_99.bin"}, {x.name for x in path.iterdir()})

    @unittest.skipUnless(hasattr(os, "mkfifo"), "requires POSIX special files")
    def test_skip_special_and_symlink_without_opening(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            (path / "gnss_1.bin").symlink_to("/nonexistent")
            os.mkfifo(path / "gnss_2.part")
            with patch.object(auditor.os, "open", side_effect=AssertionError("not a regular file")):
                result = auditor.audit(path)
            self.assertEqual(result["counts"]["unreadable"], 2)

    def test_change_during_inspection_not_valid(self):
        blob = log_blob(bytes(range(22)), record_size=22)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            file = path / "gnss_1.bin"
            file.write_bytes(blob)
            original = auditor.validate
            def replaced(stream):
                info = original(stream)
                other = path / "replacement"
                other.write_bytes(blob)
                other.replace(file)
                return info
            with patch.object(auditor, "validate", replaced):
                result = auditor.audit(path)
            self.assertEqual(result["logs"], [
                dict(file="gnss_1.bin", status="unreadable", reason="changed during inspection")])

    def test_cli_codes(self):
        cmd = [sys.executable, "-B", str(TOOLS / "audit_log_directory_v1.py")]
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            def run(root):
                return subprocess.run(cmd + [str(root)], capture_output=True, text=True)
            self.assertEqual(run(path / "missing").returncode, 2)
            self.assertEqual(run(path).returncode, 0)
            (path / "gnss_1.part").touch()
            warned = run(path)
            self.assertEqual(warned.returncode, 1)
            self.assertEqual(json.loads(warned.stdout)["counts"]["pending"], 1)


if __name__ == "__main__":
    unittest.main()
