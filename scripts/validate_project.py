#!/usr/bin/env python3
"""Dependency-free structural validation for the MotoLink repository baseline."""

from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REQUIRED_FILES = (
    "README.md",
    "AGENTS.md",
    "docs/HANDOFF.md",
    "docs/functional_spec.md",
    "docs/architecture.md",
    "docs/roadmap.md",
    "docs/decisions.md",
    "docs/development_os.md",
    "docs/agent_workflow.md",
    ".agents/skills/motolink-architect/SKILL.md",
    ".agents/skills/motolink-frontend/SKILL.md",
    ".agents/skills/motolink-hardware/SKILL.md",
    ".agents/skills/motolink-testing/SKILL.md",
    ".agents/skills/motolink-security/SKILL.md",
    ".agents/skills/motolink-ui/SKILL.md",
    ".agents/skills/motolink-release/SKILL.md",
)

def main() -> int:
    errors: list[str] = []
    for relative in REQUIRED_FILES:
        path = ROOT / relative
        if not path.is_file():
            errors.append(f"Missing required project file: {relative}")
        elif path.stat().st_size == 0:
            errors.append(f"Required project file is empty: {relative}")

    for pattern in ("**/package.json", "**/tsconfig*.json", "**/app.json"):
        for path in ROOT.glob(pattern):
            if any(part in {".git", "node_modules"} for part in path.parts):
                continue
            try:
                json.loads(path.read_text(encoding="utf-8"))
            except (OSError, UnicodeDecodeError, json.JSONDecodeError) as exc:
                errors.append(f"Invalid JSON in {path.relative_to(ROOT)}: {exc}")

    skill_root = ROOT / ".agents" / "skills"
    if skill_root.exists():
        for skill_file in sorted(skill_root.glob("*/SKILL.md")):
            content = skill_file.read_text(encoding="utf-8")
            if not content.startswith("---\n") or "\nname:" not in content or "\ndescription:" not in content:
                errors.append(f"Skill metadata missing name/description: {skill_file.relative_to(ROOT)}")

    if errors:
        print("MotoLink repository validation: FAILED")
        for error in errors:
            print(f"- {error}")
        return 1

    print("MotoLink repository validation: PASSED")
    print(f"- {len(REQUIRED_FILES)} required project/skill files present and non-empty")
    print("- JSON manifests/configuration files parse successfully")
    print("- Agent skill metadata is present")
    return 0

if __name__ == "__main__":
    sys.exit(main())
