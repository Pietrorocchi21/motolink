"""Host proof for one external Valhalla route example, not a general adapter."""

import json
import math
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests" / "navigation_render_host"))
from render import part, render  # noqa: E402


def decode(shape):
    if not isinstance(shape, str) or not 1 <= len(shape) <= 8192:
        raise ValueError("invalid shape size")
    values, value, shift = [], 0, 0
    for char in shape:
        byte = ord(char) - 63
        if not 0 <= byte <= 63 or shift > 30:
            raise ValueError("invalid polyline")
        value |= (byte & 31) << shift
        if byte & 32:
            shift += 5
            continue
        values.append(~(value >> 1) if value & 1 else value >> 1)
        if len(values) > 1024:
            raise ValueError("too many vertices")
        value = shift = 0
    if shift or len(values) % 2:
        raise ValueError("truncated shape")
    points, lat, lon = [], 0, 0
    for i in range(0, len(values), 2):
        lat += values[i]
        lon += values[i+1]
        if abs(lat) > 90_000_000 or abs(lon) > 180_000_000:
            raise ValueError("coordinate out of range")
        points.append((lat, lon))
    return points


def prepare(route):
    trip = route["trip"]
    if trip["status"] != 0 or len(trip["legs"]) != 1:
        raise ValueError("expected one successful leg")
    leg, = trip["legs"]
    points = decode(leg["shape"])
    expected = [(1, 0, 9), (8, 9, 10), (4, 10, 10)]
    maneuvers = [(m["type"], m["begin_shape_index"], m["end_shape_index"]) for m in leg["maneuvers"]]
    if len(points) != 11 or maneuvers != expected:
        raise ValueError("unexpected vertices, index or maneuver for this single fixture")
    # Normalize geometry from latitude/longitude into cumulative path lengths.
    path = [0.0]
    for (x, y), (a, b) in zip(points, points[1:]):
        if (x, y) == (a, b):
            raise ValueError("duplicate vertex")
        f = math.pi / 180_000_000
        h = math.sin((a-x)*f/2)**2 + math.cos(x*f)*math.cos(a*f)*math.sin((b-y)*f/2)**2
        path.append(path[-1] + 2 * 6371000 * math.asin(math.sqrt(min(1.0, h))))
    mm = [round(distance*1000) for distance in path]
    if mm[-1] > 0xFFFFFFFF or any(b <= a for a, b in zip(mm, mm[1:])):
        raise ValueError("unsupported chainage")
    return mm


def main():
    source, out = map(Path, sys.argv[1:])
    # Input is the tutorial source captured separately, not bundled or fetched here.
    section = source.read_text(encoding="utf-8").split("### Assess the response", 1)[1]
    raw = re.search(r"```json\s*(\{.*?\})\s*```", section, re.S)
    route = json.loads(raw[1])
    mm = prepare(route)
    assert abs((mm[9]-mm[6])-86060) <= 2000 and abs((mm[9]-mm[8])-50810) <= 2000
    # Deliberately break both independent components; no output should be produced.
    leg = route["trip"]["legs"][0]
    shape = leg["shape"]
    for field, key, wrong in ((leg, "shape", shape[:-1] + "_"),
                               (leg["maneuvers"][1], "begin_shape_index", 99),
                               (leg["maneuvers"][1], "type", 99)):
        old = field[key]
        field[key] = wrong
        try:
            prepare(route)
        except ValueError:
            pass
        else:
            raise AssertionError(f"accepted invalid {key}")
        finally:
            field[key] = old

    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as work:
        exe = Path(work) / "route"
        subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                        "-I" + str(ROOT/"include"), str(ROOT/"tests/navigation_render_host/published_route.cpp"),
                        "-o", str(exe)], check=True)
        meters = [math.ceil((mm[9]-mm[i])/1000) for i in (6, 8)]
        args = [len(mm), 9, *meters, *mm]
        result = subprocess.run([str(exe)], input=" ".join(map(str, args)), text=True,
                                capture_output=True, check=True)
    frames = [json.loads(line) for line in result.stdout.splitlines()]
    assert [f["label"] for f in frames] == ["v6", "v8", "gps-lost", "waiting", "v9", "arrival"]
    html = (ROOT / "tools/Omniriq-One-Navigazione.html").read_text(encoding="utf-8")
    art, arrow = part(html, "art"), part(html, "cue-arrow")
    for frame in frames:
        svg = render(frame, art, arrow)
        ET.ElementTree(svg).write(out/(frame["label"]+".svg"), encoding="utf-8")
    (out/"report.json").write_text(json.dumps({"vertices": len(mm), "remaining_mm": [mm[9]-mm[i] for i in (6, 8, 9)],
                                               "frames": frames}, indent=2)+"\n", encoding="utf-8")
    print((out/"report.json").read_text(encoding="utf-8"))


if __name__ == "__main__":
    main()
