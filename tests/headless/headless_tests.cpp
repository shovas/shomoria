// SPDX-License-Identifier: GPL-3.0-or-later
#include <fstream>
#include "game_driver.h"
#include <algorithm>
#include "game_invariants.h"
#include "check.h"
#include <iterator>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

static bool createTestDirectory(const char *path) {
#ifdef _WIN32
    return _mkdir(path) == 0;
#else
    return mkdir(path, 0700) == 0;
#endif
}

static bool removeTestDirectory(const char *path) {
#ifdef _WIN32
    return _rmdir(path) == 0;
#else
    return rmdir(path) == 0;
#endif
}

static bool messageContains(const GameDriver &driver, const std::string &text) {
    for (const auto &message : driver.snapshot().messages)
        if (message.find(text) != std::string::npos)
            return true;
    return false;
}

static void test(const std::string &name) {
    GameDriver driver(name != "monochrome");
    driver.load("fixtures/corridor.txt");
    auto start = driver.snapshot();
    if (name == "turn-action") {
        driver.world.option("random_monsters", 0);
        CHECK(driver.stepTurn("6") == DungeonStep::TurnCompleted);
        CHECK(py.pos.x == 22);
        config::options::use_roguelike_keys = true;
        py.flags.fast = 1;
        printMessage("A pending message long enough to require pagination on the next status change.");
        int turn = dg.game_turn;
        CHECK(driver.stepTurn() == DungeonStep::TurnCompleted);
        CHECK(dg.game_turn == turn + 1);
        CHECK(std::find(driver.terminal.trace.begin(), driver.terminal.trace.end(),
                        "acknowledge -more-") != driver.terminal.trace.end());
        CHECK(!driver.terminal.inputReady());
        return;
    }
    if (name == "color" || name == "monochrome") {
        CHECK(!messageContains(driver, "message that is not present"));
        auto checkPlayer = [&](int y, int x) {
            auto cell = driver.terminal.cell(y, x);
            CHECK(cell.glyph == '@');
            CHECK(cell.foreground == (name == "color" ? TerminalColor::Cyan : TerminalColor::Default));
            CHECK(cell.bold == (name == "color"));
        };
        drawDungeonPanel();
        int y = py.pos.y - dg.panel.row_prt, x = py.pos.x - dg.panel.col_prt;
        checkPlayer(y, x);
        terminalSaveScreen();
        clearScreen();
        terminalRestoreScreen();
        checkPlayer(y, x);
        clearScreen();
        drawDungeonPanel();
        driver.keys(" ");
        dungeonDisplayMap();
        checkPlayer(y, x);
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        checkPlayer(y, x + 1);
        CHECK(driver.terminal.cell(y, x).foreground == TerminalColor::Default);
        putString("text", Coord_t{1, 1});
        CHECK(driver.terminal.cell(1, 1).foreground == TerminalColor::Default);
        putString("clipped", Coord_t{1, 100});
    } else if (name == "prompts") {
        driver.keys("yn\033");
        CHECK(getInputConfirmation("Proceed?"));
        CHECK(!getInputConfirmation("Proceed?"));
        CHECK(getInputConfirmationWithAbort(0, "Proceed?") == -1);
        char value[20] = {};
        driver.keys("Herx\b o\r");
        CHECK(getStringInput(value, Coord_t{4, 2}, 19));
        CHECK(std::string(value) == "Her o");
        driver.keys("\033");
        CHECK(!getStringInput(value, Coord_t{4, 2}, 19));
        message_ready_to_print = true;
        driver.keys(" ");
        eraseLine(Coord_t{MSG_LINE, 0});
        CHECK(!message_ready_to_print);
        driver.keys(std::string("\x12") + "r");
        CHECK(getKeyInput() == 'r');
        driver.keys("y");
        CHECK(getInputConfirmationWithAbort(70, "Proceed?") == 1);
    } else if (name == "timeouts") {
        driver.keys("\033[1;");
        driver.terminal.timeout();
        driver.keys("z");
        CHECK(getKeyInput() == ESCAPE);
        CHECK(getKeyInput() == '[');
        CHECK(getKeyInput() == '1');
        CHECK(getKeyInput() == ';');
        CHECK(getKeyInput() == 'z');
        CHECK(driver.terminal.read(0).kind == TerminalInputKind::Timeout);
        driver.terminal.endOfInput();
        CHECK(driver.terminal.read(-1).kind == TerminalInputKind::EndOfInput);
    } else if (name == "input-exhaustion") {
        bool failed = false;
        try {
            (void) getInputConfirmation("Unscripted prompt?");
        } catch (const std::runtime_error &error) {
            failed = std::string(error.what()).find("Unexpected input request") != std::string::npos;
        }
        CHECK(failed);
        CHECK(eof_flag == 0 && !panic_save);
    } else if (name == "inventory-render") {
        driver.world.inventory("ration", 2);
        driver.world.inventory("arrow", 3);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        clearScreen();
        CHECK(displayInventoryItems(0, 1, true, 75, CNIL) < 75);
        std::string screen = driver.terminal.screenText();
        CHECK(screen.find("Ration") != std::string::npos);
        CHECK(screen.find("Arrow") != std::string::npos);
        CHECK(screen.find("lb") != std::string::npos);

        char mask[PLAYER_INVENTORY_SIZE] = {1};
        clearScreen();
        displayInventoryItems(0, 1, false, 80, mask);
        screen = driver.terminal.screenText();
        CHECK(screen.find("Ration") != std::string::npos);
        CHECK(screen.find("Arrow") == std::string::npos);
    } else if (name == "equipment-render") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[PlayerEquipment::Wield]);
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[PlayerEquipment::Head]);
        py.equipment_count = 2;
        py.pack.weight = py.inventory[PlayerEquipment::Wield].weight + py.inventory[PlayerEquipment::Head].weight;

        clearScreen();
        CHECK(displayEquipment(true, 50) < 50);
        std::string screen = driver.terminal.screenText();
        CHECK(screen.find("Wielding") != std::string::npos);
        CHECK(screen.find("On head") != std::string::npos);
        CHECK(screen.find("Dagger") != std::string::npos);
        CHECK(screen.find("lb") != std::string::npos);

        const char *descriptions[] = {"wielding", "wearing on your head", "wearing around your neck", "wearing on your body", "wearing on your arm",
                                      "wearing on your hands", "wearing on your right hand", "wearing on your left hand", "wearing on your feet",
                                      "wearing about your body", "using to light the way", "holding ready by your side", "carrying in your pack"};
        for (int i = 0; i < (int) PlayerEquipment::Auxiliary - PlayerEquipment::Wield + 1; ++i)
            CHECK(std::string(playerItemWearingDescription(i + PlayerEquipment::Wield)) == descriptions[i]);
        CHECK(std::string(playerItemWearingDescription(-1)) == descriptions[12]);
    } else if (name == "inventory-selection") {
        driver.world.inventory("ration", 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("z*a");
        int item_id = -1;
        CHECK(inventoryGetInputForItemId(item_id, "Choose an item", 0, 0, CNIL, CNIL));
        CHECK(item_id == 0 && driver.terminal.bells == 1);
    } else if (name == "equipment-selection") {
        driver.world.inventory("ration", 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[PlayerEquipment::Wield]);
        py.equipment_count = 1;
        py.pack.weight += py.inventory[PlayerEquipment::Wield].weight;
        driver.keys("/a");
        int item_id = -1;
        CHECK(inventoryGetInputForItemId(item_id, "Choose an item", 0, PLAYER_INVENTORY_SIZE, CNIL, CNIL));
        CHECK(item_id == PlayerEquipment::Wield);
    } else if (name == "inventory-drop" || name == "inventory-drop-stack-all" || name == "inventory-drop-stack-one") {
        driver.world.inventory(name == "inventory-drop" ? "ration" : "arrow", name == "inventory-drop" ? 1 : 2);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        Inventory_t const original = py.inventory[0];
        driver.keys(name == "inventory-drop" ? "a" : name == "inventory-drop-stack-one" ? "an" : "ay");
        inventoryExecuteCommand('d');
        Tile_t const &tile = dg.floor[py.pos.y][py.pos.x];
        CHECK(tile.treasure_id != 0);
        Inventory_t const &dropped = game.treasure.list[tile.treasure_id];
        CHECK(dropped.category_id == original.category_id);
        if (name == "inventory-drop-stack-one") {
            CHECK(py.pack.unique_items == 1 && py.inventory[0].items_count == 1);
            CHECK(dropped.items_count == 1);
        } else {
            CHECK(py.pack.unique_items == 0);
            CHECK(dropped.items_count == original.items_count);
        }
        checkGameInvariants();
    } else if (name == "inventory-drop-stack-abort") {
        driver.world.inventory("arrow", 2);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        Inventory_t const original = py.inventory[0];
        driver.keys(std::string("a") + ESCAPE);
        inventoryExecuteCommand('d');
        CHECK(py.pack.unique_items == 1 && py.inventory[0].items_count == original.items_count);
        CHECK(dg.floor[py.pos.y][py.pos.x].treasure_id == 0);
        checkGameInvariants();
    } else if (name == "equipment-replace-cursed-head") {
        driver.world.inventory("item:97", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &head = py.inventory[PlayerEquipment::Head];
        inventoryItemCopyTo(97, head);
        head.flags |= config::treasure::flags::TR_CURSED;
        py.equipment_count = 1;
        py.pack.weight += head.weight;

        driver.keys(std::string("a") + ESCAPE);
        inventoryExecuteCommand('w');

        CHECK(py.equipment_count == 1);
        CHECK(py.inventory[PlayerEquipment::Head].flags & config::treasure::flags::TR_CURSED);
        CHECK(messageContains(driver, "wielding"));
        CHECK(messageContains(driver, "appears to be cursed"));
    } else if (name == "inventory-wear-stack-pack-full") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int torch_id = -1;
        for (int i = 0; i < MAX_OBJECTS_IN_GAME; ++i)
            if (game_objects[i].category_id == TV_LIGHT && game_objects[i].sub_category_id == ITEM_GROUP_MIN) {
                torch_id = i;
                break;
            }
        CHECK(torch_id >= 0);
        const int dagger_id = WorldBuilder::itemId("dagger");
        py.pack.weight = 0;
        for (int i = 0; i < PlayerEquipment::Wield - 1; ++i) {
            inventoryItemCopyTo(dagger_id, py.inventory[i]);
            py.pack.weight += py.inventory[i].weight;
        }
        auto &stack = py.inventory[PlayerEquipment::Wield - 1];
        inventoryItemCopyTo(torch_id, stack);
        stack.items_count = 2;
        stack.misc_use = 50;
        py.pack.weight += stack.weight * stack.items_count;
        py.pack.unique_items = PlayerEquipment::Wield;

        auto &lit = py.inventory[PlayerEquipment::Light];
        inventoryItemCopyTo(torch_id, lit);
        lit.items_count = 1;
        lit.misc_use = 100;
        py.equipment_count = 1;
        py.pack.weight += lit.weight;

        driver.keys(std::string(1, (char) ('a' + PlayerEquipment::Wield - 1)) + ESCAPE + ESCAPE);
        inventoryExecuteCommand('w');

        CHECK(messageContains(driver, "You will have to drop something first."));
        CHECK(py.inventory[PlayerEquipment::Light].misc_use == 100);
        CHECK(stack.items_count == 2 && py.pack.unique_items == PlayerEquipment::Wield);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
    } else if (name == "inventory-uppercase-weights-header") {
        driver.world.inventory("ration", 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        config::options::show_inventory_weights = true;
        driver.keys(std::string(1, ESCAPE));
        inventoryExecuteCommand('I');
        config::options::show_inventory_weights = false;
        CHECK(py.pack.unique_items == 1);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
    } else if (name == "inventory-takeoff-from-inventory-screen") {
        driver.world.inventory("ration", 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int dagger_id = WorldBuilder::itemId("dagger");
        inventoryItemCopyTo(dagger_id, py.inventory[PlayerEquipment::Wield]);
        py.equipment_count = 1;
        py.pack.weight += py.inventory[PlayerEquipment::Wield].weight;

        // Show the pack first, then switch to Take off in the same session.
        driver.keys("ta ");
        inventoryExecuteCommand('i');

        CHECK(py.equipment_count == 0 && py.pack.unique_items == 2);
        CHECK(py.inventory[1].id == dagger_id);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
    } else if (name == "inventory-flip-equipment-and-drop") {
        driver.world.inventory("ration", 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int dagger_id = WorldBuilder::itemId("dagger");
        inventoryItemCopyTo(dagger_id, py.inventory[PlayerEquipment::Wield]);
        py.equipment_count = 1;
        py.pack.weight += py.inventory[PlayerEquipment::Wield].weight;

        // List the pack, flip to equipment, flip back, then abort the drop.
        driver.keys(std::string("*//") + ESCAPE);
        inventoryExecuteCommand('d');

        CHECK(py.pack.unique_items == 1 && py.inventory[0].id == WorldBuilder::itemId("ration"));
        CHECK(py.inventory[PlayerEquipment::Wield].id == dagger_id);
        CHECK(dg.floor[py.pos.y][py.pos.x].treasure_id == 0);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
    } else if (name == "inventory-drop-uppercase-decline") {
        driver.world.inventory("ration", 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("An");
        inventoryExecuteCommand('d');
        CHECK(py.pack.unique_items == 1);
        CHECK(dg.floor[py.pos.y][py.pos.x].treasure_id == 0);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
    } else if (name == "inventory-takeoff-uppercase-decline") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int dagger_id = WorldBuilder::itemId("dagger");
        inventoryItemCopyTo(dagger_id, py.inventory[PlayerEquipment::Wield]);
        py.equipment_count = 1;
        py.pack.weight = py.inventory[PlayerEquipment::Wield].weight;

        driver.keys(std::string("An") + ESCAPE);
        inventoryExecuteCommand('t');

        CHECK(py.equipment_count == 1 && py.pack.unique_items == 0);
        CHECK(py.inventory[PlayerEquipment::Wield].id == dagger_id);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
    } else if (name == "inventory-wear-resume-empty-header") {
        driver.world.inventory("dagger", 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);

        driver.keys("*a ");
        inventoryExecuteCommand('w');
        CHECK(py.inventory[PlayerEquipment::Wield].id == WorldBuilder::itemId("dagger"));
        CHECK(game.doing_inventory_command == 'w');

        // Resuming the wear command with nothing left to wield shows its header.
        screen_has_changed = false;
        driver.keys(std::string(2, ESCAPE));
        inventoryExecuteCommand('w');

        CHECK(messageContains(driver, "nothing to wear or wield"));
        CHECK(py.inventory[PlayerEquipment::Wield].id == WorldBuilder::itemId("dagger"));
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
    } else if (name == "inventory-equipment-resume-empty-header") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int dagger_id = WorldBuilder::itemId("dagger");
        inventoryItemCopyTo(dagger_id, py.inventory[PlayerEquipment::Wield]);
        py.equipment_count = 1;
        py.pack.weight = py.inventory[PlayerEquipment::Wield].weight;

        driver.keys("*a ");
        inventoryExecuteCommand('t');
        CHECK(py.equipment_count == 0 && py.pack.unique_items == 1);
        CHECK(game.doing_inventory_command == 't');

        // Resuming the takeoff command with empty equipment shows its header.
        screen_has_changed = false;
        driver.keys(std::string(2, ESCAPE));
        inventoryExecuteCommand('t');

        CHECK(messageContains(driver, "not using any equipment"));
        CHECK(py.inventory[0].id == dagger_id);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
    } else if (name == "equipment-takeoff" || name == "equipment-takeoff-cursed" || name == "equipment-unwield" || name == "equipment-unwield-cursed" ||
               name == "equipment-unwield-empty") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int dagger_id = WorldBuilder::itemId("dagger");
        if (name != "equipment-unwield-empty") {
            inventoryItemCopyTo(dagger_id, py.inventory[PlayerEquipment::Wield]);
            py.equipment_count = 1;
            py.pack.weight = py.inventory[PlayerEquipment::Wield].weight;
            if (name == "equipment-takeoff-cursed" || name == "equipment-unwield-cursed")
                py.inventory[PlayerEquipment::Wield].flags |= config::treasure::flags::TR_CURSED;
        }

        if (name == "equipment-takeoff" || name == "equipment-takeoff-cursed") {
            driver.keys(name == "equipment-takeoff-cursed" ? std::string("a ") + '\x1b' : "a");
            inventoryExecuteCommand('t');
            if (name == "equipment-takeoff") {
                CHECK(py.equipment_count == 0 && py.pack.unique_items == 1);
                CHECK(py.inventory[0].id == dagger_id);
            } else {
                CHECK(py.equipment_count == 1 && py.pack.unique_items == 0);
                CHECK(messageContains(driver, "it seems to be cursed"));
            }
        } else {
            inventoryExecuteCommand('x');
            if (name == "equipment-unwield") {
                CHECK(py.inventory[PlayerEquipment::Wield].category_id == TV_NOTHING);
                CHECK(py.inventory[PlayerEquipment::Auxiliary].id == dagger_id);
                CHECK(py.equipment_count == 1);
            } else if (name == "equipment-unwield-cursed") {
                CHECK(py.inventory[PlayerEquipment::Wield].id == dagger_id);
                CHECK(py.inventory[PlayerEquipment::Auxiliary].category_id == TV_NOTHING);
                CHECK(messageContains(driver, "appears to be cursed"));
            } else {
                CHECK(py.equipment_count == 0);
                CHECK(messageContains(driver, "wielding no weapons"));
            }
        }
        checkGameInvariants();
    } else if (name == "death-tomb" || name == "death-winner" || name == "death-winner-female" || name == "death-record-file" || name == "death-record-screen" ||
               name == "death-record-inventory" || name == "death-save" || name == "death-record-retry") {
        game.character_generated = name == "death-save";
        if (name == "death-save") {
            game.noscore = 1;
            game.character_saved = false;
        }
        game.total_winner = name == "death-winner" || name == "death-winner-female";
        playerSetGender(name != "death-winner-female");
        py.misc.name[0] = '\0';
        (void) strcpy(py.misc.name, "Coverage Tester");
        (void) strcpy(game.character_died_from, "a regression test");
        int initial_level = py.misc.level;
        int initial_gold = py.misc.au;
        if (name == "death-winner" || name == "death-winner-female")
            driver.keys(std::string(" ") + '\x1b');
        else if (name == "death-record-file")
            driver.keys("death-record.txt\n");
        else if (name == "death-record-screen")
            driver.keys(std::string("\n") + '\x1b');
        else if (name == "death-record-inventory")
            driver.keys(std::string("\n") + 'x' + std::string(100, ' '));
        else if (name == "death-save")
            driver.keys(std::string("\n") + '\x1b' + std::string(100, ' '));
        else if (name == "death-record-retry")
            driver.keys(std::string("missing-dir/death.txt\n") + '\x1b');
        else
            driver.keys(std::string(1, '\x1b'));

        bool exited = false;
        try {
            endGame();
        } catch (const TerminalExit &) {
            exited = true;
        }
        CHECK(exited);
        std::string screen = driver.terminal.screenText();
        if (name != "death-record-screen" && name != "death-record-inventory" && name != "death-save")
            CHECK(screen.find("Coverage Tester") != std::string::npos);
        if (name == "death-winner" || name == "death-winner-female") {
            CHECK(dg.current_level == 0);
            CHECK(py.misc.level > initial_level && py.misc.au == initial_gold + 250000);
            CHECK(std::string(game.character_died_from) == "Ripe Old Age");
            CHECK(screen.find("Magnificent") != std::string::npos);
            CHECK(screen.find(playerIsMale() ? "*King*" : "*Queen*") != std::string::npos);
        } else if (name == "death-tomb") {
            CHECK(screen.find("Character record?") != std::string::npos);
            CHECK(screen.find("a regression test") != std::string::npos);
        } else if (name == "death-record-file") {
            std::ifstream record_file("death-record.txt");
            CHECK(record_file.good());
            std::string record((std::istreambuf_iterator<char>(record_file)), std::istreambuf_iterator<char>());
            CHECK(record.find("Coverage Tester") != std::string::npos);
        } else if (name == "death-record-retry") {
            CHECK(messageContains(driver, "Can't open file missing-dir/death.txt"));
        } else if (name == "death-record-inventory") {
            CHECK(exited);
        } else if (name == "death-save") {
            CHECK(exited);
        } else {
            CHECK(screen.find("Name        :") != std::string::npos);
            CHECK(screen.find("Fighting") != std::string::npos);
        }
    } else if (name == "look-blind" || name == "look-image" || name == "look-empty" || name == "look-object" || name == "look-monster" || name == "look-unlit-monster") {
        driver.world.option("random_monsters", 0);
        if (name == "look-object")
            driver.world.object("dagger", start.player.y, start.player.x + 2, 1);
        else if (name == "look-monster" || name == "look-unlit-monster")
            driver.world.monster("giant_white_centipede", start.player.y, start.player.x + 2, 10, 500);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        if (name == "look-blind")
            py.flags.blind = 1;
        else if (name == "look-image")
            py.flags.image = 1;
        else if (name == "look-monster" || name == "look-unlit-monster")
            monsters[dg.floor[start.player.y][start.player.x + 2].creature_id].lit = name == "look-monster";

        if (name == "look-empty")
            driver.keys("6");
        else if (name == "look-object" || name == "look-monster")
            driver.keys(std::string("6") + '\x1b');
        else if (name == "look-unlit-monster")
            driver.keys("6");
        look();
        if (name == "look-blind")
            CHECK(messageContains(driver, "You can't see a damn thing"));
        else if (name == "look-image")
            CHECK(messageContains(driver, "You can't believe what you are seeing"));
        else if (name == "look-empty" || name == "look-unlit-monster")
            CHECK(messageContains(driver, "You see nothing of interest in that direction"));
        else {
            CHECK(messageContains(driver, "--Aborting look--"));
        }
    } else if (name == "search-toggle") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int turn = dg.game_turn;
        driver.keys("S");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK((py.flags.status & config::player::status::PY_SEARCH) != 0u);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("S");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK((py.flags.status & config::player::status::PY_SEARCH) == 0u);
        CHECK(dg.game_turn == turn);
    } else if (name == "map-blind" || name == "map-no-light" || name == "map-locate-cancel") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        Coord_t player = py.pos;
        int turn = dg.game_turn;
        if (name == "map-blind")
            py.flags.blind = 1;
        else if (name == "map-no-light") {
            py.inventory[PlayerEquipment::Light].misc_use = 0;
            py.carrying_light = false;
            dg.floor[py.pos.y][py.pos.x].temporary_light = false;
            dg.floor[py.pos.y][py.pos.x].permanent_light = false;
        }
        driver.keys(name == "map-locate-cancel" ? std::string("L     ") + '\x1b' : "L");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pos.y == player.y && py.pos.x == player.x);
        CHECK(dg.game_turn == turn);
        if (name == "map-blind" || name == "map-no-light")
            CHECK(driver.terminal.screenText().find("You can't see your map.") != std::string::npos);
    } else if (name == "heroism-timers") {
        int max_hp = py.misc.max_hp;
        int current_hp = py.misc.current_hp;
        int bth = py.misc.bth;
        int bow_bth = py.misc.bth_with_bows;
        py.flags.heroism = 2;
        py.flags.super_heroism = 2;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        CHECK(py.flags.heroism == 1 && py.flags.super_heroism == 1);
        CHECK((py.flags.status & config::player::status::PY_HERO) != 0u);
        CHECK((py.flags.status & config::player::status::PY_SHERO) != 0u);
        CHECK(py.misc.max_hp == max_hp + 30 && py.misc.bth == bth + 36 && py.misc.bth_with_bows == bow_bth + 36);

        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        CHECK(py.flags.heroism == 0 && py.flags.super_heroism == 0);
        CHECK((py.flags.status & (config::player::status::PY_HERO | config::player::status::PY_SHERO)) == 0u);
        CHECK(py.misc.max_hp == max_hp && py.misc.current_hp == current_hp);
        CHECK(py.misc.bth == bth && py.misc.bth_with_bows == bow_bth);
    } else if (name == "quit-cancel" || name == "quit-confirmed") {
        game.character_generated = false;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(name == "quit-cancel" ? std::string(1, CTRL_KEY('K')) + 'n' : std::string(1, CTRL_KEY('K')) + "y" + '\x1b');
        DungeonStep result = driver.step();
        if (name == "quit-cancel") {
            CHECK(result == DungeonStep::ActionCompleted);
            CHECK(!game.character_is_dead && !dg.generate_new_level);
        } else {
            CHECK(result == DungeonStep::Exited);
            CHECK(game.character_is_dead && dg.generate_new_level);
            CHECK(std::string(game.character_died_from) == "Quitting");
        }
    } else if (name == "previous-message") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        printMessage("Stored history entry");
        driver.keys(std::string(1, CTRL_KEY('P')));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        std::string screen = driver.terminal.screenText();
        CHECK(screen.find(">Stored history entry") != std::string::npos);
    } else if (name == "free-actions") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int turn = dg.game_turn;
        uint32_t seed = getRandomSeed();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        CHECK(dg.game_turn == turn && getRandomSeed() == seed);
        driver.keys("8");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(dg.game_turn == turn);
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(dg.game_turn == turn && py.pos.x == start.player.x + 1);
    } else if (name == "menus") {
        driver.keys("=\033");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(driver.snapshot().player.x == start.player.x);
        CHECK(driver.terminal.cell(py.pos.y - dg.panel.row_prt, py.pos.x - dg.panel.col_prt).glyph == '@');
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(dg.game_turn == start.turn + 1);
    } else if (name == "status-once") {
        py.flags.poisoned = 3;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int hp = py.misc.current_hp;
        CHECK(py.flags.poisoned == 2);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        CHECK(py.flags.poisoned == 2 && py.misc.current_hp == hp);
        driver.keys("8");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.flags.poisoned == 2 && py.misc.current_hp == hp);
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.flags.poisoned == 2);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        CHECK(py.flags.poisoned == 1);
    } else if (name == "turn-status-expiration") {
        int max_hp = py.misc.max_hp;
        int bth = py.misc.bth;
        int bow_bth = py.misc.bth_with_bows;
        int armor = py.misc.ac;
        int display_armor = py.misc.display_ac;
        inventoryItemCopyTo(364, py.inventory[PlayerEquipment::Light]);
        py.pack.weight += py.inventory[PlayerEquipment::Light].weight;
        ++py.equipment_count;
        py.inventory[PlayerEquipment::Light].misc_use = 1;
        py.carrying_light = true;
        py.flags.food = 999;
        py.flags.food_digested = 2;
        py.flags.heroism = py.flags.super_heroism = 1;
        py.flags.blind = py.flags.confused = py.flags.afraid = py.flags.poisoned = 1;
        py.flags.fast = py.flags.slow = 1;
        py.flags.image = py.flags.paralysis = 1;
        py.flags.protect_evil = py.flags.invulnerability = py.flags.blessed = 1;
        py.flags.heat_resistance = py.flags.cold_resistance = 1;
        py.flags.detect_invisible = py.flags.timed_infra = 1;
        py.flags.word_of_recall = 2;
        py.flags.status |= config::player::status::PY_PARALYSED | config::player::status::PY_SPEED | config::player::status::PY_ARMOR |
                           config::player::status::PY_STATS | config::player::status::PY_STR | config::player::status::PY_INT | config::player::status::PY_WIS |
                           config::player::status::PY_DEX | config::player::status::PY_CON | config::player::status::PY_CHR | config::player::status::PY_HP |
                           config::player::status::PY_MANA | config::player::status::PY_STUDY;

        // Expiring effects page several status messages before command input resumes.
        driver.keys(std::string(80, ' '));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.flags.food == 997 && (py.flags.status & config::player::status::PY_WEAK) != 0u);
        CHECK(py.inventory[PlayerEquipment::Light].misc_use == 0 && !py.carrying_light);
        CHECK(py.flags.heroism == 0 && py.flags.super_heroism == 0 && py.misc.max_hp == max_hp);
        CHECK(py.misc.bth == bth && py.misc.bth_with_bows == bow_bth);
        CHECK(py.flags.blind == 0 && py.flags.confused == 0 && py.flags.afraid == 0 && py.flags.poisoned == 0);
        CHECK(py.flags.fast == 0 && py.flags.slow == 0 && py.flags.image == 0 && py.flags.paralysis == 0);
        CHECK(py.flags.protect_evil == 0 && py.flags.invulnerability == 0 && py.flags.blessed == 0);
        CHECK(py.flags.heat_resistance == 0 && py.flags.cold_resistance == 0 && py.flags.detect_invisible == 0 && py.flags.timed_infra == 0);
        CHECK(py.flags.word_of_recall == 1);
        CHECK(py.misc.ac == armor && py.misc.display_ac == display_armor);
        CHECK((py.flags.status & (config::player::status::PY_PARALYSED | config::player::status::PY_HERO | config::player::status::PY_SHERO |
                                  config::player::status::PY_BLIND | config::player::status::PY_CONFUSED | config::player::status::PY_FEAR |
                                  config::player::status::PY_POISONED | config::player::status::PY_FAST | config::player::status::PY_SLOW |
                                  config::player::status::PY_INVULN | config::player::status::PY_BLESSED | config::player::status::PY_DET_INV |
                                  config::player::status::PY_TIM_INFRA | config::player::status::PY_SPEED | config::player::status::PY_ARMOR |
                                  config::player::status::PY_STATS | config::player::status::PY_HP | config::player::status::PY_MANA)) == 0u);
        CHECK(messageContains(driver, "Your light has gone out!") && messageContains(driver, "The veil of darkness lifts."));
        CHECK(messageContains(driver, "The heroism wears off.") && messageContains(driver, "The super heroism wears off."));
        CHECK(messageContains(driver, "The prayer has expired.") && messageContains(driver, "You no longer feel safe from evil."));
        checkGameInvariants();
    } else if (name == "turn-rest-expiration") {
        py.flags.rest = 1;
        py.flags.status |= config::player::status::PY_REST;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        CHECK(py.flags.rest == 0 && (py.flags.status & config::player::status::PY_REST) == 0u);
    } else if (name == "turn-light-ignition") {
        inventoryItemCopyTo(364, py.inventory[PlayerEquipment::Light]);
        py.pack.weight += py.inventory[PlayerEquipment::Light].weight;
        ++py.equipment_count;
        py.inventory[PlayerEquipment::Light].misc_use = 2;
        py.carrying_light = false;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        CHECK(py.inventory[PlayerEquipment::Light].misc_use == 1 && py.carrying_light);
    } else if (name == "word-recall-up" || name == "word-recall-down") {
        dg.current_level = name == "word-recall-up" ? 1 : 0;
        py.misc.max_dungeon_depth = 6;
        py.flags.word_of_recall = 1;
        CHECK(driver.step() == DungeonStep::LevelChanged);
        CHECK(dg.generate_new_level && py.flags.word_of_recall == 0 && py.flags.paralysis == 1);
        CHECK(dg.current_level == (name == "word-recall-up" ? 0 : 6));
        CHECK(messageContains(driver, name == "word-recall-up" ? "You feel yourself yanked upwards!" : "You feel yourself yanked downwards!"));
    } else if (name == "interrupt") {
        driver.run(6);
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        driver.scheduleInterrupt(2);
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.running_tracker != 0);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        CHECK(py.running_tracker == 0);
        CHECK(py.pos.x == start.player.x + 2);
        int turn = dg.game_turn;
        CHECK(driver.step() == DungeonStep::NeedsInput && dg.game_turn == turn);
        driver.keys("4");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.x == start.player.x + 1);
    } else if (name == "step-budget") {
        driver.keys("      ");
        bool failed = false;
        try {
            driver.advance(3);
        } catch (const std::runtime_error &error) {
            failed = std::string(error.what()).find("step budget") != std::string::npos;
        }
        CHECK(failed);
    } else if (name == "level-change" || name == "level-change-down" || name == "stairs-invalid-up" || name == "stairs-invalid-down") {
        bool up = name == "level-change" || name == "stairs-invalid-up";
        bool valid_stair = name == "level-change" || name == "level-change-down";
        if (valid_stair) {
            dg.floor[py.pos.y][py.pos.x].treasure_id = 1;
            game.treasure.list[1].category_id = up ? TV_UP_STAIR : TV_DOWN_STAIR;
        }
        driver.keys(up ? "<" : ">");
        if (valid_stair) {
            CHECK(driver.step() == DungeonStep::LevelChanged);
            CHECK(dg.current_level == (up ? 0 : 2));
        } else {
            CHECK(driver.step() == DungeonStep::ActionCompleted);
            CHECK(dg.current_level == 1);
            CHECK(messageContains(driver, up ? "I see no up staircase here." : "I see no down staircase here."));
        }
    } else if (name == "exit") {
        driver.keys(std::string(1, CTRL_KEY('X')) + "  ");
        CHECK(driver.step() == DungeonStep::Exited);
        CHECK(dg.game_turn == -1);
        FILE *saved = fopen("game.sav", "rb");
        CHECK(saved != nullptr);
        CHECK(fgetc(saved) == 5);
        fclose(saved);
        CHECK(driver.step() == DungeonStep::Exited);
    } else if (name == "empty-save" || name == "truncated-header" || name == "incompatible-save") {
        config::files::save_game = "invalid.sav";
        FILE *file = fopen("invalid.sav", "wb");
        CHECK(file != nullptr);
        if (name == "truncated-header")
            fputc(5, file);
        if (name == "incompatible-save") {
            const unsigned char header[] = {99, 0, 0, 0};
            fwrite(header, 1, sizeof(header), file);
        }
        fclose(file);
        dg.game_turn = -1;
        driver.keys(" ");
        bool generate = false, exited = false;
        try {
            loadGame(generate);
        } catch (const TerminalExit &) {
            exited = true;
        }
        CHECK(exited);
        CHECK(driver.terminal.screenText().find("Please try again without that save file.") != std::string::npos);
    } else if (name == "memory-terminal-edges") {
        MemoryTerminal terminal;
        CHECK(terminal.initialize());
        terminal.text("a\rB\tC");
        CHECK(terminal.cell(0, 0).glyph == 'B');
        CHECK(terminal.cell(0, 1).glyph == ' ');
        CHECK(terminal.cell(0, 8).glyph == 'C');
        terminal.saveScreen();
        terminal.clear();
        terminal.restoreScreen();
        CHECK(terminal.cell(0, 8).glyph == 'C');

        MemoryTerminal unsaved_terminal;
        bool restore_failed = false;
        try {
            unsaved_terminal.restoreScreen();
        } catch (const std::runtime_error &error) {
            restore_failed = std::string(error.what()) == "No saved screen";
        }
        CHECK(restore_failed);

        bool bounds_failed = false;
        try {
            (void) terminal.cell(-1, 0);
        } catch (const std::runtime_error &error) {
            bounds_failed = std::string(error.what()).find("Screen coordinate out of bounds") != std::string::npos;
        }
        CHECK(bounds_failed);

        terminal.timeout();
        bool timeout_failed = false;
        try {
            (void) terminal.read(-1);
        } catch (const std::runtime_error &error) {
            timeout_failed = std::string(error.what()) == "Scripted timeout during blocking input";
        }
        CHECK(timeout_failed);
        terminal.moveTo(MemoryTerminal::height - 1, MemoryTerminal::width - 1);
        TerminalCell last_cell;
        last_cell.glyph = 'Z';
        terminal.put(last_cell);
        TerminalPosition const cursor = terminal.cursor();
        CHECK(cursor.y == MemoryTerminal::height - 1 && cursor.x == MemoryTerminal::width - 1);
        CHECK(terminal.screenText().find('C') != std::string::npos);
    } else if (name == "game-driver-edges") {
        bool duplicate_load_failed = false;
        try {
            driver.load("fixtures/corridor.txt");
        } catch (const std::runtime_error &error) {
            duplicate_load_failed = std::string(error.what()).find("fresh process") != std::string::npos;
        }
        CHECK(duplicate_load_failed);

        bool invalid_run_failed = false;
        try {
            driver.run(5);
        } catch (const std::runtime_error &error) {
            invalid_run_failed = std::string(error.what()) == "Invalid running direction";
        }
        CHECK(invalid_run_failed);

        bool invalid_interrupt_failed = false;
        try {
            driver.scheduleInterrupt(0);
        } catch (const std::runtime_error &error) {
            invalid_interrupt_failed = std::string(error.what()) == "Interrupt offset must be positive";
        }
        CHECK(invalid_interrupt_failed);

        {
            GameDriver uninitialized_driver;
            bool step_before_load_failed = false;
            try {
                (void) uninitialized_driver.step();
            } catch (const std::runtime_error &error) {
                step_before_load_failed = std::string(error.what()).find("Load a scenario") != std::string::npos;
            }
            CHECK(step_before_load_failed);
            bool empty_advance_failed = false;
            try {
                (void) uninitialized_driver.advance(0);
            } catch (const std::runtime_error &error) {
                empty_advance_failed = std::string(error.what()).find("Step budget") != std::string::npos;
            }
            CHECK(empty_advance_failed);
        }

        {
            GameDriver waiting_driver;
            waiting_driver.load("fixtures/corridor.txt");
            CHECK(waiting_driver.advance(1, false) == DungeonStep::NeedsInput);
        }

        driver.world.monster("giant_white_centipede", 8, 24, 5, 0);
        driver.world.monster("giant_white_centipede", 8, 26, 5, 0);
        driver.keys("6");
        DungeonStep const advanced = driver.advance(5, true);
        CHECK(advanced == DungeonStep::ActionCompleted || advanced == DungeonStep::TurnCompleted);
        printMessage("driver edge one");
        printMessage("driver edge two");
        CHECK(driver.stateJson().find("driver edge two") != std::string::npos);
        CHECK(std::strcmp(stepName(static_cast<DungeonStep>(99)), "unknown") == 0);

        bool artifact_write_failed = false;
        try {
            driver.writeArtifacts("missing-directory/artifacts");
        } catch (const std::runtime_error &error) {
            artifact_write_failed = std::string(error.what()).find("Cannot write artifact") != std::string::npos;
        }
        CHECK(artifact_write_failed);

        CHECK(createTestDirectory("failure-state.json"));
        bool unwound = false;
        try {
            GameDriver failed_cleanup_driver;
            failed_cleanup_driver.load("fixtures/corridor.txt");
            throw std::runtime_error("exercise failure cleanup");
        } catch (const std::runtime_error &) {
            unwound = true;
        }
        CHECK(unwound);
        CHECK(removeTestDirectory("failure-state.json"));
    } else if (name == "treasure-magic-counters") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int item_id = popt();
        inventoryItemCopyTo(WorldBuilder::itemId("arrow"), game.treasure.list[item_id]);
        game.treasure.list[item_id].category_id = TV_ARROW;
        missiles_counter = SHRT_MAX;
        magicTreasureMagicalAbility(item_id, 100);
        CHECK(missiles_counter == -SHRT_MAX - 1);
    } else if (name == "inventory-long-descriptions") {
        driver.world.inventory("item:50", 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        auto &packed = py.inventory[0];
        itemReplaceInscription(packed, "abcdefghijkl");
        packed.identification |= config::identification::ID_MAGIK | config::identification::ID_EMPTY | config::identification::ID_DAMD;

        clearScreen();
        CHECK(displayInventoryItems(0, 0, true, 75, CNIL) == 0);

        auto &wielded = py.inventory[PlayerEquipment::Wield];
        inventoryItemCopyTo(50, wielded);
        itemReplaceInscription(wielded, "abcdefghijkl");
        wielded.identification |= config::identification::ID_MAGIK | config::identification::ID_EMPTY | config::identification::ID_DAMD;
        wielded.weight = 30000;
        py.equipment_count = 1;
        py.pack.weight = wielded.weight;

        clearScreen();
        CHECK(displayEquipment(false, 50) == 0);
        const std::string screen = driver.terminal.screenText();
        CHECK(screen.find("Just lifting") != std::string::npos);
    } else if (name == "inventory-ring-left-empty") {
        driver.world.inventory("item:142", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &right = py.inventory[PlayerEquipment::Right];
        inventoryItemCopyTo(141, right);
        py.equipment_count = 1;
        py.pack.weight += right.weight;

        driver.keys("a");
        inventoryExecuteCommand('w');

        CHECK(py.inventory[PlayerEquipment::Left].id == 142);
        CHECK(right.id == 141);
        CHECK(py.pack.unique_items == 0);
    } else if (name == "inventory-ring-hand-right") {
        driver.world.inventory("item:142", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &left = py.inventory[PlayerEquipment::Left];
        auto &right = py.inventory[PlayerEquipment::Right];
        inventoryItemCopyTo(140, left);
        inventoryItemCopyTo(141, right);
        py.equipment_count = 2;
        py.pack.weight += left.weight + right.weight;

        driver.keys("ar");
        inventoryExecuteCommand('w');

        CHECK(left.id == 140 && right.id == 142);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].id == 141);
    } else
        throw std::runtime_error("Unknown headless scenario: " + name);
}
int main(int argc, char **argv) {
    return runTest(argc, argv, test);
}
