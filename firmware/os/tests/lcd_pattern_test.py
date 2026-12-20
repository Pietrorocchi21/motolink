"""Exercise the pattern CLI with synthetic frames outside the checkout."""
from pathlib import Path
import subprocess
import sys
import tempfile

tool = Path(__file__).resolve().parents[1] / "tools/lcd_pattern.py"
with tempfile.TemporaryDirectory() as folder:
    frame = Path(folder) / "frame"
    cmd = [sys.executable, str(tool), str(frame)]
    subprocess.run(cmd, check=True)
    original = frame.read_bytes()
    assert len(original) == 115200

    def verify(data, reason):
        frame.write_bytes(data)
        result = subprocess.run(cmd + ["--check"], capture_output=True, text=True)
        assert result.returncode == int(bool(reason)), result
        assert reason in result.stderr and frame.read_bytes() == data

    verify(original, "")
    verify(original[:-7680], "115200")
    verify(original + b"x", "115200")
    verify(b"".join(original[i:i+2][::-1] for i in range(0, len(original), 2)),
           "bytes reversed")
    swapped = bytearray(original)
    for i in range(0, len(original), 2):
        pair = original[i:i+2]
        swapped[i:i+2] = {b"\x00\xf8": b"\x1f\x00", b"\x1f\x00": b"\x00\xf8",
                          b"\xe0\xff": b"\xff\x07"}.get(pair, pair)
    verify(swapped, "channels exchanged")
    verify(original[:-1] + b"x", "x=239 y=239 band=14")
