"""Shared isolated execution for scripts, JSON scenarios, replay, and generators."""
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import uuid
from benchmark import Benchmark
from scenario_format import compile_scenario, load_scenario

ROOT = Path(__file__).resolve().parents[1]


_IONICE_UNAVAILABLE_NOTED = False


def wrap_priority(cmd, nice_val=10, ionice_cls=3):
    """Prefix a command with nice/ionice where available (defaults 10/idle)."""
    global _IONICE_UNAVAILABLE_NOTED
    prefix = []
    if nice_val is not None and shutil.which("nice"):
        prefix.extend(["nice", "-n", str(nice_val)])
    if ionice_cls is not None and platform.system() == "Linux" and shutil.which("ionice"):
        prefix.extend(["ionice", "-c", str(ionice_cls)])
    elif ionice_cls is not None and not _IONICE_UNAVAILABLE_NOTED:
        _IONICE_UNAVAILABLE_NOTED = True
        print("Note: ionice is unavailable on this platform; continuing without I/O priority.", file=sys.stderr)
    return prefix + list(cmd)
_NO_DOCUMENT = object()

def first_difference(expected, actual, path='$'):
    if type(expected) is not type(actual):
        return {'path': path, 'expected': expected, 'actual': actual}
    if isinstance(expected, dict):
        for key in sorted(set(expected) | set(actual)):
            if key not in expected or key not in actual:
                return {'path': path + '.' + key, 'expected': expected.get(key), 'actual': actual.get(key)}
            difference = first_difference(expected[key], actual[key], path + '.' + key)
            if difference:
                return difference
    elif isinstance(expected, list):
        if len(expected) != len(actual):
            return {'path': path + '.length', 'expected': len(expected), 'actual': len(actual)}
        for index, (left, right) in enumerate(zip(expected, actual)):
            difference = first_difference(left, right, f'{path}[{index}]')
            if difference:
                return difference
    elif expected != actual:
        return {'path': path, 'expected': expected, 'actual': actual}
    return None

class RunResult:
    def __init__(self, code, stdout, stderr=b'', artifacts=None):
        self.code, self.stdout, self.stderr, self.artifacts = code, stdout, stderr, artifacts
        self.records = []
        self.protocol_error = False
        for line in stdout.decode('utf-8', errors='replace').splitlines():
            try:
                record = json.loads(line)
                if not isinstance(record, dict):
                    raise ValueError('record is not an object')
                self.records.append(record)
            except ValueError:
                self.protocol_error = True

    @property
    def state(self):
        for record in reversed(self.records):
            if 'state' in record:
                return record['state']
        return None

    @property
    def signature(self):
        if self.code == 0:
            return None
        for record in reversed(self.records):
            if 'invariant' in record:
                return ('invariant', record['invariant'])
            if record.get('property') == 'protocol':
                return ('protocol',)
            if record.get('property') == 'determinism':
                return ('determinism', record['difference']['path'])
            if 'assertion' in record:
                return ('assertion', record['assertion']['field'])
            if 'error' in record:
                message = record['error']
                if message.startswith(('Invalid fixture:', 'Invalid map:')) or record.get('invalid_scenario'):
                    return ('invalid_scenario', message)
                if message == 'Scenario timed out':
                    return ('timeout',)
                if 'Unexpected input request' in message:
                    return ('input_exhaustion',)
                if 'step budget' in message:
                    return ('step_budget',)
                return ('runtime', message.split('\n')[0])
        return ('process', self.code)

