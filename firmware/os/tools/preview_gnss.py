"""Export the UART bench scenario with captions outside the native 240px frame."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageDraw
from render_native_navigation import SIZE, decode, font


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "uart"
        subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                        "-Itests/gnss_uart_host", "-Iinclude", "tests/gnss_uart_host/test.cpp",
                        "src/gnss_uart.cpp", "src/nmea.cpp", "-o", exe], cwd=root, check=True)
        raw = subprocess.check_output([exe, "--rgb565"])
    labels = ["Avvicinamento"] * 2 + ["Solo freccia", "Con minimappa", "Fix perso"]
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
    frames[0].save(args.output, format="GIF", save_all=True, append_images=frames[1:],
                   duration=[900, 900, 1400, 1800, 2300], disposal=1)
    with Image.open(args.output) as gif:
        assert gif.n_frames == len(frames)
        for i, expected in enumerate(frames):
            gif.seek(i)
            box = (40, 48, 280, 288)
            assert gif.convert("RGB").crop(box).tobytes() == expected.crop(box).tobytes()


if __name__ == "__main__":
    main()
