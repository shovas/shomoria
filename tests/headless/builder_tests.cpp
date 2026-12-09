// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_driver.h"
#include "check.h"
#include <functional>

static void rejected(const std::function<void()> &operation, const std::string &reason) {
    bool failed = false;
    try {
        operation();
    } catch (const std::runtime_error &error) {
        failed = std::string(error.what()).find(reason) != std::string::npos;
    }
    CHECK(failed);
}
static void test(const std::string &name) {
    GameDriver driver;
    driver.load("fixtures/corridor.txt");
    if (name == "entities") {
        driver.world.inventory("healing_potion", 2);
        driver.world.inventory("ration", 3);
        int weight = game_objects[WorldBuilder::itemId("healing_potion")].weight * 2 + game_objects[WorldBuilder::itemId("ration")].weight * 3;
        CHECK(py.pack.weight == weight && py.pack.unique_items == 2);
        CHECK(WorldBuilder::inventoryCount("healing_potion") == 2);
        driver.world.object("closed_door", 8, 24, 1);
        int object_id = dg.floor[8][24].treasure_id;
        CHECK(object_id >= config::treasure::MIN_TREASURE_LIST_ID);
        CHECK(dg.floor[8][24].feature_id == TILE_BLOCKED_FLOOR);
        CHECK(game.treasure.list[object_id].category_id == TV_CLOSED_DOOR);
        driver.world.monster("giant_white_centipede", 8, 26, 9, 500);
        int id = dg.floor[8][26].creature_id;
        CHECK(id >= config::monsters::MON_MIN_INDEX_ID && id < next_free_monster_id);
        CHECK(monsters[id].pos.y == 8 && monsters[id].pos.x == 26 && monsters[id].hp == 9);
        driver.finalizeFixture();
        WorldBuilder::validate();
    } else if (name == "bounds") {
        rejected([&] { driver.world.position(-1, 0); }, "bounds");
        rejected([&] { driver.world.terrain(10000, 10000, "floor", 1); }, "bounds");
        rejected([&] { driver.world.player("hp", 21); }, "between");
        rejected([&] { driver.world.inventory("item:999999999999999999999", 1); }, "out of range");
        rejected([&] { driver.world.inventory("unknown_potion", 1); }, "unknown item");
        rejected([&] { driver.world.monster("unknown_monster", 8, 24, 2, 0); }, "unknown monster");
        rejected([&] { driver.world.inventory("dagger", 2); }, "cannot form a stack");
        rejected([&] { driver.world.inventory("closed_door", 1); }, "floor");
        CHECK(py.pack.unique_items == 0 && py.pack.weight == 0);
        CHECK(dg.floor[py.pos.y][py.pos.x].creature_id == 1);
        WorldBuilder::validate();
    } else if (name == "collisions") {
        auto player = py.pos;
        rejected([&] { driver.world.terrain(player.y, player.x, "wall", 1); }, "trap a creature");
        rejected([&] { driver.world.monster("giant_white_centipede", player.y, player.x, 10, 0); }, "occupied");
        rejected([&] { driver.world.object("closed_door", player.y, player.x, 1); }, "overlap");
        driver.world.object("ration", 8, 24, 1);
        int high_water = game.treasure.current_id;
        rejected([&] { driver.world.object("ration", 8, 24, 1); }, "already contains");
        CHECK(game.treasure.current_id == high_water);
        driver.world.monster("giant_white_centipede", 8, 25, 5, 0);
        int monsters_before = next_free_monster_id;
        rejected([&] { driver.world.monster("giant_white_centipede", 8, 25, 5, 0); }, "occupied");
        CHECK(next_free_monster_id == monsters_before);
        driver.world.position(8, 22);
        CHECK(dg.floor[player.y][player.x].creature_id == 0);
        CHECK(dg.floor[8][22].creature_id == 1);
        WorldBuilder::validate();
    } else if (name == "inventory-capacity") {
        for (int i = 0; i < PlayerEquipment::Wield; ++i)
            driver.world.inventory("dagger", 1);
        int weight = py.pack.weight;
        rejected([&] { driver.world.inventory("dagger", 1); }, "inventory is full");
        CHECK(py.pack.unique_items == PlayerEquipment::Wield && py.pack.weight == weight);
        WorldBuilder::validate();
    } else if (name == "weight-capacity") {
        for (int i = 0; i < 12; ++i)
            driver.world.inventory("ration", 255);
        int weight = py.pack.weight;
        rejected([&] { driver.world.inventory("ration", 255); }, "weight exceeds");
        CHECK(py.pack.weight == weight && py.pack.unique_items == 12);
        WorldBuilder::validate();
    } else if (name == "setup-phase") {
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        int hp = py.misc.current_hp;
        rejected([&] { driver.world.player("hp", 1); }, "setup is closed");
        CHECK(py.misc.current_hp == hp);
    } else if (name == "dangling-reference") {
        driver.world.monster("giant_white_centipede", 8, 24, 5, 0);
        dg.floor[8][24].creature_id = 0;
        rejected([&] { driver.finalizeFixture(); }, "unlinked monster");
    } else if (name == "field-catalog") {
        driver.world.player("max_hp", 120);
        driver.world.player("hp", 90);
        driver.world.player("gold", 1234);
        driver.world.player("level", 7);
        driver.world.player("food", 6000);
        driver.world.player("poisoned", 2);
        driver.world.player("blind", 3);
        driver.world.player("confused", 4);
        driver.world.player("paralysis", 5);
        const std::pair<const char *, int> player_values[] = {{"max_hp", 120}, {"hp", 90}, {"gold", 1234}, {"level", 7}, {"food", 6000},
                                                              {"poisoned", 2}, {"blind", 3}, {"confused", 4}, {"paralysis", 5}};
        for (const auto &value : player_values)
            CHECK(WorldBuilder::playerValue(value.first) == value.second);
        rejected([&] { driver.world.player("unknown", 0); }, "unknown player field");
        rejected([&] { (void) WorldBuilder::playerValue("unknown"); }, "Unknown player assertion field");

        const char *features[] = {"floor", "corridor", "dark_floor", "light_floor", "blocked_floor", "wall", "boundary"};
        for (size_t i = 0; i < sizeof(features) / sizeof(features[0]); ++i)
            driver.world.terrain(3, (int) i + 3, features[i], i % 2);
        rejected([&] { (void) WorldBuilder::featureId("unknown"); }, "unknown terrain");

        driver.world.option("roguelike", 1);
        driver.world.option("random_monsters", 0);
        driver.world.option("run_ignore_doors", 1);
        rejected([&] { driver.world.option("unknown", 0); }, "unknown option");

        const char *saved_creature_name = creatures_list[0].name;
        creatures_list[0].name = "Coverage Creature!";
        CHECK(WorldBuilder::creatureId("coverage_creature") == 0);
        creatures_list[0].name = saved_creature_name;

        std::vector<std::pair<int, const char *>> renamed_rations;
        for (int i = 0; i < MAX_OBJECTS_IN_GAME; ++i) {
            if (game_objects[i].category_id == TV_FOOD && game_objects[i].name != nullptr && std::strcmp(game_objects[i].name, "& Ration~ of Food") == 0) {
                renamed_rations.emplace_back(i, game_objects[i].name);
                game_objects[i].name = "temporarily renamed ration";
            }
        }
        CHECK(!renamed_rations.empty());
        rejected([&] { (void) WorldBuilder::itemId("ration"); }, "Fixture alias no longer matches");
        for (const auto &entry : renamed_rations)
            game_objects[entry.first].name = entry.second;
    } else
        throw std::runtime_error("Unknown builder scenario: " + name);
}
int main(int argc, char **argv) {
    return runTest(argc, argv, test);
}
