#!/usr/bin/env bash
# Optional contract test against the unchanged parser from draft PR #1.
# Supply its verified local source with its locked dependencies installed.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
consumer="${1:?Usage: bash tests/gpx_consumer_contract/run.sh /absolute/path/summarizeGpx.ts}"
[[ "$(git hash-object "$consumer")" == 0b97285ca9eb26d2d13255e5aa412df4f6e4471d ]]
tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT

python3 -B - "$tmp" <<'PY'
from pathlib import Path
import struct
import sys
import zlib

directory = Path(sys.argv[1])
def write(name, points):
    body = b"".join(struct.pack("<IiihhhBBBB", t, 0, x, 0, 0, 0, 1, 8, 10, 0) for t, x in points)
    header = struct.pack("<IHHIIII", 0x4D4F544C, 1, 22, len(points),
                         points[0][0], points[-1][0], zlib.crc32(body))
    (directory / (name + ".bin")).write_bytes(header + body)

write("two-segments", [(0, 0), (1000, 10000), (4000, 10000000), (5000, 10010000)])
write("two-singletons", [(0, 0), (4000, 10000000)])
write("above-preview-limit", [(i * 1000, i) for i in range(9000)])
PY
for fixture in two-segments two-singletons above-preview-limit; do
  python3 -B tools/export_gnss_gpx_v1.py "$tmp/$fixture.bin" --gap-ms 1500 > "$tmp/$fixture.gpx"
done
OMNIRIQ_GPX_SMOKE_OUT="$tmp/console-trip.gpx" bash tests/console_app_host/run.sh
node tests/gpx_consumer_contract/verify.mjs "$consumer" "$tmp"
