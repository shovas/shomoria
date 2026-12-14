# Current mission

Prepare the Umoria test harness for local review as a potential contribution to
the original upstream project. The base is upstream master at
`3bf8abc4f76812810e59d738492c7b61fb8f1bb6`. Contributions should preserve
gameplay, as described in [CONTRIBUTING.md](../CONTRIBUTING.md). The user will
review the result before any upstream submission. The
`/tmp/umoria-audit-batch*` directories referenced below are regenerable
local scratch reports from the authoring machine, not repository inputs;
regenerate coverage using the instructions in [the test guide](README.md).

**Current status (after batch eighteen):** 938 tests pass in Debug,
Release, and ASan+UBSan; Linux GCC line coverage is 15,751 of 15,834 lines
(99.48%), with 83 lines remaining, all categorised as defensive or
environment-bound in the audit after batch fifteen. The batch records below
are chronological; later sections supersede earlier numbers.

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

- `../umoria/AGENTS.md` was re-flowed to the last well-formed version
  (recovering the qualifiers removed during the size trims) and
  re-gained the ulimit policy and the execution-discipline
  reference; it is now 8,629 bytes, so the codified 8,192-byte
  target warning is accepted (hard budget 10,240); the planned
  next steps section and the updated instruction links are
  recorded in the mission.
- A fresh clone at `/home/umoria/tmp/opencode/umoria-fresh` (branch
  `tests`) passed `--mode quick` (44 checks, 100%) in 18.45s including
  setup/cleanup (budget 60s; the ≤10s preference note fired) and
  `--mode normal` (938 tests, 100%) in 8.77s (budget 5min); no
  hardwired paths to the original location were found in source
  files.
- Branch data (`gcov -b -c`) for the high-risk files from the
  existing coverage build: `src/store.cpp` (639 lines,
  581 branch sites; 99.66% executed, 72.63% taken at
  least once), `src/monster.cpp` (1059 lines, 1128 branch
  sites; 99.65% executed, 74.29% taken at least once), and
  `src/game_save.cpp` (795 lines, 774 branch sites; 97.42%
  executed, 62.27% taken at least once).
- The full per-file branch table for all `src/` files (from
  `gcov -b -c` on
  `build-coverage-audit/CMakeFiles/umoria_core.dir/src/*.gcno`)
  is in the scratch report directory
  `/home/umoria/tmp/opencode/branch-audit-all`.
- Production diff vs `upstream/master` (15 `src/` files):
  terminal-backend refactor (new `terminal.h`, `terminal_curses.cpp`;
  curses I/O moved out of `ui_io.cpp`; new `input.cpp`/`input.h` for
  Shift-keypad decoding) plus independent correctness fixes (history
  cursor clamp off-by-one in `character.cpp`; spell list shift/erase
  off-by-one in `player.cpp`; `stringToNumber` robustness in
  `helpers.cpp`; `store_last_increment` widened int16→int32 in
  `store.cpp`; `[[noreturn]]` on `exitProgram`/`abortProgram`/
  `endGame`).
- The fresh-copy normal-mode run froze a baseline for the ctest
  step: elapsed 8.27s, peak RSS 19.2 MB, read 3.7 MB, write
  25.4 MB.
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

## Current mission for full coverage

The pushed baseline is `cb8fb06`. GCC reported 14,950 of 15,834 executed
source lines on Linux. Start by reproducing the 884-line gap from fresh
coverage data and using the annotated report to inspect the missing paths.

1. Audit uncovered spell paths by function. Prioritize branches with a
   deterministic game state, including recharge failure, area effects,
   targeting, and immunity. Add explicit state assertions and remeasure.
2. Audit store bargaining and inventory UI for rejection, retry, and
   boundary cases. Verify item, gold, and offer state after each command.
3. Identify uncovered monster behaviors, creature defenses, and dungeon or
   persistence errors. Use fixed seeds and existing fixtures. Add controlled
   failures when the real failure cannot be reproduced reliably.
4. Classify remaining lines as reachable, platform-specific, or unreachable
   with evidence. Keep the raw Linux denominator intact. Track branch
   outcomes and other platforms independently from Linux line coverage.
5. Run successive fresh coverage passes, verify the full suite, and commit
   each coherent set of regression cases. Record the final raw coverage and
   unresolved paths before closing this mission.

### Reproduced baseline and priorities

The fresh Linux GCC Debug build ran all 795 baseline cases and reproduced
14,950 of 15,834 executed lines. Keep the annotated gcov report for each batch
and compare per-file counts, rather than relying on the aggregate alone.

