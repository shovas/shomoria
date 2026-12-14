#!/usr/bin/env python3
"""Generate bounded game scenarios, check properties, and minimize failures."""
import argparse
import copy
import hashlib
import json
import math
from pathlib import Path
import shutil
import sys
import time
import uuid
from concurrent.futures import ThreadPoolExecutor, as_completed
from generated_cases import FAMILIES, case_seed, derive_properties, generate_case
from progress_log import ThrottledProgress, resource_limit_warnings
from run_tests import detect_physical_cores
from scenario_execution import ROOT, ScenarioExecutor
from scenario_minimizer import Minimizer

GENERATOR_VERSION = 1

def save_failure(executor, document, result, family, seed, index, output, budget):
    destination = Path(output) / f'seed-{seed}-case-{index}-{uuid.uuid4().hex[:8]}'
    destination.mkdir(parents=True)
    (destination / 'original.json').write_text(json.dumps(document, indent=2) + '\n')
    if result.artifacts:
        shutil.copytree(result.artifacts, destination / 'original-run')
    target = result.signature
    probes = []
    def probe(candidate):
        observed = executor.run_document(candidate, persist_failure=False)
        probes.append({'signature': observed.signature})
        return observed.signature == target and observed.signature[0] != 'invalid_scenario'
    minimizer = Minimizer(probe, lambda value: derive_properties(value, family), budget)
    minimized = minimizer.minimize(document)
    verified = executor.run_document(minimized, artifact_dir=destination / 'minimized-run')
    reproduced = verified.signature == target
    if not reproduced:
        # Never publish a smaller file as a faithful reproducer without rechecking.
        (destination / 'unconfirmed-reduction.json').write_text(json.dumps(minimized, indent=2) + '\n')
        minimized = copy.deepcopy(document)
    (destination / 'minimized.json').write_text(json.dumps(minimized, indent=2) + '\n')
    report = {'generator_version': GENERATOR_VERSION, 'seed': seed, 'index': index,
              'case_seed': case_seed(seed, index), 'family': family, 'signature': target,
              'attempts': minimizer.attempts, 'budget': budget, 'reduction_reproduced': reproduced,
              'original_actions': len(document.get('actions', [])),
              'minimized_actions': len(minimized.get('actions', [])),
              'probes': probes,
              'replay': ['python3', 'tests/run_scenario.py', '--build-dir', str(executor.build),
                         '--scenario', str(destination / 'minimized.json')]}
    (destination / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    return destination, report

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, default=ROOT / 'build-test')
    parser.add_argument('--seed', type=int, default=42)
    parser.add_argument('--mode', choices=('quick', 'normal', 'full'), default='normal',
                        help='case-count preset (quick=10, normal=100, full=500); explicit --cases wins')
    parser.add_argument('--cases', type=int, default=None)
    parser.add_argument('--start-index', type=int, default=0)
    parser.add_argument('--max-actions', type=int, default=12)
    parser.add_argument('--timeout', type=float, default=2)
    parser.add_argument('--shrink-budget', type=int, default=80)
    parser.add_argument('--jobs', type=int, default=detect_physical_cores())
    parser.add_argument('--nice', type=int, default=10)
    parser.add_argument('--ionice', type=int, default=3)
    parser.add_argument('--output-dir', type=Path)
    args = parser.parse_args()
    if args.cases is None:
        args.cases = {'quick': 10, 'normal': 100, 'full': 500}[args.mode]
    if args.seed < 0 or args.start_index < 0 or args.cases < 1 or not 2 <= args.max_actions <= 64 or args.shrink_budget < 0 or args.jobs < 1:
        parser.error('seed/index/budget must be nonnegative, cases and jobs positive, and max-actions between 2 and 64')
    if not math.isfinite(args.timeout) or args.timeout <= 0:
        parser.error('timeout must be finite and positive')
    for warning in resource_limit_warnings(args.jobs):
        print(f"Warning: {warning}", file=sys.stderr)
    try:
        executor = ScenarioExecutor(args.build_dir, args.timeout, args.nice, args.ionice)
    except ValueError as error:
        parser.error(str(error))
    output = args.output_dir or executor.build / 'generated-failures'
    counts = dict.fromkeys(FAMILIES, 0)
    progress = ThrottledProgress(stream=sys.stdout)
    started = time.monotonic()

    # Cumulative sample tracking: every distinct document ever run is
    # recorded once in the build dir; re-runs of the same document are
    # counted as duplicates instead of growing the log.
    sample_log = executor.build / 'generated-sample-log.jsonl'
    known_digests = set()
    if sample_log.exists():
        for line in sample_log.read_text(encoding='utf-8').splitlines():
            try:
                known_digests.add(json.loads(line)['digest'])
            except (ValueError, KeyError):
                continue
    duplicate_samples = 0

    def run_one(offset):
        index = args.start_index + offset
        family, document = generate_case(args.seed, index, args.max_actions)
        return index, family, executor.run_document(document), document

    # Cases run in parallel (each in its own temporary work directory);
    # completion order only affects progress reporting, never results:
    # family counts are order-independent and a failure is always the
    # lowest failing index, handled sequentially below as before.
    passed = 0
    failure = None
    pool = ThreadPoolExecutor(max_workers=args.jobs)
    futures = {pool.submit(run_one, offset): offset for offset in range(args.cases)}
    try:
        for future in as_completed(futures):
            if future.cancelled():
                continue
            index, family, result, document = future.result()
            if result.code:
                if failure is None or index < failure[0]:
                    failure = (index, family, result)
                    for other, other_offset in futures.items():
                        if args.start_index + other_offset > index:
                            other.cancel()
                continue
            counts[family] += 1
            passed += 1
            digest = hashlib.sha256(json.dumps(document, sort_keys=True).encode()).hexdigest()
            if digest in known_digests:
                duplicate_samples += 1
            else:
                known_digests.add(digest)
                with sample_log.open('a', encoding='utf-8') as handle:
                    handle.write(json.dumps({'seed': args.seed, 'index': index, 'family': family, 'digest': digest}) + '\n')
            progress.emit(json.dumps({'event': 'progress', 'passed': passed, 'cases': args.cases}))
    finally:
        pool.shutdown(wait=True, cancel_futures=True)
    if failure is not None:
        index, family, result = failure
        if result.signature[0] == 'invalid_scenario':
            print(json.dumps({'event': 'generator_error', 'seed': args.seed, 'index': index,
                              'family': family, 'signature': result.signature, 'artifacts': str(result.artifacts)}), flush=True)
            return 1
        _, document = generate_case(args.seed, index, args.max_actions)
        destination, report = save_failure(executor, document, result, family, args.seed,
                                           index, output, args.shrink_budget)
        print(json.dumps({'event': 'failure', 'seed': args.seed, 'index': index, 'family': family,
                          'signature': result.signature, 'artifacts': str(destination),
                          'reduction_reproduced': report['reduction_reproduced']}), flush=True)
        return 1
    print(json.dumps({'event': 'passed', 'seed': args.seed, 'start_index': args.start_index,
                      'cases': args.cases, 'families': counts, 'replay': True,
                      'seconds': round(time.monotonic() - started, 3),
                      'benchmark': executor.benchmark_totals,
                      'sample_log': str(sample_log), 'duplicate_samples': duplicate_samples}), flush=True)
    return 0

if __name__ == '__main__':
    raise SystemExit(main())
