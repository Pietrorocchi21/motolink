"""Check explicit turns against a temporary host build of the firmware session."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

from prepare_bench_gpx import canonical


def check(source, turns):
    payload, directions = canonical(source, turns)
    codes = "".join(direction[0].upper() for direction in directions)
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "preflight"
        subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                        "-I", root / "include", root / "tools/preflight_gpx.cpp",
                        "-o", binary], check=True)
        result = subprocess.run([binary, codes], input=payload, stdout=subprocess.PIPE)
        if result.returncode:
            raise ValueError("firmware rejected the normalized track or maneuver list")
    offsets = [int(value) for value in result.stdout.split()]
    if len(offsets) != len(directions):
        raise ValueError("firmware point count mismatch")
    return dict(points=len(offsets), firmware_session="accepted_on_host",
                usb_command="GPX_LOAD 3 LEFT" if turns == ["3:left"] else None,
                maneuvers=[dict(point=i+1, vertex=i, turn=turn, chain_mm=offsets[i])
                           for i, turn in enumerate(directions) if turn != "none"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("source", type=Path)
    parser.add_argument("--turn", action="append", required=True, metavar="POINT:DIRECTION")
    args = parser.parse_args()
    try:
        print(json.dumps(check(args.source, args.turn), indent=2))
    except (OSError, ValueError, ET.ParseError, LookupError, subprocess.CalledProcessError) as exc:
        parser.error(str(exc))
