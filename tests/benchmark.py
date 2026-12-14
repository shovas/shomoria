#!/usr/bin/env python3
"""Benchmarking for tooling: wall time, peak RSS, and storage I/O per process.

Designed to be sampled while a child process runs (via ``sample(pid)`` in
the caller's poll loop) so peak RSS (VmHWM) and cumulative storage bytes
read/written by that child are captured before it exits.
"""
import resource
import time


def _proc_io(pid):
    try:
        values = {}
        with open(f"/proc/{pid}/io") as handle:
            for line in handle:
                key, _, value = line.partition(":")
                if key in ("read_bytes", "write_bytes"):
                    values[key] = int(value)
        return values.get("read_bytes", 0), values.get("write_bytes", 0)
    except (OSError, ValueError):
        return 0, 0


def _proc_peak_rss_kb(pid):
    try:
        with open(f"/proc/{pid}/status") as handle:
            for line in handle:
                if line.startswith("VmHWM:"):
                    return int(line.split()[1])
    except (OSError, IndexError, ValueError):
        pass
    return 0


class Benchmark:
    def __init__(self):
        self.started = time.monotonic()
        self.peak_rss_kb = 0
        self.read_bytes = 0
        self.write_bytes = 0

    def sample(self, pid):
        self.peak_rss_kb = max(self.peak_rss_kb, _proc_peak_rss_kb(pid))
        read_bytes, write_bytes = _proc_io(pid)
        self.read_bytes = max(self.read_bytes, read_bytes)
        self.write_bytes = max(self.write_bytes, write_bytes)

    def include_children_peak(self):
        self.peak_rss_kb = max(
            self.peak_rss_kb,
            resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss,
        )

    def as_dict(self):
        peak_rss_kb = self.peak_rss_kb
        if peak_rss_kb == 0:
            # No sampled data (e.g. non-Linux): fall back to the cumulative
            # peak RSS of waited-for children reported by the kernel.
            peak_rss_kb = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
        return {
            "seconds": round(time.monotonic() - self.started, 3),
            "peak_rss_kb": int(peak_rss_kb),
            "read_bytes": int(self.read_bytes),
            "write_bytes": int(self.write_bytes),
        }

    def format(self, label):
        return format_totals(label, self.as_dict())


def format_totals(label, totals):
    seconds = float(totals.get("seconds", 0.0)) or 0.001
    read_mb = totals.get("read_bytes", 0) / 1_000_000
    write_mb = totals.get("write_bytes", 0) / 1_000_000
    return (
        f"benchmark: {label} {seconds:.2f}s "
        f"peak-rss {totals.get('peak_rss_kb', 0) / 1_000:.1f} MB "
        f"read {read_mb:.1f} MB ({read_mb / seconds:.1f} MB/s) "
        f"write {write_mb:.1f} MB ({write_mb / seconds:.1f} MB/s)"
    )
