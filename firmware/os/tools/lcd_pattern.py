"""Write a synthetic 240x240 little-endian RGB565 reference to a new file."""
import argparse
import struct


def pixel(x, y):
    # White ring and a single arrow pointing up. Yellow key on the right.
    dx, dy = x - 120, y - 120
    if 111**2 <= dx*dx + dy*dy < 114**2:
        return 0xFFFF
    if (23 <= y <= 45 and abs(dx) <= y - 23) or (45 <= y < 64 and abs(dx) <= 5):
        return 0xFFFF
    if 170 <= x < 190 and 48 <= y < 68:
        return 0xFFE0
    if 30 <= x < 210 and 80 <= y < 160:
        return (0xF800, 0x07E0, 0x001F)[(x - 30) // 60]
    if 70 <= x < 170 and 176 <= y < 196:
        return 0xFFFF if x < 120 else 0x8410
    return 0


def reference():
    return b"".join(struct.pack("<240H", *(pixel(x, y) for x in range(240)))
                    for y in range(240))


def check(data):
    expected = reference()
    if len(data) != len(expected):
        return "expected exactly 115200 bytes"
    if data == expected:
        return None
    if data[::2] == expected[1::2] and data[1::2] == expected[::2]:
        return "RGB565 bytes reversed within each word"
    if all(actual == ((v & 31) << 11 | v & 0x07E0 | v >> 11)
           for actual, v in zip(struct.unpack("<57600H", data),
                                struct.unpack("<57600H", expected))):
        return "red and blue channels exchanged"
    offset = next(i for i, (a, b) in enumerate(zip(data, expected)) if a != b)
    y, x = divmod(offset // 2, 240)
    return f"first mismatch at x={x} y={y} band={y // 16} (zero-based)"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path")
    parser.add_argument("--check", action="store_true",
                        help="compare a raw little-endian source frame without writing")
    args = parser.parse_args()
    if args.check:
        with open(args.path, "rb") as stream:
            error = check(stream.read(115201))
        if error:
            raise SystemExit(error)
        print("Source pattern matches all 15 bands")
    else:
        with open(args.path, "xb") as stream:
            stream.write(reference())
