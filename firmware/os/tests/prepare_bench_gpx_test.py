"""CLI checks, including exclusive creation and exact coordinate preservation."""
from decimal import Decimal
import json
from importlib.util import find_spec
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
cli = [sys.executable, "-B", root / "tools/prepare_bench_gpx.py"]
turn = ["--turn", "3:left"]
with tempfile.TemporaryDirectory() as folder:
    source = Path(folder) / "input.gpx"
    output = Path(folder) / "DEMO.GPX"

    def reject(reason, args=turn, target=output):
        before = source.read_bytes()
        result = subprocess.run([*cli, source, target, *args], capture_output=True, text=True)
        assert result.returncode and reason in result.stderr, result
        assert source.read_bytes() == before and not output.exists()

    xml = (root / "tests/demo_track.gpx").read_text()
    source.write_text(xml)
    reject("missing maneuver", [])
    reject("only one", turn * 2)
    reject("only --turn", ["--turn", "3:right"])
    reject("File exists", target=source)
    source.write_text(xml.replace("<trkseg>", "<trkseg></trkseg><trkseg>"))
    reject("continuous")
    for old, new, reason in [('lat="45.0000"', '', "coordinates"),
                             ("45.0005", "45.00050001", "rounding"),
                             ("<trk>", "<trk><name>Recovered - incomplete</name>", "incomplete")]:
        source.write_text(xml.replace(old, new))
        reject(reason)

    def track(n):
        points = ''.join(f'<trkpt lat="45.{i:07d}00" lon="10"><ele>2</ele></trkpt>' for i in range(n))
        return "<gpx><trk><trkseg>" + points + "</trkseg></trk></gpx>"

    source.write_text(track(3))
    reject("interior")
    source.write_text(track(513))
    reject("512")
    source.write_text(track(512))
    command = [*cli, source, output, *turn]
    subprocess.run(command, check=True)
    saved = output.read_bytes()
    assert subprocess.run(command, capture_output=True).returncode
    assert output.read_bytes() == saved and source.read_text() == track(512)

    def coords(path):
        return [(Decimal(p.attrib["lat"]), Decimal(p.attrib["lon"]))
                for p in ET.parse(path).findall(".//{*}trkpt")]
    assert coords(source) == coords(output) and b"<ele>" not in saved
print("PASS: exact GPX copy, explicit maneuver, no overwrite, 512/513 points")

