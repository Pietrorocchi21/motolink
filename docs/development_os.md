# MotoLink Development OS

Purpose: maximize useful engineering autonomy while keeping changes reviewable, safe, and economical in model context and credits.

## Operating mode

- Autonomy: maximum for repository engineering, documentation, tests, static analysis, and CI maintenance.
- Priority: balanced across speed, correctness, maintainability, and compute/credit cost.
- Approval gates: required before production deployment, store publication, signed distribution, firmware rollout to physical devices, purchases or paid services, billing activation, destructive data changes, or changes to product/hardware decisions left open.
- Repository scope: work only in Pietrorocchi21/motolink. Do not create a replacement repository.

## Agent routing

| Work | Load |
|---|---|
| Cross-module planning and architecture | .agents/skills/motolink-architect/SKILL.md |
| React Native app and navigation | .agents/skills/motolink-frontend/SKILL.md |
| ESP32, BLE, USB, CAN, sensors | .agents/skills/motolink-hardware/SKILL.md |
| Unit, integration, UI, regression tests | .agents/skills/motolink-testing/SKILL.md |
| Secrets, privacy, permissions, threat review | .agents/skills/motolink-security/SKILL.md |
| Visual consistency and Figma | .agents/skills/motolink-ui/SKILL.md |
| Versioning, artifacts, release readiness | .agents/skills/motolink-release/SKILL.md |

Load only the skill(s) needed for the task. Do not load all skills for a small localized change. AGENTS.md remains the global source of project constraints.

## Context and credit efficiency

1. Start with AGENTS.md and the relevant section of docs/HANDOFF.md.
2. Consult architecture and decision docs only where needed; do not reread everything for every task.
3. Search symbols and callers before opening large files. Read only relevant files and ranges.
4. Ask the coordinator for a short task plan and acceptance criteria, not a restatement of the product brief.
5. Reuse existing dependencies and scripts. Avoid duplicate tools.
6. Prefer deterministic scripts and CI for repeatable checks; reserve model reasoning for ambiguous decisions.
7. Record durable findings in the handoff or decision log to avoid repeated audits.
8. Keep changes scoped; do not combine unrelated refactors.
9. Parallelize only tasks with non-overlapping files and explicit interfaces.
10. Update handoff once per coherent task, not after every small edit.

## Definition of done

- Acceptance criteria are met or remaining gaps are explicit.
- Relevant automated checks have actually run.
- No secrets or unlabelled simulated data were introduced.
- Documentation matches implementation.
- Handoff records changed files, checks, limitations, and the next task.

## CI baseline

The initial workflow performs repository governance checks only. It does not install app dependencies, claim the app builds, or attempt firmware compilation because the repository does not yet have a verified complete app/firmware build setup. Expand CI after toolchains and manifests are reproducible.

## Human approval required

Stop before production deploys, app-store publication, signed distribution, physical firmware rollout, payment/subscription activation, destructive migrations or data deletion, and unresolved product, pricing, hardware, protocol, or privacy decisions.