| Source file | Missing lines at baseline | High-value targets |
| --- | ---: | --- |
| `spells.cpp` | 302 | Wall to Mud (29), area speed (21), spell selection (20), room darkening (16), directional disarm (16), area sleep (15), earthquake targets (15) |
| `store.cpp` | 147 | Sell (55) and buy (24) haggling lines, adjustment parsing (13), store item selection |
| `ui_inventory.cpp` | 116 | Menu switching (18), item selection (13), takeoff (11), wear (9) |
| `monster.cpp` | 107 | Player attacks (15), confusion counterattacks (12), multiplication (11), spellcasting (10), escape from walls (9) |
| `recall.cpp` | 36 | Movement and awareness text, loot descriptions, resistances |
| Other source files | 176 | Pricing tables, terminal paths, thrown objects, class and item state, persistence errors |

The baseline spell file executed 71.39% of GCC's branch sites. Only 48.47%
of reported branches were taken at least once. Tests that check spell
effects should also record which outcomes they drive.

Before expanding the store corpus, check the known signed-addition issue in
relative haggle offers and decide the expected boundary behavior using the
upstream contribution guidance. Keep any correctness fix paired with its
regression. For inventory and recall, prefer tests that verify the rendered
output or resulting action. For monster code look up template defenses and
force each outcome with stable placement, health, and seeds. Conditional and
error-only code in Curses, score files, and saves needs a separate reachability
audit before claiming there is a clear path to 100%.

### First coverage batch

- Added seven spell regressions covering bounded recharge and destruction,
  area haste and slow, sleep immunity, Wall to Mud against blocked tiles and
  golems, lighting a room, visible undead, confirmation and cancellation, and
  detection of hidden objects, stairs, and traps.
- Found eight named store scripts shadowed by the general `store-*` handler
  after repairing the owner-cap case. Moving the broad handler behind the
  specific scenarios exposed two failing fixtures. The rewritten final-offer
  and all-shop cases assert the resulting gold, stock, and inventory. All 43
  store scenarios now pass with their specific handlers reachable.
- Added an omitted seed case and moved the CLI lifecycle to a non-default
  save name, covering two previously unexecuted command-line paths.
- Fresh instrumented Linux GCC Debug ran 803 tests and covered 15,127 of
  15,834 source lines (95.53%). This is 177 new lines with the denominator
  unchanged. Spells gained 121 lines and stores gained 52.
- The annotated run is under `build-coverage-audit/`, with the gcov files in
  `/tmp/umoria-audit-cli/` for this checkout. To regenerate individual files,
  run `gcov -b -c` on the core and game executable's `.gcno` files after a
  fresh coverage run. Use the absolute paths if calling gcov from a report
  directory. Include both `umoria_core.dir` and `umoria.dir`.
- There are 707 lines left. The largest gaps are spells (181), inventory UI
  (116), monsters (107), and stores (95). Prioritize explicit targeted
  outcomes and audit the broad scenario handlers before trusting old green
  cases. The unreachable-looking `return 0` after `startMoria` in `main.cpp`
  needs a call-path audit. The other two missing CLI lines require terminal
  initialization or permission failures. No exclusions have been applied.
- A follow-up inventory case opens the pack list, switches to equipment and
  back, and then identifies a wielded item through the equipment selection
  menu. It verifies the returned slot, item identification, and bookkeeping.
- By inspection, `startMoria()` always calls the declared non-returning
  `endGame()` when its dungeon loop exits. Earlier exits also call
  `endGame()` or terminate. The raw gcov line for the following return in
  `main()` is still in the denominator. A source cleanup and any coverage
  accounting decision should be reviewed explicitly before promising 100%.

### Checkpoint for the next coverage batch

The latest fresh Linux GCC report, in `/tmp/umoria-audit-inventory/` for this
checkout, records 15,141 of 15,834 executed lines (95.62%). That is 191 newly
executed lines and 693 still missing. All 804 tests passed in instrumented
Debug and Release. ASan+UBSan passed 803 cases before the final inventory
addition. All 50 extended generated scenarios passed at seed 2026.

The next batch should tackle the remaining spell effects and monster
behavior. The largest current gaps are spells (179), monsters (107),
inventory UI (104), stores (95), and recall text (36). Keep the full coverage
mission active. The current evidence establishes progress toward it.

### Second coverage batch

- Directional disarm and destruction check their different effects on traps,
  chests, and locked or secret doors. Wall building and earthquakes check
  damage or healing for ordinary, immobile, and phasing monsters. Starlite and
  fireball check light, exact elemental damage, loot destruction, and recall.
  Other cases check sustained stats and temporary evil detection.
- Monster tests cover invisible and infrared sight, surviving or dying in
  rock, resisted hostile spells, and healing from capped mana drain.
  Recall checks the rendered descriptions for awareness and carried gold.
- The full-pack inventory test now distinguishes the initial takeoff guard,
  an occupied drop tile, a declined drop, and an accepted drop upon resuming
  item selection. Store tests exercise final sale offers through an explicit
  decrement, a repeated offer, and the reputation shortcut.
