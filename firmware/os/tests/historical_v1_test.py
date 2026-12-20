"""Run from firmware/os with python3 tests/historical_v1_test.py."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile

# Synthetic output of tests/gnss_v1_bridge_test.cpp at
# a48d6d3ce19d7dbcea7dc2f6de47e2a49ffc75e5. Independent of today's writer.
V1 = bytes.fromhex(
    "4c544f4d 0100 1600 01000000 5a000000 6e000000 eeb107bf "
    "64000000 00f2d8f8 803bb16a 7201 c501 f3ff 02080900"
)
TOOLS = Path(__file__).resolve().parents[1] / "tools"


def check(data, supported):
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "trip.bin"
        path.write_bytes(data)
        original = path.stat()
        for tool in ("validate_log_v1.py", "export_gnss_log_v1.py"):
            result = subprocess.run(
                [sys.executable, "-B", TOOLS / tool, path], cwd=directory,
                capture_output=True, text=True, timeout=10,
            )
            assert list(path.parent.iterdir()) == [path]
            assert path.read_bytes() == data
            assert path.stat().st_mtime_ns == original.st_mtime_ns
            assert path.stat().st_ino == original.st_ino
            if not supported:
                assert result.returncode == 1 and not result.stdout, result
                assert "unsupported log version: 2" in result.stderr, result
            elif tool == "validate_log_v1.py":
                result.check_returncode()
                assert json.loads(result.stdout) == dict(
                    version=1, type="gnss", records=1, crc32="bf07b1ee",
                    start_ms=90, end_ms=110,
                )
            else:
                result.check_returncode()
                assert result.stdout.splitlines()[1:] == [
                    "100,2,-12.0000000,179.0000000,37.0,8"
                ]


if __name__ == "__main__":
    if len(sys.argv) == 2:
        assert Path(sys.argv[1]).read_bytes() == V1, "writer drift on historical input"
    check(V1, True)
    check(V1[:4] + b"\x02\x00" + V1[6:], False)
