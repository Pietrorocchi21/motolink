"""Reconstruct a simulated display from synchronous app_main RGB565 writes."""
import os
from pathlib import Path
import struct
import subprocess
import sys

root, logs = map(Path, sys.argv[1:])


def run(mode, **flags):
    trace = root / (mode + ".raw")
    env = dict(os.environ, SOAK="1", MAX_GPX="1", VERTEX_FIX="1",
               RECONNECT_GATT="1", BAND_TRACE=str(trace), **flags)
    result = subprocess.run([root / "soak", "trip-overflow"], env=env,
                            capture_output=True, text=True, timeout=15, check=True)
    logs.rename(root / ("panel-" + mode))
    frames = {}
    rows = {}
    # Host-only panel memory persists across generations.
    screen = bytearray(240 * 240 * 2)
    with trace.open("rb") as source:
        while header := source.read(8):
            tick, row = struct.unpack("=II", header)
            band = source.read(240 * 16 * 2)
            assert len(band) == 7680
            rows.setdefault(tick, []).append(row)
            screen[row*480:(row+16)*480] = band
            if row == 224:
                frames[tick] = bytes(screen)
    digests = [s for s in result.stderr.splitlines() if s.startswith("DEMO RGB565")]
    return frames, rows, digests


clean, _, hashes = run("clean")
reset, rows, reported = run("reset", RESET_PANEL="1")
assert rows[51] == list(range(0, 80, 16))
assert rows[52] + rows[53] == list(range(0, 240, 16))
assert reset[53] == clean[52] == clean[112] != clean[50]
assert list(reset.values()) == list(clean.values())
assert reported == hashes, (reported[25], hashes[25])
print("PASS: invalidation after five bands, full redraw and exact fix-loss pixels")
