# Optional ESP32-S3 SPI LCD band bridge

The bridge is off by default. The opt-in component needs esp_lcd and
esp_hw_support from ESP-IDF v5.4.1. Use a separate display task because the
[SPI IO backend](https://github.com/espressif/esp-idf/blob/v5.4.1/components/esp_lcd/spi/esp_lcd_panel_io_spi.c)
can wait for the bus or queue and split a transfer into chunks. Only the
last chunk signals completion. Never submit from the acquisition loop.

- Supply an initialized panel and its exclusive, drained IO. Require exactly
  one color transaction per successful draw, one completion per transaction,
  no other writers, and no previous callback owner. The event carries no ticket.
  Select a driver supporting this contract before enabling the bridge.
- Provide a static DMA_ATTR uint16_t array of EspLcdBandBridge::words in
  internal RAM (240 × 16 × 2 = 7680 bytes). Follow the
  [SPI DMA requirements](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-reference/peripherals/spi_master.html)
  for four-byte alignment and length. Keep the bridge in internal RAM.
  Use normal interrupt configuration only. Cache-disabled operation is untested.
- Require native little-endian RGB565 input on S3. The bridge does no byte
  swapping. Verify the actual driver's support for
  [data_endian](https://github.com/espressif/esp-idf/blob/v5.4.1/components/esp_lcd/include/esp_lcd_panel_dev.h)
  or equivalent conversion before use. RGB/BGR component order is separate.
- Construct with the array, attach once and poll with the latest immutable
  frame generation. The IO callback only sets a flag. The task retires the
  ticket on the next poll. Confirmation means transfer completion only.
- On rejection stop submitting. Earlier chunks may still be in flight.
  Only call releaseRejectedAfterDrain after independently confirming DMA
  and callbacks are quiescent and the handles remain usable. Otherwise keep
  the buffer reserved. Never infer drain from elapsed time. Keep context and
  array alive through IO teardown, including pending callbacks.

Run bash tests/run_bench_host.sh from firmware/os for the fake IO and
real NMEA parser. The experimental build also compiles app_main with the bridge. The standard n16r8-nav build excludes this bridge.
Neither test measures panel timing or verifies physical color order.

## First panel check before enabling the bridge

From firmware/os run `python3 tools/lcd_pattern.py /tmp/omniriq.rgb565`.
Use a new path outside the checkout. The output is a reference image,
never a firmware image. No panel or transfer is configured by this tool.

Run `python3 tools/lcd_pattern.py --check /tmp/omniriq.rgb565` on a raw
source frame before driver conversion. It checks all pixels read-only and
rejects size errors, reversed bytes and exchanged red/blue channels. Other
differences report the first pixel and band. This cannot validate wire order
or panel output. The standard host suite includes this check. To run it alone use `python3 tests/lcd_pattern_test.py`.

- [ ] Record panel and driver revision, logical orientation, build ID,
  RGB/BGR setting, byte order and any conversion at the driver boundary.
- [ ] Using the future driver's independent bring-up path, compare 240 × 240
  pixels, top row first, 480 bytes per row, 15 bands of 7680 bytes.
  The white ring should be centered, continuous and unclipped.
- [ ] White arrow up, yellow square upper right, white then gray below.
  Check rotation, mirroring and offsets before judging color.
- [ ] Center bars left to right red, green, blue. Source byte pairs are
  00 F8, E0 07, 1F 00 respectively. If red and blue trade places check
  component order. For other color errors check byte order and inversion.
  Verify against the driver specification before applying any conversion.
- [ ] Record observed result and anomalies. Stop on mismatch, missing
  completion or uncertain DMA ownership. A timeout never releases memory.
  Confirm a single callback per draw separately before enabling the bridge.

On the display task, read `status()` without consuming completion. The optional
second constructor argument counts consecutive unanswered polls per ticket.
Zero disables prolonged classification. A nonzero budget marks the transfer
prolonged at that count and late when the callback subsequently arrives.
After poll retires it, last_late_ticket retains its ID (zero until observed).
This measures task observations only. No elapsed time, reset or DMA release
is inferred, and a blocked driver call cannot be diagnosed from the same task.

## N16R8 GPX bench integration

Append a separate defaults file containing only
`CONFIG_MOTOLINK_N16R8_LCD_BENCH=y` to the experimental GPX build described
in docs/OMNIRIQ_NAV.md. Supply strong definitions of
`motolink_bench_panel_spi_host` and `motolink_bench_panel`
from a source linked into main, using the signature in
`include/motolink/bench_lcd.hpp`. After board_init the first hook declares
the ESP-IDF SPI host without touching hardware (weak default −1). Only
SPI2_HOST or SPI3_HOST distinct from CONFIG_MOTOLINK_IMU_SPI_HOST permits
the second hook, even when IMU startup failed. Otherwise rendering stays
digest-only. The provider must honor its declaration. Opaque handles cannot
prove host identity or rule out pin conflicts. Sharing remains disabled.

ImuSpi initializes its bus, attaches and removes its device, then frees its
bus. The panel provider must unwind only its own acquisitions on failure.
The bridge borrows handles. IDF SPI IO deletion drains pending transfers and
removes its device. The [5.4.1 master driver](https://github.com/espressif/esp-idf/blob/v5.4.1/components/esp_driver_spi/src/gpspi/spi_master.c)
rejects teardown with registered devices. LCD color submission acquires the
bus across chunk queueing and keeps CS active between chunks. IMU polling
uses portMAX_DELAY. On a common host even a separate LCD task could delay
IMU service. Measure sample spacing and SPI call duration with and without
full-band traffic on the eventual board.

The second hook creates the handles. Return true
with the initialized panel and IO described above, or false for digest-only
operation. The weak implementation returns false. No hardware is initialized
by the bridge.

Main renders and decorates one dedicated DMA band. The bench_lcd worker
alone submits it. The worker returning and the IO completion are both
required before main can reuse pixels. The original console scratch stays
independent. A rejected draw quarantines the DMA band until reboot and
returns to digest-only operation. Report a display reset from task context
via `motolink_bench_panel_reset()` before resuming the main loop. This
invalidates confirmation and requests a full redraw without cancelling
DMA. A lost callback leaves the band reserved. Do not destroy or change
handles while attached. Verify worker stack, SPI timing, reset sequencing
and native pixel order on the selected hardware.

## Resource comparison and delayed submission

ESP-IDF 5.4.1, ESP32-S3, clean N16R8 GPX builds differing only in
CONFIG_MOTOLINK_N16R8_LCD_BENCH. All sizes in bytes. The application
partition is 1048576 bytes in both builds.

| Bridge | App image | App free | .data + .bss | DIRAM including code | LCD stack requested |
|---|---:|---:|---:|---:|---:|
| Off | 948896 | 99680 | 62720 | 144519 | 0 |
| On | 959328 | 89248 | 70536 | 152335 | 4096 |

The 7816 additional static data bytes include the 7680-byte DMA band.
Main (3584) and gnss_sd (4096) keep their configured stack sizes.
LCD stack and task control block are runtime allocations only when a
worker is created. Build figures do not measure runtime free memory.

For the USB memory cycle described in docs/OMNIRIQ_NAV.md, insert
`BENCH_STACK_LCD` after `BENCH_STACK_SD` before the closing boot marker
in all three groups. A null result means no worker and makes the LCD
comparison inconclusive. Zero is a measured minimum. A rejected draw
leaves the worker alive, so a stack reading does not certify panel health.

A new generation can replace a queued band only before worker ownership.
Once claimed, driver return and completion are still required. Normal
position updates on the same maneuver finish the partial frame first.
The host replay pauses worker scheduling across recording and fix loss.
It compares all 15 resumed bands to the GPS-missing reference and checks
GATT events and V1 bytes against the uninterrupted run. This does not
establish hardware latency or when a physical panel clears old pixels.

## Candidate only — Waveshare 1.28inch LCD Module

The [module wiki](https://www.waveshare.com/wiki/1.28inch_LCD_Module)
describes the standalone GC9A01 240 × 240 module. Verify the actual PCB
revision and schematic before use. Do not substitute a touch or MCU board.

- Supply VCC (vendor lists 3.3 V or 5 V) and common ground. Confirm 3.3 V
  logic compatibility, supply headroom including backlight and SD peaks,
  and BL polarity/current with the exact module. Supply options do not
  establish GPIO tolerance. BL controls illumination separately. A dedicated
  dimming output is optional only with a verified fixed backlight arrangement.
- Four-wire SPI mode 0 uses clock, DIN (MOSI), active-low CS and D/C.
  Provide active-low reset at startup. No display MISO is required.
  RGB565 is supported. MSB-first serial bits alone do not establish how
  a driver consumes two bytes in memory. No clock ceiling or refresh rate
  is qualified here. One full frame needs 921600 payload clocks at one bit
  per clock, plus commands and bus contention.
- The [DevKitC-1 v1.1 map and Espressif sources](../../docs/OMNIRIQ_GPIO.md)
  reserve SPI3 for BMI270 (clock 9, MISO 10, MOSI 11, CS 5, INT 6)
  and SDMMC for storage (12–14). Neither provides a spare LCD interface.
  Sharing clock and MOSI would require distinct select lines and common
  bus ownership. Today src/imu_spi.cpp initializes and frees that bus.
  Its 4096-byte transfer setting is below a 7680-byte band. The IDF backend
  linked above can split transfers. Verify the effective maximum, last-chunk
  callback and IMU service under load before considering sharing. A separate
  host also needs routing review. No pins or driver selected.

## IMU cadence with LCD traffic (n16r8-lcd only)

Over USB capture `BENCH_BOOT`, `IMU_TIMING`, `IMU_POLL_STATS`,
`IMU_NOTIFY_STATS`, `BENCH_BOOT` before and after each interval of interest.
Compare idle and sustained drawing with the same build and boot markers.
Check that a panel task exists and independently confirm actual traffic.
These sequential queries are read-only, not an atomic snapshot.

- `poll_gaps` counts intervals between consecutive app_main IMU read starts.
  The first poll establishes the baseline. `gap_total_us` and `gap_max_us`
  use the 64-bit monotonic timer, independent of millisecond rollover.
- `spi_reads`, `spi_total_us` and `spi_max_us` cover individual synchronous
  SPI read calls inside those polls, including errors, waiting and scheduling.
  Initialization is excluded. One poll can involve multiple transfers.
- Divide the difference in totals by the difference in counts for a window
  mean in microseconds. A zero count gives no measurement. Maxima are since
  boot and cannot be subtracted to recover a window maximum. A gap can
  straddle a window boundary. Neither metric timestamps sensor conversions.
- Use poll outcomes for valid samples and notification outcomes for GATT
  acceptance. Phone receipt needs independent evidence. Nominal sensor rate
  and simulated host timings cannot establish physical cadence.

### USB observation on n16r8-lcd

Capture the initial `LCD startup` log line before opening the console session.
`host_unsupported` includes an undeclared SPI host (the default hook).
`imu_host_reserved` stops setup before the factory runs. A factory returning
false yields `panel_unavailable`. Check handles, DMA memory and callback
registration for `bridge_attach_failed`. With `task_create_failed` the bridge
attached but the worker could not start. `task_started` confirms task creation
only. All startup failures leave the display on the local digest fallback.

Request `BENCH_LCD` on the local console. Without a running panel task
the reply reports `lcd_state` as `unavailable`. A build without the LCD
option has no such command. A rejected draw reports `rejected`.
`queued` means the worker has not claimed the band. During `sending` the
driver has not returned. Neither counts as waiting for a callback.

After submission compare `unanswered_polls` across readings. The optional
`CONFIG_MOTOLINK_LCD_POLL_BUDGET` defaults to zero (count only).
With a positive budget, `in_flight` becomes `prolonged` at the budget.
A callback may appear as `completed` or `late` before retirement.
`last_late_ticket` remains nonzero after a late retirement. These are
poll observations, not a wall-clock timeout. Reading never retires a
ticket, releases DMA memory or resets the panel. The host fixture uses
two polls solely to exercise this distinction.

### Stationary arrow check (host)

Run `bash tests/console_app_host/run.sh` from `firmware/os`. The LCD_IDLE
case counts actual fake driver draws in app_main. Each draw uses a freshly
rendered 240 × 16 RGB565 band. The worker runs every tick and this case
does not withdraw queued bands. A callback holds the buffer for one loop.

| Synthetic ticks | ee48b70 | Sequence-only redraw suppressed |
| --- | ---: | ---: |
| 25–64, GPS missing | 15 | 15 |
| 65–119, fresh fixes at the same position | 27 | 15 |

The first rows start at ticks 26 and 65. Expiry starts another redraw at
120 in both runs. Frame digests were 790042e9 and dbf172c7 respectively.
The 12 extra draws were part of an unfinished repeat. The baseline can
be replayed by running the same tests in a disposable checkout with only
`espidf/main/app_main.cpp` taken from ee48b70. The count is printed before
the single-frame assertion fails. This measures host work only.

The skip requires a confirmed panel frame, unchanged visible arrow and
arc, and zero map opacity in both frames. Layout, route, status, trip mark,
publication, reset and outstanding transfers retain their existing handling.
