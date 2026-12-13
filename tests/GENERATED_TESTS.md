# Generated regression testing

Generate small, seeded scenarios and check them without a terminal:

```sh
cmake --build build-test --parallel
python3 tests/generate_scenarios.py --seed 42 --cases 100
ctest --test-dir build-test -L generated --output-on-failure
```

The tool uses only Python's standard library and the production C++ game driver.
Each scenario runs in fresh processes and isolated directories, with a fixed
clock. A passing case is repeated to compare the entire final state, including
styled screen cells, messages, inventory, objects, monsters, and RNG state.

## Cases and properties

Cases rotate through five families:

- Movement: small rooms with walls, a wall bump and legal move, then random
  directions in original or roguelike key layouts.
- Pickup: ration stacks on the floor, with a guaranteed pickup followed by
  movement; compare inventory quantities and removed/remaining floor objects.
- Consumables: injured players drink known healing potions through the real
  `qa` prompt; check healing and stack consumption.
- Running: corridors with doors, objects, and optionally a sleeping stationary
  monster; check the stopping position and door option behavior.
- Free actions: wall bumps, options/Escape, and other free inputs must reuse one
  prepared turn and apply poison's status tick only once.

Independent, deliberately small Python models derive expected outcomes. They do
not call game movement, inventory, or running functions. Every generated document
also enables `check_invariants` and `check_replay`. Runtime invariants check:

- Bounds and the unique player tile.
- Monster/object allocation bounds and bidirectional tile references.
- Walkable player terrain and valid monster terrain, allowing phasing monsters.
- Inventory slots, nonempty stacks, carried weight including equipment, and
  equipment counts.
- Health/death consistency and once-only prepared-turn progression.

These checks run after setup and every driver step, including automatic turns
inside `until_stopped` or `advance`. Invariant errors have stable identifiers
such as `inventory_weight` for failure matching and minimization.

Generated fixtures set `options.random_monsters` to false. Small maps may have
no distant spawn location, and uncontrolled spawns would invalidate movement
oracles. This is a session policy in the test driver; normal interactive sessions
keep spawning enabled by default. Explicit fixture monsters still act normally.

## Reproducing a case

A case's seed is derived independently from the master seed and index, so earlier
cases do not have to execute:

```sh
python3 tests/generate_scenarios.py --seed 42 --start-index 57 --cases 1
```

Generator version and case seed are recorded with failures. The master seed and
index reproduce cases with the same generator/Python version. Preserve emitted
JSON files for replay after generator or interpreter changes.

CLI controls include `--max-actions` (default 12, range 2–64), per-process
`--timeout` (default 2 seconds), `--shrink-budget` (default 80 candidate attempts;
0 disables shrinking), `--build-dir`, and `--output-dir`. The first failure stops
the run with exit code 1. The action cap keeps these models away from starvation
and long-term store maintenance, which need separate oracles. Progress and summaries are JSON Lines. Invalid generated
fixtures are reported as generator errors, not accepted as game regressions.

## Failure reduction and artifacts

A failure produces `BUILD/generated-failures/seed-SEED-case-INDEX-ID/` containing:

- `original.json` and `original-run/`: the original scenario and first failure's
  files, screen/state/trace, stdout, and compiled input script.
- `minimized.json` and `minimized-run/`: the reduced scenario and verification
  artifacts when the same failure reproduces.
- `report.json`: seed/index/family, failure signature, reduction budget and
  attempts, action counts, and a replay command.

The minimizer removes complete command/advance pairs and chunks of objects,
monsters, inventory, and terrain. It recomputes expected outcomes after each
change: a removed movement command must not leave a stale position assertion.
Candidates that remove required floor tiles or potion supplies are rejected.
Other invalid fixtures are rejected by the real builders and cannot replace the
original failure. Only the same invariant code, assertion field, replay-difference
path, or process/runtime failure category is accepted.

Each reduction is bounded and cached. The final result is re-executed before it
is published as a confirmed reduction. If it no longer reproduces, the tool keeps
the original as `minimized.json`, saves the attempted reduction separately, and
marks the report unconfirmed. Reduction is best-effort within its budget, not a
claim of a globally smallest case.

Replay a saved failure directly:

```sh
python3 tests/run_scenario.py --scenario BUILD/generated-failures/ID/minimized.json
```

Ordinary JSON scenarios can enable the same checks with `"check_invariants": true`
and `"check_replay": true`. Replay differences report the first changed state
path plus expected/actual values, and retain both runs. For failures involving
modified base maps, use the copied map and compiled script in the run artifacts.

## CI and extended runs

CTest runs a fixed 15-case seed-42 corpus (three cases per family), plus checker
and minimizer tests. CI uploads generated failure bundles along with scenario
artifacts. Keep this corpus small for PR feedback; run larger batches separately:

```sh
python3 tests/generate_scenarios.py --seed 2026 --cases 1000 --timeout 5
```

Current generation intentionally excludes combat, shops, equipment changes, and
level generation. Add a bounded model and validity rules before expanding a
family. Add any discovered minimal regression to the regular declarative corpus.

The generated validation suite also translates selected movement and pickup
scenarios between numeric and roguelike keys. It compares their turn count,
player state, inventory, world entities, and RNG state.