- The next inventory targets are interrupted menu recovery, numeric
  inscription selection, ring-hand choice, and switching to equipped-item
  drop. Remaining combat targets include the confusion counterattack and
  cannibalistic monster multiplication. Store work should address rejected
  bids and signed arithmetic separately. Preserve state and message
  assertions on these paths before measuring their line gains.
- All 821 cases passed in fresh instrumented Debug, Release, and ASan+UBSan
  Linux builds. The annotated report in `/tmp/umoria-audit-batch2-complete/`
  records 15,323 of 15,834 instrumented lines (96.77%). That is 182 more lines
  than the prior checkpoint. No exclusions or production changes were made.
- The remaining 511 lines include inventory UI (95), monsters (87), spell
  effects (81), stores (52), and recall (24). Full Linux line coverage is
  still open. Branch and cross-platform coverage remain separate checks.

### Third coverage batch

- Inventory tests cover both ring hands, confirmation and cancellation,
  an invalid numeric selector followed by an inscribed item, switching
  from the pack to equipment during drop, and interrupted command recovery.
  The recovery test distinguishes returning to the menu, declining to
  resume, and resuming to drop the selected item.
- Monster tests cover multiplication over prey on either side of the
  monster iteration order, including deferred deletion and compaction.
  They also check confusion on hit against susceptible and immune monsters.
- All 831 tests passed in instrumented Debug, Release, and ASan+UBSan.
- Fresh Linux GCC coverage reached 15,369 of 15,834 instrumented lines
  (97.06%). The annotated report is in `/tmp/umoria-audit-batch3/` for this
  checkout. This batch added 46 executed lines, all in inventory UI and
  monster code. The denominator and production source are unchanged.
- Of the 465 remaining lines, the largest gaps are spells (81), inventory
  UI (68), monsters (68), stores (52), and recall (24). Next, exercise
  mass polymorph with ordinary and winning creatures, cloning a sleeping
  target, and the healing, nonfatal damage, and lethal damage outcomes of
  the hit-point ray. These functions were already called in the suite,
  but their target-handling paths are still partially or wholly uncovered.

### Fourth coverage batch

- Mass polymorph changes an ordinary target and preserves the Balrog.
  Cloning wakes the original and places a second creature of the same
  species. The hit-point ray checks exact healing and nonfatal damage,
  then verifies lethal removal and the associated messages.
- Adjacent trap destruction unlocks and identifies a trapped chest while
  preserving a chest outside its radius. Stone to Mud now checks a lit
  wall and deterministic loot revealed under rubble.
- All 835 tests passed in instrumented Debug, Release, and ASan+UBSan.
- Fresh Linux GCC coverage reached 15,394 of 15,834 lines (97.22%).
  The report in `/tmp/umoria-audit-batch4/` records 25 newly executed
  lines in `spells.cpp`. There are 440 lines left, led by inventory UI
  (68), monsters (68), spells (56), stores (52), and recall (24).
- Next, cover store negotiation rejection and retry, particularly repeated
  final offers when buying and rejected counteroffers when selling.
  Assert gold, stock, pack contents, and insult state around each offer.

### Fifth coverage batch

- Six store tests cover repeated final offers on both sides of a trade.
  They verify that the store stays open when the insult limit permits,
  closes when that limit is exceeded, and preserves gold and goods in
  either case. The retry cases verify that a rejected relative offer can
  be corrected and that the purchase or sale settles at the final price.
- All 841 tests passed in instrumented Debug, Release, and ASan+UBSan.
- Fresh Linux GCC coverage reached 15,413 of 15,834 lines (97.34%).
  The report in `/tmp/umoria-audit-batch5/` records 19 newly executed
  lines in `store.cpp`. There are 421 lines left, led by inventory UI
  (68), monsters (68), spells (56), stores (33), and recall (24).
- Next, exercise generic item selection with empty pack and equipment
  switches, numeric inscriptions, and declined uppercase verification.
  For monsters, test how glyphs block attack-only creatures and how
  breaking a glyph allows an attack through.

### Sixth coverage batch

- The shared item picker now has a scenario for switching to an empty
  equipment list, rejecting an unmatched digit, selecting by inscription,
  declining uppercase verification, and selecting an equipped item when
  the pack is empty. The test acknowledges the persistent empty-pack
  notice explicitly.
- The glyph test checks that an adjacent attack-only monster remains in
  place and deals no damage while the glyph holds, then deals damage
  when it breaks the glyph.
- All 843 tests passed in instrumented Debug, Release, and ASan+UBSan.
  Fresh Linux GCC coverage reached 15,434 of 15,834 lines (97.47%).
  The report in `/tmp/umoria-audit-batch6/` records 21 newly executed
  lines, 16 in inventory UI and five in monster code.
- There are 400 lines left. The largest gaps are monsters (63), spells
  (56), inventory UI (52), stores (33), and recall (24). Next, test
  protection from evil against a visible attacker, monster unlocking
  and opening doors, and the associated combat messages and recall.

