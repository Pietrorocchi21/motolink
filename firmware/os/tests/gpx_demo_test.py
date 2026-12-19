"""Exercise the CLI and compile its output with the production NMEA adapter."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

from export_gnss_log_v1_test import log, record

root = Path(__file__).resolve().parents[1]
fixture = root / "tests/demo_track.gpx"
cli = [sys.executable, str(root / "tools/gpx_demo.py")]
with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    track = work / "test.gpx"
    original = fixture.read_text()

    def reject(xml, turn, expected):
        track.write_text(xml)
        result = subprocess.run(cli + [track, "--turn", turn], capture_output=True, text=True)
        assert result.returncode and expected in result.stderr and not result.stdout, result

    reject(original.replace("<trkpt ", '<trkpt xmlns="" ', 1), "3:left", "namespace")
    reject(original.replace("45.0005", "nan"), "3:left", "invalid")
    reject(original, "6:left", "interior")
    reject(original, "3:auto", "POINT:left")
    reject(original.replace("</trkseg>", "</trkseg><trkseg/>"), "3:right", "continuous")
    reject(original.replace("45.0005", "45.0000"), "3:right", "repeated")
    reject(original.replace("45.0005", "45.1"), "3:right", "gap")
    reject(original.replace("45.0005", "49.0"), "3:right", "100 km")
    for size in (2, 513):
        reject("<gpx><trk><trkseg>" + "<trkpt/>" * size + "</trkseg></trk></gpx>",
               "3:right", "3 to 512")
    shutil.copytree(root / "include", work / "include")
    output = work / "include/motolink/demo_primary.inc"
    left = subprocess.check_output(cli + [fixture, "--turn", "3:left"])
    assert b"TurnCue::left" in left and b"TurnCue::right" not in left
    # Feed the production adapter from a finalized synthetic V1 recording.
    recording = work / "trip.bin"
    coords = [(450000000, 100000000), (450005000, 100000000),
              (450010000, 100000000), (450010000, 100005000),
              (450010000, 100010000)]
    samples = [record(i * 100, lat, lon, 0, 1) for i, (lat, lon) in enumerate(coords)]

    def export(rows):
        recording.write_bytes(log(rows, start=0, stop=400))
        return subprocess.check_output([sys.executable, root / "tools/export_gnss_gpx_v1.py",
                                        recording, "--gap-ms", "150"], text=True)

    interrupted = export(samples[:2] + [record(150, 2147483647, 2147483647, -1, 0)] + samples[2:])
    segments = ET.fromstring(interrupted).findall(".//{*}trkseg")
    positions = [[(point.get("lat"), point.get("lon")) for point in segment] for segment in segments]
    expected = [(f"{lat / 1e7:.7f}", f"{lon / 1e7:.7f}") for lat, lon in coords]
    assert positions == [expected[:2], expected[2:]]
    reject(interrupted, "3:right", "continuous")

    track.write_text(export(samples))
    route = subprocess.check_output(cli + [track, "--turn", "3:right"])
    assert route == subprocess.check_output(cli + [fixture, "--turn", "3:right"])
    output.write_bytes(route)
    source = work / "test.cpp"
    source.write_text(r"""
#include "motolink/gnss_demo_route.hpp"
#include <cassert>
#include <cstdio>
using namespace motolink;
int main() {
  Nmea receiver;
  GnssDemoRoute demo;
  const char body[] = "GNRMC,120000,A,4500.015,N,01000.000,E,1,0,230324";
  unsigned checksum = 0;
  for (char c : body) checksum ^= c;
  char line[100];
  std::snprintf(line, sizeof line, "$%s*%02X\r\n", body, checksum);
  for (const char* p = line; *p; ++p) receiver.feed(*p, 100);
  demo.toggle_layout();
  auto view = demo.update(receiver, 100);
  assert(view.cue.turn == TurnCue::right && view.cue.meters == 84);
  MapSlice slice{};
  assert(make_map_slice(view, demo.geometry(), slice) && slice.count == 2);
  assert(demo.geometry().count == 5 && demo.geometry().turn_vertex == 2);
}
""")
    subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                    "-I", work / "include", source, root / "src/nmea.cpp",
                    "-o", work / "test"], check=True)
    subprocess.run([work / "test"], check=True)
print("PASS: V1 to GPX to NMEA demo, explicit right at 84 m")
