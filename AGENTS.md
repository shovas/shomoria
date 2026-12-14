# Repository instructions

Read [README.md](README.md) and [CONTRIBUTING.md](CONTRIBUTING.md). For
test-harness work, also read
[the planned next steps](tests/MISSION.md#planned-next-steps) and
[the test guide](tests/README.md); record verified milestones/open work in
the mission. Keep packaging (`PKGBUILD`, `umoria.spec`) and normal builds
upstream-compatible. Sibling `../umoria_review/` knowledge/Copilot
instructions apply here when present. Use
[scenario](tests/SCENARIOS.md) and [fixture](tests/fixtures/README.md)
guides for format/data changes.

Tooling: continuous logging throttled ≤1/sec (errors/state changes
immediate); parallelize wherever possible (uncapped `--jobs=N`, default
physical cores, fewer only when user directs); `nice`10/`ionice`3 by
default via `--nice`/`--ionice` (platform equivalents; unsupported
reported, never silently skipped); benchmark wherever possible
(`tests/benchmark.py`): elapsed always, peak memory + storage I/O for
material jobs without disproportionate overhead; project-relative/
configurable paths everywhere (derive from `__file__`/CMake), moveable/
shareable — document necessary hardwired paths (purpose/selection/
override) at initialization. Before creating or running tools that
could hit user limits (e.g. `ulimit`: nofile, nproc, memory, stack),
check limits against planned parallelism/storage and raise soft limits
where needed.

## Instruction discovery

"Policy," "procedure," and "protocol" all mean documented agent
instructions. At substantive work's start, read applicable `AGENTS.md`,
`CLAUDE.md`, and similar files, then follow references identifying
additional required instructions until the full set is assembled.
Background/evidence citations aren't instruction sources. Before
beginning work, read and follow
`../umoria_review/docs/AGENT_EXECUTION_DISCIPLINE.md` when that
sibling checkout is present; its requirements apply continuously
throughout planning, investigation, implementation, testing, and
strategic reassessment.

## Problem solving and automation

Own problems autonomously (investigation to verified implementation,
authorized bounds, minimal intervention); prioritize correct, measurable
results. Challenge assumptions; consider alternatives/unconventional
approaches. Research existing solutions (search, code hosts, OSS, docs,
papers, KBs, packages, man pages, debugging/RE). Use scripts/automation/
instrumentation/experiments; decompose into testable parts; maximize
information/effort. Distinguish facts/inferences/assumptions/unknowns;
preserve discoveries, learn from failures, avoid repeating ineffective
approaches; prefer simple, robust, maintainable solutions. Verify by
tests, measurements, comparisons, independent evidence — never confuse
partial progress with success. Continue until verified, blocked, or
unjustified; reassess when stalled. Report exact blockers/
attempts/alternatives/limitations/open issues. Exhaust reasonable
avenues, not resources blindly.

## Efficient execution modes

Recurring automation must support `--mode quick|normal|full` (or
equivalent; default `normal`), independently runnable, preferably
nested/no duplicates:

- **Quick** (≤60s, prefer ≤10s): targeted checks (changed functionality,
  critical invariants, smoke/critical paths, common failures,
  representative samples); skip full Quick if targeted suffice.
- **Normal** (≤5min): Quick plus broader functionality, edges,
  regression, integration, diverse/deeper samples when
  significant/shared/accumulated change or risk warrants; routine
  pre-commit validation.
- **Full** (unrestricted): comprehensive/exhaustive/stress/expensive
  checks for releases, major changes, audits; complete unless explicitly
  constrained. Testing/validation Full **only** on explicit user
  request — never via hooks/commits/pre-push/fallback/indirect triggers;
  generic requests don't authorize Full.

Budgets include setup/cleanup; smallest sufficient scope by risk/value/
cost. Never auto-escalate or test merely because a step/commit occurred —
seek meaningful new information. Report incomplete coverage at limits; if
Normal is insufficient, report uncertainty and continue productively, not
Full. Verify budgets representatively. Classify new tests by metadata/
cost/importance; periodically rebalance.

## Efficient testing

Techniques: change/dependency/caller/downstream-based and risk-based
selection (critical/complex/problematic/high-impact);
regressions/known edges; seeded random/rotating samples; stratification
(format/version/size/engine/type); statistical sizing (confidence/
failure-rate/population/cost); positional (start/middle/end/even/
transitions); boundaries (min/max/zero/empty/limits/adjacent);
equivalence partitions; pairwise/combinatorial; tier-limited property
invariants; metamorphic; differential vs trusted references; round-trips;
smoke; progressive depth escalation; fail fast on failed prerequisites
unless more failures aid diagnosis.

Deterministic critical core/tier + rotating/random samples: fixed seeds,
consistent environments, measurable pass/fail, no arbitrary omissions;
record seeds/selections/reproduction commands. Sampled failure: expand
category, root-cause, permanent regression. Track cumulative/
underrepresented coverage; distinguish code/input/
behavioral coverage from statistical confidence (sampled ≠ exhaustive);
exhaustive tests stay in Full. Cache unchanged fixtures/inventories/
extracts/intermediates/reference outputs (invalidate on relevant change);
deduplicate equivalent inputs/tests preserving variation (generator logs
distinct samples/duplicates); small unit fixtures + sampled real-world
integration data; batch/reuse initialized resources, avoid repeated
startup/extraction/traversal/loading; safe bounded concurrency (CPU/RAM/
storage), caching, incremental runs; profile without weakening
assertions; avoid rerunning unchanged verified behavior without reason.
Report mode/duration/executed/skipped/results/failures/coverage, passing
vs untested. Maximize reproducible confidence/prevention per resource.

## Reference knowledge

Sibling `../umoria_review/knowledge/` is persistent project memory. At
substantive work's start consult its `INDEX.md`; identify direct/
synonymous/indirect/adjacent topics; read relevant summaries/topics, then
verify against originals — never rely on memory/summaries alone.
Targeted search/partial reads only. On
discovering/applying facts, update indexes/docs, correct stale claims,
identify unindexed material (`knowledge/check_index.py`).

## Project documentation

Concise, actionable, user-oriented Markdown. Sibling end-user docs:
`CHANGES.md` newest-first timestamped (`YYYY-MM-DD HH:MM:SS ±HHMM`) log of
release-note-ready additions/improvements/fixes/removals/breaking changes
as user-visible outcomes (not dev activity); preserve history, correct
inaccuracies explicitly, omit housekeeping unless meaningful.
`FEATURES.md` brief implemented user-facing features by user relevance,
no implementation detail/exhaustive lists. `CAPABILITIES.md` detailed
technical operations/behaviors incl. functionality/scope/limitations/
prerequisites. `DEPENDENCIES.md` required/optional external software/
libraries/tools/projects/services/files/directories with acquisition/
install/config and version guidance; omit standard components unless
relevant. Review affected docs after every meaningful
change (only impacted files); distinguish
implemented/experimental/partial/unsupported/planned, never imply
unverified support; keep terminology/claims/versions/limitations
consistent with reality and across files. Accuracy is part of completion.

## Version control

- Commit after each user prompt that changes files, when Git is available;
  do not create an empty commit when a prompt changes no files. Leave
  unrelated user changes outside the commit.
- History is for auditing and recovery: do not defer a commit over possible
  mistakes — fix them with a follow-up commit or `git revert`.
- Rewrite history or push only when the user explicitly asks. Always obtain
  new approval for each push or history rewrite: approval from earlier
  prompts never carries over. Pushes are gated by the `pre-push` hook in
  `.githooks/` (enable per clone: `git config --local core.hooksPath
  .githooks`); the hook is the sufficient
  gate and never prompts interactively — no separate confirmation needed.
  When a push is authorized, set `UMORIA_ALLOW_GIT_PUSH=1`
  inline on that single command (never export it). Always report commits
  to be pushed before and actually pushed afterwards; the hook prints
  both counts.