### Seventh coverage batch

- Four monster scenarios verify repulsion and evil recall for a visible
  Orc Warrior, attack damage once protection ends, separate unlocking
  and opening turns for a locked door, and opening a secret door.
  Both door scenarios check that the monster advances on the next turn.
- Adjacent sleep distinguishes innate immunity from a susceptible
  target. The test confirms that the visible Skeleton Orc's immunity
  enters recall and that both ignoring the player and waking are
  recorded as the Kobold's sleep wears off.
- All 847 tests passed in instrumented Debug, Release, and ASan+UBSan.
  Fresh Linux GCC coverage reached 15,455 of 15,834 lines (97.61%).
  The report in `/tmp/umoria-audit-batch7/` records 21 newly executed
  lines in `monster.cpp`.
- There are 379 lines left, led by spells (56), inventory UI (52), monsters
  (42), stores (33), and recall (24). Next, exercise confusion on newly
  and already confused targets, distinguish innate resistance from a
  level-based save, and verify drain life against living and undead
  creatures.

### Eighth coverage batch

- Confusion now has checks for applying and extending the effect,
  waking a monster that saves against it, and preserving sleep on an
  innately immune monster. The test also verifies the recall entry for
  innate immunity and a miss at a blocking wall.
- Drain life checks exact damage and lethal removal on a living
  target, immunity and recall on an undead target, and a blocked cast.
  The fire-bolt case checks quarter damage and recall against a
  fire-resistant dragon, then verifies a lethal strike while blind.
- All 850 tests passed in instrumented Debug, Release, and ASan+UBSan.
  Fresh Linux GCC coverage reached 15,469 of 15,834 lines (97.69%).
  The report in `/tmp/umoria-audit-batch8/` records 14 newly executed
  lines in `spells.cpp`.
- There are 365 lines left, led by inventory UI (52), spells (42),
  monsters (42), stores (33), and recall (24). Next, equip an unknown
  cursed weapon, split a stack when equipping a torch, and swap
  primary and auxiliary weapons from the equipment display.

### Ninth coverage batch

- Four inventory scenarios cover wielding an unknown cursed weapon,
  splitting a stack when equipping a torch, swapping primary and
  auxiliary weapons from the equipment display, and refusing a drop on
  an occupied square before dropping the last equipped weapon.
- Wielding the cursed dagger consumes the turn, leaves it unidentified
  until the deathly-cold message, marks it as damaged, and forces a
  zero cost. The torch keeps its fuel when the stack splits. The swap
  exchanges slots and reports the new primary weapon. The refused drop
  preserves the floor object and equipment, and the later drop empties
  the wield slot.
- All 854 tests passed in instrumented Debug, Release, and ASan+UBSan.
  All 50 generated scenarios passed with replay at seed 2026. Fresh
  Linux GCC coverage reached 15,488 of 15,834 lines (97.81%).
  The report in `/tmp/umoria-audit-batch9/` records 19 newly executed
  lines in `ui_inventory.cpp`.
- There are 346 lines left, led by monsters (42), spells (42), stores
  (33), inventory UI (33), recall (24), store inventory (22), throwing
  (19), and UI I/O (19). Next, exercise the remaining store inventory
  pricing branches, the heavy-crossbow throw path, and recall speed and
  memory text.

### Tenth coverage batch

- A store pricing scenario exercises every buy-price helper, including
  unidentified and damaged weapons, armor, ammo, potions, rings, wands,
  staves, and digging tools. It also checks the zero-cost refusal, the
  one-gold race-adjustment clamp, minimum-versus-maximum inflation, the
  full-store stack match, and group-stack merging with cost recalculation.
- The crossbow scenario now verifies that the light and heavy crossbows
  are actually wielded before throwing, so the heavy-crossbow damage and
  distance branch runs. It also throws a dagger into a blocked, occupied
  tile and checks that the item disappears. A new edge scenario covers
  the minimum-weight fallback and an unrecognized bow missile mode.
- All 856 tests passed in instrumented Debug, Release, and ASan+UBSan.
  All 50 generated scenarios passed with replay at seed 2026. Fresh
  Linux GCC coverage reached 15,529 of 15,834 lines (98.07%).
  The report in `/tmp/umoria-audit-batch10/` records 41 newly executed
  lines: 22 in `store_inventory.cpp` and 19 in `player_throw.cpp`.
  Both files now have full line coverage.
- There are 305 lines left, led by monsters (42), spells (42), stores
  (33), inventory UI (33), recall (24), UI I/O (19), treasure (17), and
  mage spells (15). Next, exercise recall movement and kill descriptions,
  the remaining UI I/O branches, and treasure drop and description paths.

### Eleventh coverage batch

