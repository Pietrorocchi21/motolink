"""Preview a local GPX against one synthetic RMC sentence on a POSIX host."""
import argparse
import ctypes as c
from pathlib import Path
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET

from gpx_demo import geometry

ROOT = Path(__file__).resolve().parents[1]


class Preview:
    def __init__(self):
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            shutil.copytree(ROOT / "include", work / "include")
            (work / "include/motolink/demo_primary.inc").write_text(
                "static DemoItinerary host_route{};\n"
                "inline const DemoItinerary& demo_primary() { return host_route; }\n")
            lib = work / "preview.so"
            subprocess.run(["c++", "-std=c++11", "-shared", "-fPIC", "-Wall", "-Wextra",
                            "-Werror", "-I", work / "include", ROOT / "tools/gpx_preview.cpp",
                            ROOT / "src/nmea.cpp", "-o", lib], check=True)
            self.api = c.CDLL(str(lib))
        self.api.activate.argtypes = [c.c_uint, c.POINTER(c.c_int32), c.POINTER(c.c_uint32),
                                      c.c_char_p, c.c_double, c.c_double, c.c_double]
        self.api.activate.restype = c.c_bool
        self.api.render_fix.argtypes = [c.c_char_p, c.POINTER(c.c_uint16), c.POINTER(c.c_uint32)]
        self.api.render_fix.restype = c.c_char_p

    def load(self, track, maneuvers):
        points, chain, turns, lat, lon, scale = geometry(track, maneuvers)
        n = len(points)
        xy = (c.c_int32 * (2*n))(*(v for pair in points for v in pair))
        directions = "".join(turn[0].upper() for turn in turns).encode("ascii")
        if not self.api.activate(n, xy, (c.c_uint32 * n)(*chain), directions, lat, lon, scale):
            raise ValueError("route rejected")

    def render(self, sentence):
        if any(ch in sentence for ch in "\r\n\0"):
            raise ValueError("expected one NMEA line")
        pixels, meters = (c.c_uint16 * (240*240))(), c.c_uint32()
        turn = self.api.render_fix((sentence + "\r\n").encode("ascii"), pixels, c.byref(meters))
        if not turn:
            raise ValueError("no confirmed instruction for this fix")
        return turn.decode("ascii"), meters.value, pixels


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("track", type=Path)
    parser.add_argument("--turn", action="append", required=True)
    parser.add_argument("--rmc", required=True, help="single checksummed RMC sentence")
    parser.add_argument("--ppm", type=Path, help="new local preview file")
    args = parser.parse_args()
    try:
        session = Preview()
        session.load(args.track, args.turn)
        turn, meters, pixels = session.render(args.rmc)
        if args.ppm:
            rgb = bytes(channel for p in pixels for channel in
                        ((p >> 11)*255//31, ((p >> 5) & 63)*255//63, (p & 31)*255//31))
            with args.ppm.open("xb") as output:
                output.write(b"P6\n240 240\n255\n" + rgb)
        print(f"GNSS simulation: {turn} {meters} m")
    except (OSError, ValueError, ET.ParseError) as error:
        parser.error(str(error))
