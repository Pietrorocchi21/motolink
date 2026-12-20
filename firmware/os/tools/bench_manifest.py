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
    parser.add_argument("--memory-cycle", type=Path, help="one before/during/after USB capture")
    parser.add_argument("--imu-snapshots", nargs=2, type=Path, metavar=("BEFORE", "AFTER"),
                        help="two N16R8 USB snapshots, each prefixed by BENCH_INFO")
    parser.add_argument("--require-notify", action="store_true",
                        help="require IMU_NOTIFY_STATS inside both polling brackets")
    args = parser.parse_args()
    if args.require_notify and not args.imu_snapshots:
        parser.error("notification analysis requires paired IMU snapshots")
    try:
        report_bytes = args.report.read_bytes()
        data = json.loads(report_bytes.decode("utf-8"))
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
        # Older reports lack both fields. Preserve that distinction from zero free bytes.
        if "app_partition_bytes" in data or "app_free_bytes" in data:
            capacity = data.get("app_partition_bytes")
            free = data.get("app_free_bytes")
            if type(capacity) is not int or capacity <= 0 or type(free) is not int:
                raise ValueError("invalid application partition fields")
            if data["bytes"] > capacity:
                raise ValueError(f"{args.profile}: image exceeds app partition, excess bytes "
                                 f"{data['bytes'] - capacity}")
            if free != capacity - data["bytes"]:
                raise ValueError("inconsistent application partition margin")
        if args.bin:
            image = args.bin.read_bytes()
            if len(image) != data["bytes"] or hashlib.sha256(image).hexdigest() != data["sha256"]:
                raise ValueError("wrong .bin size or SHA-256")
        if args.bench_info:
            if json.loads(args.bench_info.read_text()) != {"elf_sha256": data["elf_sha256"]}:
                raise ValueError("BENCH_INFO ELF digest mismatch")
        if args.memory_cycle:
            from bench_memory import compare_memory
            if args.create is not None or args.imu_snapshots or args.profile != "n16r8-nav":
                raise ValueError("memory requires an existing n16r8-nav manifest and separate capture")
            with args.memory_cycle.open("rb") as stream:
                raw = stream.read(16385)
            if len(raw) > 16384:
                raise ValueError("memory capture too large")
            data = {"profile": args.profile, "commit": args.commit, "elf_sha256": data["elf_sha256"],
                    "memory": compare_memory(raw, data["elf_sha256"]),
                    "evidence": {"manifest_sha256": hashlib.sha256(report_bytes).hexdigest(),
                                 "capture_sha256": hashlib.sha256(raw).hexdigest()}}
        elif args.imu_snapshots:
            from compare_imu_snapshots import LIMIT, compare, parse_rows, unique_keys
            if args.create is not None or args.profile != "n16r8-nav":
                raise ValueError("IMU snapshots require an existing n16r8-nav manifest")
            evidence = {"manifest_sha256": hashlib.sha256(report_bytes).hexdigest()}
            from bench_boot import BootContinuity
            boot = BootContinuity()
            readings = []
            notifications = []
            for role, path in zip(("before", "after"), args.imu_snapshots):
                with path.open("rb") as stream:
                    raw = stream.read(LIMIT + 1)
                if len(raw) > LIMIT:
                    raise ValueError("IMU snapshot too large")
                evidence[role + "_sha256"] = hashlib.sha256(raw).hexdigest()
                lines = raw.decode("utf-8").splitlines()
                if len(lines) == (7 if args.require_notify else 6):
                    bounds = [json.loads(lines.pop(i), object_pairs_hook=unique_keys) for i in (0, -1)]
                    if not all(isinstance(row, dict) for row in bounds):
                        raise ValueError("invalid boot marker")
                    boot.observe(*bounds)
                else:
                    boot.observe()
                if args.require_notify:
                    from compare_imu_snapshots import decode
                    if len(lines) != 5:
                        raise ValueError("missing notification evidence")
                    notifications.append(decode(lines.pop(3), ("notify_queued", "not_connected",
                        "not_subscribed", "congested", "stack_rejected", "unavailable")))
                if len(lines) != 4:
                    raise ValueError("expected BENCH_INFO and three IMU responses")
                if json.loads(lines[0], object_pairs_hook=unique_keys) != {"elf_sha256": data["elf_sha256"]}:
                    raise ValueError("snapshot ELF digest mismatch")
                readings.append(parse_rows(lines[1:]))
            delta = compare(*readings)
            delta.update(boot.report())
            if notifications:
                for counters, (_, stats) in zip(notifications, readings):
                    if (counters["notify_queued"] != stats["notify_queued"] or
                            sum(counters.values()) + stats["gyro_range_drops"] != stats["valid_samples"]):
                        raise ValueError("inconsistent notification evidence")
                a, b = notifications
                changes = {key: b[key] - a[key] for key in a}
                if min(changes.values()) < 0:
                    raise ValueError("notification counters decreased")
                delta["notify_delta"] = changes
            if not delta["poll_delta"]["attempts"]:
                raise ValueError("no polling between snapshots")
            data = {"profile": args.profile, "commit": args.commit,
                    "elf_sha256": data["elf_sha256"], "imu": delta,
                    "evidence": evidence}
        print(json.dumps(data, sort_keys=True))
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
