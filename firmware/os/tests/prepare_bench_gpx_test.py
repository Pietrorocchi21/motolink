"""CLI checks, including exclusive creation and exact coordinate preservation."""
from decimal import Decimal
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
