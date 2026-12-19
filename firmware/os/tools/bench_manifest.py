"""Bind one verified matrix report to its source snapshot; check a private manifest."""
import argparse
import hashlib
import json
from pathlib import Path
import re


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile")
    parser.add_argument("commit")
    parser.add_argument("report", type=Path)
    parser.add_argument("--create", metavar="IDF_VERSION")
    parser.add_argument("--bin", type=Path)
    parser.add_argument("--bench-info", type=Path)
    parser.add_argument("--imu-snapshots", nargs=2, type=Path, metavar=("BEFORE", "AFTER"),
                        help="two N16R8 USB snapshots, each prefixed by BENCH_INFO")
    args = parser.parse_args()
    try:
        data = json.loads(args.report.read_text())
        if not isinstance(data, dict) or data.get("profile") != args.profile:
            raise ValueError("wrong profile")
        if not re.fullmatch("[a-f0-9]{40}", args.commit):
            raise ValueError("expected full Git commit")
        if args.create is not None:
            if "commit" in data or "idf" in data:
                raise ValueError("expected original matrix report")
            data.update(commit=args.commit, idf=args.create)
        if data.get("commit") != args.commit or data.get("idf") != "ESP-IDF v5.4.1":
            raise ValueError("wrong source revision or IDF version")
        for field in ("sha256", "elf_sha256"):
            if not isinstance(data.get(field), str) or not re.fullmatch("[a-f0-9]{64}", data[field]):
                raise ValueError(f"missing or invalid {field}")
        if type(data.get("bytes")) is not int or data["bytes"] <= 0:
            raise ValueError("invalid image size")
        if args.bin:
            image = args.bin.read_bytes()
            if len(image) != data["bytes"] or hashlib.sha256(image).hexdigest() != data["sha256"]:
                raise ValueError("wrong .bin size or SHA-256")
        if args.bench_info:
            if json.loads(args.bench_info.read_text()) != {"elf_sha256": data["elf_sha256"]}:
                raise ValueError("BENCH_INFO ELF digest mismatch")
        if args.imu_snapshots:
            from compare_imu_snapshots import LIMIT, compare, parse_rows, unique_keys
            if args.create is not None or args.profile != "n16r8-nav":
                raise ValueError("IMU snapshots require an existing n16r8-nav manifest")
            readings = []
            for path in args.imu_snapshots:
                with path.open("rb") as stream:
                    raw = stream.read(LIMIT + 1)
                if len(raw) > LIMIT:
                    raise ValueError("IMU snapshot too large")
                lines = raw.decode("utf-8").splitlines()
                if len(lines) != 4:
                    raise ValueError("expected BENCH_INFO and three IMU responses")
                if json.loads(lines[0], object_pairs_hook=unique_keys) != {"elf_sha256": data["elf_sha256"]}:
                    raise ValueError("snapshot ELF digest mismatch")
                readings.append(parse_rows(lines[1:]))
            delta = compare(*readings)
            if not delta["poll_delta"]["attempts"]:
                raise ValueError("no polling between snapshots")
            data = {"profile": args.profile, "commit": args.commit,
                    "elf_sha256": data["elf_sha256"], "imu": delta}
        print(json.dumps(data, sort_keys=True))
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
