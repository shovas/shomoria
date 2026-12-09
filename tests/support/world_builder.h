// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "headers.h"

// Fixtures may change state only before execution. Production routines allocate
// and connect items/monsters so scenarios cannot create dangling tile references.
class WorldBuilder {
    bool frozen = false;
    bool dirty = false;
    bool random_monsters = true;
    void edit();

  public:
    void player(const std::string &field, int value);
    void position(int y, int x);
    void seed(int value);
    void option(const std::string &name, int value);
    void inventory(const std::string &kind, int count, int identified = 1);
    void terrain(int y, int x, const std::string &feature, int lit);
    void object(const std::string &kind, int y, int x, int count, int identified = 1);
    void monster(const std::string &kind, int y, int x, int hp, int sleep);
    bool freeze();
    bool randomMonsters() const {
        return random_monsters;
    }
    static int itemId(const std::string &kind);
    static int creatureId(const std::string &kind);
    static int featureId(const std::string &kind);
    static int inventoryCount(const std::string &kind);
    static int playerValue(const std::string &field);
    static void validate();
};
