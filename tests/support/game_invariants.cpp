// SPDX-License-Identifier: GPL-3.0-or-later
#include "headers.h"
#include "game_invariants.h"

namespace {
void check(bool value, const char *code, const char *detail) {
    if (!value)
        throw GameInvariantError(code, detail);
}
} // namespace
void checkGameInvariants() {
    check(dg.height >= 3 && dg.height <= MAX_HEIGHT && dg.width >= 3 && dg.width <= MAX_WIDTH, "dungeon_bounds", "invalid dimensions");
    check(coordInBounds(py.pos), "player_bounds", "player outside dungeon interior");
    check(py.misc.max_hp > 0 && py.misc.current_hp <= py.misc.max_hp && (py.misc.current_hp >= 0 || game.character_is_dead), "player_health", "invalid HP or death state");
    check(next_free_monster_id >= config::monsters::MON_MIN_INDEX_ID && next_free_monster_id <= MON_TOTAL_ALLOCATIONS, "monster_capacity", "invalid allocation counter");
    check(game.treasure.current_id >= config::treasure::MIN_TREASURE_LIST_ID && game.treasure.current_id <= LEVEL_MAX_OBJECTS, "object_capacity", "invalid allocation counter");
    int player_count = 0;
    int monster_references[MON_TOTAL_ALLOCATIONS] = {};
    int object_references[LEVEL_MAX_OBJECTS] = {};
    for (int y = 0; y < dg.height; ++y)
        for (int x = 0; x < dg.width; ++x) {
            const auto &tile = dg.floor[y][x];
            if (tile.creature_id == 1) {
                ++player_count;
                check(py.pos.y == y && py.pos.x == x, "player_reference", "tile disagrees with player position");
                check(tile.feature_id <= MAX_OPEN_SPACE, "player_wall", "player occupies blocked terrain");
            } else if (tile.creature_id > 1) {
                check(tile.creature_id < next_free_monster_id, "monster_reference", "tile references an unallocated monster");
                const auto &monster = monsters[tile.creature_id];
                check(monster.creature_id < MON_MAX_CREATURES, "monster_kind", "invalid creature template");
                check(monster.pos.y == y && monster.pos.x == x, "monster_reference", "tile disagrees with monster position");
                check(tile.feature_id <= MAX_OPEN_SPACE || (creatures_list[monster.creature_id].movement & config::monsters::move::CM_PHASE) != 0, "monster_wall",
                      "non-phasing monster occupies blocked terrain");
                ++monster_references[tile.creature_id];
            }
            if (tile.treasure_id) {
                check(tile.treasure_id < game.treasure.current_id, "object_reference", "tile references an unallocated object");
                ++object_references[tile.treasure_id];
            }
        }
    check(player_count == 1, "player_reference", "expected exactly one player tile");
    for (int id = config::monsters::MON_MIN_INDEX_ID; id < next_free_monster_id; ++id)
        check(monster_references[id] == 1, "monster_reference", "monster must have one tile");
    for (int id = config::treasure::MIN_TREASURE_LIST_ID; id < game.treasure.current_id; ++id) {
        // Upstream generateCave() can overwrite a newly placed OBJ_OPEN_DOOR
        // while tunneling, leaving its treasure slot unreferenced.
        const bool is_overwritten_door = (object_references[id] == 0 && game.treasure.list[id].id == config::dungeon::objects::OBJ_OPEN_DOOR);
        check(object_references[id] == 1 || is_overwritten_door, "object_reference", "object must have one tile");
        check(game.treasure.list[id].id < MAX_OBJECTS_IN_GAME && game.treasure.list[id].items_count > 0, "object_stack", "invalid object template or count");
    }
    check(py.pack.unique_items >= 0 && py.pack.unique_items <= PlayerEquipment::Wield, "inventory_capacity", "invalid pack slot count");
    int weight = 0, equipped = 0;
    for (int slot = 0; slot < PLAYER_INVENTORY_SIZE; ++slot) {
        const auto &item = py.inventory[slot];
        bool occupied = slot < py.pack.unique_items || (slot >= PlayerEquipment::Wield && item.category_id != TV_NOTHING);
        if (occupied) {
            check(item.id < MAX_OBJECTS_IN_GAME && item.category_id != TV_NOTHING && item.items_count > 0, "inventory_stack", "empty or invalid occupied slot");
            weight += item.weight * item.items_count;
            if (slot >= PlayerEquipment::Wield)
                ++equipped;
        } else
            check(item.category_id == TV_NOTHING && item.items_count == 0, "inventory_gap", "nonempty slot beyond end of pack");
    }
    check(weight == py.pack.weight, "inventory_weight", "stored weight disagrees with carried items");
    check(equipped == py.equipment_count, "equipment_count", "stored equipment count disagrees with slots");
}
