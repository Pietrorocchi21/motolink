"""Consume synthetic app_main output and test the offline tool as an operator."""
import json
import subprocess
import sys

rows = [line for line in sys.stdin if line.startswith('{"valid":')]


def run(lines, forward="+x", up="+z", code=0):
    result = subprocess.run([sys.executable, "-B", "tools/bench_static_tilt.py",
                             "--forward=" + forward, "--up=" + up, "--tolerance-mg=10"],
                            input="".join(lines), text=True, capture_output=True)
    assert result.returncode == code, result
    return [json.loads(line) for line in result.stdout.splitlines()]


out = run(rows, code=1)
assert len(out) == 8
for i in (0, 2, 3, 4, 5):
    assert out[i]["status"] == "no_fresh_sample"
    assert out[i]["roll_deg"] is out[i]["pitch_deg"] is None
for i, expected in ((1, 30), (6, -30)):
    assert abs(out[i]["roll_deg"] - expected) < .01 and out[i]["pitch_deg"] == 0
assert out[7]["roll_deg"] == out[7]["pitch_deg"] == 0
rotated = run([rows[1]], "-y")[0]
assert rotated["roll_deg"] == 0 and abs(rotated["pitch_deg"] - 30) < .01
run([rows[1]], "+z", "-z", code=2)
bad = [dict(json.loads(rows[7]), **change) for change in
       (dict(az=0), dict(ax=8192, az=0), dict(ax=True), dict(gz=32768))]
assert [r["status"] for r in run([json.dumps(r)+"\n" for r in bad], code=1)] == [
    "outside_gravity_band", "undefined_roll", "invalid_reply", "invalid_reply"]
