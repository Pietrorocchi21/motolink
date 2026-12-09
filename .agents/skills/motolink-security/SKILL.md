---
name: motolink-security
description: Use for MotoLink security, privacy, permissions, secrets, dependency risk, authentication, location sharing, and threat review.
---

# MotoLink Security

- Never commit credentials, private keys, access tokens, signing material, production data, or populated environment files.
- Keep secrets in a platform secret store or ignored local environment files; commit placeholders only.
- Apply least privilege to CI permissions and backend access.
- Treat location, ride history, telemetry, account identifiers, and emergency contacts as sensitive personal data.
- Require explicit consent for location or ride-data sharing; document retention and deletion.
- Validate untrusted BLE, USB, network, file-import, and GPX inputs.
- Do not claim compliance or certification without evidence.
- Review dependency provenance, permissions, maintenance, and license before adding packages.
- Describe assets, trust boundaries, entry points, abuse cases, mitigations, and residual risks.
- Do not deploy, rotate production credentials, or change account settings without explicit authorization.
