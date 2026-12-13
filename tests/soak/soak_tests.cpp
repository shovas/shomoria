// SPDX-License-Identifier: GPL-3.0-or-later
#include "headers.h"
#include "check.h"
#include "fixed_clock.h"
#include "game_driver.h"
#include "game_invariants.h"
#include "memory_terminal.h"
#include "world.h"
#include "world_builder.h"
#include <cstdint>
#include <utility>
#include <stdexcept>
#include <string>

namespace {

class SoakTerminal : public MemoryTerminal {
    uint32_t state;
    int prompt_replies = 0;

    uint32_t nextU32() {
        state = state * 1664525u + 1013904223u;
        return state;
    }

    int nextInt(int n) {
        return static_cast<int>((nextU32() >> 16) % static_cast<uint32_t>(n));
    }

    unsigned char randomDirection() {
        static const unsigned char dirs[8] = {'1', '2', '3', '4', '6', '7', '8', '9'};
        return dirs[nextInt(8)];
    }

  public:
    explicit SoakTerminal(uint32_t seed) : state(seed ? seed : 1u) {}

    int totalPromptReplies() const {
        return prompt_replies;
    }

    void queueNextCommand(int book, bool first_command) {
        if (book >= 0 && (first_command || nextInt(5) == 0) &&
            !py.flags.blind && !py.flags.confused && !playerNoLight() && py.misc.current_mana > 2) {
            for (int slot = 0; slot < py.pack.unique_items; ++slot) {
                if (py.inventory[slot].id == book) {
                    keys({py.misc.class_id == 1 ? 'm' : 'p', static_cast<char>('a' + slot), 'a'});
                    return;
                }
            }
        }
        switch (nextInt(17)) {
            case 0:
            case 1:
            case 2:
            case 3:
            case 4:
            case 5:
                keys(std::string(1, static_cast<char>(randomDirection())));
                break;
            case 6:
                keys(std::string(".") + static_cast<char>(randomDirection()));
                break;
            case 7:
                keys("s");
                break;
            case 8:
                keys(std::string("o") + static_cast<char>(randomDirection()));
                break;
            case 9:
                keys(std::string("c") + static_cast<char>(randomDirection()));
                break;
            case 10:
                keys(std::string("D") + static_cast<char>(randomDirection()));
                break;
            case 11:
                keys(std::string("T") + static_cast<char>(randomDirection()));
                break;
            case 12:
                keys(std::string("B") + static_cast<char>(randomDirection()));
                break;
            case 13:
                keys("i\x1b");
                break;
            case 14:
                keys(nextInt(2) == 0 ? ">" : "<");
                break;
            case 15:
                keys(nextInt(2) == 0 ? "e\x1b" : "C\x1b");
                break;
            default:
                keys("5");
                break;
        }
    }

