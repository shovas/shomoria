#!/usr/bin/env python3
"""Throttled progress logging for long-running tools.

Routine progress is emitted at most once per second so output stays useful
for realtime monitoring without flooding; errors and important state
changes pass through immediately via ``emit(..., force=True)``.
"""
import sys
import time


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
