// SPDX-License-Identifier: GPL-3.0-or-later
#include "gameplay_common.h"

bool runMovementScenario(GameDriver &driver, const std::string &name, Coord_t start) {
    (void) driver;
    (void) start;
    if (name == "movement-light-door-and-run") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int door_id = popt();
        inventoryItemCopyTo(config::dungeon::objects::OBJ_CLOSED_DOOR, game.treasure.list[door_id]);
        auto &door = dg.floor[start.y][start.x + 2];
        door.treasure_id = (uint8_t) door_id;
        door.feature_id = TILE_BLOCKED_FLOOR;
        door.field_mark = false;
        door.temporary_light = false;
        door.permanent_light = false;

        // Carry a lit torch so movement updates nearby field marks.
        int torch_id = -1;
        for (int i = 0; i < MAX_OBJECTS_IN_GAME; ++i)
            if (game_objects[i].category_id == TV_LIGHT) {
                torch_id = i;
                break;
            }
        CHECK(torch_id >= 0);
        auto &torch = py.inventory[PlayerEquipment::Light];
        inventoryItemCopyTo(torch_id, torch);
        torch.misc_use = 100;
        py.equipment_count = 1;
        py.pack.weight += torch.weight;
        py.carrying_light = true;

        // A normal step lights the neighbouring visible door tile.
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.x == start.x + 1);
        CHECK(door.field_mark);
        CHECK(py.temporary_light_only);

        // Running east (without printing the player) clears that light mode.
        door.treasure_id = 0;
        door.feature_id = TILE_CORR_FLOOR;
        door.field_mark = false;
        const bool print_self = config::options::run_print_self;
        config::options::run_print_self = false;
        driver.run(6);
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.x == start.x + 2);
        CHECK(!py.temporary_light_only);
        config::options::run_print_self = print_self;
        return true;
    }
    if (name == "game-door-jam-nondoor") {
        driver.world.object("ration", start.y, start.x + 1, 1);
        driver.world.option("random_monsters", 0);
        config::options::use_roguelike_keys = true;
        driver.keys("S6");
        DungeonStep result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(messageContains(driver, "That isn't a door!"));
        config::options::use_roguelike_keys = false;
        return true;
    }
    if (name == "game-no-pickup-directions") {
        const char directions[] = {'1', '2', '3', '4', '6', '7', '8', '9'};
        for (char direction : directions) {
            driver.keys(std::string("-") + direction);
            DungeonStep result = driver.step();
            CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        }
        driver.keys(std::string("-\x1b"));
        DungeonStep result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        driver.keys(std::string("#3") + CTRL_KEY('P') + " ");
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        driver.keys(std::string("#123") + CTRL_KEY('H') + "4" + CTRL_KEY('P') + " ");
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        driver.keys(std::string("#9999") + CTRL_KEY('P') + " ");
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        driver.keys(std::string("#0") + CTRL_KEY('P') + " ");
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        driver.keys("#2Q");
        result = driver.step();
        CHECK(result == DungeonStep::ActionCompleted);
        CHECK(game.last_command == ' ');
        CHECK(messageContains(driver, "Invalid command with a count."));
        config::options::use_roguelike_keys = true;
        driver.keys("2Q");
        result = driver.step();
        CHECK(result == DungeonStep::ActionCompleted);
        CHECK(game.last_command == ' ');
        CHECK(messageContains(driver, "Invalid command with a count."));
        config::options::use_roguelike_keys = false;
        driver.keys("^a");
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(game.last_command == CTRL_KEY('A'));
        driver.keys("^1");
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(game.last_command == ' ');
        driver.keys(std::string("^") + ESCAPE);
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(game.last_command == ' ');
        const char run_commands[] = {'B', 'J', 'N', 'H', 'L', 'Y', 'K', 'U'};
        config::options::use_roguelike_keys = true;
        for (char command : run_commands) {
            driver.keys(std::string(1, command));
            result = driver.step();
            CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
            CHECK(game.last_command == command);
            playerEndRunning();
        }
        config::options::use_roguelike_keys = false;
        int previous_direction = py.prev_dir;
        py.prev_dir = 0;
        driver.keys(std::string("T") + ESCAPE);
        result = driver.step();
        CHECK(result == DungeonStep::ActionCompleted);
        py.prev_dir = previous_direction;
        struct FreeCommandCase {
            std::string input;
            char command;
        };
        const FreeCommandCase free_commands[] = {{"M ", 'M'}, {"S", '#'}, {"/!", '/'}, {"b", 'P'}, {"F", 'F'}, {"E", 'E'}, {"G", 'G'}, {"CcNew Name\n", 'C'},
                                                  {"q", 'q'}, {"r", 'r'}, {"a", 'z'}, {"p", 'p'}, {"m", 'm'}};
        for (const auto &input : free_commands) {
            driver.keys(input.input);
            result = driver.step();
            CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
            if (game.last_command != input.command)
                throw std::runtime_error("Expected dispatched command " + std::to_string((int) input.command) + ", got " + std::to_string((int) game.last_command));
        }
        auto set_book = [&](int object_id) {
            inventoryItemCopyTo(object_id, py.inventory[0]);
            py.pack.unique_items = 1;
            py.pack.weight = py.inventory[0].weight * py.inventory[0].items_count;
        };
        set_book(322);
        py.misc.class_id = 1;
        driver.keys("b a");
        result = driver.step();
        CHECK(result == DungeonStep::ActionCompleted);
        CHECK(messageContains(driver, "You do not understand the language."));
        set_book(318);
        py.misc.class_id = 2;
        driver.keys("b a");
        result = driver.step();
        CHECK(result == DungeonStep::ActionCompleted);
        CHECK(messageContains(driver, "You do not understand the language."));
        py.misc.class_id = 1;
        driver.keys("b a ");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        set_book(322);
        py.misc.class_id = 2;
        driver.keys("b a ");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        set_book(318);
        py.misc.class_id = 0;
        driver.keys("b a");
        result = driver.step();
        CHECK(result == DungeonStep::ActionCompleted);
        CHECK(messageContains(driver, "You do not understand the language."));
        inventoryItemCopyTo(config::dungeon::objects::OBJ_NOTHING, py.inventory[0]);
        py.pack.unique_items = 0;
        py.pack.weight = 0;
        config::options::use_roguelike_keys = true;
        const FreeCommandCase itemless_commands[] = {{"c6", 'c'}, {"d", 'd'}, {"e", 'e'}, {"t", 't'}, {"i", 'i'}, {"S6", 'S'},
                                                      {"x5", 'x'}, {"o6", 'o'}, {"w", 'w'}, {"X", 'X'}, {"T", 'T'}, {"Z", 'Z'}};
        for (const auto &input : itemless_commands) {
            driver.keys(input.input);
            result = driver.step();
            CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
            if (game.last_command != input.command)
                throw std::runtime_error("Expected dispatched command " + std::to_string((int) input.command) + ", got " + std::to_string((int) game.last_command));
        }
        playerSearchOff();
        driver.keys("2L");
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(py.running_tracker != 0);
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(py.running_tracker == 0);
        config::options::use_roguelike_keys = false;
        const FreeCommandCase additional_commands[] = {{"V ", 'V'}, {"R1\n", 'R'}, {"s", 's'}, {"v  ", 'v'}};
        for (const auto &input : additional_commands) {
            driver.keys(input.input);
            result = driver.step();
            CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
            CHECK(game.last_command == input.command);
            playerRestOff();
            while (driver.terminal.inputReady())
                (void) driver.terminal.read(0);
        }
        const char tunnel_directions[] = {'1', '2', '3', '4', '6', '7', '8', '9'};
        for (char direction : tunnel_directions) {
            driver.keys(std::string("T") + direction);
            result = driver.step();
            CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        }
        py.misc.max_hp = 100;
        py.misc.current_hp = 99;
        py.misc.current_hp_fraction = 65500;
        py.misc.mana = 100;
        py.misc.current_mana = 99;
        py.misc.current_mana_fraction = 65500;
        py.flags.regenerate_hp = true;
        py.flags.food = 7500;
        py.flags.food_digested = 0;
        py.flags.speed = 0;
        py.flags.poisoned = 0;
        py.flags.status = 0;
        driver.keys("6");
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(py.misc.current_hp == py.misc.max_hp && py.misc.current_hp_fraction == 0);
        CHECK(py.misc.current_mana == py.misc.mana && py.misc.current_mana_fraction == 0);
        py.flags.regenerate_hp = false;
        driver.keys(std::string(1, CTRL_KEY('V')) + std::string(30, ' '));
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(game.last_command == CTRL_KEY('V'));
        while (driver.terminal.inputReady())
            (void) driver.terminal.read(0);
        dg.height = 44;
        dg.width = 132;
        dg.panel.max_rows = 2;
        dg.panel.max_cols = 2;
        dg.panel.row = 0;
        dg.panel.col = 0;
        drawDungeonPanel();
        driver.keys(std::string("L26") + std::string(4, ESCAPE));
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(game.last_command == 'W');
        while (driver.terminal.inputReady())
            (void) driver.terminal.read(0);
        driver.keys(std::string("L44") + std::string(4, ESCAPE));
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(messageContains(driver, "You've gone past the end of your map."));
        while (driver.terminal.inputReady())
            (void) driver.terminal.read(0);
        game.total_winner = true;
        driver.keys(std::string(1, CTRL_KEY('X')) + std::string(10, ' '));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        while (driver.terminal.inputReady())
            (void) driver.terminal.read(0);
        CHECK(messageContains(driver, "Total Winner"));
        config::options::use_roguelike_keys = true;
        driver.keys(std::string(1, CTRL_KEY('X')) + std::string(10, ' '));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        while (driver.terminal.inputReady())
            (void) driver.terminal.read(0);
        config::options::use_roguelike_keys = false;
        game.total_winner = false;
        std::string saved_save_path = config::files::save_game;
        config::files::save_game = "missing-save-directory/command-save.sav";
        driver.keys(std::string(1, CTRL_KEY('X')) + std::string(10, ' ') + ESCAPE);
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        while (driver.terminal.inputReady())
            (void) driver.terminal.read(0);
        CHECK(messageContains(driver, "Saving game..."));
        config::files::save_game = saved_save_path;
        config::options::use_roguelike_keys = true;
        driver.keys(".");
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        driver.keys("3.");
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        playerRestOff();
        game.command_count = 0;
        config::options::use_roguelike_keys = false;
        driver.keys(std::string("?") + std::string(100, ' '));
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(game.last_command == '?');
        while (driver.terminal.inputReady())
            (void) driver.terminal.read(0);
        config::options::use_roguelike_keys = true;
        driver.keys(std::string("?") + std::string(100, ' '));
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(game.last_command == '?');
        return true;
    }
    if (name == "player-door-actions") {
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:368", target.y, target.x, 1);
        uint8_t door_id = dg.floor[target.y][target.x].treasure_id;
        CHECK(door_id != 0 && game.treasure.list[door_id].category_id == TV_CLOSED_DOOR);
        driver.keys("6");
        playerOpenClosedObject();
        CHECK(game.treasure.list[door_id].category_id == TV_OPEN_DOOR);
        CHECK(dg.floor[target.y][target.x].feature_id == TILE_CORR_FLOOR);
        driver.keys("6");
        playerCloseDoor();
        CHECK(game.treasure.list[door_id].category_id == TV_CLOSED_DOOR);
        CHECK(dg.floor[target.y][target.x].feature_id == TILE_BLOCKED_FLOOR);

        game.treasure.list[door_id].misc_use = -1;
        driver.keys("6 ");
        playerOpenClosedObject();
        CHECK(game.treasure.list[door_id].category_id == TV_CLOSED_DOOR);
        py.flags.confused = 1;
        game.treasure.list[door_id].misc_use = 2;
        driver.keys("6 ");
        playerOpenClosedObject();
        CHECK(game.treasure.list[door_id].category_id == TV_CLOSED_DOOR);
        py.flags.confused = 0;

        game.treasure.list[door_id].misc_use = 1;
        py.misc.disarm = 1000;
        py.misc.level = 20;
        driver.keys("6" + std::string(10, ' '));
        playerOpenClosedObject();
        CHECK(game.treasure.list[door_id].category_id == TV_OPEN_DOOR);
        CHECK(messageContains(driver, "picked the lock"));

        inventoryItemCopyTo(config::dungeon::objects::OBJ_CLOSED_DOOR, game.treasure.list[door_id]);
        game.treasure.list[door_id].misc_use = 100;
        dg.floor[target.y][target.x].feature_id = TILE_BLOCKED_FLOOR;
        py.misc.disarm = 0;
        driver.keys("6" + std::string(10, ' '));
        playerOpenClosedObject();
        CHECK(game.treasure.list[door_id].category_id == TV_CLOSED_DOOR);

        inventoryItemCopyTo(config::dungeon::objects::OBJ_OPEN_DOOR, game.treasure.list[door_id]);
        game.treasure.list[door_id].misc_use = 1;
        dg.floor[target.y][target.x].feature_id = TILE_CORR_FLOOR;
        driver.keys("6          ");
        playerCloseDoor();
        CHECK(game.treasure.list[door_id].category_id == TV_OPEN_DOOR);
        dg.floor[target.y][target.x].treasure_id = 0;
        driver.keys("6          ");
        playerOpenClosedObject();
        driver.keys("6          ");
        playerCloseDoor();
        inventoryItemCopyTo(WorldBuilder::itemId("ration"), game.treasure.list[door_id]);
        dg.floor[target.y][target.x].treasure_id = door_id;
        driver.keys("6          ");
        playerOpenClosedObject();
        driver.keys("6          ");
        playerCloseDoor();
        dg.floor[target.y][target.x].treasure_id = 0;
        driver.keys(std::string(1, ESCAPE));
        playerOpenClosedObject();
        driver.keys(std::string(1, ESCAPE));
        playerCloseDoor();

        inventoryItemCopyTo(config::dungeon::objects::OBJ_CLOSED_DOOR, game.treasure.list[door_id]);
        game.treasure.list[door_id].misc_use = 100;
        dg.floor[target.y][target.x].treasure_id = door_id;
        dg.floor[target.y][target.x].feature_id = TILE_BLOCKED_FLOOR;
        py.stats.used[PlayerAttr::A_STR] = 3;
        py.stats.used[PlayerAttr::A_DEX] = 149;
        py.misc.weight = 0;
        game.command_count = 1;
        setRandomSeed(1);
        driver.keys("6");
        playerBash();
        CHECK(game.treasure.list[door_id].category_id == TV_CLOSED_DOOR);
        CHECK(!messageContains(driver, "The door holds firm."));
        game.command_count = 0;
        return true;
    }
    if (name == "player-tunnel-rubble") {
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:396", target.y, target.x, 1);
        CHECK(dg.floor[target.y][target.x].treasure_id != 0);
        Inventory_t &weapon = py.inventory[PlayerEquipment::Wield];
        weapon.category_id = TV_HAFTED;
        weapon.weight = 1000;
        weapon.damage = {1, 1};
        py.stats.used[PlayerAttr::A_STR] = 3;
        py.weapon_is_heavy = true;
        setRandomSeed(1);
        playerTunnel(6);
        CHECK(dg.floor[target.y][target.x].treasure_id != 0);
        CHECK(messageContains(driver, "You dig in the rubble."));
        weapon.flags |= config::treasure::flags::TR_TUNNEL;
        weapon.misc_use = 100;
        py.weapon_is_heavy = true;
        dg.floor[target.y][target.x].field_mark = true;
        uint32_t seed = 1;
        for (;; ++seed) {
            setRandomSeed(seed);
            (void) randomNumber(180);
            if (randomNumber(10) == 1)
                break;
        }
        setRandomSeed(seed);
        driver.keys(std::string(4, ' '));
        playerTunnel(6);
        uint8_t found_id = dg.floor[target.y][target.x].treasure_id;
        CHECK(found_id == 0 || game.treasure.list[found_id].category_id != TV_RUBBLE);
        CHECK(messageContains(driver, "You have removed the rubble."));
        CHECK(messageContains(driver, "You have found something!"));
        (void) dungeonDeleteObject(target);
        driver.world.object("item:396", target.y, target.x, 1);
        dg.floor[target.y][target.x].field_mark = false;
        dg.floor[target.y][target.x].permanent_light = false;
        dg.floor[target.y][target.x].temporary_light = false;
        seed = 1;
        for (;; ++seed) {
            setRandomSeed(seed);
            (void) randomNumber(180);
            if (randomNumber(10) == 1)
                break;
        }
        setRandomSeed(seed);
        driver.keys(std::string(4, ' '));
        playerTunnel(6);
        return true;
    }
    if (name == "player-disarm-traps") {
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:378", target.y, target.x, 1);
        py.misc.disarm = 1000;
        py.misc.level = 20;
        driver.keys("6   ");
        playerDisarmTrap();
        CHECK(dg.floor[target.y][target.x].treasure_id == 0);
        CHECK(py.pos.y == target.y && py.pos.x == target.x);
        CHECK(messageContains(driver, "You have disarmed the trap."));

        driver.keys("6   ");
        playerDisarmTrap();
        CHECK(game.player_free_turn);
        CHECK(messageContains(driver, "I do not see anything to disarm there."));

        Coord_t chest_pos{py.pos.y, py.pos.x + 1};
        driver.world.object("item:326", chest_pos.y, chest_pos.x, 1, 0);
        Inventory_t &chest = game.treasure.list[dg.floor[chest_pos.y][chest_pos.x].treasure_id];
        chest.identification |= config::identification::ID_KNOWN2;
        chest.flags = config::treasure::chests::CH_LOCKED | config::treasure::chests::CH_TRAPPED;
        driver.keys("6   ");
        playerDisarmTrap();
        CHECK((chest.flags & config::treasure::chests::CH_TRAPPED) == 0u);
        CHECK(chest.special_name_id == SpecialNameIds::SN_LOCKED);
        CHECK(messageContains(driver, "You have disarmed the chest."));

        chest.flags = 0;
        dg.floor[py.pos.y][py.pos.x].temporary_light = false;
        dg.floor[py.pos.y][py.pos.x].permanent_light = false;
        driver.keys("6   ");
        playerDisarmTrap();
        CHECK(game.player_free_turn);
        CHECK(messageContains(driver, "The chest was not trapped."));
        return true;
    }
    if (name == "player-disarm-blocked") {
        Coord_t target{start.y, start.x + 1};
        int monster_id = addCombatant(driver, "giant_white_centipede", 100, 500);
        CHECK(monster_id > 1);
        driver.world.object("item:378", target.y, target.x, 1);
        driver.keys("6   ");
        playerDisarmTrap();
        CHECK(dg.floor[target.y][target.x].creature_id == monster_id);

        (void) dungeonDeleteObject(target);
        driver.world.object("item:326", target.y, target.x, 1, 0);
        driver.keys("6   ");
        playerDisarmTrap();

        (void) dungeonDeleteObject(target);
        driver.world.object("item:" + std::to_string(WorldBuilder::itemId("ration")), target.y, target.x, 1);
        dg.floor[target.y][target.x].creature_id = (uint8_t) monster_id;
        CHECK(game.treasure.list[dg.floor[target.y][target.x].treasure_id].category_id != TV_VIS_TRAP &&
              game.treasure.list[dg.floor[target.y][target.x].treasure_id].category_id != TV_CHEST);
        driver.keys("6   ");
        playerDisarmTrap();

        (void) dungeonDeleteObject(target);
        driver.keys("6   ");
        playerDisarmTrap();
        CHECK(dg.floor[target.y][target.x].creature_id == monster_id);
        return true;
    }
    if (name == "player-disarm-floor-roll" || name == "player-disarm-chest-roll") {
        Coord_t target{start.y, start.x + 1};
        bool chest_case = name == "player-disarm-chest-roll";
        driver.world.object(chest_case ? "item:326" : "item:378", target.y, target.x, 1, 0);
        Inventory_t &item = game.treasure.list[dg.floor[target.y][target.x].treasure_id];
        if (chest_case) {
            item.identification |= config::identification::ID_KNOWN2;
            item.flags = config::treasure::chests::CH_TRAPPED;
        }
        item.depth_first_found = UINT8_MAX;
        py.misc.disarm = 0;
        py.stats.used[PlayerAttr::A_DEX] = 94;
        dg.floor[start.y][start.x].temporary_light = true;
        int total = (py.misc.disarm + 2) * playerDisarmAdjustment() +
                    playerStatAdjustmentWisdomIntelligence(PlayerAttr::A_INT) +
                    class_level_adj[py.misc.class_id][PlayerClassLevelAdj::DISARM] * py.misc.level / 3;
        CHECK(total > 5 && total < 155);
        uint32_t seed = 1;
        for (;; ++seed) {
            setRandomSeed(seed);
            if (randomNumber(100) >= total + 100 - item.depth_first_found && randomNumber(total) <= 5)
                break;
        }
        setRandomSeed(seed);
        driver.keys("6" + std::string(5, ' '));
        playerDisarmTrap();
        if (!chest_case) {
            CHECK(messageContains(driver, "You set the trap off!"));
        }
        return true;
    }
    if (name == "player-search-edges") {
        Coord_t chest_pos{start.y, start.x + 1};
        driver.world.object("item:326", chest_pos.y, chest_pos.x, 1, 0);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        uint8_t chest_id = dg.floor[chest_pos.y][chest_pos.x].treasure_id;
        game.treasure.list[chest_id].flags = config::treasure::chests::CH_TRAPPED | config::treasure::chests::CH_POISON;
        dg.floor[start.y][start.x].temporary_light = true;
        playerSearch(start, 1000);
        CHECK(messageContains(driver, "discovered a trap on the chest"));
        playerSearch(start, 1000);
        CHECK(messageContains(driver, "The chest is trapped"));
        game.treasure.list[chest_id].flags = 0;
        driver.keys(std::string(10, ' ') + "6");
        playerOpenClosedObject();
        return true;
    }
    if (name == "player-search-trap") {
        int trap_template = 0;
        while (trap_template < MAX_OBJECTS_IN_GAME && game_objects[trap_template].category_id != TV_INVIS_TRAP)
            ++trap_template;
        CHECK(trap_template < MAX_OBJECTS_IN_GAME);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:" + std::to_string(trap_template), target.y, target.x, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        dg.floor[start.y][start.x].temporary_light = true;
        playerSearch(start, 1000);
        CHECK(messageContains(driver, "You have found"));
        CHECK(game.treasure.list[dg.floor[target.y][target.x].treasure_id].category_id == TV_VIS_TRAP);
        py.flags.confused = py.flags.blind = py.flags.image = 1;
        playerSearch(start, 1000);
        py.flags.confused = py.flags.blind = py.flags.image = 0;
        dg.floor[start.y][start.x].temporary_light = false;
        dg.floor[start.y][start.x].permanent_light = false;
        playerSearch(start, 1000);
        return true;
    }
    if (name == "player-open-chest-lock" || name == "player-open-chest-confused" || name == "player-open-chest-fail") {
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:326", target.y, target.x, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        uint8_t chest_id = dg.floor[target.y][target.x].treasure_id;
        Inventory_t &chest = game.treasure.list[chest_id];
        chest.flags = config::treasure::chests::CH_LOCKED;
        chest.depth_first_found = 1;
        if (name == "player-open-chest-confused") {
            py.flags.confused = 1;
            driver.keys("6 ");
            playerOpenClosedObject();
            CHECK((chest.flags & config::treasure::chests::CH_LOCKED) != 0u);
            CHECK(messageContains(driver, "too confused to pick the lock"));
        } else if (name == "player-open-chest-fail") {
            chest.depth_first_found = 255;
            py.misc.disarm = 0;
            driver.keys("6");
            playerOpenClosedObject();
            CHECK((chest.flags & config::treasure::chests::CH_LOCKED) != 0u);
            CHECK(messageContains(driver, "failed to pick the lock"));
        } else {
            py.misc.disarm = 1000;
            py.misc.level = 20;
            driver.keys("6");
            playerOpenClosedObject();
            CHECK((chest.flags & config::treasure::chests::CH_LOCKED) == 0u);
            CHECK(messageContains(driver, "picked the lock"));
        }
        return true;
    }
    if (name == "player-object-blocked") {
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:326", target.y, target.x, 1);
        driver.world.monster("giant_white_centipede", target.y, target.x, 10, 500);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("6          ");
        playerOpenClosedObject();
        CHECK(messageContains(driver, "is in your way"));
        uint8_t object_id = dg.floor[target.y][target.x].treasure_id;
        inventoryItemCopyTo(config::dungeon::objects::OBJ_OPEN_DOOR, game.treasure.list[object_id]);
        driver.keys("6          ");
        playerCloseDoor();
        CHECK(messageContains(driver, "is in your way"));
        return true;
    }
    if (name == "movement") {
        driver.keys("8");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        CHECK(game.player_free_turn);
        game.player_free_turn = false;
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 1);
        CHECK(dg.floor[start.y][start.x].creature_id == 0);
        CHECK(dg.floor[py.pos.y][py.pos.x].creature_id == 1);
        return true;
    }
    if (name == "movement-passive-search") {
        Coord_t hidden_door{start.y, start.x + 2};
        driver.world.object("item:369", hidden_door.y, hidden_door.x, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        py.misc.fos = 1;
        py.misc.chance_in_search = 101;
        setRandomSeed(42);
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 1);
        CHECK(game.treasure.list[dg.floor[hidden_door.y][hidden_door.x].treasure_id].category_id == TV_CLOSED_DOOR);
        CHECK(messageContains(driver, "You have found a secret door."));
        return true;
    }
    if (name == "movement-stay") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        playerMove(5, false);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        Coord_t valid_position = py.pos;
        py.pos.y = 0;
        playerMove(8, false);
        CHECK(py.pos.y == 0 && py.pos.x == valid_position.x);
        py.pos = valid_position;
        return true;
    }
    if (name == "movement-find-visible-monster") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("kobold", start.y, start.x + 1, 1000, 0);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int monster_id = dg.floor[start.y][start.x + 1].creature_id;
        CHECK(monster_id > 1);
        monsters[monster_id].lit = true;
        py.running_tracker = 1;
        game.player_free_turn = false;
        int initial_hp = monsters[monster_id].hp;
        playerMove(6, true);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        CHECK(monsters[monster_id].hp == initial_hp);
        CHECK(py.running_tracker == 0 && game.player_free_turn);
        return true;
    }
    if (name == "movement-panel-transition") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        Coord_t old_position = py.pos;
        Coord_t edge_position{start.y, 62};
        Coord_t next_position{start.y, 63};
        dg.floor[edge_position.y][edge_position.x].feature_id = TILE_CORR_FLOOR;
        dg.floor[next_position.y][next_position.x].feature_id = TILE_CORR_FLOOR;
        dungeonMoveCreatureRecord(old_position, edge_position);
        py.pos = edge_position;
        dg.panel.row = 0;
        dg.panel.col = 0;
        dg.panel.top = 0;
        dg.panel.bottom = SCREEN_HEIGHT - 1;
        dg.panel.left = 0;
        dg.panel.right = SCREEN_WIDTH - 1;
        dg.panel.max_rows = 0;
        dg.panel.max_cols = 1;
        playerMove(6, false);
        CHECK(py.pos.y == next_position.y && py.pos.x == next_position.x);
        CHECK(dg.panel.col == 1);
        checkGameInvariants();
        return true;
    }
    if (name == "counted-movement") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("#3 6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 1 && game.command_count == 2);
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 2 && game.command_count == 1);
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 3 && game.command_count == 0);
        return true;
    }
    if (name == "invalid-counted-command") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int turn = dg.game_turn;
        driver.keys("#3 Q");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(messageContains(driver, "Invalid command with a count."));
        CHECK(!game.character_is_dead && dg.game_turn == turn);
        return true;
    }
    if (name == "alternate-control-command") {
        game.wizard_mode = true;
        py.flags.blind = 5;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("^A");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.flags.blind == 1);
        return true;
    }
    if (name == "alternate-control-invalid") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("^1");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(messageContains(driver, "Type ^ <letter> for a control char"));
        return true;
    }
    if (name == "movement-confused") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        py.flags.confused = 20;
        setRandomSeed(1);
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 1);
        return true;
    }
    if (name == "run-safety-limit") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        py.running_tracker = 101;
        playerRunAndFind();
        CHECK(py.running_tracker == 0 && messageContains(driver, "stop running to catch your breath"));
        return true;
    }
    if (name == "run-find-blocked") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        dg.floor[start.y][start.x + 1].feature_id = TILE_GRANITE_WALL;
        playerFindInitialize(6);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        CHECK(py.running_tracker == 0 && game.command_count == 0);
        checkGameInvariants();
        return true;
    }
    if (name == "run-find-boundary-blocked") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        Coord_t edge{0, start.x};
        dungeonMoveCreatureRecord(py.pos, edge);
        py.pos = edge;
        dg.floor[edge.y][edge.x].feature_id = TILE_CORR_FLOOR;
        playerFindInitialize(8);
        CHECK(py.pos.y == edge.y && py.pos.x == edge.x);
        CHECK(py.running_tracker == 0 && game.command_count == 0);
        return true;
    }
    if (name == "run-find-edge-wall") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        Coord_t edge{1, start.x};
        dungeonMoveCreatureRecord(py.pos, edge);
        py.pos = edge;
        dg.floor[edge.y][edge.x].feature_id = TILE_CORR_FLOOR;
        dg.floor[0][edge.x].feature_id = TILE_GRANITE_WALL;
        dg.floor[2][edge.x - 1].feature_id = TILE_GRANITE_WALL;
        dg.floor[2][edge.x - 1].field_mark = true;
        dg.floor[0][edge.x + 1].feature_id = TILE_GRANITE_WALL;
        dg.floor[0][edge.x + 1].field_mark = true;
        playerFindInitialize(8);
        CHECK(py.pos.y == edge.y && py.pos.x == edge.x);
        CHECK(py.running_tracker == 0);
        checkGameInvariants();
        return true;
    }
    if (name == "run-find-deep-left" || name == "run-find-deep-right" || name == "run-find-deep-both") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        for (int y = start.y - 1; y <= start.y + 3; ++y) {
            for (int x = start.x - 1; x <= start.x + 3; ++x) {
                Tile_t &tile = dg.floor[y][x];
                tile.feature_id = TILE_CORR_FLOOR;
                tile.treasure_id = 0;
                tile.creature_id = y == start.y && x == start.x ? 1 : 0;
                tile.temporary_light = false;
                tile.permanent_light = false;
                tile.field_mark = false;
            }
        }
        if (name != "run-find-deep-right") {
            dg.floor[start.y + 1][start.x + 2].feature_id = TILE_GRANITE_WALL;
            dg.floor[start.y + 1][start.x + 2].field_mark = true;
            if (name != "run-find-deep-both") {
                dg.floor[start.y + 1][start.x].feature_id = TILE_GRANITE_WALL;
                dg.floor[start.y + 1][start.x].field_mark = true;
            }
        }
        if (name != "run-find-deep-left") {
            dg.floor[start.y + 2][start.x + 1].feature_id = TILE_GRANITE_WALL;
            dg.floor[start.y + 2][start.x + 1].field_mark = true;
            if (name != "run-find-deep-both") {
                dg.floor[start.y][start.x + 1].feature_id = TILE_GRANITE_WALL;
                dg.floor[start.y][start.x + 1].field_mark = true;
            }
        }
        py.carrying_light = true;
        config::options::run_print_self = name == "run-find-deep-both";
        py.temporary_light_only = name == "run-find-deep-both";
        playerFindInitialize(3);
        config::options::run_print_self = false;
        CHECK(py.pos.y == start.y + 1 && py.pos.x == start.x + 1);
        checkGameInvariants();
        return true;
    }
    if (name == "run-find-short-left" || name == "run-find-short-right" || name == "run-find-short-both" || name == "run-find-short-none") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        clearRunningTestArea(start);
        py.carrying_light = true;
        if (name != "run-find-short-right" && name != "run-find-short-none") {
            dg.floor[start.y - 1][start.x + 1].feature_id = TILE_GRANITE_WALL;
            dg.floor[start.y - 1][start.x + 1].field_mark = true;
        }
        if (name != "run-find-short-left" && name != "run-find-short-none") {
            dg.floor[start.y + 1][start.x + 1].feature_id = TILE_GRANITE_WALL;
            dg.floor[start.y + 1][start.x + 1].field_mark = true;
        }
        int deep_y = name == "run-find-short-left" ? start.y + 1 : start.y - 1;
        if (name == "run-find-short-none") {
            dg.floor[start.y - 1][start.x + 2].feature_id = TILE_GRANITE_WALL;
            dg.floor[start.y - 1][start.x + 2].field_mark = true;
            dg.floor[start.y + 1][start.x + 2].feature_id = TILE_GRANITE_WALL;
            dg.floor[start.y + 1][start.x + 2].field_mark = true;
        } else if (name != "run-find-short-both") {
            dg.floor[deep_y][start.x + 2].feature_id = TILE_GRANITE_WALL;
            dg.floor[deep_y][start.x + 2].field_mark = true;
        }
        dg.floor[start.y][start.x + 2].feature_id = TILE_GRANITE_WALL;
        dg.floor[start.y][start.x + 2].field_mark = true;
        playerFindInitialize(6);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 1);
        checkGameInvariants();
        return true;
    }
    if (name == "run-nonadjacent-open") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        clearRunningTestArea(start);
        py.carrying_light = true;
        dg.floor[start.y][start.x + 1].feature_id = TILE_GRANITE_WALL;
        dg.floor[start.y][start.x + 1].field_mark = true;
        dg.floor[start.y + 1][start.x].feature_id = TILE_GRANITE_WALL;
        dg.floor[start.y + 1][start.x].field_mark = true;
        dg.floor[start.y + 2][start.x + 1].feature_id = TILE_GRANITE_WALL;
        dg.floor[start.y + 2][start.x + 1].field_mark = true;
        playerFindInitialize(3);
        CHECK(py.pos.y == start.y + 1 && py.pos.x == start.x + 1);
        CHECK(py.running_tracker == 0);
        checkGameInvariants();
        return true;
    }
    if (name == "run-corner-cut" || name == "run-corner-no-cut" || name == "run-corner-examine-no-cut" || name == "run-corner-potential") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        clearRunningTestArea(start);
        py.carrying_light = true;
        config::options::run_cut_corners = name == "run-corner-cut" || name == "run-corner-potential";
        config::options::run_examine_corners = name == "run-corner-examine-no-cut" || name == "run-corner-potential";
        dg.floor[start.y - 1][start.x + 1].feature_id = TILE_GRANITE_WALL;
        dg.floor[start.y - 1][start.x + 1].field_mark = true;
        dg.floor[start.y + 1][start.x + 1].feature_id = TILE_GRANITE_WALL;
        dg.floor[start.y + 1][start.x + 1].field_mark = true;
        dg.floor[start.y - 1][start.x + 2].feature_id = TILE_GRANITE_WALL;
        dg.floor[start.y - 1][start.x + 2].field_mark = true;
        if (name != "run-corner-potential") {
            dg.floor[start.y][start.x + 3].feature_id = TILE_GRANITE_WALL;
            dg.floor[start.y][start.x + 3].field_mark = true;
            dg.floor[start.y - 1][start.x + 3].feature_id = TILE_GRANITE_WALL;
            dg.floor[start.y - 1][start.x + 3].field_mark = true;
        }
        playerFindInitialize(6);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 1);
        CHECK(py.running_tracker != 0);
        checkGameInvariants();
        return true;
    }
    if (name == "run-open-area") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        for (int y = start.y - 2; y <= start.y + 2; ++y) {
            for (int x = start.x - 2; x <= start.x + 3; ++x) {
                Tile_t &tile = dg.floor[y][x];
                tile.feature_id = TILE_CORR_FLOOR;
                tile.treasure_id = 0;
                tile.creature_id = y == start.y && x == start.x ? 1 : 0;
                tile.temporary_light = false;
                tile.permanent_light = false;
                tile.field_mark = false;
            }
        }
        py.temporary_light_only = false;
        config::options::run_print_self = false;
        playerFindInitialize(6);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 1);
        CHECK(py.running_tracker != 0);
        checkGameInvariants();
        return true;
    }
    if (name == "run-open-break-left" || name == "run-open-break-right" || name == "run-open-area-wall-change") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        for (int y = start.y - 2; y <= start.y + 2; ++y) {
            for (int x = start.x - 2; x <= start.x + 3; ++x) {
                Tile_t &tile = dg.floor[y][x];
                tile.feature_id = TILE_CORR_FLOOR;
                tile.treasure_id = 0;
                tile.creature_id = y == start.y && x == start.x ? 1 : 0;
                tile.temporary_light = false;
                tile.permanent_light = false;
                tile.field_mark = false;
            }
        }
        if (name == "run-open-break-left") {
            py.carrying_light = true;
            dg.floor[start.y - 1][start.x + 1].feature_id = TILE_GRANITE_WALL;
            dg.floor[start.y - 1][start.x + 1].field_mark = true;
        } else if (name == "run-open-break-right") {
            py.carrying_light = true;
            dg.floor[start.y + 1][start.x + 1].feature_id = TILE_GRANITE_WALL;
            dg.floor[start.y + 1][start.x + 1].field_mark = true;
        } else {
            py.carrying_light = true;
            dg.floor[start.y + 1][start.x + 2].feature_id = TILE_GRANITE_WALL;
            dg.floor[start.y - 1][start.x + 2].feature_id = TILE_GRANITE_WALL;
        }
        playerFindInitialize(6);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 1);
        CHECK(py.running_tracker == 0);
        checkGameInvariants();
        return true;
    }
    if (name == "run-open-area-reverse-change") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        clearRunningTestArea(start);
        py.carrying_light = true;
        playerFindInitialize(6);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 1 && py.running_tracker != 0);
        dg.floor[start.y - 1][start.x + 2].feature_id = TILE_GRANITE_WALL;
        dg.floor[start.y - 1][start.x + 2].field_mark = true;
        playerAreaAffect(6, py.pos);
        CHECK(py.running_tracker != 0);
        dg.floor[start.y + 1][start.x + 2].feature_id = TILE_GRANITE_WALL;
        dg.floor[start.y + 1][start.x + 2].field_mark = true;
        playerAreaAffect(6, py.pos);
        CHECK(py.running_tracker == 0);
        checkGameInvariants();
        return true;
    }
    if (name.rfind("trigger-trap-", 0) == 0) {
        int trap_item_id = name.find("open-pit") != std::string::npos       ? 378
                           : name.rfind("trigger-trap-arrow", 0) == 0       ? 379
                           : name.rfind("trigger-trap-covered-pit", 0) == 0 ? 380
                           : name.find("sleeping-gas") != std::string::npos ? 382
                           : name == "trigger-trap-hidden-object"           ? 383
                           : name == "trigger-trap-teleport"                ? 385
                           : name.find("trigger-trap-trap-door") == 0       ? 381
                           : name.rfind("trigger-trap-rockfall", 0) == 0    ? 386
                           : name == "trigger-trap-corroding-gas"           ? 387
                           : name == "trigger-trap-summon"                  ? 388
                           : name == "trigger-trap-fire"                    ? 389
                           : name == "trigger-trap-acid"                    ? 390
                           : name == "trigger-trap-poison-gas"              ? 391
                           : name == "trigger-trap-blinding-gas"            ? 392
                           : name == "trigger-trap-confuse-gas"             ? 393
                           : name.rfind("trigger-trap-slow-dart", 0) == 0   ? 394
                           : name.find("trigger-trap-strength-dart") == 0   ? 384
                                                                            : 395;
        Coord_t target{start.y, start.x + 1};
        driver.world.option("random_monsters", 0);
        driver.world.object("item:" + std::to_string(trap_item_id), target.y, target.x, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        if (name == "trigger-trap-unknown")
            game.treasure.list[dg.floor[target.y][target.x].treasure_id].sub_category_id = 255;
        py.misc.max_hp = py.misc.current_hp = 20000;
        py.flags.free_fall = name == "trigger-trap-open-pit-free-fall" || name == "trigger-trap-covered-pit-free-fall" || name == "trigger-trap-trap-door-free-fall";
        py.flags.free_action = name == "trigger-trap-sleeping-gas-free-action" || name == "trigger-trap-slow-dart-free-action";
        py.flags.paralysis = name == "trigger-trap-sleeping-gas-paralyzed" ? 1 : 0;
        py.flags.sustain_con = name == "trigger-trap-constitution-dart";
        py.flags.sustain_str = name == "trigger-trap-strength-dart";
        if (name == "trigger-trap-constitution-dart-saps")
            py.stats.current[PlayerAttr::A_CON] = py.stats.max[PlayerAttr::A_CON] = 117;
        if (name == "trigger-trap-rockfall-on-trap") {
            int trap_id = popt();
            Inventory_t trap{};
            trap.category_id = TV_INVIS_TRAP;
            trap.sub_category_id = 99;
            trap.items_count = 1;
            trap.damage = Dice_t{1, 1};
            trap.sprite = '^';
            game.treasure.list[trap_id] = trap;
            dg.floor[start.y][start.x].treasure_id = (uint8_t) trap_id;
        }
        // Upstream trapCoveredPit() overwrites tile.treasure_id with OBJ_PIT
        // without calling dungeonDeleteObject(), leaving the covered-pit slot unreferenced.
        if (name.rfind("trigger-trap-covered-pit", 0) != 0)
            driver.enableInvariantChecks();
        setRandomSeed(name.find("-miss") != std::string::npos ? 27 : 42);
        if (name == "trigger-trap-sleeping-gas-paralyzed") {
            playerMove(6, false);
            CHECK(py.pos.y == target.y && py.pos.x == target.x);
            checkGameInvariants();
        } else {
            driver.keys("6          ");
            DungeonStep expected = name.find("trigger-trap-trap-door") == 0 ? DungeonStep::LevelChanged : DungeonStep::TurnCompleted;
            CHECK(driver.step() == expected);
        }

        if (name == "trigger-trap-open-pit")
            CHECK(py.misc.current_hp < 20000 && messageContains(driver, "You fell into a pit!"));
        else if (name == "trigger-trap-open-pit-free-fall")
            CHECK(py.misc.current_hp == 20000 && messageContains(driver, "You gently float down."));
        else if (name == "trigger-trap-arrow")
            CHECK(messageContains(driver, "An arrow hits you."));
        else if (name == "trigger-trap-arrow-miss")
            CHECK(messageContains(driver, "An arrow barely misses you."));
        else if (name == "trigger-trap-covered-pit")
            CHECK(dg.floor[target.y][target.x].treasure_id != 0 && game.treasure.list[dg.floor[target.y][target.x].treasure_id].sub_category_id == 1 &&
                  messageContains(driver, "covered pit"));
        else if (name == "trigger-trap-covered-pit-free-fall")
            CHECK(py.misc.current_hp == 20000 && dg.floor[target.y][target.x].treasure_id != 0 && messageContains(driver, "You gently float down."));
        else if (name == "trigger-trap-trap-door")
            CHECK(dg.current_level == 2 && py.misc.current_hp < 20000 && messageContains(driver, "fell through a trap door"));
        else if (name == "trigger-trap-trap-door-free-fall")
            CHECK(dg.current_level == 2 && py.misc.current_hp == 20000 && messageContains(driver, "You gently float down."));
        else if (name == "trigger-trap-sleeping-gas")
            CHECK(py.flags.paralysis > 0);
        else if (name == "trigger-trap-sleeping-gas-free-action")
            CHECK(py.flags.paralysis == 0 && messageContains(driver, "unaffected"));
        else if (name == "trigger-trap-sleeping-gas-paralyzed")
            CHECK(py.flags.paralysis == 1 && !messageContains(driver, "strange white mist"));
        else if (name == "trigger-trap-hidden-object")
            CHECK(dg.floor[target.y][target.x].treasure_id != 0 && messageContains(driver, "under this rock"));
        else if (name == "trigger-trap-teleport")
            CHECK(messageContains(driver, "teleport trap"));
        else if (name == "trigger-trap-rockfall" || name == "trigger-trap-rockfall-on-trap")
            CHECK(py.pos.y == start.y && py.pos.x == start.x && dg.floor[target.y][target.x].feature_id == TILE_BLOCKED_FLOOR);
        else if (name == "trigger-trap-summon") {
            int monster_count = 0;
            for (const auto &row : dg.floor)
                for (const auto &tile : row)
                    monster_count += tile.creature_id > 1;
            CHECK(monster_count > 0);
        } else if (name == "trigger-trap-fire" || name == "trigger-trap-acid" || name == "trigger-trap-poison-gas")
            CHECK(py.misc.current_hp < 20000);
        else if (name == "trigger-trap-blinding-gas")
            CHECK(py.flags.blind > 0);
        else if (name == "trigger-trap-confuse-gas")
            CHECK(py.flags.confused > 0);
        else if (name == "trigger-trap-slow-dart")
            CHECK(messageContains(driver, "small dart"));
        else if (name == "trigger-trap-slow-dart-free-action")
            CHECK(py.flags.slow == 0 && messageContains(driver, "unaffected"));
        else if (name == "trigger-trap-slow-dart-miss" || name == "trigger-trap-strength-dart-miss" || name == "trigger-trap-constitution-dart-miss")
            CHECK(messageContains(driver, "small dart barely misses you."));
        else if (name == "trigger-trap-strength-dart")
            CHECK(messageContains(driver, "small dart hits you"));
        else if (name == "trigger-trap-strength-dart-weakens")
            CHECK(messageContains(driver, "small dart weakens you"));
        else if (name == "trigger-trap-corroding-gas")
            CHECK(messageContains(driver, "strange red gas"));
        else if (name == "trigger-trap-constitution-dart")
            CHECK(messageContains(driver, "small dart"));
        else if (name == "trigger-trap-constitution-dart-saps")
            CHECK(py.stats.current[PlayerAttr::A_CON] < 117 && messageContains(driver, "small dart saps your health"));
        else if (name == "trigger-trap-unknown")
            CHECK(messageContains(driver, "Unknown trap value."));
        return true;
    }
    if (name == "pickup-item-gold") {
        driver.world.object("dagger", start.y, start.x + 1, 1);
        driver.world.object("item:399", start.y, start.x + 2, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        int initial_gold = py.misc.au;
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pack.unique_items == 1 && dg.floor[start.y][start.x + 1].treasure_id == 0);
        driver.keys(" ");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.misc.au > initial_gold && dg.floor[start.y][start.x + 2].treasure_id == 0);
        return true;
    }
    if (name == "pickup-prompt-no" || name == "pickup-prompt-yes") {
        driver.world.object("dagger", start.y, start.x + 1, 1);
        config::options::prompt_to_pickup = true;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        driver.keys(name == "pickup-prompt-yes" ? "6y" : "6n");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        if (name == "pickup-prompt-yes")
            CHECK(py.pack.unique_items == 1 && dg.floor[start.y][start.x + 1].treasure_id == 0);
        else
            CHECK(py.pack.unique_items == 0 && dg.floor[start.y][start.x + 1].treasure_id != 0);
        return true;
    }
    if (name == "pickup-overweight-no" || name == "pickup-overweight-yes") {
        driver.world.object("dagger", start.y, start.x + 1, 1);
        config::options::prompt_to_pickup = false;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        py.stats.used[PlayerAttr::A_STR] = 1;
        game.treasure.list[dg.floor[start.y][start.x + 1].treasure_id].weight = 200;
        driver.enableInvariantChecks();
        driver.keys(name == "pickup-overweight-yes" ? "6y" : "6n");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        if (name == "pickup-overweight-yes")
            CHECK(py.pack.unique_items == 1 && dg.floor[start.y][start.x + 1].treasure_id == 0);
        else
            CHECK(py.pack.unique_items == 0 && dg.floor[start.y][start.x + 1].treasure_id != 0);
        return true;
    }
    if (name == "pickup-full-pack") {
        for (int item_id = 28; item_id < 50; ++item_id)
            driver.world.inventory("item:" + std::to_string(item_id), 1);
        driver.world.object("item:52", start.y, start.x + 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pack.unique_items == PlayerEquipment::Wield && dg.floor[start.y][start.x + 1].treasure_id != 0);
        CHECK(messageContains(driver, "You can't carry"));
        return true;
    }
    if (name == "movement-light-room" || name == "movement-lit-doorway") {
        Coord_t target{start.y, start.x + 1};
        if (name == "movement-light-room") {
            driver.world.terrain(target.y, target.x, "light_floor", 0);
            dg.floor[target.y][target.x].perma_lit_room = true;
        } else {
            dg.floor[target.y][target.x].perma_lit_room = true;
            driver.world.terrain(target.y, target.x + 1, "light_floor", 0);
            dg.floor[target.y][target.x + 1].perma_lit_room = true;
        }
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        if (name == "movement-light-room")
            CHECK(dg.floor[target.y][target.x].permanent_light);
        else
            CHECK(dg.floor[target.y][target.x + 1].permanent_light);
        return true;
    }
    if (name == "movement-blocked-door" || name == "movement-blocked-rubble") {
        int item_id = name == "movement-blocked-door" ? 368 : 396;
        driver.world.object("item:" + std::to_string(item_id), start.y, start.x + 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        CHECK(messageContains(driver, name == "movement-blocked-door" ? "closed door blocking" : "rubble blocking"));
        return true;
    }
    if (name == "corridor" || name == "junction" || name == "corner" || name == "corner-no-cut" || name == "door-stop" || name == "door-ignore" ||
               name == "run-stop-object" || name == "run-ignore-invisible-trap" || name == "run-ignore-secret-door" || name == "monster-stop" || name == "run-blind" ||
               name == "run-blocked") {
        if (name == "run-blind")
            py.flags.blind = 100;
        else if (name == "run-blocked")
            dg.floor[start.y][start.x + 1].feature_id = TILE_GRANITE_WALL;
        if (name == "corner-no-cut")
            config::options::run_cut_corners = false;
        if (name == "door-stop" || name == "door-ignore" || name == "run-stop-object" || name == "run-ignore-invisible-trap" || name == "run-ignore-secret-door") {
            dg.floor[start.y][start.x + 4].treasure_id = 1;
            Tile_t &target = dg.floor[start.y][start.x + 4];
            target.permanent_light = true;
            if (name == "run-stop-object")
                game.treasure.list[1].category_id = TV_GOLD;
            else if (name == "run-ignore-invisible-trap") {
                game.treasure.list[1].category_id = TV_INVIS_TRAP;
                game.treasure.list[1].sub_category_id = 99; // A harmless scare-monster trap.
            } else if (name == "run-ignore-secret-door")
                game.treasure.list[1].category_id = TV_SECRET_DOOR;
            else {
                game.treasure.list[1].category_id = TV_OPEN_DOOR;
                game.treasure.list[1].sprite = '\'';
                config::options::run_ignore_doors = name == "door-ignore";
            }
        } else if (name == "monster-stop") {
            dg.floor[start.y][start.x + 4].creature_id = 2;
            monsters[2].lit = true;
            monsters[2].pos = Coord_t{start.y, start.x + 4};
        }
        driver.run(6);
        driver.advance(110, true);
        CHECK(py.running_tracker == 0);
        CHECK(py.pos.y == start.y + (name == "corner" ? 3 : 0));
        int distance = name == "run-blocked"                                                                                ? 0
                       : name == "corner"                                                                                   ? 4
                       : name == "run-ignore-invisible-trap"                                                                ? 4
                       : (name == "junction" || name == "door-stop" || name == "run-stop-object" || name == "monster-stop") ? 3
                                                                                                                            : 7;
        CHECK(py.pos.x == start.x + distance);
        return true;
    }
    if (name == "trap-disarm" || name == "trap-disarm-fail" || name == "trap-disarm-status-penalties" || name == "trap-disarm-trigger") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:378", target.y, target.x, 1);
        py.misc.disarm = name == "trap-disarm" || name == "trap-disarm-status-penalties" ? 1000 : name == "trap-disarm-fail" ? 20 : 0;
        driver.enableInvariantChecks();
        int32_t initial_experience = py.misc.exp;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        if (name == "trap-disarm-fail" || name == "trap-disarm-trigger") {
            game.treasure.list[dg.floor[target.y][target.x].treasure_id].depth_first_found = 200;
            py.stats.used[PlayerAttr::A_DEX] = 16;
        }
        if (name == "trap-disarm-trigger")
            py.flags.confused = 20;
        else if (name == "trap-disarm-status-penalties") {
            py.stats.used[PlayerAttr::A_DEX] = 16;
            py.flags.blind = py.flags.confused = py.flags.image = 20;
        }
        setRandomSeed(42);
        driver.keys("D6          ");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        if (name == "trap-disarm" || name == "trap-disarm-status-penalties") {
            CHECK(py.pos.y == target.y && py.pos.x == target.x);
            CHECK(dg.floor[target.y][target.x].treasure_id == 0);
            CHECK(dg.floor[target.y][target.x].creature_id == 1);
            CHECK(py.misc.exp > initial_experience);
            CHECK(messageContains(driver, "You have disarmed the trap."));
            if (name == "trap-disarm-status-penalties")
                CHECK(py.flags.blind > 0 && py.flags.confused > 0 && py.flags.image > 0);
        } else if (name == "trap-disarm-trigger") {
            CHECK(py.pos.y == target.y && py.pos.x == target.x && py.flags.confused > 0);
            CHECK(messageContains(driver, "You set the trap off!"));
        } else {
            CHECK(py.pos.y == start.y && py.pos.x == start.x);
            CHECK(dg.floor[target.y][target.x].treasure_id != 0 && messageContains(driver, "You failed to disarm the trap."));
        }
        checkGameInvariants();
        return true;
    }
    if (name == "trap-disarm-cancel") {
        driver.world.option("random_monsters", 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string("D") + ESCAPE);
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        checkGameInvariants();
        return true;
    }
    if (name == "trap-disarm-empty" || name == "trap-disarm-object" || name == "trap-disarm-blocked") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        if (name == "trap-disarm-object")
            driver.world.object("dagger", target.y, target.x, 1);
        else if (name == "trap-disarm-blocked") {
            driver.world.object("item:378", target.y, target.x, 1);
            driver.world.monster("kobold", target.y, target.x, 20, 0);
        }
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        driver.keys("D6");
        CHECK(driver.step() == (name == "trap-disarm-blocked" ? DungeonStep::TurnCompleted : DungeonStep::ActionCompleted));
        if (name == "trap-disarm-blocked")
            CHECK(messageContains(driver, "is in your way"));
        else
            CHECK(messageContains(driver, "I do not see anything to disarm there."));
        return true;
    }
    if (name.rfind("chest-", 0) == 0) {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:326", target.y, target.x, 1, name != "chest-disarm-unidentified");
        CHECK(driver.step() == DungeonStep::NeedsInput);
        uint8_t chest_id = dg.floor[target.y][target.x].treasure_id;
        Inventory_t &chest = game.treasure.list[chest_id];
        py.misc.max_hp = py.misc.current_hp = 20000;

        if (name == "chest-disarm-unidentified") {
            driver.enableInvariantChecks();
            driver.keys("D6");
            CHECK(driver.step() == DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "I don't see a trap."));
        } else if (name == "chest-disarm-not-trapped") {
            chest.flags = 0;
            py.misc.disarm = 1000;
            driver.enableInvariantChecks();
            driver.keys("D6");
            CHECK(driver.step() == DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "The chest was not trapped."));
        } else if (name == "chest-disarm-success" || name == "chest-disarm-success-unlocked") {
            chest.flags = config::treasure::chests::CH_POISON;
            if (name == "chest-disarm-success")
                chest.flags |= config::treasure::chests::CH_LOCKED;
            chest.depth_first_found = 1;
            py.misc.disarm = 1000;
            py.stats.used[PlayerAttr::A_DEX] = 16;
            driver.enableInvariantChecks();
            setRandomSeed(42);
            driver.keys("D6          ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            CHECK((chest.flags & config::treasure::chests::CH_TRAPPED) == 0u && messageContains(driver, "You have disarmed the chest."));
            if (name == "chest-disarm-success")
                CHECK(chest.special_name_id == SpecialNameIds::SN_LOCKED);
            else
                CHECK(chest.special_name_id == SpecialNameIds::SN_DISARMED);
        } else if (name == "chest-disarm-failed") {
            chest.flags = config::treasure::chests::CH_POISON | config::treasure::chests::CH_LOCKED;
            chest.depth_first_found = 200;
            py.misc.disarm = 20;
            py.stats.used[PlayerAttr::A_DEX] = 16;
            driver.enableInvariantChecks();
            setRandomSeed(42);
            driver.keys("D6          ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            CHECK((chest.flags & config::treasure::chests::CH_TRAPPED) != 0u && messageContains(driver, "You failed to disarm the chest."));
        } else if (name == "chest-disarm-trigger") {
            chest.flags = config::treasure::chests::CH_TRAPPED | config::treasure::chests::CH_EXPLODE;
            chest.depth_first_found = 200;
            py.misc.disarm = 0;
            driver.enableInvariantChecks();
            setRandomSeed(42);
            driver.keys("D6          ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            CHECK(dg.floor[target.y][target.x].treasure_id == 0 && messageContains(driver, "sudden explosion"));
        } else if (name == "chest-trap-composite") {
            chest.flags = config::treasure::chests::CH_LOSE_STR | config::treasure::chests::CH_POISON | config::treasure::chests::CH_PARALYSED |
                          config::treasure::chests::CH_SUMMON | config::treasure::chests::CH_EXPLODE;
            py.flags.sustain_str = true;
            py.flags.free_action = true;
            driver.enableInvariantChecks();
            int initial_hp = py.misc.current_hp;
            driver.keys("                    ");
            chestTrap(target);
            CHECK(py.misc.current_hp < initial_hp && py.flags.poisoned > 0 && py.flags.paralysis == 0);
            CHECK(dg.floor[target.y][target.x].treasure_id == 0);
            CHECK(messageContains(driver, "You are unaffected.") && messageContains(driver, "sudden explosion"));
            checkGameInvariants();
        } else if (name == "chest-trap-normal") {
            chest.flags = config::treasure::chests::CH_LOSE_STR | config::treasure::chests::CH_PARALYSED;
            driver.enableInvariantChecks();
            driver.keys("                    ");
            chestTrap(target);
            CHECK(py.flags.paralysis > 0 && messageContains(driver, "You feel weakened!") && messageContains(driver, "choke and pass out"));
            checkGameInvariants();
        }
        return true;
    }
    if (name.rfind("tunnel-", 0) == 0) {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        bool has_tool = name != "tunnel-no-tool";
        if (name == "tunnel-empty" || name == "tunnel-other-object" || name == "tunnel-secret-door" || name == "tunnel-rubble" || name == "tunnel-rubble-fail" ||
            name == "tunnel-rubble-found" || name == "tunnel-hidden-treasure") {
            if (name == "tunnel-other-object")
                driver.world.object("item:367", target.y, target.x, 1);
            else if (name == "tunnel-secret-door")
                driver.world.object("item:369", target.y, target.x, 1);
            else if (name == "tunnel-rubble" || name == "tunnel-rubble-fail" || name == "tunnel-rubble-found")
                driver.world.object("item:396", target.y, target.x, 1);
            else if (name == "tunnel-hidden-treasure") {
                driver.world.object("item:367", target.y, target.x, 1);
                dg.floor[target.y][target.x].feature_id = TILE_GRANITE_WALL;
                dg.floor[target.y][target.x].permanent_light = true;
                dg.floor[target.y][target.x].perma_lit_room = true;
                dg.floor[start.y - 1][start.x].feature_id = TILE_LIGHT_FLOOR;
                dg.floor[start.y - 1][start.x].permanent_light = true;
            }
        } else if (name != "tunnel-monster" && name != "tunnel-confused") {
            driver.world.terrain(target.y, target.x, "wall", 1);
            if (name == "tunnel-magma" || name == "tunnel-magma-fail")
                dg.floor[target.y][target.x].feature_id = TILE_MAGMA_WALL;
            else if (name == "tunnel-quartz" || name == "tunnel-quartz-fail")
                dg.floor[target.y][target.x].feature_id = TILE_QUARTZ_WALL;
            else if (name == "tunnel-boundary")
                dg.floor[target.y][target.x].feature_id = TILE_BOUNDARY_WALL;
        }

        if (name == "tunnel-permanent-room" || name == "tunnel-permanent-room-empty") {
            driver.world.terrain(target.y, target.x, "wall", 1);
            dg.floor[target.y][target.x].perma_lit_room = true;
            if (name == "tunnel-permanent-room") {
                Tile_t &room = dg.floor[start.y - 1][start.x];
                room.feature_id = TILE_LIGHT_FLOOR;
                room.permanent_light = true;
            }
        }

        if (name == "tunnel-monster") {
            int monster_id = addCombatant(driver, "xorn", 1, 500);
            dg.floor[start.y][start.x + 1].creature_id = 0;
            dg.floor[target.y][target.x].feature_id = TILE_GRANITE_WALL;
            dg.floor[target.y][target.x].creature_id = (uint8_t) monster_id;
            monsters[monster_id].pos = target;
        }
        driver.enableInvariantChecks();
        if (has_tool)
            equipDiggingTool(name == "tunnel-normal-weapon" ? WorldBuilder::itemId("dagger") : 349,
                             name == "tunnel-granite-fail" || name == "tunnel-magma-fail" || name == "tunnel-quartz-fail" || name == "tunnel-rubble-fail" ? -20 : 100);
        if (name == "tunnel-heavy-tool") {
            py.stats.used[PlayerAttr::A_STR] = 1;
            py.weapon_is_heavy = true;
            py.inventory[PlayerEquipment::Wield].misc_use = 0;
        } else if (name == "tunnel-monster") {
            py.stats.used[PlayerAttr::A_STR] = 200;
        } else if (name == "tunnel-confused" || name == "tunnel-confused-stays") {
            py.flags.confused = 10;
        }
        if (name == "tunnel-secret-door")
            py.misc.chance_in_search = 100;

        uint8_t object_id = dg.floor[target.y][target.x].treasure_id;
        if (name == "tunnel-confused" || name == "tunnel-confused-stays") {
            prepareTunnelAction(driver, name == "tunnel-confused" ? 2 : 3);
            CHECK(dg.floor[start.y][start.x - 1].feature_id == (name == "tunnel-confused" ? TILE_CORR_FLOOR : TILE_GRANITE_WALL));
            CHECK(dg.floor[target.y][target.x].feature_id == TILE_CORR_FLOOR);
        } else if (name == "tunnel-empty" || name == "tunnel-other-object") {
            prepareTunnelAction(driver, 1, '6', DungeonStep::ActionCompleted);
            CHECK(py.pos.y == start.y && py.pos.x == start.x);
            CHECK(messageContains(driver, name == "tunnel-empty" ? "Tunnel through what?" : "You can't tunnel through that."));
        } else if (name == "tunnel-no-tool") {
            prepareTunnelAction(driver, 1);
            CHECK(dg.floor[target.y][target.x].feature_id == TILE_GRANITE_WALL);
            CHECK(messageContains(driver, "You dig with your hands, making no progress."));
        } else if (name == "tunnel-granite-fail" || name == "tunnel-magma-fail" || name == "tunnel-quartz-fail" || name == "tunnel-rubble-fail" || name == "tunnel-heavy-tool" ||
                   name == "tunnel-normal-weapon") {
            if (name == "tunnel-rubble-fail") {
                prepareTunnelAction(driver, 1);
                CHECK(dg.floor[target.y][target.x].treasure_id == object_id);
                CHECK(messageContains(driver, "You dig in the rubble."));
            } else {
                prepareTunnelAction(driver, 1);
                uint8_t expected_wall = name == "tunnel-magma-fail" ? TILE_MAGMA_WALL : name == "tunnel-quartz-fail" ? TILE_QUARTZ_WALL : TILE_GRANITE_WALL;
                CHECK(dg.floor[target.y][target.x].feature_id == expected_wall);
                const char *message = name == "tunnel-magma-fail"    ? "You tunnel into the magma intrusion."
                                      : name == "tunnel-quartz-fail" ? "You tunnel into the quartz vein."
                                                                     : "You tunnel into the granite wall.";
                CHECK(messageContains(driver, message));
            }
        } else if (name == "tunnel-boundary") {
            prepareTunnelAction(driver, 1);
            CHECK(dg.floor[target.y][target.x].feature_id == TILE_BOUNDARY_WALL);
            CHECK(messageContains(driver, "This seems to be permanent rock."));
        } else if (name == "tunnel-rubble" || name == "tunnel-rubble-found") {
            prepareTunnelAction(driver, name == "tunnel-rubble-found" ? 12 : 1);
            CHECK(game.treasure.list[object_id].category_id != TV_RUBBLE);
            CHECK(messageContains(driver, "You have removed the rubble."));
            if (name == "tunnel-rubble-found")
                CHECK(messageContains(driver, "You have found something!"));
        } else if (name == "tunnel-secret-door") {
            prepareTunnelAction(driver, 1);
            CHECK(game.treasure.list[object_id].category_id == TV_CLOSED_DOOR);
            CHECK(messageContains(driver, "You have found a secret door."));
        } else if (name == "tunnel-monster") {
            prepareTunnelAction(driver, 1);
            CHECK(dg.floor[target.y][target.x].creature_id == 0);
            CHECK(messageContains(driver, "You have slain the Xorn."));
        } else if (name == "tunnel-permanent-room" || name == "tunnel-permanent-room-empty") {
            prepareTunnelAction(driver, 1);
            CHECK(dg.floor[target.y][target.x].feature_id == (name == "tunnel-permanent-room" ? TILE_LIGHT_FLOOR : TILE_CORR_FLOOR));
            CHECK(dg.floor[target.y][target.x].permanent_light == (name == "tunnel-permanent-room"));
            CHECK(messageContains(driver, "You have finished the tunnel."));
        } else if (name == "tunnel-hidden-treasure") {
            prepareTunnelAction(driver, 1);
            CHECK(dg.floor[target.y][target.x].feature_id == TILE_LIGHT_FLOOR);
            CHECK(dg.floor[target.y][target.x].treasure_id == object_id);
            CHECK(messageContains(driver, "You have found something!"));
        } else {
            prepareTunnelAction(driver, 1);
            CHECK(dg.floor[target.y][target.x].feature_id == TILE_CORR_FLOOR);
            CHECK(messageContains(driver, "You have finished the tunnel."));
        }
        checkGameInvariants();
        return true;
    }
    if (name == "bash-door-open" || name == "bash-door-break" || name == "bash-door-locked-open" || name == "bash-door-confused-open") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:368", target.y, target.x, 1);
        uint8_t door_id = dg.floor[target.y][target.x].treasure_id;
        game.treasure.list[door_id].misc_use = name == "bash-door-locked-open" || name == "bash-door-locked-holds" || name == "bash-door-off-balance" ? 2 : 0;
        py.stats.used[PlayerAttr::A_STR] = 10;
        py.stats.used[PlayerAttr::A_DEX] = name == "bash-door-off-balance" ? 0 : 1000;
        if (name == "bash-door-confused-open")
            py.flags.confused = 10;
        uint32_t seed = name == "bash-door-break" || name == "bash-door-locked-open" ? 2 : name == "bash-door-confused-open" ? 61 : 1;
        prepareBashAction(driver, seed);
        CHECK(game.treasure.list[door_id].category_id == TV_OPEN_DOOR);
        CHECK(dg.floor[target.y][target.x].feature_id == TILE_CORR_FLOOR);
        if (name == "bash-door-confused-open") {
            CHECK(py.pos.y == start.y && py.pos.x == start.x);
            CHECK(messageContains(driver, "You are confused."));
        } else {
            CHECK(py.pos.y == target.y && py.pos.x == target.x);
        }
        if (name == "bash-door-break")
            CHECK(game.treasure.list[door_id].misc_use == -1);
        else if (name == "bash-door-off-balance") {
            CHECK(py.flags.paralysis > 0);
            CHECK(messageContains(driver, "You are off-balance."));
        } else
            CHECK(messageContains(driver, "The door crashes open!"));
        checkGameInvariants();
        return true;
    }
    if (name == "bash-door-locked-holds" || name == "bash-door-off-balance") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:368", target.y, target.x, 1);
        uint8_t door_id = dg.floor[target.y][target.x].treasure_id;
        game.treasure.list[door_id].misc_use = 2;
        py.stats.used[PlayerAttr::A_STR] = 10;
        py.stats.used[PlayerAttr::A_DEX] = name == "bash-door-off-balance" ? 0 : 1000;
        prepareBashAction(driver, 1);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        CHECK(game.treasure.list[door_id].category_id == TV_CLOSED_DOOR);
        if (name == "bash-door-off-balance") {
            CHECK(py.flags.paralysis > 0);
            CHECK(messageContains(driver, "You are off-balance."));
        } else {
            CHECK(messageContains(driver, "The door holds firm."));
        }
        checkGameInvariants();
        return true;
    }
    if (name == "bash-chest-destroy" || name == "bash-chest-unlock" || name == "bash-chest-locked-holds" || name == "bash-chest-unlocked-holds") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:326", target.y, target.x, 1);
        uint8_t chest_id = dg.floor[target.y][target.x].treasure_id;
        if (name != "bash-chest-destroy" && name != "bash-chest-unlocked-holds")
            game.treasure.list[chest_id].flags = config::treasure::chests::CH_LOCKED;
        prepareBashAction(driver, name == "bash-chest-destroy" ? 9 : name == "bash-chest-unlock" ? 12 : 1);
        if (name == "bash-chest-destroy") {
            CHECK(game.treasure.list[chest_id].id == config::dungeon::objects::OBJ_RUINED_CHEST);
            CHECK(game.treasure.list[chest_id].flags == 0);
            CHECK(messageContains(driver, "You have destroyed the chest."));
        } else if (name == "bash-chest-unlock") {
            CHECK((game.treasure.list[chest_id].flags & config::treasure::chests::CH_LOCKED) == 0u);
            CHECK(messageContains(driver, "The lock breaks open!"));
        } else {
            CHECK(((game.treasure.list[chest_id].flags & config::treasure::chests::CH_LOCKED) != 0u) == (name == "bash-chest-locked-holds"));
            CHECK(messageContains(driver, "The chest holds firm."));
        }
        checkGameInvariants();
        return true;
    }
    if (name == "bash-empty-space" || name == "bash-wall" || name == "bash-other-object" || name == "bash-confused") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        if (name == "bash-wall")
            driver.world.terrain(target.y, target.x, "wall", 1);
        else if (name == "bash-other-object")
            driver.world.object("item:367", target.y, target.x, 1);
        if (name == "bash-confused")
            py.flags.confused = 10;
        prepareBashAction(driver, 1);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        if (name == "bash-empty-space")
            CHECK(messageContains(driver, "You bash at empty space."));
        else if (name == "bash-confused")
            CHECK(messageContains(driver, "You are confused."));
        else
            CHECK(messageContains(driver, "You bash it, but nothing interesting happens."));
        checkGameInvariants();
        return true;
    }
    if (name == "bash-cancel-direction") {
        driver.world.option("random_monsters", 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("B\033          ");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        checkGameInvariants();
        return true;
    }
    return false;
}
