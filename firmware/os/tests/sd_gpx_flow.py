"""Check a simulated integrated trip on an isolated copy of the logs directory."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

from storage_log_validator_test import log_blob


def run(tool, path, expected):
    result = subprocess.run([sys.executable, "-B", "tools/" + tool, path, "--gap-ms", "5000"],
                            capture_output=True, timeout=15)
    assert result.returncode == expected, result
    return result.stdout


def snapshot(root):
    return {p.name: (p.read_bytes(), p.stat().st_mtime_ns) for p in root.iterdir()}


with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    data = Path(sys.argv[1]).read_bytes()
    (root / "gnss_0.bin").write_bytes(data)
    (root / "gnss_1.part").write_bytes(data)
    (root / "gnss_2.bin").write_bytes(data[:-1] + bytes([data[-1] ^ 1]))
    (root / "gnss_3.bin").write_bytes(log_blob(record_size=22))
    before = snapshot(root)
    report = json.loads(run("audit_log_directory_v1.py", root, 1))
    rows = report["logs"]
    assert [r["status"] for r in rows] == ["valid", "pending", "invalid", "valid"], rows
    assert [r.get("gpx_ready") for r in rows] == [True, None, None, False], rows
    assert rows[0]["points"] == 3
    for row in rows:
        ready = row.get("gpx_ready") is True
        xml = run("export_gnss_gpx_v1.py", root / row["file"], 0 if ready else 1)
        if ready:
            assert [len(s) for s in ET.fromstring(xml).findall(".//{*}trkseg")] == [1, 2]
        else:
            assert not xml
    result = subprocess.run([sys.executable, "-B", "tools/inspect_pending_log_v1.py",
                             "--copied-part", root / "gnss_1.part", "--gnss-points",
                             "--gap-ms", "5000"], capture_output=True, check=True)
    summary, *points = map(json.loads, result.stdout.splitlines())
    assert summary["points"] == 3 and not summary["gpx_ready"] and not summary["published"]
    assert [p["segment"] for p in points] == [1, 2, 2]
    assert all(p["incomplete"] for p in points)
    assert snapshot(root) == before
    print("PASS: mixed SD copy, one eligible trip, two GPX segments, unchanged originals")
