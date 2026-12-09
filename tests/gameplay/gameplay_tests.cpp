// SPDX-License-Identifier: GPL-3.0-or-later
#include <fstream>
#include "headers.h"
#include "input.h"
#include "check.h"

#include "world.h"
#include "game_driver.h"
#include "game_invariants.h"
#include "fixed_clock.h"
#include "version.h"
#include "scores.h"
#include <algorithm>
#include <csetjmp>
#include <csignal>
#include <clocale>
#include <cstdio>
#include <iterator>
#include <vector>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/wait.h>
#endif

void monsterExecuteCastingOfSpell(Monster_t &monster, int monster_id, int spell_id, uint8_t level, char *monster_name, char *death_description);

class ReturningMemoryTerminal : public MemoryTerminal {
  public:
    void exitGame() override {}
};

class EscapeOnPromptTerminal : public MemoryTerminal {
  public:
    int fallback_reads = 0;

    TerminalInput read(int timeout_ms) override {
        if (MemoryTerminal::inputReady())
            return MemoryTerminal::read(timeout_ms);
        if (timeout_ms >= 0)
            return {TerminalInputKind::Timeout};
        ++fallback_reads;
        return {TerminalInputKind::Key, ESCAPE};
    }

    void unread(unsigned char) override {}
};

class EndOfInputInterruptTerminal : public MemoryTerminal {
  public:
    TerminalInput pollInterrupt(int) override {
        return {TerminalInputKind::EndOfInput};
    }
};

class ScopedTerminalBackend {
    TerminalBackend *previous;

  public:
    explicit ScopedTerminalBackend(TerminalBackend *backend) : previous(&terminalBackend()) {
        setTerminalBackend(backend);
    }
    ~ScopedTerminalBackend() {
        setTerminalBackend(previous);
    }
};

class AutoQuitTerminal : public MemoryTerminal {
    int fallback_reads = 0;

  public:
    explicit AutoQuitTerminal(const std::string &initial_keys = "") {
        keys(initial_keys);
    }

    TerminalInput read(int timeout_ms) override {
        if (MemoryTerminal::inputReady())
            return MemoryTerminal::read(timeout_ms);
        std::string screen = screenText();
        if (screen.find("Do you really want to quit?") != std::string::npos)
            return {TerminalInputKind::Key, 'y'};
        if (screen.find("Character record?") != std::string::npos)
            return {TerminalInputKind::Key, ESCAPE};
        if (screen.find("Press ? for help") != std::string::npos)
            return {TerminalInputKind::Key, (unsigned char) (config::options::use_roguelike_keys ? 'Q' : CTRL_KEY('K'))};
        if (++fallback_reads > 200)
            throw std::runtime_error("Startup terminal exhausted scripted input: " + screen);
        return {TerminalInputKind::Key, ' '};
    }
};


static void writeScoreFixture(const std::string &path, const std::vector<HighScore_t> &entries) {
    FILE *file = fopen(path.c_str(), "wb");
    CHECK(file != nullptr);
    CHECK(putc(CURRENT_VERSION_MAJOR, file) != EOF);
    CHECK(putc(CURRENT_VERSION_MINOR, file) != EOF);
    CHECK(putc(CURRENT_VERSION_PATCH, file) != EOF);
    setFileptr(file);
    for (const HighScore_t &entry : entries)
        saveHighScore(entry);
    CHECK(fclose(file) == 0);
}

static HighScore_t scoreFixture(int points, const char *died_from, int birth_date = 1) {
    HighScore_t entry{};
    entry.points = points;
    entry.birth_date = birth_date;
    entry.gender = 'M';
    entry.race = py.misc.race_id;
    entry.character_class = py.misc.class_id;
    std::strcpy(entry.name, "Fixture Hero");
    std::strcpy(entry.died_from, died_from);
    return entry;
}

class WizardDeclineTerminal : public MemoryTerminal {
  public:
    TerminalInput read(int timeout_ms) override {
        if (MemoryTerminal::inputReady())
            return MemoryTerminal::read(timeout_ms);
        std::string screen = screenText();
        if (screen.find("The game will not be scored if you enter wizard mode.") != std::string::npos)
            return {TerminalInputKind::Key, 'n'};
        if (screen.find("Character record?") != std::string::npos)
            return {TerminalInputKind::Key, ESCAPE};
        if (screen.find("Press ? for help") != std::string::npos)
            return {TerminalInputKind::Key, CTRL_KEY('K')};
        return {TerminalInputKind::Key, ' '};
    }
};

class AutoSpaceTerminal : public MemoryTerminal {
  public:
    TerminalInput read(int timeout_ms) override {
        if (MemoryTerminal::inputReady())
            return MemoryTerminal::read(timeout_ms);
        return {TerminalInputKind::Key, ' '};
    }
};

static std::jmp_buf abort_environment;
static volatile std::sig_atomic_t abort_was_caught = 0;

static void catchAbort(int) {
    abort_was_caught = 1;
    std::longjmp(abort_environment, 1);
}

static bool messageContains(const GameDriver &driver, const std::string &text) {
    auto state = driver.snapshot();
    for (const auto &message : state.messages)
        if (message.find(text) != std::string::npos)
            return true;
    return false;
}

static bool acceptAnyDungeonFeature(int) {
    return true;
}

static int addCombatant(GameDriver &driver, const std::string &kind, int hp, int sleep) {
    Coord_t player = py.pos;
    driver.world.option("random_monsters", 0);
    driver.world.player("max_hp", 20000);
    driver.world.player("hp", 20000);
    driver.world.monster(kind, player.y, player.x + 1, hp, sleep);
    return dg.floor[player.y][player.x + 1].creature_id;
}

static void castMonsterSpell(int monster_id, uint32_t spell) {
    creatures_list[monsters[monster_id].creature_id].spells = config::monsters::spells::CS_FREQ | spell;
    monsters[monster_id].speed = 1;
    monsters[monster_id].sleep_count = 0;
    monsters[monster_id].lit = true;
    uint32_t seed = 1;
    for (; seed < 10000; ++seed) {
        setRandomSeed(seed);
        if (randomNumber((int) config::monsters::spells::CS_FREQ) == 1)
            break;
    }
    setRandomSeed(seed);
    updateMonsters(true);
}

static void prepareCombatAction(GameDriver &driver, uint32_t seed, const std::string &key) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(key + "          ");
    CHECK(driver.step() == DungeonStep::TurnCompleted);
}

static void prepareBashAction(GameDriver &driver, uint32_t seed) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys("B6          ");
    CHECK(driver.step() == DungeonStep::TurnCompleted);
}

static void equipDiggingTool(int item_id, int misc_use) {
    Inventory_t &tool = py.inventory[PlayerEquipment::Wield];
    inventoryItemCopyTo(item_id, tool);
    tool.misc_use = (int16_t) misc_use;
    py.pack.weight += tool.weight;
    ++py.equipment_count;
}

static void equipWornItem(PlayerEquipment slot, int item_id) {
    Inventory_t &armor = py.inventory[slot];
    inventoryItemCopyTo(item_id, armor);
    py.pack.weight += armor.weight;
    ++py.equipment_count;
}

static PlayerEquipment scrollArmorSlot(const std::string &name) {
    if (name.size() >= 4 && name.compare(name.size() - 4, 4, "-arm") == 0)
        return PlayerEquipment::Arm;
    if (name.size() >= 6 && name.compare(name.size() - 6, 6, "-outer") == 0)
        return PlayerEquipment::Outer;
    if (name.size() >= 5 && name.compare(name.size() - 5, 5, "-head") == 0)
        return PlayerEquipment::Head;
    if (name.size() >= 6 && name.compare(name.size() - 6, 6, "-hands") == 0)
        return PlayerEquipment::Hands;
    if (name.size() >= 5 && name.compare(name.size() - 5, 5, "-feet") == 0)
        return PlayerEquipment::Feet;
    return PlayerEquipment::Body;
}

static int scrollArmorItem(PlayerEquipment slot) {
    switch (slot) {
        case PlayerEquipment::Arm:
            return 126;
        case PlayerEquipment::Outer:
            return 123;
        case PlayerEquipment::Head:
            return 94;
        case PlayerEquipment::Hands:
            return 124;
        case PlayerEquipment::Feet:
            return 91;
        default:
            return 112;
    }
}

static uint32_t seedForRandomOne(int bound, bool choose_one) {
    for (uint32_t seed = 1; seed < 10000; ++seed) {
        setRandomSeed(seed);
        if ((randomNumber(bound) == 1) == choose_one)
            return seed;
    }
    throw std::runtime_error("Could not find deterministic random seed");
}

static std::string wizardObjectInput(char confirmation) {
    return std::string(" 10\nx\n1\n10\n1\n1\n4\n1\n1\n0\n0\n0\n0\n100\n1\n") + confirmation + "  ";
}

static std::string wizardObjectInvalidNumbers() {
    return " x\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\n0\nx\nx\nn  ";
}

static std::string wizardCharacterAdjustmentInput(const std::vector<std::string> &values) {
    std::string input;
    for (const auto &value : values)
        input += value + "\n";
    input += ESCAPE;
    return input;
}

static int makeTestDirectory(const char *path) {
#ifdef _WIN32
    return _mkdir(path);
#else
    return mkdir(path, 0700);
#endif
}

static int removeTestDirectory(const char *path) {
#ifdef _WIN32
    return _rmdir(path);
#else
    return rmdir(path);
#endif
}

static void prepareMageSpell(GameDriver &driver, int book_id, int spell_id, int level) {
    driver.world.option("random_monsters", 0);
    if (book_id >= 0)
        driver.world.inventory("item:" + std::to_string(book_id), 1);
    py.misc.class_id = 1;
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    py.misc.level = (uint16_t) level;
    py.stats.used[PlayerAttr::A_INT] = 18;
    py.misc.current_mana = py.misc.mana = 100;
    py.flags.spells_learnt = spell_id >= 0 ? (uint32_t) (1u << spell_id) : 0;
    py.flags.spells_worked = 0;
    if (spell_id >= 0)
        py.flags.spells_learned_order[0] = (uint8_t) spell_id;
}

static void prepareTunnelAction(GameDriver &driver, uint32_t seed, char direction = '6', DungeonStep expected = DungeonStep::TurnCompleted) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(std::string("T") + direction + "          ");
    CHECK(driver.step() == expected);
}

static void clearRunningTestArea(Coord_t center) {
    for (int y = center.y - 2; y <= center.y + 2; ++y) {
        for (int x = center.x - 2; x <= center.x + 3; ++x) {
            Tile_t &tile = dg.floor[y][x];
            tile.feature_id = TILE_CORR_FLOOR;
            tile.treasure_id = 0;
            tile.creature_id = y == center.y && x == center.x ? 1 : 0;
            tile.temporary_light = false;
            tile.permanent_light = false;
            tile.perma_lit_room = false;
            tile.field_mark = false;
        }
    }
}

static void prepareEatAction(GameDriver &driver, uint32_t seed, const std::string &keys = "Ea          ", DungeonStep expected = DungeonStep::TurnCompleted) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

static void prepareQuaffAction(GameDriver &driver, uint32_t seed, const std::string &keys = "qa          ", DungeonStep expected = DungeonStep::TurnCompleted) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

static void prepareStaffAction(GameDriver &driver, uint32_t seed, const std::string &keys = "ua          ", DungeonStep expected = DungeonStep::TurnCompleted) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

static void prepareWandAction(GameDriver &driver, uint32_t seed, const std::string &keys = "aa6          ", DungeonStep expected = DungeonStep::TurnCompleted) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

static void prepareScrollAction(GameDriver &driver, uint32_t seed, const std::string &keys = "ra          ", DungeonStep expected = DungeonStep::TurnCompleted) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

static void preparePrayerAction(GameDriver &driver, uint32_t seed, const std::string &keys = "pab          ", DungeonStep expected = DungeonStep::TurnCompleted) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

static int prayerChoiceForScenario(const std::string &name) {
    if (name == "prayer-detect-evil")
        return 0;
    if (name == "prayer-bless")
        return 2;
    if (name == "prayer-remove-fear")
        return 3;
    if (name == "prayer-call-light")
        return 4;
    if (name == "prayer-find-traps")
        return 5;
    if (name == "prayer-find-doors")
        return 6;
    if (name == "prayer-slow-poison")
        return 7;
    if (name == "prayer-blind-creature" || name == "prayer-blind-creature-cancel")
        return 8;
    if (name == "prayer-portal")
        return 9;
    if (name == "prayer-cure-medium")
        return 10;
    if (name == "prayer-chant")
        return 11;
    if (name == "prayer-sanctuary")
        return 12;
    if (name == "prayer-create-food" || name == "prayer-create-food-occupied")
        return 13;
    if (name == "prayer-remove-curse")
        return 14;
    if (name == "prayer-resist-heat-cold")
        return 15;
    if (name == "prayer-neutralize-poison")
        return 16;
    if (name == "prayer-orb" || name == "prayer-orb-cancel")
        return 17;
    if (name == "prayer-repeat")
        return 0;
    if (name == "prayer-cure-serious")
        return 18;
    if (name == "prayer-sense-invisible")
        return 19;
    if (name == "prayer-protect-evil")
        return 20;
    if (name == "prayer-earthquake")
        return 21;
    if (name == "prayer-map-area")
        return 22;
    if (name == "prayer-cure-critical")
        return 23;
    if (name == "prayer-turn-undead")
        return 24;
    if (name == "prayer-prayer")
        return 25;
    if (name == "prayer-dispel-undead")
        return 26;
    if (name == "prayer-heal")
        return 27;
    if (name == "prayer-dispel-evil")
        return 28;
    if (name == "prayer-glyph")
        return 29;
    if (name == "prayer-concentration" || name == "prayer-holy-word" || name == "prayer-holy-word-extend")
        return 30;
    return 1;
}

