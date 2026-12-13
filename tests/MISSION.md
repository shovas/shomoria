# Current mission

Prepare the Umoria test harness for local review as a potential contribution to
the original upstream project. The base is upstream master at
`3bf8abc4f76812810e59d738492c7b61fb8f1bb6`. Contributions should preserve
gameplay, as described in [CONTRIBUTING.md](../CONTRIBUTING.md). The user will
review the result before any upstream submission.

## Investigation

The starting harness passed 789 Linux GCC Debug and Release registrations and
50 additional generated cases at seed 2026. Debug source line coverage was
approximately 94%. The local GCC AddressSanitizer runtime failed to link.
MacOS and Windows were not exercised locally.

- A leading space in `GameDriver::stepTurn` can return a free action before the
  requested command runs. The same padding can leak into the next command.
- Soak runs count queued commands and accept an early stop after 300 of the
  advertised 1,500. They do not require a completed level transition, and the
  spellcasting classes share a command pool without deliberate spellcasting.
- Ordinary Unix configuration enables tests and requires Python. Packaging
  invokes the default game build. The Unix fixture launcher uses a CMake
  command introduced after the declared minimum.
- Unit success regexes can override a failing exit status. Registration
  checking relies on source regexes and does not verify all parameterized
  implementations in both directions.
- The tiered runner can reuse and remove pre-existing verification directories.
  Its minimum coverage option is ignored without the coverage flag, and its
  local report omits the CLI translation unit and files without runtime data.
- The production diff includes input and display features, independent bug
  fixes, and test seams. Branch-only assertions do not establish upstream
  parity. The test-generated save fixture cannot independently establish
  compatibility with a save from an upstream executable.
- Numerical range handling, poison damage, and some placement checks need
  outcome assertions. Generated properties cover small maps, pickup,
  consumables, running, and free actions. They leave persistence and richer
  cross-system sequences to hand-authored tests.

## Implementation and verification

1. Make tests opt-in and retain game-only configuration without Python. Use
   fixture setup compatible with the declared CMake minimum. Apply a common
   exit-code and success-marker check to unit and headless cases. Verify the
   default build, CTest discovery, and a synthetic failing process with a
   success marker.
2. Replace turn-helper padding with targeted pagination input. Add a
   regression for the requested action, including pagination and keymaps.
   Re-run affected combat and magic cases and fix fixtures where a real turn
   changes the scenario.
3. Count completed soak work, report progress and termination, require the
   intended budget, and cover stateful actions across character classes.
   Add deterministic invariants where the expected state is known.
4. Give the runner owned build directories and retain diagnostics on failure.
   Verify coverage argument handling and a clean source-wide denominator,
   including the executable. Check requested versus automatic sanitizer
   behavior and exercise available diagnostic tools.
5. Exercise the upstream executable under a PTY, with fixed input and seed.
   Compare meaningful state against the branch across movement, free actions,
   interruption, and persistence. Capture an upstream save with provenance.
   Examine production differences individually and prepare a contribution
   boundary for behavior-preserving hooks and tests.
6. Strengthen assertions where existing coverage hides regressions. Prioritize
   poison damage, save state, monster placement, and numeric parsing boundaries.
   Use isolated deliberate regressions to verify representative assertions.
   Consider generated save/reload equivalence and command-map equivalence
   where the expected state is independent of implementation.
7. Run fresh Debug and Release suites, generated replay, and supported
   sanitizer or Valgrind passes. Verify packaging defaults and CI behavior.
   Record platform checks requiring CI. Review the final diff against upstream
   conventions and update the test guide with verified usage.

## Proposed upstream contribution

Start from the pinned upstream master in a separate checkout once the review
is accepted. Submit opt-in CMake and executable-level tests first, since they
can run without changes to the game. Follow with the terminal backend, clock,
and step hooks, and validate those changes with the executable comparison and
the existing deterministic generation fixtures. Add domain tests, generated
scenarios, and soak tests after those hooks are established.

The current branch also contains production behavior edits. Keep player colour
and Shift-keypad decoding with their feature-specific cases. Review character
history line wrapping, spell-bank bounds, store increment width, numeric
parser bounds, and the wizard item flag read as independent correctness changes. The poison cleanup removes
switch cases outside the reachable constitution range. Its regression checks
the reachable cases across two turn residues. Existing tests that deliberately
exercise these features or fixes belong with their corresponding changes.

