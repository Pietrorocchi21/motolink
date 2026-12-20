"""Validate USB boot markers around each ordered group of responses."""
import re


class BootContinuity:
    def __init__(self):
        self.tokens = set()
        self.last = None
        self.modern = None

    def observe(self, start=None, end=None):
        modern = start is not None or end is not None
        if self.modern is not None and modern != self.modern:
            raise ValueError("mixed legacy and marked groups")
        self.modern = modern
        if not modern:
            return
        for bound in (start, end):
            if not isinstance(bound, dict) or set(bound) != {"boot_id", "uptime_ms"}:
                raise ValueError("invalid boot marker")
            token = bound["boot_id"]
            if token is not None and (not isinstance(token, str) or
                                      not re.fullmatch("[0-9a-f]{32}", token) or token == "0"*32):
                raise ValueError("invalid boot ID")
            self.tokens.add(token)
            if len(self.tokens) != 1:
                raise ValueError("mixed boot identifiers")
            ms = bound["uptime_ms"]
            if type(ms) is not int or not 0 <= ms <= 0xffffffff:
                raise ValueError("invalid uptime")
        if end["uptime_ms"] < start["uptime_ms"] or (
                self.last is not None and start["uptime_ms"] <= self.last):
            raise ValueError("inconsistent boot uptime")
        self.last = end["uptime_ms"]

    def report(self):
        verified = bool(self.modern and None not in self.tokens)
        return {"boot_verified": verified,
                "boot_evidence": "matched" if verified else ("unavailable" if self.modern else "legacy")}
