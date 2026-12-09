// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "headers.h"
#include "memory_terminal.h"
#include "world_builder.h"
#include <vector>

struct GameSnapshot {
    Coord_t player;
    int turn;
    int hp;
    int gold;
    bool running;
    bool dead;
    bool saved;
    std::vector<std::string> messages;
    std::vector<Inventory_t> inventory;
    std::vector<Tile_t> tiles;
};

// A driver owns one scenario per process; hidden gameplay statics still exist.
class GameDriver {
    DungeonSession session;
    bool initialized = false;
    bool exited = false;
    bool invariant_checks = false;
    TerminalBackend *previous;

  public:
    MemoryTerminal terminal;
    WorldBuilder world;
    explicit GameDriver(bool color = true);
    ~GameDriver();
    GameDriver(const GameDriver &) = delete;
    GameDriver &operator=(const GameDriver &) = delete;
    void load(const std::string &fixture);
    void finalizeFixture();
    void enableInvariantChecks();
    void keys(const std::string &bytes);
    void run(int direction);
    void scheduleInterrupt(int after_turns);
    DungeonStep step();
    /// Queue `action` (default `"5"` to rest one turn) surrounded by `--More--`-flushing spaces, then step.
    DungeonStep stepTurn(const std::string &action = "5", int flush_spaces = 6);
    DungeonStep advance(int max_steps, bool until_stopped = false);
    GameSnapshot snapshot() const;
    std::string stateJson() const;
    void writeArtifacts(const std::string &prefix) const;
};
const char *stepName(DungeonStep result);
