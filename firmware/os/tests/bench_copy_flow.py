"""Run the V1 exporter, GPX preparer and USB firmware simulator in sequence."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from export_gnss_log_v1_test import log, record

with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    binary, original, copy = (folder / name for name in ("trip.bin", "export.gpx", "DEMO.GPX"))
    coords = [(450000000, 100000000), (450005000, 100000000),
              (450012000, 100000000), (450012000, 99995000), (450012000, 99990000)]
    samples = [record(i * 100, lat, lon, 0, 1) for i, (lat, lon) in enumerate(coords)]
    binary.write_bytes(log(samples, start=0, stop=400))
    data = subprocess.check_output([sys.executable, "-B", "tools/export_gnss_gpx_v1.py",
                                    binary, "--gap-ms", "150"])
    assert data.startswith(b"<?xml") and b"<ele>" in data
    original.write_bytes(data)
    subprocess.run([sys.executable, "-B", "tools/prepare_bench_gpx.py", original, copy,
                    "--turn", "3:left"], check=True)
    prepared = copy.read_bytes()
    env = dict(os.environ, BENCH_COPY=str(copy), BENCH_ORIGINAL=str(original))
    trace = subprocess.check_output([sys.argv[1], "trip-overflow"], env=env,
                                    stderr=subprocess.STDOUT, text=True).splitlines()
    assert original.read_bytes() == data and copy.read_bytes() == prepared
    queued, loaded = '{"gpx":"queued"}', '{"gpx":"loaded"}'
    assert [line for line in trace if line.startswith(("{", "DEMO route"))] == [
        queued, loaded, "DEMO route left 67 m", queued, '{"error":"gpx_invalid"}',
        queued, loaded, "DEMO route none 0 m", "DEMO route left 90 m",
    ], trace
    for tick in range(8, 17):
        assert trace[trace.index(f"end {tick}") - 1] == "DEMO RGB565 arrow 04617b2f"
    start = trace.index("end 16") + 1
    assert trace[start:trace.index("end 18")] == [
        loaded, "DEMO RGB565 arrow 751f3d6f", "DEMO route none 0 m", "end 17",
        "DEMO RGB565 arrow a685ae43", "DEMO route left 90 m",
    ], trace
print("PASS: V1 export rejected without losing route, prepared copy waits for fresh fix in app_main")
