---
name: motolink-frontend
description: Use for MotoLink app UI, navigation, React Native components, application state, accessibility, and Core/Advanced gating.
---

# MotoLink Frontend

Read AGENTS.md, docs/HANDOFF.md, and only the relevant app files. Inspect app/package.json before assuming scripts or dependencies exist.

- Preserve the simple Home / Naviga / Viaggi / Altro navigation direction.
- Use React Native primitives; never put browser-only DOM elements such as div in native components.
- Keep Core/Advanced selection persistent. Core must not expose Advanced-only controls as active.
- Label simulated values and Demo screens unmistakably; never imply live GPS, ECU, BLE, camera, or sensor data.
- Model loading, empty, offline, permission-denied, disconnected, and error states where relevant.
- Keep riding-critical information legible and dominant.
- Do not claim a screen is complete based only on a static mockup.
- Trace component, screen, navigation, state, and service paths before editing.
- If native build infrastructure is absent, report the limitation; do not fabricate a build.
