"""Bind one verified matrix report to its source snapshot; check a private manifest."""
import argparse
import hashlib
import json
from pathlib import Path
import re


def read_snapshot(path):
    from compare_imu_snapshots import LIMIT
    with path.open("rb") as stream:
        return stream.read(LIMIT + 1)


def imu_report(data, report_bytes, snapshots, cycle, require_notify, phone_values=None):
    from compare_imu_snapshots import LIMIT, compare, parse_rows, unique_keys
    evidence = {"manifest_sha256": hashlib.sha256(report_bytes).hexdigest()}
    from bench_boot import BootContinuity
    boot = BootContinuity()
    readings = []
    notifications = []
    roles = ("baseline", "before", "offline", "after") if cycle else ("before", "after")
    times = []
    for role, raw in zip(roles, snapshots):
        if len(raw) > LIMIT:
            raise ValueError("IMU snapshot too large")
        evidence[role + "_sha256"] = hashlib.sha256(raw).hexdigest()
        lines = raw.decode("utf-8").splitlines()
        if len(lines) == (7 if require_notify else 6):
            bounds = [json.loads(lines.pop(i), object_pairs_hook=unique_keys) for i in (0, -1)]
            if not all(isinstance(row, dict) for row in bounds):
                raise ValueError("invalid boot marker")
            boot.observe(*bounds)
            times.append(tuple(row["uptime_ms"] for row in bounds))
        else:
            boot.observe()
        if require_notify:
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
    intervals = {}
    for i, phase in enumerate(roles[1:]):
        delta = compare(readings[i], readings[i+1])
        if not delta["poll_delta"]["attempts"]:
            raise ValueError("no polling between snapshots")
        if notifications:
            a, b = notifications[i:i+2]
            changes = {key: b[key] - a[key] for key in a}
            if min(changes.values()) < 0:
                raise ValueError("notification counters decreased")
            delta["notify_delta"] = changes
        intervals[phase] = delta
    for counters, (_, stats) in zip(notifications, readings):
        if (counters["notify_queued"] != stats["notify_queued"] or
                sum(counters.values()) + stats["gyro_range_drops"] != stats["valid_samples"]):
            raise ValueError("inconsistent notification evidence")
    if cycle:
        if data["profile"] == "imu" and not boot.report()["boot_verified"]:
            raise ValueError("imu cycle requires matching BENCH_BOOT markers")
        # app_main records now after each attempt, without catch-up polling.
        # Use outer bounds and allow one attempt at the first marker.
        from bench_usb_cycle import PollIntervalError
        for j, (_, end) in enumerate(times):
            for i in range(j):
                attempts = readings[j][0]["attempts"] - readings[i][0]["attempts"]
                if (attempts - 1) * 100 > end - times[i][0]:  # imu_bench_poll_ms
                    raise PollIntervalError("IMU attempts exceed USB time window")
        from check_bench_usb import compare as check_usb
        pattern = check_usb([json.dumps(stats) for _, stats in readings])
        connected_again = (pattern["gatt_pattern"] and
                           intervals["offline"]["notify_delta"]["not_connected"] > 0)
        delta = {"intervals": intervals, "valid_samples_progress": pattern["samples_progress"],
                 "gatt_accepts": {k: v["notify_delta"]["notify_queued"] for k, v in intervals.items()},
                 "reconnect_pattern": (connected_again if boot.report()["boot_verified"] else None),
                 "iphone_receipt": "unverified", "phone_values": "absent"}
        if phone_values:
            from bench_usb_cycle import PhoneIntervalError
            from check_imu_notification_values import check
            with phone_values[0].open(encoding="ascii") as early, \
                    phone_values[1].open(encoding="ascii") as late:
                phone = check(early, late)
            for phase, i in (("before", 0), ("after", 2)):
                part = phone[phase]
                first = part["first"]["uptime_ms"]
                if not part["axis_changes"]:
                    raise PhoneIntervalError(phase, "unchanged axes")
                if part["packets"] > delta["gatt_accepts"][phase]:
                    raise PhoneIntervalError(phase, "more packets than GATT accepts")
                if times and not times[i][1] <= first <= first + part["span_ms"] <= times[i+1][0]:
                    raise PhoneIntervalError(phase, "outside USB interval")
            delta["phone_values"] = {"source_verified": False,
                                     "timing_checked": bool(times),
                                     "packets": [phone[k]["packets"] for k in ("before", "after")]}
    else:
        delta = intervals["after"]
    delta.update(boot.report())
    return {"profile": data["profile"], "commit": data["commit"],
            "elf_sha256": data["elf_sha256"], "imu": delta,
            "evidence": evidence}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile")
    parser.add_argument("commit")
    parser.add_argument("report", type=Path)
    parser.add_argument("--create", metavar="IDF_VERSION")
    images = parser.add_mutually_exclusive_group()
    images.add_argument("--bin", type=Path)
    images.add_argument("--imu-artifacts", type=Path, help="verify all four private imu build outputs")
    parser.add_argument("--bench-info", type=Path)
    parser.add_argument("--memory-cycle", type=Path, help="one before/during/after USB capture")
    parser.add_argument("--imu-snapshots", nargs=2, type=Path, metavar=("BEFORE", "AFTER"),
                        help="two n16r8-nav or imu USB snapshots with BENCH_INFO")
    parser.add_argument("--require-notify", action="store_true",
                        help="require IMU_NOTIFY_STATS inside both polling brackets")
    parser.add_argument("--imu-cycle", nargs=4, type=Path,
                        metavar=("BASELINE", "BEFORE", "OFFLINE", "AFTER"))
    parser.add_argument("--phone-values", nargs=2, type=Path, metavar=("BEFORE_HEX", "AFTER_HEX"))
    parser.add_argument("--usb-cycle", type=Path, help="single ordered n16r8-nav USB capture")
    args = parser.parse_args()
    if args.usb_cycle and (args.imu_cycle or args.memory_cycle or args.imu_snapshots or args.create is not None):
        parser.error("use --usb-cycle alone with an existing manifest")
    if args.phone_values and not (args.imu_cycle or args.usb_cycle):
        parser.error("phone values require --imu-cycle or --usb-cycle")
    if args.imu_cycle:
        if args.memory_cycle or args.imu_snapshots:
            parser.error("select one capture mode")
        args.imu_snapshots = args.imu_cycle
        args.require_notify = True
    if args.require_notify and not args.imu_snapshots:
        parser.error("notification analysis requires paired IMU snapshots")
    try:
        report_bytes = args.report.read_bytes()
        from compare_imu_snapshots import unique_keys
        data = json.loads(report_bytes.decode("utf-8"), object_pairs_hook=unique_keys)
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
        if args.imu_artifacts:
            if args.profile != "imu" or args.create is not None:
                raise ValueError("expected an existing imu manifest")
            root = args.imu_artifacts
            args.bin = root / "motolink.bin"
            elf = root / "motolink.elf"
            if not elf.stat().st_size or hashlib.sha256(elf.read_bytes()).hexdigest() != data["elf_sha256"]:
                raise ValueError("wrong motolink.elf SHA-256")
            for name in ("bootloader/bootloader.bin", "partition_table/partition-table.bin"):
                artifact = (root / name).read_bytes()
                if not artifact or data.get(name) != {
                        "bytes": len(artifact), "sha256": hashlib.sha256(artifact).hexdigest()}:
                    raise ValueError(f"missing or mismatched manifest entry: {name}")
        if args.bin:
            image = args.bin.read_bytes()
            if len(image) != data["bytes"] or hashlib.sha256(image).hexdigest() != data["sha256"]:
                raise ValueError("wrong .bin size or SHA-256")
        if args.bench_info:
            if json.loads(args.bench_info.read_bytes(), object_pairs_hook=unique_keys) != {"elf_sha256": data["elf_sha256"]}:
                raise ValueError("BENCH_INFO ELF digest mismatch")
        if args.usb_cycle:
            if args.profile != "n16r8-nav":
                raise ValueError("USB cycle requires n16r8-nav")
            from bench_usb_cycle import summarize
            with args.usb_cycle.open("rb") as stream:
                raw = stream.read(16385)
            result = summarize(raw, data, report_bytes, imu_report, args.phone_values)
            print(json.dumps(result, indent=2))
            if args.phone_values and not result.get("phone_values", {}).get("consistent"):
                return 1
            return int(any(result["checks"][key] != "verified" for key in result["checks"]
                           if key != "iphone_receipt"))
        if args.memory_cycle:
            from bench_memory import compare_memory
            widths = {"n16r8-nav": (4, 5), "n16r8-gpx": (6,), "n16r8-lcd": (7,)}
            if args.create is not None or args.imu_snapshots or args.profile not in widths:
                raise ValueError("memory requires an existing nav, gpx or lcd bench manifest and separate capture")
            with args.memory_cycle.open("rb") as stream:
                raw = stream.read(16385)
            if len(raw) > 16384:
                raise ValueError("memory capture too large")
            if len(raw.decode("utf-8").splitlines()) not in [3 * w for w in widths[args.profile]]:
                raise ValueError(f"memory group size does not match {args.profile}")
            data = {"profile": args.profile, "commit": args.commit, "elf_sha256": data["elf_sha256"],
                    "memory": compare_memory(raw, data["elf_sha256"]),
                    "evidence": {"manifest_sha256": hashlib.sha256(report_bytes).hexdigest(),
                                 "capture_sha256": hashlib.sha256(raw).hexdigest()}}
        elif args.imu_snapshots:
            if args.create is not None or args.profile not in ("imu", "n16r8-nav"):
                raise ValueError("IMU snapshots require an existing n16r8-nav or imu manifest")
            if args.profile == "imu" and not args.require_notify:
                raise ValueError("imu requires --imu-snapshots with --require-notify or --imu-cycle")
            data = imu_report(data, report_bytes, map(read_snapshot, args.imu_snapshots),
                              args.imu_cycle, args.require_notify, args.phone_values)
        print(json.dumps(data, sort_keys=True))
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    raise SystemExit(main())