class ScenarioExecutor:
    def __init__(self, build, timeout=15, nice=10, ionice=3):
        self.build = Path(build).resolve()
        self.timeout = timeout
        self.nice = nice
        self.ionice = ionice
        self._benchmark_lock = threading.Lock()
        self.benchmark_totals = {"calls": 0, "seconds": 0.0, "peak_rss_kb": 0, "read_bytes": 0, "write_bytes": 0}
        self.program = self.build / 'tests/umoria_scenario_runner'
        if not self.program.exists():
            self.program = self.program.with_suffix('.exe')
        if not self.program.exists():
            raise ValueError('Build umoria_scenario_runner first with BUILD_TESTING=ON')

    def prepare(self, work, selected_map, commands):
        work.mkdir(parents=True, exist_ok=True)
        resources = self.build / 'umoria'
        if os.name == 'nt':
            shutil.copytree(resources / 'data', work / 'data')
            shutil.copytree(ROOT / 'tests/fixtures', work / 'fixtures')
            for name in ('scores.dat', 'LICENSE'):
                shutil.copyfile(resources / name, work / name)
        else:
            os.symlink(resources / 'data', work / 'data', target_is_directory=True)
            os.symlink(ROOT / 'tests/fixtures', work / 'fixtures', target_is_directory=True)
            os.symlink(resources / 'LICENSE', work / 'LICENSE')
            shutil.copyfile(resources / 'scores.dat', work / 'scores.dat')
        shutil.copyfile(selected_map, work / 'scenario-map.txt')
        (work / 'scenario.txt').write_text(commands, encoding='utf-8')

    def _accumulate_benchmark(self, bench):
        totals_sample = bench.as_dict()
        with self._benchmark_lock:
            totals = self.benchmark_totals
            totals["calls"] += 1
            totals["seconds"] = round(totals["seconds"] + totals_sample["seconds"], 3)
            totals["peak_rss_kb"] = max(totals["peak_rss_kb"], totals_sample["peak_rss_kb"])
            totals["read_bytes"] += totals_sample["read_bytes"]
            totals["write_bytes"] += totals_sample["write_bytes"]

    def run_process(self, work):
        bench = Benchmark()
        process = subprocess.Popen(
            wrap_priority([str(self.program), 'scenario-map.txt', 'scenario.txt'], self.nice, self.ionice),
            cwd=work, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        stop_sampling = threading.Event()

        def sample_loop():
            while not stop_sampling.wait(0.01):
                bench.sample(process.pid)

        sampler = threading.Thread(target=sample_loop, daemon=True)
        sampler.start()
        timed_out = False
        try:
            stdout, stderr = process.communicate(timeout=self.timeout)
        except subprocess.TimeoutExpired:
            timed_out = True
            process.kill()
            stdout, stderr = process.communicate()
        finally:
            stop_sampling.set()
            sampler.join()
        bench.sample(process.pid)
        self._accumulate_benchmark(bench)
        if timed_out:
            output = stdout or b''
            output += (json.dumps({'error': 'Scenario timed out'}) + '\n').encode()
            return RunResult(1, output, stderr or b'')
        return RunResult(process.returncode, stdout, stderr)

    def run_document(self, document, base_dir=None, persist_failure=True, artifact_dir=None):
        return self._run(document=document, base_dir=base_dir, persist_failure=persist_failure, artifact_dir=artifact_dir)

    def run_file(self, path):
        return self._run(source=Path(path).resolve())

    def run_script(self, commands, selected_map):
        return self._run(commands=commands, selected_map=Path(selected_map).resolve())

    def run_script_file(self, path, selected_map):
        return self._run(script=Path(path).resolve(), selected_map=Path(selected_map).resolve())

    def _run(self, document=_NO_DOCUMENT, base_dir=None, source=None, script=None, commands=None, selected_map=None,
             persist_failure=True, artifact_dir=None):
        with tempfile.TemporaryDirectory(prefix='umoria-scenario-') as directory:
            work = Path(directory)
            try:
                if script:
                    commands = script.read_text(encoding='utf-8')
                if source:
                    shutil.copyfile(source, work / 'scenario.json')
                    document = load_scenario(source)
                    base_dir = source.parent
                elif document is not _NO_DOCUMENT:
                    (work / 'scenario.json').write_text(json.dumps(document, indent=2) + '\n', encoding='utf-8')
                if document is not _NO_DOCUMENT:
                    fixture, commands = compile_scenario(document)
                    selected_map = Path(base_dir or ROOT / 'tests/fixtures') / fixture
                    if not selected_map.exists():
                        selected_map = ROOT / 'tests/fixtures' / fixture
                (work / 'scenario.txt').write_text(commands, encoding='utf-8')
                self.prepare(work, selected_map.resolve(), commands)
                result = self.run_process(work)
                if result.code == 0 and (result.protocol_error or (document is not _NO_DOCUMENT and result.state is None)):
                    result = RunResult(1, result.stdout + (json.dumps({'error': 'Scenario did not produce valid JSON state', 'property': 'protocol'}) + '\n').encode(), result.stderr)
                if result.code == 0 and document is not _NO_DOCUMENT and document.get('check_replay', False):
                    replay_dir = work / 'replay'
                    self.prepare(replay_dir, work / 'scenario-map.txt', commands)
                    replay = self.run_process(replay_dir)
                    (work / 'replay-stdout.jsonl').write_bytes(replay.stdout)
                    (work / 'replay-stderr.txt').write_bytes(replay.stderr)
                    if replay.code:
                        result = replay
                        for name in ('failure-state.json', 'failure-screen.txt', 'failure-trace.txt'):
                            if (replay_dir / name).exists():
                                shutil.copyfile(replay_dir / name, work / name)
                    elif replay.protocol_error or replay.state is None:
                        result = RunResult(1, result.stdout + (json.dumps({'error': 'Replay did not produce valid JSON state', 'property': 'protocol'}) + '\n').encode(), replay.stderr)
                    else:
                        difference = first_difference(result.state, replay.state)
                        if difference:
                            (work / 'failure-state.json').write_text(json.dumps(result.state))
                            (work / 'replay-state.json').write_text(json.dumps(replay.state))
                            record = {'error': 'Repeated identical scenario produced a different state',
                                      'property': 'determinism', 'difference': difference}
                            result = RunResult(1, result.stdout + (json.dumps(record) + '\n').encode(), result.stderr)
            except (ValueError, OSError) as error:
                result = RunResult(1, (json.dumps({'error': str(error), 'invalid_scenario': True}) + '\n').encode())
            if result.code and persist_failure:
                (work / 'stdout.jsonl').write_bytes(result.stdout)
                (work / 'stderr.txt').write_bytes(result.stderr)
                destination = Path(artifact_dir) if artifact_dir else self.build / 'scenario-failures' / uuid.uuid4().hex
                shutil.copytree(work, destination, symlinks=False)
                result.artifacts = destination
            return result
