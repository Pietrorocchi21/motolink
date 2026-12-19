#!/usr/bin/env python3
"""Build a PC contact sheet from the actual C++ RGB565 prototype."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

from PIL import Image, ImageDraw, ImageFont

SIZE = 240


def decode(raw):
    assert len(raw) == SIZE * SIZE * 2
    image = Image.new("RGB", (SIZE, SIZE))
    image.putdata([
        ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))
        for (v,) in struct.iter_unpack("<H", raw)
        for r, g, b in [(v >> 11, (v >> 5) & 63, v & 31)]
    ])
    return image


def font(size, bold=False):
    for directory in (Path("/usr/share/fonts/truetype/dejavu"), Path(".")):
        path = directory / ("DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf")
        if path.is_file():
            return ImageFont.truetype(str(path), size)
    return ImageFont.load_default()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as work:
        binary = Path(work) / "native"
        subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                        "-I", str(root / "include"),
                        str(root / "tests/navigation_render_host/native_replay.cpp"),
                        "-o", str(binary)], check=True)
        subprocess.run([str(binary), work], check=True)
        raw = {p.stem: p.read_bytes() for p in Path(work).glob("*.rgb565le")}

    arrow, middle, map_ = (raw[name] for name in ("01-freccia", "02-transizione", "03-minimappa"))
    # Switch layout without shifting or altering any arrow, distance or arc pixel.
    start = SIZE * (184 * SIZE // 256) * 2
    end = SIZE * (221 * SIZE // 256) * 2
    assert arrow[:start] == middle[:start] == map_[:start]
    assert arrow[end:] == middle[end:] == map_[end:]
    assert len({arrow, middle, map_}) == 3
    assert len(set(raw.values())) == 5

    sheet = Image.new("RGB", (616, 730), "#101119")
    ink = ImageDraw.Draw(sheet)
    ink.text((32, 24), "OMNIRIQ  /  NAVIGAZIONE", font=font(27, True), fill="#F2F1FA")
    ink.text((32, 63), "Prototipo firmware · 240 × 240 · simulazione su PC",
             font=font(18), fill="#B5B1C4")
    cards = [
        ("01-freccia", "Solo freccia"),
        ("03-minimappa", "Con minimappa"),
        ("04-posizione-ambigua", "Posizione incerta"),
        ("05-ripresa", "Posizione confermata"),
    ]
    for i, (name, label) in enumerate(cards):
        x, y = 32 + (i % 2) * 286, 104 + (i // 2) * 298
        ink.rounded_rectangle((x, y, x + 265, y + 280), radius=18, fill="#080910")
        face = decode(raw[name])
        mask = Image.new("L", face.size)
        ImageDraw.Draw(mask).ellipse((2, 2, SIZE - 3, SIZE - 3), fill=255)
        sheet.paste(face, (x + 13, y + 8), mask)
        ink.text((x + 15, y + 250), label, font=font(17, True), fill="#E8E3F8")
    sheet.save(args.output)


if __name__ == "__main__":
    main()
