#!/usr/bin/env python3
"""Drive the game without a terminal; stdout is JSON Lines from the C++ driver."""
import argparse
import json
import math
from pathlib import Path
import sys
from benchmark import format_totals
from scenario_execution import ROOT, ScenarioExecutor

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, default=ROOT / 'build-test')
    parser.add_argument('--map', type=Path, help='ASCII map for a text script')
    source = parser.add_mutually_exclusive_group()
    source.add_argument('--script', type=Path, help='Text commands instead of stdin')
    source.add_argument('--scenario', type=Path, help='Declarative JSON fixture, actions, and expectations')
    parser.add_argument('--timeout', type=float, default=15)
    parser.add_argument('--nice', type=int, default=10)
    parser.add_argument('--ionice', type=int, default=3)
    args = parser.parse_args()
    if not math.isfinite(args.timeout) or args.timeout <= 0:
        parser.error('--timeout must be finite and positive')
    if args.scenario and args.map:
        parser.error('--scenario specifies its own fixture; omit --map')
    try:
        executor = ScenarioExecutor(args.build_dir, args.timeout, args.nice, args.ionice)
    except ValueError as error:
        parser.error(str(error))
    if args.scenario:
        result = executor.run_file(args.scenario)
    elif args.script:
        result = executor.run_script_file(args.script, args.map or ROOT / 'tests/fixtures/corridor.txt')
    else:
        result = executor.run_script(sys.stdin.read(), args.map or ROOT / 'tests/fixtures/corridor.txt')
    sys.stdout.buffer.write(result.stdout)
    sys.stderr.buffer.write(result.stderr)
    print(format_totals("scenario", executor.benchmark_totals), file=sys.stderr, flush=True)
    if result.artifacts:
        print(json.dumps({'artifacts': str(result.artifacts)}), file=sys.stderr)
    return 0 if result.code == 0 else 1

if __name__ == '__main__':
    raise SystemExit(main())
