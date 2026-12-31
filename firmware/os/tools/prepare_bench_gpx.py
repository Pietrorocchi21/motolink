"""Prepare a new geometry-only GPX for the experimental GPX_LOAD 3 LEFT command."""
import argparse
from decimal import Decimal
from io import BytesIO
from pathlib import Path
import xml.etree.ElementTree as ET

from gpx_demo import geometry


def exact(value, index):
    # geometry already checked the decimal syntax. Never serialize a float.
    number = format(Decimal(value.strip()), "f")
    if "." in number:
        number = number.rstrip("0").rstrip(".")
    if len(number.partition(".")[2]) > 7:
        raise ValueError(f"point {index}: more than 7 decimal places would require rounding")
    return number


def prepare(source, output, turns):
    if not turns:
        raise ValueError("missing maneuver: geometry alone gives no instructions, specify --turn 3:left")
    if len(turns) != 1:
        raise ValueError("only one explicit maneuver is supported")
    if turns != ["3:left"]:
        raise ValueError("USB bench supports only --turn 3:left")
    payload, directions = canonical(source, turns)
    with output.open("xb") as stream:
        stream.write(payload)
    return len(directions)


def canonical(source, turns):
    data = source.read_bytes()
    root = ET.fromstring(data)
    if any((name.text or "").strip() == "Recovered - incomplete"
           for name in root.findall("./{*}trk/{*}name")):
        raise ValueError("recovered incomplete recording")
    _, _, directions, *_ = geometry(BytesIO(data), turns)
    points = root.findall("./{*}trk/{*}trkseg/{*}trkpt")
    lines = ['<gpx xmlns="http://www.topografix.com/GPX/1/1" version="1.1" creator="Bench">',
             "<trk><trkseg>"]
    for i, point in enumerate(points, 1):
        lat, lon = (exact(point.attrib[key], i) for key in ("lat", "lon"))
        lines.append(f'<trkpt lat="{lat}" lon="{lon}"/>')
    lines.append("</trkseg></trk></gpx>")
    payload = ("\n".join(lines) + "\n").encode("ascii")
    if len(payload) > 65536:
        raise ValueError("output exceeds 65536 bytes")
    return payload, directions


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--turn", action="append", metavar="3:left")
    args = parser.parse_args()
    try:
        count = prepare(args.source, args.output, args.turn)
    except (OSError, ValueError, ET.ParseError, LookupError) as exc:
        parser.error(str(exc))
    name = args.output.name.upper()
    slot = name[4:5] if len(name) == 9 and name.startswith("DEMO") and name.endswith(".GPX") else ""
    if not slot or slot not in "123456789":
        name, slot = "DEMO.GPX", ""
    print(f"{count} points, geometry only. No elevation, timestamps or metadata. "
          f"Use {name} and issue GPX_LOAD 3 LEFT{' ' + slot if slot else ''} explicitly.")
