from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

from export_gnss_log_v1_test import log, record

SCRIPT = Path(__file__).resolve().parents[1] / "tools/recover_gnss_gpx_v1.py"


class Recovery(unittest.TestCase):
    def test_copied_part(self):
        data = log([record(t, t, 0, 0, fix) for t, fix in
                    [(1, 1), (2, 0), (3, 1), (20, 1)]])
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "gnss_1.part"
            dest = path.with_suffix(".gpx")

            def attempt(raw, success=False):
                path.write_bytes(raw)
                result = subprocess.run([sys.executable, "-B", SCRIPT, "--copied-part", path,
                                         "--output", dest, "--gap-ms", "10"], capture_output=True)
                self.assertEqual(result.returncode, 0 if success else 1, result.stderr)
                self.assertEqual(path.read_bytes(), raw)

            for bad in (data[:12], data[:-1], data[:-1] + b"X" + data, log([]) + data):
                attempt(bad)
                self.assertFalse(dest.exists())
            for raw in (data, data + data):
                attempt(raw, True)
                xml = ET.parse(dest)
                self.assertEqual(xml.findtext(".//{*}name"), "Recovered - incomplete")
                self.assertEqual([len(s) for s in xml.findall(".//{*}trkseg")], [1, 1, 1])
                self.assertFalse(xml.findall(".//{*}time"))
                dest.unlink()
            dest.write_bytes(b"keep")
            attempt(data)
            self.assertEqual(dest.read_bytes(), b"keep")


if __name__ == "__main__":
    unittest.main()
