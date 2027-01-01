"""Compare the actual synchronous RGB565 sink before and after the trip mark."""
import json
import os
import zlib
from pathlib import Path
import subprocess
import sys

binary, mount = sys.argv[1], Path(sys.argv[2])
for layout in ("arrow", "minimap"):
    for case in ("trip-rename-error", "trip-overflow", "empty"):
        key = layout + case
        capture = mount.parent / key
        env = dict(os.environ, MARK_FILE=str(capture))
        if layout == "minimap":
            env["MARK_MAP"] = "1"
        empty = case == "empty"
        if empty:
            env["MARK_EMPTY"] = "1"
        result = subprocess.run([binary, "trip-overflow" if empty else case], env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True)
        assert result.returncode == 0, result.stdout
        lines = result.stdout.splitlines()
        responses = [json.loads(line) for line in lines if line.startswith("{")]
        failed = case == "trip-rename-error"
        if empty:
            assert {"gnss_trip": "empty"} in responses and {"trip_badge": "empty"} in responses
            assert sorted(p.name for p in (mount / "logs").iterdir()) == ["gnss_24000.bin"]
        else:
            assert {"trip_badge": "failed" if failed else "incomplete"} in responses
        assert responses[-2:] == [
            {"gnss_trip": "saved", "file": "gnss_24000.bin", "dropped": 0},
            {"trip_badge": "saved"}]
        assert "DEMO route right 38 m" in lines
        assert any(line.startswith("DEMO RGB565 " + layout) for line in lines)
        data = capture.read_bytes()
        # One tick byte plus fifteen pairs of native RGB565 bands.
        stride = 1 + 240 * 240 * 4
        assert len(data) % stride == 0
        seen = set()
        for offset in range(0, len(data), stride):
            tick = data[offset]
            seen.add(tick)
            bands = data[offset + 1:offset + stride]

            def frame(start):
                return b"".join(bands[i + start:i + start + 7680]
                                for i in range(0, len(bands), 15360))

            before, after = frame(0), frame(7680)
            # Compare every pixel outside the centered 90 x 14 rectangle.
            # Arc pixels on the same rows must remain identical, too.
            restored = bytearray(after)
            pixels = bytearray()
            for y in range(30, 44):
                span = slice(y * 480 + 150, y * 480 + 330)
                assert before[span] == (0x0822).to_bytes(2, sys.byteorder) * 90
                restored[span] = before[span]
                pixels.extend(after[span])
            assert restored == before
            # Reference RGB565 strips for each visible state.
            # Eight positions plus one gap take nine writer steps before close.
            # First worker step is after STOP. The next file opens at the end of tick 25.
            if empty and 1 <= tick < 13:
                expected = 0x1ba64be6  # STOP before first point, worker pending
            elif empty and 13 <= tick < 24:
                expected = 0x3a49c608  # 0 PUNTI
            elif tick < 12 or 24 <= tick < 26:
                expected = 0x4c5dd3b4  # AVVIO...
            elif 12 <= tick < 22 or tick == 28:
                expected = 0x1ba64be6  # SALVO... until the worker publishes its result
            elif 26 <= tick < 28:
                expected = 0x78369807  # REC
            elif 22 <= tick < 24:
                expected = 0x45edfde1 if failed else 0x80dec485
            else:
                assert before == after, tick
                continue
            if sys.byteorder == "big":
                pixels = b"".join(pixels[i:i+2][::-1] for i in range(0, len(pixels), 2))
            assert zlib.crc32(pixels) == expected, (tick, hex(zlib.crc32(pixels)))
        assert {1, 3, 5, *range(12, 22), 23, 24, 25, 28, 29} <= seen
        assert empty or 22 in seen
        (mount / "logs").rename(mount.parent / (key + "-logs"))
print("PASS: trip mark, empty trip, rename failure, incomplete trip, fresh START and clean save in both layouts")

if len(sys.argv) > 3:
    # The existing fixture sends one short press at startup only with MARK_MAP.
    for layout in ("minimap", "arrow"):
        capture = mount.parent / ("boot-" + layout)
        env = dict(os.environ, MARK_FILE=str(capture))
        env.pop("MARK_MAP", None)
        if layout == "arrow":
            env["MARK_MAP"] = "1"
        result = subprocess.run([sys.argv[3], "trip-overflow"], env=env, check=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        assert "DEMO RGB565 " + layout in result.stdout, layout
        assert capture.read_bytes() == (mount.parent / (layout + "trip-overflow")).read_bytes(), layout
        (mount / "logs").rename(mount.parent / ("boot-" + layout + "-logs"))
    print("PASS: boot minimap and short press match both reference RGB565 sequences")
