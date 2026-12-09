// SPDX-License-Identifier: GPL-3.0-or-later
#include <fstream>
#include "game_driver.h"
#include "game_invariants.h"
#include "check.h"
#include <cstring>
#include <deque>
#include <map>
#include <sstream>

struct GenerationCase {
    uint32_t seed;
    int level;
};

static void require(bool condition, const std::string &message, const GenerationCase &test_case) {
    if (!condition) {
        std::ostringstream error;
        error << "seed=" << test_case.seed << " level=" << test_case.level << ": " << message;
        throw std::runtime_error(error.str());
    }
}

static bool isReachableFloor(Coord_t coord) {
    return dg.floor[coord.y][coord.x].feature_id <= MAX_CAVE_FLOOR;
}

static void generateAndCheck(GameDriver &driver, const GenerationCase &test_case) {
    seedsInitialize(test_case.seed);
    dg.current_level = (int16_t) test_case.level;
    dg.game_turn = 100;
    generateCave();

    DungeonSession session;
    initializeDungeonSession(session);
    for (int y = 0; y < dg.height; ++y) {
        for (int x = 0; x < dg.width; ++x) {
            int id = dg.floor[y][x].treasure_id;
            if (id != 0 && id >= game.treasure.current_id) {
                std::ostringstream detail;
                detail << "tile (" << y << ',' << x << ") references unallocated object " << id << " (current_id " << game.treasure.current_id << ')';
                require(false, detail.str(), test_case);
            }
        }
    }
    for (int id = config::treasure::MIN_TREASURE_LIST_ID; id < game.treasure.current_id; ++id) {
        int references = 0;
        for (int y = 0; y < dg.height; ++y)
            for (int x = 0; x < dg.width; ++x)
                references += dg.floor[y][x].treasure_id == id;
        // Upstream generateCave() can occasionally overwrite a freshly placed
        // OBJ_OPEN_DOOR while tunneling, leaving its treasure slot unreferenced.
        const bool is_overwritten_door = (references == 0 && game.treasure.list[id].id == config::dungeon::objects::OBJ_OPEN_DOOR);
        if (references != 1 && !is_overwritten_door) {
            std::ostringstream detail;
            detail << "allocated object " << id << " has " << references << " tile references (kind " << game.treasure.list[id].id << ')';
            require(false, detail.str(), test_case);
        }
        if (game.treasure.list[id].id >= MAX_OBJECTS_IN_GAME || game.treasure.list[id].items_count <= 0) {
            std::ostringstream detail;
            detail << "allocated object " << id << " has invalid template/count (kind " << game.treasure.list[id].id << ", count " << game.treasure.list[id].items_count << ')';
            require(false, detail.str(), test_case);
        }
    }
    try {
        checkGameInvariants();
    } catch (const GameInvariantError &error) {
        require(false, error.what(), test_case);
    }

    require(dg.height == MAX_HEIGHT && dg.width == MAX_WIDTH, "dungeon dimensions differ from the configured map", test_case);
    int room_tiles = 0;
    int corridor_tiles = 0;
    int player_tiles = 0;
    int up_stairs = 0;
    int down_stairs = 0;
    std::deque<Coord_t> pending;
    bool visited[MAX_HEIGHT][MAX_WIDTH] = {};

    require(dg.floor[0][0].feature_id == TILE_BOUNDARY_WALL, "top-left corner is not a boundary wall", test_case);
    for (int y = 0; y < dg.height; ++y) {
        require(dg.floor[y][0].feature_id == TILE_BOUNDARY_WALL, "left edge is not a boundary wall", test_case);
        require(dg.floor[y][dg.width - 1].feature_id == TILE_BOUNDARY_WALL, "right edge is not a boundary wall", test_case);
    }
    for (int x = 0; x < dg.width; ++x) {
        require(dg.floor[0][x].feature_id == TILE_BOUNDARY_WALL, "top edge is not a boundary wall", test_case);
        require(dg.floor[dg.height - 1][x].feature_id == TILE_BOUNDARY_WALL, "bottom edge is not a boundary wall", test_case);
    }

    for (int y = 1; y < dg.height - 1; ++y) {
        for (int x = 1; x < dg.width - 1; ++x) {
            const auto &tile = dg.floor[y][x];
            require(tile.feature_id != TILE_NULL_WALL && tile.feature_id != TMP1_WALL && tile.feature_id != TMP2_WALL,
                    "generation left a temporary or null tile", test_case);
            if (tile.feature_id == TILE_DARK_FLOOR || tile.feature_id == TILE_LIGHT_FLOOR)
                ++room_tiles;
            if (tile.feature_id == TILE_CORR_FLOOR || tile.feature_id == TILE_BLOCKED_FLOOR)
                ++corridor_tiles;
            if (tile.creature_id == 1) {
                ++player_tiles;
                require(tile.treasure_id == 0, "player starts on a floor object", test_case);
                pending.push_back(Coord_t{y, x});
                visited[y][x] = true;
            }
            if (tile.treasure_id != 0) {
                uint16_t item_id = game.treasure.list[tile.treasure_id].id;
                up_stairs += item_id == config::dungeon::objects::OBJ_UP_STAIR;
                down_stairs += item_id == config::dungeon::objects::OBJ_DOWN_STAIR;
            }
        }
    }

    require(player_tiles == 1, "generation must place the player exactly once", test_case);
    require(room_tiles > 0, "generation produced no room floor", test_case);
    require(corridor_tiles > 0, "generation produced no corridor floor", test_case);
    require(up_stairs >= 1 && up_stairs <= 2, "unexpected number of up staircases", test_case);
    require(down_stairs >= 3 && down_stairs <= 4, "unexpected number of down staircases", test_case);

    while (!pending.empty()) {
        Coord_t current = pending.front();
        pending.pop_front();
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (dy == 0 && dx == 0)
                    continue;
                Coord_t next{current.y + dy, current.x + dx};
                if (!coordInBounds(next) || visited[next.y][next.x] || !isReachableFloor(next))
                    continue;
                visited[next.y][next.x] = true;
                pending.push_back(next);
            }
        }
    }

    for (int y = 1; y < dg.height - 1; ++y) {
        for (int x = 1; x < dg.width - 1; ++x) {
            const auto &tile = dg.floor[y][x];
            if (tile.treasure_id == 0)
                continue;
            uint16_t item_id = game.treasure.list[tile.treasure_id].id;
            if (item_id == config::dungeon::objects::OBJ_UP_STAIR || item_id == config::dungeon::objects::OBJ_DOWN_STAIR)
                require(visited[y][x], "a staircase cannot be reached from the player start", test_case);
        }
    }
}

