"""Convert one continuous GPX track to the private gnss-demo build include."""
import argparse
import math
from pathlib import Path
import re
import xml.etree.ElementTree as ET


def coordinate(value):
    # GPX uses XML Schema decimal. Python float also accepts digit separators.
    value = value.strip(" \t\r\n")
    if not re.fullmatch(r"[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)", value):
        raise ValueError("invalid decimal")
    return float(value)


def geometry(path, maneuvers):
    if not maneuvers:
        raise ValueError("explicit maneuvers required")
    root = ET.parse(path).getroot()
    ns = root.tag[:-3]
    if root.tag != ns + "gpx" or ns not in ("", "{http://www.topografix.com/GPX/1/0}",
                                           "{http://www.topografix.com/GPX/1/1}"):
        raise ValueError("expected GPX 1.0 or 1.1")
    tracks = root.findall(ns + "trk")
    segments = root.findall(ns + "trk/" + ns + "trkseg")
    if len(tracks) != 1 or len(segments) != 1 or root.findall(ns + "rte"):
        raise ValueError("use one continuous track with one trkseg and no additional routes")
    nodes = segments[0].findall(ns + "trkpt")
    # Never discard points hidden by a namespace or malformed nesting.
    for tag, expected in (("trk", 1), ("trkseg", 1), ("trkpt", len(nodes))):
        if sum(node.tag.split("}")[-1] == tag for node in root.iter()) != expected:
            raise ValueError(f"unexpected {tag} namespace or nesting")
    if not 3 <= len(nodes) <= 512:
        raise ValueError(f"expected 3 to 512 track points, received {len(nodes)}")
    turns = ["none"] * len(nodes)
    for item in maneuvers:
        if not re.fullmatch(r"[1-9][0-9]*:(left|right|straight)", item):
            raise ValueError("use --turn POINT:left, POINT:right or POINT:straight")
        number, direction = item.split(":")
        index = int(number) - 1
        if not 0 < index < len(nodes) - 1:
            raise ValueError(f"turn must be at an interior point 2..{len(nodes)-1}")
        if turns[index] != "none":
            raise ValueError(f"duplicate turn at point {number}")
        turns[index] = direction

    points, chain = [], [0]
    for i, node in enumerate(nodes, 1):
        try:
            lat, lon = (coordinate(node.attrib[key]) for key in ("lat", "lon"))
        except (ValueError, KeyError):
            raise ValueError(f"missing or invalid coordinates at point {i}") from None
        if not (-90 < lat < 90 and -180 <= lon <= 180):
            raise ValueError(f"invalid or polar coordinates at point {i}")
        if not points:
            lat0, lon0 = lat, lon
            scale = 111320000 * math.cos(math.radians(lat0))
        if abs(lon - lon0) > 180:
            raise ValueError(f"longitude discontinuity at point {i}")
        x, y = round((lon - lon0) * scale), round((lat - lat0) * 111320000)
        if max(abs(x), abs(y)) > 100000000:
            raise ValueError(f"point {i} exceeds the local 100 km axis limit")
        if points:
            distance = round(math.hypot(x - points[-1][0], y - points[-1][1]))
            if not distance or distance > 1000000:
                raise ValueError(f"point {i}: repeated point or gap over 1 km")
            chain.append(chain[-1] + distance)
        points.append((x, y))
    return points, chain, turns, lat0, lon0, scale


def convert(path, maneuvers):
    points, chain, turns, lat0, lon0, scale = geometry(path, maneuvers)
    return """inline const DemoItinerary& demo_primary() {
  static constexpr MapPointMm points[] = {%s};
  static constexpr uint32_t chain[] = {%s};
  static constexpr TurnCue turns[] = {%s};
  static constexpr DemoItinerary route = {points, chain, turns, %d, %r, %r, %r};
  return route;
}
""" % (",".join("{%d,%d}" % p for p in points), ",".join(map(str, chain)),
       ",".join("TurnCue::" + t for t in turns), len(points), lat0, lon0, scale)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("track", type=Path)
    parser.add_argument("--turn", action="append", required=True,
                        help="one-based interior track point and direction, e.g. 3:right")
    args = parser.parse_args()
    try:
        print(convert(args.track, args.turn))
    except (OSError, ValueError, ET.ParseError) as error:
        parser.error(str(error))
