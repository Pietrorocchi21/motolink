---
name: motolink-hardware
description: Use for MotoLink ESP32 firmware, BLE/USB/CAN interfaces, telemetry, device pairing, sensors, and hardware integration.
---

# MotoLink Hardware

Read AGENTS.md, docs/HANDOFF.md, and relevant firmware files. Inspect both existing firmware paths before editing.

- Do not assume firmware/ or motolink/firmware/ is canonical; this remains an open decision.
- Never invent pinouts, board models, CAN identifiers, BLE UUIDs, packet layouts, sensor capabilities, or supported motorcycles.
- Require a documented protocol and target board before implementing a production integration.
- Keep simulation clearly separate from hardware readings.
- Validate packet lengths, units, ranges, timeouts, reconnect behavior, and malformed input.
- Never represent prototype telemetry as safe or certified riding instrumentation.
- Firmware updates need integrity checks and a recovery plan before being called OTA-ready.
- Build with the documented toolchain if present; otherwise report the blocker.
