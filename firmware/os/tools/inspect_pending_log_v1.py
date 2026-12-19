"""Inspect a single copied .part recording; never publish or repair it."""

import argparse
import json
from pathlib import Path

from audit_log_directory_v1 import LOG_NAME, inspect


def inspect_copy(path):
    match = LOG_NAME.fullmatch(path.name)
    if not match or match[2].lower() != "part":
        raise ValueError("a named V1 .part copy is required")
    return dict(inspect(path, match, inspect_pending_copy=True), published=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--copied-part", required=True, type=Path,
                        help="local copy only; do not point at the recording SD")
    args = parser.parse_args()
    try:
        report = inspect_copy(args.copied_part)
    except ValueError as exc:
        parser.exit(2, f"{exc}\n")
    print(json.dumps(report, sort_keys=True))
    return {"intact_unpublished": 0, "invalid": 1, "inconclusive": 1,
            "unreadable": 2}[report["status"]]


if __name__ == "__main__":
    raise SystemExit(main())
