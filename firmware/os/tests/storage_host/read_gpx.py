"""Only complete synthetic worker results may reach the host route parser."""
import io
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

tests = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(tests.parent / "tools"))
from gpx_preview import Preview

session = Preview()


def load(path, direction):
    result = subprocess.run([sys.argv[1], path], capture_output=True, timeout=10)
    if result.returncode:
        assert result.returncode == 2 and result.stdout == b"", result
        return "read failure"
    try:
        session.load(io.BytesIO(result.stdout), [f"3:{direction}"])
    except (ValueError, ET.ParseError):
        return "invalid route"
    return "loaded"


def fix(second):
    body = f"GNRMC,1200{second:02d},A,4500.015,N,01000.000,E,1,0,230324"
    checksum = 0
    for byte in body.encode("ascii"):
        checksum ^= byte
    turn, distance, pixels = session.render(f"${body}*{checksum:02X}")
    return turn, distance, bytes(pixels)


track = tests / "demo_track.gpx"
source = track.read_bytes()
assert load(track, "left") == "loaded"
reference = fix(1)
assert reference[:2] == ("left", 84)
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "candidate.gpx"
    assert load(path, "right") == "read failure" and not path.exists()
    assert fix(2) == reference
    for second, data, error in (
        (3, source.ljust(1025), "read failure"),
        (4, source.replace(b"10.0010", b"bad"), "invalid route"),
        (5, source[:-10], "invalid route"),
    ):
        path.write_bytes(data)
        assert load(path, "right") == error
        assert path.read_bytes() == data and fix(second) == reference
    path.write_bytes(source.ljust(1024))
    assert load(path, "right") == "loaded"
    try:
        session.render("$GNRMC,,V,,,,,,,,,,N*4D")
    except ValueError:
        pass
    else:
        raise AssertionError("unconfirmed fix produced a cue")
    updated = fix(6)
    assert updated[:2] == ("right", 84) and updated[2] != reference[2]
assert track.read_bytes() == source
print("PASS: exclusive SD simulation, bounded GPX, host validation and fresh RGB565 cue")
