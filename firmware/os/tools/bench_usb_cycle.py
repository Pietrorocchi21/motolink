"""Read one ordered n16r8-nav response stream, without exporting raw identifiers."""
import hashlib
import json

from bench_boot import BootContinuity
from bench_memory import compare_memory
from compare_imu_snapshots import unique_keys


class PollIntervalError(ValueError):
    """The firmware cannot poll this many times between the markers."""


class PhoneIntervalError(ValueError):
    """Safe diagnostic without any capture path or raw values."""

    def __init__(self, phase, detail):
        super().__init__(f"{phase}: phone values inconsistent with cycle ({detail})")


def summarize(raw, manifest, report_bytes, imu_report, phone_values=None):
    checks = dict.fromkeys(("build", "boot", "imu_valid_progress", "gatt_reconnect",
                            "memory_readings", "iphone_receipt"), "unknown")
    result = dict(profile=manifest["profile"], commit=manifest["commit"], checks=checks,
                  manifest_sha256=hashlib.sha256(report_bytes).hexdigest(),
                  physical_source_verified=False)
    if len(raw) > 16384:
        return dict(result, reason="capture too large")
    result["capture_sha256"] = hashlib.sha256(raw).hexdigest()
    lines = raw.splitlines()
    if len(lines) != 31:
        return dict(result, reason="expected four complete USB groups (31 responses)")
    try:
        rows = [json.loads(line.decode(), object_pairs_hook=unique_keys) for line in lines]
    except ValueError:
        return dict(result, reason="invalid JSON or duplicate field")
    groups = [rows[:8], rows[8:15], rows[15:23], rows[23:]]
    if any(g[1] != {"elf_sha256": manifest["elf_sha256"]} for g in groups):
        checks["build"] = "failed"
        return dict(result, reason="missing or different BENCH_INFO")
    checks["build"] = "verified"
    boot = BootContinuity()
    try:
        for group in groups:
            boot.observe(group[0], group[-1])
    except ValueError as exc:
        checks["boot"] = "failed"
        return dict(result, reason=str(exc))
    if not boot.report()["boot_verified"]:
        return dict(result, reason="boot identity unavailable")
    checks["boot"] = "verified"

    def encode(rows):
        return b"\n".join(json.dumps(row).encode() for row in rows)

    memory = []
    for phase, group in zip(("before", "during", "after"), (groups[0], groups[2], groups[3])):
        memory.extend([dict(session=group[0]["boot_id"], phase=phase), *group[:2], *group[-2:]])
    try:
        stats = compare_memory(encode(memory), manifest["elf_sha256"])
        checks["memory_readings"] = "verified"
        result["memory_drop_bytes"] = stats["drop_bytes"]
        result["zero_minimum"] = stats["zero_minimum"]
    except ValueError as exc:
        checks["memory_readings"] = "failed"
        result["memory_error"] = str(exc)

    snapshots = [encode(group[:6] + group[-1:]) for group in groups]
    try:
        imu = imu_report(manifest, report_bytes, snapshots, True, True)["imu"]
    except PollIntervalError as exc:
        return dict(result, reason=str(exc))
    except ValueError:
        return dict(result, reason="inconsistent or insufficient IMU and notification counters")
    result["gatt_accepts"] = imu["gatt_accepts"]
    checks["imu_valid_progress"] = "verified" if imu["valid_samples_progress"] else "failed"
    if all(d["telemetry_delta"]["valid_samples"] > d["telemetry_delta"]["gyro_range_drops"]
           for d in imu["intervals"].values()):
        checks["gatt_reconnect"] = "verified" if imu["reconnect_pattern"] else "failed"
    if phone_values:
        # Run only after USB analysis so bad phone data cannot erase its evidence.
        result["phone_values"] = {"source_verified": False, "consistent": False}
        try:
            paired = imu_report(manifest, report_bytes, snapshots, True, True, phone_values)["imu"]
            result["phone_values"] = dict(paired["phone_values"], consistent=True)
        except PhoneIntervalError as exc:
            result["reason"] = str(exc)
        except (ValueError, OSError):
            result["reason"] = "phone values unavailable or inconsistent with USB intervals"
    return result
