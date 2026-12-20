"""Compare runtime GPX with the compiled recording scenario at the same fix."""
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from gpx_preview import Preview

track = Path(__file__).with_name("demo_track.gpx")
source = track.read_bytes()
rmc = "$GNRMC,120001,A,4500.015,N,01000.000,E,1,0,230324*00"
session = Preview()
session.load(track, ["3:left"])
turn, meters, pixels = session.render(rmc)
assert (turn, meters) == ("left", 84)
digest = 2166136261
for pixel in pixels:
    for value in (pixel & 255, pixel >> 8):
        digest = ((digest ^ value) * 16777619) & 0xffffffff
events = Path(sys.argv[1]).read_text().splitlines()
start = events.index("DEMO route left 84 m")
frame = next(line for line in events[start:] if line.startswith("DEMO RGB565"))
assert frame == f"DEMO RGB565 arrow {digest:08x}", (frame, hex(digest))

with tempfile.TemporaryDirectory() as tmp:
    bad = Path(tmp) / "broken.gpx"
    invalid = source.replace(b"10.0010", b"invalid")
    bad.write_bytes(invalid)
    try:
        session.load(bad, ["3:right"])
    except ValueError as error:
        assert "point 5" in str(error)
    else:
        raise AssertionError("partially valid GPX accepted")
    assert bad.read_bytes() == invalid
    fresh = rmc.replace("120001", "120002").replace("*00", "*03")
    again, distance, image = session.render(fresh)
    assert (again, distance, bytes(image)) == (turn, meters, bytes(pixels))
    session.load(track, ["3:right"])
    try:
        session.render(rmc[:-2] + "FF")
    except ValueError:
        pass
    else:
        raise AssertionError("stale cue after replacement")
    new_turn, new_meters, new_pixels = session.render(rmc)
    assert (new_turn, new_meters) == ("right", 84) and bytes(new_pixels) != bytes(pixels)
assert track.read_bytes() == source
print("PASS: runtime GPX matches recording-loop RGB565 digest and survives invalid replacement")
