#!/usr/bin/env python3
"""Host-only RGB565 check for synthetic navigation frames, not a panel driver."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from PIL import Image


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def roundtrip(word):
    r, g, b = word >> 11, (word >> 5) & 63, word & 31
    return (r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)


def bands(image, rows):
    width, height = image.size
    for top in range(0, height, rows):
        tile = image.crop((0, top, width, min(height, top + rows)))
        values = iter(tile.tobytes())  # RGB, three bytes per pixel.
        yield b"".join(struct.pack("<H", rgb565(*pixel)) for pixel in zip(values, values, values))


def encode(image, rows):
    digest = hashlib.sha256()
    out = Image.new("RGB", image.size)
    used, peak, images = 0, 0, 0
    for block in bands(image, rows):
        width = image.width
        height = len(block) // (2 * width)
        peak = max(peak, len(block))
        digest.update(block)
        tile = Image.new("RGB", (width, height))
        tile.putdata([roundtrip(v) for (v,) in struct.iter_unpack("<H", block)])
        out.paste(tile, (0, images))
        images += height
        used += len(block)
    assert images == image.height and used == image.width * image.height * 2
    return out, {"sha256_rgb565_le": digest.hexdigest(), "bytes_full": used,
                 "bytes_largest_band": peak}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--size", type=int, default=240, choices=range(16, 641), metavar="16..640")
    parser.add_argument("--band-rows", type=int, default=16)
    args = parser.parse_args()
    if not 1 <= args.band_rows <= args.size:
        parser.error("--band-rows must fit within one frame")
    assert [rgb565(*rgb) for rgb in [(255, 0, 0), (0, 255, 0),
                                    (0, 0, 255), (255, 255, 255)]] == [0xF800, 0x07E0, 0x001F, 0xFFFF]
    assert struct.pack("<H", rgb565(255, 0, 0)) == b"\x00\xf8"
    source = Path(__file__).resolve().with_name("render_navigation_frames.sh")
    args.output.mkdir(parents=True, exist_ok=True)
    stats = {}
    pixels = {}
    with tempfile.TemporaryDirectory() as temp:
        temp = Path(temp)
        subprocess.run(["bash", str(source), str(temp)], check=True)
        for frame in sorted(temp.glob("*.svg")):
            png = temp / "raster.png"
            subprocess.run(["inkscape", str(frame), "--export-area-page",
                            f"--export-filename={png}"], check=True, capture_output=True)
            with Image.open(png) as raw:
                assert raw.size == (400, 430)
                # Remove the host SVG caption, not part of the panel face.
                face = raw.convert("RGBA").crop((0, 0, 400, 400))
            background = Image.new("RGBA", face.size, (0, 0, 0, 255))
            surface = Image.alpha_composite(background, face).convert("RGB")
            surface = surface.resize((args.size, args.size), Image.Resampling.LANCZOS)
            reconstructed, row = encode(surface, args.band_rows)
            assert all(reconstructed.getpixel(p) == (0, 0, 0) for p in
                       [(0, 0), (args.size-1, 0), (0, args.size-1), (args.size-1, args.size-1)])
            assert row["bytes_largest_band"] == 2 * args.size * args.band_rows
            if frame.stem == "fully-map":
                whole, full = encode(surface, args.size)
                assert whole.tobytes() == reconstructed.tobytes()
                assert full["sha256_rgb565_le"] == row["sha256_rgb565_le"]
            reconstructed.save(args.output / (frame.stem + ".png"))
            pixels[frame.stem] = reconstructed.tobytes()
            stats[frame.stem] = row
    assert len(stats) == 14
    assert len({pixels[turn] for turn in ("left", "right", "straight")}) == 3
    assert pixels["idle"] == pixels["stopped"]
    assert pixels["idle"] != pixels["no-fix"]
    assert pixels["no-fix"] != pixels["waiting-for-match"]
    assert pixels["at-turn"] != pixels["waiting-for-match"]
    assert pixels["mid-arrow"] == pixels["mid-map"]  # Zero-opacity map transition.
    assert pixels["fully-map"] != pixels["mid-map"]
    report = {"synthetic": True, "size_px": args.size, "band_rows": args.band_rows,
              "transport": "none; host-side RGB565 size only", "frames": stats}
    (args.output / "raster-report.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