The first executable comparison starts the same fixed-seed Human Warrior,
takes a free action, moves east, rests, and saves. Both binaries yielded turn
2 at (20, 63). A second process resumed that save, ran west using the original
direction prompt, and received a queued interruption. Both binaries then
yielded turn 4 at (20, 62). Name, health, gold, and pack count also agreed.
The frozen fixture covers the first save. These sessions establish parity for
the exercised commands. Other inputs and platform paths still need validation
as the contribution is prepared.

## Local verification commands

```sh
python3 tests/run_tests.py --mode full --build-dir build-mission-full --min-coverage 90
cmake -S . -B build-mission-portable -DBUILD_TESTING=ON -DUMORIA_PTY_TESTS=OFF -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE
cmake --build build-mission-portable --parallel
ctest --test-dir build-mission-portable --output-on-failure --parallel
ctest --test-dir build-mission-full -R '^cli.lifecycle$' --repeat until-fail:12 --output-on-failure
```

Run the lifecycle script against the separately built upstream executable as
shown in the [fixture guide](fixtures/README.md). For the stricter sanitizer
run, use the sanitizer configuration in the [test guide](README.md).

## Evidence and open work

- A fresh game-only build completed without Python discovery and registered
  zero CTest cases. A portable test build with no Python or PTY passed all
  763 registered cases. CI now also probes the game-only configuration.
- The full Linux GCC runner passed all 793 registrations in Debug, Release,
  undefined-behavior trap, and coverage configurations. The same run passed
  the save, generation, and warrior soak Valgrind checks and the 50 generated
  cases at seed 2026. After the wizard fix, all 793 passed again in Debug,
  Release, coverage, and ASan+UBSan builds. Final GCC source line coverage
  was 14,982 of 15,834 (94.62%).
- The PTY lifecycle passed 12 consecutive runs. The first and resumed saves
  matched upstream in the fields listed above. The frozen fixture's expected
  fields are checked by `gameplay.load-upstream-fixture`.
- Deliberate regressions in a scratch checkout caught leading command padding,
  suppressed poison damage, lost saved gold, and incorrect inventory weight.
  The launcher also rejected a process that printed `PASS rng` and exited 1.
- Exact outcome assertions cover poison damage, seeded monster placement, and
  the CLI seed range. Generated validation compares player, turn, inventory,
  world, and RNG state across keymaps for movement and pickup.
- Soak runs require 1,500 dispatched commands, count completed turns and level
  changes, and verify successful spells or prayers for the relevant classes.
  Reply and level-transition counts are diagnostic.
- The runner exercised `--min-coverage` on its own with a 90% floor and a 100%
  floor. The first passed. The second returned 1 and retained its verification
  directory.
- The automatic sanitizer check skipped because the runtime is absent from the
  host's system library directories. A separate pass uses matching signed
  Rocky Linux runtime packages unpacked into an isolated temporary directory.
  It identified an existing stack overwrite in wizard item creation, where a
  hexadecimal scan wrote a native long into 32-bit storage. The fix scans
  into the correctly typed field, and the allocation test now asserts a
  full-width flag value. All 793 tests passed with ASan, UBSan, and leak
  detection active. The test binary was linked with the locally extracted
  runtime and non-PIE flags for this host.
- Future expansion candidates include save/reload properties over generated
  inventories, a scenario manifest shared by dispatch and CTest, and fuller
  monster and store behavior assertions. Review signed arithmetic at the
  haggle offer boundary as part of the independent store fix.
- Upstream submission and macOS and Windows CI runs are review follow-ups.
  Repository changes are local.

## Current mission after the batch review

The previous batch is committed and pushed through `0140e5f`. The follow-up
review passed all 793 Debug registrations and reproduced two gaps. A lifecycle
script with no eastward movement still passed, and the PTY runner stalled when
one read delivered two input markers. Audit the checks for gameplay outcomes
while keeping the normal upstream build and game behavior intact.

1. Drain every fresh marker in each PTY read. Register a regression with a child
   that emits two markers together before waiting for the replies.
2. Check both newly written lifecycle saves against the upstream baseline,
   including turn and player position after the run interruption. Reuse the
   save loader and demonstrate that skipping the eastward move fails.
