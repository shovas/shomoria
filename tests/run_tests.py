#!/usr/bin/env python3
"""Tiered Umoria test runner (--mode quick|normal|full) with physical-core parallelism."""
from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import time

from benchmark import Benchmark
from progress_log import ThrottledProgress, resource_limit_warnings

ROOT = Path(__file__).resolve().parents[1]


class CoverageBelowMinimum(RuntimeError):
    pass


def detect_physical_cores() -> int:
    system = platform.system()
    if system == "Linux" and shutil.which("lscpu"):
        out = subprocess.check_output(["lscpu", "-p=CORE,SOCKET"], text=True)
        cores = {line.strip() for line in out.splitlines() if line and not line.startswith("#")}
        if cores:
            return len(cores)
    elif system == "Darwin" and shutil.which("sysctl"):
        out = subprocess.check_output(["sysctl", "-n", "hw.physicalcpu"], text=True).strip()
        if out.isdigit() and int(out) > 0:
            return int(out)
    return max(1, (os.cpu_count() or 1) // 2)


_IONICE_UNAVAILABLE_NOTED = False


def wrap_priority(cmd: list[str], nice_val: int | None, ionice_cls: int | None) -> list[str]:
    global _IONICE_UNAVAILABLE_NOTED
    prefix: list[str] = []
    if nice_val is not None and shutil.which("nice"):
        prefix.extend(["nice", "-n", str(nice_val)])
    if ionice_cls is not None and platform.system() == "Linux" and shutil.which("ionice"):
        prefix.extend(["ionice", "-c", str(ionice_cls)])
    elif ionice_cls is not None and not _IONICE_UNAVAILABLE_NOTED:
        _IONICE_UNAVAILABLE_NOTED = True
        print("Note: ionice is unavailable on this platform; continuing without I/O priority.", file=sys.stderr)
    return prefix + cmd


def configured_compiler(build_dir: Path) -> str:
    # The primary build may use a compiler selected in an existing CMake cache.
    cache = (build_dir / "CMakeCache.txt").read_text()
    compiler = re.search(r"^CMAKE_CXX_COMPILER:[^=]+=(.+)$", cache, re.MULTILINE)
    if compiler is None:
        raise RuntimeError("Could not find CMAKE_CXX_COMPILER in the primary build cache")
    return compiler[1]


def has_sanitizers(compiler: str, nice_val: int | None, ionice_cls: int | None) -> bool:
    with tempfile.TemporaryDirectory(prefix="umoria-sanitizer-probe-") as probe:
        executable = Path(probe) / "probe"
        result = subprocess.run(
            wrap_priority([compiler, "-fsanitize=address,undefined", "-x", "c++", "-", "-o", str(executable)], nice_val, ionice_cls),
            input="int main() { return 0; }\n",
            text=True,
            capture_output=True,
        )
        return result.returncode == 0 and subprocess.run([str(executable)], capture_output=True).returncode == 0


@contextmanager
def verification_directory(build_dir: Path):
    path = Path(tempfile.mkdtemp(prefix="verify-", dir=build_dir))
    try:
        yield path
    except BaseException:
        print(f"Verification artifacts retained in {path}", file=sys.stderr)
        raise
    else:
        shutil.rmtree(path)


def run_step(cmd: list[str], nice_val: int | None, ionice_cls: int | None, env: dict[str, str] | None = None) -> None:
    full_cmd = wrap_priority(cmd, nice_val, ionice_cls)
    print("+", " ".join(full_cmd), flush=True)
    progress = ThrottledProgress()
    started = time.monotonic()
    bench = Benchmark()
    proc = subprocess.Popen(full_cmd, cwd=ROOT, env=env)
    try:
        while proc.poll() is None:
            bench.sample(proc.pid)
            elapsed = int(time.monotonic() - started)
            progress.emit(f"still running: {cmd[0]} (elapsed {elapsed}s)")
            time.sleep(0.05)
    except KeyboardInterrupt:
        proc.terminate()
        raise
    progress.emit(bench.format(cmd[0]), force=True)
    if proc.returncode != 0:
        raise subprocess.CalledProcessError(proc.returncode, full_cmd)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mode", choices=("quick", "normal", "full"), default="normal")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build-test")
    parser.add_argument("--jobs", type=int, default=detect_physical_cores())
    parser.add_argument("--nice", type=int, default=10)
    parser.add_argument("--ionice", type=int, default=3)
    parser.add_argument("--coverage", action="store_true", help="Run a gcov coverage pass and print src/ line summary")
    parser.add_argument("--min-coverage", type=float, default=None, help="Fail if gcov src/ line coverage percentage is below this threshold")
    parser.add_argument("--sanitizers", action="store_true", help="Run an ASan+UBSan pass (-DUMORIA_SANITIZERS=ON)")
    args = parser.parse_args()

    if args.min_coverage is not None and not 0 <= args.min_coverage <= 100:
        parser.error("--min-coverage must be between 0 and 100")

    if args.jobs < 1:
        parser.error("--jobs must be >= 1")
    for warning in resource_limit_warnings(args.jobs):
        print(f"Warning: {warning}", file=sys.stderr)

    started = time.monotonic()
    build_dir = args.build_dir.resolve()
    executed: list[str] = []

    if args.mode in ("quick", "normal", "full"):
        run_step(
            ["cmake", "-S", ".", "-B", str(build_dir), "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Debug",
             "-DUMORIA_SANITIZERS=OFF", "-DUMORIA_COVERAGE=OFF"],
            args.nice,
            args.ionice,
        )
        run_step(["cmake", "--build", str(build_dir), "--parallel", str(args.jobs)], args.nice, args.ionice)

    if args.mode == "quick":
        run_step(
            [
                "ctest",
                "--test-dir",
                str(build_dir),
                "-L",
                "^(unit|builder|invariant|declarative|meta)$",
                "--output-on-failure",
                "--parallel",
                str(args.jobs),
            ],
            args.nice,
            args.ionice,
        )
        executed.append("quick: Debug unit+builder+invariant+declarative+meta")
    elif args.mode == "normal":
        run_step(
            ["ctest", "--test-dir", str(build_dir), "--output-on-failure", "--parallel", str(args.jobs)],
            args.nice,
            args.ionice,
        )
        executed.append("normal: Debug full CTest")
    else:
        run_step(
            ["ctest", "--test-dir", str(build_dir), "--output-on-failure", "--parallel", str(args.jobs)],
            args.nice,
            args.ionice,
        )
        executed.append("full: Debug CTest")

        with verification_directory(build_dir) as verify:
            rel_dir = verify / "release"
            ub_dir = verify / "undefined"
            san_dir = verify / "sanitizers"
            run_step(
                ["cmake", "-S", ".", "-B", str(rel_dir), "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Release"],
                args.nice,
                args.ionice,
            )
            run_step(["cmake", "--build", str(rel_dir), "--parallel", str(args.jobs)], args.nice, args.ionice)
            run_step(["ctest", "--test-dir", str(rel_dir), "--output-on-failure", "--parallel", str(args.jobs)], args.nice, args.ionice)
            executed.append("full: Release CTest")

            if platform.system() == "Linux":
                run_step(
                    [
                        "cmake",
                        "-S",
                        ".",
                        "-B",
                        str(ub_dir),
                        "-DBUILD_TESTING=ON",
                        "-DCMAKE_BUILD_TYPE=Debug",
                        "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error -g -O0",
                    ],
                    args.nice,
                    args.ionice,
                )
                run_step(["cmake", "--build", str(ub_dir), "--parallel", str(args.jobs)], args.nice, args.ionice)
                run_step(["ctest", "--test-dir", str(ub_dir), "--output-on-failure", "--parallel", str(args.jobs)], args.nice, args.ionice)
                executed.append("full: UB-trap CTest")

            if args.sanitizers or (platform.system() == "Linux" and has_sanitizers(configured_compiler(build_dir), args.nice, args.ionice)):
                san_env = os.environ.copy()
                san_env["ASAN_OPTIONS"] = "detect_leaks=1"
                san_env["UBSAN_OPTIONS"] = "halt_on_error=1:print_stacktrace=1"
                san_env["LSAN_OPTIONS"] = f"suppressions={ROOT / 'tests/lsan.supp'}"
                run_step(
                    ["cmake", "-S", ".", "-B", str(san_dir), "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Debug", "-DUMORIA_SANITIZERS=ON",
                     f"-DCMAKE_CXX_COMPILER={configured_compiler(build_dir)}"],
                    args.nice,
                    args.ionice,
                )
                run_step(["cmake", "--build", str(san_dir), "--parallel", str(args.jobs)], args.nice, args.ionice)
                run_step(["ctest", "--test-dir", str(san_dir), "--output-on-failure", "--parallel", str(args.jobs)], args.nice, args.ionice, env=san_env)
                executed.append("full: ASan+UBSan CTest")
            elif platform.system() == "Linux":
                print("Note: the sanitizer probe did not compile and run successfully. Skipping the automatic ASan+UBSan pass.", file=sys.stderr)

            if platform.system() == "Linux" and shutil.which("valgrind"):
                with tempfile.TemporaryDirectory(prefix="umoria-vg-") as vg_dir:
                    vg_path = Path(vg_dir)
                    res_dir = build_dir / "umoria"
                    os.symlink(res_dir / "data", vg_path / "data", target_is_directory=True)
                    os.symlink(res_dir / "LICENSE", vg_path / "LICENSE")
                    os.symlink(ROOT / "tests/fixtures", vg_path / "fixtures", target_is_directory=True)
                    shutil.copy2(res_dir / "scores.dat", vg_path / "scores.dat")
                    for exe, sc in [
                        (build_dir / "tests/umoria_gameplay_tests", "save-roundtrip"),
                        (build_dir / "tests/umoria_generation_tests", "seed-42-level-1"),
                        (build_dir / "tests/umoria_soak_tests", "warrior-1500"),
                    ]:
                        vg_cmd = wrap_priority(
                            ["valgrind", "--quiet", "--error-exitcode=1", "--leak-check=full", str(exe), sc],
                            args.nice,
                            args.ionice,
                        )
                        print("+", " ".join(vg_cmd), flush=True)
                        subprocess.run(vg_cmd, cwd=vg_path, check=True)
                    executed.append("full: Valgrind leak-check (3 suites)")

            run_step(
                [
                    sys.executable,
                    str(ROOT / "tests/generate_scenarios.py"),
                    "--build-dir",
                    str(build_dir),
                    "--seed",
                    "2026",
                    "--cases",
                    "50",
                    "--timeout",
                    "5",
                    "--jobs",
                    str(args.jobs),
                    "--nice",
                    str(args.nice),
                    "--ionice",
                    str(args.ionice),
                ],
                args.nice,
                args.ionice,
            )
            executed.append("full: 50 generated property scenarios")
    if args.sanitizers and args.mode != "full":
        with verification_directory(build_dir) as san_dir:
            san_env = os.environ.copy()
            san_env["ASAN_OPTIONS"] = "detect_leaks=1"
            san_env["UBSAN_OPTIONS"] = "halt_on_error=1:print_stacktrace=1"
            san_env["LSAN_OPTIONS"] = f"suppressions={ROOT / 'tests/lsan.supp'}"
            run_step(["cmake", "-S", ".", "-B", str(san_dir), "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Debug", "-DUMORIA_SANITIZERS=ON",
                     f"-DCMAKE_CXX_COMPILER={configured_compiler(build_dir)}"], args.nice, args.ionice)
            run_step(["cmake", "--build", str(san_dir), "--parallel", str(args.jobs)], args.nice, args.ionice)
            run_step(["ctest", "--test-dir", str(san_dir), "--output-on-failure", "--parallel", str(args.jobs)], args.nice, args.ionice, env=san_env)
            executed.append("sanitizers: ASan+UBSan CTest")
    if args.coverage or args.min_coverage is not None:
        with verification_directory(build_dir) as cov_dir:
            run_step(
                ["cmake", "-S", ".", "-B", str(cov_dir), "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Debug", "-DUMORIA_COVERAGE=ON"],
                args.nice,
                args.ionice,
            )
            run_step(["cmake", "--build", str(cov_dir), "--parallel", str(args.jobs)], args.nice, args.ionice)
            run_step(["ctest", "--test-dir", str(cov_dir), "--output-on-failure", "--parallel", str(args.jobs)], args.nice, args.ionice)
            by_file: dict[str, tuple[float, int, int, int]] = {}
            with tempfile.TemporaryDirectory(prefix="umoria-gcov-") as gcov_tmp:
                core_notes = (cov_dir / "CMakeFiles" / "umoria_core.dir").rglob("*.gcno")
                cli_notes = (cov_dir / "CMakeFiles" / "umoria.dir").rglob("*.gcno")
                notes = sorted([*core_notes, *cli_notes])

                def gcov_one(item):
                    index, note = item
                    subdir = Path(gcov_tmp) / str(index)
                    subdir.mkdir()
                    return subprocess.check_output(wrap_priority(["gcov", str(note)], args.nice, args.ionice), cwd=subdir, text=True)

                with ThreadPoolExecutor(max_workers=args.jobs) as pool:
                    outputs = [future.result() for future in (pool.submit(gcov_one, item) for item in enumerate(notes))]
                out = "\n".join(outputs)
                cur_file = None
                for line in out.splitlines():
                    if line.startswith("File '"):
                        cur_file = Path(line.split("'")[1])
                        if not cur_file.is_absolute():
                            cur_file = ROOT / cur_file
                    elif line.startswith("Lines executed:") and cur_file is not None:
                        match = re.fullmatch(r"Lines executed:([0-9.]+)% of (\d+)", line)
                        if match and (ROOT / "src") in cur_file.parents:
                            pct = float(match[1])
                            total = int(match[2])
                            executed_lines = round(pct * total / 100.0)
                            fname = str(cur_file.relative_to(ROOT))
                            by_file[fname] = (pct, total - executed_lines, executed_lines, total)
                        cur_file = None
                if not by_file:
                    raise RuntimeError("gcov produced no src/ coverage records")
            tot_exec = sum(v[2] for v in by_file.values())
            tot_lines = sum(v[3] for v in by_file.values())
            tot_pct = (100.0 * tot_exec / tot_lines) if tot_lines else 0.0
            for fname, (pct, uncov, ex, total) in sorted(by_file.items(), key=lambda kv: kv[1][1], reverse=True)[:10]:
                print(f"gcov: {pct:6.2f}%  {ex:4d}/{total:<4d} (uncov {uncov:3d})  {fname}")
            print(f"gcov TOTAL: {tot_exec}/{tot_lines} ({tot_pct:.2f}%)")
            if args.min_coverage is not None and tot_pct < args.min_coverage:
                raise CoverageBelowMinimum(f"Coverage {tot_pct:.2f}% is below --min-coverage {args.min_coverage:.2f}%")
            executed.append(f"coverage: gcov {tot_pct:.2f}%")

    elapsed = round(time.monotonic() - started, 2)
    budgets = {"quick": 60, "normal": 300}
    if args.mode == "quick" and elapsed > 10:
        print(f"Note: quick took {elapsed}s including setup/cleanup (preferred <=10s, budget 60s).", file=sys.stderr)
    if args.mode in budgets and elapsed > budgets[args.mode]:
        print(
            f"Budget exceeded: mode={args.mode} duration={elapsed}s budget={budgets[args.mode]}s including "
            "setup/cleanup; coverage at the budget limit is incomplete — prefer targeted checks.",
            file=sys.stderr,
        )
    print(f"Runner complete: mode={args.mode} jobs={args.jobs} duration={elapsed}s checks={executed}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except CoverageBelowMinimum as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
