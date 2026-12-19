"""One simulated app_main boot with independent IMU and GATT failures."""
import json
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])
rows = list(map(json.loads, (root / "mixed.out").read_text().splitlines()))
captures = [rows[i-1:i+4] for i, row in enumerate(rows)
            if "attempts" in row and "elf_sha256" in rows[i-1]]
assert len(captures) == 2
a, b = root / "before", root / "after"
for path, capture in zip((a, b), captures):
    path.write_text("\n".join(map(json.dumps, capture)))

# Synthetic identity supplied by the IDF host stub, never a device reading.
manifest = root / "synthetic.json"
manifest.write_text(json.dumps(dict(profile="n16r8-nav", commit="a"*40, bytes=1,
    sha256="b"*64, idf="ESP-IDF v5.4.1",
    elf_sha256="00010f1080ff060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f")))
cmd = [sys.executable, "-B", "tools/bench_manifest.py", "n16r8-nav", "a"*40,
       manifest, "--imu-snapshots", a, b, "--require-notify"]
result = json.loads(subprocess.check_output(cmd))["imu"]
assert result["poll_delta"]["read_failed"] == 2 and result["poll_delta"]["valid"] == 7
assert result["notify_delta"]["stack_rejected"] == 2
assert result["notify_delta"]["notify_queued"] == 5 and not result["ble_receipt_verified"]
events = (root / "mixed.events").read_text().splitlines()
assert [s for s in events if s.startswith("GATT ")] == [
    "GATT %s %d" % ("rejected" if i in (3, 7) else "accepted", i*1000)
    for i in range(1, 20) if i not in (2, 5)]
for replacement, reason in (([], "missing notification"), ([captures[0][3]], "inconsistent notification")):
    b.write_text("\n".join(map(json.dumps, captures[1][:3] + replacement + captures[1][4:])))
    bad = subprocess.run(cmd, capture_output=True, text=True)
    assert bad.returncode == 2 and not bad.stdout and reason in bad.stderr
print("PASS: 2 read failures, 2 GATT refusals, 5 accepted in USB interval")
