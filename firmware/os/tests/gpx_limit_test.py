"""Exercise the offline converter, optionally building the full synthetic route."""
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
ns = "{http://www.topografix.com/GPX/1/1}"
tree = ET.parse(root / "tests/curve_track.gpx")
segment = tree.find(f"{ns}trk/{ns}trkseg")
assert len(segment) == 5
turns = ["--turn", "3:left", "--turn", "256:right", "--turn", "511:left"]
with tempfile.TemporaryDirectory() as tmp:
    track = Path(tmp) / "synthetic.gpx"
    cli = [sys.executable, "-B", root / "tools/gpx_demo.py", track, *turns]
    # Continue east, then south from vertex 256 and east again from 511.
    for i in range(6, 514):
        lat = 45.001 - 0.0001 * max(0, min(i, 511) - 256)
        lon = 10.001 + 0.0001 * (min(i, 256) - 5 + max(0, i - 511))
        ET.SubElement(segment, ns + "trkpt", lat=f"{lat:.5f}", lon=f"{lon:.5f}")
        if i == 512:
            tree.write(track)
            code = subprocess.check_output(cli, text=True)
            labels = code.split("turns[] = {")[1].split("};")[0].split(",")
            assert len(labels) == 512
            assert [(n, t) for n, t in enumerate(labels, 1) if t != "TurnCue::none"] == [
                (3, "TurnCue::left"), (256, "TurnCue::right"), (511, "TurnCue::left")]
            if sys.argv[1:] == ["--build"]:
                subprocess.run(["bash", "tools/build_bench_matrix.sh", "n16r8-nav",
                                "--gpx", track, *turns], cwd=root, check=True)
    tree.write(track)
    bad = subprocess.run(cli, capture_output=True)
    assert bad.returncode == 2 and b"received 513" in bad.stderr and not bad.stdout
if sys.argv[1:] == ["--emit"]:
    sys.stdout.write(code)
    sys.exit(0)
print("PASS: 512 GPX points, three explicit turns, 513 rejected with empty stdout")
