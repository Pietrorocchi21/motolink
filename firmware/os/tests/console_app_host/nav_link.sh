#!/usr/bin/env bash
# Real app loop and BLE implementation, simulated UART, IMU samples and IDF.
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
for h in esp_bt.h esp_bt_main.h esp_gap_ble_api.h esp_gatts_api.h esp_err.h esp_log.h nvs_flash.h esp_timer.h; do
  echo '#include "fake_idf.hpp"' > "$tmp/$h"
done
for src in src/ble.cpp tests/gap_host/test.cpp; do
  c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -DTEST_NAV_LINK -I"$tmp" -Itests/gap_host -Iinclude \
      -c "$src" -o "$tmp/$(basename "$src").o"
done
c++ -std=c++17 -Wall -Wextra -Werror -DTEST_NAV_LINK -DOMNIRIQ_TEST_IMU -DOMNIRIQ_TEST_GNSS_ACTIVE \
    -DOMNIRIQ_TEST_GNSS_IMU -DCONFIG_MOTOLINK_GNSS_DEMO_ROUTE=1 -Itests/console_app_host \
    -Itests/gnss_uart_host -Iinclude tests/console_app_host/test.cpp espidf/main/app_main.cpp \
    src/core.cpp src/gnss_uart.cpp src/nmea.cpp src/imu_payload.cpp "$tmp"/*.o -o "$tmp/app"
"$tmp/app" >"$tmp/replies" 2>"$tmp/events" || { cat "$tmp/events"; exit 1; }
TEST_BUSY=1 "$tmp/app" >"$tmp/stalled" 2>"$tmp/blocked" || { cat "$tmp/blocked"; exit 1; }
cmp "$tmp/replies" "$tmp/stalled"
NAV_STREAM=1 "$tmp/app" >"$tmp/stream-replies" 2>"$tmp/stream"
cmp "$tmp/replies" "$tmp/stream-replies"
NAV_STREAM=1 NAV_SILENCE=1 TEST_BUSY=1 "$tmp/app" >"$tmp/silent-replies" 2>"$tmp/silent"
python3 -B - "$tmp" <<'PY'
import json
from pathlib import Path
import sys

root = Path(sys.argv[1])
events = [s for s in (root / "events").read_text().splitlines()
          if s.startswith(("DEMO ", "GATT "))]
assert len(events) == 13, events
assert events[0].startswith("DEMO RGB565 arrow ")
assert events[2].startswith("DEMO RGB565 arrow ")
assert events[1] == "DEMO route right 56 m"
assert events[3:5] == [ "GATT accepted 100", "GATT accepted 200"]
assert events[5].startswith("DEMO RGB565 minimap ")
assert events[6] == "GATT accepted 300"
assert events[8].startswith("DEMO RGB565 minimap ")
assert events[7] == "DEMO route none 0 m"
assert events[9:] == [f"GATT accepted {t}" for t in range(400, 701, 100)]
blank, arrow, minimap, lost = [events[i].split()[-1] for i in (0, 2, 5, 8)]
# Fix lost before the next fade frame. The first layout frame must be identical.
assert blank == lost and arrow == minimap and arrow != blank
# Nine fresh observations at the same position. Each frame needs two polls.
stream = (root / "stream").read_text().splitlines()
assert [s for s in stream if s.startswith("DEMO ")] == [
    events[0], events[1], *([events[2]] * 3), events[5], events[7], events[8]], stream
assert [s for s in stream if s.startswith("GATT ")] == [s for s in events if s.startswith("GATT ")]
blocked = [s for s in (root / "blocked").read_text().splitlines()
           if s.startswith(("DEMO ", "GATT ", "BUSY "))]
# The old minimap stops at row 64. The replacement retries row zero while
# samples 300 and 400 pass, then commits only the GPS-missing picture.
assert blocked == events[:5] + [
    "BUSY 15 3 64", "BUSY 16 3 64", events[6], "BUSY 17 4 0", events[7],
    "BUSY 18 4 0", events[9], "BUSY 19 4 0", events[10], events[8],
] + events[11:], blocked
# No void sentence. The first poll after expiry must discard the pending
# guided frame and retry only the GPS-missing frame from row zero.
silent = [s for s in (root / "silent").read_text().splitlines() if s.startswith(("DEMO ", "BUSY "))]
assert silent == [events[0], events[1], *([events[2]] * 3),
                  "BUSY 15 6 64", "BUSY 16 6 64", "BUSY 17 7 0", events[7],
                  "BUSY 18 7 0", "BUSY 19 7 0", events[8]], silent
rows = [json.loads(line) for line in (root / "replies").read_text().splitlines()]
# Simulated byte counts, including an exhausted stack margin.
assert [r for r in rows if "task" in r] == [
    dict(task="main", min_free_stack_bytes=1203, min_free_internal_heap_bytes=98765),
    dict(task="main", min_free_stack_bytes=0, min_free_internal_heap_bytes=76543),
]
assert any(r.get("elf_sha256") == "00010f1080ff060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f" for r in rows)
stats = [r for r in rows if "not_subscribed" in r][-1]
assert stats == dict(notify_queued=7, not_connected=0, not_subscribed=0,
                     congested=0, stack_rejected=0, unavailable=0), stats
print("PASS: app_main, ready and stalled sinks, arrow to minimap to no fix, 7 IMU notifications accepted by simulated GATT")
PY
