import io
from pathlib import Path
import tempfile
import subprocess
import sys
import unittest
from unittest.mock import patch
import shutil
import export_gnss_gpx_v1 as exporter
import xml.etree.ElementTree as ET

from export_gnss_log_v1_test import record, log
from export_gnss_gpx_v1 import export_gpx
from validate_log_v1 import InvalidLog

NS = {"g": "http://www.topografix.com/GPX/1/1"}
SCRIPT = Path(__file__).resolve().parents[1] / "tools/export_gnss_gpx_v1.py"


class GpxExport(unittest.TestCase):
    def test_rollover_threshold_and_explicit_no_fix(self):
        points = [
            record(0xFFFFFFA0, -1, 1800000000, 0, 1),
            record(4, 1, -1800000000, 2, 1),  # exactly 100 ms through wrap
            record(105, 2, 0, 0, 2),  # 101 ms: split
            record(106, 2147483647, 0, -1, 0),  # no fix: split even 1 ms away
            record(107, 3, 0, 0, 1),
        ]
        output = io.StringIO()
        export_gpx(io.BytesIO(log(points, stop=107)), output, 100)
        gpx = ET.fromstring(output.getvalue())
        self.assertEqual(gpx.attrib["version"], "1.1")
        segments = gpx.findall("g:trk/g:trkseg", NS)
        positions = [[p.attrib for p in segment] for segment in segments]
        self.assertEqual(positions, [
            [{"lat": "-0.0000001", "lon": "-180.0000000"},
             {"lat": "0.0000001", "lon": "-180.0000000"}],
            [{"lat": "0.0000002", "lon": "0.0000000"}],
            [{"lat": "0.0000003", "lon": "0.0000000"}],
        ])
        self.assertEqual(gpx.findall(".//g:time", NS), [])
        self.assertEqual(len(gpx.findall(".//g:ele", NS)), 4)

    def test_exclusive_destination_after_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "gnss_0.bin"
            dest = source.with_suffix(".gpx")
            cmd = [sys.executable, "-B", str(SCRIPT), str(source), "--gap-ms", "100"]
            save = cmd + ["--output", str(dest)]
            data = log([record(1, 0, 1, 0, 1)])
            source.write_bytes(data[:-1])
            self.assertNotEqual(subprocess.run(save, capture_output=True).returncode, 0)
            self.assertFalse(dest.exists())
            source.write_bytes(data)
            expected = subprocess.check_output(cmd)
            self.assertEqual(subprocess.check_output(save), b"")
            self.assertEqual(dest.read_bytes(), expected.replace(b"\r\n", b"\n"))
            dest.write_bytes(b"previous")
            result = subprocess.run(save, capture_output=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(b"already exists", result.stderr)
            self.assertEqual(dest.read_bytes(), b"previous")
            self.assertEqual(source.read_bytes(), data)

    def test_publication_boundary(self):
        copy = shutil.copyfileobj
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "gnss_0.bin"
            dest = source.with_suffix(".gpx")
            source.write_bytes(log([record(1, 0, 1, 0, 1)]))
            args = [str(SCRIPT), str(source), "--gap-ms", "100", "--output", str(dest)]

            def interrupted(src, out, *rest, **kwargs):
                if not isinstance(src.read(0), str):
                    return copy(src, out, *rest, **kwargs)
                out.write(src.read(12))
                out.flush()
                raise KeyboardInterrupt

            with patch.object(sys, "argv", args), patch.object(shutil, "copyfileobj", interrupted):
                with self.assertRaises(KeyboardInterrupt):
                    exporter.main()
            self.assertEqual(list(Path(tmp).iterdir()), [source])

            def concurrent(src, out, *rest, **kwargs):
                copy(src, out, *rest, **kwargs)
                if isinstance(src.read(0), str):
                    with dest.open("xb") as competitor:
                        competitor.write(b"other")

            with patch.object(sys, "argv", args), patch.object(shutil, "copyfileobj", concurrent), \
                    patch.object(sys, "stderr", io.StringIO()):
                with self.assertRaises(SystemExit) as result:
                    exporter.main()
            self.assertEqual(result.exception.code, 1)
            self.assertEqual(dest.read_bytes(), b"other")
            self.assertEqual(set(Path(tmp).iterdir()), {source, dest})

    def test_bad_input_never_releases_partial_xml(self):
        a = record(1, 0, 1, 0, 1)
        for data in (log([a])[:-1], log([a])[:-1] + b"x", log([bytes(20)], 20),
                     log([]), log([record(1, 99, 99, 0, 0)]),
                     log([a, a]), log([a, record(0, 0, 0, 0, 1)]),
                     log([a, record(2, 0, 1800000001, 0, 1)]),
                     log([a, record(2, 0, 0, 0, 4)])):
            with self.subTest(data=data):
                output = io.StringIO()
                with self.assertRaises(InvalidLog):
                    export_gpx(io.BytesIO(data), output, 100)
                self.assertEqual(output.getvalue(), "")

    def test_cli_rejects_pending_and_requires_threshold(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "pending.PART"
            path.write_bytes(log([record(1, 0, 1, 0, 1)]))
            for options, label in (([], b"--gap-ms"), (["--gap-ms", "0"], b"between"),
                                   (["--gap-ms", "100"], b"not published")):
                run = subprocess.run([sys.executable, "-B", str(SCRIPT), str(path), *options],
                                     capture_output=True, check=False)
                self.assertNotEqual(run.returncode, 0)
                self.assertEqual(run.stdout, b"")
                self.assertIn(label, run.stderr)


if __name__ == "__main__":
    unittest.main()
