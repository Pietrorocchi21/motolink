"""Offline consistency checks for three groups from one USB capture."""
import json
import re
from compare_imu_snapshots import unique_keys


def compare_memory(raw, elf):
    lines = raw.decode("utf-8").splitlines()
    phases = ("before", "during", "after")
    if len(lines) != 12:
        raise ValueError("expected three memory groups of four lines")
    samples = {}
    previous = None
    for i, phase in enumerate(phases):
        marker, identity, status, stack = [
            json.loads(line, object_pairs_hook=unique_keys) for line in lines[i*4:i*4+4]]
        if not all(isinstance(row, dict) for row in (marker, identity, status, stack)):
            raise ValueError("expected JSON objects")
        session = marker.get("session")
        if (set(marker) != {"session", "phase"} or marker["phase"] != phase or
                not isinstance(session, str) or not re.fullmatch("[a-f0-9]{32}", session)):
            raise ValueError("invalid capture session or phase")
        if identity != {"elf_sha256": elf}:
            raise ValueError("memory build mismatch")
        mac = status.get("mac")
        if not isinstance(mac, str) or not re.fullmatch("[0-9A-F]{12}", mac) or mac == "0"*12:
            raise ValueError("missing device identity")
        if stack.get("task") != "main" or set(stack) != {
                "task", "min_free_stack_bytes", "min_free_internal_heap_bytes"}:
            raise ValueError("expected main stack and internal heap minima")
        uptime = status.get("uptime_ms")
        values = (stack["min_free_stack_bytes"], stack["min_free_internal_heap_bytes"])
        if any(type(n) is not int or not 0 <= n <= 0xffffffff for n in (uptime, *values)):
            raise ValueError("invalid memory or uptime value")
        if previous:
            device, last_ms, last_values = previous
            if device != (session, mac) or uptime <= last_ms:
                raise ValueError("inconsistent session, device or uptime")
            if any(n > old for n, old in zip(values, last_values)):
                raise ValueError("minimum increased, check for a restart")
        previous = ((session, mac), uptime, values)
        samples[phase] = dict(stack, uptime_ms=uptime)
    return {"samples": samples, "boot_verified": False, "zero_minimum": 0 in values,
            "drop_bytes": {key: samples["before"][key] - samples["after"][key]
                           for key in stack if key != "task"}}
