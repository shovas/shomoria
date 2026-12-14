// SPDX-License-Identifier: GPL-3.0-or-later
#include "headers.h"
#include "input.h"
#include "terminal.h"
#include "check.h"
#include "version.h"
#include <climits>
#include <ctime>
#ifndef _WIN32
#include <fcntl.h>
#include <pwd.h>
#include <sched.h>
#include <sys/mount.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
extern "C" void __lsan_disable(void) __attribute__((weak));
#endif

static void test(const std::string &name) {
    if (name == "rng") {
        setRandomSeed(0);
        CHECK(getRandomSeed() == 1);
        CHECK(rnd() == 16807);
        CHECK(rnd() == 282475249);
        setRandomSeed(0);
        for (int i = 0; i < 10000; ++i)
            rnd();
        CHECK(getRandomSeed() == 1043618065);
        for (uint32_t seed : {0u, 1u, 2147483646u, 2147483647u, UINT32_MAX}) {
            setRandomSeed(seed);
            for (int i = 0; i < 100; ++i)
                CHECK(rnd() > 0 && getRandomSeed() < 2147483647u);
        }
        setRandomSeed(1234);
        int32_t first = rnd();
        setRandomSeed(1234);
        CHECK(rnd() == first);
    } else if (name == "dice") {
        setRandomSeed(42);
        CHECK(diceRoll(Dice_t{0, 6}) == 0);
        CHECK(diceRoll(Dice_t{3, 1}) == 3);
        CHECK(maxDiceRoll(Dice_t{2, 6}) == 12);
        for (int i = 0; i < 1000; ++i) {
            int roll = diceRoll(Dice_t{2, 6});
            CHECK(roll >= 2 && roll <= 12);
        }
    } else if (name == "bits") {
        uint32_t flag = 0x80000005u;
        CHECK(getAndClearFirstBit(flag) == 0);
        CHECK(flag == 0x80000004u);
        CHECK(getAndClearFirstBit(flag) == 2);
        CHECK(getAndClearFirstBit(flag) == 31);
        CHECK(getAndClearFirstBit(flag) == -1);
        CHECK(flag == 0);
    } else if (name == "numbers") {
        int value = 17;
        CHECK(stringToNumber("2147483647", value) && value == INT_MAX);
        CHECK(stringToNumber("-2147483648", value) && value == INT_MIN);
        CHECK(stringToNumber("0", value) && value == 0);
        CHECK(!stringToNumber("2147483648", value));
        CHECK(!stringToNumber("-2147483649", value));
        CHECK(!stringToNumber("4294967297", value));
        CHECK(!stringToNumber("999999999999999999999999999999", value));
        CHECK(!stringToNumber("-999999999999999999999999999999", value));
        CHECK(!stringToNumber("", value));
        for (auto text : {"12x", "1.5", "--2"})
            CHECK(!stringToNumber(text, value));
        CHECK(value == 0);
    } else if (name == "strings") {
        vtype_t text = "damage: VALUE hp";
        insertNumberIntoString(text, "VALUE", 12, true);
        CHECK(std::string(text) == "damage: +12 hp");
        vtype_t partial_number = "abx abc!";
        insertNumberIntoString(partial_number, "abc", 4, true);
        CHECK(std::string(partial_number) == "abx +4!");
        vtype_t absent_number = "no placeholder";
        insertNumberIntoString(absent_number, "missing", 8, true);
        CHECK(std::string(absent_number) == "no placeholder");
        vtype_t negative_number = "value=VALUE";
        insertNumberIntoString(negative_number, "VALUE", -5, true);
        CHECK(std::string(negative_number) == "value=-5");
        insertStringIntoString(text, "hp", "hit points");
        CHECK(std::string(text) == "damage: +12 hit points");
        insertStringIntoString(text, "missing", "ignored");
        CHECK(std::string(text) == "damage: +12 hit points");
        for (char ch : std::string("aEiOu"))
            CHECK(isVowel(ch));
        for (char ch : std::string("xyz0"))
            CHECK(!isVowel(ch));
    } else if (name == "keypad") {
        const char *sequences[] = {"[1;2F", "[4;2~", "[1;2B", "[6;2~", "[1;2D", "[1;2C", "[1;2H", "[1;2~", "[7;2~", "[8;2~", "[1;2A", "[5;2~"};
        int directions[] = {1, 1, 2, 3, 4, 6, 7, 7, 7, 1, 8, 9};
        const char *commands = " BJNH LYKU";
        for (int i = 0; i < 12; ++i) {
            char command = 0;
            for (size_t length = 0; length < strlen(sequences[i]); ++length) {
                CHECK(decodeShiftKeypad(sequences[i], length, command) == EscapeSequenceStatus::Incomplete);
                CHECK(command == 0);
            }
            CHECK(decodeShiftKeypad(sequences[i], strlen(sequences[i]), command) == EscapeSequenceStatus::Complete);
            CHECK((unsigned char) command == KEYPAD_RUN_BASE + directions[i]);
            for (bool rogue : {false, true})
                CHECK(normalizeCommandInput(command, rogue) == commands[directions[i]]);
        }
        for (auto text : {"x", "[A", "[1;5A", "[1;2Ax", "[999999999999999999"}) {
            char command = 0;
            CHECK(decodeShiftKeypad(text, strlen(text), command) == EscapeSequenceStatus::Unrecognized);
            CHECK(command == 0);
        }
        CHECK(normalizeCommandInput('8', false) == 'k');
        CHECK(normalizeCommandInput('k', true) == 'k');
        CHECK(normalizeCommandInput('B', false) == 'f');
        CHECK(normalizeCommandInput('B', true) == 'B');
        CHECK(normalizeCommandInput(ESCAPE, true) == ESCAPE);

        struct CommandMapping {
            char input;
            char expected;
        };
        const CommandMapping translations[] = {
            {CTRL_KEY('K'), 'Q'},
            {CTRL_KEY('J'), '+'},
            {CTRL_KEY('M'), '+'},
            {'1', 'b'},
            {'2', 'j'},
            {'3', 'n'},
            {'4', 'h'},
            {'5', '.'},
            {'6', 'l'},
            {'7', 'y'},
            {'9', 'u'},
            {'B', 'f'},
            {'L', 'W'},
            {'S', '#'},
            {'a', 'z'},
            {'b', 'P'},
            {'f', 't'},
            {'h', '?'},
            {'j', 'S'},
            {'l', 'x'},
            {'t', 'T'},
            {'u', 'Z'},
            {'x', 'X'},
            {CTRL_KEY('B'), CTRL_KEY('O')},
            {CTRL_KEY('H'), '\\'},
            {CTRL_KEY('L'), '*'},
            {CTRL_KEY('U'), '&'},
        };
        for (const auto &mapping : translations)
            CHECK(normalizeCommandInput(mapping.input, false) == mapping.expected);

        const char unchanged[] = {CTRL_KEY('P'), CTRL_KEY('W'), CTRL_KEY('X'), CTRL_KEY('V'), ' ',           '!',           '$',           '/', '<', '>', '-', '=',
                                  '{',           '?',           'A',           'C',           'D',           'E',           'F',           'G', 'M', 'R', 'V', 'c',
                                  'd',           'e',           'i',           'm',           'o',           'p',           'q',           'r', 's', 'v', 'w', CTRL_KEY('A'),
                                  CTRL_KEY('D'), CTRL_KEY('I'), ':',           CTRL_KEY('T'), CTRL_KEY('E'), CTRL_KEY('F'), CTRL_KEY('G'), '@', '+'};
        for (char command : unchanged)
            CHECK(normalizeCommandInput(command, false) == command);
        CHECK(normalizeCommandInput('0', false) == '~');
    } else if (name == "geometry") {
        dg.height = 22;
        dg.width = 66;
        CHECK(coordInBounds(Coord_t{1, 1}));
        CHECK(!coordInBounds(Coord_t{0, 1}));
        CHECK(!coordInBounds(Coord_t{21, 65}));
        CHECK(coordDistanceBetween(Coord_t{2, 3}, Coord_t{2, 3}) == 0);
        CHECK(coordDistanceBetween(Coord_t{2, 3}, Coord_t{6, 7}) == 6);
        const int ys[] = {0, 1, 1, 1, 0, 0, 0, -1, -1, -1};
        const int xs[] = {0, -1, 0, 1, -1, 0, 1, -1, 0, 1};
        for (int direction = 1; direction <= 9; ++direction) {
            Coord_t coord{10, 30};
            CHECK(playerMovePosition(direction, coord));
            CHECK(coord.y == 10 + ys[direction] && coord.x == 30 + xs[direction]);
        }
        Coord_t coord{0, 0};
        CHECK(!playerMovePosition(7, coord));
        CHECK(coord.y == 0 && coord.x == 0);
    } else if (name == "visibility") {
        for (auto &row : dg.floor)
            for (auto &tile : row)
                tile.feature_id = TILE_CORR_FLOOR;
        CHECK(los(Coord_t{5, 5}, Coord_t{5, 10}));
        dg.floor[5][7].feature_id = TILE_GRANITE_WALL;
        CHECK(!los(Coord_t{5, 5}, Coord_t{5, 10}));
        CHECK(!los(Coord_t{5, 10}, Coord_t{5, 5}));
        CHECK(los(Coord_t{5, 5}, Coord_t{5, 7})); // Endpoint walls remain visible.
        CHECK(los(Coord_t{5, 5}, Coord_t{6, 6}));
        for (int delta_y = -20; delta_y <= 20; ++delta_y) {
            for (int delta_x = -20; delta_x <= 20; ++delta_x) {
                if (delta_y != 0 || delta_x != 0)
                    CHECK(los(Coord_t{30, 30}, Coord_t{30 + delta_y, 30 + delta_x}));
            }
        }
    } else if (name == "scores") {
        FILE *file = tmpfile();
        CHECK(file != nullptr);
        setFileptr(file);
        HighScore_t expected{};
        expected.points = 123456;
        expected.birth_date = 1700000000;
        expected.uid = 42;
        expected.mhp = 100;
        expected.chp = -5;
        expected.dungeon_depth = 20;
        expected.level = 15;
        expected.deepest_dungeon_depth = 22;
        expected.gender = 1;
        expected.race = 2;
        expected.character_class = 3;
        strcpy(expected.name, "Test Hero");
        strcpy(expected.died_from, "a test monster");
        saveHighScore(expected);
        saveHighScore(expected); // Verify chained record encoding.
        rewind(file);
        for (int i = 0; i < 2; ++i) {
            HighScore_t actual{};
            readHighScore(actual);
            CHECK(actual.points == expected.points && actual.birth_date == expected.birth_date);
            CHECK(actual.uid == 42 && actual.mhp == 100 && actual.chp == -5);
            CHECK(actual.dungeon_depth == 20 && actual.level == 15 && actual.deepest_dungeon_depth == 22);
            CHECK(actual.gender == 1 && actual.race == 2 && actual.character_class == 3);
            CHECK(strcmp(actual.name, expected.name) == 0 && strcmp(actual.died_from, expected.died_from) == 0);
        }
        fclose(file);
        setFileptr(nullptr);
    } else if (name == "clock") {
        std::time_t const before = std::time(nullptr);
        uint32_t const now = getCurrentUnixTime();
        std::time_t const after = std::time(nullptr);
        CHECK(now >= static_cast<uint32_t>(before));
        CHECK(now <= static_cast<uint32_t>(after));
    } else if (name == "game-core") {
        CHECK(validGameVersion(5, 2, 2));
        CHECK(validGameVersion(5, 7, 255));
        CHECK(!validGameVersion(4, 7, 255));
        CHECK(!validGameVersion(5, 1, 255));
        CHECK(!validGameVersion(5, 2, 1));
        CHECK(!validGameVersion(5, 8, 0));
        CHECK(isCurrentGameVersion(CURRENT_VERSION_MAJOR, CURRENT_VERSION_MINOR, CURRENT_VERSION_PATCH));
        CHECK(!isCurrentGameVersion(static_cast<uint8_t>(CURRENT_VERSION_MAJOR + 1), CURRENT_VERSION_MINOR, CURRENT_VERSION_PATCH));
        CHECK(!isCurrentGameVersion(CURRENT_VERSION_MAJOR, static_cast<uint8_t>(CURRENT_VERSION_MINOR + 1), CURRENT_VERSION_PATCH));
        CHECK(!isCurrentGameVersion(CURRENT_VERSION_MAJOR, CURRENT_VERSION_MINOR, static_cast<uint8_t>(CURRENT_VERSION_PATCH + 1)));
        CHECK(!isCurrentGameVersion(5, 2, 2));

        setRandomSeed(12345);
        uint32_t original_seed = getRandomSeed();
        seedSet(67890);
        CHECK(getRandomSeed() == 67891);
        CHECK(randomNumber(100) >= 1 && randomNumber(100) <= 100);
        seedResetToOldSeed();
        // Upstream seedResetToOldSeed() calls setRandomSeed(old_seed), which
        // applies (seed % (RNG_M - 1)) + 1.
        CHECK(getRandomSeed() == original_seed + 1);

        seedsInitialize(123);
        CHECK(game.magic_seed == 123 && game.town_seed == 8885);
        CHECK(randomNumber(17) >= 1 && randomNumber(17) <= 17);
        seedsInitialize(0);
        CHECK(game.magic_seed != 0 && game.town_seed == game.magic_seed + 8762);
        for (int i = 0; i < 100; ++i) {
            int direction = getRandomDirection();
            CHECK(direction >= 1 && direction <= 9 && direction != 5);
            int sample = randomNumberNormalDistribution(50, 10);
            CHECK(sample >= 0 && sample <= 100);
        }
        bool positive_outlier = false;
        bool negative_outlier = false;
        for (uint32_t seed = 1; seed <= 2000000 && !(positive_outlier && negative_outlier); ++seed) {
            setRandomSeed(seed);
            if (randomNumber(SHRT_MAX) != SHRT_MAX)
                continue;
            setRandomSeed(seed);
            int sample = randomNumberNormalDistribution(50, 10);
            positive_outlier = positive_outlier || sample > 50;
            negative_outlier = negative_outlier || sample < 50;
        }
        CHECK(positive_outlier && negative_outlier);
#ifndef _WIN32
    } else if (name == "paths") {
        char expanded[1024] = {};
        CHECK(tilde("relative/path", expanded));
        CHECK(strcmp(expanded, "relative/path") == 0);
        CHECK(!tilde(nullptr, expanded));
        CHECK(!tilde("~umoria-user-that-does-not-exist-12345/path", expanded));
        CHECK(tilde("~/path", expanded));
        CHECK(expanded[0] == '/');
        CHECK(tfopen(nullptr, "r") == nullptr);
        CHECK(topen(nullptr, O_RDONLY, 0) == -1);
        CHECK(tfopen("relative/path", "r") == nullptr);
        CHECK(topen("relative/path", O_RDONLY, 0) == -1);
        CHECK(tfopen("~/umoria-path-test-does-not-exist", "r") == nullptr);
        CHECK(topen("~/umoria-path-test-does-not-exist", O_RDONLY, 0) == -1);
        char player_name[PLAYER_NAME_SIZE] = {};
        getDefaultPlayerName(player_name);
        CHECK(player_name[0] != '\0');

        struct passwd *current_user = getpwuid(getuid());
        CHECK(current_user != nullptr);
        std::string explicit_user_path = std::string("~") + current_user->pw_name + "/path";
        CHECK(tilde(explicit_user_path.c_str(), expanded));
        CHECK(strcmp(expanded, (std::string(current_user->pw_dir) + "/path").c_str()) == 0);
        CHECK(tilde("~/path", expanded));
        CHECK(expanded[0] == '/' && std::string(expanded).rfind("/path") == std::strlen(expanded) - 5);

        std::string long_username_path = "~" + std::string(200, 'a') + "/path";
        CHECK(!tilde(long_username_path.c_str(), expanded));
        CHECK(checkFilePermissions());
#endif
    } else if (name == "player-magic") {
        Inventory_t item{};
        item.category_id = TV_SWORD;
        item.flags = config::treasure::flags::TR_SLAY_DRAGON;
        creatures_list[1].defenses = 0;
        CHECK(itemMagicAbilityDamage(item, 10, 1) == 10);

        const uint32_t defenses[] = {config::monsters::defense::CD_DRAGON, config::monsters::defense::CD_UNDEAD, config::monsters::defense::CD_ANIMAL,
                                     config::monsters::defense::CD_EVIL,   config::monsters::defense::CD_FROST,  config::monsters::defense::CD_FIRE};
        const uint32_t effects[] = {config::treasure::flags::TR_SLAY_DRAGON, config::treasure::flags::TR_SLAY_UNDEAD, config::treasure::flags::TR_SLAY_ANIMAL,
                                    config::treasure::flags::TR_SLAY_EVIL,   config::treasure::flags::TR_FROST_BRAND, config::treasure::flags::TR_FLAME_TONGUE};
        const int damage[] = {40, 30, 20, 20, 15, 15};
        for (size_t i = 0; i < 6; ++i) {
            creatures_list[1].defenses = defenses[i];
            creature_recall[1] = Recall_t{};
            item.flags = effects[i];
            CHECK(itemMagicAbilityDamage(item, 10, 1) == damage[i]);
            CHECK((creature_recall[1].defenses & defenses[i]) != 0u);
        }

        for (size_t i = 0; i < 6; ++i) {
            creatures_list[1].defenses = defenses[i];
            item.flags = effects[(i + 1) % 6];
            CHECK(itemMagicAbilityDamage(item, 10, 1) == 10);
        }

        creatures_list[1].defenses = config::monsters::defense::CD_DRAGON;
        item.flags = config::treasure::flags::TR_SEE_INVIS;
        CHECK(itemMagicAbilityDamage(item, 10, 1) == 10);
        item.flags = config::treasure::flags::TR_SLAY_DRAGON;
        item.category_id = TV_NOTHING;
        CHECK(itemMagicAbilityDamage(item, 10, 1) == 10);
        item.category_id = TV_SLING_AMMO;
        CHECK(itemMagicAbilityDamage(item, 10, 1) == 40);
        item.category_id = TV_FLASK;
        CHECK(itemMagicAbilityDamage(item, 10, 1) == 40);

        item.flags = config::treasure::flags::TR_SLAY_DRAGON;
        creatures_list[1].defenses = config::monsters::defense::CD_DRAGON;
        item.category_id = TV_FOOD;
        CHECK(itemMagicAbilityDamage(item, 10, 1) == 10);
    } else if (name == "player-stat-tables") {
        playerInitializeBaseExperienceLevels();
        CHECK(py.base_exp_levels[0] == 10 && py.base_exp_levels[PLAYER_MAX_LEVEL - 1] == 10000000);

        const int wisdom_intelligence_values[] = {3, 8, 15, 18, 68, 88, 108, 118};
        const int wisdom_intelligence_expected[] = {0, 1, 2, 3, 4, 5, 6, 7};
        for (size_t i = 0; i < sizeof(wisdom_intelligence_values) / sizeof(wisdom_intelligence_values[0]); ++i) {
            py.stats.used[PlayerAttr::A_INT] = (uint8_t) wisdom_intelligence_values[i];
            CHECK(playerStatAdjustmentWisdomIntelligence(PlayerAttr::A_INT) == wisdom_intelligence_expected[i]);
        }

        const int charisma_values[] = {0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 68, 88, 108, 118};
        const int charisma_expected[] = {100, 130, 125, 122, 120, 118, 116, 114, 112, 110, 108, 106, 104, 103, 102, 101, 100, 98, 96, 94, 92, 90};
        for (size_t i = 0; i < sizeof(charisma_values) / sizeof(charisma_values[0]); ++i) {
            py.stats.used[PlayerAttr::A_CHR] = (uint8_t) charisma_values[i];
            CHECK(playerStatAdjustmentCharisma() == charisma_expected[i]);
        }

        const int constitution_values[] = {3, 6, 7, 16, 17, 18, 93, 94, 116, 117};
        const int constitution_expected[] = {-4, -1, 0, 0, 1, 2, 2, 3, 3, 4};
        py.misc.level = 1;
        py.base_hp_levels[0] = 1;
        for (size_t i = 0; i < sizeof(constitution_values) / sizeof(constitution_values[0]); ++i) {
            py.stats.used[PlayerAttr::A_CON] = (uint8_t) constitution_values[i];
            CHECK(playerStatAdjustmentConstitution() == constitution_expected[i]);
        }

        for (int dexterity = 0; dexterity <= 118; ++dexterity) {
            py.stats.used[PlayerAttr::A_DEX] = (uint8_t) dexterity;
            int16_t armor = playerArmorClassAdjustment();
            int16_t disarm = playerDisarmAdjustment();
            int16_t hit = playerToHitAdjustment();
            CHECK(armor >= -4 && armor <= 5);
            CHECK(disarm >= -8 && disarm <= 8);
            CHECK(hit >= -6 && hit <= 9);
        }
        for (int strength = 0; strength <= 118; ++strength) {
            py.stats.used[PlayerAttr::A_STR] = (uint8_t) strength;
            CHECK(playerDamageAdjustment() >= -2 && playerDamageAdjustment() <= 6);
            CHECK(playerToHitAdjustment() >= -6 && playerToHitAdjustment() <= 9);
        }

        int weight_to_hit = 0;
        py.stats.used[PlayerAttr::A_STR] = 3;
        CHECK(playerAttackBlows(100, weight_to_hit) == 1 && weight_to_hit == -55);
        py.stats.used[PlayerAttr::A_STR] = 118;
        for (int dexterity = 0; dexterity <= 118; ++dexterity) {
            py.stats.used[PlayerAttr::A_DEX] = (uint8_t) dexterity;
            CHECK(playerAttackBlows(10, weight_to_hit) > 0 && weight_to_hit == 0);
        }
        for (int strength = 0; strength <= 118; ++strength) {
            py.stats.used[PlayerAttr::A_STR] = (uint8_t) strength;
            py.stats.used[PlayerAttr::A_DEX] = 118;
            (void) playerAttackBlows(10, weight_to_hit);
        }

        const uint8_t stat_values[] = {17, 30, 110, 40, 20, 10, 3};
        const int stat_changes[] = {1, 1, 1, -1, -1, -1, -1};
        const uint8_t stat_expected[] = {18, 40, 118, 30, 18, 9, 3};
        for (size_t i = 0; i < sizeof(stat_values); ++i) {
            py.stats.current[PlayerAttr::A_CHR] = stat_values[i];
            py.stats.modified[PlayerAttr::A_CHR] = 0;
            playerStatBoost(PlayerAttr::A_CHR, stat_changes[i]);
            CHECK(py.stats.used[PlayerAttr::A_CHR] == stat_expected[i]);
        }

        py.misc.level = 10;
        py.base_hp_levels[9] = 1;
        py.stats.used[PlayerAttr::A_CON] = 3;
        py.misc.max_hp = 0;
        py.misc.level = 1;
        py.base_hp_levels[0] = 1;
        playerCalculateHitPoints();
        CHECK(py.misc.max_hp == 0);
        py.misc.level = 10;
        py.misc.max_hp = 1;
        py.misc.current_hp = 1;
        py.flags.status = 0;
        playerCalculateHitPoints();
        CHECK(py.misc.max_hp == 11);
        py.flags.status = config::player::status::PY_HERO | config::player::status::PY_SHERO;
        playerCalculateHitPoints();
        CHECK(py.misc.max_hp == 41);
        CHECK((py.flags.status & config::player::status::PY_HP) != 0u);
    } else if (name == "inventory-core") {
        Inventory_t source{};
        inventoryItemCopyTo(0, source);
        CHECK(source.id == 0 && source.category_id == game_objects[0].category_id);

        Inventory_t stack{};
        stack.category_id = TV_ARROW;
        stack.sub_category_id = ITEM_SINGLE_STACK_MIN;
        stack.items_count = 3;
        stack.weight = 4;
        CHECK(inventoryItemSingleStackable(stack) && inventoryItemStackable(stack));
        Inventory_t copy{};
        inventoryTakeOneItem(&copy, &stack);
        CHECK(copy.items_count == 1 && copy.category_id == TV_ARROW);
        stack.sub_category_id = ITEM_SINGLE_STACK_MIN - 1;
        CHECK(!inventoryItemSingleStackable(stack) && !inventoryItemStackable(stack));

        Inventory_t cursed{};
        cursed.flags = config::treasure::flags::TR_CURSED;
        CHECK(inventoryItemIsCursed(cursed));
        inventoryItemRemoveCurse(cursed);
        CHECK(!inventoryItemIsCursed(cursed));

        Inventory_t equipment{};
        for (int i = PlayerEquipment::Wield; i < PlayerEquipment::Light; ++i)
            py.inventory[i].flags = (uint32_t) (1u << (i - PlayerEquipment::Wield));
        CHECK(inventoryCollectAllItemFlags() == 0x3FFu);

        py.pack.unique_items = 4;
        const uint8_t categories[] = {TV_FOOD, TV_FOOD, TV_POTION1, TV_SCROLL1};
        for (int i = 0; i < py.pack.unique_items; ++i)
            py.inventory[i].category_id = categories[i];
        int first = -1;
        int last = -1;
        CHECK(inventoryFindRange(TV_FOOD, TV_FOOD, first, last) && first == 0 && last == 1);
        CHECK(inventoryFindRange(TV_POTION1, TV_POTION1, first, last) && first == 2 && last == 2);
        CHECK(!inventoryFindRange(TV_RING, TV_RING, first, last) && first == -1 && last == -1);
        CHECK(setNull(&equipment) == false);
        Inventory_t sample{};
        sample.category_id = TV_POTION1;
        CHECK(setFrostDestroyableItems(&sample));
        CHECK(!setFrostDestroyableItems(&equipment));
        sample.category_id = TV_WAND;
        CHECK(setLightningDestroyableItems(&sample));
        sample.category_id = TV_ARROW;
        CHECK(setAcidDestroyableItems(&sample) && setFireDestroyableItems(&sample));
        sample.flags = config::treasure::flags::TR_RES_ACID | config::treasure::flags::TR_RES_FIRE;
        CHECK(!setAcidDestroyableItems(&sample) && !setFireDestroyableItems(&sample));
        sample.flags = 0;
        CHECK(setFireDestroyableItems(&sample));
        sample.category_id = TV_STAFF;
        CHECK(setAcidDestroyableItems(&sample));
        const uint8_t direct_fire_categories[] = {TV_STAFF, TV_SCROLL1, TV_SCROLL2, TV_POTION1, TV_POTION2, TV_FLASK, TV_FOOD, TV_OPEN_DOOR, TV_CLOSED_DOOR};
        for (uint8_t category : direct_fire_categories) {
            sample.category_id = category;
            CHECK(setFireDestroyableItems(&sample));
        }
        sample.category_id = TV_NOTHING;
        CHECK(!setAcidDestroyableItems(&sample) && !setFireDestroyableItems(&sample));

        py.pack.unique_items = 1;
        py.pack.weight = 8;
        py.inventory[0] = stack;
        py.inventory[0].items_count = 2;
        py.inventory[0].sub_category_id = ITEM_SINGLE_STACK_MIN;
        inventoryDestroyItem(0);
        CHECK(py.inventory[0].items_count == 1 && py.pack.weight == 4);
        inventoryDestroyItem(0);
        CHECK(py.pack.unique_items == 0 && py.pack.weight == 0);

        py.pack.unique_items = 0;
        Inventory_t carried{};
        carried.category_id = TV_SWORD;
        carried.sub_category_id = 1;
        carried.items_count = 1;
        carried.weight = 10;
        CHECK(inventoryCanCarryItemCount(carried));
        CHECK(inventoryCarryItem(carried) == 0);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].category_id == TV_SWORD);

        py.pack.unique_items = PlayerEquipment::Wield;
        for (int i = 0; i < py.pack.unique_items; ++i)
            py.inventory[i] = Inventory_t{};
        py.inventory[0].category_id = carried.category_id = TV_ARROW;
        py.inventory[0].sub_category_id = carried.sub_category_id = ITEM_SINGLE_STACK_MIN;
        py.inventory[0].items_count = 2;
        carried.items_count = 1;
        CHECK(inventoryCanCarryItemCount(carried));
        CHECK(inventoryCarryItem(carried) == 0);
        CHECK(py.inventory[0].items_count == 3);
        carried.items_count = UINT8_MAX;
        CHECK(!inventoryCanCarryItemCount(carried));
        CHECK(!executeDisenchantAttack());
    } else if (name == "game-run-tables") {
        initializeDungeonAllocationTables();
        for (int level = 1; level <= MON_MAX_LEVELS; ++level)
            CHECK(monster_levels[level] >= monster_levels[level - 1]);
        for (int level = 1; level <= TREASURE_MAX_LEVELS; ++level)
            CHECK(treasure_levels[level] >= treasure_levels[level - 1]);
        for (int i = 1; i < MAX_DUNGEON_OBJECTS; ++i) {
            CHECK(sorted_objects[i] >= 0 && sorted_objects[i] < MAX_DUNGEON_OBJECTS);
            CHECK(game_objects[sorted_objects[i - 1]].depth_first_found <= game_objects[sorted_objects[i]].depth_first_found);
        }
    } else if (name == "data-tables") {
        auto is_printable_sprite = [](int ch) { return ch > 32 && ch < 127; };

        for (int i = 0; i < MON_MAX_CREATURES; ++i) {
            const auto &creature = creatures_list[i];
            CHECK(creature.name != nullptr && std::strlen(creature.name) > 0);
            CHECK(is_printable_sprite(creature.sprite));
            if (i < MON_MAX_CREATURES - config::monsters::MON_ENDGAME_MONSTERS) {
                CHECK(creature.level <= MON_MAX_LEVELS);
                CHECK((creature.movement & config::monsters::move::CM_WIN) == 0u);
            } else if (i == MON_MAX_CREATURES - 1) {
                CHECK((creature.movement & config::monsters::move::CM_WIN) != 0u);
            } else {
                CHECK((creature.movement & config::monsters::move::CM_WIN) == 0u);
            }
            CHECK(creature.speed >= 9 && creature.speed <= 20);
            CHECK(creature.hit_die.dice <= 200 && creature.hit_die.sides <= 120);
            CHECK(creature.area_affect_radius <= 40);
            bool terminated = false;
            for (uint8_t attack_id : creature.damage) {
                if (terminated)
                    CHECK(attack_id == 0);
                else if (attack_id == 0)
                    terminated = true;
                else
                    CHECK(attack_id < MON_ATTACK_TYPES);
            }
        }

        for (int i = 0; i < MON_ATTACK_TYPES; ++i) {
            const auto &attack = monster_attacks[i];
            CHECK(attack.description_id <= 19);
            CHECK(attack.type_id <= 24);
            CHECK(attack.dice.dice <= 100 && attack.dice.sides <= 100);
        }

        for (int i = 0; i < MAX_OBJECTS_IN_GAME; ++i) {
            const auto &item = game_objects[i];
            CHECK(item.name != nullptr);
            CHECK(item.category_id <= 110);
            CHECK(item.cost >= 0);
            if (item.sprite != 0 && item.sprite != ' ')
                CHECK(is_printable_sprite(item.sprite));
            if (i < MAX_DUNGEON_OBJECTS) {
                CHECK(item.category_id >= 1);
                CHECK(std::strlen(item.name) > 0);
                CHECK(item.depth_first_found <= TREASURE_MAX_LEVELS);
            }
        }

        CHECK(game_objects[config::dungeon::objects::OBJ_OPEN_DOOR].category_id == TV_OPEN_DOOR);
        CHECK(game_objects[config::dungeon::objects::OBJ_CLOSED_DOOR].category_id == TV_CLOSED_DOOR);
        CHECK(game_objects[config::dungeon::objects::OBJ_SECRET_DOOR].category_id == TV_SECRET_DOOR);
        CHECK(game_objects[config::dungeon::objects::OBJ_UP_STAIR].category_id == TV_UP_STAIR);
        CHECK(game_objects[config::dungeon::objects::OBJ_DOWN_STAIR].category_id == TV_DOWN_STAIR);
        CHECK(game_objects[config::dungeon::objects::OBJ_STORE_DOOR].category_id == TV_STORE_DOOR);
        CHECK(game_objects[config::dungeon::objects::OBJ_RUBBLE].category_id == TV_RUBBLE);
        CHECK(game_objects[config::dungeon::objects::OBJ_NOTHING].category_id == TV_NOTHING);

        for (int store_id = 0; store_id < MAX_STORES; ++store_id) {
            for (int choice = 0; choice < STORE_MAX_ITEM_TYPES; ++choice) {
                int id = store_choices[store_id][choice];
                CHECK(id >= 0 && id < MAX_OBJECTS_IN_GAME);
                CHECK(game_objects[id].category_id >= 1 && game_objects[id].category_id <= 99);
            }
        }
        for (int i = 0; i < MAX_OWNERS; ++i) {
            CHECK(store_owners[i].name != nullptr && std::strlen(store_owners[i].name) > 0);
            CHECK(store_owners[i].max_cost > 0);
            CHECK(store_owners[i].min_inflate <= store_owners[i].max_inflate);
        }
        for (const auto &provisions : class_base_provisions) {
            for (int id : provisions) {
                CHECK(id >= 0 && id < MAX_OBJECTS_IN_GAME);
                CHECK(game_objects[id].category_id >= 1 && game_objects[id].category_id <= 99);
            }
        }
        for (const char *spell_name : spell_names)
            CHECK(spell_name != nullptr && std::strlen(spell_name) > 0);
        for (const char *s : colors)
            CHECK(s != nullptr && std::strlen(s) > 0);
        for (const char *s : mushrooms)
            CHECK(s != nullptr && std::strlen(s) > 0);
        for (const char *s : woods)
            CHECK(s != nullptr && std::strlen(s) > 0);
        for (const char *s : metals)
            CHECK(s != nullptr && std::strlen(s) > 0);
        for (const char *s : rocks)
            CHECK(s != nullptr && std::strlen(s) > 0);
    } else if (name == "terminal-exit-message") {
        TerminalExit terminal_exit;
        CHECK(std::strcmp(terminal_exit.what(), "Game requested exit") == 0);
    } else if (name == "login-fallback") {
#ifndef _WIN32
        // Hide utmp in a private mount namespace so getlogin() fails; the
        // default player name and ~ expansion then fall back to getpwuid().
        // Where namespaces are unavailable the child reports a skip.
        auto run_namespace_child = [](int inside_uid, bool resign, std::string &output) {
            output.clear();
            int fds[2];
            if (pipe(fds) != 0)
                return false;
            pid_t pid = fork();
            if (pid == 0) {
                close(fds[0]);
                const uid_t real_uid = getuid();
                const gid_t real_gid = getgid();
                if (unshare(CLONE_NEWUSER | CLONE_NEWNS) != 0)
                    _exit(42);
                if (FILE *map_file = fopen("/proc/self/setgroups", "w")) {
                    (void) fputs("deny", map_file);
                    fclose(map_file);
                }
                char map_buffer[64];
                const int map_len = snprintf(map_buffer, sizeof(map_buffer), "%d %d 1", inside_uid, (int) real_uid);
                FILE *map_file = fopen("/proc/self/uid_map", "w");
                if (map_file == nullptr || fwrite(map_buffer, 1, (size_t) map_len, map_file) != (size_t) map_len)
                    _exit(42);
                fclose(map_file);
                const int gid_len = snprintf(map_buffer, sizeof(map_buffer), "%d %d 1", inside_uid, (int) real_gid);
                map_file = fopen("/proc/self/gid_map", "w");
                if (map_file == nullptr || fwrite(map_buffer, 1, (size_t) gid_len, map_file) != (size_t) gid_len)
                    _exit(42);
                fclose(map_file);
                if (mount("tmpfs", "/run", "tmpfs", 0, nullptr) != 0)
                    _exit(42);
                if (resign && (setgid((gid_t) inside_uid) != 0 || setuid((uid_t) inside_uid) != 0))
                    _exit(42);
                char name_buffer[PLAYER_NAME_SIZE] = {};
                getDefaultPlayerName(name_buffer);
                char expanded[256] = {};
                bool tilde_ok = tilde("~/login-fallback.txt", expanded);
                std::string payload = std::string(name_buffer) + "\n" + expanded + "\n" + (tilde_ok ? "1" : "0") + "\n" + std::to_string((int) getuid());
                ssize_t ignored = write(fds[1], payload.data(), payload.size());
                (void) ignored;
                if (__lsan_disable != nullptr)
                    __lsan_disable();
                exit(0); // flushes gcov data in instrumented builds; _exit would lose it
            }
            if (pid < 0)
                return false;
            close(fds[1]);
            char read_buffer[256];
            ssize_t count = 0;
            while ((count = read(fds[0], read_buffer, sizeof(read_buffer))) > 0)
                output.append(read_buffer, (size_t) count);
            close(fds[0]);
            int status = 0;
            if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
                return false;
            return true;
        };
        auto fields_of = [](const std::string &output) {
            // Returns {name, expanded, tilde_ok, uid} split by newlines.
            const size_t first_newline = output.find('\n');
            const size_t second_newline = first_newline == std::string::npos ? std::string::npos : output.find('\n', first_newline + 1);
            const size_t third_newline = second_newline == std::string::npos ? std::string::npos : output.find('\n', second_newline + 1);
            if (third_newline == std::string::npos)
                return std::vector<std::string>{};
            return std::vector<std::string>{output.substr(0, first_newline), output.substr(first_newline + 1, second_newline - first_newline - 1),
                                            output.substr(second_newline + 1, third_newline - second_newline - 1), output.substr(third_newline + 1)};
        };
        std::string output;
        if (run_namespace_child(0, false, output)) {
            const auto fields = fields_of(output);
            CHECK(fields.size() == 4);
            const passwd *pw = getpwuid((uid_t) std::stoi(fields[3]));
            CHECK(pw != nullptr);
            CHECK(fields[0] == pw->pw_name);
            CHECK(fields[1] == std::string(pw->pw_dir) + "/login-fallback.txt");
            CHECK(fields[2] == "1");
        }
        // With an unlisted uid there is no passwd entry: the name falls
        // back to "X" and ~ expansion fails.
        if (getpwuid(12345) == nullptr && run_namespace_child(12345, true, output)) {
            const auto fields = fields_of(output);
            CHECK(fields.size() == 4);
            CHECK(fields[0] == "X");
            CHECK(fields[2] == "0");
        }
#endif
    } else if (name == "check-helper-errors") {
        bool caught = false;
        try {
            checkCondition(false, "expected failure", "unit test", 1);
        } catch (const std::runtime_error &error) {
            caught = std::string(error.what()) == "unit test:1: expected failure";
        }
        CHECK(caught);
    } else {
        throw std::runtime_error("Unknown scenario: " + name);
    }
}
int main(int argc, char **argv) {
    return runTest(argc, argv, test);
}
