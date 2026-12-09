# Agent workflow and contribution protocol

## Standard task loop

1. Orient: read global instructions and current handoff; inspect branch, status, and target files.
2. Route: load only the matching MotoLink skill(s).
3. Plan: define one outcome, affected paths, acceptance criteria, and checks.
4. Implement: make the smallest coherent change; preserve unrelated code and user work.
5. Verify: run narrow checks first, then relevant broader checks.
6. Review: inspect the diff for regressions, scope expansion, secrets, and unlabelled Demo data.
7. Document: update relevant docs and handoff once the task is coherent.
8. Report: state branch/commit, changed paths, exact checks and results, blockers, and next task.

## Parallel work

Parallel agents are allowed only when file ownership is disjoint, shared interfaces are agreed first, acceptance criteria are independent, and one coordinator owns integration and final verification.

Do not parallelize edits to the same file, shared manifests, lockfiles, navigation roots, firmware protocol definitions, or database migrations.

## Repository hygiene

- Do not force-push or rewrite history.
- Do not delete or rename existing project files during routine cleanup.
- Do not create a second repository for the same product.
- Do not commit generated build output unless the release process explicitly requires it.
- Keep secrets out of commits and logs.
- Prefer additive changes and backwards-compatible interfaces.
- Never mark an issue complete solely because a placeholder or mock exists.

## Escalation

Stop and document a decision request when implementation requires choosing among unresolved hardware, protocol, pricing, licensing, data-retention, or product-scope alternatives. Continue other independent work where safe.