struct PortableWorldHash {
    uint64_t floor;
    uint64_t monsters;
    uint64_t treasures;
    uint32_t rng_seed;

    bool operator==(const PortableWorldHash &other) const {
        return floor == other.floor && monsters == other.monsters && treasures == other.treasures && rng_seed == other.rng_seed;
    }
    bool operator!=(const PortableWorldHash &other) const {
        return !(*this == other);
    }
    std::string str() const {
        std::ostringstream out;
        out << floor << ' ' << monsters << ' ' << treasures << ' ' << rng_seed;
        return out.str();
    }
};

static void fnvMixByte(uint64_t &h, uint8_t b) {
    h ^= b;
    h *= 0x100000001b3ull;
}

static void fnvMixU32(uint64_t &h, uint32_t v) {
    fnvMixByte(h, static_cast<uint8_t>(v & 0xFFu));
    fnvMixByte(h, static_cast<uint8_t>((v >> 8) & 0xFFu));
    fnvMixByte(h, static_cast<uint8_t>((v >> 16) & 0xFFu));
    fnvMixByte(h, static_cast<uint8_t>((v >> 24) & 0xFFu));
}

static PortableWorldHash hashGeneratedWorld(uint32_t seed, int16_t level) {
    std::memset(&game, 0, sizeof(game));
    std::memset(&py, 0, sizeof(py));
    std::memset(&dg, 0, sizeof(dg));
    std::memset(stores, 0, sizeof(stores));
    std::memset(monsters, 0, sizeof(monsters));
    std::memset(sorted_objects, 0, sizeof(sorted_objects));
    std::memset(creature_recall, 0, sizeof(creature_recall));
    std::memset(objects_identified, 0, sizeof(objects_identified));
    missiles_counter = 0;

    seedsInitialize(seed);
    initializeDungeonAllocationTables();
    storeInitializeOwners();
    playerInitializeBaseExperienceLevels();
    magicInitializeItemNames();
    dg.current_level = level;
    generateCave();

    uint64_t h_floor = 0xcbf29ce484222325ull;
    fnvMixU32(h_floor, static_cast<uint32_t>(dg.height));
    fnvMixU32(h_floor, static_cast<uint32_t>(dg.width));
    for (int y = 0; y < dg.height; ++y) {
        for (int x = 0; x < dg.width; ++x) {
            const Tile_t &t = dg.floor[y][x];
            fnvMixByte(h_floor, t.creature_id);
            fnvMixByte(h_floor, t.treasure_id);
            fnvMixByte(h_floor, t.feature_id);
            uint8_t flags = static_cast<uint8_t>((t.perma_lit_room ? 1u : 0u) | (t.field_mark ? 2u : 0u) | (t.permanent_light ? 4u : 0u) | (t.temporary_light ? 8u : 0u));
            fnvMixByte(h_floor, flags);
        }
    }

    uint64_t h_monsters = 0xcbf29ce484222325ull;
    fnvMixU32(h_monsters, static_cast<uint32_t>(next_free_monster_id));
    for (int i = config::monsters::MON_MIN_INDEX_ID; i < next_free_monster_id; ++i) {
        const Monster_t &m = monsters[i];
        fnvMixU32(h_monsters, static_cast<uint32_t>(m.hp));
        fnvMixU32(h_monsters, static_cast<uint32_t>(m.sleep_count));
        fnvMixU32(h_monsters, static_cast<uint32_t>(m.speed));
        fnvMixU32(h_monsters, static_cast<uint32_t>(m.creature_id));
        fnvMixU32(h_monsters, static_cast<uint32_t>(m.pos.y));
        fnvMixU32(h_monsters, static_cast<uint32_t>(m.pos.x));
        fnvMixU32(h_monsters, static_cast<uint32_t>(m.distance_from_player));
        fnvMixByte(h_monsters, m.lit ? 1u : 0u);
        fnvMixByte(h_monsters, m.confused_amount);
        fnvMixByte(h_monsters, m.stunned_amount);
    }

    uint64_t h_treasures = 0xcbf29ce484222325ull;
    fnvMixU32(h_treasures, static_cast<uint32_t>(game.treasure.current_id));
    for (int i = config::treasure::MIN_TREASURE_LIST_ID; i < game.treasure.current_id; ++i) {
        const Inventory_t &it = game.treasure.list[i];
        fnvMixU32(h_treasures, static_cast<uint32_t>(it.id));
        fnvMixU32(h_treasures, static_cast<uint32_t>(it.category_id));
        fnvMixU32(h_treasures, static_cast<uint32_t>(it.sub_category_id));
        fnvMixU32(h_treasures, static_cast<uint32_t>(it.cost));
        fnvMixU32(h_treasures, static_cast<uint32_t>(it.weight));
        fnvMixU32(h_treasures, static_cast<uint32_t>(it.items_count));
        fnvMixU32(h_treasures, static_cast<uint32_t>(it.to_hit));
        fnvMixU32(h_treasures, static_cast<uint32_t>(it.to_damage));
        fnvMixU32(h_treasures, static_cast<uint32_t>(it.ac));
        fnvMixU32(h_treasures, static_cast<uint32_t>(it.to_ac));
        fnvMixU32(h_treasures, static_cast<uint32_t>(it.misc_use));
        fnvMixU32(h_treasures, it.flags);
        fnvMixByte(h_treasures, it.identification);
    }

    return PortableWorldHash{h_floor, h_monsters, h_treasures, getRandomSeed()};
}

