"""Reconstruct a simulated display from synchronous app_main RGB565 writes."""
import os
from pathlib import Path
import struct
import subprocess
import sys

root, logs = map(Path, sys.argv[1:])


baseline_bands = {}


def run(mode, **flags):
    trace = root / (mode + ".raw")
    env = dict(os.environ, SOAK="1", MAX_GPX="1", VERTEX_FIX="1",
               RECONNECT_GATT="1", BAND_TRACE=str(trace), **flags)
    result = subprocess.run([root / "soak", "trip-overflow"], env=env,
                            capture_output=True, text=True, timeout=15, check=True)
    logs.rename(root / ("panel-" + mode))
    if mode in ("series", "late"):
        events = result.stderr.splitlines()
        baseline = (root / "soak.events").read_text().splitlines()
        for prefix in ("GATT ", "paused ", "DEMO route"):
            assert [s for s in events if s.startswith(prefix)] == [
                s for s in baseline if s.startswith(prefix)]
        assert result.stdout == (root / "soak.out").read_text()
        assert (root / ("panel-" + mode) / "gnss_0.bin").read_bytes() == (
            root / "soak-logs/gnss_0.bin").read_bytes()
    frames = {}
    rows = {}
    # Host-only panel memory persists across generations.
    screen = bytearray(240 * 240 * 2)
    with trace.open("rb") as source:
        while header := source.read(8):
            tick, row = struct.unpack("=II", header)
            band = source.read(240 * 16 * 2)
            assert len(band) == 7680
            if mode == "clean":
                baseline_bands[tick, row] = band
            if mode == "series":
                # Resets restart the missing-fix frame while the clean sink is idle.
                if 51 <= tick <= 54:
                    assert band == clean[52][row*480:(row+16)*480]
                elif tick in (28, 30, 50, 86):
                    assert band == clean[tick][row*480:(row+16)*480]
                else:
                    assert band == baseline_bands[tick, row], (tick, row)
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

maps, _, _ = run("maps", MAP_ONLY="1")
burst, writes, _ = run("burst", VIEW_BURST="1")
for tick in (27, 28, 29):
    assert writes[tick] == list(range(0, 128, 16))
assert 28 not in burst
for tick, pixels in burst.items():
    reference = maps if 32 <= tick <= 34 or 88 <= tick <= 90 else clean
    assert pixels == reference[tick], tick
# One simulated second per tick, two ticks per committed frame.
# The toggle frame preserves the current opacity, the next reaches target.
for tick in (32, 88):
    assert burst[tick] != clean[tick]
    # Compare all words outside the map inset, including cue, distance and arc.
    for i in range(240 * 240):
        y, x = divmod(i, 240)
        if not (69 <= x <= 171 and 170 <= y <= 209):
            assert burst[tick][2*i:2*i+2] == clean[tick][2*i:2*i+2]
assert burst[86].count(struct.pack("=H", 0xBAFE)) > 100
assert burst[92] == clean[92] != maps[92]
assert burst[36] == clean[36] != maps[36]
print("PASS: layout burst across maneuver and nonzero arc, exact final pixels")
if os.getenv("PANEL_EXPORT"):
    with Path(os.environ["PANEL_EXPORT"]).open("xb") as output:
        for tick in (26, 32, 36, 52, 88, 92):
            output.write(burst[tick])

series, transfers, reports = run("series", RESET_SERIES="1")
for tick in (27, 28, 29, 30, 49, 50, 51, 52, 85, 86):
    assert transfers[tick] == list(range(0, (tick % 4 + 4)*16, 16))
expected = {t: pixels for t, pixels in clean.items() if t not in (28, 30, 50, 52, 86)}
expected[54] = clean[52]
assert series == expected
assert reports == [h for t, h in zip(clean, hashes) if t not in (28, 30, 50, 86)]
print("PASS: ten resets, exact bands through maneuver and fix loss, unchanged GATT and V1")

late = root / "late.rgb565"
run("late", LATE_LCD_TRACE=str(late))
assert late.read_bytes() == clean[112] != clean[50]
print("PASS: held LCD band, unchanged GATT and V1, late completion redraw after fix loss")
