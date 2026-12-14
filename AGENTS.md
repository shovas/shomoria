# Repository instructions

Read [README.md](README.md) for the project overview and build instructions, and
[CONTRIBUTING.md](CONTRIBUTING.md) for upstream constraints and style.
For test-harness work, also read [the current mission](tests/MISSION.md#current-mission-for-full-coverage) and
[the test guide](tests/README.md). Record verified milestones and open work in
the mission. Keep packaging (`PKGBUILD`, `umoria.spec`) and normal build
behavior compatible with upstream. When the sibling documentation checkout
(`../umoria_review`) is present, its knowledge index
(`../umoria_review/knowledge/INDEX.md`, reached via its
`.github/copilot-instructions.md`) records push-authorization and
agent-workflow policies that also apply here.
Use the [scenario guide](tests/SCENARIOS.md) and [fixture guide](tests/fixtures/README.md)
when changing their formats or data. Tooling should log progress continuously
for realtime monitoring, throttled to at most once per second; errors and
important state changes are immediate. Parallelize tooling wherever
possible, exposing `--jobs=N` that defaults to the physical core count and
is not capped to any maximum. Apply `nice`/`ionice` wherever possible via
`--nice=N` (default 10) and `--ionice=N` (default 3, idle). Benchmark
tooling wherever possible (see `tests/benchmark.py`) so runtime, peak
memory, and storage I/O are always known. Use relative paths everywhere in
tooling so the content stays moveable and shareable; derive locations from
the file's own location (`__file__`, CMake variables) instead of hardwiring
them. If a hardwired path is necessary (e.g. OS interfaces such as `/proc`),
document it where it is used so a new user is aware of it during
initialization.

## Instruction discovery

"Policy," "procedure," and "protocol" all mean documented agent
instructions. At the start of substantive work, read the applicable
`AGENTS.md`, `CLAUDE.md`, and similar agent-instruction files, then follow
references that identify additional required instructions, continuing until
you have the full applicable instruction set. A document merely cited as
background or evidence is not automatically an instruction source.

## Reference knowledge

The sibling documentation checkout maintains persistent project memory in
`../umoria_review/knowledge/` (`INDEX.md` master discovery index,
`SUMMARY.md`, `SOURCES.md`, `topics/`, `CHANGELOG.md`). At the start of
substantive work, consult its `INDEX.md`, identify direct, synonymous,
indirect, and adjacent relevant topics, and read the relevant
summaries/topics first; then verify against the original sources — never
rely solely on memory or summaries when originals are available. Use
targeted search and partial reads rather than loading whole collections.
When discovering or applying facts, update the affected indexes/docs,
correct stale claims, and identify unindexed material (see
`knowledge/check_index.py` in that checkout).

## Project documentation

Maintain concise, actionable, user-oriented Markdown. The four end-user
documents in the sibling documentation checkout are maintained as follows:

- `CHANGES.md`: newest-first, timestamped (`YYYY-MM-DD HH:MM:SS ±HHMM`)
  release-note-ready additions, improvements, fixes, removals, and breaking
  changes; user-visible outcomes, not development activity. Preserve
  history; correct material inaccuracies explicitly; omit documentation
  housekeeping unless meaningful to users.
- `FEATURES.md`: brief implemented user-facing features and their value,
  ordered by user relevance; omit implementation details and exhaustive
  capability lists.
- `CAPABILITIES.md`: detailed actual technical operations and behaviors,
  including underlying functionality, scope, limitations, and prerequisites.
- `DEPENDENCIES.md`: required/optional external software, libraries, tools,
  projects, services, files, and directories, with acquisition/install/
  configuration guidance and relevant versions/compatibility; omit standard
  components unless relevant.

Review affected docs after every meaningful functionality, requirement, or
behavior change, updating only impacted files. Distinguish implemented,
experimental, partial, unsupported, and planned; never imply unverified
support. Keep terminology, claims, versions, and limitations consistent
with reality and across files. Documentation accuracy is part of task
completion.

## Version control

- Commit after each user prompt that changes files, when Git is available;
  do not create an empty commit when a prompt changes no files. Leave
  unrelated user changes outside the commit.
- History is for auditing and recovery: do not defer a commit over possible
  mistakes — fix them with a follow-up commit or `git revert`.
- Rewrite history or push only when the user explicitly asks. Always obtain
  new approval for each push or history rewrite: approval from earlier
  prompts never carries over. Pushes are gated by the `pre-push` hook in
  `.githooks/` (enable once per clone with
  `git config --local core.hooksPath .githooks`); the hook is the sufficient
  gate and never prompts interactively, so do not ask for separate
  confirmation. When a push is authorized, set `UMORIA_ALLOW_GIT_PUSH=1`
  inline on that single command (never export it). Always report the number
  of commits to be pushed before pushing and the number actually pushed
  afterwards; the hook prints both counts.
