// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "headers.h"
#include "check.h"
#include <memory>

// One scenario per process: this deliberately does not promise to reset statics.
inline void loadWorld(const char *filename) {
    dg.height = SCREEN_HEIGHT;
    dg.width = SCREEN_WIDTH;
    dg.current_level = 1;
    dg.game_turn = 100;
    dg.panel = Panel_t{};
    dg.panel.bottom = SCREEN_HEIGHT - 1;
    dg.panel.right = SCREEN_WIDTH - 1;
    dg.panel.row_prt = -1;
    dg.panel.col_prt = -13;
    for (auto &row : dg.floor) {
        for (auto &tile : row) {
            tile = Tile_t{};
            tile.feature_id = TILE_GRANITE_WALL;
            tile.permanent_light = true;
        }
    }
    std::unique_ptr<FILE, decltype(&fclose)> input(fopen(filename, "r"), fclose);
    CHECK(input != nullptr);
    char line[SCREEN_WIDTH + 2];
    int y = 7;
    bool found_player = false;
    while (fgets(line, sizeof(line), input.get()) != nullptr) {
        CHECK(y < SCREEN_HEIGHT - 1);
        int x = 20;
        for (const char *cursor = line; *cursor != '\0' && *cursor != '\n' && *cursor != '\r'; ++cursor) {
            char ch = *cursor;
            CHECK(x < SCREEN_WIDTH - 1);
            if (ch != '#' && ch != '.' && ch != '@')
                throw std::runtime_error("Invalid map: expected #, ., or @");
            if (ch == '.' || ch == '@')
                dg.floor[y][x].feature_id = TILE_CORR_FLOOR;
            if (ch == '@') {
                if (found_player)
                    throw std::runtime_error("Invalid map: exactly one @ is required");
                py.pos = Coord_t{y, x};
                dg.floor[y][x].creature_id = 1;
                found_player = true;
            }
            ++x;
        }
        ++y;
    }
    if (!found_player)
        throw std::runtime_error("Invalid map: exactly one @ is required");
    py.misc.level = 1;
    py.misc.current_hp = py.misc.max_hp = 20;
    py.misc.fos = 100;
    py.misc.chance_in_search = 0;
    for (int i = 0; i < 6; ++i)
        py.stats.current[i] = 10;
    game.treasure.current_id = config::treasure::MIN_TREASURE_LIST_ID;
    next_free_monster_id = config::monsters::MON_MIN_INDEX_ID;
    game.character_generated = true;
    config::options::run_print_self = true;
    config::options::find_bound = false;
    setRandomSeed(42);
}
