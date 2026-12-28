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
    for capacity, free, error in (
            (3, 0, None), (4, 1, None), (2, -1, "exceeds app partition, excess bytes 1"),
            (4, 0, "inconsistent"), (4, True, "invalid application"),
            (None, 1, "invalid application"), (4, None, "invalid application")):
        fields = dict(app_partition_bytes=capacity, app_free_bytes=free)
        report.write_text(json.dumps(dict(data, **{k: v for k, v in fields.items() if v is not None})))
        run("n16r8-nav", *create, "--bin", image, error=error)
        manifest.write_text(json.dumps(dict(json.loads(report.read_text()), commit=commit,
                                            idf="ESP-IDF v5.4.1")))
        run("n16r8-nav", commit, manifest, "--bin", image, error=error)
    report.write_text(json.dumps(data))
    run("n16r8-ble", *create, error="wrong profile")
    manifest.write_text(run("n16r8-nav", *create))
    check = [manifest, "--bin", image, "--bench-info", usb]
    run("n16r8-nav", commit, *check)
    # Windows PowerShell output and UTF-8 text editors can prepend a BOM.
    for encoding in ("utf-16", "utf-8-sig"):
        usb.write_bytes((json.dumps({"elf_sha256": data["elf_sha256"]}) + "\r\n").encode(encoding))
        run("n16r8-nav", commit, *check)
    run("n16r8-ble", commit, *check, error="wrong profile")
    run("n16r8-nav", "b" * 40, *check, error="wrong source")
    image.write_bytes(b"ble")
    run("n16r8-nav", commit, *check, error="wrong .bin")
    image.write_bytes(b"nav")
    # A conflicting BENCH_INFO must fail even if the last digest matches.
    usb.write_text('{"elf_sha256":"%s","elf_sha256":"%s"}' % (data["sha256"], data["elf_sha256"]))
    run("n16r8-nav", commit, *check, error="duplicate JSON key")
    usb.write_text(json.dumps({"elf_sha256": data["sha256"]}))
    run("n16r8-nav", commit, *check, error="ELF digest mismatch")
    def snapshot(attempts, valid, failures):
        polls = json.dumps(dict(attempts=attempts, valid=valid, read_failed=failures,
                                inactive=0, temperature_invalid=0, not_ready=0))
        stats = json.dumps(dict(valid_samples=valid, notify_queued=valid, gyro_range_drops=0))
        return "\n".join([json.dumps({"elf_sha256": data["elf_sha256"]}), polls, stats, polls])

    a, b = Path(folder) / "A", Path(folder) / "B"
    a.write_text(snapshot(1, 1, 0))
    b.write_text(snapshot(9, 1, 8))
    args = ["n16r8-nav", commit, manifest, "--imu-snapshots", a, b]
    diagnostic = json.loads(run(*args))
    assert diagnostic["imu"]["poll_delta"]["read_failed"] == 8
    assert not diagnostic["imu"]["ble_receipt_verified"]
    inputs = {"manifest": manifest, "before": a, "after": b}
    assert diagnostic["imu"]["boot_evidence"] == "legacy"
    original_pair = [a.read_text(), b.read_text()]

    def bracket(text, token, ms):
        bound = json.dumps(dict(boot_id=token, uptime_ms=ms))
        return "\n".join((bound, text, bound))

    a.write_text(bracket(original_pair[0], "1"*32, 100))
    run(*args, error="mixed legacy")
    b.write_text(bracket(original_pair[1], "1"*32, 200))
    assert json.loads(run(*args))["imu"]["boot_verified"]
    b.write_text(bracket(original_pair[1], "2"*32, 200))
    run(*args, error="mixed boot")
    b.write_text(bracket(original_pair[1], "1"*32, 90))
    run(*args, error="uptime")
    for i, path in enumerate((a, b)):
        path.write_text(bracket(original_pair[i], None, 100+i))
    assert json.loads(run(*args))["imu"]["boot_evidence"] == "unavailable"
    a.write_text(original_pair[0])
    b.write_text(original_pair[1])
    evidence = diagnostic["evidence"]
    assert evidence == {name + "_sha256": hashlib.sha256(path.read_bytes()).hexdigest()
                        for name, path in inputs.items()}
    for name, path in inputs.items():
        original = path.read_bytes()
        path.write_bytes(original + b" ")  # Equivalent JSON, different original bytes.
        altered = json.loads(run(*args))
        assert altered["imu"] == diagnostic["imu"]
        assert [k for k in evidence if evidence[k] != altered["evidence"][k]] == [name + "_sha256"]
        path.write_bytes(original)
    assert json.loads(run(*args)) == diagnostic
    for capture in (a, b):
        original = capture.read_text()
        capture.write_text(original.replace(data["elf_sha256"], data["sha256"]))
        run(*args, error="snapshot ELF digest mismatch")
        capture.write_text(original)
    b.write_text(a.read_text())
    run(*args, error="no polling")
    b.write_text(snapshot(9, 1, 8).rsplit("\n", 1)[0] + "\n" + a.read_text().splitlines()[-1])
    run(*args, error="poll changed")
print("PASS: synthetic bench manifest, profile, commit, image and USB identity")