static void test(const std::string &name) {
    GameDriver driver;
    const char *fixture = name == "junction" ? "fixtures/junction.txt" : name == "corner" ? "fixtures/corner.txt" : "fixtures/corridor.txt";
    if (name == "save-roundtrip" || name == "load-fixture" || name == "load-alive-attempt" || name == "load-old-version" || name == "missing-save")
        loadWorld(fixture);
    else
        driver.load(fixture);
    Coord_t start = py.pos;
    if (name == "identification-edges") {
        driver.keys(std::string(1, ESCAPE));
        identifyGameObject();

        Inventory_t invalid{};
        invalid.id = WorldBuilder::itemId("ration");
        invalid.category_id = 255;
        obj_desc_t description{};
        itemDescription(description, invalid, true);
        CHECK(std::strcmp(description, "Error in objdes()") == 0);
        itemSetAsTried(invalid);

        int bow_id = -1;
        int staff_id = -1;
        int weapon_id = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            if (game_objects[id].category_id == TV_BOW && bow_id < 0)
                bow_id = id;
            if (game_objects[id].category_id == TV_STAFF && staff_id < 0)
                staff_id = id;
            if (game_objects[id].category_id == TV_SWORD && weapon_id < 0)
                weapon_id = id;
        }
        CHECK(bow_id >= 0 && staff_id >= 0 && weapon_id >= 0);
        for (int value : {1, 3, 4}) {
            Inventory_t bow{};
            inventoryItemCopyTo(bow_id, bow);
            bow.misc_use = (int16_t) value;
            itemDescription(description, bow, true);
            CHECK(std::string(description).find("(x") != std::string::npos);
        }

        Inventory_t staff{};
        inventoryItemCopyTo(staff_id, staff);
        staff.identification = config::identification::ID_KNOWN2;
        itemSetAsIdentified(staff.category_id, staff.sub_category_id);
        itemDescription(description, staff, true);
        CHECK(description[0] != '\0');

        Inventory_t weapon{};
        inventoryItemCopyTo(weapon_id, weapon);
        weapon.identification = config::identification::ID_KNOWN2;
        weapon.to_hit = 1;
        weapon.flags = config::treasure::flags::TR_STR;
        weapon.misc_use = 2;
        itemDescription(description, weapon, true);
        CHECK(std::string(description).find("to STR") != std::string::npos);
        weapon.misc_use = -2;
        itemDescription(description, weapon, true);
        CHECK(std::string(description).find("-2 to STR") != std::string::npos);
        weapon.flags = config::treasure::flags::TR_STEALTH;
        weapon.misc_use = 2;
        itemDescription(description, weapon, true);
        CHECK(std::string(description).find("to stealth") != std::string::npos);
        weapon.misc_use = -2;
        itemDescription(description, weapon, true);
        weapon.flags = config::treasure::flags::TR_CURSED;
        itemDescription(description, weapon, true);
        weapon.misc_use = 2;
        weapon.to_hit = -1;
        itemDescription(description, weapon, true);
        CHECK(std::string(description).find("-1") != std::string::npos);
        weapon.to_hit = 0;
        weapon.to_damage = -1;
        itemDescription(description, weapon, true);
        CHECK(std::string(description).find("-1") != std::string::npos);
        weapon.identification |= config::identification::ID_MAGIK | config::identification::ID_EMPTY;
        itemDescription(description, weapon, true);
        CHECK(std::string(description).find("magik empty") != std::string::npos);

        Inventory_t unidentified_special = weapon;
        unidentified_special.identification = 0;
        unidentified_special.special_name_id = SpecialNameIds::SN_SPEED;
        itemDescription(description, unidentified_special, true);
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            if (game_objects[id].category_id == TV_FOOD) {
                Inventory_t food{};
                inventoryItemCopyTo(id, food);
                food.identification = 0;
                int known_id = (objectPositionOffset(food.category_id, food.sub_category_id) << 6) + (food.sub_category_id & (ITEM_SINGLE_STACK_MIN - 1));
                objects_identified[known_id] &= (uint8_t) ~config::identification::OD_KNOWN1;
                itemDescription(description, food, true);
            }
        }
        for (int index = 16; index <= 21; ++index) {
            Inventory_t food{};
            inventoryItemCopyTo(WorldBuilder::itemId("ration"), food);
            food.sub_category_id = (uint8_t) (ITEM_SINGLE_STACK_MIN + index);
            int known_id = (objectPositionOffset(food.category_id, food.sub_category_id) << 6) + index;
            objects_identified[known_id] &= (uint8_t) ~config::identification::OD_KNOWN1;
            itemDescription(description, food, true);
        }

        const char *saved_name = game_objects[staff_id].name;
        game_objects[staff_id].name = "some test object";
        Inventory_t generic{};
        generic.id = (uint16_t) staff_id;
        generic.category_id = TV_MISC;
        generic.items_count = 0;
        itemDescription(description, generic, true);
        if (std::string(description).find("no more test object") == std::string::npos)
            throw std::runtime_error(std::string("Unexpected generic description: ") + description);
        game_objects[staff_id].name = "test object";
        itemDescription(description, generic, true);
        CHECK(std::string(description).find("no more test object") != std::string::npos);
        game_objects[staff_id].name = saved_name;

        monsters[1].lit = false;
        monsters[1].creature_id = 1;
        driver.keys(std::string(20, ' '));
        objectBlockedByMonster(1);

        Inventory_t cursed{};
        inventoryItemCopyTo(weapon_id, cursed);
        cursed.flags |= config::treasure::flags::TR_CURSED;
        int item_id = 0;
        py.pack.unique_items = 0;
        itemIdentify(cursed, item_id);
        CHECK((cursed.identification & config::identification::ID_DAMD) != 0u);

        int potion_id = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            if (game_objects[id].category_id == TV_POTION1) {
                potion_id = id;
                break;
            }
        }
        CHECK(potion_id >= 0);
        int potion_offset = objectPositionOffset(TV_POTION1, game_objects[potion_id].sub_category_id) << 6;
        potion_offset += game_objects[potion_id].sub_category_id & (ITEM_SINGLE_STACK_MIN - 1);
        objects_identified[potion_offset] &= (uint8_t) ~config::identification::OD_KNOWN1;
        inventoryItemCopyTo(potion_id, py.inventory[0]);
        inventoryItemCopyTo(potion_id, py.inventory[1]);
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[2]);
        py.inventory[0].items_count = 1;
        py.inventory[1].items_count = 1;
        py.pack.unique_items = 3;
        int merge_id = 0;
        Inventory_t ration{};
        inventoryItemCopyTo(potion_id, ration);
        itemIdentify(ration, merge_id);
        CHECK(py.pack.unique_items == 2 && py.inventory[0].items_count == 2);
        CHECK(py.inventory[1].id == WorldBuilder::itemId("dagger"));

        py.pack.unique_items = 0;
        py.equipment_count = 1;
        inventoryItemCopyTo(weapon_id, py.inventory[PlayerEquipment::Wield]);
        driver.keys(std::string(1, ESCAPE));
        itemInscribe();

        int other_potion_id = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            if (game_objects[id].category_id == TV_POTION1 && game_objects[id].sub_category_id != game_objects[potion_id].sub_category_id) {
                other_potion_id = id;
                break;
            }
        }
        CHECK(other_potion_id >= 0);
        py.pack.unique_items = 1;
        inventoryItemCopyTo(potion_id, py.inventory[0]);
        inventoryItemCopyTo(other_potion_id, ration);
        int other_known_id = (objectPositionOffset(ration.category_id, ration.sub_category_id) << 6) +
                             (ration.sub_category_id & (ITEM_SINGLE_STACK_MIN - 1));
        objects_identified[other_known_id] &= (uint8_t) ~config::identification::OD_KNOWN1;
        int other_item_id = 1;
        itemIdentify(ration, other_item_id);
        CHECK(py.pack.unique_items == 1);
        py.inventory[0].items_count = 255;
        inventoryItemCopyTo(potion_id, ration);
        ration.items_count = 1;
        int full_known_id = (objectPositionOffset(ration.category_id, ration.sub_category_id) << 6) +
                            (ration.sub_category_id & (ITEM_SINGLE_STACK_MIN - 1));
        objects_identified[full_known_id] &= (uint8_t) ~config::identification::OD_KNOWN1;
        int full_item_id = 1;
        itemIdentify(ration, full_item_id);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].items_count == 255);
    } else if (name == "score-coverage") {
        const std::string path = config::files::scores;
        std::remove(path.c_str());
        game.noscore = 1;
        recordNewHighScore();
        game.noscore = 0;
        panic_save = true;
        recordNewHighScore();
        panic_save = false;

        FILE *empty = fopen(path.c_str(), "wb");
        CHECK(empty != nullptr && fclose(empty) == 0);
        py.misc.name[0] = '\0';
        std::strcpy(py.misc.name, "Coverage Hero");
        py.misc.date_of_birth = 12345;
        py.misc.max_hp = 20;
        py.misc.current_hp = 0;
        py.misc.max_dungeon_depth = 1;
        py.misc.level = 3;
        py.misc.max_exp = 100;
        py.misc.au = 50;
        game.character_died_from[0] = '\0';
        std::strcpy(game.character_died_from, "an ancient dragon");
        driver.keys(std::string(40, ' '));
        recordNewHighScore();
        std::ifstream saved(path, std::ios::binary);
        saved.seekg(0, std::ios::end);
        CHECK(saved.tellg() > 3);
        driver.keys(std::string(40, ' ') + std::string(1, ESCAPE));
        showScoresScreen();
        CHECK(driver.terminal.screenText().find("ancient dragon") != std::string::npos);

        std::vector<HighScore_t> paged_scores;
        for (int i = 0; i < 21; ++i)
            paged_scores.push_back(scoreFixture(100000 - i, "monster", 15000 + i));
        writeScoreFixture(path, paged_scores);
        driver.keys("  ");
        showScoresScreen();
        CHECK(driver.terminal.screenText().find("monster") != std::string::npos);

        writeScoreFixture(path, {scoreFixture(2000000000, "(saved)", 12345)});
        FILE *verify_saved = fopen(path.c_str(), "rb");
        CHECK(verify_saved != nullptr);
        CHECK(fseek(verify_saved, 3, SEEK_SET) == 0);
        setFileptr(verify_saved);
        HighScore_t saved_entry{};
        readHighScore(saved_entry);
        CHECK(fclose(verify_saved) == 0);
        CHECK(saved_entry.birth_date == 12345 && saved_entry.gender == 'M');
        CHECK(saved_entry.race == py.misc.race_id && saved_entry.character_class == py.misc.class_id);
        CHECK(std::strcmp(saved_entry.died_from, "(saved)") == 0);
        py.misc.date_of_birth = saved_entry.birth_date;
        py.misc.gender = saved_entry.gender == 'M';
        py.misc.race_id = saved_entry.race;
        py.misc.class_id = saved_entry.character_class;
        CHECK(game.noscore == 0 && !panic_save);
        game.character_died_from[0] = '\0';
        std::strcpy(game.character_died_from, "a second death");
        recordNewHighScore(); // A saved character with the same identity is recorded only once.

        HighScore_t different_birth = scoreFixture(2000000000, "(saved)", saved_entry.birth_date + 1);
        HighScore_t different_gender = scoreFixture(2000000000, "(saved)", saved_entry.birth_date);
        different_gender.gender = 'F';
        HighScore_t different_race = scoreFixture(2000000000, "(saved)", saved_entry.birth_date);
        different_race.race = (uint8_t) (saved_entry.race == 0 ? 1 : 0);
        HighScore_t different_class = scoreFixture(2000000000, "(saved)", saved_entry.birth_date);
        different_class.character_class = (uint8_t) (saved_entry.character_class == 0 ? 1 : 0);
        for (const HighScore_t &other_identity : {different_birth, different_gender, different_race, different_class}) {
            writeScoreFixture(path, {other_identity});
            recordNewHighScore();
        }

        // The entry sorts before this low-scoring duplicate, so insertion reaches
        // the defensive duplicate check after the initial ordered scan.
        writeScoreFixture(path, {scoreFixture(1, "(saved)", saved_entry.birth_date)});
        recordNewHighScore();

        std::vector<HighScore_t> full_scores;
        full_scores.reserve(MAX_HIGH_SCORE_ENTRIES);
        for (int i = 0; i < MAX_HIGH_SCORE_ENTRIES; ++i)
            full_scores.push_back(scoreFixture(100000, "monster", 20000 + i));
        writeScoreFixture(path, full_scores);
        py.misc.date_of_birth = 99999;
        recordNewHighScore(); // The score list stops at its fixed capacity.

        FILE *bad_version = fopen(path.c_str(), "wb");
        CHECK(bad_version != nullptr);
        CHECK(putc(99, bad_version) != EOF);
        CHECK(putc(0, bad_version) != EOF);
        CHECK(putc(0, bad_version) != EOF);
        CHECK(fclose(bad_version) == 0);
        recordNewHighScore();
        driver.keys(std::string(40, ' '));
        showScoresScreen();
        CHECK(messageContains(driver, "different version"));
        game.noscore = 0;
        std::remove(path.c_str());
    } else if (name == "file-help") {
        std::string screen_before = driver.terminal.screenText();
        driver.keys(std::string(1, '\x1b'));
        displayTextHelpFile(config::files::welcome_screen);
        CHECK(driver.terminal.screenText() == screen_before);
    } else if (name == "file-help-missing") {
        displayTextHelpFile("missing-help-file.txt");
        CHECK(driver.terminal.screenText().find("Can not find help file 'missing-help-file.txt'.") != std::string::npos);
    } else if (name == "file-splash") {
        driver.keys("x");
        displaySplashScreen();
        CHECK(driver.terminal.screenText().find("D U N G E O N S") != std::string::npos);
        std::string const splash_file = config::files::splash_screen;
        CHECK(std::rename(splash_file.c_str(), "data/splash-temp.txt") == 0);
        displaySplashScreen();
        CHECK(std::rename("data/splash-temp.txt", splash_file.c_str()) == 0);
    } else if (name == "file-death") {
        displayDeathFile(config::files::death_tomb);
        CHECK(driver.terminal.screenText().find("RIP") != std::string::npos);
        displayDeathFile("missing-death-file.txt");
        std::ofstream long_death_file("long-death.txt");
        for (int line = 0; line < 30; ++line)
            long_death_file << "line " << line << '\n';
        long_death_file.close();
        displayDeathFile("long-death.txt");
        std::remove("long-death.txt");
    } else if (name == "file-random-objects") {
        driver.keys("1\n5\nyobjects.txt\n");
        setRandomSeed(123);
        outputRandomLevelObjectsToFile();
        std::ifstream objects_file("objects.txt");
        std::string objects((std::istreambuf_iterator<char>(objects_file)), std::istreambuf_iterator<char>());
        CHECK(objects.find("*** Random Object Sampling:") != std::string::npos);
        CHECK(objects.find("*** 5 objects") != std::string::npos);
        CHECK(objects.find("*** For Level 1") != std::string::npos);
        CHECK(std::count(objects.begin(), objects.end(), '\n') >= 10);
    } else if (name == "file-random-objects-cancel") {
        driver.keys(std::string(1, '\x1b'));
        outputRandomLevelObjectsToFile();
        std::ifstream objects_file("objects.txt");
        CHECK(!objects_file.good());
    } else if (name == "file-random-objects-invalid-count") {
        driver.keys("1\n0\n");
        outputRandomLevelObjectsToFile();
        CHECK(driver.terminal.screenText().find("Parameters no good.") != std::string::npos);
    } else if (name == "file-random-objects-invalid-level-range") {
        driver.keys("-1\n1\n");
        outputRandomLevelObjectsToFile();
        CHECK(driver.terminal.screenText().find("Parameters no good.") != std::string::npos);
        driver.keys("1201\n1\n");
        outputRandomLevelObjectsToFile();
        CHECK(driver.terminal.screenText().find("Parameters no good.") != std::string::npos);
    } else if (name == "file-random-objects-cancel-count") {
        driver.keys(std::string("1\n") + '\x1b');
        outputRandomLevelObjectsToFile();
    } else if (name == "file-random-objects-cancel-file") {
        driver.keys(std::string("1\n1\ny") + '\x1b');
        outputRandomLevelObjectsToFile();
    } else if (name == "file-random-objects-invalid-level-text") {
        driver.keys("x\n");
        outputRandomLevelObjectsToFile();
    } else if (name == "file-random-objects-invalid-count-text") {
        driver.keys("1\nx\n");
        outputRandomLevelObjectsToFile();
    } else if (name == "file-random-objects-empty-filename") {
        driver.keys("1\n1\ny\n");
        outputRandomLevelObjectsToFile();
    } else if (name == "file-random-objects-count-cap") {
        driver.keys("1\n10001\nyobjects-cap.txt\n");
        setRandomSeed(123);
        outputRandomLevelObjectsToFile();
        std::remove("objects-cap.txt");
    } else if (name == "file-random-objects-open-failure") {
        driver.keys("1\n1\nymissing-dir/objects.txt\n");
        outputRandomLevelObjectsToFile();
    } else if (name == "ui-string-input") {
        char value[16] = {};
        config::options::error_beep_sound = false;
        driver.keys(std::string(1, CTRL_KEY('A')) + std::string(1, CTRL_KEY('H')) + "a" + std::string(1, CTRL_KEY('H')) + "bc  \n");
        CHECK(getStringInput(value, Coord_t{0, 75}, 10));
        CHECK(std::string(value) == "bc");
    } else if (name == "ui-eof-input") {
        driver.terminal.endOfInput();
        CHECK(getKeyInput() == ESCAPE);
        CHECK(eof_flag == 1);
    } else if (name == "ui-eof-before-character") {
        game.character_generated = false;
        dg.game_turn = -1;
        driver.terminal.endOfInput();
        bool exited = false;
        try {
            (void) getKeyInput();
        } catch (const TerminalExit &) {
            exited = true;
        }
        CHECK(exited);
    } else if (name == "ui-eof-panic-save") {
        config::files::save_game = "eof-panic-save.sav";
        (void) std::remove(config::files::save_game.c_str());
        game.character_generated = true;
        game.character_saved = false;
        game.character_is_dead = false;
        dg.game_turn = 100;
        for (int i = 0; i <= 100; ++i)
            driver.terminal.endOfInput();
        driver.keys(std::string(1000, ' '));
        bool exited = false;
        for (int i = 0; i <= 100 && !exited; ++i) {
            try {
                (void) getKeyInput();
            } catch (const TerminalExit &) {
                exited = true;
            }
        }
        CHECK(exited);
        CHECK(std::ifstream(config::files::save_game).good());
        (void) std::remove(config::files::save_game.c_str());
    } else if (name == "game-save-negative-turn") {
        config::files::save_game = "negative-turn.sav";
        (void) std::remove(config::files::save_game.c_str());
        game.character_generated = true;
        game.character_saved = false;
        game.character_is_dead = false;
        dg.game_turn = -1;
        CHECK(saveGame());
        dg.game_turn = -1;
        driver.keys(std::string(1000, ' '));
        bool generate = false;
        bool exited = false;
        try {
            (void) loadGame(generate);
        } catch (const TerminalExit &) {
            exited = true;
        }
        CHECK(exited);
        CHECK(!generate);
        CHECK(messageContains(driver, "Error during reading of file."));
        (void) std::remove(config::files::save_game.c_str());
    } else if (name == "game-start-quit") {
        config::files::save_game = "game-start-quit.sav";
        (void) std::remove(config::files::save_game.c_str());
        strcpy(py.misc.name, "Startup Coverage");
        game.character_generated = true;
        game.character_saved = false;
        game.character_is_dead = false;
        CHECK(saveGame());
        game.character_saved = false;
        AutoQuitTerminal terminal;
        setTerminalBackend(&terminal);
        bool exited = false;
        std::string startup_error;
        try {
            startMoria(123, false, false);
        } catch (const TerminalExit &) {
            exited = true;
        } catch (const std::exception &error) {
            startup_error = error.what();
        }
        setTerminalBackend(&driver.terminal);
        if (!startup_error.empty())
            throw std::runtime_error(startup_error);
        CHECK(exited);
        (void) std::remove(config::files::save_game.c_str());
    } else if (name == "game-start-level-transition") {
        config::files::save_game = "game-start-level-transition.sav";
        (void) std::remove(config::files::save_game.c_str());
        strcpy(py.misc.name, "Level Transition");
        game.character_generated = true;
        game.character_saved = false;
        game.character_is_dead = false;
        dg.current_level = 1;
        int stair_id = popt();
        inventoryItemCopyTo(config::dungeon::objects::OBJ_DOWN_STAIR, game.treasure.list[stair_id]);
        dg.floor[py.pos.y][py.pos.x].treasure_id = (uint8_t) stair_id;
        CHECK(saveGame());
        game.character_saved = false;
        AutoQuitTerminal terminal(std::string("  >") + CTRL_KEY('K'));
        setTerminalBackend(&terminal);
        bool exited = false;
        std::string startup_error;
        try {
            startMoria(123, false, false);
        } catch (const TerminalExit &) {
            exited = true;
        } catch (const std::exception &error) {
            startup_error = error.what();
        }
        setTerminalBackend(&driver.terminal);
        if (!startup_error.empty())
            throw std::runtime_error(startup_error);
        CHECK(exited);
        CHECK(dg.current_level == 2);
        (void) std::remove(config::files::save_game.c_str());
    } else if (name == "game-regeneration-overflow") {
        DungeonSession session;
        initializeDungeonSession(session);
        session.random_monsters = false;
        py.flags.food = 7500;
        py.flags.food_digested = 0;
        py.flags.poisoned = 0;
        py.misc.max_hp = SHRT_MAX;
        py.misc.current_hp = SHRT_MAX - 1;
        py.misc.mana = SHRT_MAX;
        py.misc.current_mana = SHRT_MAX - 1;
        driver.keys(" ");
        DungeonStep result = advanceDungeonSession(session, false);
        CHECK(result == DungeonStep::ActionCompleted || result == DungeonStep::TurnCompleted);
        CHECK(py.misc.current_hp == SHRT_MAX);
        CHECK(py.misc.current_mana == SHRT_MAX);
    } else if (name == "game-start-dead-save") {
        config::files::save_game = "game-start-dead-save.sav";
        (void) std::remove(config::files::save_game.c_str());
        strcpy(py.misc.name, "Dead Restore");
        game.character_generated = true;
        game.character_saved = false;
        game.character_is_dead = false;
        py.misc.current_hp = -1;
        CHECK(saveGame());
        py.misc.current_hp = 20;
        AutoQuitTerminal terminal;
        setTerminalBackend(&terminal);
        bool exited = false;
        std::string startup_error;
        try {
            startMoria(123, false, false);
        } catch (const TerminalExit &) {
            exited = true;
        } catch (const std::exception &error) {
            startup_error = error.what();
        }
        setTerminalBackend(&driver.terminal);
        if (!startup_error.empty())
            throw std::runtime_error(startup_error);
        CHECK(exited);
        CHECK(game.character_is_dead);
        (void) std::remove(config::files::save_game.c_str());
    } else if (name == "game-start-wizard-decline") {
        config::files::save_game = "game-start-wizard-decline.sav";
        (void) std::remove(config::files::save_game.c_str());
        strcpy(py.misc.name, "Wizard Decline");
        game.character_generated = true;
        game.character_saved = false;
        game.character_is_dead = false;
        CHECK(saveGame());
        game.character_saved = false;
        game.to_be_wizard = true;
        WizardDeclineTerminal terminal;
        setTerminalBackend(&terminal);
        bool exited = false;
        std::string startup_error;
        try {
            startMoria(123, false, false);
        } catch (const TerminalExit &) {
            exited = true;
        } catch (const std::exception &error) {
            startup_error = error.what();
        }
        setTerminalBackend(&driver.terminal);
        if (!startup_error.empty())
            throw std::runtime_error(startup_error);
        CHECK(exited);
        CHECK(!game.wizard_mode);
        (void) std::remove(config::files::save_game.c_str());
    } else if (name == "game-start-eof-save-failure") {
        config::files::save_game = "missing-save-directory/eof-save.sav";
        const std::string initial_keys = " ?\x1bxa?\x1bxmxx \x1b?\x1bxaRegression Hero\n";
        MemoryTerminal terminal;
        terminal.keys(initial_keys);
        for (int i = 0; i < 120; ++i)
            terminal.endOfInput();
        setTerminalBackend(&terminal);
        bool exited = false;
        std::string startup_error;
        try {
            startMoria(123, true, false);
        } catch (const TerminalExit &) {
            exited = true;
        } catch (const std::exception &error) {
            startup_error = error.what();
        }
        setTerminalBackend(&driver.terminal);
        if (!startup_error.empty())
            throw std::runtime_error(startup_error);
        CHECK(exited);
        CHECK(game.character_generated);
        CHECK(std::string(game.character_died_from) == "unexpected eof");
    } else if (name == "game-start-eof-save") {
        config::files::save_game = "game-start-eof-save.sav";
        (void) std::remove(config::files::save_game.c_str());
        const std::string initial_keys = " ?\x1bxa?\x1bxmxx \x1b?\x1bxaRegression Hero\n";
        MemoryTerminal terminal;
        terminal.keys(initial_keys);
        for (int i = 0; i < 120; ++i)
            terminal.endOfInput();
        setTerminalBackend(&terminal);
        bool exited = false;
        std::string startup_error;
        try {
            startMoria(123, true, false);
        } catch (const TerminalExit &) {
            exited = true;
        } catch (const std::exception &error) {
            startup_error = error.what();
        }
        setTerminalBackend(&driver.terminal);
        if (!startup_error.empty())
            throw std::runtime_error(startup_error);
        CHECK(exited);
        CHECK(game.character_generated);
        CHECK(std::ifstream(config::files::save_game).good());
        (void) std::remove(config::files::save_game.c_str());
    } else if (name == "ui-render-states") {
        config::options::find_bound = true;
        (void) coordOutsidePanel(Coord_t{dg.height - 1, dg.width - 1}, true);
        (void) coordOutsidePanel(Coord_t{-100, -100}, true);
        config::options::find_bound = false;
        Coord_t doorway = py.pos;
        dg.floor[doorway.y][doorway.x].perma_lit_room = true;
        dg.floor[doorway.y][doorway.x + 1].feature_id = TILE_LIGHT_FLOOR;
        dg.floor[doorway.y][doorway.x + 1].permanent_light = false;
        py.flags.blind = 0;
        dungeonResetView();
        py.flags.blind = 1;
        dungeonResetView();
        py.flags.blind = 0;
        dg.floor[doorway.y][doorway.x + 1].permanent_light = true;
        dungeonResetView();
        dg.floor[doorway.y][doorway.x + 1].permanent_light = false;
        dg.floor[doorway.y][doorway.x].perma_lit_room = false;
        dg.floor[doorway.y][doorway.x + 1].feature_id = TILE_CORR_FLOOR;
        dg.floor[doorway.y][doorway.x].feature_id = TILE_LIGHT_FLOOR;
        dg.floor[doorway.y][doorway.x].permanent_light = true;
        py.flags.blind = 1;
        dungeonResetView();
        py.flags.blind = 0;
        dungeonResetView();
        dg.floor[doorway.y][doorway.x].feature_id = TILE_CORR_FLOOR;
        dg.floor[doorway.y][doorway.x].permanent_light = false;
        dg.current_level = 0;
        printCharacterCurrentDepth();
        dg.current_level = 1;
        printCharacterCurrentDepth();
        py.flags.paralysis = 2;
        printCharacterMovementState();
        py.flags.paralysis = 0;
        config::options::display_counts = true;
        py.flags.status = config::player::status::PY_WEAK | config::player::status::PY_BLIND | config::player::status::PY_CONFUSED | config::player::status::PY_FEAR |
                          config::player::status::PY_POISONED | config::player::status::PY_REST | config::player::status::PY_SEARCH;
        py.flags.rest = -1;
        printCharacterStatsBlock();
        py.flags.rest = 12;
        printCharacterMovementState();
        config::options::display_counts = false;
        printCharacterMovementState();
        py.flags.status = config::player::status::PY_HUNGRY;
        printCharacterStatsBlock();
        py.flags.rest = 12;
        printCharacterMovementState();
        py.flags.status &= ~config::player::status::PY_REST;
        py.flags.status |= config::player::status::PY_SEARCH;
        game.command_count = 12;
        printCharacterMovementState();
        config::options::display_counts = false;
        printCharacterMovementState();
        game.command_count = 0;
        py.flags.status &= ~config::player::status::PY_REST;
        printCharacterMovementState();
        py.flags.status = 0;
        py.flags.speed = 2;
        printCharacterSpeed();
        py.flags.speed = 1;
        printCharacterSpeed();
        py.flags.speed = 0;
        printCharacterSpeed();
        py.flags.speed = -1;
        printCharacterSpeed();
        py.flags.speed = -2;
        printCharacterSpeed();
        py.flags.new_spells_to_learn = 0;
        printCharacterStudyInstruction();
        py.flags.new_spells_to_learn = 1;
        printCharacterStudyInstruction();
        game.noscore = 2;
        game.wizard_mode = true;
        printCharacterWinner();
        game.wizard_mode = false;
        printCharacterWinner();
        game.noscore = 1;
        printCharacterWinner();
        game.noscore = 4;
        printCharacterWinner();
        game.noscore = 0;
        game.total_winner = true;
        printCharacterWinner();
        for (int rating = -3; rating <= 10; ++rating)
            (void) statRating(Coord_t{1, rating});
        py.misc.class_id = 1;
        int spell_ids[24];
        for (int i = 0; i < 24; ++i)
            spell_ids[i] = i;
        py.flags.spells_forgotten = 1;
        py.flags.spells_learnt = 1u << 1;
        py.flags.spells_worked = 0;
        displaySpellsList(spell_ids, 24, true, -1);
        displaySpellsList(spell_ids, 2, false, 0);
        py.flags.spells_forgotten = 0;
        py.flags.spells_learnt = UINT32_MAX;
        py.flags.spells_worked = UINT32_MAX;
        displaySpellsList(spell_ids, 1, true, 0);
        py.misc.class_id = 2;
        displaySpellsList(spell_ids, 2, true, -1);
        py.flags.spells_forgotten = 0;
        py.flags.spells_learnt = 0;
        py.flags.spells_worked = 0;
        py.misc.level = 1;
        py.misc.exp = py.base_exp_levels[0] * py.misc.experience_factor / 100;
        py.misc.class_id = 1;
        displayCharacterExperience();
        py.misc.level = 1;
        py.misc.exp = py.base_exp_levels[0] * py.misc.experience_factor / 100;
        py.misc.class_id = 2;
        displayCharacterExperience();
        py.misc.level = PLAYER_MAX_LEVEL;
        py.misc.exp = config::player::PLAYER_MAX_EXP + 1;
        displayCharacterExperience();
        for (int i = 0; i < 6; ++i)
            py.stats.max[i] = py.stats.current[i] + 1;
        printCharacterLevelExperience();
        printCharacterStats();
        driver.keys(std::string(1, ESCAPE));
        getCharacterName();
        message_ready_to_print = false;
        driver.keys("\n");
        getCharacterName();
        message_ready_to_print = false;
        driver.keys("fui-character-sheet.txt\n");
        changeCharacterName();
        (void) std::remove("ui-character-sheet.txt");
        message_ready_to_print = false;
        driver.keys("cChanged Name\n");
        changeCharacterName();
        message_ready_to_print = false;
        driver.keys("f\n ");
        changeCharacterName();
        message_ready_to_print = false;
        driver.keys("fmissing-dir/ui-character-sheet.txt\n ");
        changeCharacterName();
        message_ready_to_print = false;
        driver.keys(std::string("f") + ESCAPE + " ");
        changeCharacterName();
        message_ready_to_print = false;
        driver.keys("x ");
        changeCharacterName();
    } else if (name == "look-basic") {
        message_ready_to_print = false;
        driver.keys(std::string(1, ESCAPE));
        look();
        py.flags.blind = 1;
        look();
        CHECK(messageContains(driver, "can't see"));
        py.flags.blind = 0;
        py.flags.image = 1;
        driver.keys(" ");
        look();
        py.flags.image = 0;
        message_ready_to_print = false;
        driver.keys("5");
        look();
        int underfoot = popt();
        inventoryItemCopyTo(28, game.treasure.list[underfoot]);
        dg.floor[py.pos.y][py.pos.x].treasure_id = (uint8_t) underfoot;
        dg.floor[py.pos.y][py.pos.x].permanent_light = true;
        message_ready_to_print = false;
        driver.keys(std::string(" 5") + ESCAPE);
        look();
        dg.floor[py.pos.y][py.pos.x].treasure_id = 0;
        int look_object = popt();
        inventoryItemCopyTo(28, game.treasure.list[look_object]);
        Tile_t &look_tile = dg.floor[py.pos.y][py.pos.x + 1];
        look_tile.treasure_id = (uint8_t) look_object;
        look_tile.permanent_light = true;
        Tile_t &look_rock = dg.floor[py.pos.y][py.pos.x + 3];
        look_rock.feature_id = TILE_GRANITE_WALL;
        look_rock.permanent_light = true;
        int rock_object = popt();
        inventoryItemCopyTo(28, game.treasure.list[rock_object]);
        look_rock.treasure_id = (uint8_t) rock_object;
        Tile_t &magma = dg.floor[py.pos.y - 1][py.pos.x + 1];
        magma.feature_id = TILE_MAGMA_WALL;
        magma.permanent_light = true;
        int diagonal_object = popt();
        inventoryItemCopyTo(28, game.treasure.list[diagonal_object]);
        Tile_t &quartz = dg.floor[py.pos.y + 1][py.pos.x + 1];
        quartz.feature_id = TILE_QUARTZ_WALL;
        quartz.permanent_light = true;
        quartz.treasure_id = (uint8_t) diagonal_object;
        Tile_t &closed_door = dg.floor[py.pos.y + 1][py.pos.x - 1];
        closed_door.feature_id = TILE_BLOCKED_FLOOR;
        closed_door.permanent_light = true;
        Tile_t &look_abort_tile = dg.floor[py.pos.y][py.pos.x + 2];
        look_abort_tile.treasure_id = (uint8_t) diagonal_object;
        look_abort_tile.permanent_light = true;
        Tile_t &full_look_abort_tile = dg.floor[py.pos.y + 2][py.pos.x + 1];
        full_look_abort_tile.treasure_id = (uint8_t) diagonal_object;
        full_look_abort_tile.permanent_light = true;
        message_ready_to_print = false;
        driver.keys(std::string("6") + ESCAPE);
        look();
        message_ready_to_print = false;
        driver.keys(std::string("5") + ESCAPE);
        look();
        message_ready_to_print = false;
        driver.keys(std::string("5") + ESCAPE + std::string(1000, ' '));
        look();
        CHECK(messageContains(driver, "--Aborting look--"));
        message_ready_to_print = false;
        driver.keys(std::string("3") + ESCAPE + std::string(1000, ' '));
        look();
        CHECK(messageContains(driver, "--Aborting look--"));
        driver.world.monster("giant_white_centipede", py.pos.y, py.pos.x + 2, 10, 0);
        int look_monster = dg.floor[py.pos.y][py.pos.x + 2].creature_id;
        monsters[look_monster].lit = true;
        config::options::highlight_seams = true;
        driver.keys(std::string(" 5") + std::string(1000, ' '));
        look();
        game.treasure.list[look_object].category_id = TV_SECRET_DOOR;
        message_ready_to_print = false;
        driver.keys(std::string("6") + std::string(1000, ' '));
        look();
        inventoryItemCopyTo(28, game.treasure.list[look_object]);
        for (char direction = '1'; direction <= '9'; ++direction) {
            message_ready_to_print = false;
            driver.keys(std::string(1, direction) + (direction == '6' ? " r" : "") + std::string(1000, ' '));
            look();
        }
        int panel_left = dg.panel.left;
        dg.panel.left = py.pos.x + 1;
        message_ready_to_print = false;
        driver.keys(std::string("6") + std::string(1000, ' '));
        look();
        dg.panel.left = panel_left;

        config::options::highlight_seams = false;
    } else if (name == "game-options") {
        config::options::run_cut_corners = false;
        config::options::run_examine_corners = false;
        config::options::run_print_self = false;
        config::options::find_bound = false;
        config::options::run_ignore_doors = false;
        config::options::prompt_to_pickup = false;
        config::options::use_roguelike_keys = false;
        config::options::show_inventory_weights = false;
        config::options::highlight_seams = false;
        config::options::error_beep_sound = false;
        config::options::display_counts = false;
        driver.keys("zynyn-\n\x1b");
        setGameOptions();
        CHECK(config::options::run_cut_corners);
        CHECK(!config::options::run_examine_corners);
        CHECK(config::options::run_print_self);
        CHECK(!config::options::find_bound);
        driver.keys("-y\x1b");
        setGameOptions();
        CHECK(config::options::display_counts);
        driver.keys("-n\x1b");
        setGameOptions();
        CHECK(!config::options::display_counts);
        driver.keys(std::string(11, ' ') + ESCAPE);
        setGameOptions();
    } else if (name == "game-store-maintenance-boundary") {
        storeInitializeOwners();
        DungeonSession session;
        initializeDungeonSession(session);
        session.random_monsters = false;
        dg.current_level = 1;
        dg.game_turn = 999;
        py.flags.food = 7500;
        py.flags.food_digested = 0;
        driver.keys(" ");
        DungeonStep result = advanceDungeonSession(session, false);
        CHECK(result == DungeonStep::ActionCompleted || result == DungeonStep::TurnCompleted);
        CHECK(dg.game_turn == 1000);
        for (int store_id = 0; store_id < MAX_STORES; ++store_id)
            CHECK(stores[store_id].insults_counter == 0);
    } else if (name == "game-inventory-command-resume") {
        driver.world.inventory("arrow", 1);
        game.doing_inventory_command = 'i';
        driver.enableInvariantChecks();
        driver.keys(std::string(1, ESCAPE));
        DungeonStep result = driver.step();
        CHECK(result == DungeonStep::ActionCompleted || result == DungeonStep::TurnCompleted);
        CHECK(game.doing_inventory_command == 0);
        checkGameInvariants();
    } else if (name == "game-status-branches") {
        driver.world.option("random_monsters", 0);
        DungeonSession session;
        initializeDungeonSession(session);
        session.random_monsters = false;
        auto tick = [&]() {
            session.turn_prepared = false;
            dg.game_turn = 101;
            dg.generate_new_level = false;
            setRandomSeed(42);
            driver.keys(std::string(20, ' '));
            DungeonStep result = advanceDungeonSession(session, false);
            CHECK(result != DungeonStep::Exited);
            while (driver.terminal.inputReady())
                (void) driver.terminal.read(0);
        };
        auto tickWithoutInput = [&]() {
            session.turn_prepared = false;
            dg.game_turn = 101;
            dg.generate_new_level = false;
            setRandomSeed(42);
            CHECK(advanceDungeonSession(session, false) != DungeonStep::Exited);
        };
        Inventory_t &light = py.inventory[PlayerEquipment::Light];
        bool light_flickered = false;
        for (uint32_t seed = 1; seed <= 64 && !light_flickered; ++seed) {
            py.flags.status = 0;
            py.flags.food = 7500;
            py.flags.food_digested = 0;
            py.flags.blind = 0;
            py.flags.paralysis = 0;
            light.misc_use = 40;
            py.carrying_light = true;
            session.turn_prepared = false;
            dg.game_turn = 101;
            setRandomSeed(seed);
            driver.keys(std::string(20, ' '));
            (void) advanceDungeonSession(session, false);
            light_flickered = messageContains(driver, "Your light is growing faint.");
            while (driver.terminal.inputReady())
                (void) driver.terminal.read(0);
        }
        CHECK(light_flickered);
        py.flags.status = 0;
        py.flags.food = 7500;
        py.flags.blind = 0;
        light.misc_use = 0;
        py.carrying_light = true;
        tick();
        CHECK(!py.carrying_light);

        py.flags.status = 0;
        py.flags.food = 1500;
        py.flags.food_digested = 0;
        tick();
        CHECK((py.flags.status & config::player::status::PY_HUNGRY) != 0u);
        py.flags.food = 7500;
        py.flags.speed = -2;
        tick();
        CHECK(py.flags.food == 7496);
        py.flags.speed = 0;

        py.flags.confused = 1;
        py.flags.rest = 10;
        py.flags.status = 0;
        tick();
        CHECK(py.flags.confused == 0 && py.flags.rest == 0);

        py.flags.afraid = 1;
        py.flags.heroism = 0;
        py.flags.super_heroism = 0;
        py.flags.status = 0;
        tick();
        CHECK(py.flags.afraid == 0 && (py.flags.status & config::player::status::PY_FEAR) == 0u);
        py.flags.afraid = 2;
        py.flags.heroism = 2;
        py.flags.status |= config::player::status::PY_FEAR;
        tick();
        CHECK(py.flags.afraid == 0);
        py.flags.afraid = 1;
        py.flags.heroism = 2;
        py.flags.status &= ~config::player::status::PY_FEAR;
        tick();
        CHECK(py.flags.afraid <= 0);

        py.misc.max_hp = 100;
        py.misc.current_hp = 50;
        py.misc.mana = 100;
        py.misc.current_mana = 50;
        py.flags.food = 7500;
        py.flags.food_digested = 0;
        py.flags.heroism = 0;
        py.flags.super_heroism = 0;
        py.flags.afraid = 0;
        py.flags.teleport = false;
        py.flags.rest = -2;
        tickWithoutInput();
        CHECK(py.flags.rest == -1);
        py.misc.current_hp = py.misc.max_hp;
        py.misc.current_mana = py.misc.mana;
        py.flags.rest = -1;
        tickWithoutInput();
        CHECK(py.flags.rest == 0);

    } else if (name == "game-food-fainting") {
        driver.world.option("random_monsters", 0);
        DungeonSession session;
        initializeDungeonSession(session);
        session.random_monsters = false;
        Inventory_t &light = py.inventory[PlayerEquipment::Light];
        bool fainted = false;
        for (uint32_t seed = 1; seed <= 128 && !fainted; ++seed) {
            session.turn_prepared = false;
            dg.game_turn = 100;
            dg.generate_new_level = false;
            game.character_is_dead = false;
            py.flags.food = config::player::PLAYER_FOOD_FAINT - 1;
            py.flags.food_digested = 0;
            py.flags.blind = 2;
            py.flags.status = config::player::status::PY_WEAK | config::player::status::PY_BLIND;
            py.flags.paralysis = 0;
            light.misc_use = 2;
            py.carrying_light = true;
            setRandomSeed(seed);
            driver.keys(std::string(20, ' '));
            DungeonStep result = advanceDungeonSession(session, false);
            CHECK(result != DungeonStep::Exited);
            fainted = messageContains(driver, "You faint from the lack of food.");
            while (driver.terminal.inputReady())
                (void) driver.terminal.read(0);
        }
        CHECK(fainted);
    } else if (name == "game-poison-adjustments") {
        driver.world.option("random_monsters", 0);
        DungeonSession session;
        initializeDungeonSession(session);
        session.random_monsters = false;
        py.misc.max_hp = py.misc.current_hp = 20000;
        py.flags.food = 7500;
        const int constitution_values[] = {0, 3, 4, 5, 6, 7, 17, 18, 94, 117};
        for (int constitution : constitution_values) {
            py.stats.used[PlayerAttr::A_CON] = constitution;
            py.flags.poisoned = 2;
            session.turn_prepared = false;
            dg.game_turn = 1;
            CHECK(advanceDungeonSession(session, false) == DungeonStep::NeedsInput);
            CHECK(py.flags.poisoned == 1);
        }
    } else if (name == "game-door-jam-nondoor") {
        driver.world.object("ration", start.y, start.x + 1, 1);
        driver.world.option("random_monsters", 0);
        config::options::use_roguelike_keys = true;
        driver.keys("S6");
        DungeonStep result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK(messageContains(driver, "That isn't a door!"));
        config::options::use_roguelike_keys = false;
    } else if (name == "game-session-boundaries") {
        DungeonSession session;
        py.flags.status |= config::player::status::PY_SEARCH;
        initializeDungeonSession(session);
        CHECK((py.flags.status & config::player::status::PY_SEARCH) == 0u);
        game.character_is_dead = true;
        CHECK(advanceDungeonSession(session, false) == DungeonStep::Exited);
        game.character_is_dead = false;
        dg.generate_new_level = true;
        CHECK(advanceDungeonSession(session, false) == DungeonStep::LevelChanged);
        dg.generate_new_level = false;
        initializeDungeonSession(session);
        session.random_monsters = true;
        dg.current_level = 1;
        dg.game_turn = 200;
        for (int y = 2; y < dg.height - 1; ++y) {
            for (int x = dg.width - 10; x < dg.width - 1; ++x)
                dg.floor[y][x].feature_id = TILE_CORR_FLOOR;
        }
        py.flags.food = 7500;
        py.flags.food_digested = 0;
        py.flags.confused = 0;
        uint32_t monster_seed = 1;
        for (; monster_seed < 10000; ++monster_seed) {
            setRandomSeed(monster_seed);
            if (randomNumber(config::monsters::MON_CHANCE_OF_NEW) == 1)
                break;
        }
        setRandomSeed(monster_seed);
        CHECK(advanceDungeonSession(session, false) == DungeonStep::NeedsInput);

        initializeDungeonSession(session);
        session.random_monsters = false;
        dg.current_level = 1;
        dg.game_turn = 200;
        py.flags.food = 7500;
        py.flags.food_digested = 0;
        py.flags.teleport = true;
        uint32_t teleport_seed = 1;
        for (; teleport_seed < 10000; ++teleport_seed) {
            setRandomSeed(teleport_seed);
            if (randomNumber(100) == 1)
                break;
        }
        setRandomSeed(teleport_seed);
        CHECK(advanceDungeonSession(session, false) == DungeonStep::NeedsInput);
        CHECK(!game.teleport_player);
        py.flags.teleport = false;

        initializeDungeonSession(session);
        session.random_monsters = false;
        dg.current_level = 1;
        dg.game_turn = 200;
        py.flags.food = 7500;
        py.flags.food_digested = 0;
        next_free_monster_id = MON_TOTAL_ALLOCATIONS - 9;
        CHECK(advanceDungeonSession(session, false) == DungeonStep::NeedsInput);
    } else if (name == "game-enchantment-detection") {
        driver.world.option("random_monsters", 0);
        Inventory_t &weapon = py.inventory[0];
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), weapon);
        weapon.to_hit = 1;
        weapon.identification = 0;
        py.pack.unique_items = 1;
        py.pack.weight = weapon.weight * weapon.items_count;
        py.misc.level = 1;
        dg.game_turn = 15;
        driver.finalizeFixture();
        uint32_t detection_seed = 1;
        int chance = 10 + 750 / (5 + py.misc.level);
        for (; detection_seed < 10000; ++detection_seed) {
            setRandomSeed(detection_seed);
            if (randomNumber(chance) == 1 && randomNumber(50) == 1)
                break;
        }
        setRandomSeed(detection_seed);
        driver.keys(" ");
        DungeonStep result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        CHECK((weapon.identification & config::identification::ID_MAGIK) != 0);

        auto detection_gate_seed = [&]() {
            for (uint32_t seed = 1; seed < 10000; ++seed) {
                setRandomSeed(seed);
                if (randomNumber(chance) == 1)
                    return seed;
            }
            throw std::runtime_error("Could not find enchantment detection seed");
        };
        auto tick_detection = [&](uint32_t seed) {
            DungeonSession session;
            initializeDungeonSession(session);
            session.random_monsters = false;
            py.misc.level = 1;
            py.flags.food = 7500;
            py.flags.food_digested = 0;
            py.flags.confused = 0;
            py.flags.poisoned = 0;
            py.flags.teleport = false;
            dg.game_turn = 15;
            setRandomSeed(seed);
            driver.keys("6");
            DungeonStep step = advanceDungeonSession(session, false);
            CHECK(step != DungeonStep::Exited);
            while (driver.terminal.inputReady())
                (void) driver.terminal.read(0);
        };
        auto reset_candidate = [&]() -> Inventory_t & {
            Inventory_t &candidate = py.inventory[0];
            inventoryItemCopyTo(WorldBuilder::itemId("dagger"), candidate);
            candidate.to_hit = 0;
            candidate.to_damage = 0;
            candidate.to_ac = 0;
            candidate.identification = 0;
            candidate.flags = 0;
            candidate.misc_use = 0;
            py.pack.unique_items = 1;
            return candidate;
        };
        uint32_t gate_seed = detection_gate_seed();
        reset_candidate().category_id = TV_FOOD;
        tick_detection(gate_seed);
        reset_candidate().identification = config::identification::ID_KNOWN2;
        tick_detection(gate_seed);
        reset_candidate().identification = config::identification::ID_MAGIK;
        tick_detection(gate_seed);
        Inventory_t &potion_charged = reset_candidate();
        potion_charged.flags = 0x40000000u;
        potion_charged.misc_use = 1;
        tick_detection(gate_seed);
        reset_candidate().flags = 0x00000080u;
        tick_detection(gate_seed);
    } else if (name == "game-start-new") {
        std::string initial_keys = " ?\x1bxa?\x1bxmxx \x1b?\x1bxaRegression Hero\nx";
        AutoQuitTerminal terminal(initial_keys);
        setTerminalBackend(&terminal);
        std::string startup_error;
        bool exited = false;
        try {
            startMoria(123, true, false);
        } catch (const TerminalExit &) {
            exited = true;
        } catch (const std::exception &error) {
            startup_error = error.what();
        }
        setTerminalBackend(&driver.terminal);
        if (!startup_error.empty())
            throw std::runtime_error(startup_error);
        CHECK(exited);
    } else if (name == "game-start-mage" || name == "game-start-priest") {
        std::string initial_keys = " ";
        if (name == "game-start-mage")
            initial_keys += std::string("cf ") + ESCAPE + "bRegression Mage\nx";
        else
            initial_keys += std::string("fm") + ESCAPE + "bDwarf Priest\nx\n";
        AutoQuitTerminal terminal(initial_keys);
        setTerminalBackend(&terminal);
        std::string startup_error;
        bool exited = false;
        try {
            startMoria(123, true, false);
        } catch (const TerminalExit &) {
            exited = true;
        } catch (const std::exception &error) {
            startup_error = error.what();
        }
        setTerminalBackend(&driver.terminal);
        if (!startup_error.empty())
            throw std::runtime_error(startup_error);
        CHECK(exited);
        CHECK(py.misc.class_id == (name == "game-start-mage" ? 1 : 2));
    } else if (name == "game-timer-expirations") {
        driver.world.option("random_monsters", 0);
        Inventory_t &light = py.inventory[PlayerEquipment::Light];
        light.misc_use = 2;
        py.carrying_light = true;
        py.flags.heroism = 1;
        py.flags.super_heroism = 1;
        py.flags.blind = 1;
        py.flags.confused = 1;
        py.flags.afraid = 1;
        py.flags.poisoned = 2;
        py.flags.fast = 1;
        py.flags.slow = 1;
        py.flags.rest = 1;
        py.flags.image = 1;
        py.flags.paralysis = 1;
        py.flags.protect_evil = 1;
        py.flags.invulnerability = 1;
        py.flags.blessed = 1;
        py.flags.heat_resistance = 1;
        py.flags.cold_resistance = 1;
        py.flags.detect_invisible = 1;
        py.flags.timed_infra = 1;
        py.flags.food = config::player::PLAYER_FOOD_FAINT - 1;
        py.misc.max_hp = 200;
        py.misc.current_hp = 100;
        py.misc.mana = 100;
        py.misc.current_mana = 50;
        py.misc.ac = py.misc.display_ac = 10;
        uint32_t timer_seed = 1;
        for (; timer_seed < 10000; ++timer_seed) {
            setRandomSeed(timer_seed);
            if (randomNumber(5) == 1 && randomNumber(8) == 1)
                break;
        }
        setRandomSeed(timer_seed);
        driver.keys(std::string(200, ' '));
        DungeonStep result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        while (driver.terminal.inputReady())
            (void) driver.terminal.read(0);
        CHECK(py.flags.heroism == 0 && py.flags.super_heroism == 0);
        CHECK(py.flags.blind == 0 && py.flags.confused == 0 && py.flags.afraid == 0 && py.flags.poisoned == 1);
        CHECK(py.flags.fast == 0 && py.flags.slow == 0 && py.flags.rest == 0);
        CHECK(py.flags.paralysis == 0 && py.flags.protect_evil == 0 && py.flags.invulnerability == 0);
        CHECK(py.flags.blessed == 0 && py.flags.detect_invisible == 0 && py.flags.timed_infra == 0);
        CHECK(py.flags.heat_resistance == 0 && py.flags.cold_resistance == 0);
        CHECK(py.flags.image == 0 && light.misc_use == 1);
        CHECK((py.flags.status & config::player::status::PY_WEAK) != 0u);
        py.flags.paralysis = 0;
        py.flags.status &= ~config::player::status::PY_PARALYSED;
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        driver.keys(std::string(200, ' '));
        result = driver.step();
        CHECK(result == DungeonStep::TurnCompleted || result == DungeonStep::ActionCompleted);
        while (driver.terminal.inputReady())
            (void) driver.terminal.read(0);
        if (!(light.misc_use == 0 && !py.carrying_light && py.flags.poisoned == 0 && py.flags.confused == 0 && py.flags.rest == 0))
            throw std::runtime_error("Unexpected expired states: light=" + std::to_string(light.misc_use) + " carrying=" + std::to_string(py.carrying_light) +
                                     " poison=" + std::to_string(py.flags.poisoned) + " confusion=" + std::to_string(py.flags.confused) + " rest=" + std::to_string(py.flags.rest));
    } else if (name == "game-no-pickup-directions") {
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
    } else if (name == "game-direction") {
        char prompt[] = "Direction?";
        int direction = 0;
        game.use_last_direction = false;
        game.command_count = 5;
        config::options::use_roguelike_keys = false;
        driver.keys("x6");
        CHECK(getDirectionWithMemory(prompt, direction));
        CHECK(direction == 6 && py.prev_dir == 6 && game.command_count == 5);
        game.use_last_direction = true;
        py.prev_dir = 3;
        CHECK(getDirectionWithMemory(prompt, direction) && direction == 3);
        game.use_last_direction = false;
        config::options::use_roguelike_keys = true;
        driver.keys("h");
        CHECK(getDirectionWithMemory(prompt, direction) && direction == 4);
        const char rogue_commands[] = {'y', 'k', 'u', 'l', 'n', 'j', 'b'};
        const int expected_directions[] = {7, 8, 9, 6, 3, 2, 1};
        for (size_t i = 0; i < sizeof(rogue_commands); ++i) {
            driver.keys(std::string(1, rogue_commands[i]));
            CHECK(getDirectionWithMemory(prompt, direction) && direction == expected_directions[i]);
        }
        driver.keys(".u");
        CHECK(getDirectionWithMemory(prompt, direction) && direction == 9);
        driver.keys(".");
        CHECK(getAllDirections("All directions?", direction) && direction == 5);
        driver.keys("x5");
        CHECK(getAllDirections("All directions?", direction) && direction == 5);
        driver.keys(std::string(1, ESCAPE));
        CHECK(!getDirectionWithMemory(prompt, direction));
        config::options::use_roguelike_keys = false;
        const char keypad_directions[] = {'1', '2', '3', '4', '6', '7', '8', '9'};
        const char run_commands[] = {'B', 'J', 'N', 'H', 'L', 'Y', 'K', 'U'};
        const char tunnel_commands[] = {CTRL_KEY('B'), CTRL_KEY('J'), CTRL_KEY('N'), CTRL_KEY('H'), CTRL_KEY('L'), CTRL_KEY('Y'), CTRL_KEY('K'), CTRL_KEY('U')};
        for (size_t i = 0; i < sizeof(keypad_directions); ++i) {
            driver.keys(std::string(".") + keypad_directions[i]);
            CHECK(normalizeCommandInput('.', false) == run_commands[i]);
            driver.keys(std::string("T") + keypad_directions[i]);
            CHECK(normalizeCommandInput('T', false) == tunnel_commands[i]);
        }
        driver.keys(std::string(1, ESCAPE));
        CHECK(normalizeCommandInput('.', false) == ' ');
        game.command_count = 0;
        ReturningMemoryTerminal returning_terminal;
        setTerminalBackend(&returning_terminal);
        abortProgram("coverage test");
        setTerminalBackend(&driver.terminal);
#ifndef _WIN32
        pid_t child = fork();
        CHECK(child >= 0);
        if (child == 0) {
            struct rlimit no_core{};
            no_core.rlim_cur = 0;
            no_core.rlim_max = 0;
            (void) setrlimit(RLIMIT_CORE, &no_core);
            ReturningMemoryTerminal child_terminal;
            setTerminalBackend(&child_terminal);
            abort_was_caught = 0;
            (void) std::signal(SIGABRT, catchAbort);
            if (setjmp(abort_environment) == 0) {
                exitProgram();
            }
            std::exit(abort_was_caught != 0 ? EXIT_SUCCESS : EXIT_FAILURE);
        }
        int child_status = 0;
        CHECK(waitpid(child, &child_status, 0) == child);
        CHECK(WIFEXITED(child_status) && WEXITSTATUS(child_status) == EXIT_SUCCESS);
#endif
    } else if (name == "player-stats") {
        int stat = PlayerAttr::A_CHR;
        setRandomSeed(918273);
        py.stats.current[stat] = 118;
        py.stats.max[stat] = 118;
        CHECK(!playerStatRandomIncrease(stat));
        py.stats.current[stat] = py.stats.max[stat] = 17;
        CHECK(playerStatRandomIncrease(stat));
        CHECK(py.stats.current[stat] == 18 && py.stats.max[stat] == 18);
        py.stats.current[stat] = 18;
        py.stats.max[stat] = 118;
        CHECK(playerStatRandomIncrease(stat));
        CHECK(py.stats.current[stat] > 18 && py.stats.current[stat] < 118);
        py.stats.current[stat] = 116;
        CHECK(playerStatRandomIncrease(stat) && py.stats.current[stat] == 117);

        py.stats.current[stat] = 3;
        CHECK(!playerStatRandomDecrease(stat));
        py.stats.current[stat] = 4;
        CHECK(playerStatRandomDecrease(stat) && py.stats.current[stat] == 3);
        py.stats.current[stat] = 19;
        CHECK(playerStatRandomDecrease(stat) && py.stats.current[stat] == 18);
        py.stats.current[stat] = 100;
        CHECK(playerStatRandomDecrease(stat));
        py.stats.current[stat] = py.stats.max[stat] = 75;
        CHECK(!playerStatRestore(stat));
        py.stats.current[stat] = 50;
        CHECK(playerStatRestore(stat) && py.stats.current[stat] == 75);
    } else if (name == "player-misc-edges") {
        playerSetGender(true);
        CHECK(std::strcmp(playerGetGenderLabel(), "Male") == 0);
        playerSetGender(false);
        CHECK(std::strcmp(playerGetGenderLabel(), "Female") == 0);
        playerSetGender(true);

        Coord_t position{10, 10};
        CHECK(playerMovePosition(1, position) && position.y == 11 && position.x == 9);
        CHECK(playerMovePosition(9, position) && position.y == 10 && position.x == 10);
        Coord_t edge{0, 0};
        CHECK(!playerMovePosition(7, edge) && edge.y == 0 && edge.x == 0);
        CHECK(playerMovePosition(0, edge) && edge.y == 0 && edge.x == 0);

        bool old_temp_light = dg.floor[py.pos.y][py.pos.x].temporary_light;
        bool old_perm_light = dg.floor[py.pos.y][py.pos.x].permanent_light;
        dg.floor[py.pos.y][py.pos.x].temporary_light = false;
        dg.floor[py.pos.y][py.pos.x].permanent_light = false;
        CHECK(playerNoLight());
        dg.floor[py.pos.y][py.pos.x].permanent_light = true;
        CHECK(!playerNoLight());
        dg.floor[py.pos.y][py.pos.x].temporary_light = old_temp_light;
        dg.floor[py.pos.y][py.pos.x].permanent_light = old_perm_light;

        int old_hp = py.misc.current_hp;
        playerTakesHit(1, "test damage");
        CHECK(py.misc.current_hp == old_hp - 1 && !game.character_is_dead);
        py.misc.current_hp = 0;
        playerTakesHit(1, "test fatal damage");
        CHECK(game.character_is_dead && dg.generate_new_level);
        CHECK(std::strcmp(game.character_died_from, "test fatal damage") == 0);

        Inventory_t bonus{};
        bonus.misc_use = 1;
        bonus.flags = config::treasure::flags::TR_STATS | config::treasure::flags::TR_STR | config::treasure::flags::TR_INT |
                      config::treasure::flags::TR_WIS | config::treasure::flags::TR_DEX | config::treasure::flags::TR_CON |
                      config::treasure::flags::TR_CHR | config::treasure::flags::TR_SEARCH | config::treasure::flags::TR_STEALTH |
                      config::treasure::flags::TR_SPEED | config::treasure::flags::TR_BLIND | config::treasure::flags::TR_TIMID |
                      config::treasure::flags::TR_INFRA;
        int old_search_chance = py.misc.chance_in_search;
        int old_fos = py.misc.fos;
        int old_stealth = py.misc.stealth_factor;
        playerAdjustBonusesForItem(bonus, 1);
        CHECK(py.misc.chance_in_search == old_search_chance + 1 && py.misc.fos == old_fos - 1 && py.misc.stealth_factor == old_stealth + 1);
        CHECK(py.flags.blind >= 1000 && py.flags.afraid >= 50 && py.flags.see_infra == 1);
        playerAdjustBonusesForItem(bonus, -1);

        const uint32_t equipped_flags[] = {config::treasure::flags::TR_SLOW_DIGEST, config::treasure::flags::TR_AGGRAVATE,
                                           config::treasure::flags::TR_TELEPORT, config::treasure::flags::TR_REGEN,
                                           config::treasure::flags::TR_RES_FIRE, config::treasure::flags::TR_RES_ACID,
                                           config::treasure::flags::TR_RES_COLD, config::treasure::flags::TR_FREE_ACT,
                                           config::treasure::flags::TR_SEE_INVIS, config::treasure::flags::TR_RES_LIGHT,
                                           config::treasure::flags::TR_FFALL};
        for (int slot = PlayerEquipment::Wield; slot < PlayerEquipment::Light; ++slot) {
            py.inventory[slot].category_id = TV_RING;
            py.inventory[slot].flags = config::treasure::flags::TR_SUST_STAT;
            py.inventory[slot].misc_use = (slot - PlayerEquipment::Wield) % 6 + 1;
        }
        py.inventory[PlayerEquipment::Wield].flags |= equipped_flags[0] | equipped_flags[1] | equipped_flags[2] | equipped_flags[3] |
                                                      equipped_flags[4] | equipped_flags[5] | equipped_flags[6] | equipped_flags[7] |
                                                      equipped_flags[8] | equipped_flags[9] | equipped_flags[10];
        py.inventory[PlayerEquipment::Head].misc_use = 99;
        py.flags.slow_digest = true;
        py.flags.regenerate_hp = true;
        playerRecalculateBonuses();
        CHECK(py.flags.slow_digest && py.flags.aggravate && py.flags.teleport && py.flags.regenerate_hp);
        CHECK(py.flags.resistant_to_fire && py.flags.resistant_to_acid && py.flags.resistant_to_cold && py.flags.free_action);
        CHECK(py.flags.see_invisible && py.flags.resistant_to_light && py.flags.free_fall);
        CHECK(py.flags.sustain_str && py.flags.sustain_int && py.flags.sustain_wis && py.flags.sustain_con && py.flags.sustain_dex && py.flags.sustain_chr);

        vtype_t died_from{};
        playerDiedFromString(&died_from, "orc", 0);
        CHECK(std::strcmp(died_from, "an orc") == 0);
        playerDiedFromString(&died_from, "dragon", config::monsters::move::CM_WIN);
        CHECK(std::strcmp(died_from, "The dragon") == 0);
        playerDiedFromString(&died_from, "troll", 0);
        CHECK(std::strcmp(died_from, "a troll") == 0);

        py.misc.au = 1;
        py.pack.unique_items = 1;
        int old_ac = py.misc.ac;
        py.misc.ac = -1000;
        for (int attack = 1; attack <= 24; ++attack) {
            uint32_t seed = (uint32_t) attack + 400;
            setRandomSeed(seed);
            while (randomNumber(20) == 1)
                setRandomSeed(++seed);
            setRandomSeed(seed);
            CHECK(playerTestAttackHits(attack, 50));
        }
        CHECK(playerTestAttackHits(99, 1));
        CHECK(!playerTestAttackHits(0, 1));
        py.misc.ac = old_ac;
    } else if (name == "player-door-actions") {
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
    } else if (name == "player-tunnel-rubble") {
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
    } else if (name == "player-disarm-traps") {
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
    } else if (name == "player-disarm-blocked") {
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
    } else if (name == "player-disarm-floor-roll" || name == "player-disarm-chest-roll") {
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
    } else if (name == "player-search-edges") {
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
    } else if (name == "player-search-trap") {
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
    } else if (name == "player-open-chest-lock" || name == "player-open-chest-confused" || name == "player-open-chest-fail") {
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
    } else if (name == "player-object-blocked") {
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
    } else if (name == "player-spell-learning") {
        py.misc.class_id = 1;
        py.misc.level = 50;
        py.flags.new_spells_to_learn = 1;
        for (uint8_t &order : py.flags.spells_learned_order)
            order = 99;
        py.inventory[0].category_id = TV_MAGIC_BOOK;
        py.inventory[0].flags = 1u;
        py.pack.unique_items = 1;
        dg.floor[py.pos.y][py.pos.x].temporary_light = true;
        driver.keys("a");
        playerGainSpells();
        CHECK((py.flags.spells_learnt & 1u) != 0u);
        CHECK(py.flags.spells_learned_order[0] == 0 && py.flags.new_spells_to_learn == 0);
        CHECK(py.misc.mana > 0);

        py.flags.spells_learnt = 0;
        py.flags.new_spells_to_learn = 1;
        dg.floor[py.pos.y][py.pos.x].temporary_light = true;
        driver.keys(std::string("z ") + ESCAPE);
        playerGainSpells();
        CHECK(py.flags.spells_learnt == 0u && py.flags.new_spells_to_learn == 1);

        py.misc.class_id = 2;
        py.flags.new_spells_to_learn = 1;
        py.flags.spells_learnt = 0;
        for (uint8_t &order : py.flags.spells_learned_order)
            order = 99;
        py.misc.mana = 0;
        setRandomSeed(1701);
        playerGainSpells();
        CHECK(py.flags.spells_learnt != 0u && py.flags.new_spells_to_learn == 0);
        CHECK(py.misc.mana > 0);

        py.misc.class_id = 1;
        py.flags.new_spells_to_learn = 1;
        py.flags.blind = 1;
        driver.keys(" ");
        playerGainSpells();
        CHECK(messageContains(driver, "can't see to read"));
        py.flags.blind = 0;
        py.flags.new_spells_to_learn = 1;
        dg.floor[py.pos.y][py.pos.x].temporary_light = false;
        dg.floor[py.pos.y][py.pos.x].permanent_light = false;
        driver.keys(" ");
        playerGainSpells();
        CHECK(messageContains(driver, "no light to read by"));

        py.flags.confused = 1;
        driver.keys(" ");
        playerGainSpells();
        CHECK(messageContains(driver, "too confused"));
        py.flags.confused = 0;

        dg.floor[py.pos.y][py.pos.x].temporary_light = true;
        py.pack.unique_items = 0;
        py.flags.spells_learnt = 0;
        py.flags.new_spells_to_learn = 1;
        driver.keys(" ");
        playerGainSpells();
        CHECK(messageContains(driver, "missing a book"));

        py.flags.new_spells_to_learn = 0;
        driver.keys(" ");
        playerGainSpells();
        CHECK(messageContains(driver, "can't learn any new spells"));
    } else if (name == "player-spell-count") {
        driver.keys(std::string(100, ' '));
        py.misc.class_id = 1;
        py.misc.level = 50;
        py.stats.used[PlayerAttr::A_INT] = 18;
        py.flags.spells_learnt = 0;
        py.flags.spells_forgotten = 1u;
        py.flags.new_spells_to_learn = 0;
        for (uint8_t &order : py.flags.spells_learned_order)
            order = 99;
        py.flags.spells_learned_order[0] = 0;
        playerCalculateAllowedSpellsCount(PlayerAttr::A_INT);
        CHECK((py.flags.spells_forgotten & 1u) == 0u && (py.flags.spells_learnt & 1u) != 0u);

        int high_spell = 0;
        while (high_spell < 31 && magic_spells[0][high_spell].level_required <= 1)
            ++high_spell;
        CHECK(high_spell < 31);
        py.misc.level = 1;
        py.flags.spells_learnt = 1u << high_spell;
        py.flags.spells_forgotten = 0;
        py.flags.spells_learned_order[0] = (uint8_t) high_spell;
        playerCalculateAllowedSpellsCount(PlayerAttr::A_INT);
        CHECK((py.flags.spells_learnt & (1u << high_spell)) == 0u);
        CHECK((py.flags.spells_forgotten & (1u << high_spell)) != 0u);

        int learned_order = 0;
        py.flags.spells_learnt = 0;
        py.flags.spells_forgotten = 0;
        for (int spell = 0; spell < 31 && learned_order < 2; ++spell) {
            if (magic_spells[0][spell].level_required <= 1) {
                py.flags.spells_learnt |= 1u << spell;
                py.flags.spells_learned_order[learned_order++] = (uint8_t) spell;
            }
        }
        CHECK(learned_order == 2);
        playerCalculateAllowedSpellsCount(PlayerAttr::A_INT);
        CHECK(py.flags.spells_forgotten != 0u);

        py.misc.level = 1;
        py.stats.used[PlayerAttr::A_INT] = 3;
        py.flags.spells_learnt = 0;
        py.flags.spells_forgotten = 0;
        py.flags.new_spells_to_learn = 0;
        playerCalculateAllowedSpellsCount(PlayerAttr::A_INT);
    } else if (name == "player-math-edges") {
        driver.keys(std::string(1000, ' '));
        py.misc.class_id = 1;
        py.misc.level = 50;
        py.flags.spells_learnt = 1;
        py.misc.mana = 1;
        py.misc.current_mana = 1;
        py.misc.current_mana_fraction = 0;
        bool seen_adjustment[8] = {};
        for (int stat_value = 3; stat_value <= 118; ++stat_value) {
            py.stats.used[PlayerAttr::A_INT] = stat_value;
            int adjustment = playerStatAdjustmentWisdomIntelligence(PlayerAttr::A_INT);
            if (adjustment >= 0 && adjustment < 8 && !seen_adjustment[adjustment]) {
                seen_adjustment[adjustment] = true;
                playerGainMana(PlayerAttr::A_INT);
            }
        }
        py.flags.spells_learnt = 0;
        playerGainMana(PlayerAttr::A_INT);
        CHECK(py.misc.mana == 0 && py.misc.current_mana == 0);

        py.flags.invulnerability = 1;
        py.flags.blessed = 1;
        py.flags.detect_invisible = 1;
        playerRecalculateBonuses();
        CHECK(py.misc.ac >= 102 && py.flags.see_invisible);

        py.inventory[PlayerEquipment::Wield].category_id = TV_SWORD;
        py.inventory[PlayerEquipment::Wield].weight = 300;
        py.stats.used[PlayerAttr::A_STR] = 1;
        py.weapon_is_heavy = false;
        playerStrength();
        CHECK(py.weapon_is_heavy);
        py.stats.used[PlayerAttr::A_STR] = 100;
        playerStrength();
        CHECK(!py.weapon_is_heavy);
        py.pack.heaviness = 10;
        py.pack.weight = 0;
        playerStrength();
        CHECK(py.pack.heaviness == 0);

        const int initial_weights[] = {0, 100, 300, 400};
        const int expected_damage[] = {25, 40, 55, 70};
        for (int outcome = 0; outcome < 4; ++outcome) {
            int base_weight = initial_weights[outcome];
            uint32_t seed = 1;
            int added_weight = 0;
            for (; seed < 100000; ++seed) {
                setRandomSeed(seed);
                (void) randomNumber(5000);
                added_weight = randomNumber(650);
                int final_weight = base_weight + added_weight;
                bool desired = outcome == 0   ? final_weight < 400
                               : outcome == 1 ? final_weight >= 400 && final_weight < 700
                               : outcome == 2 ? final_weight >= 700 && final_weight < 900
                                              : final_weight >= 900;
                if (desired)
                    break;
            }
            CHECK(seed < 100000);
            setRandomSeed(seed);
            CHECK(playerWeaponCriticalBlow(base_weight, 1000, 10, PlayerClassLevelAdj::BTH) == expected_damage[outcome]);
        }

        py.misc.saving_throw = 100;
        CHECK(playerSavingThrow());
        py.misc.saving_throw = -1000;
        CHECK(!playerSavingThrow());
        Creature_t experience_source{};
        experience_source.kill_exp_value = 1;
        experience_source.level = 1;
        py.misc.level = 2;
        py.misc.exp_fraction = 0x8000;
        playerGainKillExperience(experience_source);
        CHECK(py.misc.exp_fraction == 0 && py.misc.exp > 0);
        py.misc.level = 0;
        CHECK(std::strcmp(playerRankTitle(), "Babe in arms") == 0);
        py.misc.level = PLAYER_MAX_LEVEL + 1;
        playerSetGender(true);
        CHECK(std::strcmp(playerRankTitle(), "**KING**") == 0);
        playerSetGender(false);
        CHECK(std::strcmp(playerRankTitle(), "**QUEEN**") == 0);
        py.flags.afraid = 1;
        driver.keys(" ");
        playerAttackPosition(Coord_t{start.y, start.x + 1});
        CHECK(messageContains(driver, "You are too afraid"));
    } else if (name == "player-rest-edges") {
        playerSearchOn();
        CHECK((py.flags.status & config::player::status::PY_SEARCH) != 0u);
        game.command_count = 5;
        playerRestOn();
        CHECK(py.flags.rest == 5 && (py.flags.status & config::player::status::PY_REST) != 0u);
        playerRestOff();
        CHECK(py.flags.rest == 0 && (py.flags.status & config::player::status::PY_REST) == 0u);

        playerSearchOn();
        playerDisturb(1, 1);
        CHECK((py.flags.status & config::player::status::PY_SEARCH) == 0u);
        CHECK(py.running_tracker == 0);

        driver.keys("*\n");
        playerRestOn();
        CHECK(py.flags.rest == -SHRT_MAX);
        playerRestOff();

        driver.keys("32768\n ");
        playerRestOn();
        CHECK(py.flags.rest == 0 && game.player_free_turn);
    } else if (name == "player-takeoff-positions") {
        driver.keys(std::string(20, ' '));
        const PlayerEquipment slots[] = {PlayerEquipment::Wield, PlayerEquipment::Light, PlayerEquipment::Body};
        const int categories[] = {TV_SWORD, TV_LIGHT, TV_HARD_ARMOR};
        for (int index = 0; index < 3; ++index) {
            int object_id = 0;
            while (object_id < MAX_OBJECTS_IN_GAME && game_objects[object_id].category_id != categories[index])
                ++object_id;
            CHECK(object_id < MAX_OBJECTS_IN_GAME);
            inventoryItemCopyTo(object_id, py.inventory[slots[index]]);
            py.equipment_count = 1;
            py.pack.weight = py.inventory[slots[index]].weight;
            playerTakeOff(slots[index], -1);
            CHECK(py.inventory[slots[index]].category_id == TV_NOTHING && py.equipment_count == 0);
        }
    } else if (name == "inventory-drop-core") {
        driver.keys(std::string(1000, ' '));
        int arrow_id = 0;
        while (arrow_id < MAX_OBJECTS_IN_GAME && game_objects[arrow_id].category_id != TV_ARROW)
            ++arrow_id;
        CHECK(arrow_id < MAX_OBJECTS_IN_GAME);
        py.pack.unique_items = 1;
        inventoryItemCopyTo(arrow_id, py.inventory[0]);
        py.inventory[0].items_count = 3;
        py.pack.weight = py.inventory[0].weight * 3;
        inventoryDropItem(0, false);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].items_count == 2);
        CHECK(py.pack.weight == py.inventory[0].weight * 2);
        CHECK(dg.floor[py.pos.y][py.pos.x].treasure_id != 0);
        inventoryItemCopyTo(arrow_id, py.inventory[1]);
        py.pack.unique_items = 2;
        py.pack.weight += py.inventory[1].weight;
        inventoryDropItem(0, true);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].category_id == TV_ARROW);
        CHECK(py.pack.weight == py.inventory[0].weight);
        inventoryDropItem(0, true);
        CHECK(py.pack.unique_items == 0 && py.pack.weight == 0);

        int weapon_id = 0;
        while (weapon_id < MAX_OBJECTS_IN_GAME && game_objects[weapon_id].category_id != TV_SWORD)
            ++weapon_id;
        CHECK(weapon_id < MAX_OBJECTS_IN_GAME);
        inventoryItemCopyTo(weapon_id, py.inventory[PlayerEquipment::Wield]);
        py.equipment_count = 1;
        py.pack.weight = py.inventory[PlayerEquipment::Wield].weight;
        inventoryDropItem(PlayerEquipment::Wield, true);
        CHECK(py.equipment_count == 0 && py.pack.weight == 0);

        Inventory_t sword{};
        inventoryItemCopyTo(weapon_id, sword);
        sword.items_count = 2;
        Inventory_t one_sword{};
        inventoryTakeOneItem(&one_sword, &sword);
        CHECK(one_sword.items_count == 2);

        py.pack.unique_items = 1;
        inventoryItemCopyTo(WorldBuilder::itemId("ration"), py.inventory[0]);
        py.inventory[0].sub_category_id = ITEM_GROUP_MIN + 1;
        py.inventory[0].items_count = 2;
        py.pack.weight = py.inventory[0].weight * 2;
        inventoryDestroyItem(0);
        CHECK(py.pack.unique_items == 0 && py.pack.weight == 0);
    } else if (name == "inventory-attacks") {
        driver.keys(std::string(1000, ' '));
        py.misc.current_hp = py.misc.max_hp = 30000;
        py.pack.unique_items = 1;
        py.inventory[PlayerEquipment::Light].misc_use = 100;
        CHECK(inventoryDiminishLightAttack(true));
        CHECK(py.inventory[PlayerEquipment::Light].misc_use == 1);
        py.inventory[PlayerEquipment::Light].misc_use = 1000;
        CHECK(inventoryDiminishLightAttack(true));
        CHECK(py.inventory[PlayerEquipment::Light].misc_use > 1);
        py.flags.blind = 1;
        CHECK(!inventoryDiminishLightAttack(true));
        py.flags.blind = 0;
        py.inventory[PlayerEquipment::Light].misc_use = 0;
        CHECK(!inventoryDiminishLightAttack(true));

        int wand_id = 0;
        while (wand_id < MAX_OBJECTS_IN_GAME && game_objects[wand_id].category_id != TV_WAND)
            ++wand_id;
        CHECK(wand_id < MAX_OBJECTS_IN_GAME);
        inventoryItemCopyTo(wand_id, py.inventory[0]);
        py.inventory[0].misc_use = 3;
        int16_t monster_hp = 10;
        CHECK(inventoryDiminishChargesAttack(4, monster_hp, true));
        CHECK(monster_hp == 22 && py.inventory[0].misc_use == 0);
        CHECK(!inventoryDiminishChargesAttack(4, monster_hp, true));

        int staff_id = 0;
        while (staff_id < MAX_OBJECTS_IN_GAME && game_objects[staff_id].category_id != TV_STAFF)
            ++staff_id;
        CHECK(staff_id < MAX_OBJECTS_IN_GAME);
        inventoryItemCopyTo(staff_id, py.inventory[0]);
        py.inventory[0].misc_use = 2;
        py.inventory[0].identification = config::identification::ID_KNOWN2;
        CHECK(inventoryDiminishChargesAttack(3, monster_hp, true));
        CHECK(monster_hp == 28 && py.inventory[0].misc_use == 0);
        Inventory_t ration{};
        inventoryItemCopyTo(WorldBuilder::itemId("ration"), ration);
        ration.misc_use = 2;
        py.inventory[0] = ration;
        CHECK(!inventoryDiminishChargesAttack(3, monster_hp, true));

        for (int slot : {PlayerEquipment::Wield, PlayerEquipment::Body, PlayerEquipment::Arm, PlayerEquipment::Outer, PlayerEquipment::Hands,
                         PlayerEquipment::Head, PlayerEquipment::Feet}) {
            py.inventory[slot].to_hit = 1;
            py.inventory[slot].to_damage = 1;
            py.inventory[slot].to_ac = 1;
        }
        for (int target = 1; target <= 7; ++target) {
            uint32_t chosen_seed = 0;
            int draws_before = 0;
            for (uint32_t candidate = 1; candidate <= 1000 && chosen_seed == 0; ++candidate) {
                setRandomSeed(candidate);
                for (int draw = 0; draw < 20; ++draw) {
                    if (randomNumber(7) == target) {
                        chosen_seed = candidate;
                        draws_before = draw;
                        break;
                    }
                }
            }
            CHECK(chosen_seed != 0);
            for (int slot : {PlayerEquipment::Wield, PlayerEquipment::Body, PlayerEquipment::Arm, PlayerEquipment::Outer, PlayerEquipment::Hands,
                             PlayerEquipment::Head, PlayerEquipment::Feet}) {
                py.inventory[slot].to_hit = 1;
                py.inventory[slot].to_damage = 1;
                py.inventory[slot].to_ac = 1;
            }
            setRandomSeed(chosen_seed);
            for (int draw = 0; draw < draws_before; ++draw)
                (void) rnd();
            CHECK(executeDisenchantAttack());
        }

        py.flags.resistant_to_fire = true;
        py.flags.heat_resistance = 1;
        py.pack.unique_items = 1;
        int scroll_id = 0;
        while (scroll_id < MAX_OBJECTS_IN_GAME && game_objects[scroll_id].category_id != TV_SCROLL1)
            ++scroll_id;
        CHECK(scroll_id < MAX_OBJECTS_IN_GAME);
        inventoryItemCopyTo(scroll_id, py.inventory[0]);
        py.inventory[0].items_count = 1;
        py.pack.weight = py.inventory[0].weight;
        uint32_t seed = 1;
        for (; seed < 100000; ++seed) {
            setRandomSeed(seed);
            if (randomNumber(100) < 3)
                break;
        }
        CHECK(seed < 100000);
        setRandomSeed(seed);
        damageFire(30, "coverage test");
        CHECK(py.pack.unique_items == 0);

        const std::pair<int, int> armor_slots[] = {{PlayerEquipment::Body, TV_HARD_ARMOR}, {PlayerEquipment::Arm, TV_SHIELD},
                                                   {PlayerEquipment::Outer, TV_CLOAK},     {PlayerEquipment::Hands, TV_GLOVES},
                                                   {PlayerEquipment::Head, TV_HELM},       {PlayerEquipment::Feet, TV_BOOTS}};
        for (const auto &entry : armor_slots) {
            int armor_id = 0;
            while (armor_id < MAX_OBJECTS_IN_GAME && game_objects[armor_id].category_id != entry.second)
                ++armor_id;
            CHECK(armor_id < MAX_OBJECTS_IN_GAME);
            inventoryItemCopyTo(armor_id, py.inventory[entry.first]);
            py.inventory[entry.first].ac = 10;
            py.inventory[entry.first].to_ac = 1;
            py.inventory[entry.first].flags |= config::treasure::flags::TR_RES_ACID;
        }
        damageAcid(3, "coverage test");
        for (const auto &entry : armor_slots)
            py.inventory[entry.first].flags &= ~config::treasure::flags::TR_RES_ACID;
        damageAcid(3, "coverage test");
        damageCorrodingGas("coverage test");
        for (const auto &entry : armor_slots) {
            py.inventory[entry.first].ac = 0;
            py.inventory[entry.first].to_ac = 0;
        }
        setRandomSeed(7);
        damageAcid(3, "coverage test");

        for (const auto &entry : armor_slots)
            py.inventory[entry.first].flags |= config::treasure::flags::TR_RES_ACID;
        int sword_id = 0;
        while (sword_id < MAX_OBJECTS_IN_GAME && game_objects[sword_id].category_id != TV_SWORD)
            ++sword_id;
        CHECK(sword_id < MAX_OBJECTS_IN_GAME);
        py.pack.unique_items = 1;
        inventoryItemCopyTo(sword_id, py.inventory[0]);
        py.inventory[0].items_count = 1;
        py.pack.weight = py.inventory[0].weight;
        seed = 1;
        for (; seed < 100000; ++seed) {
            setRandomSeed(seed);
            (void) randomNumber(6);
            if (randomNumber(100) < 5)
                break;
        }
        CHECK(seed < 100000);
        setRandomSeed(seed);
        damageCorrodingGas("coverage test");
        CHECK(py.pack.unique_items == 0);

        int misc_id = 0;
        while (misc_id < MAX_OBJECTS_IN_GAME && game_objects[misc_id].category_id != TV_MISC)
            ++misc_id;
        CHECK(misc_id < MAX_OBJECTS_IN_GAME);
        py.pack.unique_items = 1;
        inventoryItemCopyTo(misc_id, py.inventory[0]);
        py.inventory[0].items_count = 1;
        py.pack.weight = py.inventory[0].weight;
        seed = 1;
        for (; seed < 100000; ++seed) {
            setRandomSeed(seed);
            (void) randomNumber(6);
            if (randomNumber(100) < 3)
                break;
        }
        CHECK(seed < 100000);
        py.flags.resistant_to_acid = true;
        setRandomSeed(seed);
        damageAcid(3, "coverage test");
        CHECK(py.pack.unique_items == 0);
        py.flags.resistant_to_acid = false;
        py.flags.resistant_to_cold = true;
        py.flags.cold_resistance = 1;
        py.flags.resistant_to_light = true;

        auto applyPackDamage = [&](uint8_t category, void (*effect)(int, const char *)) {
            int object_id = 0;
            while (object_id < MAX_OBJECTS_IN_GAME && game_objects[object_id].category_id != category)
                ++object_id;
            CHECK(object_id < MAX_OBJECTS_IN_GAME);
            py.pack.unique_items = 1;
            inventoryItemCopyTo(object_id, py.inventory[0]);
            py.inventory[0].items_count = 1;
            py.pack.weight = py.inventory[0].weight;
            setRandomSeed(7);
            effect(1, "coverage test");
        };
        for (uint8_t category : {TV_SWORD, TV_HELM, TV_SHIELD, TV_HARD_ARMOR, TV_WAND, TV_FOOD}) {
            int object_id = 0;
            while (object_id < MAX_OBJECTS_IN_GAME && game_objects[object_id].category_id != category)
                ++object_id;
            CHECK(object_id < MAX_OBJECTS_IN_GAME);
            py.pack.unique_items = 1;
            inventoryItemCopyTo(object_id, py.inventory[0]);
            py.inventory[0].items_count = 1;
            py.pack.weight = py.inventory[0].weight;
            setRandomSeed(7);
            damageCorrodingGas("coverage test");
        }
        for (uint8_t category : {TV_ARROW, TV_BOW, TV_HAFTED, TV_POLEARM, TV_BOOTS, TV_GLOVES, TV_CLOAK, TV_SOFT_ARMOR,
                                 TV_STAFF, TV_SCROLL1, TV_SCROLL2, TV_POTION1, TV_POTION2, TV_FLASK, TV_FOOD, TV_OPEN_DOOR, TV_CLOSED_DOOR})
            applyPackDamage(category, damageFire);
        for (uint8_t category : {TV_POTION1, TV_POTION2, TV_FLASK})
            applyPackDamage(category, damageCold);
        for (uint8_t category : {TV_RING, TV_WAND, TV_SPIKE})
            applyPackDamage(category, damageLightningBolt);
        auto destroyPackItem = [&](uint8_t category, uint32_t chance, void (*effect)(int, const char *)) {
            int object_id = 0;
            while (object_id < MAX_OBJECTS_IN_GAME && game_objects[object_id].category_id != category)
                ++object_id;
            CHECK(object_id < MAX_OBJECTS_IN_GAME);
            py.pack.unique_items = 1;
            inventoryItemCopyTo(object_id, py.inventory[0]);
            py.inventory[0].items_count = 1;
            py.pack.weight = py.inventory[0].weight;
            uint32_t candidate = 1;
            for (; candidate < 100000; ++candidate) {
                setRandomSeed(candidate);
                if (randomNumber(100) < chance)
                    break;
            }
            CHECK(candidate < 100000);
            setRandomSeed(candidate);
            effect(1, "coverage test");
            CHECK(py.pack.unique_items == 0);
        };
        destroyPackItem(TV_POTION1, 5, damageCold);
        destroyPackItem(TV_RING, 3, damageLightningBolt);
        for (uint8_t category : {TV_MISC, TV_CHEST, TV_BOLT, TV_ARROW, TV_BOW, TV_HAFTED, TV_POLEARM, TV_BOOTS, TV_GLOVES, TV_CLOAK, TV_SOFT_ARMOR, TV_FOOD})
            applyPackDamage(category, damageAcid);

        damagePoisonedGas(1, "coverage test");
        CHECK(py.flags.poisoned > 0);
        damageCold(1, "coverage test");
        damageLightningBolt(1, "coverage test");
        damageCorrodingGas("coverage test");
        damageAcid(1, "coverage test");
    } else if (name == "object-compaction") {
        const int categories[] = {TV_VIS_TRAP, TV_UP_STAIR, TV_DOWN_STAIR, TV_STORE_DOOR, TV_SECRET_DOOR, TV_GOLD};
        int object_id = 1;
        for (int category : categories) {
            int y = 2;
            int x = dg.width - object_id - 2;
            game.treasure.list[object_id].category_id = (uint8_t) category;
            dg.floor[y][x].treasure_id = (uint8_t) object_id;
            ++object_id;
        }
        Coord_t nearby_object{start.y, start.x + 1};
        game.treasure.list[object_id].category_id = TV_GOLD;
        dg.floor[nearby_object.y][nearby_object.x].treasure_id = (uint8_t) object_id;
        game.treasure.current_id = LEVEL_MAX_OBJECTS;
        setRandomSeed(1);
        (void) popt();
        CHECK(game.treasure.current_id == LEVEL_MAX_OBJECTS);
        for (int y = 0; y < dg.height; ++y) {
            for (int x = 0; x < dg.width; ++x) {
                if (dg.floor[y][x].treasure_id != 0 && (y != nearby_object.y || x != nearby_object.x))
                    dg.floor[y][x].treasure_id = 0;
            }
        }
        setRandomSeed(1);
        (void) popt();
        CHECK(dg.floor[nearby_object.y][nearby_object.x].treasure_id == 0);
        int const original_width = dg.width;
        dg.width = 120;
        Coord_t distant_object{start.y, 100};
        game.treasure.list[object_id + 1].category_id = TV_VIS_TRAP;
        dg.floor[distant_object.y][distant_object.x].treasure_id = (uint8_t) (object_id + 1);
        uint32_t seed = 1;
        for (;; ++seed) {
            setRandomSeed(seed);
            if (randomNumber(100) <= 15)
                break;
        }
        setRandomSeed(seed);
        (void) popt();
        CHECK(dg.floor[distant_object.y][distant_object.x].treasure_id == 0);
        dg.width = original_width;
        int level_zero_object = itemGetRandomObjectId(0, false);
        CHECK(level_zero_object >= 0 && level_zero_object < treasure_levels[0]);
    } else if (name == "character-create" || name == "character-create-female" || name == "character-create-exit" || name == "character-create-troll" ||
               name == "character-create-dwarf-priest") {
        bool female_elf_mage = name == "character-create-female";
        bool exit_after_creation = name == "character-create-exit";
        bool half_troll_warrior = name == "character-create-troll";
        bool dwarf_priest = name == "character-create-dwarf-priest";
        std::string creation_keys;
        if (female_elf_mage) {
            creation_keys = "cf ";
            creation_keys += '\x1b';
            creation_keys += "bRegression Hero\nx";
        } else if (half_troll_warrior) {
            creation_keys = "hm";
            creation_keys += '\x1b';
            creation_keys += "aTroll Hero\nx";
        } else if (dwarf_priest) {
            creation_keys = "fm";
            creation_keys += '\x1b';
            creation_keys += "bDwarf Hero\nx\n";
        } else {
            // Exercise help and invalid input at each selection, plus an invalid
            // stat prompt before rerolling and accepting the generated stats.
            creation_keys = "?";
            creation_keys += '\x1b';
            creation_keys += "xa?";
            creation_keys += '\x1b';
            creation_keys += "xmxx ";
            creation_keys += '\x1b';
            creation_keys += "?";
            creation_keys += '\x1b';
            creation_keys += exit_after_creation ? "xaRegression Hero\nQ" : "xaRegression Hero\nx";
        }
        bool exited = false;
        int const creation_count = half_troll_warrior ? 1000 : 1;
        if (half_troll_warrior) {
            // Exercise history trimming and the social-class upper bound with
            // padded background entries; restore the shared tables immediately.
            std::vector<std::string> padded_info(PLAYER_MAX_BACKGROUNDS);
            std::vector<const char *> original_info(PLAYER_MAX_BACKGROUNDS);
            std::vector<uint8_t> original_bonus(PLAYER_MAX_BACKGROUNDS);
            for (int i = 0; i < PLAYER_MAX_BACKGROUNDS; ++i) {
                Background_t &background = character_backgrounds[i];
                original_info[i] = background.info;
                original_bonus[i] = background.bonus;
                if (background.chart == 22) {
                    padded_info[i] = std::string("  ") + background.info;
                    background.info = padded_info[i].c_str();
                    background.bonus = 200;
                } else if (background.chart == 66) {
                    padded_info[i] = std::string(background.info) + "  ";
                    background.info = padded_info[i].c_str();
                }
            }
            driver.keys(creation_keys);
            setRandomSeed(1);
            characterCreate();
            for (int i = 0; i < PLAYER_MAX_BACKGROUNDS; ++i) {
                character_backgrounds[i].info = original_info[i];
                character_backgrounds[i].bonus = original_bonus[i];
            }
        }
        for (int i = 0; i < creation_count; ++i) {
            driver.keys(creation_keys);
            setRandomSeed(half_troll_warrior ? (uint32_t) i + 1 : (dwarf_priest ? 52 : 1));
            try {
                characterCreate();
            } catch (TerminalExit const &) {
                exited = true;
            }
        }
        CHECK(exited == exit_after_creation);
        if (female_elf_mage) {
            driver.keys("\n");
            printMessage(CNIL);
        }
        CHECK(py.misc.race_id == (female_elf_mage ? 2 : (half_troll_warrior ? 7 : (dwarf_priest ? 5 : 0))));
        CHECK(py.misc.class_id == (female_elf_mage ? 1 : (dwarf_priest ? 2 : 0)));
        CHECK(playerIsMale() != female_elf_mage);
        std::string expected_name = half_troll_warrior ? "Troll Hero" : (dwarf_priest ? "Dwarf Hero" : "Regression Hero");
        CHECK(std::string(py.misc.name) == expected_name);
        CHECK(py.misc.level == 1 && py.misc.current_hp == py.misc.max_hp && py.misc.max_hp > 0);
        CHECK(py.misc.social_class >= 1 && py.misc.social_class <= 100);
        CHECK(py.misc.age >= character_races[py.misc.race_id].base_age);
        CHECK(py.misc.height > 0 && py.misc.weight > 0 && py.misc.au >= 80);
        for (int i = 0; i < 6; ++i)
            CHECK(py.stats.max[i] >= 3 && py.stats.max[i] <= 118 && py.stats.current[i] == py.stats.max[i]);
        CHECK(py.base_hp_levels[0] == py.misc.hit_die);
        for (int i = 1; i < PLAYER_MAX_LEVEL; ++i)
            CHECK(py.base_hp_levels[i] > py.base_hp_levels[i - 1]);

        for (int slot = PlayerEquipment::Wield; slot < PLAYER_INVENTORY_SIZE; ++slot)
            inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[slot]);
        py.equipment_count = PLAYER_INVENTORY_SIZE - PlayerEquipment::Wield;
        py.pack.unique_items = 1;
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[0]);
        py.misc.level = PLAYER_MAX_LEVEL;
        char sheet_filename[] = "character-sheet.txt";
        CHECK(outputPlayerCharacterToFile(sheet_filename));
        std::ifstream sheet_file(sheet_filename);
        std::string sheet((std::istreambuf_iterator<char>(sheet_file)), std::istreambuf_iterator<char>());
        CHECK(sheet.find(expected_name) != std::string::npos);
        CHECK(sheet.find("Character Background") != std::string::npos);

        py.inventory[PlayerEquipment::Auxiliary].category_id = TV_NOTHING;
        char second_sheet_filename[] = "character-sheet-empty-slot.txt";
        CHECK(outputPlayerCharacterToFile(second_sheet_filename));

        driver.keys("yn");
        CHECK(outputPlayerCharacterToFile(sheet_filename));
        CHECK(!outputPlayerCharacterToFile(sheet_filename));
        CHECK(messageContains(driver, "Can't open file character-sheet.txt"));

    } else if (name == "item-description-corpus") {
        magicInitializeItemNames();
        int described = 0;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            Inventory_t item{};
            inventoryItemCopyTo(id, item);
            if (item.category_id == TV_NOTHING)
                continue;

            item.items_count = 2;
            item.to_hit = -2;
            item.to_damage = 3;
            item.to_ac = -1;
            item.misc_use = -3;
            item.identification |= config::identification::ID_KNOWN2 | config::identification::ID_SHOW_HIT_DAM | config::identification::ID_SHOW_P1;

            obj_desc_t description{};
            itemDescription(description, item, true);
            CHECK(description[0] != '\0');
            itemDescription(description, item, false);
            CHECK(description[0] != '\0');
            ++described;
        }
        CHECK(described > 300);
    } else if (name == "item-identification-state") {
        int potion_id = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            if (game_objects[id].category_id == TV_POTION1) {
                potion_id = id;
                break;
            }
        }
        CHECK(potion_id >= 0);
        inventoryItemCopyTo(potion_id, py.inventory[0]);
        inventoryItemCopyTo(potion_id, py.inventory[1]);
        py.inventory[0].items_count = 1;
        py.inventory[1].items_count = 2;
        py.pack.unique_items = 2;
        int item_id = 1;
        itemIdentify(py.inventory[1], item_id);
        CHECK(item_id == 0);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].items_count == 3);

        Inventory_t item{};
        inventoryItemCopyTo(potion_id, item);
        item.identification = config::identification::ID_MAGIK | config::identification::ID_EMPTY | config::identification::ID_DAMD;
        itemReplaceInscription(item, "note");
        CHECK(!spellItemIdentified(item));
        spellItemIdentifyAndRemoveRandomInscription(item);
        CHECK(spellItemIdentified(item));
        CHECK((item.identification & config::identification::ID_MAGIK) == 0);
        CHECK((item.identification & config::identification::ID_EMPTY) == 0);
        CHECK((item.identification & config::identification::ID_DAMD) != 0);
        CHECK(std::string(item.inscription) == "note");
        spellItemRemoveIdentification(item);
        CHECK(!spellItemIdentified(item));
        itemIdentificationClearEmpty(item);
        itemIdentifyAsStoreBought(item);
        CHECK((item.identification & config::identification::ID_STORE_BOUGHT) != 0);
        CHECK(spellItemIdentified(item));

        itemSetAsTried(item);
        obj_desc_t description{};
        itemDescription(description, item, true);
        CHECK(std::string(description).find("tried") == std::string::npos);
        item.identification &= ~config::identification::ID_STORE_BOUGHT;
        itemSetAsTried(item);
        itemDescription(description, item, true);
        CHECK(std::string(description).find("tried") != std::string::npos);
    } else if (name.rfind("item-inscribe-", 0) == 0) {
        bool empty = name == "item-inscribe-empty";
        bool long_description = name == "item-inscribe-long-description";
        if (!empty)
            driver.world.inventory("ration", 1);
        const char *saved_name = nullptr;
        int ration_id = WorldBuilder::itemId("ration");
        if (long_description) {
            saved_name = game_objects[ration_id].name;
            game_objects[ration_id].name = "& A deliberately lengthy ration name for inscription-boundary coverage~";
        }
        CHECK(driver.step() == DungeonStep::NeedsInput);
        if (name == "item-inscribe-replace" || name == "item-inscribe-cancel-entry")
            itemReplaceInscription(py.inventory[0], "old note");
        std::string keys = name == "item-inscribe-apply"              ? "{a food\n"
                           : long_description                             ? "{a note\n"
                           : name == "item-inscribe-replace"          ? "{a new note\n"
                           : name == "item-inscribe-cancel-entry"     ? std::string("{a ") + '\x1b'
                           : name == "item-inscribe-cancel-selection" ? std::string("{") + '\x1b'
                                                                      : "{";
        driver.keys(keys);
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        if (name == "item-inscribe-empty")
            CHECK(messageContains(driver, "You are not carrying anything to inscribe."));
        else if (name == "item-inscribe-apply")
            CHECK(std::string(py.inventory[0].inscription) == "food");
        else if (name == "item-inscribe-replace")
            CHECK(std::string(py.inventory[0].inscription) == "new note");
        else if (long_description)
            CHECK(std::string(py.inventory[0].inscription) == "note");
        else if (name == "item-inscribe-cancel-entry")
            CHECK(std::string(py.inventory[0].inscription) == "old note");
        else
            CHECK(py.inventory[0].inscription[0] == '\0');
        if (long_description)
            game_objects[ration_id].name = saved_name;
    } else if (name == "movement") {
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
    } else if (name == "movement-passive-search") {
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
    } else if (name == "movement-stay") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        playerMove(5, false);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        Coord_t valid_position = py.pos;
        py.pos.y = 0;
        playerMove(8, false);
        CHECK(py.pos.y == 0 && py.pos.x == valid_position.x);
        py.pos = valid_position;
    } else if (name == "movement-find-visible-monster") {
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
    } else if (name == "movement-panel-transition") {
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
    } else if (name == "counted-movement") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("#3 6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 1 && game.command_count == 2);
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 2 && game.command_count == 1);
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 3 && game.command_count == 0);
    } else if (name == "invalid-counted-command") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int turn = dg.game_turn;
        driver.keys("#3 Q");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(messageContains(driver, "Invalid command with a count."));
        CHECK(!game.character_is_dead && dg.game_turn == turn);
    } else if (name == "alternate-control-command") {
        game.wizard_mode = true;
        py.flags.blind = 5;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("^A");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.flags.blind == 1);
    } else if (name == "alternate-control-invalid") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("^1");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(messageContains(driver, "Type ^ <letter> for a control char"));
    } else if (name == "wizard-toggle-command") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(1, CTRL_KEY('W')) + " y");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(game.wizard_mode && (game.noscore & 0x2) != 0);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(1, CTRL_KEY('W')));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(!game.wizard_mode);
    } else if (name == "movement-confused") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        py.flags.confused = 20;
        setRandomSeed(1);
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x + 1);
    } else if (name == "run-safety-limit") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        py.running_tracker = 101;
        playerRunAndFind();
        CHECK(py.running_tracker == 0 && messageContains(driver, "stop running to catch your breath"));
    } else if (name == "run-find-blocked") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        dg.floor[start.y][start.x + 1].feature_id = TILE_GRANITE_WALL;
        playerFindInitialize(6);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        CHECK(py.running_tracker == 0 && game.command_count == 0);
        checkGameInvariants();
    } else if (name == "run-find-boundary-blocked") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        Coord_t edge{0, start.x};
        dungeonMoveCreatureRecord(py.pos, edge);
        py.pos = edge;
        dg.floor[edge.y][edge.x].feature_id = TILE_CORR_FLOOR;
        playerFindInitialize(8);
        CHECK(py.pos.y == edge.y && py.pos.x == edge.x);
        CHECK(py.running_tracker == 0 && game.command_count == 0);
    } else if (name == "run-find-edge-wall") {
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
    } else if (name == "run-find-deep-left" || name == "run-find-deep-right" || name == "run-find-deep-both") {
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
    } else if (name == "run-find-short-left" || name == "run-find-short-right" || name == "run-find-short-both" || name == "run-find-short-none") {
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
    } else if (name == "run-nonadjacent-open") {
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
    } else if (name == "run-corner-cut" || name == "run-corner-no-cut" || name == "run-corner-examine-no-cut" || name == "run-corner-potential") {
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
    } else if (name == "run-open-area") {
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
    } else if (name == "run-open-break-left" || name == "run-open-break-right" || name == "run-open-area-wall-change") {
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
    } else if (name == "run-open-area-reverse-change") {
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
    } else if (name.rfind("store-", 0) == 0) {
        int32_t sell_insult_offer = 0;
        int32_t purchase_insult_offer = 0;
        int store_id = name == "store-general" || name == "store-browse-pages" || name == "store-browse-entire" || name == "store-browse-toggle" || name == "store-command-branches" || name == "store-sell-full" || name == "store-sell-undesirable" || name == "store-sell-cancel" || name == "store-purchase-pack-full" || name == "store-closed" || name == "store-purchase-empty" || name == "store-purchase-select-cancel" || name == "store-purchase-no-gold-kick" || name == "store-purchase-haggle-kick" || name == "store-purchase-haggle-adjustment-insult" || name == "store-purchase-haggle-adjustment-retry" || name == "store-purchase-fixed" || name == "store-purchase-haggle" ||
                               name == "store-purchase-haggle-stack" || name == "store-purchase-haggle-cancel" || name == "store-purchase-haggle-no-gold" || name == "store-purchase-no-gold" ||
                               name == "store-sell-empty" || name.find("store-sell-ration") == 0
                           ? 0
                       : name == "store-armory"      ? 1
                       : name == "store-weaponsmith" ? 2
                       : name == "store-temple"      ? 3
                       : name == "store-alchemist"   ? 4
                                                     : 5;
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:" + std::to_string(372 + store_id), target.y, target.x, 1);
        if (name == "store-closed")
            stores[store_id].turns_left_before_closing = dg.game_turn + 1;
        else if (name == "store-purchase-empty")
            stores[store_id].unique_items_counter = 0;
        else if (name == "store-purchase-select-cancel") {
            stores[store_id].unique_items_counter = 1;
            stores[store_id].inventory[0].cost = 10;
            inventoryItemCopyTo(28, stores[store_id].inventory[0].item);
        }
        else if (name == "store-purchase-no-gold-kick") {
            stores[store_id].unique_items_counter = 1;
            stores[store_id].inventory[0].cost = 10;
            inventoryItemCopyTo(28, stores[store_id].inventory[0].item);
            stores[store_id].insults_counter = store_owners[stores[store_id].owner_id].max_insults;
            py.misc.au = 0;
        } else if (name == "store-purchase-haggle-kick" || name == "store-purchase-haggle-adjustment-insult" || name == "store-purchase-haggle-adjustment-retry") {
            stores[store_id].unique_items_counter = 1;
            stores[store_id].inventory[0].cost = 0;
            inventoryItemCopyTo(28, stores[store_id].inventory[0].item);
            stores[store_id].inventory[0].item.cost = 1000;
            stores[store_id].owner_id = 0;
            store_owners[0].max_cost = 10000;
            store_owners[0].min_inflate = 100;
            store_owners[0].max_inflate = 130;
            store_owners[0].haggles_per = name.find("store-purchase-haggle-adjustment-") == 0 ? 40 : 10;
            store_owners[0].max_insults = name == "store-purchase-haggle-adjustment-insult" ? 0 : 1;
            stores[store_id].insults_counter = name == "store-purchase-haggle-kick" ? store_owners[0].max_insults : 0;
            py.misc.au = 1000;
            if (name.find("store-purchase-haggle-adjustment-") == 0) {
                int32_t minimum = 0, maximum = 0;
                int32_t cost = storeItemSellPrice(stores[store_id], minimum, maximum, stores[store_id].inventory[0].item);
                purchase_insult_offer = std::max(1, cost * (200 - (int) store_owners[0].max_inflate) / 100) + 1;
            }
        }
        else if (name == "store-purchase-pack-full") {
            stores[store_id].unique_items_counter = 1;
            stores[store_id].inventory[0].cost = 10;
            Inventory_t dagger{};
            inventoryItemCopyTo(WorldBuilder::itemId("dagger"), dagger);
            stores[store_id].inventory[0].item = dagger;
            py.misc.au = 100;
            py.pack.unique_items = PlayerEquipment::Wield;
            py.pack.weight = dagger.weight * PlayerEquipment::Wield;
            for (int item_id = 0; item_id < PlayerEquipment::Wield; ++item_id)
                py.inventory[item_id] = dagger;
        } else if (name == "store-purchase-fixed" || name == "store-purchase-haggle" || name == "store-purchase-haggle-stack" || name == "store-purchase-haggle-cancel" || name == "store-purchase-haggle-no-gold" ||
                 name == "store-purchase-no-gold") {
            stores[store_id].unique_items_counter = 1;
            stores[store_id].inventory[0].cost = name == "store-purchase-haggle-stack" ? -1
                                                 : name == "store-purchase-haggle" || name == "store-purchase-haggle-cancel" || name == "store-purchase-haggle-no-gold" ? 0
                                                                                                                                                                    : 10;
            inventoryItemCopyTo(28, stores[store_id].inventory[0].item);
            if (name == "store-purchase-haggle-stack")
                stores[store_id].inventory[0].item.sub_category_id = ITEM_SINGLE_STACK_MIN;
            stores[store_id].inventory[0].item.items_count = name == "store-purchase-haggle-stack" ? 2 : 1;
            py.misc.au = name == "store-purchase-haggle" || name == "store-purchase-haggle-stack" || name == "store-purchase-haggle-cancel" ? 1000
                         : name == "store-purchase-fixed"                                                                                   ? 100
                                                                                                                                             : 0;
        } else if (name.find("store-sell-ration") == 0) {
            driver.world.inventory("ration", 1);
            driver.world.inventory("dagger", 1);
            stores[store_id].owner_id = 0;
            store_owners[0].max_cost = 1;
            stores[store_id].unique_items_counter = 13;
            for (int item_id = 0; item_id < stores[store_id].unique_items_counter; ++item_id) {
                inventoryItemCopyTo(name.find("insert-") != std::string::npos ? WorldBuilder::itemId("dagger") : 15, stores[store_id].inventory[item_id].item);
                stores[store_id].inventory[item_id].item.items_count = 1;
                stores[store_id].inventory[item_id].cost = 10;
            }
        } else if (name == "store-sell-full") {
            driver.world.inventory("ration", 1);
            Inventory_t filler{};
            inventoryItemCopyTo(WorldBuilder::itemId("ration"), filler);
            filler.sub_category_id++;
            filler.items_count = 1;
            stores[store_id].unique_items_counter = STORE_MAX_DISCRETE_ITEMS;
            for (int item_id = 0; item_id < STORE_MAX_DISCRETE_ITEMS; ++item_id)
                stores[store_id].inventory[item_id].item = filler;
        } else if (name == "store-sell-undesirable") {
            driver.world.inventory("ration", 1);
            py.inventory[0].identification |= config::identification::ID_DAMD;
        } else if (name == "store-sell-cancel") {
            driver.world.inventory("ration", 1);
        } else if (name == "store-browse-pages" || name == "store-browse-toggle" || name == "store-command-branches") {
            stores[store_id].unique_items_counter = 13;
            py.misc.au = 1000;
            for (int item_id = 0; item_id < stores[store_id].unique_items_counter; ++item_id) {
                inventoryItemCopyTo(344, stores[store_id].inventory[item_id].item);
                stores[store_id].inventory[item_id].item.items_count = 1;
                stores[store_id].inventory[item_id].cost = 10;
            }
            if (name == "store-command-branches") {
                py.pack.unique_items = 1;
                inventoryItemCopyTo(164, py.inventory[0]);
                py.pack.weight = py.inventory[0].weight;
                py.inventory[0].flags |= config::treasure::flags::TR_STATS | (1u << PlayerAttr::A_CHR);
                py.inventory[0].misc_use = 1;
            }
        } else if (name == "store-browse-entire") {
            stores[store_id].unique_items_counter = 1;
        }
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        if (name == "store-closed")
            driver.keys("6");
        else if (name == "store-purchase-empty")
            driver.keys(std::string("6p") + '\x1b');
        else if (name == "store-purchase-select-cancel")
            driver.keys(std::string("6p") + ESCAPE + ESCAPE);
        else if (name == "store-purchase-no-gold-kick")
            driver.keys("6pa ");
        else if (name == "store-purchase-haggle-kick")
            driver.keys("6pa1\n ");
        else if (name == "store-purchase-haggle-adjustment-insult")
            driver.keys("6pa" + std::to_string(purchase_insult_offer) + "\n ");
        else if (name == "store-purchase-haggle-adjustment-retry")
            driver.keys("6pa" + std::to_string(purchase_insult_offer) + "\n " + std::string(20, ESCAPE));
        else if (name == "store-purchase-pack-full")
            driver.keys(std::string("6pa") + ESCAPE + ESCAPE);
        else if (name == "store-purchase-haggle" || name == "store-purchase-haggle-stack")
            driver.keys(std::string("6pa1\n50\n45\n") + '\x1b' + '\x1b' + '\x1b' + '\x1b');
        else if (name == "store-purchase-haggle-cancel")
            driver.keys(std::string("6pa") + '\x1b' + '\x1b');
        else if (name == "store-purchase-haggle-no-gold")
            driver.keys(std::string("6pa45\n") + '\x1b' + '\x1b' + '\x1b');
        else if (name == "store-purchase-fixed" || name == "store-purchase-no-gold")
            driver.keys(std::string(name == "store-purchase-fixed" ? "6p!za" : "6pa") + '\x1b' + '\x1b');
        else if (name == "store-sell-empty")
            driver.keys(std::string("6s") + '\x1b');
        else if (name == "store-sell-ration-insult")
            driver.keys(std::string("6sa\n1\n ") + std::to_string(sell_insult_offer) + "\n" + std::string(20, ESCAPE));
        else if (name.find("store-sell-ration") == 0)
            driver.keys(name == "store-sell-ration-cancel-haggle" ? std::string("6sa") + ESCAPE + ESCAPE + ESCAPE
                                                                    : std::string(name == "store-sell-ration" || name == "store-sell-ration-insert-second-page" ? "6bsa\n1\n"
                                                                                                                                                              : "6sa\n1\n") +
                                                                          '\x1b' + '\x1b' + '\x1b' + '\x1b');
        else if (name == "store-sell-full" || name == "store-sell-undesirable")
            driver.keys(std::string("6sa") + ESCAPE + ESCAPE);
        else if (name == "store-sell-cancel")
            driver.keys(std::string("6s") + ESCAPE + ESCAPE);
        else if (name == "store-browse-pages")
            driver.keys(std::string("6bbpa") + ESCAPE + ESCAPE + ESCAPE + ESCAPE);
        else if (name == "store-browse-toggle")
            driver.keys(std::string("6bb") + ESCAPE);
        else if (name == "store-browse-entire")
            driver.keys(std::string("6b") + ESCAPE);
        else if (name == "store-command-branches")
            driver.keys(std::string("6zwa b") + ESCAPE + "bb" + ESCAPE);
        else
            driver.keys(std::string("6") + '\x1b');
        DungeonStep store_result = driver.step();
        CHECK(store_result == DungeonStep::TurnCompleted ||
              ((name == "store-sell-cancel" || name == "store-sell-ration-cancel-haggle") && store_result == DungeonStep::ActionCompleted));
        CHECK(py.pos.y == target.y && py.pos.x == target.x);
        CHECK(dg.floor[target.y][target.x].treasure_id != 0);
        if (name == "store-closed")
            CHECK(messageContains(driver, "The doors are locked."));
        else if (name == "store-purchase-empty")
            CHECK(messageContains(driver, "I am currently out of stock."));
        else if (name == "store-purchase-pack-full") {
            CHECK(py.misc.au == 100);
            CHECK(py.pack.unique_items == PlayerEquipment::Wield);
            CHECK(stores[store_id].unique_items_counter == 1);
        }
        else if (name == "store-purchase-fixed") {
            CHECK(py.misc.au == 90);
            CHECK(py.pack.unique_items == 1 && py.inventory[0].id == 28);
            CHECK(stores[store_id].unique_items_counter == 0);
        } else if (name == "store-purchase-no-gold") {
            CHECK(py.misc.au == 0);
            CHECK(py.pack.unique_items == 0);
            CHECK(stores[store_id].unique_items_counter == 1);
            CHECK(messageContains(driver, "You have not the gold"));
        } else if (name == "store-purchase-haggle-kick" || name == "store-purchase-haggle-adjustment-insult") {
            CHECK(stores[store_id].insults_counter == 0);
            CHECK(stores[store_id].turns_left_before_closing > dg.game_turn);
            bool kicked_msg = false;
            for (const char *speech : speech_get_out_of_my_store) {
                if (messageContains(driver, speech)) {
                    kicked_msg = true;
                    break;
                }
            }
            CHECK(kicked_msg);
        } else if (name == "store-purchase-haggle-adjustment-retry") {
            CHECK(py.misc.au == 1000 && stores[store_id].unique_items_counter == 1);
            CHECK(stores[store_id].insults_counter == 1);
        } else if (name == "store-purchase-haggle") {
            CHECK(py.misc.au == 955);
            CHECK(py.pack.unique_items == 1 && py.inventory[0].id == 28);
            CHECK(stores[store_id].unique_items_counter == 0);
            CHECK(stores[store_id].insults_counter == 0);
        } else if (name == "store-purchase-haggle-stack") {
            CHECK(py.misc.au == 955);
            CHECK(py.pack.unique_items == 1 && py.inventory[0].id == 28);
            CHECK(stores[store_id].unique_items_counter == 1);
            CHECK(stores[store_id].inventory[0].item.items_count == 1);
            CHECK(stores[store_id].inventory[0].cost == 45);
        } else if (name == "store-purchase-haggle-cancel") {
            CHECK(py.misc.au == 1000);
            CHECK(py.pack.unique_items == 0);
            CHECK(stores[store_id].unique_items_counter == 1);
        } else if (name == "store-purchase-haggle-no-gold") {
            CHECK(py.misc.au == 0);
            CHECK(py.pack.unique_items == 0);
            CHECK(stores[store_id].unique_items_counter == 1);
            CHECK(messageContains(driver, "You have not the gold"));
        } else if (name == "store-sell-empty")
            CHECK(messageContains(driver, "You have nothing to sell to this store!"));
        else if (name == "store-sell-ration-insult") {
            CHECK(stores[store_id].insults_counter == 0);
            CHECK(stores[store_id].turns_left_before_closing > dg.game_turn);
            CHECK(py.pack.unique_items == 2);
            CHECK(messageContains(driver, "OUT!!!"));
        } else if (name == "store-sell-ration-cancel-haggle") {
            CHECK(py.pack.unique_items == 2);
        } else if (name.find("store-sell-ration") == 0) {
            CHECK(py.pack.unique_items == 1);
            CHECK(py.misc.au > 0);
            CHECK(stores[store_id].unique_items_counter == 14);
            CHECK(messageContains(driver, "You've sold"));
        } else if (name == "store-sell-full") {
            CHECK(messageContains(driver, "I have not the room in my store"));
            CHECK(py.pack.unique_items == 1);
        } else if (name == "store-sell-undesirable") {
            CHECK(messageContains(driver, "I will not buy that!"));
            CHECK(py.pack.unique_items == 1);
        } else if (name == "store-sell-cancel") {
            CHECK(py.pack.unique_items == 1);
            CHECK(stores[store_id].unique_items_counter == 0);
        } else if (name == "store-browse-pages") {
            CHECK(stores[store_id].unique_items_counter == 12);
            CHECK(py.pack.unique_items == 1 && py.inventory[0].id == 344);
        } else if (name == "store-command-branches") {
            CHECK(stores[store_id].unique_items_counter == 13);
            CHECK(py.equipment_count == 1);
            CHECK(py.stats.used[PlayerAttr::A_CHR] > 10);
        }
    } else if (name.rfind("trigger-trap-", 0) == 0) {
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
    } else if (name == "pickup-item-gold") {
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
    } else if (name == "pickup-prompt-no" || name == "pickup-prompt-yes") {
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
    } else if (name == "pickup-overweight-no" || name == "pickup-overweight-yes") {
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
    } else if (name == "pickup-full-pack") {
        for (int item_id = 28; item_id < 50; ++item_id)
            driver.world.inventory("item:" + std::to_string(item_id), 1);
        driver.world.object("item:52", start.y, start.x + 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pack.unique_items == PlayerEquipment::Wield && dg.floor[start.y][start.x + 1].treasure_id != 0);
        CHECK(messageContains(driver, "You can't carry"));
    } else if (name == "movement-light-room" || name == "movement-lit-doorway") {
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
    } else if (name == "movement-blocked-door" || name == "movement-blocked-rubble") {
        int item_id = name == "movement-blocked-door" ? 368 : 396;
        driver.world.object("item:" + std::to_string(item_id), start.y, start.x + 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        driver.keys("6");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        CHECK(messageContains(driver, name == "movement-blocked-door" ? "closed door blocking" : "rubble blocking"));
    } else if (name == "corridor" || name == "junction" || name == "corner" || name == "corner-no-cut" || name == "door-stop" || name == "door-ignore" ||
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
    } else if (name == "save-roundtrip" || name == "load-fixture") {
        std::vector<unsigned char> save_level_header;
        if (name == "save-roundtrip") {
            strcpy(py.misc.name, "Regression Hero");
            py.misc.au = 1234;
            py.pack.unique_items = 1;
            inventoryItemCopyTo(0, py.inventory[0]);
            py.inventory[0].items_count = 2;
            itemReplaceInscription(py.inventory[0], "coverage-marker");
            py.misc.exp = py.misc.max_exp = 456;
            game.magic_seed = 123;
            game.town_seed = 456;
            const uint16_t level_header_values[] = {(uint16_t) dg.current_level, (uint16_t) py.pos.y, (uint16_t) py.pos.x,          (uint16_t) monster_multiply_total,
                                                    (uint16_t) dg.height,        (uint16_t) dg.width, (uint16_t) dg.panel.max_rows, (uint16_t) dg.panel.max_cols};
            for (uint16_t value : level_header_values) {
                save_level_header.push_back((unsigned char) (value & 0xFF));
                save_level_header.push_back((unsigned char) (value >> 8));
            }
            game.total_winner = true;
            int floor_object_id = popt();
            dg.floor[start.y][start.x + 2].treasure_id = (uint8_t) floor_object_id;
            inventoryItemCopyTo(WorldBuilder::itemId("dagger"), game.treasure.list[floor_object_id]);
            driver.world.monster("giant_white_centipede", start.y, start.x + 1, 25, 0);
            std::remove("roundtrip.sav");
            std::remove("roundtrip-retry.sav");
            removeTestDirectory("roundtrip.sav");
            CHECK(makeTestDirectory("roundtrip.sav") == 0);
            game.wizard_mode = false;
            game.character_saved = false;
            config::files::save_game = "roundtrip.sav";
            driver.keys(std::string(" y ") + '\x1b');
            CHECK(!saveGame());
            driver.keys(" y roundtrip-retry.sav\n");
            config::options::run_cut_corners = true;
            config::options::run_examine_corners = true;
            config::options::run_print_self = true;
            config::options::find_bound = true;
            config::options::prompt_to_pickup = true;
            config::options::use_roguelike_keys = true;
            config::options::show_inventory_weights = true;
            config::options::highlight_seams = true;
            config::options::run_ignore_doors = true;
            config::options::error_beep_sound = true;
            config::options::display_counts = true;
            creature_recall[1].movement = 1;
            creature_recall[1].kills = 3;
            creature_recall[1].attacks[0] = 2;
            stores[0].unique_items_counter = 1;
            stores[0].inventory[0].cost = 123;
            inventoryItemCopyTo(0, stores[0].inventory[0].item);
            itemReplaceInscription(stores[0].inventory[0].item, "store-marker");
            config::files::save_game = "roundtrip.sav";
            game.character_saved = false;
            panic_save = true;
            eof_flag = 1;
            CHECK(saveGame());
            CHECK(config::files::save_game == "roundtrip-retry.sav");
            eof_flag = 0;
            CHECK(removeTestDirectory("roundtrip.sav") == 0);
        } else {
            config::files::save_game = "fixtures/umoria-5.7.15.sav";
        }
        // Destroy the in-memory values so assertions cannot pass on stale state.
        py = Player_t{};
        dg = Dungeon_t{};
        dg.game_turn = -1;
        game = Game_t{};
        config::options::use_roguelike_keys = false;
        config::options::run_ignore_doors = false;
        config::options::run_cut_corners = false;
        config::options::run_examine_corners = false;
        config::options::run_print_self = false;
        config::options::find_bound = false;
        config::options::prompt_to_pickup = false;
        config::options::show_inventory_weights = false;
        config::options::highlight_seams = false;
        config::options::error_beep_sound = false;
        config::options::display_counts = false;
        bool generate = true;
        if (name == "save-roundtrip")
            setFixedUnixTime(1700000000 + 20 * 86400);
        CHECK(loadGame(generate));
        CHECK(!generate);
        CHECK(std::string(py.misc.name) == "Regression Hero");
        CHECK(py.misc.au == 1234 && py.misc.exp == 456);
        CHECK(game.magic_seed == 123 && game.town_seed == 456);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].items_count == 2);
        CHECK(config::options::use_roguelike_keys && config::options::run_ignore_doors);
        if (name == "save-roundtrip") {
            CHECK(config::options::run_cut_corners && config::options::run_examine_corners && config::options::run_print_self && config::options::find_bound);
            CHECK(config::options::prompt_to_pickup && config::options::show_inventory_weights && config::options::highlight_seams);
            CHECK(config::options::error_beep_sound && config::options::display_counts);
            CHECK(game.total_winner);
            CHECK(creature_recall[1].movement == 1 && creature_recall[1].kills == 3 && creature_recall[1].attacks[0] == 2);
            CHECK(stores[0].unique_items_counter <= STORE_MAX_DISCRETE_ITEMS);
            CHECK(dg.game_turn == 100 && dg.current_level == 1);
            CHECK(py.pos.y == start.y && py.pos.x == start.x);
            CHECK(dg.floor[start.y][start.x].creature_id == 1);
            CHECK(dg.floor[start.y][start.x + 1].feature_id == TILE_CORR_FLOOR);
            CHECK(dg.floor[start.y][start.x + 2].treasure_id != 0);
            CHECK(dg.floor[start.y][start.x + 1].creature_id != 0);
            game.to_be_wizard = true;
            dg.game_turn = -1;
            driver.keys(std::string(1000, ' '));
            bool retired_generate = true;
            CHECK(loadGame(retired_generate));
            CHECK(!retired_generate && game.to_be_wizard);
            game.to_be_wizard = false;
            setFixedUnixTime(1600000000);
            game.total_winner = false;
            game.character_is_dead = true;
            game.character_saved = false;
            py.misc.current_hp = -3;
            py.flags.food = -1;
            py.flags.poisoned = 5;
            config::files::save_game = "dead.sav";
            CHECK(saveGame());
            setFixedUnixTime(1700000000);
            dg.game_turn = -1;
            driver.keys(std::string(1000, ' '));
            bool departed_generate = true;
            CHECK(!loadGame(departed_generate));
            game.to_be_wizard = true;
            dg.game_turn = -1;
            driver.keys(std::string("n") + std::string(1000, ' '));
            bool declined_generate = false;
            CHECK(!loadGame(declined_generate));
            CHECK(game.to_be_wizard);
            dg.game_turn = -1;
            driver.keys(std::string("y") + std::string(1000, ' '));
            bool resurrected_generate = false;
            CHECK(loadGame(resurrected_generate));
            CHECK(!game.to_be_wizard);
            CHECK(resurrected_generate);
            CHECK(dg.current_level == 0);
            CHECK(py.misc.current_hp == 0 && py.flags.food == 0 && py.flags.poisoned == 1);

            game.character_is_dead = true;
            game.character_saved = false;
            dg.game_turn = -1;
            config::files::save_game = "dead-no-turn.sav";
            CHECK(saveGame());
            game.to_be_wizard = true;
            dg.game_turn = -1;
            driver.keys(std::string("y") + std::string(1000, ' '));
            bool rejected_resurrection = false;
            try {
                bool generate = true;
                (void) loadGame(generate);
            } catch (const TerminalExit &) {
                rejected_resurrection = true;
            }
            CHECK(rejected_resurrection);
            game.to_be_wizard = false;

            std::ifstream dead_save("dead.sav", std::ios::binary);
            std::vector<char> encoded((std::istreambuf_iterator<char>(dead_save)), std::istreambuf_iterator<char>());
            CHECK(encoded.size() > 6);
            std::vector<unsigned char> decoded(encoded.size());
            for (size_t i = 0; i < 4; ++i)
                decoded[i] = (unsigned char) encoded[i];
            unsigned char xor_state = decoded[3];
            for (size_t i = 4; i < encoded.size(); ++i) {
                unsigned char raw = (unsigned char) encoded[i];
                decoded[i] = raw ^ xor_state;
                xor_state = raw;
            }
            decoded[4] = (unsigned char) MON_MAX_CREATURES;
            decoded[5] = (unsigned char) (MON_MAX_CREATURES >> 8);
            xor_state = decoded[3];
            for (size_t i = 4; i < decoded.size(); ++i) {
                unsigned char raw = decoded[i] ^ xor_state;
                encoded[i] = (char) raw;
                xor_state = raw;
            }
            std::ofstream corrupt_save("corrupt-memory.sav", std::ios::binary);
            corrupt_save.write(encoded.data(), (std::streamsize) encoded.size());
            corrupt_save.close();
            config::files::save_game = "corrupt-memory.sav";
            dg.game_turn = -1;
            driver.keys(std::string(1000, ' '));
            bool rejected = false;
            try {
                bool generate = true;
                (void) loadGame(generate);
            } catch (const TerminalExit &) {
                rejected = true;
            }
            CHECK(rejected);

            std::ifstream roundtrip_save("roundtrip-retry.sav", std::ios::binary);
            std::vector<char> inventory_encoded((std::istreambuf_iterator<char>(roundtrip_save)), std::istreambuf_iterator<char>());
            std::vector<unsigned char> inventory_decoded(inventory_encoded.size());
            for (size_t i = 0; i < 4; ++i)
                inventory_decoded[i] = (unsigned char) inventory_encoded[i];
            xor_state = inventory_decoded[3];
            for (size_t i = 4; i < inventory_encoded.size(); ++i) {
                unsigned char raw = (unsigned char) inventory_encoded[i];
                inventory_decoded[i] = raw ^ xor_state;
                xor_state = raw;
            }
            const std::string marker = "coverage-marker";
            auto marker_position = std::search(inventory_decoded.begin() + 4, inventory_decoded.end(), marker.begin(), marker.end());
            CHECK(marker_position != inventory_decoded.end());
            size_t inventory_count_offset = (size_t) (marker_position - inventory_decoded.begin()) - 5;
            uint16_t invalid_inventory_count = (uint16_t) (PlayerEquipment::Wield + 1);
            inventory_decoded[inventory_count_offset] = (unsigned char) (invalid_inventory_count & 0xFF);
            inventory_decoded[inventory_count_offset + 1] = (unsigned char) (invalid_inventory_count >> 8);
            xor_state = inventory_decoded[3];
            for (size_t i = 4; i < inventory_decoded.size(); ++i) {
                unsigned char raw = inventory_decoded[i] ^ xor_state;
                inventory_encoded[i] = (char) raw;
                xor_state = raw;
            }
            std::ofstream corrupt_inventory("corrupt-inventory.sav", std::ios::binary);
            corrupt_inventory.write(inventory_encoded.data(), (std::streamsize) inventory_encoded.size());
            corrupt_inventory.close();
            config::files::save_game = "corrupt-inventory.sav";
            dg.game_turn = -1;
            driver.keys(std::string(1000, ' '));
            bool rejected_inventory = false;
            try {
                bool generate = true;
                (void) loadGame(generate);
            } catch (const TerminalExit &) {
                rejected_inventory = true;
            }
            CHECK(rejected_inventory);

            std::ifstream store_save("roundtrip-retry.sav", std::ios::binary);
            std::vector<char> store_encoded((std::istreambuf_iterator<char>(store_save)), std::istreambuf_iterator<char>());
            std::vector<unsigned char> store_decoded(store_encoded.size());
            for (size_t i = 0; i < 4; ++i)
                store_decoded[i] = (unsigned char) store_encoded[i];
            xor_state = store_decoded[3];
            for (size_t i = 4; i < store_encoded.size(); ++i) {
                unsigned char raw = (unsigned char) store_encoded[i];
                store_decoded[i] = raw ^ xor_state;
                xor_state = raw;
            }
            const std::string store_marker = "store-marker";
            auto store_marker_position = std::search(store_decoded.begin() + 4, store_decoded.end(), store_marker.begin(), store_marker.end());
            CHECK(store_marker_position != store_decoded.end());
            size_t store_count_offset = (size_t) (store_marker_position - store_decoded.begin()) - 12;
            store_decoded[store_count_offset] = (unsigned char) (STORE_MAX_DISCRETE_ITEMS + 1);
            xor_state = store_decoded[3];
            for (size_t i = 4; i < store_decoded.size(); ++i) {
                unsigned char raw = store_decoded[i] ^ xor_state;
                store_encoded[i] = (char) raw;
                xor_state = raw;
            }
            std::ofstream corrupt_store("corrupt-store.sav", std::ios::binary);
            corrupt_store.write(store_encoded.data(), (std::streamsize) store_encoded.size());
            corrupt_store.close();
            config::files::save_game = "corrupt-store.sav";
            dg.game_turn = -1;
            driver.keys(std::string(1000, ' '));
            bool rejected_store = false;
            try {
                bool generate = true;
                (void) loadGame(generate);
            } catch (const TerminalExit &) {
                rejected_store = true;
            }
            CHECK(rejected_store);

            std::ifstream map_save("roundtrip-retry.sav", std::ios::binary);
            std::vector<char> map_encoded((std::istreambuf_iterator<char>(map_save)), std::istreambuf_iterator<char>());
            std::vector<unsigned char> map_decoded(map_encoded.size());
            for (size_t i = 0; i < 4; ++i)
                map_decoded[i] = (unsigned char) map_encoded[i];
            xor_state = map_decoded[3];
            for (size_t i = 4; i < map_encoded.size(); ++i) {
                unsigned char raw = (unsigned char) map_encoded[i];
                map_decoded[i] = raw ^ xor_state;
                xor_state = raw;
            }
            auto level_header_position = std::search(map_decoded.begin() + 4, map_decoded.end(), save_level_header.begin(), save_level_header.end());
            CHECK(level_header_position != map_decoded.end());
            size_t creature_records = (size_t) (level_header_position - map_decoded.begin()) + save_level_header.size();
            CHECK(map_decoded[creature_records] != 0xFF);
            map_decoded[creature_records] = (unsigned char) (MAX_HEIGHT + 1);
            xor_state = map_decoded[3];
            for (size_t i = 4; i < map_decoded.size(); ++i) {
                unsigned char raw = map_decoded[i] ^ xor_state;
                map_encoded[i] = (char) raw;
                xor_state = raw;
            }
            std::ofstream corrupt_creature("corrupt-creature-coordinate.sav", std::ios::binary);
            corrupt_creature.write(map_encoded.data(), (std::streamsize) map_encoded.size());
            corrupt_creature.close();
            config::files::save_game = "corrupt-creature-coordinate.sav";
            dg.game_turn = -1;
            driver.keys(std::string(1000, ' '));
            bool rejected_creature_coordinate = false;
            try {
                bool generate = true;
                (void) loadGame(generate);
            } catch (const TerminalExit &) {
                rejected_creature_coordinate = true;
            }
            CHECK(rejected_creature_coordinate);

            std::ifstream treasure_save("roundtrip-retry.sav", std::ios::binary);
            std::vector<char> treasure_encoded((std::istreambuf_iterator<char>(treasure_save)), std::istreambuf_iterator<char>());
            std::vector<unsigned char> treasure_decoded(treasure_encoded.size());
            for (size_t i = 0; i < 4; ++i)
                treasure_decoded[i] = (unsigned char) treasure_encoded[i];
            xor_state = treasure_decoded[3];
            for (size_t i = 4; i < treasure_encoded.size(); ++i) {
                unsigned char raw = (unsigned char) treasure_encoded[i];
                treasure_decoded[i] = raw ^ xor_state;
                xor_state = raw;
            }
            level_header_position = std::search(treasure_decoded.begin() + 4, treasure_decoded.end(), save_level_header.begin(), save_level_header.end());
            CHECK(level_header_position != treasure_decoded.end());
            size_t treasure_records = (size_t) (level_header_position - treasure_decoded.begin()) + save_level_header.size();
            while (treasure_decoded[treasure_records] != 0xFF)
                treasure_records += 3;
            ++treasure_records;
            CHECK(treasure_decoded[treasure_records] != 0xFF);
            treasure_decoded[treasure_records] = (unsigned char) (MAX_HEIGHT + 1);
            xor_state = treasure_decoded[3];
            for (size_t i = 4; i < treasure_decoded.size(); ++i) {
                unsigned char raw = treasure_decoded[i] ^ xor_state;
                treasure_encoded[i] = (char) raw;
                xor_state = raw;
            }
            std::ofstream corrupt_treasure("corrupt-treasure-coordinate.sav", std::ios::binary);
            corrupt_treasure.write(treasure_encoded.data(), (std::streamsize) treasure_encoded.size());
            corrupt_treasure.close();
            config::files::save_game = "corrupt-treasure-coordinate.sav";
            dg.game_turn = -1;
            driver.keys(std::string(1000, ' '));
            bool rejected_treasure_coordinate = false;
            try {
                bool generate = true;
                (void) loadGame(generate);
            } catch (const TerminalExit &) {
                rejected_treasure_coordinate = true;
            }
            CHECK(rejected_treasure_coordinate);

            auto rejectsSaveData = [&](const std::string &filename, const std::vector<unsigned char> &decoded_save) {
                std::vector<char> encoded_save(decoded_save.size());
                for (size_t i = 0; i < 4; ++i)
                    encoded_save[i] = (char) decoded_save[i];
                unsigned char state = decoded_save[3];
                for (size_t i = 4; i < decoded_save.size(); ++i) {
                    unsigned char raw = decoded_save[i] ^ state;
                    encoded_save[i] = (char) raw;
                    state = raw;
                }
                std::ofstream corrupted(filename, std::ios::binary);
                corrupted.write(encoded_save.data(), (std::streamsize) encoded_save.size());
                corrupted.close();
                config::files::save_game = filename;
                dg.game_turn = -1;
                driver.keys(std::string(1000, ' '));
                bool rejected_file = false;
                try {
                    bool generate = true;
                    (void) loadGame(generate);
                } catch (const TerminalExit &) {
                    rejected_file = true;
                }
                CHECK(rejected_file);
            };

            std::ifstream malformed_source("roundtrip-retry.sav", std::ios::binary);
            std::vector<char> malformed_encoded((std::istreambuf_iterator<char>(malformed_source)), std::istreambuf_iterator<char>());
            std::vector<unsigned char> malformed_decoded(malformed_encoded.size());
            for (size_t i = 0; i < 4; ++i)
                malformed_decoded[i] = (unsigned char) malformed_encoded[i];
            xor_state = malformed_decoded[3];
            for (size_t i = 4; i < malformed_encoded.size(); ++i) {
                unsigned char raw = (unsigned char) malformed_encoded[i];
                malformed_decoded[i] = raw ^ xor_state;
                xor_state = raw;
            }
            level_header_position = std::search(malformed_decoded.begin() + 4, malformed_decoded.end(), save_level_header.begin(), save_level_header.end());
            CHECK(level_header_position != malformed_decoded.end());
            size_t creature_list = (size_t) (level_header_position - malformed_decoded.begin()) + save_level_header.size();
            while (malformed_decoded[creature_list] != 0xFF)
                creature_list += 3;
            ++creature_list;
            while (malformed_decoded[creature_list] != 0xFF)
                creature_list += 3;
            ++creature_list;
            size_t total_tiles = 0;
            size_t overflow_run = 0;
            while (total_tiles < (size_t) MAX_HEIGHT * MAX_WIDTH) {
                overflow_run = creature_list;
                if (total_tiles + UCHAR_MAX > (size_t) MAX_HEIGHT * MAX_WIDTH)
                    break;
                total_tiles += malformed_decoded[creature_list];
                creature_list += 2;
            }
            CHECK(total_tiles < (size_t) MAX_HEIGHT * MAX_WIDTH);
            malformed_decoded[overflow_run] = UCHAR_MAX;
            rejectsSaveData("corrupt-cave-run.sav", malformed_decoded);

            malformed_source.clear();
            malformed_source.seekg(0);
            malformed_encoded.assign((std::istreambuf_iterator<char>(malformed_source)), std::istreambuf_iterator<char>());
            for (size_t i = 0; i < 4; ++i)
                malformed_decoded[i] = (unsigned char) malformed_encoded[i];
            xor_state = malformed_decoded[3];
            for (size_t i = 4; i < malformed_encoded.size(); ++i) {
                unsigned char raw = (unsigned char) malformed_encoded[i];
                malformed_decoded[i] = raw ^ xor_state;
                xor_state = raw;
            }
            level_header_position = std::search(malformed_decoded.begin() + 4, malformed_decoded.end(), save_level_header.begin(), save_level_header.end());
            CHECK(level_header_position != malformed_decoded.end());
            creature_list = (size_t) (level_header_position - malformed_decoded.begin()) + save_level_header.size();
            while (malformed_decoded[creature_list] != 0xFF)
                creature_list += 3;
            ++creature_list;
            while (malformed_decoded[creature_list] != 0xFF)
                creature_list += 3;
            ++creature_list;
            total_tiles = 0;
            while (total_tiles < (size_t) MAX_HEIGHT * MAX_WIDTH) {
                total_tiles += malformed_decoded[creature_list];
                creature_list += 2;
            }
            uint16_t invalid_object_id = (uint16_t) (LEVEL_MAX_OBJECTS + 1);
            malformed_decoded[creature_list] = (unsigned char) (invalid_object_id & 0xFF);
            malformed_decoded[creature_list + 1] = (unsigned char) (invalid_object_id >> 8);
            rejectsSaveData("corrupt-object-count.sav", malformed_decoded);

            malformed_source.clear();
            malformed_source.seekg(0);
            malformed_encoded.assign((std::istreambuf_iterator<char>(malformed_source)), std::istreambuf_iterator<char>());
            for (size_t i = 0; i < 4; ++i)
                malformed_decoded[i] = (unsigned char) malformed_encoded[i];
            xor_state = malformed_decoded[3];
            for (size_t i = 4; i < malformed_encoded.size(); ++i) {
                unsigned char raw = (unsigned char) malformed_encoded[i];
                malformed_decoded[i] = raw ^ xor_state;
                xor_state = raw;
            }
            level_header_position = std::search(malformed_decoded.begin() + 4, malformed_decoded.end(), save_level_header.begin(), save_level_header.end());
            CHECK(level_header_position != malformed_decoded.end());
            creature_list = (size_t) (level_header_position - malformed_decoded.begin()) + save_level_header.size();
            while (malformed_decoded[creature_list] != 0xFF)
                creature_list += 3;
            ++creature_list;
            while (malformed_decoded[creature_list] != 0xFF)
                creature_list += 3;
            ++creature_list;
            total_tiles = 0;
            while (total_tiles < (size_t) MAX_HEIGHT * MAX_WIDTH) {
                total_tiles += malformed_decoded[creature_list];
                creature_list += 2;
            }
            uint16_t current_object_id = (uint16_t) malformed_decoded[creature_list] | ((uint16_t) malformed_decoded[creature_list + 1] << 8);
            creature_list += 2;
            for (int i = config::treasure::MIN_TREASURE_LIST_ID; i < current_object_id; ++i) {
                creature_list += 3;
                while (malformed_decoded[creature_list++] != 0)
                    ;
                creature_list += 28;
            }
            uint16_t invalid_monster_id = (uint16_t) (MON_TOTAL_ALLOCATIONS + 1);
            malformed_decoded[creature_list] = (unsigned char) (invalid_monster_id & 0xFF);
            malformed_decoded[creature_list + 1] = (unsigned char) (invalid_monster_id >> 8);
            rejectsSaveData("corrupt-monster-count.sav", malformed_decoded);

#ifndef _WIN32
            struct rlimit original_file_limit{};
            CHECK(getrlimit(RLIMIT_FSIZE, &original_file_limit) == 0);
            struct rlimit small_file_limit = original_file_limit;
            small_file_limit.rlim_cur = 64;
            CHECK(setrlimit(RLIMIT_FSIZE, &small_file_limit) == 0);
            auto original_sigxfsz_handler = std::signal(SIGXFSZ, SIG_IGN);
            std::remove("write-failure.sav");
            config::files::save_game = "write-failure.sav";
            game.character_saved = false;
            driver.keys(std::string(" ") + '\x1b');
            CHECK(!saveGame());
            std::signal(SIGXFSZ, original_sigxfsz_handler);
            CHECK(setrlimit(RLIMIT_FSIZE, &original_file_limit) == 0);

            struct rlimit original_fd_limit{};
            CHECK(getrlimit(RLIMIT_NOFILE, &original_fd_limit) == 0);
            struct rlimit small_fd_limit = original_fd_limit;
            small_fd_limit.rlim_cur = 3;
            CHECK(setrlimit(RLIMIT_NOFILE, &small_fd_limit) == 0);
            config::files::save_game = "roundtrip-retry.sav";
            dg.game_turn = -1;
            driver.keys(std::string(1000, ' '));
            bool rejected_open = false;
            try {
                bool generate = true;
                (void) loadGame(generate);
            } catch (const TerminalExit &) {
                rejected_open = true;
            }
            CHECK(setrlimit(RLIMIT_NOFILE, &original_fd_limit) == 0);
            CHECK(rejected_open);

            config::files::save_game = "roundtrip-retry.sav";
            game.character_saved = false;
            game.wizard_mode = true;
            driver.keys(" y");
            CHECK(saveGame());
            CHECK(saveGame());
            game.wizard_mode = false;
#endif
        }
    } else if (name == "load-old-version") {
        std::ifstream current_save("fixtures/umoria-5.7.15.sav", std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(current_save)), std::istreambuf_iterator<char>());
        CHECK(bytes.size() > 3);
        bytes[2] = (char) (CURRENT_VERSION_PATCH - 1);
        std::ofstream old_save("old-version.sav", std::ios::binary);
        old_save.write(bytes.data(), (std::streamsize) bytes.size());
        old_save.close();
        config::files::save_game = "old-version.sav";
        dg.game_turn = -1;
        driver.keys(std::string(1000, ' '));
        bool generate = true;
        CHECK(loadGame(generate));
        CHECK(!generate);
        CHECK(messageContains(driver, "Save file version 5.7 accepted on game version 5.7."));
    } else if (name == "load-alive-attempt") {
        config::files::save_game = "fixtures/umoria-5.7.15.sav";
        dg.game_turn = 100;
        driver.keys(std::string(1000, ' '));
        bool exited = false;
        try {
            bool generate = true;
            (void) loadGame(generate);
        } catch (const TerminalExit &) {
            exited = true;
        }
        CHECK(exited);
    } else if (name == "missing-save") {
        config::files::save_game = "does-not-exist.sav";
        bool generate = false;
        CHECK(!loadGame(generate));
        CHECK(generate);
    } else if (name == "equipment-wield") {
        driver.world.option("random_monsters", 0);
        driver.world.inventory("dagger", 1);
        int item_id = WorldBuilder::itemId("dagger");
        int weight = game_objects[item_id].weight;
        driver.enableInvariantChecks();
        driver.keys("wa          ");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pack.unique_items == 0);
        CHECK(py.equipment_count == 1);
        CHECK(py.pack.weight == weight);
        CHECK(py.inventory[PlayerEquipment::Wield].id == item_id);
        checkGameInvariants();
    } else if (name == "lamp-refill-not-lamp" || name == "lamp-refill-no-oil" || name == "lamp-refill-less-half" || name == "lamp-refill-half" ||
               name == "lamp-refill-more-half" || name == "lamp-refill-overflow") {
        bool has_oil = name == "lamp-refill-less-half" || name == "lamp-refill-half" || name == "lamp-refill-more-half" || name == "lamp-refill-overflow";
        if (has_oil)
            driver.world.inventory("item:268", 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);

        int light_id = name == "lamp-refill-not-lamp" ? 365 : 364;
        inventoryItemCopyTo(light_id, py.inventory[PlayerEquipment::Light]);
        py.inventory[PlayerEquipment::Light].misc_use = name == "lamp-refill-half" || name == "lamp-refill-less-half" ? 0
                                                       : name == "lamp-refill-more-half"                  ? 1
                                                       : name == "lamp-refill-overflow"                  ? 10000
                                                                                                            : 1000;
        if (name == "lamp-refill-less-half")
            py.inventory[0].misc_use = 2000;
        py.equipment_count = 0;
        py.pack.weight = 0;
        for (int i = 0; i < PLAYER_INVENTORY_SIZE; ++i) {
            bool occupied = i < py.pack.unique_items || (i >= PlayerEquipment::Wield && py.inventory[i].category_id != TV_NOTHING);
            if (occupied) {
                py.pack.weight += py.inventory[i].weight * py.inventory[i].items_count;
                if (i >= PlayerEquipment::Wield)
                    ++py.equipment_count;
            }
        }
        driver.enableInvariantChecks();

        driver.keys(has_oil ? "F  " : "F");
        DungeonStep result = driver.step();
        if (has_oil)
            CHECK(result == DungeonStep::TurnCompleted);
        else
            CHECK(result == DungeonStep::ActionCompleted);

        if (name == "lamp-refill-not-lamp")
            CHECK(messageContains(driver, "But you are not using a lamp."));
        else if (name == "lamp-refill-no-oil")
            CHECK(messageContains(driver, "You have no oil."));
        else {
            CHECK(py.pack.unique_items == 0);
            int expected_fuel = name == "lamp-refill-overflow" ? config::treasure::OBJECT_LAMP_MAX_CAPACITY
                                : name == "lamp-refill-half" ? config::treasure::OBJECT_LAMP_MAX_CAPACITY / 2
                                : name == "lamp-refill-more-half" ? 7501
                                                                    : 2000;
            CHECK(py.inventory[PlayerEquipment::Light].misc_use == expected_fuel);
            const char *expected_message = name == "lamp-refill-overflow" ? "Your lamp overflows, spilling oil on the ground."
                                          : name == "lamp-refill-half" ? "Your lamp is half full."
                                          : name == "lamp-refill-more-half" ? "Your lamp is more than half full."
                                                                             : "Your lamp is less than half full.";
            CHECK(messageContains(driver, expected_message));
        }
        checkGameInvariants();
    } else if (name == "examine-book-empty" || name == "examine-book-wrong-class" || name == "examine-book-blind" || name == "examine-book-no-light" ||
               name == "examine-book-confused") {
        if (name != "examine-book-empty") {
            int book_id = -1;
            for (int i = 0; i < MAX_OBJECTS_IN_GAME; ++i)
                if (game_objects[i].category_id == TV_MAGIC_BOOK) {
                    book_id = i;
                    break;
                }
            CHECK(book_id >= 0);
            driver.world.inventory("item:" + std::to_string(book_id), 1);
        }
        if (name != "jam-door-monster-blocks")
            driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        if (name == "examine-book-blind")
            py.flags.blind = 1;
        else if (name == "examine-book-no-light") {
            py.inventory[PlayerEquipment::Light].misc_use = 0;
            py.carrying_light = false;
            dg.floor[py.pos.y][py.pos.x].temporary_light = false;
            dg.floor[py.pos.y][py.pos.x].permanent_light = false;
        } else if (name == "examine-book-confused")
            py.flags.confused = 1;
        driver.keys(name == "examine-book-wrong-class" ? "ba" : "b");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        if (name == "examine-book-empty")
            CHECK(messageContains(driver, "You are not carrying any books."));
        else if (name == "examine-book-wrong-class")
            CHECK(messageContains(driver, "You do not understand the language."));
        else if (name == "examine-book-blind")
            CHECK(messageContains(driver, "You can't see to read your spell book!"));
        else if (name == "examine-book-no-light")
            CHECK(messageContains(driver, "You have no light to read by."));
        else
            CHECK(messageContains(driver, "You are too confused."));
        checkGameInvariants();
    } else if (name == "spell-phase-door") {
        driver.world.option("random_monsters", 0);
        driver.world.inventory("item:318", 1);
        for (int y = 3; y <= 15; ++y)
            for (int x = 13; x <= 30; ++x)
                driver.world.terrain(y, x, "floor", 1);
        py.misc.class_id = 1;
        driver.enableInvariantChecks();
        py.misc.current_mana = py.misc.mana = 10;
        py.stats.used[PlayerAttr::A_INT] = 18;
        py.flags.spells_learnt = (uint32_t) (1u << 2);
        py.flags.spells_worked = 0;
        py.flags.spells_learned_order[0] = 2;
        Coord_t start = py.pos;
        int32_t initial_experience = py.misc.exp;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        setRandomSeed(13);
        driver.keys("mac          ");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y != start.y || py.pos.x != start.x);
        CHECK(py.misc.current_mana == 8);
        CHECK((py.flags.spells_worked & (uint32_t) (1u << 2)) != 0u);
        CHECK(py.misc.exp > initial_experience);
        checkGameInvariants();
    } else if (name.rfind("mage-", 0) == 0) {
        if (name == "mage-detect-monsters" || name == "mage-sleep-monster" || name == "mage-speed-monster")
            driver.world.monster("kobold", py.pos.y, py.pos.x + 1, 1000, name == "mage-detect-monsters" ? 1000 : 0);
        if (name == "mage-wall-to-mud")
            driver.world.terrain(py.pos.y, py.pos.x + 1, "wall", 0);
        bool needs_book = name != "mage-no-book";
        bool is_cast = name == "mage-magic-missile" || name == "mage-failure" || name == "mage-faint-health" || name == "mage-cancel-spell" || name == "mage-cure-light" ||
                       name == "mage-haste-self" || name == "mage-out-of-mana" || name == "mage-detect-monsters" || name == "mage-light-area" || name == "mage-cure-poison" ||
                       name == "mage-create-food" || name == "mage-wall-to-mud" || name == "mage-sleep-monster" || name == "mage-speed-monster" ||
                       name == "mage-create-food-occupied";
        int book_id =
            name == "mage-haste-self"                                  ? 321
            : name == "mage-cure-poison" || name == "mage-wall-to-mud" ? 319
            : name == "mage-create-food" || name == "mage-create-food-occupied" || name == "mage-sleep-monster" || name == "mage-speed-monster" || name == "mage-faint-health"
                ? 320
                : 318;
        int spell_id = name == "mage-magic-missile" || name == "mage-failure" || name == "mage-cancel-spell" || name == "mage-out-of-mana" ? 0
                       : name == "mage-detect-monsters"                                                                                    ? 1
                       : name == "mage-light-area"                                                                                         ? 3
                       : name == "mage-cure-light"                                                                                         ? 4
                       : name == "mage-cure-poison"                                                                                        ? 11
                       : name == "mage-create-food" || name == "mage-create-food-occupied"                                                 ? 16
                       : name == "mage-wall-to-mud"                                                                                        ? 15
                       : name == "mage-sleep-monster"                                                                                      ? 18
                       : name == "mage-faint-health"                                                                                       ? 18
                       : name == "mage-speed-monster"                                                                                      ? 23
                       : name == "mage-haste-self"                                                                                         ? 27
                                                                                                                                           : -1;
        int level = name == "mage-cure-light"    ? 3
                    : name == "mage-cure-poison" ? 5
                    : name == "mage-create-food" || name == "mage-create-food-occupied" || name == "mage-wall-to-mud" || name == "mage-sleep-monster" || name == "mage-faint-health"
                        ? 9
                    : name == "mage-speed-monster" ? 17
                    : name == "mage-haste-self"    ? 25
                                                   : 1;
        prepareMageSpell(driver, needs_book ? book_id : -1, is_cast ? spell_id : -1, level);
        if (name == "mage-create-food-occupied") {
            int object_id = popt();
            inventoryItemCopyTo(21, game.treasure.list[object_id]);
            dg.floor[py.pos.y][py.pos.x].treasure_id = (uint8_t) object_id;
        }
        if (name == "mage-not-mage")
            py.misc.class_id = 0;
        if (name == "mage-blind")
            py.flags.blind = 1;
        else if (name == "mage-confused")
            py.flags.confused = 1;
        else if (name == "mage-no-light") {
            py.inventory[PlayerEquipment::Light].misc_use = 0;
            py.carrying_light = false;
            dg.floor[py.pos.y][py.pos.x].temporary_light = false;
            dg.floor[py.pos.y][py.pos.x].permanent_light = false;
        }
        if (name == "mage-cure-light")
            py.misc.current_hp = 1;
        if (name == "mage-cure-poison")
            py.flags.poisoned = 20;
        if (name == "mage-out-of-mana" || name == "mage-faint-health")
            py.misc.current_mana = 0;
        if (name == "mage-failure") {
            py.misc.level = 1;
            py.stats.used[PlayerAttr::A_INT] = 3;
        }
        int target_monster_id = dg.floor[py.pos.y][py.pos.x + 1].creature_id;
        int target_monster_speed = target_monster_id == 0 ? 0 : monsters[target_monster_id].speed;
        int initial_hp = py.misc.current_hp;
        int32_t initial_experience = py.misc.exp;
        uint32_t spell_seed = name == "mage-failure" ? 1 : 13;
        if (name == "mage-faint-health") {
            int chance = spellChanceOfSuccess(spell_id);
            int paralysis_range = 5 * magic_spells[py.misc.class_id - 1][spell_id].mana_required;
            for (uint32_t seed = 1; seed < 100000; ++seed) {
                setRandomSeed(seed);
                int cast_roll = randomNumber(100);
                (void) randomNumber(paralysis_range);
                if (cast_roll >= chance && randomNumber(3) == 1) {
                    spell_seed = seed;
                    break;
                }
            }
        }
        setRandomSeed(spell_seed);

        std::string keys = name == "mage-no-book" || name == "mage-not-mage" || name == "mage-blind" || name == "mage-no-light" || name == "mage-confused" ? "m"
                           : name == "mage-cancel-book"                                        ? std::string("m") + '\x1b'
                           : name == "mage-cancel-spell"                                       ? std::string("ma") + '\x1b'
                           : name == "mage-faint-health"                                       ? "macy"
                           : name == "mage-unknown"                                            ? "ma"
                           : name == "mage-magic-missile" || name == "mage-failure"            ? "maa6"
                           : name == "mage-detect-monsters"                                    ? "mab "
                           : name == "mage-light-area"                                         ? "mad"
                           : name == "mage-cure-light"                                         ? "mae"
                           : name == "mage-cure-poison"                                        ? "mae"
                           : name == "mage-create-food" || name == "mage-create-food-occupied" ? "maa"
                           : name == "mage-wall-to-mud"                                        ? "mai6"
                           : name == "mage-sleep-monster"                                      ? "mac"
                           : name == "mage-speed-monster"                                      ? "mah6"
                           : name == "mage-haste-self"                                         ? "mad"
                                                                                               : "maay6";
        driver.keys(keys);
        DungeonStep result = driver.step();
        if (name == "mage-no-book")
            CHECK(driver.terminal.screenText().find("But you are not carrying any spell-books!") != std::string::npos);
        else if (name == "mage-not-mage")
            CHECK(messageContains(driver, "You can't cast spells!"));
        else if (name == "mage-blind")
            CHECK(messageContains(driver, "You can't see to read your spell book!"));
        else if (name == "mage-no-light")
            CHECK(messageContains(driver, "You have no light to read by."));
        else if (name == "mage-confused")
            CHECK(messageContains(driver, "You are too confused."));
        else if (name == "mage-cancel-book")
            CHECK(result == DungeonStep::ActionCompleted && py.misc.current_mana == 100);
        else if (name == "mage-cancel-spell")
            CHECK(result == DungeonStep::ActionCompleted && py.misc.current_mana == 100);
        else if (name == "mage-unknown")
            CHECK(messageContains(driver, "You don't know any spells in that book."));
        else if (name == "mage-failure") {
            CHECK(result == DungeonStep::TurnCompleted);
            CHECK(messageContains(driver, "You failed to get the spell off!"));
            CHECK(py.flags.spells_worked == 0u);
        } else if (name == "mage-create-food-occupied") {
            CHECK(result == DungeonStep::ActionCompleted && game.player_free_turn && py.misc.current_mana == 100);
            CHECK(messageContains(driver, "There is already an object under you."));
        } else if (name == "mage-faint-health") {
            CHECK(result == DungeonStep::TurnCompleted && py.flags.paralysis > 0);
            CHECK(messageContains(driver, "You have damaged your health!"));
        } else {
            CHECK(result == DungeonStep::TurnCompleted);
            CHECK((py.flags.spells_worked & (uint32_t) (1u << spell_id)) != 0u);
            CHECK(py.misc.exp > initial_experience);
            if (name == "mage-magic-missile") {
                CHECK(py.misc.current_mana < 100);
                int32_t experience_after_first_cast = py.misc.exp;
                int16_t mana_after_first_cast = py.misc.current_mana;
                driver.keys("maa6");
                CHECK(driver.step() == DungeonStep::TurnCompleted);
                CHECK(py.misc.exp == experience_after_first_cast);
                CHECK(py.misc.current_mana < mana_after_first_cast);
            } else if (name == "mage-detect-monsters") {
                int monster_id = dg.floor[py.pos.y][py.pos.x + 1].creature_id;
                CHECK(monster_id != 0);
                CHECK(monsters[monster_id].lit);
            } else if (name == "mage-light-area")
                CHECK(dg.floor[py.pos.y][py.pos.x].permanent_light);
            else if (name == "mage-cure-light")
                CHECK(py.misc.current_hp > initial_hp);
            else if (name == "mage-cure-poison")
                CHECK(py.flags.poisoned == 1);
            else if (name == "mage-create-food")
                CHECK(dg.floor[py.pos.y][py.pos.x].treasure_id != 0 && game.treasure.list[dg.floor[py.pos.y][py.pos.x].treasure_id].id == config::dungeon::objects::OBJ_MUSH);
            else if (name == "mage-wall-to-mud")
                CHECK(dg.floor[py.pos.y][py.pos.x + 1].feature_id <= MAX_OPEN_SPACE);
            else if (name == "mage-sleep-monster")
                CHECK(target_monster_id != 0 && monsters[target_monster_id].sleep_count > 0);
            else if (name == "mage-speed-monster")
                CHECK(target_monster_id != 0 && monsters[target_monster_id].speed < target_monster_speed);
            else if (name == "mage-haste-self")
                CHECK(py.flags.fast > 0);
            else
                CHECK(py.misc.current_mana == 0 && py.flags.paralysis > 0);
        }
        checkGameInvariants();
    } else if (name.rfind("prayer-", 0) == 0) {
        driver.world.option("random_monsters", 0);
        bool has_book = name != "prayer-empty-pack" && name != "prayer-no-holy-book" && name != "prayer-non-priest";
        bool is_priest = name != "prayer-non-priest";
        int spell_choice = prayerChoiceForScenario(name);
        bool high_level_prayer = spell_choice >= 4 && name != "prayer-resist-heat-cold";
        int book_id = 322;
        if (name == "prayer-no-holy-book")
            driver.world.inventory("dagger", 1);
        else if (has_book)
            driver.world.inventory("item:" + std::to_string(book_id), 1);
        if (name == "prayer-remove-curse") {
            driver.world.inventory("dagger", 1);
            py.inventory[1].flags |= config::treasure::flags::TR_CURSED;
        }
        if (name == "prayer-create-food-occupied")
            driver.world.object("ration", py.pos.y, py.pos.x, 1);
        if (name == "prayer-blind-creature" || name == "prayer-blind-creature-cancel")
            addCombatant(driver, "kobold", 20000, 1000);
        if (has_book)
            py.inventory[0].flags = (uint32_t) (1u << spell_choice);
        py.misc.class_id = is_priest ? 2 : 0;
        if (name == "prayer-resist-heat-cold")
            py.misc.level = 10;
        else if (high_level_prayer) {
            py.misc.level = 40;
            py.inventory[0].flags = (uint32_t) (1u << spell_choice);
        }
        py.misc.current_hp = 10;
        py.misc.current_mana = py.misc.mana = 10;
        if (high_level_prayer)
            py.misc.current_mana = py.misc.mana = 100;
        if (name == "prayer-fatigue")
            py.misc.current_mana = 0;
        py.stats.used[PlayerAttr::A_WIS] = 18;
        if (name == "prayer-concentration") {
            py.misc.level = 39;
            py.misc.current_mana = 0;
            py.misc.mana = 40;
            py.stats.used[PlayerAttr::A_WIS] = 3;
            py.inventory[0].flags = (uint32_t) (1u << spell_choice);
        }
        py.flags.spells_learnt = name == "prayer-no-prayers" ? 0u : (uint32_t) (1u << spell_choice);
        py.flags.spells_worked = 0;
        if (name == "prayer-repeat")
            py.flags.spells_worked = (uint32_t) (1u << spell_choice);
        py.flags.spells_learned_order[0] = (uint8_t) spell_choice;
        if (name == "prayer-remove-fear")
            py.flags.afraid = 20;
        else if (name == "prayer-slow-poison" || name == "prayer-neutralize-poison" || name == "prayer-holy-word" || name == "prayer-holy-word-extend")
            py.flags.poisoned = 10;
        if (name == "prayer-holy-word" || name == "prayer-holy-word-extend")
            py.flags.afraid = 10;
        else if (name == "prayer-blind")
            py.flags.blind = 10;
        else if (name == "prayer-confused")
            py.flags.confused = 10;
        if (name == "prayer-no-light")
            driver.world.terrain(py.pos.y, py.pos.x, "dark_floor", 0);
        if (name == "prayer-cure-light-wounds")
            py.misc.current_hp = 10;
        else if (name == "prayer-cure-medium" || name == "prayer-cure-serious" || name == "prayer-cure-critical" || name == "prayer-heal" || name == "prayer-holy-word" ||
                 name == "prayer-holy-word-extend")
            py.misc.current_hp = 1;
        if (name == "prayer-holy-word-extend")
            py.flags.invulnerability = 4;
        int32_t initial_experience = py.misc.exp;
        if (name == "prayer-empty-pack") {
            preparePrayerAction(driver, 13, "p          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "But you are not carrying anything!"));
        } else if (name == "prayer-no-holy-book") {
            preparePrayerAction(driver, 13, "p          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You are not carrying any Holy Books!"));
        } else if (name == "prayer-non-priest") {
            preparePrayerAction(driver, 13, "p          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "Pray hard enough and your prayers may be answered."));
        } else if (name == "prayer-blind") {
            preparePrayerAction(driver, 13, "p          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You can't see to read your prayer!"));
        } else if (name == "prayer-no-light") {
            preparePrayerAction(driver, 13, "p          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You have no light to read by."));
        } else if (name == "prayer-confused") {
            preparePrayerAction(driver, 13, "p          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You are too confused."));
        } else if (name == "prayer-cancel-book") {
            preparePrayerAction(driver, 13, "p\033          ", DungeonStep::ActionCompleted);
            CHECK(game.player_free_turn);
        } else if (name == "prayer-no-prayers") {
            preparePrayerAction(driver, 13, "pa          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You don't know any prayers in that book."));
        } else if (name == "prayer-cancel-spell") {
            preparePrayerAction(driver, 13, "pa\033          ", DungeonStep::ActionCompleted);
            CHECK(game.player_free_turn);
        } else if (name == "prayer-cure-light-wounds") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.misc.current_hp > 10 && py.misc.current_hp <= py.misc.max_hp);
            CHECK(py.misc.current_mana == 8);
            CHECK((py.flags.spells_worked & (uint32_t) (1u << 1)) != 0u);
            CHECK(py.misc.exp > initial_experience);
        } else if (name == "prayer-remove-fear") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.flags.afraid <= 1 && py.misc.current_mana < 10);
        } else if (name == "prayer-bless") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.flags.blessed > 0 && py.misc.current_mana < 10);
        } else if (name == "prayer-resist-heat-cold") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.flags.heat_resistance > 0 && py.flags.cold_resistance > 0);
        } else if (name == "prayer-fatigue") {
            preparePrayerAction(driver, 13, "paay          ");
            CHECK(py.misc.current_mana == 0 && py.flags.paralysis > 0);
            CHECK(messageContains(driver, "You faint from fatigue!"));
        } else if (name == "prayer-concentration") {
            preparePrayerAction(driver, 1, "paay          ");
            CHECK(py.misc.current_mana == 0);
            CHECK((py.flags.spells_worked & (uint32_t) (1u << spell_choice)) == 0u);
            CHECK(messageContains(driver, "You lost your concentration!"));
        } else if (name == "prayer-detect-evil") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK((py.flags.spells_worked & (uint32_t) (1u << spell_choice)) != 0u);
        } else if (name == "prayer-call-light") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK((py.flags.spells_worked & (uint32_t) (1u << spell_choice)) != 0u);
        } else if (name == "prayer-find-traps" || name == "prayer-find-doors") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK((py.flags.spells_worked & (uint32_t) (1u << spell_choice)) != 0u);
        } else if (name == "prayer-chant") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.flags.blessed > 0);
        } else if (name == "prayer-slow-poison") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.flags.poisoned > 0 && py.flags.poisoned <= 5);
        } else if (name == "prayer-blind-creature") {
            preparePrayerAction(driver, 13, "paa6          ");
            CHECK((py.flags.spells_worked & (uint32_t) (1u << spell_choice)) != 0u);
        } else if (name == "prayer-blind-creature-cancel" || name == "prayer-orb-cancel") {
            preparePrayerAction(driver, 13, "paa\033          ", DungeonStep::ActionCompleted);
            CHECK(game.player_free_turn);
        } else if (name == "prayer-repeat") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.misc.exp == initial_experience);
        } else if (name == "prayer-portal") {
            Coord_t start = py.pos;
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.pos.y != start.y || py.pos.x != start.x);
        } else if (name == "prayer-cure-medium" || name == "prayer-cure-serious" || name == "prayer-cure-critical") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.misc.current_hp > 1 && py.misc.current_hp <= py.misc.max_hp);
        } else if (name == "prayer-sanctuary") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK((py.flags.spells_worked & (uint32_t) (1u << spell_choice)) != 0u);
        } else if (name == "prayer-create-food") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(dg.floor[py.pos.y][py.pos.x].treasure_id != 0);
        } else if (name == "prayer-create-food-occupied") {
            int mana = py.misc.current_mana;
            preparePrayerAction(driver, 13, "paa          ", DungeonStep::ActionCompleted);
            CHECK(game.player_free_turn && py.misc.current_mana == mana);
            CHECK(messageContains(driver, "There is already an object under you."));
        } else if (name == "prayer-remove-curse") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK((py.inventory[1].flags & config::treasure::flags::TR_CURSED) == 0u);
        } else if (name == "prayer-neutralize-poison") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.flags.poisoned == 1);
        } else if (name == "prayer-orb") {
            preparePrayerAction(driver, 13, "paa6          ");
            CHECK((py.flags.spells_worked & (uint32_t) (1u << spell_choice)) != 0u);
        } else if (name == "prayer-earthquake") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK((py.flags.spells_worked & (uint32_t) (1u << spell_choice)) != 0u);
        } else if (name == "prayer-turn-undead" || name == "prayer-dispel-undead" || name == "prayer-dispel-evil") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK((py.flags.spells_worked & (uint32_t) (1u << spell_choice)) != 0u);
        } else if (name == "prayer-prayer") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.flags.blessed > 0);
        } else if (name == "prayer-sense-invisible") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.flags.detect_invisible > 0);
        } else if (name == "prayer-protect-evil") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.flags.protect_evil > 0);
        } else if (name == "prayer-map-area") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK((py.flags.spells_worked & (uint32_t) (1u << spell_choice)) != 0u);
        } else if (name == "prayer-heal") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.misc.current_hp == py.misc.max_hp);
        } else if (name == "prayer-glyph") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(dg.floor[py.pos.y][py.pos.x].treasure_id != 0);
        } else if (name == "prayer-holy-word" || name == "prayer-holy-word-extend") {
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.misc.current_hp == py.misc.max_hp);
            CHECK(py.flags.afraid <= 1 && py.flags.poisoned <= 1);
            CHECK(py.flags.invulnerability == (name == "prayer-holy-word-extend" ? 4 : 3));
        }
        checkGameInvariants();
    } else if (name.rfind("scroll-", 0) == 0) {
        driver.world.option("random_monsters", 0);
        bool has_scroll = name != "scroll-empty-pack" && name != "scroll-no-scroll";
        bool unknown_scroll = name == "scroll-no-effect-identification";
        int scroll_item_id = name == "scroll-detection"                                                             ? 194
                             : name == "scroll-teleport"                                                            ? 186
                             : name == "scroll-teleport-level"                                                      ? 187
                             : name == "scroll-teleport-level-floor"                                                ? 187
                             : name == "scroll-sleep-monster"                                                       ? 190
                             : name == "scroll-trap-detection"                                                      ? 194
                             : name == "scroll-door-detection"                                                      ? 197
                             : name == "scroll-mass-genocide"                                                       ? 200
                             : name == "scroll-detect-invisible"                                                    ? 201
                             : name == "scroll-aggravate"                                                           ? 202
                             : name == "scroll-trap-creation"                                                       ? 203
                             : name == "scroll-door-creation"                                                       ? 205
                             : name == "scroll-destroy-adjacent"                                                    ? 204
                             : name == "scroll-recharge"                                                            ? 206
                             : name == "scroll-no-equipment-advanced"                                               ? 213
                             : name == "scroll-enchant-failures-advanced"                                           ? 213
                             : name == "scroll-identification-reward"                                               ? 185
                             : name == "scroll-genocide"                                                            ? 207
                             : name == "scroll-darkness"                                                            ? 208
                             : name == "scroll-protection"                                                          ? 209
                             : name == "scroll-create-food"                                                         ? 210
                             : name == "scroll-dispel-undead"                                                       ? 211
                             : name == "scroll-summon-monster"                                                      ? 184
                             : name == "scroll-summon-undead"                                                       ? 216
                             : name == "scroll-blessing"                                                            ? 217
                             : name == "scroll-holy-chant"                                                          ? 218
                             : name == "scroll-holy-prayer"                                                         ? 219
                             : name == "scroll-destruction"                                                         ? 221
                             : name == "scroll-enchant-weapon" || name == "scroll-enchant-weapon-composite-bow" || name == "scroll-enchant-weapon-composite-out-of-range" ? 212
                             : name == "scroll-enchant-weapon-bow"                                                  ? 174
                             : name == "scroll-enchant-weapon-hit" || name == "scroll-enchant-weapon-out-of-range-hit" ? 173
                             : name == "scroll-enchant-weapon-damage" || name == "scroll-enchant-weapon-out-of-range-damage" ? 174
                             : name == "scroll-enchant-armor-ac"                                                    ? 175
                             : name == "scroll-enchant-armor" || name.rfind("scroll-enchant-armor-cursed-", 0) == 0 ? 214
                             : name.rfind("scroll-curse-armor", 0) == 0                                             ? 215
                             : name == "scroll-identify" || name == "scroll-identify-scroll" || name == "scroll-identify-cancel" || name == "scroll-identify-index-correction" ? 176
                             : name == "scroll-remove-curse"                                                        ? 180
                             : name == "scroll-confuse-monster" || name == "scroll-confuse-monster-existing"        ? 188
                             : name == "scroll-word-recall" || name == "scroll-word-recall-pending"                ? 220
                             : name == "scroll-curse-weapon"                                                        ? 213
                             : unknown_scroll                                                                       ? 201
                                                                                                                    : 185;
        int scroll_target_id = 0;
        if (name == "scroll-no-scroll")
            driver.world.inventory("dagger", 1);
        else if (name == "scroll-recharge") {
            driver.world.inventory("item:206", 1);
            driver.world.inventory("item:269", 1);
        } else if (name == "scroll-identification-reward")
            driver.world.inventory("item:" + std::to_string(scroll_item_id), 1, 0);
        else if (name == "scroll-identify") {
            driver.world.inventory("item:225", 1, 0);
            driver.world.inventory("item:" + std::to_string(scroll_item_id), 1);
        } else if (name == "scroll-identify-scroll") {
            driver.world.inventory("item:" + std::to_string(scroll_item_id), 1, 0);
            driver.world.inventory("item:" + std::to_string(scroll_item_id), 1, 1);
        } else if (name == "scroll-identify-index-correction") {
            driver.world.inventory("item:176", 1, 1);
            driver.world.inventory("item:185", 1, 1);
        } else if (has_scroll)
            driver.world.inventory("item:" + std::to_string(scroll_item_id), 1, unknown_scroll ? 0 : 1);

        if (name == "scroll-no-light")
            driver.world.terrain(start.y, start.x, "dark_floor", 0);
        else
            driver.world.terrain(start.y, start.x, "floor", 1);
        if (name == "scroll-phase-door" || name == "scroll-composite") {
            for (int y = 3; y <= 15; ++y)
                for (int x = 13; x <= 30; ++x)
                    driver.world.terrain(y, x, "floor", 1);
        }
        if (name == "scroll-teleport" || name == "scroll-sleep-monster" || name == "scroll-summon-monster" || name == "scroll-summon-undead") {
            for (int y = 3; y <= 15; ++y)
                for (int x = 13; x <= 30; ++x)
                    driver.world.terrain(y, x, "floor", 1);
        }
        if (name == "scroll-teleport-level")
            dg.current_level = 10;
        else if (name == "scroll-teleport-level-floor")
            dg.current_level = 1;
        if (name == "scroll-sleep-monster")
            scroll_target_id = addCombatant(driver, "kobold", 20000, 0);
        if (name == "scroll-detect-invisible")
            scroll_target_id = addCombatant(driver, "ghost", 20000, 0);
        if (name == "scroll-mass-genocide" || name == "scroll-aggravate")
            scroll_target_id = addCombatant(driver, "kobold", 20000, 0);
        if (name == "scroll-genocide")
            scroll_target_id = addCombatant(driver, "kobold", 20000, 0);
        if (name == "scroll-dispel-undead")
            scroll_target_id = addCombatant(driver, "skeleton_kobold", 20000, 0);
        if (name == "scroll-recharge") {
            py.inventory[1].misc_use = 0;
            py.inventory[1].depth_first_found = 0;
        }
        if (name == "scroll-teleport-level" || name == "scroll-summon-undead")
            dg.current_level = 30;
        if (name == "scroll-trap-detection")
            driver.world.object("item:379", start.y, start.x + 1, 1);
        if (name == "scroll-destroy-adjacent")
            driver.world.object("item:379", start.y, start.x + 1, 1);
        if (name == "scroll-door-detection")
            driver.world.object("item:369", start.y, start.x + 1, 1);
        if (name == "scroll-darkness") {
            for (int y = start.y - 1; y <= start.y + 1; ++y)
                for (int x = start.x - 1; x <= start.x + 1; ++x)
                    if (y != start.y || x != start.x)
                        driver.world.terrain(y, x, "corridor", 1);
        }
        if (name == "scroll-blind")
            py.flags.blind = 10;
        else if (name == "scroll-confused")
            py.flags.confused = 10;
        if (name == "scroll-confuse-monster-existing")
            py.flags.confuse_monster = true;

        if (has_scroll && name != "scroll-identify") {
            if (name == "scroll-detection")
                py.inventory[0].flags = (1u << 14) | (1u << 15) | (1u << 16) | (1u << 17);
            else if (name == "scroll-composite")
                py.inventory[0].flags = (1u << 5) | (1u << 7) | (1u << 8) | (1u << 10) | (1u << 11) | (1u << 13) | (1u << 27) | (1u << 28);
            else if (unknown_scroll)
                py.inventory[0].flags = 1u << 19;
        }
        if (name == "scroll-no-equipment-basic")
            py.inventory[0].flags = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 4);
        else if (name == "scroll-no-equipment-advanced")
            py.inventory[0].flags = 0x0Fu;
        else if (name == "scroll-enchant-failures-basic")
            py.inventory[0].flags = 0x07u;
        else if (name == "scroll-enchant-failures-advanced")
            py.inventory[0].flags = 0x05u;
        else if (name == "scroll-invalid-effect-flag")
            py.inventory[0].flags = 1u << 31;
        if (name == "scroll-word-recall-pending")
            py.flags.word_of_recall = 10;

        int identification_index = -1;
        if (unknown_scroll) {
            Inventory_t &scroll = py.inventory[0];
            identification_index = (objectPositionOffset(scroll.category_id, scroll.sub_category_id) << 6) + (scroll.sub_category_id & (ITEM_SINGLE_STACK_MIN - 1));
        } else if (name == "scroll-identify" || name == "scroll-identify-scroll" || name == "scroll-identify-cancel") {
            Inventory_t &target = py.inventory[0];
            identification_index = (objectPositionOffset(target.category_id, target.sub_category_id) << 6) + (target.sub_category_id & (ITEM_SINGLE_STACK_MIN - 1));
        }
        int initial_weight = py.pack.weight;
        if (name == "scroll-empty-pack") {
            prepareScrollAction(driver, 13, "r          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You are not carrying anything!"));
        } else if (name == "scroll-no-light") {
            prepareScrollAction(driver, 13, "ra          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You have no light to read by."));
        } else if (name == "scroll-blind") {
            prepareScrollAction(driver, 13, "ra          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You can't see to read the scroll."));
        } else if (name == "scroll-confused") {
            prepareScrollAction(driver, 13, "ra          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You are too confused to read a scroll."));
        } else if (name == "scroll-no-scroll") {
            prepareScrollAction(driver, 13, "r          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You are not carrying any scrolls!"));
        } else if (name == "scroll-cancel") {
            prepareScrollAction(driver, 13, "r\033          ", DungeonStep::ActionCompleted);
            CHECK(game.player_free_turn && py.pack.weight == initial_weight);
        } else if (name == "scroll-phase-door") {
            prepareScrollAction(driver, 13);
            CHECK(py.pos.y != start.y || py.pos.x != start.x);
            CHECK(py.pack.unique_items == 0 && py.pack.weight < initial_weight);
        } else if (name == "scroll-detection") {
            prepareScrollAction(driver, 13, "ra                                                  ");
            CHECK(py.pack.unique_items == 0);
        } else if (name == "scroll-composite") {
            prepareScrollAction(driver, 13, "ra                                                  ", DungeonStep::ActionCompleted);
            CHECK(py.pack.unique_items == 0 && dg.floor[py.pos.y][py.pos.x].treasure_id != 0 && py.flags.protect_evil > 0 && py.flags.confuse_monster);
        } else if (name == "scroll-confuse-monster") {
            prepareScrollAction(driver, 13);
            CHECK(py.flags.confuse_monster && py.pack.unique_items == 0);
        } else if (name == "scroll-word-recall" || name == "scroll-word-recall-pending") {
            prepareScrollAction(driver, 13);
            CHECK(py.flags.word_of_recall > 0 && py.pack.unique_items == 0);
        } else if (name == "scroll-teleport") {
            prepareScrollAction(driver, 13);
            CHECK(py.pos.y != start.y || py.pos.x != start.x);
        } else if (name == "scroll-teleport-level") {
            prepareScrollAction(driver, 13, "ra          ", DungeonStep::LevelChanged);
            CHECK(dg.current_level != 10 && dg.current_level >= 1);
        } else if (name == "scroll-teleport-level-floor") {
            prepareScrollAction(driver, 13, "ra          ", DungeonStep::LevelChanged);
            CHECK(dg.current_level == 1);
        } else if (name == "scroll-sleep-monster") {
            prepareScrollAction(driver, 13);
            CHECK(monsters[scroll_target_id].sleep_count > 0);
        } else if (name == "scroll-mass-genocide") {
            Coord_t target{start.y, start.x + 1};
            prepareScrollAction(driver, 13);
            CHECK(dg.floor[target.y][target.x].creature_id == 0);
        } else if (name == "scroll-detect-invisible") {
            prepareScrollAction(driver, 13);
            CHECK(messageContains(driver, "You sense the presence of invisible creatures!"));
        } else if (name == "scroll-aggravate") {
            prepareScrollAction(driver, 13);
            CHECK(monsters[scroll_target_id].sleep_count == 0);
        } else if (name == "scroll-summon-monster" || name == "scroll-summon-undead") {
            int initial_monster_id = next_free_monster_id;
            prepareScrollAction(driver, 13);
            CHECK(next_free_monster_id > initial_monster_id);
        } else if (name == "scroll-dispel-undead") {
            int initial_hp = monsters[scroll_target_id].hp;
            prepareScrollAction(driver, 13);
            CHECK(monsters[scroll_target_id].hp < initial_hp);
        } else if (name == "scroll-trap-detection") {
            Coord_t target{start.y, start.x + 1};
            prepareScrollAction(driver, 13);
            CHECK(dg.floor[target.y][target.x].field_mark);
        } else if (name == "scroll-door-detection") {
            Coord_t target{start.y, start.x + 1};
            prepareScrollAction(driver, 13);
            CHECK(dg.floor[target.y][target.x].field_mark);
        } else if (name == "scroll-trap-creation" || name == "scroll-door-creation") {
            prepareScrollAction(driver, 13);
            bool created_object = false;
            for (int y = start.y - 1; y <= start.y + 1; ++y)
                for (int x = start.x - 1; x <= start.x + 1; ++x)
                    if (y != start.y || x != start.x)
                        created_object |= dg.floor[y][x].treasure_id != 0;
            CHECK(created_object);
        } else if (name == "scroll-darkness") {
            prepareScrollAction(driver, 13);
            bool darkened_neighbor = false;
            for (int y = start.y - 1; y <= start.y + 1; ++y)
                for (int x = start.x - 1; x <= start.x + 1; ++x)
                    if (y != start.y || x != start.x)
                        darkened_neighbor |= !dg.floor[y][x].permanent_light;
            CHECK(darkened_neighbor);
        } else if (name == "scroll-protection") {
            prepareScrollAction(driver, 13);
            CHECK(py.flags.protect_evil > 0);
        } else if (name == "scroll-destroy-adjacent") {
            Coord_t target{start.y, start.x + 1};
            prepareScrollAction(driver, 13);
            CHECK(dg.floor[target.y][target.x].treasure_id == 0);
        } else if (name == "scroll-create-food") {
            prepareScrollAction(driver, 13);
            CHECK(dg.floor[py.pos.y][py.pos.x].treasure_id != 0);
        } else if (name == "scroll-blessing") {
            prepareScrollAction(driver, 13);
            CHECK(py.flags.blessed > 0);
        } else if (name == "scroll-holy-chant") {
            prepareScrollAction(driver, 13);
            CHECK(py.flags.blessed > 0);
        } else if (name == "scroll-holy-prayer") {
            prepareScrollAction(driver, 13);
            CHECK(py.flags.blessed > 0);
        } else if (name == "scroll-destruction") {
            prepareScrollAction(driver, 13);
            CHECK(py.flags.blind > 0 && py.pack.unique_items == 0);
        } else if (name == "scroll-recharge") {
            prepareScrollAction(driver, 13, "ra b          ");
            CHECK(py.pack.unique_items == 1 && py.inventory[0].category_id == TV_WAND && py.inventory[0].misc_use > 0);
        } else if (name == "scroll-confuse-monster-existing") {
            prepareScrollAction(driver, 13);
            CHECK(py.flags.confuse_monster && py.pack.unique_items == 0);
        } else if (name == "scroll-no-equipment-basic" || name == "scroll-no-equipment-advanced") {
            prepareScrollAction(driver, 13);
            CHECK(py.pack.unique_items == 0);
        } else if (name == "scroll-identify-cancel") {
            prepareScrollAction(driver, 13, "ra\033\033          ", DungeonStep::ActionCompleted);
            CHECK(py.pack.unique_items == 1);
        } else if (name == "scroll-identify" || name == "scroll-identify-scroll") {
            driver.enableInvariantChecks();
            CHECK(driver.step() == DungeonStep::NeedsInput);
            objects_identified[identification_index] &= (uint8_t) ~config::identification::OD_KNOWN1;
            CHECK(!itemSetColorlessAsIdentified(py.inventory[0].category_id, py.inventory[0].sub_category_id, py.inventory[0].identification));
            setRandomSeed(13);
            driver.keys("rb a                         ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            CHECK((objects_identified[identification_index] & config::identification::OD_KNOWN1) != 0u && py.pack.unique_items == 1);
            if (name == "scroll-identify-scroll")
                CHECK(py.inventory[0].category_id == TV_SCROLL1 && py.inventory[0].items_count == 1);
        } else if (unknown_scroll) {
            driver.enableInvariantChecks();
            CHECK(driver.step() == DungeonStep::NeedsInput);
            objects_identified[identification_index] &= (uint8_t) ~config::identification::OD_KNOWN1;
            CHECK(!itemSetColorlessAsIdentified(py.inventory[0].category_id, py.inventory[0].sub_category_id, py.inventory[0].identification));
            setRandomSeed(13);
            driver.keys("ra          ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            CHECK((objects_identified[identification_index] & config::identification::OD_TRIED) != 0u && py.pack.unique_items == 0);
        } else if (name == "scroll-enchant-weapon" || name == "scroll-enchant-weapon-hit" || name == "scroll-enchant-weapon-damage" || name == "scroll-enchant-weapon-bow" ||
                   name == "scroll-enchant-weapon-composite-bow" || name == "scroll-enchant-weapon-composite-out-of-range" ||
                   name == "scroll-enchant-weapon-out-of-range-hit" ||
                   name == "scroll-enchant-weapon-out-of-range-damage" || name == "scroll-remove-curse" || name == "scroll-curse-weapon") {
            driver.enableInvariantChecks();
            CHECK(driver.step() == DungeonStep::NeedsInput);
            equipDiggingTool(name == "scroll-enchant-weapon-bow" || name == "scroll-enchant-weapon-composite-bow" ? 74 : WorldBuilder::itemId("dagger"), 0);
            if (name == "scroll-enchant-weapon-out-of-range-hit" || name == "scroll-enchant-weapon-out-of-range-damage" ||
                name == "scroll-enchant-weapon-composite-out-of-range")
                py.inventory[PlayerEquipment::Wield].category_id = TV_BOOTS;
            if (name == "scroll-remove-curse")
                py.inventory[PlayerEquipment::Wield].flags |= config::treasure::flags::TR_CURSED;
            setRandomSeed(13);
            driver.keys("ra          ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            if (name == "scroll-enchant-weapon" || name == "scroll-enchant-weapon-hit" || name == "scroll-enchant-weapon-out-of-range-hit" ||
                name == "scroll-enchant-weapon-composite-out-of-range")
                CHECK(py.inventory[PlayerEquipment::Wield].to_hit > 0 && py.pack.unique_items == 0);
            else if (name == "scroll-enchant-weapon-damage" || name == "scroll-enchant-weapon-bow" || name == "scroll-enchant-weapon-composite-bow" ||
                     name == "scroll-enchant-weapon-out-of-range-damage")
                CHECK(py.inventory[PlayerEquipment::Wield].to_damage > 0 && py.pack.unique_items == 0);
            else if (name == "scroll-remove-curse")
                CHECK((py.inventory[PlayerEquipment::Wield].flags & config::treasure::flags::TR_CURSED) == 0u && py.pack.unique_items == 0);
            else
                CHECK((py.inventory[PlayerEquipment::Wield].flags & config::treasure::flags::TR_CURSED) != 0u && py.pack.unique_items == 0);
        } else if (name == "scroll-enchant-armor" || name == "scroll-enchant-armor-ac" || name.rfind("scroll-enchant-armor-cursed-", 0) == 0 ||
                   name.rfind("scroll-curse-armor", 0) == 0) {
            driver.enableInvariantChecks();
            CHECK(driver.step() == DungeonStep::NeedsInput);
            bool curse_armor = name.rfind("scroll-curse-armor", 0) == 0;
            bool cursed_enchant = name.rfind("scroll-enchant-armor-cursed-", 0) == 0;
            PlayerEquipment armor_slot = (curse_armor || cursed_enchant) ? scrollArmorSlot(name) : PlayerEquipment::Body;
            equipWornItem(armor_slot, scrollArmorItem(armor_slot));
            if (cursed_enchant)
                py.inventory[armor_slot].flags |= config::treasure::flags::TR_CURSED;
            if (name == "scroll-enchant-armor") {
                equipWornItem(PlayerEquipment::Arm, 126);
                equipWornItem(PlayerEquipment::Outer, 123);
                equipWornItem(PlayerEquipment::Hands, 124);
                equipWornItem(PlayerEquipment::Head, 94);
                equipWornItem(PlayerEquipment::Feet, 91);
                py.inventory[PlayerEquipment::Body].flags |= config::treasure::flags::TR_CURSED;
            }
            int initial_ac = py.inventory[armor_slot].to_ac;
            if (curse_armor && name != "scroll-curse-armor") {
                bool fallback = name.find("-fallback-") != std::string::npos;
                setRandomSeed(seedForRandomOne(armor_slot == PlayerEquipment::Body ? 4 : 3, !fallback));
            } else {
                setRandomSeed(name == "scroll-curse-armor" ? 3 : 13);
            }
            driver.keys("ra          ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            if (curse_armor)
                CHECK((py.inventory[armor_slot].flags & config::treasure::flags::TR_CURSED) != 0u);
            else if (cursed_enchant)
                CHECK(py.inventory[armor_slot].to_ac > initial_ac && (py.inventory[armor_slot].flags & config::treasure::flags::TR_CURSED) == 0u);
            else if (name == "scroll-enchant-armor")
                CHECK(py.inventory[PlayerEquipment::Body].to_ac > initial_ac && (py.inventory[PlayerEquipment::Body].flags & config::treasure::flags::TR_CURSED) == 0u);
            else
                CHECK(py.inventory[PlayerEquipment::Body].to_ac > initial_ac);
            CHECK(py.pack.unique_items == 0);
        } else if (name == "scroll-enchant-failures-basic" || name == "scroll-enchant-failures-advanced") {
            driver.enableInvariantChecks();
            CHECK(driver.step() == DungeonStep::NeedsInput);
            equipDiggingTool(WorldBuilder::itemId("dagger"), 0);
            equipWornItem(PlayerEquipment::Body, 112);
            py.inventory[PlayerEquipment::Wield].to_hit = 10;
            py.inventory[PlayerEquipment::Wield].to_damage = 10;
            py.inventory[PlayerEquipment::Body].to_ac = 10;
            setRandomSeed(13);
            driver.keys("ra          ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            CHECK(py.inventory[PlayerEquipment::Wield].to_hit == 10 && py.inventory[PlayerEquipment::Wield].to_damage == 10);
            CHECK(py.inventory[PlayerEquipment::Body].to_ac == 10 && py.pack.unique_items == 0);
            CHECK(messageContains(driver, "The enchantment fails."));
        } else if (name == "scroll-genocide") {
            prepareScrollAction(driver, 13, "ra k          ");
            CHECK(dg.floor[start.y][start.x + 1].creature_id == 0);
        } else if (name == "scroll-invalid-effect-flag") {
            prepareScrollAction(driver, 13);
            CHECK(py.pack.unique_items == 0 && messageContains(driver, "Internal error in scroll()"));
        } else if (name == "scroll-identification-reward") {
            int32_t initial_experience = py.misc.exp;
            prepareScrollAction(driver, 13);
            CHECK(py.pack.unique_items == 0 && py.misc.exp > initial_experience);
        }
        checkGameInvariants();
    } else if (name == "trap-disarm" || name == "trap-disarm-fail" || name == "trap-disarm-status-penalties" || name == "trap-disarm-trigger") {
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
    } else if (name == "trap-disarm-cancel") {
        driver.world.option("random_monsters", 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string("D") + ESCAPE);
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        checkGameInvariants();
    } else if (name == "trap-disarm-empty" || name == "trap-disarm-object" || name == "trap-disarm-blocked") {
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
    } else if (name.rfind("chest-", 0) == 0) {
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
    } else if (name.rfind("staff-", 0) == 0 || name.rfind("wand-", 0) == 0) {
        driver.world.option("random_monsters", 0);
        bool is_staff = name.rfind("staff-", 0) == 0;
        bool has_device = name != "staff-empty-pack" && name != "wand-empty-pack" && name != "staff-no-staves" && name != "wand-no-wands";
        bool unidentified_device = name.find("unknown") != std::string::npos;
        int device_item_id = is_staff ? 293 : 269;
        if (name == "wand-lightning-hit" || name == "wand-monster-effects" || name == "wand-all-effects")
            device_item_id = 270;
        else if (name == "wand-stone-no-effect")
            device_item_id = 273;
        if (name == "staff-no-staves" || name == "wand-no-wands")
            driver.world.inventory("dagger", 1);
        else if (has_device)
            driver.world.inventory("item:" + std::to_string(device_item_id), 1, unidentified_device ? 0 : 1);

        if (has_device) {
            Inventory_t &device = py.inventory[0];
            device.misc_use = name == "staff-no-charges" || name == "wand-no-charges" || name == "staff-no-charges-unknown" || name == "wand-no-charges-unknown" ? 0 : 3;
            device.flags = is_staff ? 1u << 16 : 1u;
            if (name == "staff-no-effect" || name == "staff-no-effect-unknown")
                device.flags = 1u << 21;
            else if (name == "staff-cure-poison" || name == "staff-cure-confusion")
                device.flags = 1u << 21;
            else if (name == "wand-lightning-hit")
                device.flags = 1u << 1;
            else if (name == "wand-monster-effects")
                device.flags = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 6) | (1u << 7) | (1u << 8) | (1u << 9) | (1u << 10) | (1u << 11) | (1u << 13) | (1u << 16);
            else if (name == "wand-all-effects")
                device.flags = 0x00FFFFFFu;
            else if (name == "wand-stone-no-effect")
                device.flags = 1u << 4;
            else if (name == "staff-invalid-effect")
                device.flags = 1u << 8;
            else if (name == "staff-slow-already")
                device.flags = 1u << 17;
            else if (name == "staff-identify-unknown")
                device.flags = 1u;
            else if (name == "staff-remove-curse")
                device.flags = 1u << 19;
            else if (name == "wand-invalid-effect")
                device.flags = 1u << 24;
            else if (name == "wand-identify-unknown")
                device.flags = 1u;
            else if (name == "wand-wonder")
                device.flags = 1u << 23;
            else if (name == "wand-no-effect-unknown")
                device.flags = 1u << 4;

            if (name == "staff-failed-use" || name == "wand-failed-use") {
                py.misc.saving_throw = 0;
                device.depth_first_found = 50;
            } else if (name == "staff-chance-recovery") {
                py.misc.saving_throw = 0;
                device.depth_first_found = 10;
            } else if (name == "wand-chance-recovery") {
                py.misc.saving_throw = 0;
                device.depth_first_found = 15;
            } else {
                py.misc.saving_throw = 1000;
            }
            if (name == "wand-lightning-hit" || name == "wand-monster-effects" || name == "wand-all-effects")
                addCombatant(driver, "kobold", 20000, 1000);
            if (name == "wand-confused")
                py.flags.confused = 20;
            if (name == "staff-composite" || name == "staff-effects" || name == "staff-cure-poison" || name == "staff-cure-confusion") {
                py.misc.max_hp = 100;
                py.misc.current_hp = 5;
                py.flags.blind = py.flags.confused = py.flags.poisoned = 20;
                if (name == "staff-cure-poison")
                    py.flags.blind = py.flags.confused = 0;
                else if (name == "staff-cure-confusion")
                    py.flags.blind = py.flags.poisoned = 0;
            }
        }

        int initial_charges = has_device ? py.inventory[0].misc_use : 0;
        if (name == "staff-empty-pack") {
            prepareStaffAction(driver, 1, "u          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "But you are not carrying anything."));
        } else if (name == "staff-no-staves") {
            prepareStaffAction(driver, 1, "u          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You are not carrying any staffs."));
        } else if (name == "staff-cancel") {
            prepareStaffAction(driver, 1, "u\033          ", DungeonStep::ActionCompleted);
            CHECK(game.player_free_turn && py.inventory[0].misc_use == initial_charges);
        } else if (name == "staff-no-charges" || name == "staff-no-charges-unknown") {
            prepareStaffAction(driver, 42);
            CHECK(messageContains(driver, "The staff has no charges left.") && py.inventory[0].misc_use == 0);
        } else if (name == "staff-failed-use") {
            prepareStaffAction(driver, 1);
            CHECK(messageContains(driver, "You failed to use the staff properly.") && py.inventory[0].misc_use == initial_charges);
        } else if (name == "staff-chance-recovery") {
            driver.enableInvariantChecks();
            CHECK(driver.step() == DungeonStep::NeedsInput);
            py.misc.saving_throw = 0;
            py.inventory[0].depth_first_found = 5;
            setRandomSeed(11);
            driver.keys("ua          ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            CHECK(!messageContains(driver, "You failed to use the staff properly.") && py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "staff-invalid-effect") {
            prepareStaffAction(driver, 42);
            CHECK(messageContains(driver, "Internal error in staffs()"));
        } else if (name == "staff-identify-unknown") {
            prepareStaffAction(driver, 42);
            CHECK(py.inventory[0].misc_use == initial_charges - 1 &&
                  itemSetColorlessAsIdentified(py.inventory[0].category_id, py.inventory[0].sub_category_id, py.inventory[0].identification));
        } else if (name == "staff-no-effect-unknown") {
            prepareStaffAction(driver, 42);
            CHECK(py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "staff-remove-curse") {
            driver.enableInvariantChecks();
            CHECK(driver.step() == DungeonStep::NeedsInput);
            equipDiggingTool(WorldBuilder::itemId("dagger"), 0);
            py.inventory[PlayerEquipment::Wield].flags |= config::treasure::flags::TR_CURSED;
            driver.keys("ua          ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            CHECK(messageContains(driver, "The staff glows blue for a moment") && (py.inventory[PlayerEquipment::Wield].flags & config::treasure::flags::TR_CURSED) == 0u);
        } else if (name == "staff-speed") {
            prepareStaffAction(driver, 42);
            CHECK(py.flags.fast > 0 && py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "staff-speed-already") {
            py.flags.fast = 10;
            prepareStaffAction(driver, 42);
            CHECK(py.flags.fast > 10 && py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "staff-slow-already") {
            py.flags.slow = 10;
            prepareStaffAction(driver, 42);
            CHECK(py.flags.slow > 10 && py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "staff-no-effect") {
            prepareStaffAction(driver, 42);
            CHECK(py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "staff-composite") {
            py.inventory[0].flags =
                (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4) | (1u << 14) | (1u << 15) | (1u << 16) | (1u << 17) | (1u << 19) | (1u << 20) | (1u << 21);
            prepareStaffAction(driver, 42, "ua                                                  ");
            CHECK(py.flags.fast > 0);
            CHECK(py.flags.slow > 0);
            CHECK(py.flags.blind <= 1 && py.flags.confused > 1 && py.flags.poisoned > 1 && py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "staff-effects") {
            CHECK(driver.step() == DungeonStep::NeedsInput);
            equipDiggingTool(WorldBuilder::itemId("dagger"), 0);
            py.inventory[PlayerEquipment::Wield].flags |= config::treasure::flags::TR_CURSED;
            py.inventory[0].flags = 0x817FFEFFu;
            py.flags.blind = py.flags.poisoned = 0;
            py.misc.current_hp = 1;
            setRandomSeed(13);
            driver.keys("ua                                                  ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            CHECK(py.flags.fast > 0 && py.flags.slow > 0);
            CHECK(py.flags.poisoned == 0);
            CHECK(py.misc.current_hp > 1);
            CHECK((py.inventory[PlayerEquipment::Wield].flags & config::treasure::flags::TR_CURSED) == 0u);
            CHECK(py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "staff-cure-poison") {
            prepareStaffAction(driver, 42);
            CHECK(py.flags.poisoned <= 1 && py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "staff-cure-confusion") {
            prepareStaffAction(driver, 42);
            CHECK(py.flags.confused <= 1 && py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "wand-empty-pack") {
            prepareWandAction(driver, 1, "a          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "But you are not carrying anything."));
        } else if (name == "wand-no-wands") {
            prepareWandAction(driver, 1, "a          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You are not carrying any wands."));
        } else if (name == "wand-cancel-item") {
            prepareWandAction(driver, 1, "a\033          ", DungeonStep::ActionCompleted);
            CHECK(game.player_free_turn && py.inventory[0].misc_use == initial_charges);
        } else if (name == "wand-cancel-direction") {
            prepareWandAction(driver, 1, "aa\033          ", DungeonStep::ActionCompleted);
            CHECK(py.inventory[0].misc_use == initial_charges);
        } else if (name == "wand-no-charges" || name == "wand-no-charges-unknown") {
            prepareWandAction(driver, 42, "aa6          ");
            CHECK(messageContains(driver, "The wand has no charges left.") && py.inventory[0].misc_use == 0);
        } else if (name == "wand-failed-use") {
            prepareWandAction(driver, 1);
            CHECK(messageContains(driver, "You failed to use the wand properly.") && py.inventory[0].misc_use == initial_charges);
        } else if (name == "wand-chance-recovery") {
            driver.enableInvariantChecks();
            CHECK(driver.step() == DungeonStep::NeedsInput);
            py.misc.saving_throw = 0;
            py.inventory[0].depth_first_found = 0;
            setRandomSeed(11);
            driver.keys("aa6          ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
            CHECK(!messageContains(driver, "You failed to use the wand properly.") && py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "wand-invalid-effect") {
            prepareWandAction(driver, 42);
            CHECK(messageContains(driver, "Internal error in wands()"));
        } else if (name == "wand-identify-unknown") {
            prepareWandAction(driver, 42);
            CHECK(py.inventory[0].misc_use == initial_charges - 1 &&
                  itemSetColorlessAsIdentified(py.inventory[0].category_id, py.inventory[0].sub_category_id, py.inventory[0].identification));
        } else if (name == "wand-wonder") {
            prepareWandAction(driver, 42);
            CHECK(py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "wand-no-effect-unknown") {
            prepareWandAction(driver, 42);
            CHECK(py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "wand-light") {
            prepareWandAction(driver, 42);
            CHECK(messageContains(driver, "A line of blue shimmering light appears.") && py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "wand-lightning-hit") {
            int monster_id = dg.floor[start.y][start.x + 1].creature_id;
            int initial_monster_hp = monsters[monster_id].hp;
            prepareWandAction(driver, 42);
            CHECK(monsters[monster_id].hp < initial_monster_hp && py.misc.current_hp > 0 && py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "wand-monster-effects") {
            prepareWandAction(driver, 42, "aa6                                                  ");
            CHECK(py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "wand-all-effects") {
            prepareWandAction(driver, 42, "aa6                                                  ");
            CHECK(py.inventory[0].misc_use == initial_charges - 1);
            CHECK(!messageContains(driver, "Internal error in wands()"));
        } else if (name == "wand-confused") {
            prepareWandAction(driver, 42, "aa6                                                  ");
            CHECK(messageContains(driver, "You are confused.") && py.inventory[0].misc_use == initial_charges - 1);
        } else if (name == "wand-stone-no-effect") {
            prepareWandAction(driver, 42);
            CHECK(py.inventory[0].misc_use == initial_charges - 1);
        }
        checkGameInvariants();
    } else if (name.rfind("quaff-", 0) == 0) {
        driver.world.option("random_monsters", 0);
        int potion_item_id = 225;
        if (name == "quaff-no-potions") {
            driver.world.inventory("dagger", 1);
        } else if (name != "quaff-empty-pack") {
            if (name == "quaff-water")
                potion_item_id = 224;
            else if (name == "quaff-experience-loss" || name == "quaff-experience-loss-empty" || name == "quaff-experience-loss-large")
                potion_item_id = 254;
            else if (name == "quaff-salt-water" || name == "quaff-salt-water-low")
                potion_item_id = 255;
            else if (name == "quaff-potion2-effects" || name == "quaff-potion2-no-effect")
                potion_item_id = 256;
            driver.world.inventory("item:" + std::to_string(potion_item_id), 1, name == "quaff-identification" || name == "quaff-no-effect-identification" ? 0 : 1);
        }

        int potion_identification_index = -1;
        if (name == "quaff-identification" || name == "quaff-no-effect-identification") {
            Inventory_t &potion = py.inventory[0];
            potion_identification_index = (objectPositionOffset(potion.category_id, potion.sub_category_id) << 6) + (potion.sub_category_id & (ITEM_SINGLE_STACK_MIN - 1));
            objects_identified[potion_identification_index] &= (uint8_t) ~config::identification::OD_KNOWN1;
            py.inventory[0].depth_first_found = 5;
        }

        if (name == "quaff-water")
            py.inventory[0].flags = 0;
        else if (name == "quaff-stat-gains")
            py.inventory[0].flags = (1u << 0) | (1u << 3) | (1u << 6) | (1u << 9) | (1u << 16) | (1u << 25);
        else if (name == "quaff-stat-losses")
            py.inventory[0].flags = (1u << 1) | (1u << 4) | (1u << 7) | (1u << 10);
        else if (name == "quaff-stat-restores")
            py.inventory[0].flags = (1u << 2) | (1u << 5) | (1u << 8) | (1u << 11) | (1u << 26) | (1u << 27);
        else if (name == "quaff-stat-no-effect")
            py.inventory[0].flags =
                (1u << 0) | (1u << 2) | (1u << 3) | (1u << 5) | (1u << 6) | (1u << 8) | (1u << 9) | (1u << 11) | (1u << 16) | (1u << 25) | (1u << 26) | (1u << 27);
        else if (name == "quaff-healing" || name == "quaff-healing-no-effect")
            py.inventory[0].flags = (1u << 12) | (1u << 13) | (1u << 14) | (1u << 15);
        else if (name == "quaff-bad-status" || name == "quaff-existing-bad-status")
            py.inventory[0].flags = (1u << 18) | (1u << 19) | (1u << 20) | (1u << 21) | (1u << 22) | (1u << 23);
        else if (name == "quaff-cures" || name == "quaff-cures-no-effect")
            py.inventory[0].flags = (1u << 28) | (1u << 29) | (1u << 30);
        else if (name == "quaff-experience" || name == "quaff-experience-clamped")
            py.inventory[0].flags = 1u << 17;
        else if (name == "quaff-experience-at-cap")
            py.inventory[0].flags = 1u << 17;
        else if (name == "quaff-experience-loss" || name == "quaff-experience-loss-empty" || name == "quaff-experience-loss-large")
            py.inventory[0].flags = 1u << 1;
        else if (name == "quaff-salt-water" || name == "quaff-salt-water-low")
            py.inventory[0].flags = 1u << 2;
        else if (name == "quaff-potion2-effects")
            py.inventory[0].flags = 0x00007FF8u;
        else if (name == "quaff-potion2-no-effect")
            py.inventory[0].flags = 0x00007FF8u;
        else if (name == "quaff-identification")
            py.inventory[0].flags = 1u << 0;
        else if (name == "quaff-no-effect-identification")
            py.inventory[0].flags = 1u << 0;
        else if (name == "quaff-invalid-effect-flag")
            py.inventory[0].flags = 1u << 31;

        if (name == "quaff-stat-gains" || name == "quaff-stat-losses" || name == "quaff-stat-restores") {
            for (int stat = PlayerAttr::A_STR; stat <= PlayerAttr::A_CHR; ++stat) {
                py.stats.current[stat] = name == "quaff-stat-restores" ? 5 : 10;
                py.stats.max[stat] = 18;
                py.stats.used[stat] = py.stats.current[stat];
            }
        } else if (name == "quaff-stat-no-effect") {
            for (int stat = PlayerAttr::A_STR; stat <= PlayerAttr::A_CHR; ++stat)
                py.stats.current[stat] = py.stats.max[stat] = py.stats.used[stat] = 118;
        }

        if (name == "quaff-healing") {
            py.misc.max_hp = 100;
            py.misc.current_hp = 5;
        } else if (name == "quaff-healing-no-effect")
            py.misc.current_hp = py.misc.max_hp;
        else if (name == "quaff-bad-status") {
            py.flags.free_action = false;
            py.flags.afraid = 0;
        } else if (name == "quaff-existing-bad-status") {
            py.flags.free_action = true;
            py.flags.blind = 10;
            py.flags.confused = 10;
            py.flags.poisoned = 10;
            py.flags.fast = 10;
            py.flags.slow = 10;
        } else if (name == "quaff-cures") {
            py.flags.blind = py.flags.confused = py.flags.poisoned = 20;
        } else if (name == "quaff-cures-no-effect")
            py.flags.blind = py.flags.confused = py.flags.poisoned = 0;
        else if (name == "quaff-experience")
            py.misc.exp = 100;
        else if (name == "quaff-experience-clamped")
            py.misc.exp = 200000;
        else if (name == "quaff-experience-at-cap")
            py.misc.exp = config::player::PLAYER_MAX_EXP;
        else if (name == "quaff-experience-loss")
            py.misc.exp = 10000;
        else if (name == "quaff-experience-loss-large")
            py.misc.exp = 1000000;
        else if (name == "quaff-salt-water" || name == "quaff-salt-water-low") {
            py.flags.food = name == "quaff-salt-water" ? 10000 : 100;
            py.flags.poisoned = 20;
        } else if (name == "quaff-potion2-effects") {
            py.flags.afraid = 20;
            py.flags.poisoned = 20;
            py.misc.max_exp = py.misc.exp + 1000;
            py.misc.mana = 20;
            py.misc.current_mana = 0;
        } else if (name == "quaff-potion2-no-effect") {
            py.flags.afraid = 0;
            py.flags.poisoned = 0;
            py.misc.max_exp = py.misc.exp;
            py.misc.current_mana = py.misc.mana;
            py.flags.invulnerability = py.flags.heroism = py.flags.super_heroism = 10;
            py.flags.heat_resistance = py.flags.cold_resistance = py.flags.detect_invisible = py.flags.timed_infra = 10;
            py.flags.status |= config::player::status::PY_HERO | config::player::status::PY_SHERO;
        } else if (name == "quaff-identification") {
            py.stats.current[PlayerAttr::A_STR] = py.stats.used[PlayerAttr::A_STR] = 10;
            py.stats.max[PlayerAttr::A_STR] = 18;
        } else if (name == "quaff-no-effect-identification")
            py.stats.current[PlayerAttr::A_STR] = py.stats.max[PlayerAttr::A_STR] = py.stats.used[PlayerAttr::A_STR] = 118;

        int32_t initial_experience = py.misc.exp;
        uint16_t initial_level = py.misc.level;
        int16_t initial_hp = py.misc.current_hp;
        if (name == "quaff-empty-pack") {
            prepareQuaffAction(driver, 1, "q          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "But you are not carrying anything."));
        } else if (name == "quaff-no-potions") {
            prepareQuaffAction(driver, 1, "q          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You are not carrying any potions."));
        } else if (name == "quaff-cancel") {
            prepareQuaffAction(driver, 1, "q\033          ", DungeonStep::ActionCompleted);
            CHECK(py.pack.unique_items == 1 && game.player_free_turn);
        } else {
            if (name == "quaff-identification" || name == "quaff-no-effect-identification") {
                driver.enableInvariantChecks();
                CHECK(driver.step() == DungeonStep::NeedsInput);
                objects_identified[potion_identification_index] &= (uint8_t) ~config::identification::OD_KNOWN1;
                CHECK(!itemSetColorlessAsIdentified(py.inventory[0].category_id, py.inventory[0].sub_category_id, py.inventory[0].identification));
                setRandomSeed(1);
                driver.keys("qa          ");
                CHECK(driver.step() == DungeonStep::TurnCompleted);
            } else if (name == "quaff-potion2-no-effect") {
                prepareQuaffAction(driver, 1, "qa                              ");
            } else {
                prepareQuaffAction(driver, 1);
            }
            CHECK(py.pack.unique_items == 0);
            if (name == "quaff-water")
                CHECK(messageContains(driver, "You feel less thirsty."));
            else if (name == "quaff-stat-gains") {
                for (int stat = PlayerAttr::A_STR; stat <= PlayerAttr::A_CHR; ++stat)
                    CHECK(py.stats.current[stat] > 10);
            } else if (name == "quaff-stat-losses") {
                CHECK(py.stats.current[PlayerAttr::A_STR] < 10 && py.stats.current[PlayerAttr::A_INT] < 10);
                CHECK(py.stats.current[PlayerAttr::A_WIS] < 10 && py.stats.current[PlayerAttr::A_CHR] < 10);
            } else if (name == "quaff-stat-restores") {
                for (int stat = PlayerAttr::A_STR; stat <= PlayerAttr::A_CHR; ++stat)
                    CHECK(py.stats.current[stat] == 18);
            } else if (name == "quaff-stat-no-effect")
                CHECK(py.misc.exp == initial_experience);
            else if (name == "quaff-healing")
                CHECK(py.misc.current_hp > initial_hp && py.misc.current_hp == py.misc.max_hp);
            else if (name == "quaff-healing-no-effect")
                CHECK(py.misc.current_hp == initial_hp && py.misc.exp == initial_experience);
            else if (name == "quaff-bad-status")
                CHECK(py.flags.paralysis > 0 && py.flags.blind > 0 && py.flags.confused > 0 && py.flags.poisoned > 0 && py.flags.fast > 0 && py.flags.slow > 0);
            else if (name == "quaff-existing-bad-status")
                CHECK(py.flags.paralysis == 0 && py.flags.blind > 10 && py.flags.confused > 10 && py.flags.poisoned > 10 && py.flags.fast > 10 && py.flags.slow > 10);
            else if (name == "quaff-cures")
                CHECK(py.flags.blind == 1 && py.flags.confused == 1 && py.flags.poisoned == 1);
            else if (name == "quaff-cures-no-effect")
                CHECK(py.misc.exp == initial_experience);
            else if (name == "quaff-experience" || name == "quaff-experience-clamped")
                CHECK(messageContains(driver, "You feel more experienced.") && py.misc.level > initial_level);
            else if (name == "quaff-experience-at-cap")
                CHECK(py.misc.exp == initial_experience);
            else if (name == "quaff-experience-loss" || name == "quaff-experience-loss-large")
                CHECK(py.misc.exp < initial_experience);
            else if (name == "quaff-experience-loss-empty")
                CHECK(py.misc.exp == initial_experience);
            else if (name == "quaff-salt-water")
                CHECK(py.flags.food == 150 && py.flags.paralysis == 4 && py.flags.poisoned == 1);
            else if (name == "quaff-salt-water-low")
                CHECK(py.flags.food > 0 && py.flags.food < 150 && py.flags.paralysis == 4 && py.flags.poisoned == 1);
            else if (name == "quaff-potion2-effects") {
                CHECK(py.flags.invulnerability > 0 && py.flags.heroism > 0 && py.flags.super_heroism > 0 && py.flags.afraid == 1);
                CHECK(py.flags.heat_resistance > 0 && py.flags.cold_resistance > 0 && py.flags.detect_invisible > 0 && py.flags.timed_infra > 0);
                CHECK(py.flags.poisoned == 1 && py.misc.current_mana == py.misc.mana && py.misc.exp == py.misc.max_exp);
            } else if (name == "quaff-potion2-no-effect")
                CHECK(py.flags.invulnerability > 10 && py.flags.heroism > 10 && py.flags.super_heroism > 10 && py.flags.poisoned == 0);
            else if (name == "quaff-identification") {
                CHECK(py.misc.exp > initial_experience);
                CHECK((objects_identified[potion_identification_index] & config::identification::OD_KNOWN1) != 0u);
            } else if (name == "quaff-no-effect-identification")
                CHECK((objects_identified[potion_identification_index] & config::identification::OD_TRIED) != 0u);
            else if (name == "quaff-invalid-effect-flag")
                CHECK(messageContains(driver, "Internal error in potion()"));
        }
        checkGameInvariants();
    } else if (name.rfind("eat-", 0) == 0) {
        driver.world.option("random_monsters", 0);
        bool has_food = name != "eat-empty-pack" && name != "eat-no-food";
        int food_item_id = 0;
        int food_identification_index = -1;
        if (name == "eat-no-food") {
            driver.world.inventory("dagger", 1);
        } else if (has_food) {
            if (name == "eat-ration-full" || name == "eat-ration-bloat-partial" || name == "eat-ration-bloat-whole" || name == "eat-ration-negative-start" ||
                name == "eat-stack-portion") {
                driver.world.inventory("ration", name == "eat-stack-portion" ? 2 : 1);
                food_item_id = WorldBuilder::itemId("ration");
            } else {
                food_item_id = name == "eat-stat-restoration" || name == "eat-stat-restoration-no-effect"             ? 15
                               : name == "eat-first-aid" || name == "eat-full-health" || name == "eat-identification" ? 12
                                                                                                                      : 0;
                driver.world.inventory("item:" + std::to_string(food_item_id), 1, name == "eat-identification" || name == "eat-cure-no-effect" ? 0 : 1);
            }
            Inventory_t &food = py.inventory[0];
            if (name == "eat-identification" || name == "eat-cure-no-effect") {
                int object_offset = objectPositionOffset(food.category_id, food.sub_category_id);
                food_identification_index = (object_offset << 6) + (food.sub_category_id & (ITEM_SINGLE_STACK_MIN - 1));
                objects_identified[food_identification_index] &= (uint8_t) ~config::identification::OD_KNOWN1;
                food.depth_first_found = 5;
            }
            if (name == "eat-adverse-effects")
                food.flags = 0x0000001Fu;
            else if (name == "eat-cures")
                food.flags = 0x000001E0u;
            else if (name == "eat-cure-no-effect")
                food.flags = 0x000001E0u;
            else if (name == "eat-stat-restoration-no-effect")
                food.flags = 0x001F8000u;
            else if (name == "eat-full-health")
                food.flags = 0x00200000u;
            else if (name == "eat-healing-foods")
                food.flags = 0x02E00000u;
            else if (name == "eat-invalid-effect-flag")
                food.flags = 0x80000000u;
            else if (name == "eat-poisonous-food")
                food.flags = 0x04000000u;
            else if (name == "eat-stat-loss")
                food.flags = 0x00000600u;
        }

        if (name == "eat-ration-full")
            driver.world.player("food", 7500);
        else if (name == "eat-ration-bloat-partial")
            driver.world.player("food", 14900);
        else if (name == "eat-ration-bloat-whole")
            driver.world.player("food", 16000);
        else if (name == "eat-ration-negative-start")
            py.flags.food = -100;
        else if (name == "eat-adverse-effects")
            py.flags.food = 3000;
        else if (name == "eat-cures") {
            py.flags.poisoned = 20;
            py.flags.blind = 20;
            py.flags.afraid = 20;
            py.flags.confused = 20;
        } else if (name == "eat-stat-restoration") {
            for (int stat = 0; stat < 6; ++stat) {
                py.stats.current[stat] = 5;
                py.stats.used[stat] = 5;
            }
        } else if (name == "eat-first-aid") {
            py.misc.current_hp = 5;
        } else if (name == "eat-identification") {
            py.misc.current_hp = 5;
        } else if (name == "eat-healing-foods") {
            py.misc.max_hp = 100;
            py.misc.current_hp = 1;
        } else if (name == "eat-full-health") {
            py.misc.current_hp = py.misc.max_hp;
        } else if (name == "eat-stat-loss") {
            py.misc.max_hp = py.misc.current_hp = 20000;
            py.stats.current[PlayerAttr::A_STR] = 10;
            py.stats.max[PlayerAttr::A_STR] = 18;
            py.stats.used[PlayerAttr::A_STR] = 10;
            py.stats.current[PlayerAttr::A_CON] = 10;
            py.stats.max[PlayerAttr::A_CON] = 18;
            py.stats.used[PlayerAttr::A_CON] = 10;
        }

        int32_t initial_experience = py.misc.exp;
        int16_t initial_hp = py.misc.current_hp;
        if (name == "eat-empty-pack") {
            prepareEatAction(driver, 1, "E          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "But you are not carrying anything."));
            CHECK(py.pack.unique_items == 0);
        } else if (name == "eat-no-food") {
            prepareEatAction(driver, 1, "E          ", DungeonStep::ActionCompleted);
            CHECK(messageContains(driver, "You are not carrying any food."));
            CHECK(py.pack.unique_items == 1);
        } else if (name == "eat-cancel") {
            prepareEatAction(driver, 1, "E\033          ", DungeonStep::ActionCompleted);
            CHECK(py.pack.unique_items == 1);
        } else if (name == "eat-ration-full") {
            prepareEatAction(driver, 1);
            CHECK(py.flags.food > config::player::PLAYER_FOOD_FULL && py.flags.food < config::player::PLAYER_FOOD_MAX);
            CHECK(messageContains(driver, "You are full."));
            CHECK(py.pack.unique_items == 0);
        } else if (name == "eat-ration-bloat-partial" || name == "eat-ration-bloat-whole") {
            prepareEatAction(driver, 1);
            CHECK(py.flags.food > config::player::PLAYER_FOOD_MAX - 1000);
            CHECK(py.flags.slow > 0);
            CHECK(messageContains(driver, "You are bloated from overeating."));
        } else if (name == "eat-ration-negative-start") {
            prepareEatAction(driver, 1);
            CHECK(py.flags.food == 5000);
            CHECK(py.pack.unique_items == 0);
        } else if (name == "eat-stack-portion") {
            prepareEatAction(driver, 1);
            CHECK(py.pack.unique_items == 1 && py.inventory[0].items_count == 1);
            CHECK(py.pack.weight == py.inventory[0].weight);
        } else if (name == "eat-adverse-effects") {
            prepareEatAction(driver, 1);
            CHECK(py.flags.poisoned > 0 && py.flags.blind > 0 && py.flags.afraid > 0 && py.flags.confused > 0 && py.flags.image > 0);
            CHECK(messageContains(driver, "A veil of darkness surrounds you."));
            CHECK(messageContains(driver, "You feel terrified!"));
        } else if (name == "eat-cures") {
            prepareEatAction(driver, 1);
            CHECK(py.flags.poisoned <= 1 && py.flags.blind <= 1 && py.flags.afraid <= 1 && py.flags.confused <= 1);
        } else if (name == "eat-cure-no-effect") {
            driver.enableInvariantChecks();
            objects_identified[food_identification_index] &= (uint8_t) ~config::identification::OD_KNOWN1;
            CHECK(!itemSetColorlessAsIdentified(py.inventory[0].category_id, py.inventory[0].sub_category_id, py.inventory[0].identification));
            prepareEatAction(driver, 1);
            CHECK((objects_identified[food_identification_index] & config::identification::OD_TRIED) != 0u);
            CHECK(py.misc.exp == initial_experience && py.pack.unique_items == 0);
        } else if (name == "eat-invalid-effect-flag") {
            prepareEatAction(driver, 1);
            CHECK(messageContains(driver, "Internal error in playerEat()"));
            CHECK(py.pack.unique_items == 0);
        } else if (name == "eat-stat-restoration-no-effect" || name == "eat-full-health") {
            prepareEatAction(driver, 1);
            CHECK(py.misc.exp == initial_experience);
            CHECK(py.pack.unique_items == 0);
        } else if (name == "eat-stat-restoration") {
            prepareEatAction(driver, 1);
            for (int stat = 0; stat < 6; ++stat)
                CHECK(py.stats.current[stat] == py.stats.max[stat]);
        } else if (name == "eat-first-aid") {
            prepareEatAction(driver, 1);
            CHECK(py.misc.current_hp > initial_hp);
        } else if (name == "eat-identification") {
            driver.enableInvariantChecks();
            objects_identified[food_identification_index] &= (uint8_t) ~config::identification::OD_KNOWN1;
            CHECK((objects_identified[food_identification_index] & config::identification::OD_KNOWN1) == 0u);
            CHECK(!itemSetColorlessAsIdentified(py.inventory[0].category_id, py.inventory[0].sub_category_id, py.inventory[0].identification));
            prepareEatAction(driver, 1);
            CHECK(py.misc.exp > initial_experience);
            CHECK((objects_identified[food_identification_index] & config::identification::OD_KNOWN1) != 0u);
        } else if (name == "eat-healing-foods") {
            prepareEatAction(driver, 1);
            CHECK(py.misc.current_hp > initial_hp && py.misc.current_hp <= py.misc.max_hp);
        } else if (name == "eat-poisonous-food") {
            prepareEatAction(driver, 1);
            CHECK(py.misc.current_hp < initial_hp);
        } else if (name == "eat-stat-loss") {
            prepareEatAction(driver, 1);
            CHECK(py.stats.current[PlayerAttr::A_STR] < 10);
            CHECK(py.stats.current[PlayerAttr::A_CON] < 10);
            CHECK(py.misc.current_hp < initial_hp);
        }
        checkGameInvariants();
    } else if (name.rfind("tunnel-", 0) == 0) {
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
    } else if (name == "bash-door-open" || name == "bash-door-break" || name == "bash-door-locked-open" || name == "bash-door-confused-open") {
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
    } else if (name == "bash-door-locked-holds" || name == "bash-door-off-balance") {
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
    } else if (name == "bash-monster-kill" || name == "bash-monster-stun" || name == "bash-monster-stun-cap" || name == "bash-monster-max-hp-stun" ||
               name == "bash-monster-ignore" || name == "bash-monster-miss" || name == "bash-monster-hidden" || name == "bash-monster-afraid") {
        int hp = name == "bash-monster-kill" || name == "bash-monster-hidden"                                           ? 1
                 : name == "bash-monster-stun" || name == "bash-monster-stun-cap" || name == "bash-monster-max-hp-stun" ? 20
                 : name == "bash-monster-ignore"                                                                        ? 1000
                                                                                                                        : 100;
        std::string kind = name == "bash-monster-max-hp-stun" ? "quylthulg" : "giant_white_centipede";
        int monster_id = addCombatant(driver, kind, hp, 500);
        monsters[monster_id].lit = name != "bash-monster-hidden";
        py.stats.used[PlayerAttr::A_STR] = name == "bash-monster-hidden" ? 1000 : 100;
        py.stats.used[PlayerAttr::A_DEX] = name == "bash-monster-hidden" ? 0 : 1000;
        if (name == "bash-monster-afraid")
            py.flags.afraid = 10;
        int initial_hp = monsters[monster_id].hp;
        int32_t initial_experience = py.misc.exp;
        if (name == "bash-monster-hidden" || name == "bash-monster-stun-cap") {
            driver.enableInvariantChecks();
            CHECK(driver.step() == DungeonStep::NeedsInput);
            if (name == "bash-monster-hidden")
                monsters[monster_id].lit = false;
            else
                monsters[monster_id].stunned_amount = 24;
            setRandomSeed(1);
            driver.keys("B6          ");
            CHECK(driver.step() == DungeonStep::TurnCompleted);
        } else {
            prepareBashAction(driver, name == "bash-monster-miss" ? 19 : 1);
        }
        if (name == "bash-monster-kill" || name == "bash-monster-hidden") {
            CHECK(dg.floor[start.y][start.x + 1].creature_id == 0);
            CHECK(py.misc.exp > initial_experience);
            CHECK(messageContains(driver, name == "bash-monster-hidden" ? "You have slain it." : "You hit the Giant White Centipede."));
            if (name == "bash-monster-hidden") {
                CHECK(py.flags.paralysis > 0);
                CHECK(messageContains(driver, "You are off balance."));
            }
        } else {
            CHECK(dg.floor[start.y][start.x + 1].creature_id == monster_id);
            if (name == "bash-monster-stun" || name == "bash-monster-stun-cap" || name == "bash-monster-max-hp-stun") {
                CHECK(monsters[monster_id].hp < initial_hp && monsters[monster_id].hp > 0);
                CHECK(monsters[monster_id].stunned_amount > 0);
                CHECK(monsters[monster_id].stunned_amount <= 24);
                CHECK(messageContains(driver, "appears stunned!"));
            } else if (name == "bash-monster-ignore") {
                CHECK(monsters[monster_id].hp < initial_hp);
                CHECK(monsters[monster_id].stunned_amount == 0);
                CHECK(messageContains(driver, "ignores your bash!"));
            } else if (name == "bash-monster-miss") {
                CHECK(monsters[monster_id].hp == initial_hp);
                CHECK(messageContains(driver, "You miss the Giant White Centipede."));
            } else {
                CHECK(monsters[monster_id].hp == initial_hp);
                CHECK(monsters[monster_id].sleep_count == 500);
                CHECK(messageContains(driver, "You are afraid!"));
            }
        }
        checkGameInvariants();
    } else if (name == "bash-chest-destroy" || name == "bash-chest-unlock" || name == "bash-chest-locked-holds" || name == "bash-chest-unlocked-holds") {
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
    } else if (name == "bash-empty-space" || name == "bash-wall" || name == "bash-other-object" || name == "bash-confused") {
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
    } else if (name == "bash-cancel-direction") {
        driver.world.option("random_monsters", 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("B\033          ");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pos.y == start.y && py.pos.x == start.x);
        checkGameInvariants();
    } else if (name == "jam-door-no-spikes" || name == "jam-door-with-spikes" || name == "jam-door-locked-single-spike" || name == "jam-door-monster-blocks" ||
               name == "jam-door-open" || name == "jam-door-not-door" || name == "jam-door-cancel") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        if (name == "jam-door-no-spikes" || name == "jam-door-with-spikes" || name == "jam-door-locked-single-spike" || name == "jam-door-monster-blocks") {
            driver.world.object("closed_door", target.y, target.x, 1);
            if (name == "jam-door-locked-single-spike") {
                uint8_t door_id = dg.floor[target.y][target.x].treasure_id;
                game.treasure.list[door_id].misc_use = 2;
            }
        }
        else if (name == "jam-door-open")
            driver.world.object("open_door", target.y, target.x, 1);
        if (name == "jam-door-with-spikes" || name == "jam-door-locked-single-spike") {
            int spike_id = -1;
            for (int i = 0; i < MAX_OBJECTS_IN_GAME; ++i)
                if (game_objects[i].category_id == TV_SPIKE) {
                    spike_id = i;
                    break;
                }
            CHECK(spike_id >= 0);
            driver.world.inventory("item:" + std::to_string(spike_id), name == "jam-door-with-spikes" ? 2 : 1);
        }
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        std::string blocker_name;
        if (name == "jam-door-monster-blocks")
        {
            int blocker_id = -1;
            for (int i = 0; i < MON_MAX_CREATURES; ++i) {
                if ((creatures_list[i].movement & config::monsters::move::CM_PHASE) != 0) {
                    blocker_id = i;
                    blocker_name = creatures_list[i].name;
                    break;
                }
            }
            CHECK(blocker_id >= 0);
            CHECK(monsterPlaceNew(target, blocker_id, false));
        }
        driver.keys(name == "jam-door-cancel" ? std::string("j") + '\x1b' : name == "jam-door-monster-blocks" ? "j6 " : "j6");
        DungeonStep result = driver.step();
        bool has_spikes = name == "jam-door-with-spikes" || name == "jam-door-locked-single-spike";
        bool turn_used = has_spikes || name == "jam-door-monster-blocks";
        CHECK(result == (turn_used ? DungeonStep::TurnCompleted : DungeonStep::ActionCompleted));
        if (has_spikes) {
            int door_id = dg.floor[target.y][target.x].treasure_id;
            CHECK(door_id != 0 && game.treasure.list[door_id].misc_use < 0);
            CHECK(py.pack.unique_items == (name == "jam-door-with-spikes" ? 1 : 0));
            if (name == "jam-door-with-spikes")
                CHECK(py.inventory[0].items_count == 1);
            CHECK(messageContains(driver, "You jam the door with a spike."));
        } else if (name == "jam-door-no-spikes") {
            CHECK(messageContains(driver, "But you have no spikes."));
            CHECK(py.pack.unique_items == 0);
        } else if (name == "jam-door-monster-blocks") {
            CHECK(messageContains(driver, "The " + blocker_name + " is in your way!"));
        } else if (name == "jam-door-open")
            CHECK(messageContains(driver, "The door must be closed first."));
        else if (name == "jam-door-not-door")
            CHECK(messageContains(driver, "That isn't a door!"));
        checkGameInvariants();
    } else if (name == "throw-hidden-kill" || name == "throw-visible-kill" || name == "throw-negative-damage" || name == "throw-range" ||
               name == "throw-visible-travel" || name == "throw-unlit-travel" || name == "throw-blind-travel" || name == "throw-outside-panel" ||
               name == "throw-wall" || name == "throw-confused") {
        int monster_id = -1;
        if (name == "throw-hidden-kill" || name == "throw-visible-kill" || name == "throw-negative-damage") {
            monster_id = addCombatant(driver, "giant_white_centipede", name == "throw-negative-damage" ? 500 : 1, 500);
        }
        driver.world.inventory("arrow", 1);
        driver.enableInvariantChecks();
        py.misc.bth_with_bows = 1000;
        if (name == "throw-hidden-kill" || name == "throw-visible-kill") {
            py.inventory[0].to_damage = 100;
        } else if (name == "throw-negative-damage") {
            py.inventory[0].damage = Dice_t{0, 0};
            py.inventory[0].to_damage = -100;
        } else if (name == "throw-range") {
            int previous_weight = py.inventory[0].weight;
            py.inventory[0].weight = 100;
            py.pack.weight += 100 - previous_weight;
        } else if (name == "throw-wall") {
            dg.floor[py.pos.y][py.pos.x + 1].feature_id = TILE_GRANITE_WALL;
        } else if (name == "throw-visible-travel" || name == "throw-confused") {
            dg.floor[py.pos.y][py.pos.x + 1].permanent_light = true;
        } else if (name == "throw-blind-travel") {
            py.flags.blind = 5;
            dg.floor[py.pos.y][py.pos.x + 1].permanent_light = true;
        } else if (name == "throw-unlit-travel") {
            py.carrying_light = false;
            py.temporary_light_only = false;
            dg.floor[py.pos.y][py.pos.x + 1].temporary_light = false;
            dg.floor[py.pos.y][py.pos.x + 1].permanent_light = false;
        } else if (name == "throw-outside-panel") {
            dg.panel.right = (int16_t) py.pos.x;
        }
        int initial_weight = py.pack.weight;
        if (name == "throw-range" || name == "throw-visible-travel" || name == "throw-unlit-travel" || name == "throw-blind-travel" ||
            name == "throw-outside-panel" || name == "throw-wall" || name == "throw-confused")
            setRandomSeed(1);
        else
            setRandomSeed(16);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        if (monster_id > 0)
            monsters[monster_id].lit = name != "throw-hidden-kill";
        if (name == "throw-confused")
            py.flags.confused = 1;
        driver.keys("fa6          ");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pack.unique_items == 0);
        CHECK(py.pack.weight < initial_weight);
        if (name == "throw-hidden-kill") {
            CHECK(monsters[monster_id].hp < 1);
        } else if (name == "throw-visible-kill") {
            CHECK(monsters[monster_id].hp < 1);
            CHECK(messageContains(driver, "You have killed the Giant White Centipede."));
        } else if (name == "throw-negative-damage") {
            CHECK(monsters[monster_id].hp == 500);
        } else if (name == "throw-confused") {
            CHECK(messageContains(driver, "You are confused."));
        }
        checkGameInvariants();
    } else if (name == "throw-empty") {
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("f");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pack.unique_items == 0);
        CHECK(messageContains(driver, "But you are not carrying anything."));
        checkGameInvariants();
    } else if (name == "throw-cancel-item" || name == "throw-cancel-direction") {
        driver.world.inventory("arrow", 2);
        driver.enableInvariantChecks();
        int initial_weight = py.pack.weight;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(name == "throw-cancel-item" ? std::string("f") + '\x1b' : std::string("fa") + '\x1b');
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].items_count == 2);
        CHECK(py.pack.weight == initial_weight);
        checkGameInvariants();
    } else if (name == "throw-arrow-hit" || name == "throw-arrow-miss") {
        int monster_id = addCombatant(driver, "giant_white_centipede", 500, 500);
        driver.world.inventory("arrow", 2);
        monsters[monster_id].lit = true;
        py.misc.bth_with_bows = name == "throw-arrow-hit" ? 1000 : 0;
        driver.enableInvariantChecks();
        Coord_t target = monsters[monster_id].pos;
        int initial_hp = monsters[monster_id].hp;
        int initial_weight = py.pack.weight;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        setRandomSeed(name == "throw-arrow-hit" ? 16 : 1);
        driver.keys("fa6          ");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        if (name == "throw-arrow-hit")
            CHECK(monsters[monster_id].hp < initial_hp && monsters[monster_id].hp > 0);
        else
            CHECK(monsters[monster_id].hp == initial_hp);
        CHECK(dg.floor[target.y][target.x].creature_id == monster_id);
        CHECK(py.pack.unique_items == 1);
        CHECK(py.inventory[0].items_count == 1);
        CHECK(py.pack.weight < initial_weight);
        if (name == "throw-arrow-hit")
            CHECK(messageContains(driver, "hits the Giant White Centipede."));
        checkGameInvariants();
    } else if (name == "combat-hit" || name == "combat-miss" || name == "combat-confuse") {
        int monster_id = addCombatant(driver, "giant_white_centipede", 100, 500);
        monsters[monster_id].speed = 0;
        Coord_t target = monsters[monster_id].pos;
        int initial_hp = monsters[monster_id].hp;
        if (name == "combat-confuse")
            py.flags.confuse_monster = true;
        prepareCombatAction(driver, name == "combat-miss" ? 19 : 16, "6");
        if (name != "combat-miss") {
            CHECK(monsters[monster_id].hp < initial_hp);
            CHECK(monsters[monster_id].hp > 0);
            CHECK(messageContains(driver, "You hit the Giant White Centipede."));
            if (name == "combat-confuse") {
                CHECK(!py.flags.confuse_monster);
                CHECK(messageContains(driver, "Your hands stop glowing."));
            }
        } else {
            CHECK(monsters[monster_id].hp == initial_hp);
            CHECK(messageContains(driver, "You miss the Giant White Centipede."));
        }
        CHECK(dg.floor[target.y][target.x].creature_id == monster_id);
        CHECK(game.character_is_dead == false);
    } else if (name == "combat-kill") {
        int monster_id = addCombatant(driver, "giant_white_centipede", 1, 500);
        monsters[monster_id].speed = 0;
        py.misc.plusses_to_hit = 100;
        py.misc.plusses_to_damage = 100;
        Coord_t target = monsters[monster_id].pos;
        int32_t initial_experience = py.misc.exp;
        prepareCombatAction(driver, 16, "6");
        CHECK(dg.floor[target.y][target.x].creature_id == 0);
        CHECK(py.misc.exp > initial_experience);
        CHECK(messageContains(driver, "You have slain the Giant White Centipede."));
        CHECK(game.character_is_dead == false);
    } else if (name == "combat-retaliation") {
        int monster_id = addCombatant(driver, "grey_mushroom_patch", 20, 0);
        monsters[monster_id].speed = 1;
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        py.flags.paralysis = 2;
        py.misc.ac = -1000;
        int initial_hp = py.misc.current_hp;
        setRandomSeed(16);
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.misc.current_hp < initial_hp);
        CHECK(py.misc.current_hp > 0);
        CHECK(messageContains(driver, "releases a cloud of spores."));
        CHECK(dg.floor[monsters[monster_id].pos.y][monsters[monster_id].pos.x].creature_id == monster_id);
        CHECK(game.character_is_dead == false);
    } else if (name == "monster-breeding") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("giant_white_mouse", py.pos.y, py.pos.x + 3, 100, 1000);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int parent_id = dg.floor[py.pos.y][py.pos.x + 3].creature_id;
        CHECK(parent_id > 1);
        monsters[parent_id].sleep_count = 0;
        monsters[parent_id].speed = 1;
        monsters[parent_id].lit = true;
        Coord_t parent = monsters[parent_id].pos;
        int first_free_id = next_free_monster_id;
        uint32_t seed = 1;
        for (; seed < 100000; ++seed) {
            setRandomSeed(seed);
            if (randomNumber(7) == 1 && randomNumber(3) == 2 && randomNumber(3) == 3)
                break;
        }
        CHECK(seed < 100000);
        setRandomSeed(seed);
        updateMonsters(true);
        CHECK(next_free_monster_id == first_free_id + 1);
        CHECK(dg.floor[parent.y][parent.x + 1].creature_id == first_free_id);
    } else if (name == "monster-undead-flee") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("skeleton_kobold", py.pos.y, py.pos.x + 1, 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int monster_id = dg.floor[py.pos.y][py.pos.x + 1].creature_id;
        CHECK(monster_id > 1);
        Coord_t start = monsters[monster_id].pos;
        monsters[monster_id].speed = 1;
        monsters[monster_id].lit = true;
        monsters[monster_id].confused_amount = 2;
        setRandomSeed(42);
        updateMonsters(true);
        CHECK(monsters[monster_id].pos.x > start.x);
        CHECK(monsters[monster_id].confused_amount == 1);
    } else if (name == "monster-exits-wall") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("giant_white_centipede", py.pos.y, py.pos.x + 3, 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int monster_id = dg.floor[py.pos.y][py.pos.x + 3].creature_id;
        CHECK(monster_id > 1);
        monsters[monster_id].speed = 1;
        monsters[monster_id].lit = true;
        Coord_t trapped = monsters[monster_id].pos;
        dg.floor[trapped.y][trapped.x].feature_id = TILE_GRANITE_WALL;
        setRandomSeed(42);
        updateMonsters(true);
        CHECK(monsters[monster_id].pos.y != trapped.y || monsters[monster_id].pos.x != trapped.x);
        Coord_t escaped = monsters[monster_id].pos;
        CHECK(dg.floor[escaped.y][escaped.x].feature_id < MIN_CAVE_WALL);
    } else if (name == "monster-spell-status-effects") {
        int monster_id = addCombatant(driver, "kobold", 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        py.misc.saving_throw = -100;
        int initial_hp = py.misc.current_hp;
        castMonsterSpell(monster_id, config::monsters::spells::CS_LGHT_WND);
        CHECK(py.misc.current_hp < initial_hp);
        py.misc.saving_throw = 1000;
        initial_hp = py.misc.current_hp;
        castMonsterSpell(monster_id, config::monsters::spells::CS_SER_WND);
        CHECK(py.misc.current_hp == initial_hp);
        py.misc.saving_throw = -100;
        castMonsterSpell(monster_id, config::monsters::spells::CS_SER_WND);
        CHECK(py.misc.current_hp < initial_hp);
        py.flags.free_action = true;
        castMonsterSpell(monster_id, config::monsters::spells::CS_HOLD_PER);
        CHECK(py.flags.paralysis == 0);
        py.flags.free_action = false;
        castMonsterSpell(monster_id, config::monsters::spells::CS_HOLD_PER);
        CHECK(py.flags.paralysis > 0);
        int initial_status = py.flags.paralysis;
        castMonsterSpell(monster_id, config::monsters::spells::CS_HOLD_PER);
        CHECK(py.flags.paralysis == initial_status + 2);
        castMonsterSpell(monster_id, config::monsters::spells::CS_BLIND);
        CHECK(py.flags.blind > 0);
        initial_status = py.flags.blind;
        castMonsterSpell(monster_id, config::monsters::spells::CS_BLIND);
        CHECK(py.flags.blind == initial_status + 6);
        castMonsterSpell(monster_id, config::monsters::spells::CS_CONFUSE);
        CHECK(py.flags.confused > 0);
        initial_status = py.flags.confused;
        castMonsterSpell(monster_id, config::monsters::spells::CS_CONFUSE);
        CHECK(py.flags.confused == initial_status + 2);
        castMonsterSpell(monster_id, config::monsters::spells::CS_FEAR);
        CHECK(py.flags.afraid > 0);
        initial_status = py.flags.afraid;
        castMonsterSpell(monster_id, config::monsters::spells::CS_FEAR);
        CHECK(py.flags.afraid == initial_status + 2);
        py.flags.free_action = true;
        castMonsterSpell(monster_id, config::monsters::spells::CS_SLOW_PER);
        CHECK(py.flags.slow == 0);
        py.flags.free_action = false;
        castMonsterSpell(monster_id, config::monsters::spells::CS_SLOW_PER);
        CHECK(py.flags.slow > 0);
        initial_status = py.flags.slow;
        castMonsterSpell(monster_id, config::monsters::spells::CS_SLOW_PER);
        CHECK(py.flags.slow == initial_status + 2);
    } else if (name == "monster-spell-mana-drain") {
        int monster_id = addCombatant(driver, "kobold", 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        py.misc.current_mana = 1;
        int initial_hp = monsters[monster_id].hp;
        castMonsterSpell(monster_id, config::monsters::spells::CS_DRAIN_MANA);
        CHECK(py.misc.current_mana == 0);
        CHECK(monsters[monster_id].hp > initial_hp);
        initial_hp = monsters[monster_id].hp;
        castMonsterSpell(monster_id, config::monsters::spells::CS_DRAIN_MANA);
        CHECK(monsters[monster_id].hp == initial_hp);
    } else if (name == "monster-spell-summoning") {
        int monster_id = addCombatant(driver, "kobold", 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        for (int y = py.pos.y - 1; y <= py.pos.y + 1; ++y)
            for (int x = py.pos.x - 1; x <= py.pos.x + 1; ++x)
                dg.floor[y][x].feature_id = TILE_CORR_FLOOR;
        int initial_next_id = next_free_monster_id;
        castMonsterSpell(monster_id, config::monsters::spells::CS_SUMMON_MON);
        CHECK(next_free_monster_id > initial_next_id);
        bool found_summoned = false;
        for (int id = initial_next_id; id < next_free_monster_id; ++id)
            found_summoned = found_summoned || monsters[id].hp > 0;
        CHECK(found_summoned);
        for (int id = initial_next_id; id < next_free_monster_id; ++id)
            monsters[id].speed = 0;
        initial_next_id = next_free_monster_id;
        castMonsterSpell(monster_id, config::monsters::spells::CS_SUMMON_UND);
        CHECK(next_free_monster_id > initial_next_id);
        bool found_undead = false;
        for (int id = initial_next_id; id < next_free_monster_id; ++id)
            if (monsters[id].hp > 0 && (creatures_list[monsters[id].creature_id].defenses & config::monsters::defense::CD_UNDEAD) != 0)
                found_undead = true;
        CHECK(found_undead);
    } else if (name == "monster-spell-breaths") {
        int monster_id = addCombatant(driver, "kobold", 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        uint32_t breaths[] = {config::monsters::spells::CS_BR_LIGHT, config::monsters::spells::CS_BR_GAS, config::monsters::spells::CS_BR_ACID,
                              config::monsters::spells::CS_BR_FROST, config::monsters::spells::CS_BR_FIRE};
        for (uint32_t breath : breaths) {
            int initial_hp = py.misc.current_hp;
            castMonsterSpell(monster_id, breath);
            CHECK(py.misc.current_hp < initial_hp);
        }
    } else if (name == "monster-spell-teleports") {
        int monster_id = addCombatant(driver, "kobold", 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        for (int y = py.pos.y - 5; y <= py.pos.y + 5; ++y)
            for (int x = py.pos.x - 5; x <= py.pos.x + 20; ++x)
                dg.floor[y][x].feature_id = TILE_CORR_FLOOR;
        Coord_t monster_start = monsters[monster_id].pos;
        castMonsterSpell(monster_id, config::monsters::spells::CS_TEL_SHORT);
        CHECK(monsters[monster_id].pos.y != monster_start.y || monsters[monster_id].pos.x != monster_start.x);
        Coord_t player_start = py.pos;
        castMonsterSpell(monster_id, config::monsters::spells::CS_TEL_TO);
        CHECK(py.pos.y != player_start.y || py.pos.x != player_start.x);
        monster_start = monsters[monster_id].pos;
        castMonsterSpell(monster_id, config::monsters::spells::CS_TEL_LONG);
        CHECK(monsters[monster_id].pos.y != monster_start.y || monsters[monster_id].pos.x != monster_start.x);
    } else if (name == "objects-compaction-at-capacity") {
        Coord_t far_object{py.pos.y, py.pos.x + 30};
        dg.floor[far_object.y][far_object.x].feature_id = TILE_CORR_FLOOR;
        driver.world.object("item:367", far_object.y, far_object.x, 1);
        CHECK(dg.floor[far_object.y][far_object.x].treasure_id != 0);
        game.treasure.current_id = LEVEL_MAX_OBJECTS;
        setRandomSeed(42);
        int reused_slot = popt();
        CHECK(reused_slot == LEVEL_MAX_OBJECTS - 1);
        CHECK(game.treasure.current_id == LEVEL_MAX_OBJECTS);
        CHECK(dg.floor[far_object.y][far_object.x].treasure_id == 0);
    } else if (name == "monsters-compaction-at-capacity") {
        int monster_id = addCombatant(driver, "kobold", 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        monsters[monster_id].distance_from_player = 100;
        uint32_t seed = 1;
        for (; seed < 10000; ++seed) {
            setRandomSeed(seed);
            if (randomNumber(3) == 1)
                break;
        }
        CHECK(seed < 10000);
        setRandomSeed(seed);
        CHECK(compactMonsters());
        CHECK(next_free_monster_id == monster_id);
        CHECK(dg.floor[py.pos.y][py.pos.x + 1].creature_id == 0);
    } else if (name == "monster-manager-edges") {
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        for (int y = 1; y < dg.height - 1; ++y) {
            for (int x = 1; x < dg.width - 1; ++x) {
                dg.floor[y][x].feature_id = TILE_CORR_FLOOR;
                dg.floor[y][x].treasure_id = 0;
                dg.floor[y][x].creature_id = 0;
            }
        }
        dg.floor[py.pos.y][py.pos.x].creature_id = 1;

        dg.current_level = 0;
        uint32_t level_zero_seed = 1;
        for (; level_zero_seed < 10000; ++level_zero_seed) {
            setRandomSeed(level_zero_seed);
            int y = randomNumber(dg.height - 2);
            int x = randomNumber(dg.width - 2);
            if ((y != py.pos.y || x != py.pos.x) && monster_levels[0] > 0)
                break;
        }
        CHECK(level_zero_seed < 10000);
        setRandomSeed(level_zero_seed);
        int first_placed_id = next_free_monster_id;
        monsterPlaceNewWithinDistance(1, 0, false);
        CHECK(next_free_monster_id == first_placed_id + 1);
        int normal_creature_id = monsters[first_placed_id].creature_id;

        dg.current_level = MON_MAX_LEVELS;
        uint32_t nasty_seed = 1;
        for (; nasty_seed < 10000; ++nasty_seed) {
            setRandomSeed(nasty_seed);
            int y = randomNumber(dg.height - 2);
            int x = randomNumber(dg.width - 2);
            if ((y != py.pos.y || x != py.pos.x) && randomNumber(config::monsters::MON_CHANCE_OF_NASTY) == 1)
                break;
        }
        CHECK(nasty_seed < 10000);
        setRandomSeed(nasty_seed);
        monsterPlaceNewWithinDistance(1, 0, false);

        int max_regular_monsters = monster_levels[MON_MAX_LEVELS];
        CHECK(max_regular_monsters > 0);
        uint32_t undead_seed = 1;
        for (; undead_seed < 10000; ++undead_seed) {
            setRandomSeed(undead_seed);
            if (randomNumber(max_regular_monsters) == max_regular_monsters)
                break;
        }
        CHECK(undead_seed < 10000);
        setRandomSeed(undead_seed);
        Coord_t summon_position = py.pos;
        CHECK(monsterSummonUndead(summon_position));

        uint32_t boundary_seed = 1;
        for (; boundary_seed < 10000; ++boundary_seed) {
            setRandomSeed(boundary_seed);
            if (randomNumber(3) == 1 && randomNumber(3) == 1)
                break;
        }
        CHECK(boundary_seed < 10000);
        setRandomSeed(boundary_seed);
        Coord_t boundary_source{1, 1};
        CHECK(monsterSummon(boundary_source, false));

        int compacted_later = first_placed_id;
        for (int id = config::monsters::MON_MIN_INDEX_ID; id < next_free_monster_id; ++id)
            monsters[id].distance_from_player = 0;
        monsters[compacted_later].distance_from_player = 100;
        hack_monptr = compacted_later;
        uint32_t compaction_seed = 1;
        for (; compaction_seed < 10000; ++compaction_seed) {
            setRandomSeed(compaction_seed);
            if (randomNumber(3) == 1)
                break;
        }
        CHECK(compaction_seed < 10000);
        setRandomSeed(compaction_seed);
        CHECK(!compactMonsters());
        CHECK(next_free_monster_id > compacted_later && monsters[compacted_later].hp < 0);
        hack_monptr = -1;

        for (int y = 1; y < dg.height - 1; ++y)
            for (int x = 1; x < dg.width - 1; ++x)
                dg.floor[y][x].creature_id = 0;
        dg.floor[py.pos.y][py.pos.x].creature_id = 1;
        for (int id = config::monsters::MON_MIN_INDEX_ID; id < MON_TOTAL_ALLOCATIONS; ++id)
            monsters[id] = blank_monster;
        Coord_t compactable{py.pos.y + 3, py.pos.x + 3};
        Coord_t placement{py.pos.y + 2, py.pos.x + 2};
        dg.floor[compactable.y][compactable.x].creature_id = MON_TOTAL_ALLOCATIONS - 1;
        dg.floor[placement.y][placement.x].feature_id = TILE_CORR_FLOOR;
        monsters[MON_TOTAL_ALLOCATIONS - 1].creature_id = (uint16_t) normal_creature_id;
        monsters[MON_TOTAL_ALLOCATIONS - 1].pos = compactable;
        monsters[MON_TOTAL_ALLOCATIONS - 1].distance_from_player = 100;
        next_free_monster_id = MON_TOTAL_ALLOCATIONS;
        uint32_t free_slot_seed = 1;
        for (; free_slot_seed < 10000; ++free_slot_seed) {
            setRandomSeed(free_slot_seed);
            if (randomNumber(3) == 1)
                break;
        }
        CHECK(free_slot_seed < 10000);
        setRandomSeed(free_slot_seed);
        CHECK(monsterPlaceNew(placement, normal_creature_id, false));
        CHECK(next_free_monster_id == MON_TOTAL_ALLOCATIONS);
        dg.floor[placement.y][placement.x].creature_id = 0;

        int balrog_id = MON_MAX_CREATURES - 1;
        for (int id = config::monsters::MON_MIN_INDEX_ID; id < MON_TOTAL_ALLOCATIONS; ++id) {
            monsters[id] = blank_monster;
            monsters[id].creature_id = (uint16_t) balrog_id;
            monsters[id].distance_from_player = 100;
        }
        next_free_monster_id = MON_TOTAL_ALLOCATIONS;
        CHECK(!compactMonsters());
        Coord_t failed_placement{py.pos.y - 1, py.pos.x - 1};
        CHECK(!monsterPlaceNew(failed_placement, balrog_id, false));
        summon_position = py.pos;
        CHECK(!monsterSummon(summon_position, false));

        game.total_winner = false;
        abort_was_caught = 0;
        void (*old_abort_handler)(int) = std::signal(SIGABRT, catchAbort);
        if (setjmp(abort_environment) == 0) {
            monsterPlaceWinning();
            std::signal(SIGABRT, old_abort_handler);
            CHECK(false);
        }
        std::signal(SIGABRT, old_abort_handler);
        CHECK(abort_was_caught != 0);
    } else if (name == "monster-winning-placement") {
        for (int y = 1; y < MAX_HEIGHT - 1; ++y)
            for (int x = 45; x < MAX_WIDTH - 1; ++x)
                dg.floor[y][x].feature_id = TILE_CORR_FLOOR;
        int initial_next_id = next_free_monster_id;
        game.total_winner = true;
        monsterPlaceWinning();
        CHECK(next_free_monster_id == initial_next_id);
        game.total_winner = false;
        int const first_endgame_id = monster_levels[MON_MAX_LEVELS];
        uint16_t const first_endgame_defenses = creatures_list[first_endgame_id].defenses;
        uint16_t const second_endgame_defenses = creatures_list[first_endgame_id + 1].defenses;
        creatures_list[first_endgame_id].defenses &= (uint16_t) ~config::monsters::defense::CD_MAX_HP;
        creatures_list[first_endgame_id + 1].defenses &= (uint16_t) ~config::monsters::defense::CD_MAX_HP;
        setRandomSeed(4);
        monsterPlaceWinning();
        CHECK((creatures_list[monsters[initial_next_id].creature_id].defenses & config::monsters::defense::CD_MAX_HP) == 0u);
        creatures_list[first_endgame_id].defenses = first_endgame_defenses;
        creatures_list[first_endgame_id + 1].defenses = second_endgame_defenses;
        setRandomSeed(42);
        monsterPlaceWinning();
        CHECK(next_free_monster_id == initial_next_id + 2);
        int winning_monster_id = initial_next_id + 1;
        CHECK((creatures_list[monsters[winning_monster_id].creature_id].movement & config::monsters::move::CM_WIN) != 0);
        CHECK(coordDistanceBetween(py.pos, monsters[winning_monster_id].pos) > config::monsters::MON_MAX_SIGHT);

        auto winnerRetryForBlockedTile = [&](bool has_object) {
            uint32_t seed = 1;
            Coord_t blocked{0, 0};
            for (; seed < 10000; ++seed) {
                setRandomSeed(seed);
                blocked.y = randomNumber(dg.height - 2);
                blocked.x = randomNumber(dg.width - 2);
                if (blocked.x >= 45 && coordDistanceBetween(blocked, py.pos) > config::monsters::MON_MAX_SIGHT)
                    break;
            }
            CHECK(seed < 10000);
            dg.floor[blocked.y][blocked.x].feature_id = TILE_CORR_FLOOR;
            dg.floor[blocked.y][blocked.x].creature_id = has_object ? 0 : 1;
            dg.floor[blocked.y][blocked.x].treasure_id = has_object ? 1 : 0;
            setRandomSeed(seed);
            int before = next_free_monster_id;
            monsterPlaceWinning();
            CHECK(next_free_monster_id == before + 1);
            dg.floor[blocked.y][blocked.x].creature_id = 0;
            dg.floor[blocked.y][blocked.x].treasure_id = 0;
        };
        winnerRetryForBlockedTile(false);
        winnerRetryForBlockedTile(true);
    } else if (name == "monster-death-drops") {
        int monster_id = addCombatant(driver, "kobold", 1, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        Coord_t death_position = monsters[monster_id].pos;
        int creature_id = monsters[monster_id].creature_id;
        monsters[monster_id].lit = true;
        creatures_list[creature_id].movement = config::monsters::move::CM_CARRY_OBJ | config::monsters::move::CM_CARRY_GOLD | config::monsters::move::CM_SMALL_OBJ |
                                               config::monsters::move::CM_60_RANDOM | config::monsters::move::CM_90_RANDOM | config::monsters::move::CM_1D2_OBJ |
                                               config::monsters::move::CM_2D2_OBJ | config::monsters::move::CM_4D2_OBJ;
        uint32_t seed = 1;
        for (; seed < 10000; ++seed) {
            setRandomSeed(seed);
            if (randomNumber(100) < 60 && randomNumber(100) < 90)
                break;
        }
        CHECK(seed < 10000);
        setRandomSeed(seed);
        int result = monsterTakeHit(monster_id, 1000);
        CHECK(result == creature_id);
        CHECK(dg.floor[death_position.y][death_position.x].creature_id == 0);
        CHECK(creature_recall[creature_id].kills > 0);
        int dropped_objects = 0;
        int dropped_gold = 0;
        for (int y = death_position.y - 3; y <= death_position.y + 3; ++y)
            for (int x = death_position.x - 3; x <= death_position.x + 3; ++x) {
                uint8_t item_id = dg.floor[y][x].treasure_id;
                if (item_id != 0) {
                    dropped_objects += game.treasure.list[item_id].category_id != TV_GOLD;
                    dropped_gold += game.treasure.list[item_id].category_id == TV_GOLD;
                }
            }
        CHECK(dropped_objects > 0);
        CHECK(dropped_gold > 0);
    } else if (name == "wizard-enter") {
        driver.keys(" n y");
        CHECK(!enterWizardMode());
        CHECK(!game.wizard_mode);
        CHECK(game.noscore == 0);
        CHECK(enterWizardMode());
        CHECK(game.wizard_mode);
        CHECK((game.noscore & 0x2) != 0);
    } else if (name == "wizard-enter-noscore") {
        game.noscore = 1;
        CHECK(enterWizardMode());
        CHECK(game.wizard_mode);
        CHECK(game.noscore == 3);
    } else if (name == "wizard-cure") {
        py.flags.blind = 5;
        py.flags.confused = 5;
        py.flags.poisoned = 5;
        py.flags.afraid = 5;
        py.flags.slow = 3;
        py.flags.image = 3;
        wizardCureAll();
        CHECK(py.flags.blind == 1);
        CHECK(py.flags.confused == 1);
        CHECK(py.flags.poisoned == 1);
        CHECK(py.flags.afraid == 1);
        CHECK(py.flags.slow == 1);
        CHECK(py.flags.image == 1);
    } else if (name == "wizard-jump") {
        game.command_count = 7;
        wizardJumpLevel();
        CHECK(dg.current_level == 7);
        CHECK(dg.generate_new_level);
        CHECK(game.command_count == 0);

        dg.generate_new_level = false;
        game.command_count = 100;
        wizardJumpLevel();
        CHECK(dg.current_level == 0);
        CHECK(dg.generate_new_level);

        dg.current_level = 1;
        dg.generate_new_level = false;
        driver.keys("17\n");
        wizardJumpLevel();
        CHECK(dg.current_level == 17);
        CHECK(dg.generate_new_level);

        dg.generate_new_level = false;
        driver.keys(std::string(1, '\x1b'));
        wizardJumpLevel();
        CHECK(dg.current_level == 17);
        CHECK(!dg.generate_new_level);
        driver.keys("150\n");
        wizardJumpLevel();
        CHECK(dg.current_level == 99);
    } else if (name == "wizard-experience") {
        py.misc.level = PLAYER_MAX_LEVEL;
        game.command_count = 543;
        wizardGainExperience();
        CHECK(py.misc.exp == 543);
        CHECK(game.command_count == 0);
        py.misc.exp = 0;
        wizardGainExperience();
        CHECK(py.misc.exp == 1);
        wizardGainExperience();
        CHECK(py.misc.exp == 2);
    } else if (name == "wizard-character-adjustment-boundaries") {
        driver.keys(wizardCharacterAdjustmentInput({"2", "2", "2", "2", "2", "2", "0", "-1", "-1", "-1", "-2", "-1", "-1", "-1", "-1", "-1"}));
        wizardCharacterAdjustment();
        driver.keys(wizardCharacterAdjustmentInput({"119", "119", "119", "119", "119", "119", "32768", "32768", "0", "201", "19", "201", "201", "201", "201", "999"}));
        wizardCharacterAdjustment();
        driver.keys(wizardCharacterAdjustmentInput({"x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x"}));
        wizardCharacterAdjustment();
    } else if (name == "wizard-character-adjustment") {
        int initial_search = py.misc.chance_in_search;
        int expected_search_column = (int) (std::string("Current=") + std::to_string(initial_search) + "  (0-200) Searching = ").size();
        driver.keys("20\n21\n22\n23\n24\n25\n100\n50\n1000\n60\n7\n80\n90\n95\n96\n70\n++-x");
        wizardCharacterAdjustment();
        CHECK(py.stats.max[PlayerAttr::A_STR] == 20);
        CHECK(py.stats.max[PlayerAttr::A_INT] == 21);
        CHECK(py.stats.max[PlayerAttr::A_WIS] == 22);
        CHECK(py.stats.max[PlayerAttr::A_DEX] == 23);
        CHECK(py.stats.max[PlayerAttr::A_CON] == 24);
        CHECK(py.stats.max[PlayerAttr::A_CHR] == 25);
        CHECK(py.misc.max_hp == 100 && py.misc.current_hp == 100);
        CHECK(py.misc.mana == 50 && py.misc.current_mana == 50);
        CHECK(py.misc.au == 1000);
        // Upstream wizardCharacterAdjustment() compares/assigns prompt column `number`
        // (strlen of the prompt) instead of parsed `new_gold` (60).
        CHECK(py.misc.chance_in_search == expected_search_column);
        CHECK(py.misc.stealth_factor == 7);
        CHECK(py.misc.disarm == 80);
        CHECK(py.misc.saving_throw == 90);
        CHECK(py.misc.bth == 95 && py.misc.bth_with_bows == 96);
        CHECK(py.misc.weight == 70);
    } else if (name.find("wizard-character-adjustment-cancel-") == 0) {
        int cancel_at = std::stoi(name.substr(name.rfind('-') + 1));
        std::string input;
        for (int i = 1; i < cancel_at; ++i)
            input += "20\n";
        input += '\x1b';
        driver.keys(input);
        wizardCharacterAdjustment();
    } else if (name.find("wizard-create-object-cancel-") == 0) {
        static const char *values[] = {"10\n", "x\n", "1\n", "10\n", "1\n", "1\n", "4\n", "1\n", "1\n", "0\n", "0\n", "0\n", "0\n", "100\n", "1\n"};
        int cancel_at = std::stoi(name.substr(name.rfind('-') + 1));
        std::string input = " "; // Dismiss the warning message before entering the first field.
        for (int i = 1; i < cancel_at; ++i)
            input += values[i - 1];
        input += '\x1b';
        driver.keys(input);
        wizardCreateObjects();
    } else if (name == "wizard-command-branches") {
        game.wizard_mode = true;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(1, CTRL_KEY('G')));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(game.last_command == CTRL_KEY('G'));
        driver.keys(std::string(1, CTRL_KEY('B')) + ESCAPE);
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(game.last_command == CTRL_KEY('O'));
        while (driver.terminal.inputReady())
            (void) driver.terminal.read(0);
        driver.keys(std::string(1, CTRL_KEY('E')) + " " + ESCAPE);
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        while (driver.terminal.inputReady())
            (void) driver.terminal.read(0);
        driver.keys(std::string(1, CTRL_KEY('T')));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(game.last_command == CTRL_KEY('T'));
        driver.keys(std::string(1, CTRL_KEY('U')));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(game.last_command == '&');
        driver.keys(std::string(1, CTRL_KEY('H')) + ESCAPE);
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(game.last_command == '\\');
        config::options::use_roguelike_keys = true;
        driver.keys(std::string("\\") + ESCAPE);
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(game.last_command == '\\');
        driver.keys(std::string("%") + ESCAPE);
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(game.last_command == '%');
        driver.keys(std::string("@ ") + ESCAPE);
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(game.last_command == '@');
        driver.keys("~");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(game.last_command == '~');
        CHECK(game.wizard_mode);
        if (driver.terminal.screenText().find("Type '?' or '\\' for help.") == std::string::npos)
            throw std::runtime_error("Unexpected wizard fallback: " + driver.terminal.screenText());
    } else if (name == "wizard-command-dispatch") {
        game.wizard_mode = true;
        py.flags.blind = 5;
        py.misc.level = PLAYER_MAX_LEVEL;
        dg.floor[py.pos.y][py.pos.x].permanent_light = false;
        CHECK(driver.step() == DungeonStep::NeedsInput);

        driver.keys(std::string(1, CTRL_KEY('A')));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.flags.blind == 1);

        py.misc.exp = 0;
        driver.keys("+");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.misc.exp == 1);

        driver.keys(std::string(1, CTRL_KEY('L')));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(dg.floor[py.pos.y][py.pos.x].permanent_light);
        driver.keys(std::string(1, CTRL_KEY('S')));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(driver.terminal.screenText().find("Type '?' or ^H for help.") != std::string::npos);
        driver.keys(std::string(1, CTRL_KEY('I')));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        driver.keys(std::string(1, CTRL_KEY('F')));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        driver.keys("*");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        driver.keys(":");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        driver.keys(std::string(1, CTRL_KEY('D')) + "1\n");
        CHECK(driver.step() == DungeonStep::LevelChanged);
    } else if (name == "wizard-drop-random-items") {
        int before = 0;
        for (int y = 0; y < dg.height; ++y)
            for (int x = 0; x < dg.width; ++x)
                before += dg.floor[y][x].treasure_id != 0;
        game.command_count = 2;
        setRandomSeed(42);
        wizardDropRandomItems();
        int after = 0;
        for (int y = 0; y < dg.height; ++y)
            for (int x = 0; x < dg.width; ++x)
                after += dg.floor[y][x].treasure_id != 0;
        CHECK(after > before);
        CHECK(game.command_count == 0);
        wizardDropRandomItems();
    } else if (name == "wizard-summon-monster") {
        int before = 0;
        for (int y = 0; y < dg.height; ++y)
            for (int x = 0; x < dg.width; ++x)
                before += dg.floor[y][x].creature_id != 0;
        setRandomSeed(42);
        wizardSummonMonster();
        int after = 0;
        for (int y = 0; y < dg.height; ++y)
            for (int x = 0; x < dg.width; ++x)
                after += dg.floor[y][x].creature_id != 0;
        CHECK(after == before + 1);
    } else if (name == "wizard-light") {
        dg.floor[py.pos.y][py.pos.x].permanent_light = false;
        wizardLightUpDungeon();
        CHECK(dg.floor[py.pos.y][py.pos.x].permanent_light);
        wizardLightUpDungeon();
        CHECK(!dg.floor[py.pos.y][py.pos.x].permanent_light);
    } else if (name == "wizard-generate-object") {
        driver.keys("999\n");
        wizardGenerateObject();
        CHECK(driver.terminal.screenText().find("Invalid ID") != std::string::npos);

        driver.keys("10\n");
        setRandomSeed(123);
        wizardGenerateObject();
        bool found_object = false;
        for (int y = py.pos.y - 4; y <= py.pos.y + 4; ++y) {
            for (int x = py.pos.x - 5; x <= py.pos.x + 5; ++x) {
                if (coordInBounds(Coord_t{y, x}) && dg.floor[y][x].treasure_id != 0)
                    found_object = true;
            }
        }
        CHECK(found_object);
    } else if (name == "wizard-generate-object-boundaries") {
        driver.keys("-1\n");
        wizardGenerateObject();
        CHECK(driver.terminal.screenText().find("Invalid ID") != std::string::npos);

        Coord_t original_position = py.pos;
        py.pos = Coord_t{1, 1};
        driver.keys("10\n");
        setRandomSeed(1);
        wizardGenerateObject();
        for (int y = 1; y <= 3; ++y) {
            for (int x = 1; x <= 4; ++x) {
                dg.floor[y][x].feature_id = TILE_CORR_FLOOR;
                dg.floor[y][x].treasure_id = 1;
            }
        }
        driver.keys("10\n");
        setRandomSeed(1);
        wizardGenerateObject();
        py.pos = original_position;
    } else if (name == "wizard-generate-object-cancel" || name == "wizard-generate-object-invalid") {
        driver.keys(name == "wizard-generate-object-cancel" ? std::string(1, '\x1b') : "abc\n");
        wizardGenerateObject();
    } else if (name == "wizard-create-object-allocate" || name == "wizard-create-object-abort") {
        driver.keys(wizardObjectInput(name == "wizard-create-object-allocate" ? 'y' : 'n'));
        wizardCreateObjects();
        int object_id = dg.floor[py.pos.y][py.pos.x].treasure_id;
        if (name == "wizard-create-object-allocate") {
            CHECK(object_id != 0);
            CHECK(game.treasure.list[object_id].id == config::dungeon::objects::OBJ_WIZARD);
            CHECK(game.treasure.list[object_id].cost == 100);
            CHECK(messageContains(driver, "Allocated."));
            driver.keys(wizardObjectInput('y'));
            wizardCreateObjects();
            CHECK(dg.floor[py.pos.y][py.pos.x].treasure_id != 0);
        } else {
            CHECK(object_id == 0);
            CHECK(messageContains(driver, "Aborted."));
        }
    } else if (name == "wizard-create-object-invalid-numbers") {
        driver.keys(wizardObjectInvalidNumbers());
        wizardCreateObjects();
        CHECK(messageContains(driver, "Aborted."));
    } else {
        throw std::runtime_error("Unknown gameplay scenario: " + name);
    }
}
int main(int argc, char **argv) {
    return runTest(argc, argv, test);
}
