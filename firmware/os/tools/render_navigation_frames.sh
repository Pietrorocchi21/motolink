#!/usr/bin/env bash
# Build the host-only model and export fixed synthetic SVG frame samples.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
out="${1:?Usage: bash tools/render_navigation_frames.sh OUTPUT_DIR}"
mkdir -p "$out"
tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT
c++ -std=c++11 -Wall -Wextra -Wformat=2 -Werror -I"$root/include" \
    "$root/tests/navigation_render_host/fixture.cpp" -o "$tmp/fixture"
"$tmp/fixture" | python3 -B "$root/tests/navigation_render_host/render.py" \
    "$root/tools/Omniriq-One-Navigazione.html" "$out"
