---
name: motolink-release
description: Use for MotoLink versioning, changelog, build artifacts, release checks, and publication preparation.
---

# MotoLink Release

- CI may validate and build artifacts, but publication, store submission, production deployment, signed distribution, and firmware rollout require explicit user approval.
- Never imply a signed APK/IPA exists without required signing configuration and a verified artifact.
- Never expose signing credentials or secrets in logs or repository files.
- Treat Core/Advanced prices as provisional until explicitly approved.
- Confirm version, target platform, compatibility, known issues, privacy/security notes, and recovery path.
- Inspect current version metadata and changelog conventions.
- Run available quality gates and record exact outcomes.
- Produce only artifacts supported by repository configuration.
- Update docs/HANDOFF.md and release notes.
- Stop before publication or deployment until explicitly approved.
