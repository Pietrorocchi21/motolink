"""Synthetic matrix output and USB response, no device or IDF required."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

tool = Path(__file__).resolve().parents[1] / "tools/bench_manifest.py"
commit = "a" * 40
with tempfile.TemporaryDirectory() as folder:
    report, manifest, image, usb = [Path(folder) / name for name in ("report", "manifest", "bin", "usb")]
    image.write_bytes(b"nav")
    data = dict(profile="n16r8-nav", bytes=3, sha256=hashlib.sha256(b"nav").hexdigest(),
                elf_sha256=hashlib.sha256(b"elf").hexdigest())
    report.write_text(json.dumps(data))
    usb.write_text(json.dumps({"elf_sha256": data["elf_sha256"]}))

    def run(*args, error=None):
        result = subprocess.run([sys.executable, tool, *args], capture_output=True, text=True)
        if error:
            assert result.returncode == 2 and error in result.stderr and not result.stdout, result
        else:
            assert result.returncode == 0, result
        return result.stdout

    create = [commit, report, "--create", "ESP-IDF v5.4.1"]
    run("n16r8-ble", *create, error="wrong profile")
    manifest.write_text(run("n16r8-nav", *create))
    check = [manifest, "--bin", image, "--bench-info", usb]
    run("n16r8-nav", commit, *check)
    run("n16r8-ble", commit, *check, error="wrong profile")
    run("n16r8-nav", "b" * 40, *check, error="wrong source")
    image.write_bytes(b"ble")
    run("n16r8-nav", commit, *check, error="wrong .bin")
    image.write_bytes(b"nav")
    usb.write_text(json.dumps({"elf_sha256": data["sha256"]}))
    run("n16r8-nav", commit, *check, error="ELF digest mismatch")
print("PASS: synthetic bench manifest, profile, commit, image and USB identity")
