"""Export the UART bench scenario with captions outside the native 240px frame."""
import argparse
from pathlib import Path
import subprocess
import tempfile
import sys
from io import BytesIO

sys.dont_write_bytecode = True

from PIL import Image, ImageDraw
from render_native_navigation import SIZE, decode, font


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    output = args.output.resolve()
    if root.parents[1] in output.parents or output == root.parents[1]:
        parser.error("choose a destination outside the repository")
    if output.suffix.lower() not in (".gif", ".png"):
        parser.error("use .gif for replay or .png for the comparison sheet")
    if output.exists() or args.output.is_symlink():
        parser.error("choose a new file")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "uart"
        subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                        "-Itests/gnss_uart_host", "-Iinclude", "tests/gnss_uart_host/test.cpp",
                        "src/gnss_uart.cpp", "src/nmea.cpp", "-o", exe], cwd=root, check=True)
        raw = subprocess.check_output([exe, "--rgb565"])
    labels = ["Avvicinamento"] * 2 + ["Solo freccia", "Con minimappa", "Fix perso", "Fix recuperato"]
    stride = SIZE * SIZE * 2
    assert len(raw) == len(labels) * stride
    frames = []
    for i, label in enumerate(labels):
        source = decode(raw[i * stride:(i + 1) * stride])
        canvas = Image.new("RGB", (320, 336), "black")
        canvas.paste(source, (40, 48))
        ink = ImageDraw.Draw(canvas)
        ink.text((160, 24), "GNSS simulato", font=font(16, True), fill="#c2a9ff", anchor="mm")
        ink.text((160, 311), label, font=font(16), fill="white", anchor="mm")
        frames.append(canvas)
    encoded = BytesIO()
    sheet = output.suffix.lower() == ".png"
    if sheet:
        grid = Image.new("RGB", (640, 1008))
        for i, frame in enumerate(frames):
            grid.paste(frame, (320 * (i % 2), 336 * (i // 2)))
        grid.save(encoded, format="PNG")
    else:
        frames[0].save(encoded, format="GIF", save_all=True, append_images=frames[1:],
                       duration=[900, 900, 1400, 1800, 1900, 2000], disposal=1, loop=0)
    with Image.open(encoded) as saved:
        for i, expected in enumerate(frames):
            if not sheet:
                saved.seek(i)
            x, y = (320 * (i % 2), 336 * (i // 2)) if sheet else (0, 0)
            box = (x + 40, y + 48, x + 280, y + 288)
            if saved.convert("RGB").crop(box).tobytes() != expected.crop((40, 48, 280, 288)).tobytes():
                raise ValueError("native renderer pixels changed during export")
    with output.open("xb") as stream:
        stream.write(encoded.getvalue())



def trip_sheet(trace, frames, saved, output):
    """Export only complete frames matched to the integrated run's digests."""
    import struct
    from validate_log_v1 import validate

    if output.suffix.lower() != ".png" or Path(__file__).resolve().parents[3] in output.resolve().parents:
        raise ValueError("choose a new PNG outside the repository")
    with (trace.parent / "import-logs" / saved["file"]).open("rb") as source:
        info = validate(source)
    images = []
    pixels = bytearray()
    with trace.open("rb") as source:
        while header := source.read(8):
            _, row = struct.unpack("=II", header)
            if row == 0:
                pixels.clear()
            band = source.read(SIZE * 16 * 2)
            if len(pixels) != row * SIZE * 2 or len(band) != SIZE * 16 * 2:
                raise ValueError("incomplete RGB565 band")
            pixels.extend(struct.pack("<3840H", *struct.unpack("=3840H", band)))
            if row + 16 == SIZE:
                digest = 2166136261
                for byte in pixels:
                    digest = ((digest ^ byte) * 16777619) & 0xffffffff
                images.append((f"{digest:08x}", decode(pixels)))
    if [item[0] for item in images] != [line.split()[-1] for line in frames]:
        raise ValueError("renderer digest mismatch")
    sheet = Image.new("RGB", (600, 396), "#101018")
    ink = ImageDraw.Draw(sheet)
    def label(x, y, text, color="white"):
        ink.text((x, y), text, font=font(16, True), fill=color, anchor="mm")

    label(300, 25, "GNSS simulato   /   Banco virtuale", "#c2a9ff")
    # Skip the first arrow frame during the fade and the final loss of fix.
    for x, index, mode, title in ((150, -2, "arrow", "Solo freccia"), (450, 1, "minimap", "Con minimappa")):
        if frames[index].split()[2] != mode or images[-2][0] == images[1][0]:
            raise ValueError("expected distinct guidance frames")
        sheet.paste(images[index][1], (x - 120, 52))
        label(x, 316, title)
    label(300, 363, f"V1 verificato   /   {info['records']} record   /   {saved['dropped']} scartati", "#c2a9ff")
    with output.open("xb") as stream:
        sheet.save(stream, format="PNG")


if __name__ == "__main__":
    main()