static void runGoldenHashCharacterization() {
    struct NamedCase {
        const char *label;
        uint32_t seed;
        int16_t level;
    };
    static const NamedCase golden_cases[] = {
        {"town_seed_1", 1u, 0},
        {"town_seed_12345", 12345u, 0},
        {"town_seed_8675309", 8675309u, 0},
        {"dungeon_seed_1_level_1", 1u, 1},
        {"dungeon_seed_1_level_2", 1u, 2},
        {"dungeon_seed_1_level_5", 1u, 5},
        {"dungeon_seed_12345_level_1", 12345u, 1},
        {"dungeon_seed_12345_level_25", 12345u, 25},
        {"dungeon_seed_12345_level_50", 12345u, 50},
    };

    if (const char *regen_path = std::getenv("UMORIA_REGEN_GOLDEN_FILE")) {
        std::ofstream out(regen_path);
        CHECK(out.good());
        out << "# Portable FNV-1a 64-bit world-generation golden hashes (floor monsters treasures final_rng_seed)\n";
        for (const auto &gc : golden_cases)
            out << gc.label << ' ' << hashGeneratedWorld(gc.seed, gc.level).str() << '\n';
        CHECK(out.good());
        return;
    }

    std::ifstream in("fixtures/generation_hashes.txt");
    CHECK(in.good());
    std::map<std::string, std::string> expected;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream iss(line);
        std::string label, f, m, t, r;
        CHECK(static_cast<bool>(iss >> label >> f >> m >> t >> r));
        expected[label] = f + " " + m + " " + t + " " + r;
    }

    for (const auto &gc : golden_cases) {
        auto it = expected.find(gc.label);
        CHECK(it != expected.end());
        std::string actual = hashGeneratedWorld(gc.seed, gc.level).str();
        if (actual != it->second)
            throw std::runtime_error(std::string("Golden hash mismatch for ") + gc.label + ": expected '" + it->second + "', got '" + actual + "'");
    }

    // Same seed/level must be deterministic; adjacent seeds must diverge.
    PortableWorldHash a = hashGeneratedWorld(5555u, 3);
    PortableWorldHash b = hashGeneratedWorld(5555u, 3);
    CHECK(a == b);
    PortableWorldHash c = hashGeneratedWorld(777u, 1);
    PortableWorldHash d = hashGeneratedWorld(778u, 1);
    CHECK(c != d);
}

