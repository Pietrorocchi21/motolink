"""Exercise the CLI on real app_main formatting with simulated byte counts."""
import json
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])
rows = [json.loads(s) for s in (root / "memory.out").read_text().splitlines()]
indices = [i for i, row in enumerate(rows) if "elf_sha256" in row]
assert len(indices) == 3
assert [r["gnss_trip"] for r in rows if "gnss_trip" in r] == ["waiting_for_new_fix", "draining", "saved"]
groups = []
for phase, i in zip(("before", "during", "after"), indices):
    groups.extend([dict(session="a"*32, phase=phase)] + rows[i:i+3])
capture = root / "cycle.jsonl"
manifest = root / "memory.json"
manifest.write_text(json.dumps(dict(profile="n16r8-nav", commit="b"*40, bytes=1,
    sha256="c"*64, idf="ESP-IDF v5.4.1", elf_sha256=groups[1]["elf_sha256"])))
cmd = [sys.executable, "-B", "tools/bench_manifest.py", "n16r8-nav", "b"*40,
       manifest, "--memory-cycle", capture]


def run(data):
    capture.write_text("\n".join(map(json.dumps, data)))
    return subprocess.run(cmd, capture_output=True, text=True)


result = run(groups)
assert result.returncode == 0, result.stderr
assert groups[2]["mac"] not in result.stdout
memory = json.loads(result.stdout)["memory"]
assert memory["drop_bytes"] == dict(min_free_stack_bytes=1203, min_free_internal_heap_bytes=22222)
assert memory["zero_minimum"] and not memory["boot_verified"]
for index, field, value in [(4, "session", "d"*32), (5, "elf_sha256", "d"*64),
                            (6, "mac", "AABBCCDDEEFF"), (6, "uptime_ms", 0),
                            (7, "task", "worker"), (11, "min_free_stack_bytes", 1),
                            (7, "min_free_internal_heap_bytes", True), (8, "phase", "before")]:
    bad = list(groups)
    bad[index] = dict(groups[index], **{field: value})
    result = run(bad)
    assert result.returncode == 2 and not result.stdout, field
assert run(groups[:-1]).returncode == 2
print("PASS: simulated USB memory cycle, build, session and minimum consistency")
assert memory["boot_evidence"] == "legacy"


def capture_groups(case):
    records = [json.loads(s) for s in (root / (case + ".usb")).read_text().splitlines()]
    result = []
    for j, pos in enumerate(i for i, r in enumerate(records) if "elf_sha256" in r):
        result.extend([groups[4*j]] + records[pos-1:pos+3])
    return result


first, second, missing = map(capture_groups, ("first", "second", "missing"))
for data, verdict in ((first, "matched"), (second, "matched"), (missing, "unavailable")):
    result = run(data)
    assert result.returncode == 0, result.stderr
    report = json.loads(result.stdout)["memory"]
    assert report["boot_verified"] == (verdict == "matched")
    assert report["boot_evidence"] == verdict
    assert report["drop_bytes"] == memory["drop_bytes"]
    assert "boot_id" not in result.stdout
assert first[2] == second[2]
for other in (second, missing):
    for start, stop in ((5, 10), (9, 10)):
        result = run(first[:start] + other[start:stop] + first[stop:])
        assert result.returncode == 2 and "mixed boot" in result.stderr and not result.stdout
assert run(first[:5] + groups[4:8] + first[10:]).returncode == 2
assert run(first[:-1]).returncode == 2
print("PASS: same ELF across simulated boots, cross-boot groups and split reads refused")