with tempfile.TemporaryDirectory() as folder:
    source = Path(folder) / "turns.gpx"
    source.write_text("""<gpx><trk><trkseg>
        <trkpt lat="0" lon="0"/><trkpt lat="0.001" lon="0"/>
        <trkpt lat="0.001" lon="0.001"/><trkpt lat="0.002" lon="0.001"/>
        <trkpt lat="0.003" lon="0.001"/></trkseg></trk></gpx>""")
    before = source.read_bytes()
    verify = [sys.executable, "-B", root / "tools/preflight_gpx.py", source]
    turns = ["--turn", "4:straight", "--turn", "2:right", *turn]
    report = json.loads(subprocess.check_output(verify + turns))
    assert report["firmware_session"] == "accepted_on_host" and report["points"] == 5
    assert report["usb_command"] is None
    assert report["maneuvers"] == [
        dict(point=2, vertex=1, turn="right", chain_mm=111320),
        dict(point=3, vertex=2, turn="left", chain_mm=222640),
        dict(point=4, vertex=3, turn="straight", chain_mm=333960)]
    assert json.loads(subprocess.check_output(verify + turn))["usb_command"] == "GPX_LOAD 3 LEFT"
    duplicate = subprocess.run(verify + turns + ["--turn", "2:left"], capture_output=True)
    assert duplicate.returncode and not duplicate.stdout and b"duplicate turn" in duplicate.stderr
    def sentence(second, lat=None, lon=None):
        body = f"GNRMC,1200{second:02},A,0000.{lat},N,00000.{lon},E,1,0,230324"
        if lat is None:
            body = f"GNRMC,1200{second:02},V,,,,,,,230324,,,N"
        checksum = 0
        for byte in body.encode():
            checksum ^= byte
        return f"${body}*{checksum:02X}"

    if find_spec("PIL") is None:
        print("SKIP: optional PNG comparison requires Pillow")
    else:
        from PIL import Image
        sys.path.insert(0, str(root / "tools"))
        from gpx_preview import Preview
        from render_native_navigation import decode
        import struct
        preview = Path(folder) / "route.png"
        positions = [("030", "000"), ("060", "000"), ("060", "030"), ("090", "060")]
        fixes = [sentence(i, *pos) for i, pos in enumerate(positions, 1)]
        replay = [*verify, *turns, "--preview", preview]
        for line in fixes:
            replay.extend(["--rmc", line])
        frames = json.loads(subprocess.check_output(replay))["simulated_frames"]
        assert [(f["vertex"], f["turn"]) for f in frames] == [
            (1, "right"), (0, "none"), (2, "left"), (3, "straight")]
        assert frames[1]["meters"] == 0
        with Image.open(preview) as sheet:
            assert sheet.size == (240, 960)
            assert len({sheet.crop((0, y, 240, y+240)).tobytes() for y in range(0, 960, 240)}) == 4
            reference = Preview()
            reference.load(source, ["2:right", "3:left", "4:straight"])
            for i in (0, 2, 3):
                direction, meters, pixels = reference.render(fixes[i])
                assert (direction, meters) == (frames[i]["turn"], frames[i]["meters"])
                expected = decode(struct.pack("<57600H", *pixels))
                assert sheet.crop((0, 240*i, 240, 240*i+240)).tobytes() == expected.tobytes()
            recovered = sheet.crop((0, 480, 240, 720)).tobytes()
            guidance_colors = {decode(struct.pack("<H", p) * 57600).getpixel((0, 0))
                               for p in (0xBAFE, 0xF79F)}
        preview.unlink()
        # A verified loss must render and allow the next fix on this same route.
        lost = sentence(2)
        interrupted = [*verify, *turns, "--preview", preview, "--rmc", fixes[0], "--rmc", lost]
        broken = lost[:-2] + ("00" if lost[-2:] != "00" else "FF")
        bad = subprocess.run(interrupted + ["--rmc", broken], capture_output=True)
        assert bad.returncode and not preview.exists() and not bad.stdout
        result = subprocess.check_output(interrupted + ["--rmc", fixes[2]])
        sequence = json.loads(result)["simulated_frames"]
        assert [f["status"] for f in sequence] == ["guidance", "gps_missing", "guidance"]
        assert frames[1]["status"] == "matching"
        assert sequence[1]["turn"] == "none"
        assert sequence[0] == frames[0] and sequence[2] == frames[2]
        with Image.open(preview) as sheet:
            assert sheet.crop((0, 480, 240, 720)).tobytes() == recovered
            blank = sheet.crop((0, 240, 240, 480))
            assert all(color not in guidance_colors for _, color in blank.getcolors(57600))
        preview.unlink()
        demo = [*verify[:3], root / "tests/demo_left.gpx", *turn, "--preview", preview]
        for rmc in ("120001,A,4500.015", "120002,A,4500.036", "120003,A,4500.051"):
            body = f"GNRMC,{rmc},N,01000.000,E,1,0,230324"
            checksum = 0
            for byte in body.encode():
                checksum ^= byte
            demo.extend(["--rmc", f"${body}*{checksum:02X}"])
        expected = json.loads(subprocess.check_output(demo))
        with Image.open(preview) as strip:
            arrow = strip.copy()
        preview.unlink()
        paired = json.loads(subprocess.check_output(demo + ["--both-views"]))
        assert paired == expected
        assert [(f["turn"], f["meters"]) for f in paired["simulated_frames"]] == [
            ("left", 84), ("left", 45), ("left", 17)]
        with Image.open(preview) as sheet:
            assert sheet.size == (480, 750)
            assert sheet.crop((0, 30, 240, 750)).tobytes() == arrow.tobytes()
            for y in (30, 270, 510):
                a = sheet.crop((0, y, 240, y+240))
                b = sheet.crop((240, y, 480, y+240))
                assert a.crop((0, 0, 240, 170)).tobytes() == b.crop((0, 0, 240, 170)).tobytes()
                assert a.tobytes() != b.tobytes()
        preview.unlink()
        print("PASS: session replay, ambiguous vertex and pixel comparison")
    assert source.read_bytes() == before and list(source.parent.iterdir()) == [source]
print("PASS: offline maneuver indices and chainage, distinct USB capability")