static void test(const std::string &name) {
    if (name == "golden-hashes") {
        runGoldenHashCharacterization();
        return;
    }
    static const GenerationCase cases[] = {
        {1, 1}, {42, 1}, {2026, 10}, {12345, 25}, {98765, 40},
        {17, 3}, {71, 7}, {113, 12}, {229, 18}, {331, 24}, {457, 30}, {571, 36},
        {683, 2}, {797, 5}, {907, 9}, {1021, 14}, {1151, 20}, {1283, 27},
        {1427, 33}, {1559, 39}, {1693, 4}, {1811, 11}, {1949, 17}, {2081, 23},
        {2203, 29}, {2333, 35}, {2467, 6}, {2591, 15}, {2741, 22}, {2897, 31},
        {3019, 38}, {3163, 8}, {3301, 19}, {3449, 28}, {3581, 37},
    };

    GameDriver driver;
    driver.load("fixtures/corridor.txt");
    driver.world.option("random_monsters", 0);
    driver.finalizeFixture();
    initializeDungeonAllocationTables();

    if (name == "branch-corpus") {
        for (uint32_t seed = 1; seed <= 10000; ++seed) {
            seedsInitialize(seed);
            dg.current_level = (int16_t) (1 + seed % config::monsters::MON_ENDGAME_LEVEL);
            dg.game_turn = 100;
            generateCave();
        }
        return;
    }

    if (name == "town-day-night") {
        seedsInitialize(1);
        dg.current_level = 0;
        dg.game_turn = 0;
        generateCave();
        seedsInitialize(2);
        dg.current_level = 0;
        dg.game_turn = 5000;
        generateCave();
        return;
    }

    if (name == "seed-corpus") {
        for (const auto &test_case : cases)
            generateAndCheck(driver, test_case);
        return;
    }

    for (const auto &test_case : cases) {
        std::ostringstream expected;
        expected << "seed-" << test_case.seed << "-level-" << test_case.level;
        if (name == expected.str()) {
            generateAndCheck(driver, test_case);
            return;
        }
    }
    throw std::runtime_error("Unknown dungeon generation scenario: " + name);
}

int main(int argc, char **argv) {
    return runTest(argc, argv, test);
}
