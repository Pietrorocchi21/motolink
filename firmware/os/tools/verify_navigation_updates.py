"""Measure simulated RGB565 row updates; no panel traffic, timing or driver."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image
from verify_navigation_raster import bands

ROOT = Path(__file__).resolve().parents[1]
TRANSITIONS = [
    ("initial", None, "initial"),
    ("unchanged", "mid-arrow", "mid-map"),
    ("arc", "start", "mid-arrow"),
    ("map-fade-in", "mid-map", "settled"),
    ("map-fade-settled", "settled", "fully-map"),
    ("fix-lost", "fully-map", "no-fix"),
    ("waiting-for-match", "no-fix", "waiting-for-match"),
    ("new-confirmed-match", "waiting-for-match", "at-turn"),
    ("route-ended", "at-turn", "stopped"),
]


def check_size(side, executor, work):
    frames = work / str(side)
    subprocess.run([sys.executable, "-B", str(ROOT / "tools/verify_navigation_raster.py"),
                    str(frames), "--size", str(side)], check=True)
    stats = json.loads((frames / "raster-report.json").read_text())["frames"]
    needed = {name for _, old, new in TRANSITIONS for name in (old, new) if name}
    content = {}
    stride = 2 * side
    for name in sorted(needed):
        with Image.open(frames / (name + ".png")) as image:
            data = b"".join(bands(image, 16))
        assert hashlib.sha256(data).hexdigest() == stats[name]["sha256_rgb565_le"]
        content[name] = data
        (frames / (name + ".rgb565")).write_bytes(data)
    report = []
    for label, old, target in TRANSITIONS:
        before = str(frames / (old + ".rgb565")) if old else "-"
        after = str(frames / (target + ".rgb565"))
        plan = json.loads(subprocess.check_output([str(executor), str(side), before, after], text=True))
        transfers = plan["transfers"]
        assert len(transfers) <= 16
        expected = content[target]
        panel = bytearray(content[old] if old else b"\x7f" * len(expected))
        updated = 0
        end = 0
        for y, count in transfers:
            assert end <= y and 1 <= count <= 16 and y + count <= side
            end = y + count
            panel[y * stride:end * stride] = expected[y * stride:end * stride]
            updated += count * stride
        assert panel == expected, label
        assert updated <= len(expected)
        if plan["mode"] == "partial":
            # Partial plans transfer exactly changed rows, no duplicates.
            changed = sum(content[old][y:y + stride] != expected[y:y + stride]
                          for y in range(0, len(expected), stride))
            assert 0 < updated == changed * stride < len(expected)
        if label == "unchanged":
            assert plan["mode"] == "unchanged" and not transfers and not updated
        if label == "initial":
            assert plan["mode"] == "full" and updated == len(expected)
        if label in ("arc", "map-fade-settled"):
            assert plan["mode"] == "partial" and updated < len(expected)
        report.append({"transition": label, "mode": plan["mode"], "transfers": len(transfers),
                       "pixel_bytes": updated, "complete_frame_bytes": len(expected),
                       "largest_transfer_bytes": max((stride * n for _, n in transfers), default=0)})
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="JSON report path")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        work = Path(work)
        executor = work / "row_plan"
        subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Wformat=2", "-Werror",
                        "-I" + str(ROOT / "include"), str(ROOT / "tests/display_row_updates_test.cpp"),
                        "-o", str(executor)], check=True)
        subprocess.run([str(executor)], check=True)
        results = {str(size): check_size(size, executor, work) for size in (128, 240)}
    args.output.write_text(json.dumps({"synthetic": True,
        "scope": "pixel bytes only; excludes panel command/transport and timing",
        "results_by_size": results}, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
