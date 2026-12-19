#!/usr/bin/env bash
# Host-only, fixed synthetic observations; no network or routing provider.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
out="${1:?Usage: bash tools/render_minimap_replay.sh OUTPUT_DIR}"
tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT
c++ -std=c++11 -Wall -Wextra -Wformat=2 -Werror -I"$root/include" \
    "$root/tests/navigation_render_host/map_replay.cpp" -o "$tmp/replay"
"$tmp/replay" | python3 -B "$root/tests/navigation_render_host/map_replay.py" \
    "$root/tools/Omniriq-One-Navigazione.html" "$out"