- Four mage scenarios cast Stinking Cloud, Identify, Sleep III, and Word
  of Destruction through the real spell-book and spell-selection menus.
  Together they cover the remaining reachable mage spell switch arms; the
  final `default` arm is documented as unreachable.
- A recall scenario builds targeted monster memories and creature data to
  cover unknown-monster movement wording, the slow and fast speed adverbs,
  attack-only and magic-only movement, animal kills, singular experience,
  breath resistance, multi-entry weaknesses, awareness thresholds, frequent
  treasure carriers, clamped attack descriptions and damage types,
  experience-draining attacks, and warm-blooded sleepless creatures. It
  also exercises wizard initialization without a spell frequency and the
  attack-only "known" check. Only the two movement fallbacks that cannot be
  reached because their flags belong to the all-movement mask remain.
- UI I/O coverage now clips an over-wide string, erases a pending message
  line, handles a Ctrl-R redraw during key input, and repositions an
  over-long confirmation prompt.
- All 861 tests passed in instrumented Debug, Release, and ASan+UBSan.
  All 50 generated scenarios passed with replay at seed 2026. Fresh
  Linux GCC coverage reached 15,568 of 15,834 lines (98.32%).
  The report in `/tmp/umoria-audit-batch11/` records 39 newly executed
  lines: 13 in `mage_spells.cpp`, 20 in `recall.cpp`, and 6 in `ui_io.cpp`.
- There are 266 lines left, led by monsters (42), spells (42), stores
  (33), inventory UI (33), treasure (17), dungeon line of sight (13),
  identification (13), player (13), and UI I/O (13). Next, exercise the
  remaining monster and spell routines, store haggling edges, inventory
  submenu paths, and treasure generation branches.

### Twelfth coverage batch

- Dungeon-symbol identification now covers every printing ASCII object
  description, including the quote, dollar, ampersand, semicolon, caret,
  and pipe entries and the seam-highlighting vein description.
- Treasure coverage drives a projectile counter rollover at `SHRT_MAX`
  and a magical-ability chance capped at the maximum base magic value.
- Inventory rendering covers oversized descriptions that force the
  leftmost column, a wielded item heavy enough to report "Just lifting",
  a ring placed on an empty left hand while the right hand is full, the
  lowercase right-hand ring choice, an aborted drop-all of a stack, and
  replacing a cursed head item, which reports the "wielding" wording.
- All 867 tests passed in instrumented Debug, Release, and ASan+UBSan.
  All 50 generated scenarios passed with replay at seed 2026. Fresh
  Linux GCC coverage reached 15,591 of 15,834 lines (98.47%).
  The report in `/tmp/umoria-audit-batch12/` records 23 newly executed
  lines: 13 in `identification.cpp`, 8 in `ui_inventory.cpp`, and 2 in
  `treasure.cpp`. `identification.cpp` now has full line coverage.
- There are 243 lines left, led by monsters (42), spells (42), stores
  (33), inventory UI (25), treasure (15), dungeon line of sight (13),
  player (13), and UI I/O (13). Next, exercise the remaining monster and
  spell effects, store haggling edges, and the last inventory submenu
  paths.

### Thirteenth coverage batch

- Store haggling now covers a sale rejected by every non-general shop, a
  non-final counteroffer with an ignored empty increment and a negative
  relative offer, an insult kick from a stingy first ask, the purchase
  adjustment clamp and increment match, one-gold price clamps on both
  sides of the counter, a zero shop purse, and buying from the second
  stock page. The EOF panic-save failure path (missing directory, then
  ESC to give up) records the panic death cause.
- Inventory UI now covers an uppercase inventory command with the
  weighted capacity header, switching from the pack screen to Take off,
  flipping between pack and equipment while dropping, declining the
  uppercase verification for drop and takeoff, the resumed wear and
  takeoff headers when nothing is left, and picker flips that erase a
  wider equipment list and skip an empty equipment slot.
- Player coverage is now complete: learning the first of three spells
  shifts the spell bank, wielding a single arrow forces one blow and
  spends the arrow, negative weapon damage clamps to zero, and
  confusing hands leave a sleepless skeleton unaffected while extending
  an already confused kobold by three turns.
- All 888 tests passed in instrumented Debug, Release, and ASan+UBSan.
  All 50 generated scenarios passed with replay at seed 2026. Fresh
  Linux GCC coverage reached 15,648 of 15,834 lines (98.83%). The
  report in `/tmp/umoria-audit-batch13/` records 57 newly executed
  lines: 28 in `store.cpp`, 14 in `ui_inventory.cpp`, 13 in
  `player.cpp`, and 2 in `ui_io.cpp`. `player.cpp` now has full line
  coverage.
- There are 186 lines left, led by monsters (42), spells (42), treasure
  (15), dungeon line of sight (13), inventory UI (11), and UI I/O (11);
  stores have only 5 left (the fixed-cost display's negative arm is
  unreachable because its sole caller stores the positive price first).
  Next, exercise the remaining monster and spell routines and the
  treasure and line-of-sight edges.

