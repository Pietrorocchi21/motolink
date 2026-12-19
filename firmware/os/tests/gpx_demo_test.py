"""Exercise the CLI and compile its output with the production NMEA adapter."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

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
    output.write_bytes(subprocess.check_output(cli + [fixture, "--turn", "3:right"]))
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
print("PASS: GPX to NMEA demo, explicit right at 84 m")
