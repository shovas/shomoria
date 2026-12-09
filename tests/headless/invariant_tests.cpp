// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_driver.h"
#include "game_invariants.h"
#include "check.h"
#include <functional>

static void violation(const std::string &code, const std::function<void()> &operation) {
    bool caught = false;
    try {
        operation();
    } catch (const GameInvariantError &error) {
        caught = error.code == code;
    }
    CHECK(caught);
}
static void test(const std::string &name) {
    GameDriver driver;
    driver.load("fixtures/corridor.txt");
    driver.world.option("random_monsters", 0);
    if (name == "valid") {
        driver.world.inventory("ration", 2);
        driver.world.object("healing_potion", 8, 23, 1);
        driver.finalizeFixture();
        driver.enableInvariantChecks();
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        checkGameInvariants();
    } else if (name == "inventory-weight") {
        driver.world.inventory("ration", 2);
        driver.enableInvariantChecks();
        py.pack.weight++;
        violation("inventory_weight", [&] { driver.step(); });
    } else if (name == "player-reference") {
        dg.floor[8][22].creature_id = 1;
        violation("player_reference", [] { checkGameInvariants(); });
    } else if (name == "object-reference") {
        driver.world.object("ration", 8, 23, 1);
        dg.floor[8][24].treasure_id = dg.floor[8][23].treasure_id;
        violation("object_reference", [] { checkGameInvariants(); });
    } else if (name == "monster-reference") {
        driver.world.monster("giant_white_centipede", 8, 25, 10, 500);
        monsters[dg.floor[8][25].creature_id].pos.x = 26;
        violation("monster_reference", [] { checkGameInvariants(); });
    } else if (name == "inventory-gap") {
        inventoryItemCopyTo(WorldBuilder::itemId("ration"), py.inventory[5]);
        violation("inventory_gap", [] { checkGameInvariants(); });
    } else if (name == "equipment-weight") {
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[PlayerEquipment::Wield]);
        py.equipment_count = 1;
        py.pack.weight = py.inventory[PlayerEquipment::Wield].weight;
        checkGameInvariants();
    } else if (name == "phasing-monster") {
        int kind = -1;
        for (int i = 0; i < MON_MAX_CREATURES; ++i)
            if ((creatures_list[i].movement & config::monsters::move::CM_PHASE) != 0) {
                kind = i;
                break;
            }
        CHECK(kind >= 0);
        driver.world.monster("creature:" + std::to_string(kind), 8, 25, 10, 500);
        int id = dg.floor[8][25].creature_id;
        dg.floor[8][25].creature_id = 0;
        dg.floor[7][25].creature_id = (uint8_t) id;
        monsters[id].pos = Coord_t{7, 25};
        checkGameInvariants();
    } else
        throw std::runtime_error("Unknown invariant test: " + name);
}
int main(int argc, char **argv) {
    return runTest(argc, argv, test);
}