### Fourteenth coverage batch

- Monster attacks now cover every sustained-stat message, paralysis
  resist/apply/already-paralyzed outcomes, stealing the last gold piece,
  disenchanting a wielded weapon, confusing hands extending a confused
  monster and recording sleep immunity, a four-attack creature, melee
  and spell kills recorded in recall deaths, one attack while resting,
  only-magic recall learning, aggravate waking a sleeper, instant stun
  recovery for a Balrog, skipping a dead monster record, and an
  object-only death drop preserving the recalled treasure count.
- Directional spells now cover wall-terminated rays, lit sleep and
  polymorph immunities, a winning creature resisting speed and genocide
  (plus cancelling genocide), lethal dispel, turn-undead resistance,
  the slow-poison floor, destruction replacing objects, doors replacing
  an object, the enchantment reroll above the limit, experience loss
  across a level boundary for both spell traditions, mapping marking a
  door, fireball maximum range and treasure recall, minimum breath
  damage, and teleport search widening its ring.
- Movement and rendering now cover field-marking a visible door when
  stepping beside it, clearing temporary light when running without
  printing the player, seam-highlighted magma symbols, and both score
  file open failures.
- All 921 tests passed in instrumented Debug, Release, and ASan+UBSan.
  All 50 generated scenarios passed with replay at seed 2026. Fresh
  Linux GCC coverage reached 15,716 of 15,834 lines (99.25%). The
  report in `/tmp/umoria-audit-batch14/` records 68 newly executed
  lines: 33 in `spells.cpp`, 26 in `monster.cpp`, 5 in `scores.cpp`, and
  4 in `dungeon.cpp`. `scores.cpp` now has full line coverage.
- There are 118 lines left, led by monsters (16), treasure (15),
  dungeon line of sight (13), inventory UI (11), and UI I/O (11); most
  of the remainder is defensive defaults (invalid switch arms, the
  illegal-coordinate guard, passwd/setuid environment failures, and
  save-file close failures). Next, pick off the remaining reachable
  edges (unknown monster spells, breath treasure recall, wall-to-mud
  range, and allocation defaults) and document the rest.

### Remaining-line audit (after the fifteenth batch)

- The 100 remaining lines were re-inspected against
  `/tmp/umoria-audit-batch15/` gcov branch data. Proven unreachable or
  defensive: the steep-slope corner equality in `los()` (it requires
  `|dx| == |dy|` inside the `|dy| > |dx|` branch); treasure defaults
  (special values are bounded by the capped magic chance, ammo/staff
  ids come from the object table, and the enchantment bonus is
  `abs(...) + base`); monster movement/attack-description defaults
  (all twelve movement codes and all description ids except the
  skipped id 0 are cased, and `randomNumber(9)` cannot default);
  `monsterMakeVisible` on an empty tile (only called just after a
  successful placement); the dead isalpha arm in spell choice; invalid
  area-effect types (forcing them dereferences an unset destroy
  pointer); `replaceSpot` types outside the caller's 1-9 roll; recall
  movement fallbacks already noted in batch eleven; generation
  stairs-on-object and inner-room defaults; the wizard object's
  delete-before-place arm (its guard requires an empty tile); the
  post-`startMoria` return; and the spell-switch defaults in
  `mage_spells.cpp`/`player_pray.cpp`.
- Environment-bound remainder: setuid/setgid failures in `ui_io.cpp`
  (the getlogin/passwd fallbacks were covered in batch eighteen via a
  mount-namespace child with utmp hidden), save-file
  fclose/ungetc/ferror injections in `game_save.cpp`, the curses
  window-allocation failure, the equipment-slot label default, and the
  disenchant slot roll's default.
- Inventory UI remainder is defensive: the invalid equipment-position
  default (the display loop only passes valid slots), the help-column
  clamp (the left column starts at 50 and displays only move it left),
  the Wrong-screen sentinel (the switch early-returns on equality),
  the impossible wearable category (every defined wearable category
  maps to a slot), and the empty-selection fallback (the wear/takeoff
  handlers return before selecting when their lists are empty).
- The look-ray sub-windows (`dungeon_los.cpp` 301-302, 327, 398, 424,
  430, 443, 453) were the one plausibly reachable remainder: branch data
  showed the second centre ray, the diagonal first ray, the empty-window
  return, and three sub-ray returns never taken in 281 `lookRay` calls.
  A systematic sweep (batch sixteen, below) covered the diagonal first
  ray, the empty-window return, and the sub-ray returns. The second
  centre ray (301-302) and the opaque-next-window find (443) initially
  resisted the sweep; clearing the mock input queue before each
  focused look (batch seventeen) aligned the ESC pause key and covered
  both. The illegal-coordinate guard at 467-469 is defensive: internal
  callers only pass `0 <= y <= x` windows.
