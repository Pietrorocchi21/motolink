"""Exercise the manifest CLI with simulated app_main worker readings."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


def check_cycle(profile, groups, expected):
    with tempfile.TemporaryDirectory() as folder:
        manifest = Path(folder) / "manifest.json"
        capture = Path(folder) / "cycle.jsonl"
        manifest.write_text(json.dumps(dict(profile=profile, commit="b"*40, bytes=1,
            sha256="c"*64, idf="ESP-IDF v5.4.1", elf_sha256=groups[2]["elf_sha256"])))
        cmd = [sys.executable, "-B", "tools/bench_manifest.py", profile, "b"*40,
               manifest, "--memory-cycle", capture]
        capture.write_text("\n".join(map(json.dumps, groups)))
        result = subprocess.check_output(cmd)
        assert json.loads(result)["memory"] == expected
        missing = "bench_lcd" if profile == "n16r8-lcd" else "gnss_sd"
        capture.write_text("\n".join(json.dumps(r) for r in groups if r.get("task") != missing))
        bad = subprocess.run(cmd, capture_output=True)
        assert bad.returncode == 2 and b"group size" in bad.stderr
