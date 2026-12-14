#!/usr/bin/env python3
"""Throttled progress logging for long-running tools.

Routine progress is emitted at most once per second so output stays useful
for realtime monitoring without flooding; errors and important state
changes pass through immediately via ``emit(..., force=True)``.
"""
import sys
import time

try:
    import resource
except ImportError:  # non-Unix platforms have no getrlimit
    resource = None


class ThrottledProgress:
    def __init__(self, stream=None, interval=1.0):
        self.stream = stream if stream is not None else sys.stderr
        self.interval = interval
        self._last_emit = time.monotonic()

    def emit(self, message, force=False):
        now = time.monotonic()
        if force or now - self._last_emit >= self.interval:
            print(message, file=self.stream, flush=True)
            self._last_emit = now
            return True
        return False


def resource_limit_warnings(jobs):
    """Warn when soft user limits look tight for the planned parallelism.

    Checks RLIMIT_NOFILE and RLIMIT_NPROC against ``jobs`` (each worker
    can hold many open files/processes over its lifetime); callers print
    the returned warnings to stderr before starting heavy parallel work.
    """
    if resource is None:
        return []
    warnings = []
    for name, limit in (("nofile", resource.RLIMIT_NOFILE), ("nproc", resource.RLIMIT_NPROC)):
        try:
            soft, _hard = resource.getrlimit(limit)
        except (OSError, ValueError):
            continue
        if soft != resource.RLIM_INFINITY and soft < max(256, jobs * 16):
            warnings.append(
                f"soft {name} limit is {soft} for jobs={jobs}; "
                f"consider raising it (ulimit -{'n' if name == 'nofile' else 'u'}) before heavy parallel runs"
            )
    return warnings
