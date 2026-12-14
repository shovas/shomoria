#!/usr/bin/env python3
"""Exercise the public executable through character creation, save, and resume."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from benchmark import Benchmark

HERE = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game', type=Path)
    parser.add_argument('--check-saves', type=Path, help='Path to umoria_gameplay_tests')
    parser.add_argument('--failure-dir', type=Path, help='Retain failed sessions under this directory')
    parser.add_argument('--export-save', type=Path)
    parser.add_argument('--export-resumed-save', type=Path)
    args = parser.parse_args()
    bench = Benchmark()
    bench.sample(os.getpid())
    game = args.game.resolve()
    save_name = 'lifecycle.sav'
    runner = [sys.executable, str(HERE / 'run_pty.py'), '--resources', str(game.parent),
              '--fixtures', str(HERE.parent / 'fixtures'), '--save-name', save_name,
              '--expect', 'Saving game...', '--forbid', 'Please try again without that save file.']
    if args.failure_dir:
        runner.append('--keep-failed-save')

    def run(stages, *options):
        inputs = [arg for marker, keys in stages for arg in ('--send-on', marker, keys)]
        subprocess.run([*runner, *inputs, *options, '--', str(game), '-s', '123', save_name], check=True)

    splash = ('press any key to continue ]', ' ')
    save = [('Press ? for help', r' 65\x18'), ('more-', ' '), splash]
    with tempfile.TemporaryDirectory(prefix='umoria-lifecycle-') as work:
        first_save = Path(work) / 'new.sav'
        second_save = Path(work) / 'resumed.sav'
        try:
            run([
                splash,
                ('Choose a race', 'a'),
                ('m) Male', 'm'),
                ('to accept characteristics', r'\x1b'),
                ('a) Warrior', 'a'),
                ("Enter your player's name", r'Upstream Hero\n'),
                ('press any key to continue, or Q', 'x'),
                *save,
            ], '--save-output', str(first_save))
            run([splash, ('ile character description', ' '), ('Press ? for help', '.'),
                 ('Which direction?', '4x'), ('@', r'\x18'), ('more-', ' '), splash],
                '--save-input', str(first_save), '--save-output', str(second_save),
                '--forbid', 'Choose a race')
            if args.check_saves:
                checker = args.check_saves.resolve()
                for stage, save_path in (('created', first_save), ('resumed', second_save)):
                    subprocess.run([str(checker), '--check-lifecycle-save', stage, str(save_path)],
                                   cwd=work, check=True)
            if args.export_save:
                args.export_save.write_bytes(first_save.read_bytes())
            if args.export_resumed_save:
                args.export_resumed_save.write_bytes(second_save.read_bytes())
        except (subprocess.CalledProcessError, OSError):
            if args.failure_dir:
                args.failure_dir.mkdir(parents=True, exist_ok=True)
                artifacts = tempfile.mkdtemp(prefix='cli.lifecycle-', dir=args.failure_dir)
                shutil.copytree(work, artifacts, dirs_exist_ok=True)
                print(f'Lifecycle artifacts retained in {artifacts}', file=sys.stderr)
            raise
    bench.sample(os.getpid())
    bench.include_children_peak()
    print(bench.format("cli_lifecycle"), file=sys.stderr, flush=True)


if __name__ == '__main__':
    main()
