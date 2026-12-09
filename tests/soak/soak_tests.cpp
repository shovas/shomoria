// SPDX-License-Identifier: GPL-3.0-or-later
#include "headers.h"
#include "check.h"
#include "fixed_clock.h"
#include "game_invariants.h"
#include "memory_terminal.h"
#include "world.h"
#include "world_builder.h"
#include <cstdint>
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

    void queueNextCommand() {
        switch (nextInt(16)) {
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
        seedsInitialize(seed);
        loadWorld("fixtures/corridor.txt");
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

        dg.current_level = 1;
        dg.game_turn = 100;
        generateCave();

        DungeonSession session;
        initializeDungeonSession(session);
        checkGameInvariants();

        int commands = 0;
        int level_changes = 0;
        while (commands < command_budget && !game.character_is_dead) {
            DungeonStep step = advanceDungeonSession(session, false);
            checkGameInvariants();
            if (step == DungeonStep::NeedsInput) {
                terminal.queueNextCommand();
                ++commands;
            } else if (step == DungeonStep::LevelChanged) {
                ++level_changes;
                if (dg.current_level > 10)
                    dg.current_level = 1;
                generateCave();
                initializeDungeonSession(session);
                checkGameInvariants();
            } else if (step == DungeonStep::Exited) {
                break;
            }
            if (py.misc.current_hp < 100 && !game.character_is_dead) {
                py.misc.current_hp = py.misc.max_hp;
            }
            if (py.flags.food < 1000) {
                py.flags.food = 5000;
            }
        }
        CHECK(commands >= 300);
        CHECK(level_changes >= 0);
        CHECK(dg.game_turn > 100);
        CHECK(terminal.totalPromptReplies() >= 0);
    } catch (...) {
        setTerminalBackend(previous);
        throw;
    }
    setTerminalBackend(previous);
}

void test(const std::string &name) {
    if (name == "warrior-1500") {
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
