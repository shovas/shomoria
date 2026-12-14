# Testing Umoria

CTest runs portable C++14 checks and headless game scenarios. Most tests need no
terminal, tmux, Python, or terminfo database. Unix additionally runs a small PTY
suite against the real curses adapter (`xterm` and `vt100`) using Python 3.

```sh
cmake -S . -B build-test -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-test --parallel
ctest --test-dir build-test --output-on-failure --parallel
ctest --test-dir build-test -L unit --output-on-failure
ctest --test-dir build-test -L headless --output-on-failure --parallel
ctest --test-dir build-test -L terminal --output-on-failure --parallel
```

Tests are opt-in with `-DBUILD_TESTING=ON`. The Unix PTY suite requires
Python 3.9 or newer. Configure with `-DUMORIA_PTY_TESTS=OFF` for a Unix test
build without Python. Python-based scenarios register when Python is found.
The CTest commands above use CMake 3.20 or newer. With an older CMake, run
CTest from the build directory. Windows MSYS2/MinGW builds run unit tests and
headless gameplay, rendering, and scenario tests.

Checks remain active in Release builds. The C++ tests use the project and
its build dependencies.

For tiered runs with physical-core parallelism and background priority:

```sh
python3 tests/run_tests.py --mode quick   # unit, builder, invariant, declarative, meta (<60s)
python3 tests/run_tests.py --mode normal  # full Debug build + all CTest targets
python3 tests/run_tests.py --mode full    # Debug + Release + UB-trap + ASan+UBSan (if libasan present) + Valgrind + 50 generated cases (+ --coverage / --min-coverage)
```

The tiered runner keeps auxiliary build directories under the selected build
directory and preserves them on failure. `--min-coverage PERCENT` runs the
coverage pass and applies the requested threshold.

## Programmatic scenarios

After building, run an existing script without opening a terminal session:

```sh
python3 tests/run_scenario.py --script tests/scenarios/run-corridor.txt
```

Or send commands on stdin from Python:

```python
import json
import subprocess

result = subprocess.run(
    ["python3", "tests/run_scenario.py"],
    input="run 6\nuntil-stopped 20\nexpect position 8 28\nsnapshot\n",
    text=True, capture_output=True, check=True,
)
events = [json.loads(line) for line in result.stdout.splitlines()]
state = events[-1]["state"]
assert state["player"]["x"] == 28
assert not state["running"]
```

The wrapper copies resources into a temporary working directory. `--map PATH`
selects an ASCII fixture; `--build-dir PATH` selects a build. `--timeout SECONDS`
bounds the process. On failure, the wrapper retains the script, files, state,
screen, trace, and stdout under `BUILD/scenario-failures/` and reports that path
on stderr. stdout contains JSON Lines, one result per operation, with a structured
error and a nonzero exit code on failure.

Scripts support these operations:

| Operation | Behavior |
| --- | --- |
| `keys HEX` | Queue raw command/prompt bytes; `36` is `6`, `1b` is Escape. |
| `run DIR` | Queue Shift+keypad bytes for a direction (1–9 except 5). |
| `step` | Advance one command attempt or automatic turn. |
| `advance N` | Advance until input, level change, or exit; fail after N steps. |
| `until-stopped N` | Also stop when running, resting, and repetition end. |
| `interrupt N` | Schedule an interruption N game turns from the current turn. |
| `expect position Y X` | Check dungeon coordinates. |
| `expect turn N` | Check the engine turn counter. |
| `expect running 0` | Check stopped/running state (0/1). |
| `expect cell Y X GLYPH COLOR` | Check a screen cell and `cyan`/`default` foreground. |
| `snapshot` | Emit player, inventory, messages, tiles, cursor, RNG state, and styled screen cells. |

Blank lines and lines starting with `#` are ignored. Unsupported operations,
malformed arguments, failed expectations, and exhausted budgets fail explicitly.
The low-level `umoria_scenario_runner MAP [SCRIPT]` executable also accepts stdin;
call it directly only in an isolated directory containing game resources.

## Declarative fixtures

To set player state, inventory, terrain, objects, and monsters without C++ setup,
use a JSON scenario:

```sh
python3 tests/run_scenario.py --scenario tests/scenarios/healing-potion.json
```

See [SCENARIOS.md](SCENARIOS.md) for the complete format, kind names, structured
assertions, and replay instructions. Validation rejects malformed documents and
unsafe entity placements. Failures include expected/actual values and preserve
both the original JSON and the compiled command script. These tests use only
Python's standard library and are registered when an interpreter is available.

## Generated regression testing

Generate small worlds and command sequences, check invariants after each step,
and compare fresh-process replays:

```sh
python3 tests/generate_scenarios.py --seed 42 --cases 100 --jobs 4 --nice 10 --ionice 3
```

`--jobs` defaults to the physical core count (no maximum cap) and runs
cases in parallel; results are deterministic regardless of job count.
Scenario subprocesses run at `--nice` (default 10) and `--ionice` (default
3, idle) priority where the platform supports it.

Failures are reduced within a budget and saved as replayable JSON scenarios.
See [GENERATED_TESTS.md](GENERATED_TESTS.md) for models, seed/index reproduction,
minimization guarantees, and artifact locations. CTest includes a fixed 15-case
corpus and checker/minimizer tests.

## Driver and terminal architecture

`src/terminal.h` defines the terminal interface. Interactive play uses the curses
backend; tests install `MemoryTerminal`, an 80-by-24 screen storing glyphs,
foreground/background, and bold attributes. Both use the same production UI,
keyboard decoder, command normalization, and gameplay functions.

