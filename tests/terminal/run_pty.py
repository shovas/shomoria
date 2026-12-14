#!/usr/bin/env python3
"""Run a terminal scenario with isolated files, bounded waits, and diagnostics."""
import argparse
import errno
import fcntl
import os
from pathlib import Path
import pty
import select
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from benchmark import Benchmark

parser = argparse.ArgumentParser()
parser.add_argument('--resources', required=True)
parser.add_argument('--fixtures', required=True)
parser.add_argument('--term', default='xterm')
parser.add_argument('--rows', type=int, default=24)
parser.add_argument('--columns', type=int, default=80)
parser.add_argument('--nice', type=int, default=10)
parser.add_argument('--ionice', type=int, default=3)
parser.add_argument('--expect')
parser.add_argument('--forbid', action='append', default=[], help='Fail if this text appears in the terminal transcript')
parser.add_argument('--exit-code', type=int, default=0)
parser.add_argument('--split-input', action='store_true')
parser.add_argument('--interrupt-input', action='store_true')
parser.add_argument('--send-on', nargs=2, action='append', default=[], metavar=('MARKER', 'KEYS'),
                    help='Send text (with Python byte escapes) after matching fresh terminal output')
parser.add_argument('--save-input', type=Path, help='Stage this save under --save-name')
parser.add_argument('--save-output', help='Export the generated save after a successful run')
parser.add_argument('--keep-failed-save', action='store_true', help='Also export an existing save when the PTY checks fail')
parser.add_argument('--save-name', default='roundtrip.sav', choices=('roundtrip.sav', 'game.sav', 'lifecycle.sav'))
parser.add_argument('--omit-score-file', action='store_true', help='Do not copy scores.dat into the isolated run directory')
parser.add_argument('--empty-score-file', action='store_true', help='Create an empty score file for the child')
parser.add_argument('--env', action='append', default=[], help='Set an environment variable for the child (NAME=VALUE)')
parser.add_argument('command', nargs=argparse.REMAINDER)
args = parser.parse_args()
command = args.command[1:] if args.command[:1] == ['--'] else args.command
if not command:
    parser.error('command required')

with tempfile.TemporaryDirectory(prefix='umoria-test-') as work:
    resources = Path(args.resources)
    if os.name == 'nt':
        shutil.copytree(resources / 'data', Path(work) / 'data')
        for name in ('LICENSE',) if args.omit_score_file else ('scores.dat', 'LICENSE'):
            shutil.copy2(resources / name, Path(work) / name)
        shutil.copytree(args.fixtures, Path(work) / 'fixtures')
    else:
        os.symlink(resources / 'data', Path(work) / 'data', target_is_directory=True)
        os.symlink(resources / 'LICENSE', Path(work) / 'LICENSE')
        os.symlink(Path(args.fixtures).resolve(), Path(work) / 'fixtures', target_is_directory=True)
        if not args.omit_score_file:
            shutil.copy2(resources / 'scores.dat', Path(work) / 'scores.dat')
    if args.empty_score_file:
        (Path(work) / 'scores.dat').write_bytes(b'')
    save_path = Path(work) / args.save_name
    if args.save_input:
        shutil.copy2(args.save_input, save_path)
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack('HHHH', args.rows, args.columns, 0, 0))
    env = dict(os.environ, TERM=args.term, LINES=str(args.rows), COLUMNS=str(args.columns), HOME=work, LC_ALL='C', TZ='UTC')
    for assignment in args.env:
        name, value = assignment.split('=', 1)
        env[name] = value
    launch = list(command)
    if shutil.which("nice"):
        launch = ["nice", "-n", str(args.nice)] + launch
    else:
        print("Note: nice is unavailable on this platform; continuing without priority.", file=sys.stderr)
    if shutil.which("ionice"):
        launch = ["ionice", "-c", str(args.ionice)] + launch
    else:
        print("Note: ionice is unavailable on this platform; continuing without I/O priority.", file=sys.stderr)
    process = subprocess.Popen(launch, cwd=work, env=env, stdin=slave,
                               stdout=slave, stderr=slave, start_new_session=True)
    bench = Benchmark()
    os.close(slave)
    transcript = bytearray()
    deadline = time.monotonic() + 15
    sent = False
    interrupt_sent = False
    timed_out = False
    send_index = 0
    output_offset = 0
    try:
        while True:
            bench.sample(process.pid)
            if time.monotonic() >= deadline:
                timed_out = True
                os.killpg(process.pid, signal.SIGKILL)
                break
            ready, _, _ = select.select([master], [], [], 0.1)
            if ready:
                try:
                    data = os.read(master, 65536)
                except OSError as error:
                    if error.errno == errno.EIO:
                        break
                    raise
                if not data:
                    break
                transcript.extend(data)
                while send_index < len(args.send_on):
                    marker, keys = args.send_on[send_index]
                    offset = transcript.find(marker.encode(), output_offset)
                    if offset < 0:
                        break
                    os.write(master, keys.encode().decode('unicode_escape').encode('latin-1'))
                    send_index += 1
                    output_offset = offset + len(marker.encode())
                if args.split_input and not sent and b'READY_FOR_SPLIT_INPUT' in transcript:
                    # Deliberate fragmentation tests the decoder's inter-byte timeout.
                    for chunk in (b'\x1b', b'[1;', b'2Az'):
                        os.write(master, chunk)
                        time.sleep(0.01)
                    sent = True
                if args.interrupt_input and not interrupt_sent and b'READY_FOR_INTERRUPT_INPUT' in transcript:
                    os.write(master, b'x')
                    interrupt_sent = True
            elif process.poll() is not None:
                break
        process.wait(timeout=2)
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()
        os.close(master)
    print(bench.format(command[0]), file=sys.stderr, flush=True)
    output = transcript.decode('utf-8', errors='replace')
    failures = []
    if timed_out:
        failures.append('scenario timed out')
    if process.returncode != args.exit_code:
        failures.append(f'exit code {process.returncode}, expected {args.exit_code}')
    if args.expect and args.expect not in output:
        failures.append(f'missing output: {args.expect!r}')
    for text in args.forbid:
        if text in output:
            failures.append(f'unexpected output: {text!r}')
    if send_index < len(args.send_on):
        failures.append(f'pending terminal marker: {args.send_on[send_index][0]!r}')
    if args.split_input and not sent:
        failures.append('split-input readiness marker never appeared')
    if args.interrupt_input and not interrupt_sent:
        failures.append('interrupt-input readiness marker never appeared')
    if failures:
        if args.keep_failed_save and args.save_output and save_path.is_file():
            shutil.copyfile(save_path, args.save_output)
        print('\n'.join(failures))
        print('Command:', command)
        print('Terminal:', args.term)
        print('Transcript (escaped):', repr(output))
        raise SystemExit(1)
    if args.save_output:
        shutil.copyfile(save_path, args.save_output)
    print('PASS', ' '.join(command[1:]))
