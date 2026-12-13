// SPDX-License-Identifier: GPL-3.0-or-later
#include "gameplay_common.h"

TerminalInput AutoQuitTerminal::read(int timeout_ms) {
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

TerminalInput WizardDeclineTerminal::read(int timeout_ms) {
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

void writeScoreFixture(const std::string &path, const std::vector<HighScore_t> &entries) {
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

HighScore_t scoreFixture(int points, const char *died_from, int birth_date) {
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

std::jmp_buf abort_environment;
volatile std::sig_atomic_t abort_was_caught = 0;

void catchAbort(int) {
    abort_was_caught = 1;
    std::longjmp(abort_environment, 1);
}

bool messageContains(const GameDriver &driver, const std::string &text) {
    auto state = driver.snapshot();
    for (const auto &message : state.messages)
        if (message.find(text) != std::string::npos)
            return true;
    return false;
}

int addCombatant(GameDriver &driver, const std::string &kind, int hp, int sleep) {
    Coord_t player = py.pos;
    driver.world.option("random_monsters", 0);
    driver.world.player("max_hp", 20000);
    driver.world.player("hp", 20000);
    driver.world.monster(kind, player.y, player.x + 1, hp, sleep);
    return dg.floor[player.y][player.x + 1].creature_id;
}

void castMonsterSpell(int monster_id, uint32_t spell) {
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

void prepareCombatAction(GameDriver &driver, uint32_t seed, const std::string &key) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(key + "          ");
    CHECK(driver.step() == DungeonStep::TurnCompleted);
}

void prepareBashAction(GameDriver &driver, uint32_t seed) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys("B6          ");
    CHECK(driver.step() == DungeonStep::TurnCompleted);
}

void equipDiggingTool(int item_id, int misc_use) {
    Inventory_t &tool = py.inventory[PlayerEquipment::Wield];
    inventoryItemCopyTo(item_id, tool);
    tool.misc_use = (int16_t) misc_use;
    py.pack.weight += tool.weight;
    ++py.equipment_count;
}

void equipWornItem(PlayerEquipment slot, int item_id) {
    Inventory_t &armor = py.inventory[slot];
    inventoryItemCopyTo(item_id, armor);
    py.pack.weight += armor.weight;
    ++py.equipment_count;
}

PlayerEquipment scrollArmorSlot(const std::string &name) {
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

int scrollArmorItem(PlayerEquipment slot) {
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

uint32_t seedForRandomOne(int bound, bool choose_one) {
    for (uint32_t seed = 1; seed < 10000; ++seed) {
        setRandomSeed(seed);
        if ((randomNumber(bound) == 1) == choose_one)
            return seed;
    }
    throw std::runtime_error("Could not find deterministic random seed");
}

std::string wizardObjectInput(char confirmation) {
    return std::string(" 10\nx\n1\n10\n1\n1\n4\n1\n1\n0\n0\n0\n80000001\n100\n1\n") + confirmation + "  ";
}

std::string wizardObjectInvalidNumbers() {
    return " x\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\n0\nx\nx\nn  ";
}

std::string wizardCharacterAdjustmentInput(const std::vector<std::string> &values) {
    std::string input;
    for (const auto &value : values)
        input += value + "\n";
    input += ESCAPE;
    return input;
}

int makeTestDirectory(const char *path) {
#ifdef _WIN32
    return _mkdir(path);
#else
    return mkdir(path, 0700);
#endif
}

int removeTestDirectory(const char *path) {
#ifdef _WIN32
    return _rmdir(path);
#else
    return rmdir(path);
#endif
}

void prepareMageSpell(GameDriver &driver, int book_id, int spell_id, int level) {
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

void prepareTunnelAction(GameDriver &driver, uint32_t seed, char direction, DungeonStep expected) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(std::string("T") + direction + "          ");
    CHECK(driver.step() == expected);
}

void clearRunningTestArea(Coord_t center) {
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

void prepareEatAction(GameDriver &driver, uint32_t seed, const std::string &keys, DungeonStep expected) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

void prepareQuaffAction(GameDriver &driver, uint32_t seed, const std::string &keys, DungeonStep expected) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

void prepareStaffAction(GameDriver &driver, uint32_t seed, const std::string &keys, DungeonStep expected) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

void prepareWandAction(GameDriver &driver, uint32_t seed, const std::string &keys, DungeonStep expected) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

void prepareScrollAction(GameDriver &driver, uint32_t seed, const std::string &keys, DungeonStep expected) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

void preparePrayerAction(GameDriver &driver, uint32_t seed, const std::string &keys, DungeonStep expected) {
    driver.enableInvariantChecks();
    CHECK(driver.step() == DungeonStep::NeedsInput);
    setRandomSeed(seed);
    driver.keys(keys);
    CHECK(driver.step() == expected);
}

int prayerChoiceForScenario(const std::string &name) {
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
