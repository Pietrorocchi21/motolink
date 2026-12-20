# Optional ESP32-S3 SPI LCD band bridge

No profile enables this header. An opt-in component needs esp_lcd and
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
real NMEA parser. Target compilation was checked separately in an isolated
ESP-IDF project with a main component including motolink/esp_lcd_band_bridge.hpp
and calling attach and poll. The standard n16r8-nav build excludes this bridge.
Neither test measures panel timing or verifies physical color order.
