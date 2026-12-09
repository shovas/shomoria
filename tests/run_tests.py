#!/usr/bin/env python3
"""Tiered Umoria test runner (--mode quick|normal|full) with physical-core parallelism."""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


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


def wrap_priority(cmd: list[str], nice_val: int | None, ionice_cls: int | None) -> list[str]:
    prefix: list[str] = []
    if nice_val is not None and shutil.which("nice"):
        prefix.extend(["nice", "-n", str(nice_val)])
    if ionice_cls is not None and platform.system() == "Linux" and shutil.which("ionice"):
        prefix.extend(["ionice", "-c", str(ionice_cls)])
    elif ionice_cls is not None and platform.system() != "Linux":
        print("Note: ionice is unavailable on this platform; continuing without I/O priority.", file=sys.stderr)
    return prefix + cmd


def has_asan() -> bool:
    cxx = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        return False
    res = subprocess.run(
        [cxx, "-fsanitize=address", "-x", "c++", "-", "-o", "/dev/null"],
        input="int main() { return 0; }\n",
        text=True,
        capture_output=True,
    )
    return res.returncode == 0


def run_step(cmd: list[str], nice_val: int | None, ionice_cls: int | None, env: dict[str, str] | None = None) -> None:
    full_cmd = wrap_priority(cmd, nice_val, ionice_cls)
    print("+", " ".join(full_cmd), flush=True)
    subprocess.run(full_cmd, cwd=ROOT, env=env, check=True)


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

    if args.jobs < 1:
        parser.error("--jobs must be >= 1")

    started = time.monotonic()
    build_dir = args.build_dir.resolve()
    executed: list[str] = []

    if args.mode in ("quick", "normal", "full"):
        run_step(
            ["cmake", "-S", ".", "-B", str(build_dir), "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Debug"],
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

        rel_dir = ROOT / "build-release-verify"
        ub_dir = ROOT / "build-ub-verify"
        san_dir = ROOT / "build-san-verify"
        try:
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

            if platform.system() == "Linux" and (args.sanitizers or has_asan()):
                san_env = os.environ.copy()
                san_env["ASAN_OPTIONS"] = "detect_leaks=1"
                san_env["UBSAN_OPTIONS"] = "halt_on_error=1:print_stacktrace=1"
                san_env["LSAN_OPTIONS"] = f"suppressions={ROOT / 'tests/lsan.supp'}"
                run_step(
                    ["cmake", "-S", ".", "-B", str(san_dir), "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Debug", "-DUMORIA_SANITIZERS=ON"],
                    args.nice,
                    args.ionice,
                )
                run_step(["cmake", "--build", str(san_dir), "--parallel", str(args.jobs)], args.nice, args.ionice)
                run_step(["ctest", "--test-dir", str(san_dir), "--output-on-failure", "--parallel", str(args.jobs)], args.nice, args.ionice, env=san_env)
                executed.append("full: ASan+UBSan CTest")
            elif platform.system() == "Linux":
                print("Note: libasan is unavailable on this host; skipping -DUMORIA_SANITIZERS=ON (UB-trap + Valgrind still run).", file=sys.stderr)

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
                ],
                args.nice,
                args.ionice,
            )
            executed.append("full: 50 generated property scenarios")
        finally:
            shutil.rmtree(rel_dir, ignore_errors=True)
            shutil.rmtree(ub_dir, ignore_errors=True)
            shutil.rmtree(san_dir, ignore_errors=True)

        if args.sanitizers and args.mode != "full":
            pass
    if args.sanitizers and args.mode != "full":
        san_dir = ROOT / "build-san-verify"
        try:
            san_env = os.environ.copy()
            san_env["ASAN_OPTIONS"] = "detect_leaks=1"
            san_env["UBSAN_OPTIONS"] = "halt_on_error=1:print_stacktrace=1"
            san_env["LSAN_OPTIONS"] = f"suppressions={ROOT / 'tests/lsan.supp'}"
            run_step(["cmake", "-S", ".", "-B", str(san_dir), "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Debug", "-DUMORIA_SANITIZERS=ON"], args.nice, args.ionice)
            run_step(["cmake", "--build", str(san_dir), "--parallel", str(args.jobs)], args.nice, args.ionice)
            run_step(["ctest", "--test-dir", str(san_dir), "--output-on-failure", "--parallel", str(args.jobs)], args.nice, args.ionice, env=san_env)
            executed.append("sanitizers: ASan+UBSan CTest")
        finally:
            shutil.rmtree(san_dir, ignore_errors=True)

    if args.coverage:
        cov_dir = ROOT / "build-cov-verify"
        try:
            run_step(
                ["cmake", "-S", ".", "-B", str(cov_dir), "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Debug", "-DUMORIA_COVERAGE=ON"],
                args.nice,
                args.ionice,
            )
            run_step(["cmake", "--build", str(cov_dir), "--parallel", str(args.jobs)], args.nice, args.ionice)
            run_step(["ctest", "--test-dir", str(cov_dir), "--output-on-failure", "--parallel", str(args.jobs)], args.nice, args.ionice)
            by_file: dict[str, tuple[float, int, int, int]] = {}
            with tempfile.TemporaryDirectory(prefix="umoria-gcov-") as gcov_tmp:
                for gcda in sorted((cov_dir / "CMakeFiles" / "umoria_core.dir").rglob("*.gcda")):
                    out = subprocess.check_output(["gcov", "-b", "-c", str(gcda)], cwd=gcov_tmp, text=True, stderr=subprocess.DEVNULL)
                    cur_file: str | None = None
                    for line in out.splitlines():
                        if line.startswith("File '"):
                            cur_file = line.split("'")[1]
                        elif line.startswith("Lines executed:") and cur_file and ("/src/" in cur_file or cur_file.startswith("src/")):
                            m = re.search(r"Lines executed:([0-9.]+)% of (\d+)", line)
                            if m:
                                pct = float(m.group(1))
                                total = int(m.group(2))
                                executed_lines = round(pct * total / 100.0)
                                fname = "src/" + cur_file.split("/src/")[-1] if "/src/" in cur_file else cur_file
                                by_file[fname] = (pct, total - executed_lines, executed_lines, total)
                            cur_file = None
            tot_exec = sum(v[2] for v in by_file.values())
            tot_lines = sum(v[3] for v in by_file.values())
            tot_pct = (100.0 * tot_exec / tot_lines) if tot_lines else 0.0
            for fname, (pct, uncov, ex, total) in sorted(by_file.items(), key=lambda kv: kv[1][1], reverse=True)[:10]:
                print(f"gcov: {pct:6.2f}%  {ex:4d}/{total:<4d} (uncov {uncov:3d})  {fname}")
            print(f"gcov TOTAL: {tot_exec}/{tot_lines} ({tot_pct:.2f}%)")
            if args.min_coverage is not None and tot_pct < args.min_coverage:
                print(f"Coverage {tot_pct:.2f}% is below --min-coverage {args.min_coverage:.2f}%", file=sys.stderr)
                return 1
            executed.append(f"coverage: gcov {tot_pct:.2f}%")
        finally:
            shutil.rmtree(cov_dir, ignore_errors=True)

    elapsed = round(time.monotonic() - started, 2)
    print(f"Runner complete: mode={args.mode} jobs={args.jobs} duration={elapsed}s checks={executed}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