- Store remainder: the fixed-cost display's negative arm (its sole
  caller stores the positive price first). The sell-haggle equality
  acceptance was covered in batch seventeen by calibrating the ask to
  exactly one above the counter (514 against a 513 counter).
- No exclusions have been applied and no production changes were made
  for this audit. The mission's remaining work is therefore either the
  look sweep above, a coverage-exclusion decision for the proven
  defensive lines, or acceptance of 99.37% as the practical ceiling
  for line coverage on this platform.

### Sixteenth coverage batch

- A look sweep places one object at each position of a lit floor grid
  (including sight-limit distances, wall tiles, and shallow centre
  angles) and looks from several directions. It covers the diagonal
  first-ray abort, the empty-window return, and the sub-ray returns in
  `dungeon_los.cpp` (327, 398, 424, 430, 453). The second centre ray
  and the opaque-next-window find remain, as noted in the audit.
- All 934 tests passed in instrumented Debug, Release, and ASan+UBSan.
  All 50 generated scenarios passed with replay at seed 2026. Fresh
  Linux GCC coverage reached 15,739 of 15,834 lines (99.40%). The
  report in `/tmp/umoria-audit-batch16/` records the 5 newly executed
  lines, all in `dungeon_los.cpp`.
- There are 95 lines left, all categorised in the audit above as
  defensive defaults, environment-bound failures, or the two
  queue-timing look finds. Further line gains would need either
  fault-injection harness support (fclose/passwd failures), a
  coverage-exclusion decision for the proven defensive lines, or
  production changes to remove dead defensive code — none of which
  should be undertaken merely to chase the percentage.

### Seventeenth coverage batch

- Re-reviewing the audit's "reachable in principle" remainder found
  three more lines worth targeted tests. Clearing the mock terminal
  queue before each look aligns the ESC pause key: shallow-angle
  centre looks now cover the second centre ray (301-302), and a
  granite-first/floor-object ray row covers the opaque-next-window
  find (443). A calibrated exact-counter sale (ask 514 against a 513
  counter at seed 70) covers the sell-haggle equality acceptance
  (748-749).
- The `getlogin` fallback lines were also re-examined: glibc returns a
  login name from utmp even after `setsid()` in this environment, so
  those lines remain environment-bound (covered only where utmp is
  absent) and no test was added for them.
- All 937 tests passed in instrumented Debug, Release, and ASan+UBSan.
  All 50 generated scenarios passed with replay at seed 2026. Fresh
  Linux GCC coverage reached 15,744 of 15,834 lines (99.43%). The
  report in `/tmp/umoria-audit-batch17/` records 5 newly executed
  lines: 3 in `dungeon_los.cpp` and 2 in `store.cpp`.
- There are 90 lines left, all in the audit's defensive or
  environment-bound categories (treasure defaults 15, UI I/O 11,
  inventory UI 9, monster/spell defaults 7 each, save-close failures
  6, and the proven-unreachable LOS corner and illegal-coordinate
  guard). No further reachable lines are known; chasing the rest
  would need fault injection or production changes to dead code.

### Eighteenth coverage batch

- The getlogin/passwd fallback lines in `ui_io.cpp` (18-19, 521-523,
  528, 585) are covered by a unit test that forks a child into a
  private user/mount namespace with utmp hidden (and, in a second
  phase, an unlisted uid), asserting the pwdb-derived default name,
  the "X" default, and the resulting `~` expansion behaviour. Where
  namespaces are unavailable the child reports a skip and the test
  passes vacuously. The child flushes gcov data via `exit()` (with
  leak checking disabled) so coverage is recorded.
- All 938 tests passed in instrumented Debug, Release, and ASan+UBSan.
  All 50 generated scenarios passed with replay at seed 2026. Fresh
  Linux GCC coverage reached 15,751 of 15,834 lines (99.48%). The
  report in `/tmp/umoria-audit-batch18/` records the 7 newly executed
  lines, all in `ui_io.cpp`.
- There are 83 lines left. Every remaining line is now in a proven
  defensive or environment-bound category: treasure defaults (15,
  bounded by roll ranges and template subcategory ranges), inventory
  UI defaults (9), monster/spell defaults (7 each), save-close and
  setuid/setgid fault injection (6 + 4), the LOS corner equality and
  illegal-coordinate guard (5), generation defaults (4), recall
  fallbacks (4), and assorted single defensive arms. This is the
  practical ceiling for scenario-based line coverage; anything further
  needs fault injection, coverage exclusions, or dead-code removal.

### Fifteenth coverage batch

- Monster coverage now reaches a boundary wall blocking a move and
  attack, an unknown spell cast, allocation failure at capacity for
  both empty and cannibalised multiply targets, acting again after a
  lethal spell, and dying while digging out of rock. Breath treasure
  recall and the wall-to-mud maximum range are covered, as is wearing
  a torch stack with a full pack and an occupied light slot.
