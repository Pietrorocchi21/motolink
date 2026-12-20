#!/usr/bin/env bash
# Compile only. No linking to the device application, no upload.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cat >"$tmp/probe.cpp" <<'CPP'
#include "motolink/bench_gpx.hpp"
#include "motolink/bench_route_session.hpp"
unsigned char session_bytes[sizeof(motolink::BenchRouteSession)];
void probe_session(motolink::BenchRouteSession& s, const motolink::Nmea& n, uint32_t now) {
  if (s.publish(now)) {
    s.snapshot(n, now);
    auto band = s.acquire();
    if (band.ticket) s.complete(band.ticket, false);
  }
}
motolink::BenchGpx slot;
bool parse(const char* bytes, size_t length, unsigned vertex) {
  slot.begin();
  return slot.feed(bytes, length) && slot.turn(vertex, motolink::TurnCue::left) && slot.finish();
}
CPP
xtensa-esp32s3-elf-g++ -std=c++11 -Os -fstack-usage -fno-exceptions -Iinclude \
  -Wall -Wextra -Werror -c "$tmp/probe.cpp" -o "$tmp/probe.o"
xtensa-esp32s3-elf-nm -S -t d "$tmp/probe.o" | grep -E ' (slot|session_bytes)$'
cat "$tmp/probe.su"
