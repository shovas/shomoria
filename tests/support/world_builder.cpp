// SPDX-License-Identifier: GPL-3.0-or-later
#include "world_builder.h"
#include <algorithm>
#include <climits>

namespace {
void require(bool condition, const std::string &message) {
    if (!condition)
        throw std::runtime_error("Invalid fixture: " + message);
}
void range(int value, int minimum, int maximum, const std::string &field) {
    require(value >= minimum && value <= maximum, field + " must be between " + std::to_string(minimum) + " and " + std::to_string(maximum));
}
Coord_t coordinate(int y, int x) {
    Coord_t coord{y, x};
    require(coordInBounds(coord), "position outside interior dungeon bounds: " + std::to_string(y) + "," + std::to_string(x));
    return coord;
}
std::string slug(const std::string &name) {
    std::string result;
    for (unsigned char ch : name) {
        if (std::isalnum(ch))
            result += (char) std::tolower(ch);
        else if (!result.empty() && result.back() != '_')
            result += '_';
    }
    if (!result.empty() && result.back() == '_')
        result.pop_back();
    return result;
}
int explicitId(const std::string &kind, const std::string &prefix, int limit) {
    if (kind.compare(0, prefix.size(), prefix) != 0)
        return -1;
    const std::string text = kind.substr(prefix.size());
    require(!text.empty() && text.find_first_not_of("0123456789") == std::string::npos, "invalid numeric kind " + kind);
    size_t parsed = 0;
    long value;
    try {
        value = std::stol(text, &parsed);
    } catch (...) {
        throw std::runtime_error("Invalid fixture: numeric kind out of range: " + kind);
    }
    require(parsed == text.size() && value >= 0 && value < limit, "numeric kind out of range: " + kind);
    return (int) value;
}
bool sameItem(const Inventory_t &item, int id) {
    return item.category_id == game_objects[id].category_id && item.sub_category_id == game_objects[id].sub_category_id;
}
Inventory_t makeItem(const std::string &kind, int count) {
    range(count, 1, 255, "item count");
    Inventory_t item{};
    inventoryItemCopyTo(WorldBuilder::itemId(kind), item);
    require(game_objects[item.id].name != nullptr, "item template is undefined");
    require(item.category_id != TV_NOTHING, "cannot place an empty object");
    require(count == 1 || inventoryItemStackable(item), "this object kind cannot form a stack");
    item.items_count = (uint8_t) count;
    return item;
}
} // namespace
void WorldBuilder::edit() {
    require(!frozen, "setup is closed after the first action or setup done");
    dirty = true;
}
int WorldBuilder::itemId(const std::string &kind) {
    int id = explicitId(kind, "item:", MAX_OBJECTS_IN_GAME);
    if (id >= 0)
        return id;
    struct Alias {
        const char *kind;
        const char *name;
        int category;
    };
    static const Alias aliases[] = {
        {"healing_potion", "Healing", TV_POTION1},
        {"cure_light_wounds_potion", "Cure Light Wounds", TV_POTION1},
        {"ration", "& Ration~ of Food", TV_FOOD},
        {"dagger", "& Dagger (Misericorde)", TV_SWORD},
        {"arrow", "& Arrow~", TV_ARROW},
        {"open_door", "& open door", TV_OPEN_DOOR},
        {"closed_door", "& closed door", TV_CLOSED_DOOR},
        {"up_stair", "an up staircase", TV_UP_STAIR},
        {"down_stair", "a down staircase", TV_DOWN_STAIR},
    };
    for (const auto &alias : aliases)
        if (kind == alias.kind) {
            for (int i = 0; i < MAX_OBJECTS_IN_GAME; ++i) {
                if (game_objects[i].category_id == alias.category && game_objects[i].name && alias.name == std::string(game_objects[i].name))
                    return i;
            }
            throw std::runtime_error("Fixture alias no longer matches production data: " + kind);
        }
    throw std::runtime_error("Invalid fixture: unknown item kind: " + kind);
}
int WorldBuilder::creatureId(const std::string &kind) {
    int id = explicitId(kind, "creature:", MON_MAX_CREATURES);
    if (id >= 0)
        return id;
    for (int i = 0; i < MON_MAX_CREATURES; ++i)
        if (creatures_list[i].name && slug(creatures_list[i].name) == kind)
            return i;
    throw std::runtime_error("Invalid fixture: unknown monster kind: " + kind);
}
int WorldBuilder::featureId(const std::string &kind) {
    if (kind == "floor" || kind == "corridor")
        return TILE_CORR_FLOOR;
    if (kind == "dark_floor")
        return TILE_DARK_FLOOR;
    if (kind == "light_floor")
        return TILE_LIGHT_FLOOR;
    if (kind == "blocked_floor")
        return TILE_BLOCKED_FLOOR;
    if (kind == "wall")
        return TILE_GRANITE_WALL;
    if (kind == "boundary")
        return TILE_BOUNDARY_WALL;
    throw std::runtime_error("Invalid fixture: unknown terrain: " + kind);
}
void WorldBuilder::seed(int value) {
    edit();
    range(value, 1, INT_MAX, "seed");
    seedsInitialize((uint32_t) value);
}
void WorldBuilder::player(const std::string &field, int value) {
    edit();
    if (field == "max_hp") {
        range(value, 1, SHRT_MAX, field);
        py.misc.max_hp = (int16_t) value;
        py.misc.current_hp = std::min(py.misc.current_hp, py.misc.max_hp);
    } else if (field == "hp") {
        range(value, 0, py.misc.max_hp, field);
        py.misc.current_hp = (int16_t) value;
    } else if (field == "gold") {
        range(value, 0, INT_MAX, field);
        py.misc.au = value;
    } else if (field == "level") {
        range(value, 1, PLAYER_MAX_LEVEL, field);
        py.misc.level = (uint16_t) value;
    } else if (field == "food") {
        range(value, 0, SHRT_MAX, field);
        py.flags.food = (int16_t) value;
    } else if (field == "poisoned") {
        range(value, 0, SHRT_MAX, field);
        py.flags.poisoned = (int16_t) value;
    } else if (field == "blind") {
        range(value, 0, SHRT_MAX, field);
        py.flags.blind = (int16_t) value;
    } else if (field == "confused") {
        range(value, 0, SHRT_MAX, field);
        py.flags.confused = (int16_t) value;
    } else if (field == "paralysis") {
        range(value, 0, SHRT_MAX, field);
        py.flags.paralysis = (int16_t) value;
    } else
        throw std::runtime_error("Invalid fixture: unknown player field: " + field);
}
int WorldBuilder::playerValue(const std::string &field) {
    if (field == "max_hp")
        return py.misc.max_hp;
    if (field == "hp")
        return py.misc.current_hp;
    if (field == "gold")
        return py.misc.au;
    if (field == "level")
        return py.misc.level;
    if (field == "food")
        return py.flags.food;
    if (field == "poisoned")
        return py.flags.poisoned;
    if (field == "blind")
        return py.flags.blind;
    if (field == "confused")
        return py.flags.confused;
    if (field == "paralysis")
        return py.flags.paralysis;
    throw std::runtime_error("Unknown player assertion field: " + field);
}
void WorldBuilder::position(int y, int x) {
    edit();
    Coord_t target = coordinate(y, x);
    auto &tile = dg.floor[y][x];
    require(tile.feature_id <= MAX_OPEN_SPACE && tile.creature_id <= 1, "player position is blocked or occupied");
    dg.floor[py.pos.y][py.pos.x].creature_id = 0;
    py.pos = target;
    tile.creature_id = 1;
}
void WorldBuilder::option(const std::string &name, int value) {
    edit();
    range(value, 0, 1, "option value");
    if (name == "roguelike")
        config::options::use_roguelike_keys = value != 0;
    else if (name == "random_monsters")
        random_monsters = value != 0;
    else if (name == "run_ignore_doors")
        config::options::run_ignore_doors = value != 0;
    else
        throw std::runtime_error("Invalid fixture: unknown option: " + name);
}
void WorldBuilder::inventory(const std::string &kind, int count, int identified) {
    edit();
    Inventory_t item = makeItem(kind, count);
    range(identified, 0, 1, "identified");
    if (identified)
        itemIdentifyAsStoreBought(item);
    require(item.category_id < TV_GOLD, "this object belongs on the floor, not in inventory");
    require((int) py.pack.weight + item.weight * count <= SHRT_MAX, "inventory weight exceeds storage range");
    require(inventoryCanCarryItemCount(item), "inventory is full");
    inventoryCarryItem(item);
}
void WorldBuilder::terrain(int y, int x, const std::string &feature, int lit) {
    edit();
    coordinate(y, x);
    range(lit, 0, 1, "lit");
    int id = featureId(feature);
    auto &tile = dg.floor[y][x];
    require(tile.creature_id == 0 || id <= MAX_OPEN_SPACE, "terrain would trap a creature");
    require(tile.treasure_id == 0, "change terrain before placing an object");
    tile.feature_id = (uint8_t) id;
    tile.permanent_light = lit != 0;
    tile.temporary_light = false;
}
void WorldBuilder::object(const std::string &kind, int y, int x, int count, int identified) {
    edit();
    coordinate(y, x);
    Inventory_t item = makeItem(kind, count);
    range(identified, 0, 1, "identified");
    if (identified)
        itemIdentifyAsStoreBought(item);
    auto &tile = dg.floor[y][x];
    require(tile.feature_id <= MAX_OPEN_SPACE && tile.treasure_id == 0, "object tile is blocked or already contains an object");
    bool blocked = item.category_id == TV_CLOSED_DOOR || item.category_id == TV_SECRET_DOOR || item.category_id == TV_RUBBLE;
    require(!blocked || tile.creature_id == 0, "blocking object cannot overlap a creature");
    require(game.treasure.current_id < LEVEL_MAX_OBJECTS, "floor object capacity exceeded");
    int id = popt();
    game.treasure.list[id] = item;
    tile.treasure_id = (uint8_t) id;
    tile.field_mark = true;
    if (blocked)
        tile.feature_id = TILE_BLOCKED_FLOOR;
}
void WorldBuilder::monster(const std::string &kind, int y, int x, int hp, int sleep) {
    edit();
    coordinate(y, x);
    range(hp, 1, SHRT_MAX, "monster hp");
    range(sleep, 0, SHRT_MAX, "monster sleep");
    int kind_id = creatureId(kind);
    auto &tile = dg.floor[y][x];
    require(tile.feature_id <= MAX_OPEN_SPACE && tile.creature_id == 0, "monster tile is blocked or occupied");
    require(creatures_list[kind_id].name != nullptr, "monster template is undefined");
    require(next_free_monster_id < MON_TOTAL_ALLOCATIONS, "monster capacity exceeded");
    require(monsterPlaceNew(Coord_t{y, x}, kind_id, false), "monster allocation failed");
    auto &monster = monsters[tile.creature_id];
    monster.hp = (int16_t) hp;
    monster.sleep_count = (int16_t) sleep;
}
int WorldBuilder::inventoryCount(const std::string &kind) {
    int id = itemId(kind), count = 0;
    for (int i = 0; i < py.pack.unique_items; ++i)
        if (sameItem(py.inventory[i], id))
            count += py.inventory[i].items_count;
    return count;
}
void WorldBuilder::validate() {
    range(dg.height, 3, MAX_HEIGHT, "dungeon height");
    range(dg.width, 3, MAX_WIDTH, "dungeon width");
    range(py.pack.unique_items, 0, PlayerEquipment::Wield, "inventory stack count");
    range(next_free_monster_id, config::monsters::MON_MIN_INDEX_ID, MON_TOTAL_ALLOCATIONS, "monster high-water mark");
    range(game.treasure.current_id, config::treasure::MIN_TREASURE_LIST_ID, LEVEL_MAX_OBJECTS, "object high-water mark");
    require(py.misc.max_hp > 0 && py.misc.current_hp >= 0 && py.misc.current_hp <= py.misc.max_hp, "invalid player health");
    int players = 0, weight = 0;
    for (int y = 0; y < dg.height; ++y)
        for (int x = 0; x < dg.width; ++x) {
            const auto &tile = dg.floor[y][x];
            require(tile.creature_id == 0 || tile.feature_id <= MAX_OPEN_SPACE ||
                        (tile.creature_id > 1 && tile.creature_id < next_free_monster_id &&
                         monsters[tile.creature_id].creature_id < MON_MAX_CREATURES &&
                         (creatures_list[monsters[tile.creature_id].creature_id].movement & config::monsters::move::CM_PHASE) != 0),
                    "creature is inside blocked terrain");
            if (tile.creature_id == 1) {
                ++players;
                require(y == py.pos.y && x == py.pos.x, "stale player tile reference");
            }
            if (tile.creature_id > 1) {
                require(tile.creature_id < next_free_monster_id, "invalid monster tile reference");
                const auto &monster = monsters[tile.creature_id];
                require(monster.pos.y == y && monster.pos.x == x, "stale monster tile reference");
            }
            require(tile.treasure_id == 0 || tile.treasure_id < game.treasure.current_id, "invalid object tile reference");
        }
    require(players == 1, "world must have exactly one player");
    for (int id = config::monsters::MON_MIN_INDEX_ID; id < next_free_monster_id; ++id) {
        const auto &monster = monsters[id];
        coordinate(monster.pos.y, monster.pos.x);
        require(dg.floor[monster.pos.y][monster.pos.x].creature_id == id, "unlinked monster record");
    }
    for (int id = config::treasure::MIN_TREASURE_LIST_ID; id < game.treasure.current_id; ++id) {
        int references = 0;
        for (int y = 0; y < dg.height; ++y)
            for (int x = 0; x < dg.width; ++x)
                references += dg.floor[y][x].treasure_id == id;
        require(references == 1, "floor object must have exactly one tile reference");
    }
    for (int i = 0; i < py.pack.unique_items; ++i) {
        require(py.inventory[i].items_count > 0, "empty inventory stack");
        weight += py.inventory[i].weight * py.inventory[i].items_count;
    }
    require(weight == py.pack.weight, "inventory weight does not match stacks");
}
bool WorldBuilder::freeze() {
    if (frozen)
        return false;
    frozen = true;
    if (!dirty)
        return false;
    validate();
    magicInitializeItemNames();
    return true;
}
