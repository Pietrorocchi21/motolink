"""Check explicit turns against a temporary host build of the firmware session."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

from prepare_bench_gpx import canonical


def check(source, turns, preview=None, fixes=(), both_views=False):
    if both_views and not preview:
        raise ValueError("--both-views requires --preview")
    if bool(preview) != bool(fixes) or len(fixes) > 12:
        raise ValueError("use --preview with 1 to 12 --rmc sentences")
    if any(not line.startswith(("$GNRMC,", "$GPRMC,")) or line.count("$") != 1 or
           not line.isascii() or not line.isprintable() for line in fixes):
        raise ValueError("expected one RMC sentence per --rmc")
    payload, directions = canonical(source, turns)
    codes = "".join(direction[0].upper() for direction in directions)
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "preflight"
        subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                        "-I", root / "include", root / "tools/preflight_gpx.cpp",
                        root / "src/nmea.cpp", "-o", binary], check=True)
        raw = Path(folder) / "frames.rgb565"
        columns = []
        for flags in ([[], ["--minimap"]] if both_views else [[]]):
            extra = [raw, *flags, *fixes] if preview else []
            result = subprocess.run([binary, codes, *extra], input=payload, stdout=subprocess.PIPE)
            if result.returncode == 2:
                raise ValueError("expected a checksummed RMC fix or explicit V at each step")
            if result.returncode:
                raise ValueError("firmware rejected the normalized track or maneuver list")
            if preview:
                if columns and result.stdout != reference:
                    raise ValueError("guidance differs between views")
                reference = result.stdout
                columns.append(raw.read_bytes())
    lines = result.stdout.decode().splitlines()
    offsets = [int(value) for value in lines[:len(directions)]]
    if len(offsets) != len(directions):
        raise ValueError("firmware point count mismatch")
    report = dict(points=len(offsets), firmware_session="accepted_on_host",
                usb_command="GPX_LOAD 3 LEFT" if turns == ["3:left"] else None,
                maneuvers=[dict(point=i+1, vertex=i, turn=turn, chain_mm=offsets[i])
                           for i, turn in enumerate(directions) if turn != "none"])
    if preview:
        from render_native_navigation import decode, Image, SIZE
        size = SIZE * SIZE * 2
        frames = lines[len(offsets):]
        if len(frames) != len(fixes) or any(len(c) != size * len(frames) for c in columns):
            raise ValueError("incomplete preview")
        header = 30 if both_views else 0
        sheet = Image.new("RGB", (SIZE * len(columns), header + SIZE * len(frames)))
        if both_views:
            from render_native_navigation import ImageDraw, font
            draw = ImageDraw.Draw(sheet)
            for x, label in enumerate(("Solo freccia", "Con minimappa")):
                draw.text((x * SIZE + 8, 6), "Simulazione PC - " + label, fill="white", font=font(13))
        report["simulated_frames"] = []
        for i, row in enumerate(frames):
            vertex, turn, meters, status = row.split()
            report["simulated_frames"].append(dict(vertex=int(vertex), turn=turn, meters=int(meters),
                                                    status=status))
            for x, pixels in enumerate(columns):
                sheet.paste(decode(pixels[i*size:(i+1)*size]), (x*SIZE, header + i*SIZE))
        with preview.open("xb") as output:
            sheet.save(output, "PNG")
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("source", type=Path)
    parser.add_argument("--turn", action="append", required=True, metavar="POINT:DIRECTION")
    parser.add_argument("--preview", type=Path, help="new PNG strip of simulated frames")
    parser.add_argument("--both-views", action="store_true", help="compare arrow and minimap for each simulated fix")
    parser.add_argument("--rmc", action="append", default=[], help="synthetic checksummed RMC fix or explicit loss (V)")
    args = parser.parse_args()
    try:
        print(json.dumps(check(args.source, args.turn, args.preview, args.rmc, args.both_views), indent=2))
    except (ImportError, OSError, ValueError, ET.ParseError, LookupError, subprocess.CalledProcessError) as exc:
        parser.error(str(exc))
