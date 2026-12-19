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


if __name__ == "__main__":
    main()
