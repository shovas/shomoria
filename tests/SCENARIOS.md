# Declarative game scenarios

Use JSON fixtures to construct a game state and test real commands without C++
setup or a terminal session. Python's standard library validates the document;
the C++ builders enforce engine limits and entity references.

```sh
cmake --build build-test --parallel 4
python3 tests/run_scenario.py --scenario tests/scenarios/healing-potion.json
ctest --test-dir build-test -L declarative --output-on-failure
```

A complete potion regression looks like this:

```json
{
  "fixture": "corridor.txt",
  "seed": 42,
  "player": {
    "max_hp": 30,
    "hp": 20,
    "inventory": [{"kind": "healing_potion", "count": 1}]
  },
  "actions": [{"keys": "qa"}, {"step": true}],
  "expect": {
    "hp": 30,
    "inventory": {"healing_potion": 0},
    "inventory_count": 0,
    "message_contains": "no more Potions of Healing"
  }
}
```

`keys` supplies actual ASCII input, including prompt replies. `step` runs command
dispatch, status effects, and monster movement. Merely queuing `keys` does not
execute a command. An `expect` action can assert intermediate state. Every JSON
scenario ends with its final expectations and a full JSON state snapshot.

## Fixture fields

Unknown fields, duplicate JSON keys, wrong types, and malformed operations fail
explicitly. Setup ends before the first action; state cannot be changed midway
through a test to force an expected outcome.

| Field | Meaning |
| --- | --- |
| `fixture` | ASCII map; defaults to `corridor.txt`. Resolve beside the JSON file first, then under `tests/fixtures/`. Absolute paths also work. |
| `seed` | Optional production seed, 1–2147483647, applied before entity placement. Without it the existing driver's fixed seed is retained. |
| `player` | `hp`, `max_hp`, `gold`, `level`, `food`, `poisoned`, `blind`, `confused`, `paralysis`, `position: [row, column]`, and `inventory`. |
| `player.inventory` | Array of `{kind, count, identified}`. Count defaults to 1; identified defaults to true. |
| `terrain` | Array of `{at: [row, column], kind, lit}`; lit defaults to true. |
| `objects` | Floor items: `{at, kind, count, identified}` with inventory defaults. |
| `monsters` | Array of `{at, kind, hp, sleep}`. HP defaults to 10; sleep defaults to 0 and is a counter, not a boolean. |
| `options` | Boolean `roguelike`, `run_ignore_doors`, and fixture-only `random_monsters` (default true). |
| `check_invariants` | Boolean; validate game-state invariants after setup and every driver step. |
| `check_replay` | Boolean; compare final state with a second isolated execution. |

Coordinates are **absolute dungeon coordinates**. ASCII maps start at row 7,
column 20; `#`, `.`, and exactly one `@` are required symbols. The corridor
fixture starts the player at `[8, 21]`. Coordinates must be inside the dungeon's
boundary walls. Use `world-state.json` as an example of relocating the player,
opening terrain, and placing floor objects and a monster.

Terrain kinds are `floor`/`corridor`, `dark_floor`, `light_floor`, `blocked_floor`,
`wall`, and `boundary`. Floor openings are applied before player relocation;
blocking terrain follows relocation. Objects and monsters are placed afterward.
Duplicate terrain entries and occupied/blocked entity placements are errors.

Item aliases are `healing_potion`, `cure_light_wounds_potion`, `ration`, `dagger`,
`arrow`, `open_door`, `closed_door`, `up_stair`, and `down_stair`. They resolve
against production names/categories. For other templates, use `item:N`, where N
indexes `game_objects` in `src/data_treasure.cpp`. Monster names use lowercase
with punctuation/space runs replaced by underscores, e.g.
`giant_white_centipede`; `creature:N` indexes `src/data_creatures.cpp`.

Inventory uses production insertion and stacking, so input order is not a slot
promise. `qa` selects slot `a`; inspect a snapshot when combining item kinds.
Counts must be 1–255, and nonstackable items require count 1. Builders enforce
pack slots and weight storage limits. Known items use the production store-known
identification routine; set `identified: false` to test identification behavior.
Closed doors, secret doors, and rubble receive blocked terrain and cannot overlap
a creature. Ground records and monster records use the production allocators.

Fixture setup initializes item appearances and redraws the world without taking a
turn. Explicit monster HP/sleep values override generated values after allocation.
Placement and item-appearance initialization can consume RNG; repeat the entire
fixture with the same seed for reproducibility. Assertions use current monster
tiles rather than retaining allocation IDs that can change after compaction.

## Actions and assertions

Each action is an object with exactly one operation:

```json
{"run": 6}
{"until_stopped": 20}
{"expect": {"position": [8, 24], "running": false}}
```

Supported operations are `keys: "ASCII replies"`, `run: direction`, `step: true`,
`advance: budget`, `until_stopped: budget`, `interrupt: turns`, `snapshot: true`,
and `expect: {...}`. Encode control input using JSON escapes, e.g. `"=\u001b"`
for options followed by Escape. The existing driver requires replies for blocking
prompts to be queued with their command. `advance` and `until_stopped` fail if
their positive step budget is exhausted.

Final `expect` and intermediate `expect` actions accept:

- Any numeric player field from the table above, plus `position`, `turn`, and
  boolean `running`.
- `inventory: {"ration": 2}`, total packed quantity `inventory_count`, and packed
  slot count `inventory_stacks`. Kind totals combine matching categories/subtypes
  across slots and duplicate production templates.
- `message_contains`: a substring or array of substrings in retained messages.
- `monster_count` and `monsters: [{"at": [8, 25], "kind": "giant_white_centipede",
  "hp": 9, "sleep": 500}]`; HP/sleep assertions are optional.
- `objects: [{"at": [8, 23], "kind": "ration", "count": 4}]` and
  `terrain: [{"at": [8, 24], "kind": "floor"}]`.
- `objects` or `monsters` entries containing only `at` and `absent: true`, to
  verify pickup, removal, or movement away from a tile.

See `tests/README.md` for turn preparation versus completed turns. Status counters
may decrease when a turn is prepared, before the player action executes.

## Failures and replay

Failed assertions emit machine-readable differences, for example:

```json
{"error": "Expectation failed: player.hp expected 19, actual 17",
 "assertion": {"field": "player.hp", "expected": 19, "actual": 17}}
```

The wrapper keeps the original `scenario.json`, compiled `scenario.txt`, copied
`scenario-map.txt`, game files, stdout, and diagnostic state/screen/trace under
`BUILD/scenario-failures/ID/`. Schema errors retain the original document even
when no game process ran. For an exact map/script replay:

```sh
python3 tests/run_scenario.py --map BUILD/scenario-failures/ID/scenario-map.txt \
  --script BUILD/scenario-failures/ID/scenario.txt
```

Register a new JSON case with CTest using `run_scenario.py --build-dir ...
--scenario ...`, following `tests/CMakeLists.txt`. Declarative tests require Python
3; the C++ builder and text-protocol scenarios remain available without Python.

For seeded generation, runtime invariant definitions, and automatic failure
reduction, see [GENERATED_TESTS.md](GENERATED_TESTS.md). A replay mismatch is a
structured failure with the first differing state path and both observed values.