3. Replace the book-corpus scripts that queue unusable replies with explicit
   representative casts and prayers. Verify that each intended book is
   reached and that focused refusal cases assert their reason.
4. Add a deterministic multi-level stairs scenario. Check invariants at each
   transition and on the new level. Keep the four random-play seeds.
5. Ensure the sanitizer configure uses the compiler that the probe selected.
   Review diagnostic and test-runner documentation against the final behavior.
6. Run the relevant targeted checks and complete Debug and Release suites,
   exercise additional generated cases, and record any platform limits.
   Commit the work by topic and leave it available for local review.

### Follow-up evidence

- The coalesced-marker probe is now a registered terminal test. It emits both
  markers in one write and checks the replies in order.
- The lifecycle test loads both new saves with Umoria's loader and checks the
  character, HP, gold, pack size, dungeon, turn, and position. Both the branch
  and pinned upstream executable passed. Replacing eastward movement with
  another rest fails the created-save check. Reversing the resumed run fails
  the resumed-save check.
- Both book scenarios cast one representative spell from each of four books.
  They assert the expected worked bit and mana expenditure. Existing dedicated
  refusal tests still check blindness, confusion, and exhaustion.
- The stair circuit performs three descents and three ascents through
  generated levels. It checks world references before and after generation,
  verifies the carried stack and weight, and requires all six turns.
- A runner probe with a non-default cached compiler verified that the same
  compiler path reaches the sanitizer capability probe and CMake configure.
- All 50 extended generated cases passed with replay at seed 2026.
- Further useful work includes comparing full inventories across generated
  save/reload sequences, including the failed live saves in PTY diagnostics,
  and carrying recorded compiler identity through the Release, UB-trap, and
  coverage configurations. Cross-platform CI and an upstream contribution
  remain review follow-ups.
- Final Linux verification passed all 795 tests in Debug, Release, and
  ASan+UBSan, plus all 764 tests in the Python-free build. Both PTY regressions
  passed 15 consecutive runs.
- The 90% coverage gate passed at 14,950 of 15,834 source lines (94.42%).
  This is 32 fewer executed lines than the previous batch, mainly in
  `src/spells.cpp`, after replacing the permissive book scripts. Recover
  useful coverage with focused assertions for individual spell effects.

## Current mission after final review

The seven follow-up commits passed all 795 Debug tests. Removing the queued
run interruption still let the executable save, and the saved-turn assertion
correctly failed. The remaining improvements concern what the tests assert and
what they retain for diagnosis. The test harness remains the scope of this
mission, with upstream submission and platform CI reserved for review.

1. Compare the identities and stack sizes of carried and equipped items in the
   live and frozen saves. Verify item identity through the stair circuit too.
2. Retain both live saves under CTest's existing failure artifact directory.
   Include observed and expected save state in the checker error. Exercise
   these paths using deliberately wrong movement in a scratch script.
3. Give every representative book selection an observable effect assertion.
   Use deterministic inputs and test fixture state to exercise the spell
   effects, then verify that suppressing an effect fails independently of
   mana and the worked flag.
4. Run targeted checks, full Debug and Release tests, and coverage. Record
   evidence and remaining platform limits. Commit by topic.

### Verification evidence

- The save checker validates the five upstream pack stacks by ID and count and
  checks that the equipment slots are empty. The frozen fixture and both saves
  written by the pinned upstream executable passed these assertions.
- The six-transition stair circuit compares the carried item's ID, stack size,
  and weight at every regenerated level.
- Replacing the initial movement key with rest produced an expected position
  of (20,63) and an observed position of (20,62). Both generated saves were
  retained under the configured failure directory. CTest places this directory
  under the existing CI artifact path `build-test/tests/work/`.
- The eight representative casts check healing, poison reduction, chanting,
  food creation, or haste in addition to spell bookkeeping. A scratch build
  with Cure Poison disabled failed the poison-counter assertion.
- All 795 tests passed in the Linux Debug and Release builds. macOS and
  Windows were not exercised locally.
- A forced PTY-output rejection after the game wrote its first save also
  retained that save, even though the normal export step failed.
- All 795 tests passed with ASan+UBSan. The 90% GCC line coverage gate passed at
  94.42% (14,950 of 15,834 lines), the same as the preceding batch. This pass
  strengthens the assertions for code already reached. Individual untested
  spell branches and broader save fixtures remain opportunities for expansion.