- A small-terminal CLI run reports "Screen too small for moria." and
  exits 1, and the curses backend put/text calls abort at the
  bottom-right corner like the existing move failure.
- All 933 tests passed in instrumented Debug, Release, and ASan+UBSan.
  All 50 generated scenarios passed with replay at seed 2026. Fresh
  Linux GCC coverage reached 15,734 of 15,834 lines (99.37%). The
  report in `/tmp/umoria-audit-batch15/` records 18 newly executed
  lines: 9 in `monster.cpp`, 2 each in `spells.cpp`, `dungeon.cpp`,
  `ui_inventory.cpp`, and `terminal_curses.cpp`, and 1 in `main.cpp`.
  `dungeon.cpp` now has full line coverage.
- There are 100 lines left, led by treasure (15) and dungeon line of
  sight (13). Inspection shows the remainder is defensive or
  environment-bound: treasure switch defaults and the enchantment
  bonus floor, the impossible steep-slope corner in `los()`, look-ray
  sub-windows, the illegal-coordinate guard, passwd/setuid and
  save-close failures, invalid equipment/category defaults, the
  Wrong-screen sentinel, recall movement fallbacks in the
  all-movement mask, generation defaults, curses window-allocation
  failure, and the post-`startMoria` return in `main()`. Next, do a
  final categorisation audit of these 100 lines (with gcov branch
  data for the look rays) and decide explicitly whether any warrant
  source or harness changes, rather than forcing them.

## Planned next steps

### 1. Restore instruction readability and settle the size policy

- Re-flow `../umoria/AGENTS.md` to remove the byte-trim mangling
  (mid-sentence line breaks, `` `nice`10 `` missing a space).
- Decide the size policy after re-flowing: the 8,192-byte target
  with a 10,240-byte hard budget. Restoring readability will
  exceed the target; either raise the target or accept the
  warning and keep the progressive-disclosure split (full
  rules in the Copilot instructions).
- Decision: keep the codified size policy (8,192-byte target,
  10,240-byte hard budget) and accept the resulting warning;
  the full rules also live in the Copilot instructions
  (progressive disclosure).
- Re-run `knowledge/check_index.py` after the instruction
  link changes.

### 2. Fresh-copy portability verification

- Copy the repository to a different path (and a clean
  environment), configure from scratch with CMake, and run
  `--mode quick` then `--mode normal`.
- Compare against budgets: quick ≤60s (prefer ≤10s), normal
  ≤5min.
- Check for hardwired paths; record any necessary hardwired
  paths in the tool initialization docs.

### 3. Branch coverage measurement

- Run `gcov -b` over the high-risk files (store haggling,
  monster attacks, save/load) using the existing coverage
  build data; record branch-site counts and how many branches
  are taken.
- Track branch coverage as a metric alongside line coverage.

### 4. Upstream contribution preparation

- Fetch `upstream/master` and audit the production diff (15
  `src/` files: terminal-backend refactor plus bug fixes);
  categorize refactor vs. behavior change.
- Draft the PR description / changelog notes.
- Extend upstream executable PTY comparisons to more inputs
  (beyond the first save comparison).

### 5. Performance baseline freeze

- Freeze a normal-mode baseline (elapsed, peak RSS, storage
  I/O per step) using the benchmark tooling; record in the
  mission.

### 6. Cross-platform checks

- Document macOS and Windows CI needs (tests/README.md already
  mentions macOS tests and Windows portable tests in CI).

### 7. Environment-bound line decisions

- Decide on fault injection for save-close (6 lines) and
  setuid/setgid (4 lines), or accept them as environment-bound.
- Decide on a coverage-exclusion policy for the 83 remaining
  proven-defensive lines (exclusions vs. dead-code removal).

### 8. Generated save/reload equivalence and harness expansion

- Add generated save/reload properties over generated
  inventories.
- Add a scenario manifest shared by dispatch and CTest.
- Add fuller monster and store behavior assertions.
- Review signed arithmetic at the haggle offer boundary.

### Draft PR description

- Adds opt-in test infrastructure (CTest suites, tiered runner,
  scenario runner, seeded generator) that runs without changing
  game behaviour.
- Refactors terminal I/O behind a backend interface (new
  `terminal.h`, `terminal_curses.cpp`) and extracts input
  decoding (new `input.cpp`, `input.h`).
- Independent correctness fixes: history cursor clamp off-by-one
  (`character.cpp`), spell list shift/erase off-by-one
  (`player.cpp`), `stringToNumber` robustness (`helpers.cpp`),
  `store_last_increment` widened int16→int32 (`store.cpp`),
  `[[noreturn]]` on exit paths, and `getCurrentUnixTime`
  moved to new `clock.cpp`.
