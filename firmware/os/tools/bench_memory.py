"""Offline consistency checks for three groups from one USB capture."""
import json
import re
from bench_boot import BootContinuity
from compare_imu_snapshots import unique_keys


def compare_memory(raw, elf):
    lines = raw.decode("utf-8").splitlines()
    phases = ("before", "during", "after")
    if len(lines) not in (12, 15, 18):
        raise ValueError("expected three complete memory groups")
    width = len(lines) // len(phases)
    modern = width >= 5
    boot = BootContinuity()
    samples = {}
    previous = None
    for i, phase in enumerate(phases):
        group = [json.loads(line, object_pairs_hook=unique_keys)
                 for line in lines[i*width:(i+1)*width]]
        if not all(isinstance(row, dict) for row in group):
            raise ValueError("expected JSON objects")
        if modern:
            if width == 6:
                worker = group.pop(4)
                if (set(worker) != {"task", "min_free_stack_bytes"} or
                        worker["task"] != "gnss_sd"):
                    raise ValueError("expected SD worker stack minimum")
            marker, status, identity, stack, end = group
            boot.observe(status, end)
            device_id = status["boot_id"]
        else:
            boot.observe()
            marker, identity, status, stack = group
            device_id = status.get("mac")
            if ("boot_id" in status or not isinstance(device_id, str) or
                    not re.fullmatch("[0-9A-F]{12}", device_id) or device_id == "0"*12):
                raise ValueError("invalid legacy status")
        session = marker.get("session")
        if (set(marker) != {"session", "phase"} or marker["phase"] != phase or
                not isinstance(session, str) or not re.fullmatch("[a-f0-9]{32}", session)):
            raise ValueError("invalid capture session or phase")
        if identity != {"elf_sha256": elf}:
            raise ValueError("memory build mismatch")
        if stack.get("task") != "main" or set(stack) != {
                "task", "min_free_stack_bytes", "min_free_internal_heap_bytes"}:
            raise ValueError("expected main stack and internal heap minima")
        uptime = status.get("uptime_ms")
        values = (stack["min_free_stack_bytes"], stack["min_free_internal_heap_bytes"])
        if width == 6:
            sd = worker["min_free_stack_bytes"]
            if sd is None:
                raise ValueError("SD worker unavailable, memory comparison inconclusive")
            stack["min_free_sd_stack_bytes"] = sd
            values += (sd,)
        if any(type(n) is not int or not 0 <= n <= 0xffffffff for n in (uptime, *values)):
            raise ValueError("invalid memory or uptime value")
        if previous:
            device, last_ms, last_values = previous
            if device != (session, device_id) or (not modern and uptime <= last_ms):
                raise ValueError("inconsistent session, device or uptime")
            if any(n > old for n, old in zip(values, last_values)):
                raise ValueError("minimum increased, check for a restart")
        previous = ((session, device_id), uptime, values)
        samples[phase] = dict(stack, uptime_ms=uptime)
    return {"samples": samples, **boot.report(),
            "zero_minimum": 0 in values,
            "drop_bytes": {key: samples["before"][key] - samples["after"][key]
                           for key in stack if key != "task"}}
