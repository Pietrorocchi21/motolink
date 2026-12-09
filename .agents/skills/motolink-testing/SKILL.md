---
name: motolink-testing
description: Use for MotoLink unit, integration, UI, firmware, regression, and release-readiness testing.
---

# MotoLink Testing

Inspect manifests, existing test configuration, and CI before selecting tools.

- Prefer deterministic automated tests over repeated manual model review.
- Test acceptance criteria and behavior, not implementation details.
- Cover Core/Advanced persistence and gating, Demo/live separation, navigation, and disconnected/error states where relevant.
- Mock only external boundaries; label simulated hardware and provider responses.
- Avoid heavy test dependencies until compatibility with the actual React Native version is verified.
- Run targeted tests first, then broader checks if available.
- Report skipped checks and why. Never claim tests pass unless the exact command ran successfully.