    TerminalInput read(int timeout_ms) override {
        if (MemoryTerminal::inputReady())
            return MemoryTerminal::read(timeout_ms);
        if (timeout_ms >= 0)
            return {TerminalInputKind::Timeout};

        ++prompt_replies;
        std::string screen = screenText();
        std::string top = screen.substr(0, 80);

        if (screen.find("-more-") != std::string::npos || screen.find("--pause--") != std::string::npos)
            return {TerminalInputKind::Key, ' '};
        if (top.find("Do you really want to quit?") != std::string::npos || top.find("Confirm?") != std::string::npos ||
            top.find("[y/n]") != std::string::npos || top.find("Really") != std::string::npos)
            return {TerminalInputKind::Key, 'n'};
        if (top.find("Which direction?") != std::string::npos || top.find("Direction?") != std::string::npos)
            return {TerminalInputKind::Key, randomDirection()};
        if (top.find("Quantity") != std::string::npos || top.find("Rest for") != std::string::npos ||
            top.find("How many") != std::string::npos) {
            keys("\n");
            return {TerminalInputKind::Key, '2'};
        }
        if (top.find("Inscribe") != std::string::npos || top.find("Enter ") != std::string::npos)
            return {TerminalInputKind::Key, ESCAPE};
        if (top.find("which") != std::string::npos || top.find("Which") != std::string::npos ||
            top.find("a-") != std::string::npos || top.find("ESC") != std::string::npos ||
            screen.find("Press ? for help") != std::string::npos)
            return {TerminalInputKind::Key, nextInt(4) == 0 ? static_cast<unsigned char>('a') : static_cast<unsigned char>(ESCAPE)};

        return {TerminalInputKind::Key, ' '};
    }
};

void runSoak(uint32_t seed, uint8_t class_id, int command_budget) {
    SoakTerminal terminal(seed);
    TerminalBackend *previous = &terminalBackend();
    setTerminalBackend(&terminal);
    try {
        loadWorld("fixtures/corridor.txt");
        seedsInitialize(seed);
        initializeDungeonAllocationTables();
        storeInitializeOwners();
        playerInitializeBaseExperienceLevels();
        magicInitializeItemNames();

        py.misc.class_id = class_id;
        py.misc.level = 10;
        py.misc.max_hp = 500;
        py.misc.current_hp = 500;
        py.misc.mana = 100;
        py.misc.current_mana = 100;
        py.misc.weight = 150;
        py.misc.height = 70;
        py.misc.hit_die = 10;
        for (int s = 0; s < 6; ++s) {
            py.stats.max[s] = 16;
            py.stats.current[s] = 16;
            py.stats.used[s] = 16;
            py.stats.modified[s] = 16;
        }
        py.flags.food = 7500;
        config::options::use_roguelike_keys = false;

        WorldBuilder builder;
        builder.inventory("ration", 3, 1);
        builder.inventory("healing_potion", 3, 1);
        builder.inventory("dagger", 1, 1);

        const int book = class_id == 1 ? 318 : class_id == 2 ? 322 : -1;
        if (book >= 0) {
            Inventory_t item{};
            inventoryItemCopyTo(book, item);
            int slot = inventoryCarryItem(item);
            CHECK(slot >= 0 && slot < py.pack.unique_items);
            py.flags.spells_learnt = 1u;
        }

        dg.current_level = 1;
        dg.game_turn = 100;
        generateCave();
        dg.floor[py.pos.y][py.pos.x].permanent_light = true;

        DungeonSession session;
        initializeDungeonSession(session);
        checkGameInvariants();

        int commands = 0;
        int level_changes = 0;
        int turns = 0;
        bool command_pending = false;
        while (commands < command_budget && !game.character_is_dead) {
            DungeonStep step = advanceDungeonSession(session, false);
            checkGameInvariants();
            if (step == DungeonStep::NeedsInput) {
                CHECK(!command_pending);
                terminal.queueNextCommand(book, commands == 0);
                command_pending = true;
                continue;
            }
            if (step == DungeonStep::Exited)
                break;
            if (command_pending) {
                ++commands;
                command_pending = false;
            }
            if (step == DungeonStep::TurnCompleted)
                ++turns;
            if (step == DungeonStep::LevelChanged) {
                ++level_changes;
                if (dg.current_level > 10)
                    dg.current_level = 1;
                generateCave();
                initializeDungeonSession(session);
                checkGameInvariants();
            }
            if (py.misc.current_hp < 100 && !game.character_is_dead) {
                py.misc.current_hp = py.misc.max_hp;
            }
            if (py.flags.food < 1000) {
                py.flags.food = 5000;
            }
        }
        std::cout << "soak seed=" << seed << " commands=" << commands << " turns=" << turns
                  << " level_changes=" << level_changes << " prompt_replies=" << terminal.totalPromptReplies()
                  << " dead=" << game.character_is_dead << '\n';
        CHECK(commands == command_budget);
        CHECK(turns > 0);
        CHECK(!game.character_is_dead);
        if (book >= 0)
            CHECK(py.flags.spells_worked & 1u);
    } catch (...) {
        setTerminalBackend(previous);
        throw;
    }
    setTerminalBackend(previous);
}

void runStairCircuit() {
    GameDriver driver;
    driver.load("fixtures/corridor.txt");
    driver.world.inventory("ration", 3, 1);
    driver.finalizeFixture();
    seedsInitialize(2026);
    dg.current_level = 1;
    generateCave();
    DungeonSession session;
    initializeDungeonSession(session);
    driver.terminal.autoPaginate(true);

    const auto original_item = py.inventory[0];
    const int original_weight = py.pack.weight;
    const int start_turn = dg.game_turn;
    for (char command : std::string(">>><<<")) {
        checkGameInvariants();
        const bool down = command == '>';
        const int stair = down ? config::dungeon::objects::OBJ_DOWN_STAIR : config::dungeon::objects::OBJ_UP_STAIR;
        Coord_t destination{-1, -1};
        for (int y = 1; y < dg.height - 1 && destination.y < 0; ++y) {
            for (int x = 1; x < dg.width - 1; ++x) {
                const auto &tile = dg.floor[y][x];
                if (tile.creature_id == 0 && tile.treasure_id && game.treasure.list[tile.treasure_id].id == stair) {
                    destination = Coord_t{y, x};
                    break;
                }
            }
        }
        CHECK(destination.y >= 0);
        // Move a generated staircase to the player to isolate the transition.
        std::swap(dg.floor[py.pos.y][py.pos.x].treasure_id, dg.floor[destination.y][destination.x].treasure_id);

        session.random_monsters = false;
        const int expected_depth = dg.current_level + (down ? 1 : -1);
        driver.keys(std::string(1, command));
        CHECK(advanceDungeonSession(session, false) == DungeonStep::LevelChanged);
        CHECK(dg.current_level == expected_depth);
        checkGameInvariants();

        generateCave();
        initializeDungeonSession(session);
        checkGameInvariants();
        CHECK(py.pack.unique_items == 1 && py.inventory[0].id == original_item.id);
        CHECK(py.inventory[0].items_count == 3 && py.pack.weight == original_weight);
    }
    CHECK(dg.current_level == 1 && dg.game_turn == start_turn + 6);
}

void test(const std::string &name) {
    if (name == "stair-circuit") {
        runStairCircuit();
    } else if (name == "warrior-1500") {
        runSoak(101u, 0, 1500);
    } else if (name == "mage-1500") {
        runSoak(202u, 1, 1500);
    } else if (name == "priest-1500") {
        runSoak(303u, 2, 1500);
    } else if (name == "rogue-1500") {
        runSoak(404u, 3, 1500);
    } else {
        throw std::runtime_error("Unknown soak scenario: " + name);
    }
}

} // namespace

int main(int argc, char **argv) {
    return runTest(argc, argv, test);
}
