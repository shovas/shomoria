#!/usr/bin/env python3
"""Tiered Umoria test runner (--mode quick|normal|full) with physical-core parallelism."""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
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
    parser.add_argument("--coverage", action="store_true", help="Also run a gcov coverage pass in full mode")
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

            if platform.system() == "Linux" and shutil.which("valgrind"):
                import tempfile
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
        finally:
            shutil.rmtree(rel_dir, ignore_errors=True)
            shutil.rmtree(ub_dir, ignore_errors=True)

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
                executed.append("full: Coverage CTest")
            finally:
                shutil.rmtree(cov_dir, ignore_errors=True)

    elapsed = round(time.monotonic() - started, 2)
    print(f"Runner complete: mode={args.mode} jobs={args.jobs} duration={elapsed}s checks={executed}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
