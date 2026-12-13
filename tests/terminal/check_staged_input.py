"""Emit two staged input markers in one write and verify both replies."""
import os
import select
import tty

tty.setraw(0)
os.write(1, b'MARK ONE MARK TWO')
for expected in (b'a', b'b'):
    if not select.select([0], [], [], 2)[0] or os.read(0, 1) != expected:
        raise SystemExit('Missing or incorrect staged reply')
print('Both replies received')
