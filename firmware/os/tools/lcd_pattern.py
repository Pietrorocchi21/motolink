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


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output")
    with open(parser.parse_args().output, "xb") as stream:
        for y in range(240):
            stream.write(struct.pack("<240H", *(pixel(x, y) for x in range(240))))