`GameDriver` wraps `initializeDungeonSession` and `advanceDungeonSession`. It
feeds the real command dispatcher and turn loop, including status updates and
monster movement. Results distinguish `needs_input`, `action_completed`,
`turn_completed`, `level_changed`, and `exited`.

The engine prepares status updates once when entering a turn, before requesting
a command, so `needs_input` may advance the turn counter once. Repeated waits and
free actions reuse that prepared turn. A wall bump or menu visit is an action,
not a completed turn. Scripts should assert positions and completed outcomes
rather than assuming every byte consumes a turn.

Queue all replies for a blocking prompt together with its command. The driver can
pause at command boundaries; it cannot resume halfway through a synchronous
prompt. An unscripted prompt throws with the screen and cursor, rather than
triggering EOF or panic saving. `MemoryTerminal` also supports explicit timeout
and EOF events. Prompt bytes and turn-scheduled interruptions are separate queues:
preloaded answers are not accidentally consumed by input flushing or run polling.
Use `interrupt` to model an asynchronous keypress, without sleeps.

## Test layout and isolation

- `unit/`: RNG, utilities, input decoding/mapping, geometry, visibility, scores,
  and static data-table invariants (`unit.data-tables`). Unit tests require a
  success marker and a zero exit status.
- `gameplay/`: modular domain suites (`gameplay_world.cpp`, `gameplay_movement.cpp`,
  `gameplay_items.cpp`, `gameplay_magic.cpp`, `gameplay_combat.cpp`, `gameplay_stores.cpp`,
  plus `gameplay_common.*` and `gameplay_main.cpp`) covering command-driven play,
  spells, combat, monster recall/AI, stores, and save compatibility.
- `soak/`: deterministic seeded random-play soak tests (`soak.warrior-1500`, `soak.mage-1500`,
  `soak.priest-1500`, `soak.rogue-1500`) require 1,500 dispatched commands and check invariants throughout.
  `soak.stair-circuit` checks world and inventory state across three descents and three ascents.
- `meta.test-registration`: `check_test_registration.py` checks registration parity
  for literal scenario names in the CMake registrations and C++ dispatchers.
- `generation/`: seeded production dungeon generation, boundaries, staircase
  reachability, entity invariants across a fixed seed corpus, and portable FNV-1a
  world-generation golden hashes (`generation.golden-hashes` vs `fixtures/generation_hashes.txt`).
- `headless/`: portable screen, prompt, bounded-step, and diagnostic tests; runner.
- `terminal/`: real curses input and rendering, CLI smoke tests, and a save/resume lifecycle that checks persisted state.
- `scenarios/`: reusable command scripts, including a deliberate diagnostic failure.
- `fixtures/`: ASCII maps and a synthetic versioned save; see [their README](fixtures/README.md).
- `support/`: driver, validated world builders, memory terminal, fixed clock, fixtures, and process isolation.

Use a fresh process per scenario: globals and hidden static state remain in the
legacy engine. Set a seed and build a small world. Gameplay executables link a
fixed Unix clock instead of the production clock. `setRandomSeed` normalizes its
argument and cannot restore an exact captured RNG state.

Register scenarios in `tests/CMakeLists.txt`. The CMake headless launcher clones
resources and fixtures into fresh directories under `BUILD/tests/work/`; success
cleans up, failure retains artifacts there. `failure-state.json`,
`failure-screen.txt`, and `failure-trace.txt` capture assertions and replay inputs.
CTest records output in `Testing/Temporary/LastTest.log`; CI uploads failure
artifacts. Failed CLI lifecycle checks retain the saves written so far under
`BUILD/tests/work/cli.lifecycle-*/`. Keep screen assertions separate from game-state assertions.

Save tests compare persisted fields after clearing in-memory state. A separate
test loads the committed 5.7.15 fixture, protecting against coordinated writer and
reader changes. Do not regenerate compatibility fixtures just to pass a test.

## Sanitizers and coverage

On GCC/Clang Unix builds with sanitizer runtimes installed:

```sh
cmake -S . -B build-sanitize -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug -DUMORIA_SANITIZERS=ON
cmake --build build-sanitize --parallel
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  LSAN_OPTIONS="suppressions=$PWD/tests/lsan.supp" \
  ctest --test-dir build-sanitize --output-on-failure --parallel
```

With GCC, install the pinned report tool in a virtual environment using Python
3.10 or newer (gcovr 8.8 requires it). Substitute `python3.11` below with your
available Python 3.10+ interpreter if needed. Then configure a separate build
with `-DUMORIA_COVERAGE=ON`, build, and run CTest:

```sh
python3.11 -m venv build-coverage/gcovr-venv
. build-coverage/gcovr-venv/bin/activate
python -m pip install --upgrade pip
python -m pip install gcovr==8.8
cmake -S . -B build-coverage -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug -DUMORIA_COVERAGE=ON
cmake --build build-coverage --parallel
ctest --test-dir build-coverage --output-on-failure --parallel
mkdir -p build-coverage/coverage
gcovr --root . --filter '^src/' --include '^src/' --object-directory build-coverage \
  --html-details build-coverage/coverage/index.html \
  --xml build-coverage/coverage/coverage.xml \
  --txt build-coverage/coverage/summary.txt \
  --txt-metric line --txt-metric branch --print-summary build-coverage
```

The report covers source files under `src/` and includes annotated HTML,
Cobertura XML, and text line/branch summaries. CI publishes the reports as an
artifact without a percentage gate. It runs Linux Debug/Release/sanitizer
builds, macOS tests, and Windows portable tests. Linux and macOS CI cache
compiler outputs with `ccache`; CTest runs in parallel on all platforms. Real
Shift-key delivery still depends on the user's terminal and Num Lock; the PTY
suite checks supported byte sequences, not physical keyboard hardware.
