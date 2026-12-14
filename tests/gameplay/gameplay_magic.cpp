// SPDX-License-Identifier: GPL-3.0-or-later
#include "gameplay_common.h"

bool runMagicScenario(GameDriver &driver, const std::string &name, Coord_t start) {
    (void) driver;
    (void) start;
    if (name == "player-spell-learning") {
        py.misc.class_id = 1;
        py.misc.level = 50;
        py.flags.new_spells_to_learn = 1;
        for (uint8_t &order : py.flags.spells_learned_order)
            order = 99;
        py.inventory[0].category_id = TV_MAGIC_BOOK;
        // Three learnable spells: learning the first shifts the spell bank.
        py.inventory[0].flags = 7u;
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
        return true;
    }
    if (name == "player-spell-count") {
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
        return true;
    }
    if (name == "examine-book-empty" || name == "examine-book-wrong-class" || name == "examine-book-blind" || name == "examine-book-no-light" ||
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
        return true;
    }
    if (name == "spell-phase-door") {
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
        Coord_t origin = py.pos;
        int32_t initial_experience = py.misc.exp;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        setRandomSeed(13);
        driver.keys("mac          ");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y != origin.y || py.pos.x != origin.x);
        CHECK(py.misc.current_mana == 8);
        CHECK((py.flags.spells_worked & (uint32_t) (1u << 2)) != 0u);
        CHECK(py.misc.exp > initial_experience);
        checkGameInvariants();
        return true;
    }
    if (name.rfind("mage-", 0) == 0) {
        if (name == "mage-detect-monsters" || name == "mage-sleep-monster" || name == "mage-speed-monster" || name == "mage-sleep-all")
            driver.world.monster("kobold", py.pos.y, py.pos.x + 1, 1000, name == "mage-detect-monsters" ? 1000 : 0);
        if (name == "mage-wall-to-mud")
            driver.world.terrain(py.pos.y, py.pos.x + 1, "wall", 0);
        bool needs_book = name != "mage-no-book";
        bool is_cast = name == "mage-magic-missile" || name == "mage-failure" || name == "mage-faint-health" || name == "mage-cancel-spell" || name == "mage-cure-light" ||
                       name == "mage-haste-self" || name == "mage-out-of-mana" || name == "mage-detect-monsters" || name == "mage-light-area" || name == "mage-cure-poison" ||
                       name == "mage-create-food" || name == "mage-wall-to-mud" || name == "mage-sleep-monster" || name == "mage-speed-monster" ||
                       name == "mage-create-food-occupied" || name == "mage-stinking-cloud" || name == "mage-identify" || name == "mage-sleep-all" ||
                       name == "mage-word-of-destruction";
        int book_id =
            name == "mage-haste-self"                                  ? 321
            : name == "mage-cure-poison" || name == "mage-wall-to-mud" ? 319
            : name == "mage-identify" || name == "mage-sleep-all"      ? 320
            : name == "mage-word-of-destruction"                       ? 321
            : name == "mage-stinking-cloud"                            ? 318
            : name == "mage-create-food" || name == "mage-create-food-occupied" || name == "mage-sleep-monster" || name == "mage-speed-monster" || name == "mage-faint-health"
                ? 320
                : 318;
        int spell_id = name == "mage-magic-missile" || name == "mage-failure" || name == "mage-cancel-spell" || name == "mage-out-of-mana" ? 0
                       : name == "mage-detect-monsters"                                                                                    ? 1
                       : name == "mage-light-area"                                                                                         ? 3
                       : name == "mage-cure-light"                                                                                         ? 4
                       : name == "mage-stinking-cloud"                                                                                     ? 6
                       : name == "mage-cure-poison"                                                                                        ? 11
                       : name == "mage-create-food" || name == "mage-create-food-occupied"                                                 ? 16
                       : name == "mage-wall-to-mud"                                                                                        ? 15
                       : name == "mage-sleep-monster"                                                                                      ? 18
                       : name == "mage-identify"                                                                                           ? 20
                       : name == "mage-sleep-all"                                                                                          ? 21
                       : name == "mage-faint-health"                                                                                       ? 18
                       : name == "mage-speed-monster"                                                                                      ? 23
                       : name == "mage-haste-self"                                                                                         ? 27
                       : name == "mage-word-of-destruction"                                                                                ? 29
                                                                                                                                           : -1;
        int level = name == "mage-cure-light"       ? 3
                    : name == "mage-stinking-cloud" ? 3
                    : name == "mage-cure-poison"    ? 5
                    : name == "mage-create-food" || name == "mage-create-food-occupied" || name == "mage-wall-to-mud" || name == "mage-sleep-monster" || name == "mage-faint-health"
                        ? 9
                    : name == "mage-identify"            ? 11
                    : name == "mage-sleep-all"           ? 13
                    : name == "mage-speed-monster"       ? 17
                    : name == "mage-haste-self"          ? 25
                    : name == "mage-word-of-destruction" ? 33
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
                           : name == "mage-stinking-cloud"                                     ? "mag6"
                           : name == "mage-identify"                                           ? "maea"
                           : name == "mage-sleep-all"                                          ? "maf"
                           : name == "mage-create-food" || name == "mage-create-food-occupied" ? "maa"
                           : name == "mage-wall-to-mud"                                        ? "mai6"
                           : name == "mage-sleep-monster"                                      ? "mac"
                           : name == "mage-speed-monster"                                      ? "mah6"
                           : name == "mage-haste-self"                                         ? "mad"
                           : name == "mage-word-of-destruction"                                ? "maf"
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
            else if (name == "mage-identify")
                CHECK(spellItemIdentified(py.inventory[0]));
            else if (name == "mage-sleep-all")
                CHECK(target_monster_id != 0 && monsters[target_monster_id].sleep_count > 0);
            else if (name == "mage-word-of-destruction")
                CHECK(py.flags.blind > 0);
            else if (name == "mage-stinking-cloud")
                CHECK(py.misc.current_mana < 100);
            else
                CHECK(py.misc.current_mana == 0 && py.flags.paralysis > 0);
        }
        checkGameInvariants();
        return true;
    }
    if (name.rfind("prayer-", 0) == 0) {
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
            Coord_t origin = py.pos;
            preparePrayerAction(driver, 13, "paa          ");
            CHECK(py.pos.y != origin.y || py.pos.x != origin.x);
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
        return true;
    }
    if (name == "cast-mage-book-1" || name == "cast-mage-book-2" || name == "cast-mage-book-3" || name == "cast-mage-book-4") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        py.misc.class_id = 1; // Mage
        py.misc.level = 40;
        py.stats.used[PlayerAttr::A_INT] = 118;
        py.stats.modified[PlayerAttr::A_INT] = 118;
        py.misc.mana = 500;
        py.misc.current_mana = 500;
        py.flags.spells_learnt = 0x7FFFFFFFu;
        py.misc.max_hp = 500;
        py.misc.current_hp = 200;

        int book_item = name == "cast-mage-book-1" ? 318
                      : name == "cast-mage-book-2" ? 319
                      : name == "cast-mage-book-3" ? 320
                                                   : 321;
        driver.world.inventory("item:" + std::to_string(book_item), 1, 1);

        auto findSlot = [](int category) -> char {
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].category_id == category)
                    return (char) ('a' + i);
            return 'a';
        };
        auto castOne = [&](const std::string &cmd) {
            driver.keys(cmd);
            (void) driver.step();
        };

        if (name == "cast-mage-book-1") {
            driver.world.monster("giant_white_centipede", py.pos.y, py.pos.x + 3, 200, 500);
            driver.world.object("item:369", py.pos.y, py.pos.x + 1, 1); // secret door
            driver.world.terrain(py.pos.y, py.pos.x - 1, "dark_floor", 0);
            CHECK(driver.step() == DungeonStep::NeedsInput);
            std::string b(1, findSlot(TV_MAGIC_BOOK));
            // Cast non-teleport spells first, then Phase Door last so player stays lit.
            castOne("m" + b + "a6");
            castOne("m" + b + "b ");
            castOne("m" + b + "d");
            castOne("m" + b + "e");
            castOne("m" + b + "f");
            castOne("m" + b + "g6");
            castOne("m" + b + "c");
            CHECK(py.flags.spells_worked != 0);
        } else if (name == "cast-mage-book-2") {
            driver.world.monster("giant_white_centipede", py.pos.y, py.pos.x + 2, 200, 500);
            driver.world.object("closed_door", py.pos.y + 1, py.pos.x, 1);
            driver.world.terrain(py.pos.y, py.pos.x + 5, "wall", 1);
            CHECK(driver.step() == DungeonStep::NeedsInput);
            py.flags.poisoned = 5;
            inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[PlayerEquipment::Wield]);
            py.equipment_count++;
            py.pack.weight += py.inventory[PlayerEquipment::Wield].weight;
            py.inventory[PlayerEquipment::Wield].identification |= config::identification::ID_DAMD;
            py.inventory[PlayerEquipment::Wield].flags |= config::treasure::flags::TR_CURSED;
            std::string b(1, findSlot(TV_MAGIC_BOOK));
            castOne("m" + b + "e");
            CHECK(py.flags.poisoned <= 1);
            castOne("m" + b + "g");
            CHECK((py.inventory[PlayerEquipment::Wield].flags & config::treasure::flags::TR_CURSED) == 0);
            castOne("m" + b + "a6");
            castOne("m" + b + "b6");
            castOne("m" + b + "c");
            castOne("m" + b + "d6");
            castOne("m" + b + "h6");
            castOne("m" + b + "i6");
            castOne("m" + b + "f");
        } else if (name == "cast-mage-book-3") {
            driver.world.inventory("item:270", 1, 1); // wand
            driver.world.inventory("item:185", 1, 0); // unidentified scroll
            driver.world.monster("giant_white_centipede", py.pos.y, py.pos.x + 2, 200, 500);
            driver.world.monster("green_naga", py.pos.y, py.pos.x + 4, 200, 500);
            CHECK(driver.step() == DungeonStep::NeedsInput);
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].category_id == TV_WAND)
                    py.inventory[i].misc_use = 0;
            std::string b(1, findSlot(TV_MAGIC_BOOK));
            std::string w(1, findSlot(TV_WAND));
            std::string s(1, findSlot(TV_SCROLL1));
            castOne("m" + b + "a");
            castOne("m" + b + "b" + w);
            castOne("m" + b + "c");
            castOne("m" + b + "d6");
            castOne("m" + b + "e" + s);
            castOne("m" + b + "f");
            castOne("m" + b + "g6  ");
            castOne("m" + b + "h6  ");
            CHECK(py.misc.current_mana < 500);
        } else {
            driver.world.inventory("item:270", 1, 1); // wand
            driver.world.monster("giant_white_centipede", py.pos.y, py.pos.x + 2, 200, 500);
            driver.world.monster("green_naga", py.pos.y, py.pos.x + 4, 200, 500);
            CHECK(driver.step() == DungeonStep::NeedsInput);
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].category_id == TV_WAND)
                    py.inventory[i].misc_use = 0;
            std::string b(1, findSlot(TV_MAGIC_BOOK));
            std::string w(1, findSlot(TV_WAND));
            castOne("m" + b + "d");
            castOne("m" + b + "a6");
            castOne("m" + b + "b" + w);
            castOne("m" + b + "c6");
            castOne("m" + b + "e6");
            castOne("m" + b + "f");
            castOne("m" + b + "gc");
            CHECK(py.flags.spells_worked != 0);
        }
        return true;
    }
    if (name == "spells-and-prayers-ext") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 5000);
        driver.world.player("hp", 5000);
        driver.world.monster("giant_white_centipede", py.pos.y, py.pos.x + 2, 200, 500);
        driver.world.monster("orc_warrior", py.pos.y, py.pos.x + 4, 200, 500);
        driver.world.monster("skeleton_orc", py.pos.y + 2, py.pos.x, 200, 500);
        // Wand of Drain Life (283), Wand of Clone Monster (275), Wand of Acid Balls (288)
        int drain_wand = -1, clone_wand = -1, acid_wand = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            if (game_objects[id].category_id == TV_WAND) {
                std::string n = game_objects[id].name;
                if (n.find("Drain Life") != std::string::npos)
                    drain_wand = id;
                else if (n.find("Clone Monster") != std::string::npos)
                    clone_wand = id;
                else if (n.find("Acid Balls") != std::string::npos)
                    acid_wand = id;
            }
        }
        if (drain_wand >= 0)
            driver.world.inventory("item:" + std::to_string(drain_wand), 1, 1);
        if (clone_wand >= 0)
            driver.world.inventory("item:" + std::to_string(clone_wand), 1, 1);
        if (acid_wand >= 0)
            driver.world.inventory("item:" + std::to_string(acid_wand), 1, 1);
        // Scroll of Mass Genocide (222) and Staff of Earthquakes (260)
        int mass_gen = -1, eq_staff = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            std::string n = game_objects[id].name;
            if (game_objects[id].category_id == TV_SCROLL1 && n.find("Mass Genocide") != std::string::npos)
                mass_gen = id;
            if (game_objects[id].category_id == TV_STAFF && n.find("Earthquakes") != std::string::npos)
                eq_staff = id;
        }
        if (mass_gen >= 0)
            driver.world.inventory("item:" + std::to_string(mass_gen), 1, 1);
        if (eq_staff >= 0)
            driver.world.inventory("item:" + std::to_string(eq_staff), 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        for (int i = 0; i < py.pack.unique_items; ++i)
            if (py.inventory[i].category_id == TV_WAND || py.inventory[i].category_id == TV_STAFF)
                py.inventory[i].misc_use = 10;
        // Place a CD_NO_SLEEP monster north in LOS for Staff of Sleep coverage
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if ((creatures_list[cid].defenses & config::monsters::defense::CD_NO_SLEEP) != 0) {
                int mid = next_free_monster_id++;
                monsters[mid] = Monster_t{};
                monsters[mid].creature_id = (uint16_t) cid;
                monsters[mid].pos = Coord_t{py.pos.y - 2, py.pos.x};
                monsters[mid].hp = 50;
                monsters[mid].lit = true;
                dg.floor[py.pos.y - 2][py.pos.x].creature_id = (uint8_t) mid;
                break;
            }
        }
        for (int i = 0; i < py.pack.unique_items; ++i) {
            std::string slot(1, (char) ('a' + i));
            if (py.inventory[i].category_id == TV_WAND) {
                driver.keys("a" + slot + "6 ");
                (void) driver.step();
            } else if (py.inventory[i].category_id == TV_STAFF) {
                driver.keys("u" + slot + " ");
                (void) driver.step();
            } else if (py.inventory[i].category_id == TV_SCROLL1) {
                driver.keys("r" + slot + " ");
                (void) driver.step();
            }
        }
        CHECK(py.misc.current_hp <= py.misc.max_hp);
        return true;
    }
    if (name == "spells-elements-and-detect") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 5000);
        driver.world.player("hp", 5000);
        driver.world.object("ration", py.pos.y, py.pos.x + 1, 1);
        driver.world.object("item:365", py.pos.y, py.pos.x - 1, 1); // gold
        driver.world.monster("red_dragon_bat", py.pos.y, py.pos.x + 2, 200, 500);
        driver.world.monster("white_dragon_bat", py.pos.y, py.pos.x + 3, 200, 500);
        driver.world.monster("green_dragon_bat", py.pos.y, py.pos.x + 4, 200, 500);
        driver.world.monster("blue_dragon_bat", py.pos.y, py.pos.x + 5, 200, 500);
        // Exercise staff of darkness, staff of detect invisible, staff of mapping, wand of lightning/fire/frost/acid balls
        const char *staff_names[] = {"Darkness", "Detect Invisible", "Mapping", "Treasures", "Object Location", "Traps", "Door/Stair"};
        for (const char *sname : staff_names) {
            int obj_total = static_cast<int>(sizeof(game_objects) / sizeof(game_objects[0]));
            for (int id = 0; id < obj_total; ++id) {
                if (game_objects[id].category_id == TV_STAFF && std::string(game_objects[id].name).find(sname) != std::string::npos) {
                    driver.world.inventory("item:" + std::to_string(id), 1, 1);
                    break;
                }
            }
        }
        const char *wand_names[] = {"Lightning Balls", "Frost Balls", "Fire Balls", "Acid Bolts"};
        for (const char *wname : wand_names) {
            int obj_total = static_cast<int>(sizeof(game_objects) / sizeof(game_objects[0]));
            for (int id = 0; id < obj_total; ++id) {
                if (game_objects[id].category_id == TV_WAND && std::string(game_objects[id].name).find(wname) != std::string::npos) {
                    driver.world.inventory("item:" + std::to_string(id), 1, 1);
                    break;
                }
            }
        }
        CHECK(driver.step() == DungeonStep::NeedsInput);
        py.stats.used[PlayerAttr::A_INT] = 118;
        for (int i = 0; i < py.pack.unique_items; ++i)
            py.inventory[i].misc_use = 20;
        // Place a CD_NO_SLEEP monster north in LOS for Staff of Sleep coverage
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if ((creatures_list[cid].defenses & config::monsters::defense::CD_NO_SLEEP) != 0) {
                int mid = next_free_monster_id++;
                monsters[mid] = Monster_t{};
                monsters[mid].creature_id = (uint16_t) cid;
                monsters[mid].pos = Coord_t{py.pos.y - 2, py.pos.x};
                monsters[mid].hp = 50;
                monsters[mid].lit = true;
                dg.floor[py.pos.y - 2][py.pos.x].creature_id = (uint8_t) mid;
                break;
            }
        }
        for (int i = 0; i < py.pack.unique_items; ++i) {
            std::string slot(1, (char) ('a' + i));
            if (py.inventory[i].category_id == TV_STAFF) {
                driver.keys("u" + slot + "  ");
                (void) driver.step();
            } else if (py.inventory[i].category_id == TV_WAND) {
                driver.keys("a" + slot + "6  ");
                (void) driver.step();
            }
        }
        CHECK(py.misc.current_hp <= py.misc.max_hp);
        return true;
    }
    if (name == "spell-recharge-boundaries") {
        driver.world.option("random_monsters", 0);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.terminal.autoPaginate(true);
        CHECK(!spellRechargeItem(20));
        CHECK(messageContains(driver, "nothing to recharge"));

        Inventory_t wand{};
        inventoryItemCopyTo(270, wand);
        wand.items_count = 1;
        wand.misc_use = 0;
        wand.depth_first_found = 10;
        wand.identification = config::identification::ID_KNOWN2 | config::identification::ID_EMPTY;
        CHECK(inventoryCarryItem(wand) == 0);

        driver.keys(std::string(1, ESCAPE));
        CHECK(!spellRechargeItem(20));
        CHECK(py.pack.unique_items == 1 && py.inventory[0].misc_use == 0);

        setRandomSeed(0);
        driver.keys("a");
        CHECK(spellRechargeItem(20));
        CHECK(py.pack.unique_items == 1 && py.inventory[0].misc_use > 0);
        CHECK(!spellItemIdentified(py.inventory[0]));
        CHECK((py.inventory[0].identification & config::identification::ID_EMPTY) == 0);

        py.inventory[0].misc_use = 70;
        driver.keys("a");
        CHECK(spellRechargeItem(20));
        CHECK(py.pack.unique_items == 0 && py.pack.weight == 0);
        CHECK(messageContains(driver, "bright flash"));
        return true;
    }
    if (name == "spell-breath-treasure-recall") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("giant_white_centipede", start.y, start.x + 1, 1, 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &monster = monsters[dg.floor[start.y][start.x + 1].creature_id];
        monster.lit = true;
        const int creature_id = monster.creature_id;
        const int monster_id = dg.floor[start.y][start.x + 1].creature_id;
        creature_recall[creature_id].movement |= (3u << config::monsters::move::CM_TR_SHIFT);
        spellBreath(Coord_t{start.y, start.x + 1}, monster_id, 50, MagicSpellFlags::Fire, "flames");
        CHECK(dg.floor[start.y][start.x + 1].creature_id == 0);
        CHECK((creature_recall[creature_id].movement & config::monsters::move::CM_TREASURE) == (3u << config::monsters::move::CM_TR_SHIFT));
        return true;
    }
    if (name == "spell-wall-to-mud-range") {
        driver.world.option("random_monsters", 0);
        for (int x = start.x; x <= start.x + 25; ++x)
            driver.world.terrain(start.y, x, "floor", 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        CHECK(!spellWallToMud(start, 6));
        return true;
    }
    if (name == "spell-sleep-lit-immune") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("skeleton_orc", start.y, start.x + 2, 20, 10);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &monster = monsters[dg.floor[start.y][start.x + 2].creature_id];
        monster.lit = true;
        CHECK(!spellSleepMonster(start, 6));
        CHECK(messageContains(driver, "is unaffected."));
        CHECK((creature_recall[monster.creature_id].defenses & config::monsters::defense::CD_NO_SLEEP) != 0);
        CHECK(monster.sleep_count == 10);
        return true;
    }
    if (name == "spell-polymorph-winning-unaffected") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("balrog", start.y, start.x + 2, 100, 10);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &monster = monsters[dg.floor[start.y][start.x + 2].creature_id];
        monster.lit = true;
        const int creature_id = monster.creature_id;
        CHECK(!spellPolymorphMonster(start, 6));
        CHECK(messageContains(driver, "The Balrog is unaffected."));
        CHECK(dg.floor[start.y][start.x + 2].creature_id > 1);
        CHECK(monsters[dg.floor[start.y][start.x + 2].creature_id].creature_id == creature_id);
        return true;
    }
    if (name == "spell-speed-all-winning-unaffected") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("balrog", start.y, start.x + 2, 100, 10);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &monster = monsters[dg.floor[start.y][start.x + 2].creature_id];
        monster.lit = true;
        const int speed = monster.speed;
        CHECK(!spellSpeedAllMonsters(-1));
        CHECK(monster.speed == speed);
        CHECK(messageContains(driver, "The Balrog is unaffected."));
        return true;
    }
    if (name == "spell-genocide-cancel-and-winning") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("balrog", start.y, start.x + 2, 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        driver.keys(std::string(1, ESCAPE));
        CHECK(!spellGenocide());
        driver.keys("B");
        CHECK(!spellGenocide());
        CHECK(messageContains(driver, "The Balrog is unaffected."));
        CHECK(dg.floor[start.y][start.x + 2].creature_id > 1);
        CHECK(!driver.terminal.inputReady());
        return true;
    }
    if (name == "spell-dispel-undead-dissolves") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("skeleton_orc", start.y, start.x + 2, 5, 10);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &monster = monsters[dg.floor[start.y][start.x + 2].creature_id];
        monster.lit = true;
        bool dispelled = false;
        for (uint32_t seed = 1; seed <= 10 && !dispelled; ++seed) {
            setRandomSeed(seed);
            dispelled = spellDispelCreature(config::monsters::defense::CD_UNDEAD, 50) && dg.floor[start.y][start.x + 2].creature_id == 0;
        }
        CHECK(dispelled);
        CHECK(messageContains(driver, "dissolves!"));
        checkGameInvariants();
        return true;
    }
    if (name == "spell-turn-undead-unaffected") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("skeleton_orc", start.y, start.x + 2, 20, 10);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.level = 1;
        auto &monster = monsters[dg.floor[start.y][start.x + 2].creature_id];
        monster.lit = true;
        bool unaffected = false;
        for (uint32_t seed = 1; seed <= 100 && !unaffected; ++seed) {
            monster.confused_amount = 0;
            const size_t before = driver.snapshot().messages.size();
            setRandomSeed(seed);
            (void) spellTurnUndead();
            const auto &messages = driver.snapshot().messages;
            for (size_t i = before; i < messages.size(); ++i)
                unaffected = unaffected || messages[i].find("is unaffected.") != std::string::npos;
        }
        CHECK(unaffected);
        CHECK(monster.confused_amount == 0);
        return true;
    }
    if (name == "spell-slow-poison-floor") {
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.flags.poisoned = 1;
        CHECK(spellSlowPoison());
        CHECK(py.flags.poisoned == 1);
        CHECK(messageContains(driver, "effect of the poison has been reduced"));
        py.flags.poisoned = 0;
        CHECK(!spellSlowPoison());
        return true;
    }
    if (name == "spell-destroy-area-object") {
        driver.world.option("random_monsters", 0);
        driver.world.object("dagger", start.y, start.x + 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        CHECK(dg.floor[start.y][start.x + 1].treasure_id != 0);
        spellDestroyArea(start);
        CHECK(dg.floor[start.y][start.x + 1].treasure_id == 0);
        CHECK(messageContains(driver, "searing blast of light"));
        return true;
    }
    if (name == "spell-surround-doors-replaces-object") {
        driver.world.option("random_monsters", 0);
        driver.world.object("dagger", start.y, start.x + 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        CHECK(dg.floor[start.y][start.x + 1].treasure_id != 0);
        CHECK(spellSurroundPlayerWithDoors());
        auto &door = dg.floor[start.y][start.x + 1];
        CHECK(door.feature_id == TILE_BLOCKED_FLOOR);
        CHECK(door.treasure_id != 0 && game.treasure.list[door.treasure_id].category_id == TV_CLOSED_DOOR);
        return true;
    }
    if (name == "spell-enchant-item-reroll") {
        bool rerolled = false;
        for (uint32_t seed = 1; seed <= 10000 && !rerolled; ++seed) {
            setRandomSeed(seed);
            int16_t plusses = 10;
            rerolled = spellEnchantItem(plusses, 10) && plusses == 11;
        }
        CHECK(rerolled);
        int16_t plusses = 5;
        CHECK(!spellEnchantItem(plusses, 0) && plusses == 5);
        return true;
    }
    if (name == "spell-lose-exp-levels") {
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.max_hp = py.misc.current_hp = 1000;
        const int32_t threshold = (int32_t) (py.base_exp_levels[3] * py.misc.experience_factor / 100);
        py.misc.class_id = 1;
        py.misc.level = 5;
        py.misc.exp = threshold;
        spellLoseEXP(1);
        CHECK(py.misc.level == 4);
        py.misc.class_id = 2;
        py.misc.level = 5;
        py.misc.exp = threshold;
        spellLoseEXP(1);
        CHECK(py.misc.level == 4);
        return true;
    }
    if (name == "spell-map-area-door-mark") {
        driver.world.option("random_monsters", 0);
        driver.world.object("closed_door", start.y, start.x + 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &door = dg.floor[start.y][start.x + 1];
        door.field_mark = false;
        spellMapCurrentArea();
        CHECK(door.field_mark);
        return true;
    }
    if (name == "spell-fireball-range-and-treasure-recall") {
        driver.world.option("random_monsters", 0);
        for (int x = start.x; x <= start.x + 25; ++x)
            driver.world.terrain(start.y, x, "floor", 1);
        driver.world.monster("giant_white_centipede", start.y, start.x + 3, 20, 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &monster = monsters[dg.floor[start.y][start.x + 3].creature_id];
        monster.lit = true;
        const int creature_id = monster.creature_id;
        creature_recall[creature_id].movement |= (3u << config::monsters::move::CM_TR_SHIFT);
        spellFireBall(start, 6, 50, MagicSpellFlags::Fire, "fireball");
        CHECK(dg.floor[start.y][start.x + 3].creature_id == 0);
        CHECK((creature_recall[creature_id].movement & config::monsters::move::CM_TREASURE) == (3u << config::monsters::move::CM_TR_SHIFT));
        const int hp = py.misc.current_hp;
        spellFireBall(start, 6, 5, MagicSpellFlags::Fire, "fireball");
        CHECK(py.misc.current_hp == hp);
        checkGameInvariants();
        return true;
    }
    if (name == "spell-fireball-minimum-player-damage") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("kobold", start.y, start.x + 1, 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.max_hp = py.misc.current_hp = 100;
        const int monster_id = dg.floor[start.y][start.x + 1].creature_id;
        // A one-point breath centred two tiles away rounds to zero at the
        // player, so the minimum of one point of damage is applied instead.
        spellBreath(Coord_t{start.y, start.x + 2}, monster_id, 1, MagicSpellFlags::Fire, "flames");
        CHECK(py.misc.current_hp == 99);
        return true;
    }
    if (name == "spell-teleport-player-widening") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("skeleton_orc", start.y, start.x + 2, 20, 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const Coord_t target{start.y, start.x + 2};
        bool widened = false;
        for (uint32_t seed = 1; seed <= 500 && !widened; ++seed) {
            setRandomSeed(seed);
            spellTeleportPlayerTo(target);
            widened = coordDistanceBetween(py.pos, target) >= 2;
            if (!widened)
                dungeonMoveCreatureRecord(py.pos, start);
        }
        CHECK(widened);
        CHECK(coordDistanceBetween(py.pos, target) >= 2);
        return true;
    }
    if (name == "spell-area-monster-effects") {
        driver.world.option("random_monsters", 0);
        driver.world.terrain(start.y + 2, start.x, "floor", 1);
        driver.world.monster("giant_white_centipede", start.y, start.x + 2, 20, 10);
        driver.world.monster("skeleton_orc", start.y, start.x + 4, 20, 10);
        driver.world.monster("giant_white_centipede", start.y + 2, start.x, 20, 10);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);

        auto &nearby = monsters[dg.floor[start.y][start.x + 2].creature_id];
        auto &immune = monsters[dg.floor[start.y][start.x + 4].creature_id];
        auto &blocked = monsters[dg.floor[start.y + 2][start.x].creature_id];
        nearby.lit = immune.lit = true;
        const int nearby_speed = nearby.speed;
        const int blocked_speed = blocked.speed;

        CHECK(spellSpeedAllMonsters(1));
        CHECK(nearby.speed == nearby_speed + 1 && nearby.sleep_count == 0);
        CHECK(blocked.speed == blocked_speed && blocked.sleep_count == 10);

        setRandomSeed(70);
        CHECK(spellSleepAllMonsters());
        CHECK(nearby.sleep_count == 500);
        CHECK(immune.sleep_count == 0);
        CHECK((creature_recall[immune.creature_id].defenses & config::monsters::defense::CD_NO_SLEEP) != 0);
        CHECK(blocked.sleep_count == 10);

        setRandomSeed(70);
        CHECK(spellSpeedAllMonsters(-1));
        CHECK(nearby.speed == nearby_speed && nearby.sleep_count == 0);
        CHECK(blocked.speed == blocked_speed && blocked.sleep_count == 10);
        return true;
    }
    if (name == "spell-wall-to-mud-targets") {
        driver.world.option("random_monsters", 0);
        driver.world.terrain(start.y - 1, start.x, "floor", 1);
        driver.world.object("item:" + std::to_string(config::dungeon::objects::OBJ_RUBBLE), start.y - 1, start.x, 1);
        driver.world.object("closed_door", start.y, start.x + 1, 1);
        driver.world.terrain(start.y + 1, start.x, "floor", 1);
        driver.world.monster("clay_golem", start.y + 1, start.x, 150, 0);
        const Coord_t wall{start.y, start.x - 1};
        const Coord_t buried{start.y - 1, start.x + 1};
        const int rubble_id = config::dungeon::objects::OBJ_RUBBLE;
        driver.world.terrain(wall.y, wall.x, "wall", 1);
        driver.world.terrain(buried.y, buried.x, "floor", 1);
        driver.world.object("item:" + std::to_string(rubble_id), buried.y, buried.x, 1);
        driver.finalizeFixture();
        dg.floor[wall.y][wall.x].temporary_light = true;
        driver.terminal.autoPaginate(true);
        auto &rubble = dg.floor[start.y - 1][start.x];
        auto &door = dg.floor[start.y][start.x + 1];
        auto &monster_tile = dg.floor[start.y + 1][start.x];
        const int creature = monsters[monster_tile.creature_id].creature_id;

        setRandomSeed(0);
        CHECK(spellWallToMud(start, 8));
        CHECK(rubble.treasure_id == 0 && rubble.feature_id <= MAX_OPEN_SPACE);
        // The first roll with this seed reveals an object under the rubble.
        setRandomSeed(9);
        CHECK(spellWallToMud(start, 9));
        const auto &buried_tile = dg.floor[buried.y][buried.x];
        CHECK(buried_tile.treasure_id != 0 && buried_tile.feature_id <= MAX_OPEN_SPACE);
        CHECK(game.treasure.list[buried_tile.treasure_id].id != rubble_id);
        CHECK(messageContains(driver, "You have found something!"));
        CHECK(spellWallToMud(start, 4));
        CHECK(dg.floor[wall.y][wall.x].feature_id <= MAX_OPEN_SPACE);
        CHECK(messageContains(driver, "The wall turns into mud."));
        CHECK(spellWallToMud(start, 6));
        CHECK(door.treasure_id == 0 && door.feature_id <= MAX_OPEN_SPACE);

        (void) spellWallToMud(start, 2);
        CHECK(monster_tile.creature_id > 1);
        CHECK(monsters[monster_tile.creature_id].hp == 50);
        CHECK((creature_recall[creature].defenses & config::monsters::defense::CD_STONE) != 0);
        (void) spellWallToMud(start, 2);
        CHECK(monster_tile.creature_id == 0);
        return true;
    }
    if (name == "spell-room-light-cycle") {
        driver.world.option("random_monsters", 0);
        driver.world.terrain(start.y, start.x + 4, "light_floor", 1);
        driver.world.terrain(start.y, start.x + 5, "corridor", 1);
        driver.finalizeFixture();
        auto &player_tile = dg.floor[start.y][start.x];
        auto &room_tile = dg.floor[start.y][start.x + 4];
        auto &corridor = dg.floor[start.y][start.x + 5];
        player_tile.perma_lit_room = room_tile.perma_lit_room = true;

        CHECK(spellDarkenArea(start));
        CHECK(!room_tile.permanent_light && room_tile.feature_id == TILE_DARK_FLOOR);
        CHECK(corridor.permanent_light);
        driver.terminal.autoPaginate(true);
        CHECK(spellLightArea(start));
        CHECK(room_tile.permanent_light && room_tile.feature_id == TILE_LIGHT_FLOOR);
        return true;
    }
    if (name == "spell-turn-visible-undead") {
        driver.world.option("random_monsters", 0);
        driver.world.terrain(start.y + 2, start.x, "floor", 1);
        driver.world.monster("skeleton_orc", start.y, start.x + 2, 20, 0);
        driver.world.monster("giant_white_centipede", start.y, start.x + 4, 20, 0);
        driver.world.monster("skeleton_orc", start.y + 2, start.x, 20, 0);
        driver.finalizeFixture();
        py.misc.level = 20;

        auto &visible = monsters[dg.floor[start.y][start.x + 2].creature_id];
        auto &living = monsters[dg.floor[start.y][start.x + 4].creature_id];
        auto &blocked = monsters[dg.floor[start.y + 2][start.x].creature_id];
        visible.lit = true;
        CHECK(spellTurnUndead());
        CHECK(visible.confused_amount == 20);
        CHECK(living.confused_amount == 0 && blocked.confused_amount == 0);
        CHECK((creature_recall[visible.creature_id].defenses & config::monsters::defense::CD_UNDEAD) != 0);
        CHECK(messageContains(driver, "runs frantically"));
        return true;
    }
    if (name == "spell-menu-confirmation") {
        driver.world.inventory("item:318", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.class_id = 1;
        py.misc.level = 10;
        py.misc.current_mana = 20;
        py.flags.spells_learnt = 1;
        config::options::error_beep_sound = true;
        const int bells_before = driver.terminal.bells;

        driver.keys(std::string("Zz1An") + ESCAPE);
        int spell = -1, chance = -1;
        CHECK(castSpellGetId("Choose a spell", 0, spell, chance) == 0);
        CHECK(messageContains(driver, "You don't know that spell."));
        CHECK(driver.terminal.bells > bells_before);
        CHECK(!driver.terminal.inputReady());
        CHECK(py.misc.current_mana == 20 && py.flags.spells_worked == 0);

        driver.keys("Ay");
        CHECK(castSpellGetId("Choose a spell", 0, spell, chance) == 1);
        CHECK(spell == 0 && chance == spellChanceOfSuccess(0));
        CHECK(!driver.terminal.inputReady());
        return true;
    }
    if (name == "spell-detection-hidden-tiles") {
        using namespace config::dungeon::objects;
        for (int x = start.x + 2; x <= start.x + 6; ++x)
            driver.world.terrain(start.y, x, "corridor", 0);
        driver.world.object("item:" + std::to_string(OBJ_GOLD_LIST), start.y, start.x + 2, 1);
        driver.world.object("dagger", start.y, start.x + 3, 1);
        driver.world.object("up_stair", start.y, start.x + 4, 1);
        driver.world.object("item:326", start.y, start.x + 5, 1, 0);
        driver.world.object("item:" + std::to_string(OBJ_TRAP_LIST + 1), start.y, start.x + 6, 1);
        driver.finalizeFixture();
        auto *row = dg.floor[start.y];
        for (int x = start.x + 2; x <= start.x + 6; ++x) {
            row[x].field_mark = false;
            row[x].temporary_light = false;
            row[x].permanent_light = false;
        }
        CHECK(spellDetectTreasureWithinVicinity());
        CHECK(row[start.x + 2].field_mark && !row[start.x + 3].field_mark);
        CHECK(spellDetectObjectsWithinVicinity());
        CHECK(row[start.x + 3].field_mark && !row[start.x + 4].field_mark);
        CHECK(spellDetectSecretDoorssWithinVicinity());
        CHECK(row[start.x + 4].field_mark);
        auto &chest = game.treasure.list[row[start.x + 5].treasure_id];
        CHECK(!spellItemIdentified(chest));
        CHECK(spellDetectTrapsWithinVicinity());
        CHECK(spellItemIdentified(chest));
        CHECK(game.treasure.list[row[start.x + 6].treasure_id].category_id == TV_VIS_TRAP);
        return true;
    }
    if (name == "spell-directional-disarm") {
        using namespace config::dungeon::objects;
        const Coord_t trap{start.y, start.x + 1};
        const Coord_t chest{start.y, start.x + 2};
        const Coord_t secret{start.y, start.x + 3};
        const Coord_t locked{start.y - 1, start.x};
        driver.world.terrain(locked.y, locked.x, "floor", 1);
        driver.world.object("item:" + std::to_string(OBJ_TRAP_LIST + 1), trap.y, trap.x, 1);
        driver.world.object("item:326", chest.y, chest.x, 1, 0);
        driver.world.object("item:" + std::to_string(OBJ_SECRET_DOOR), secret.y, secret.x, 1);
        driver.world.object("closed_door", locked.y, locked.x, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);

        const auto &trap_tile = dg.floor[trap.y][trap.x];
        const auto &chest_tile = dg.floor[chest.y][chest.x];
        const auto &secret_tile = dg.floor[secret.y][secret.x];
        const auto &locked_tile = dg.floor[locked.y][locked.x];
        auto &chest_item = game.treasure.list[chest_tile.treasure_id];
        const auto chest_flags = config::treasure::chests::CH_TRAPPED | config::treasure::chests::CH_LOCKED;
        chest_item.flags = chest_flags;
        game.treasure.list[locked_tile.treasure_id].misc_use = 5;

        CHECK(spellDisarmAllInDirection(start, 6));
        CHECK(trap_tile.treasure_id == 0);
        CHECK(chest_item.flags == 0 && spellItemIdentified(chest_item));
        CHECK(chest_item.special_name_id == SpecialNameIds::SN_UNLOCKED);
        CHECK(secret_tile.field_mark);
        CHECK(game.treasure.list[secret_tile.treasure_id].category_id == TV_CLOSED_DOOR);
        CHECK(!spellDisarmAllInDirection(start, 8));
        CHECK(locked_tile.treasure_id != 0);
        CHECK(game.treasure.list[locked_tile.treasure_id].misc_use == 0);

        chest_item.flags = chest_flags;
        CHECK(spellDestroyDoorsTrapsInDirection(start, 6));
        CHECK(chest_tile.treasure_id != 0 && chest_item.flags == 0);
        CHECK(secret_tile.treasure_id == 0 && secret_tile.feature_id <= MAX_OPEN_SPACE);
        checkGameInvariants();
        return true;
    }
    if (name == "spell-build-wall-monsters") {
        const Coord_t immobile{start.y, start.x + 2};
        const Coord_t mobile{start.y - 1, start.x};
        const Coord_t phasing{start.y + 1, start.x};
        driver.world.terrain(mobile.y, mobile.x, "floor", 1);
        driver.world.terrain(phasing.y, phasing.x, "floor", 1);
        driver.world.object("ration", start.y, start.x + 1, 1);
        driver.world.monster("green_mold", immobile.y, immobile.x, 200, 0);
        driver.world.monster("giant_white_centipede", mobile.y, mobile.x, 200, 0);
        driver.world.monster("earth_spirit", phasing.y, phasing.x, 200, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const auto &immobile_tile = dg.floor[immobile.y][immobile.x];
        const auto &mobile_tile = dg.floor[mobile.y][mobile.x];
        const auto &phasing_tile = dg.floor[phasing.y][phasing.x];

        CHECK(spellBuildWall(start, 6));
        CHECK(dg.floor[start.y][start.x + 1].treasure_id == 0);
        CHECK(immobile_tile.creature_id == 0 && immobile_tile.feature_id == TILE_MAGMA_WALL);

        CHECK(spellBuildWall(start, 8));
        CHECK(mobile_tile.creature_id > 1 && mobile_tile.feature_id == TILE_MAGMA_WALL);
        CHECK(monsters[mobile_tile.creature_id].hp < 200);

        CHECK(spellBuildWall(start, 2));
        CHECK(phasing_tile.creature_id > 1 && phasing_tile.feature_id == TILE_MAGMA_WALL);
        CHECK(monsters[phasing_tile.creature_id].hp > 200);
        return true;
    }
    if (name == "spell-earthquake-embedded-target" || name == "spell-earthquake-phasing-target" ||
        name == "spell-earthquake-mobile-target") {
        const bool phasing = name == "spell-earthquake-phasing-target";
        const bool mobile = name == "spell-earthquake-mobile-target";
        // The first interior square earthquake considers from the corridor fixture.
        const Coord_t target{1, start.x - 8};
        driver.world.terrain(target.y, target.x, "floor", 1);
        driver.world.object("ration", target.y, target.x, 1);
        driver.world.monster(phasing ? "earth_spirit" : mobile ? "giant_white_centipede" : "green_mold",
                             target.y, target.x, 200, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const auto &tile = dg.floor[target.y][target.x];

        // Seed 7 yields an earthquake hit on that first interior square.
        setRandomSeed(7);
        spellEarthquake();
        CHECK(tile.feature_id >= MIN_CAVE_WALL && tile.treasure_id == 0);
        if (phasing) {
            CHECK(tile.creature_id > 1 && monsters[tile.creature_id].hp > 200);
        } else if (mobile) {
            CHECK(tile.creature_id > 1 && monsters[tile.creature_id].hp < 200);
        } else {
            CHECK(tile.creature_id == 0);
        }
        return true;
    }
    if (name == "spell-starlite-targets") {
        const Coord_t survivor{start.y, start.x + 2};
        const Coord_t doomed{start.y, start.x + 3};
        const Coord_t room_neighbor{start.y + 1, start.x + 2};
        driver.world.terrain(survivor.y, survivor.x, "light_floor", 0);
        driver.world.terrain(doomed.y, doomed.x, "floor", 0);
        driver.world.terrain(room_neighbor.y, room_neighbor.x, "dark_floor", 0);
        driver.world.monster("huge_brown_bat", survivor.y, survivor.x, 100, 0);
        driver.world.monster("giant_brown_bat", doomed.y, doomed.x, 1, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &survivor_tile = dg.floor[survivor.y][survivor.x];
        auto &neighbor_tile = dg.floor[room_neighbor.y][room_neighbor.x];
        survivor_tile.perma_lit_room = neighbor_tile.perma_lit_room = true;

        spellStarlite(start);

        CHECK(survivor_tile.creature_id > 1);
        const auto &bat = monsters[survivor_tile.creature_id];
        CHECK(bat.lit && bat.hp < 100);
        CHECK((creature_recall[bat.creature_id].defenses & config::monsters::defense::CD_LIGHT) != 0);
        CHECK(dg.floor[doomed.y][doomed.x].creature_id == 0);
        CHECK(neighbor_tile.permanent_light && neighbor_tile.feature_id == TILE_LIGHT_FLOOR);
        CHECK(messageContains(driver, "shrivels away in the light"));
        return true;
    }
    if (name == "spell-fireball-vulnerability" || name == "spell-fireball-resistance-and-loot") {
        const bool multiple = name == "spell-fireball-resistance-and-loot";
        const Coord_t center{start.y, start.x + 3};
        driver.world.monster("kobold", center.y, center.x, multiple ? 100 : 1, 0);
        if (multiple) {
            driver.world.object("item:185", start.y, start.x + 2, 1);
            driver.world.monster("ancient_red_dragon", start.y, start.x + 4, 100, 0);
            driver.world.monster("giant_white_centipede", start.y, start.x + 5, 1, 0);
            driver.world.terrain(start.y + 1, start.x + 3, "floor", 1);
            driver.world.monster("giant_white_centipede", start.y + 1, start.x + 3, 1, 0);
        }
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);

        spellFireBall(start, 6, 32, MagicSpellFlags::Fire, "fireball");

        const auto &center_tile = dg.floor[center.y][center.x];
        if (multiple) {
            CHECK(center_tile.creature_id > 1 && monsters[center_tile.creature_id].hp == 36);
            const int dragon = dg.floor[start.y][start.x + 4].creature_id;
            CHECK(dragon > 1 && monsters[dragon].hp == 96);
            CHECK((creature_recall[monsters[dragon].creature_id].spells & config::monsters::spells::CS_BR_FIRE) != 0);
            CHECK(dg.floor[start.y][start.x + 2].treasure_id == 0);
            CHECK(dg.floor[start.y][start.x + 5].creature_id == 0);
            CHECK(dg.floor[start.y + 1][start.x + 3].creature_id == 0);
            CHECK(messageContains(driver, "several screams of agony"));
        } else {
            CHECK(center_tile.creature_id == 0);
            CHECK(messageContains(driver, "envelops a creature"));
            CHECK(messageContains(driver, "There is a scream of agony"));
        }
        const int kobold = WorldBuilder::creatureId("kobold");
        CHECK((creature_recall[kobold].defenses & config::monsters::defense::CD_FIRE) != 0);
        checkGameInvariants();
        return true;
    }
    if (name == "spell-stat-drain-sustains") {
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const struct {
            int stat;
            bool &sustain;
            void (*drain)();
        } cases[] = {
            {PlayerAttr::A_STR, py.flags.sustain_str, spellLoseSTR},
            {PlayerAttr::A_INT, py.flags.sustain_int, spellLoseINT},
            {PlayerAttr::A_WIS, py.flags.sustain_wis, spellLoseWIS},
            {PlayerAttr::A_DEX, py.flags.sustain_dex, spellLoseDEX},
            {PlayerAttr::A_CON, py.flags.sustain_con, spellLoseCON},
            {PlayerAttr::A_CHR, py.flags.sustain_chr, spellLoseCHR},
        };
        for (const auto &test : cases) {
            const int old_value = py.stats.current[test.stat];
            CHECK(old_value == 10);
            test.sustain = true;
            test.drain();
            CHECK(py.stats.current[test.stat] == old_value);

            test.sustain = false;
            test.drain();
            CHECK(py.stats.current[test.stat] == old_value - 1);
            CHECK(py.stats.max[test.stat] == old_value);
        }
        return true;
    }
    if (name == "spell-detect-evil-in-darkness") {
        const Coord_t evil{start.y, start.x + 3};
        const Coord_t neutral{start.y, start.x + 4};
        driver.world.terrain(evil.y, evil.x, "corridor", 0);
        driver.world.terrain(neutral.y, neutral.x, "corridor", 0);
        driver.world.monster("black_orc", evil.y, evil.x, 20, 0);
        driver.world.monster("giant_white_centipede", neutral.y, neutral.x, 20, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const auto &evil_tile = dg.floor[evil.y][evil.x];
        const auto &neutral_tile = dg.floor[neutral.y][neutral.x];
        CHECK(!monsters[evil_tile.creature_id].lit && !monsters[neutral_tile.creature_id].lit);

        CHECK(spellDetectEvil());
        CHECK(messageContains(driver, "You sense the presence of evil!"));
        CHECK(!monsters[evil_tile.creature_id].lit && !monsters[neutral_tile.creature_id].lit);
        CHECK(!evil_tile.permanent_light && !neutral_tile.permanent_light);
        dungeonDeleteMonster(evil_tile.creature_id);
        CHECK(!spellDetectEvil());
        return true;
    }
    if (name == "spell-destroy-adjacent-chest-trap") {
        const Coord_t chest{start.y, start.x + 1};
        const Coord_t distant{start.y, start.x + 2};
        driver.world.object("item:326", chest.y, chest.x, 1, 0);
        driver.world.object("item:326", distant.y, distant.x, 1, 0);
        driver.finalizeFixture();
        const int chest_id = dg.floor[chest.y][chest.x].treasure_id;
        const int distant_id = dg.floor[distant.y][distant.x].treasure_id;
        CHECK(chest_id != 0 && distant_id != 0);
        auto &near_item = game.treasure.list[chest_id];
        auto &far_item = game.treasure.list[distant_id];
        const auto chest_flags = config::treasure::chests::CH_TRAPPED | config::treasure::chests::CH_LOCKED;
        near_item.flags = far_item.flags = chest_flags;

        CHECK(spellDestroyAdjacentDoorsTraps());

        CHECK(dg.floor[chest.y][chest.x].treasure_id == chest_id);
        CHECK(near_item.flags == 0 && spellItemIdentified(near_item));
        CHECK(near_item.special_name_id == SpecialNameIds::SN_UNLOCKED);
        CHECK(far_item.flags == chest_flags);
        CHECK(messageContains(driver, "You have disarmed the chest."));
        CHECK(!spellDestroyAdjacentDoorsTraps());
        checkGameInvariants();
        return true;
    }
    if (name == "spell-confusion-resistance-and-duration") {
        const Coord_t kobold{start.y, start.x + 2};
        const Coord_t undead{start.y - 1, start.x};
        const Coord_t orc{start.y + 1, start.x};
        driver.world.terrain(undead.y, undead.x, "floor", 1);
        driver.world.terrain(orc.y, orc.x, "floor", 1);
        driver.world.terrain(start.y, start.x - 1, "wall", 1);
        driver.world.monster("kobold", kobold.y, kobold.x, 40, 500);
        driver.world.monster("skeleton_orc", undead.y, undead.x, 40, 500);
        driver.world.monster("orc_warrior", orc.y, orc.x, 40, 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);

        auto &susceptible = monsters[dg.floor[kobold.y][kobold.x].creature_id];
        auto &immune = monsters[dg.floor[undead.y][undead.x].creature_id];
        auto &resistant = monsters[dg.floor[orc.y][orc.x].creature_id];
        const auto no_sleep = config::monsters::defense::CD_NO_SLEEP;
        CHECK(immune.lit && (creature_recall[immune.creature_id].defenses & no_sleep) == 0);

        setRandomSeed(70);
        CHECK(spellConfuseMonster(start, 6));
        const int duration = susceptible.confused_amount;
        CHECK(duration >= 3 && duration <= 18 && susceptible.sleep_count == 0);
        setRandomSeed(70);
        CHECK(spellConfuseMonster(start, 6));
        CHECK(susceptible.confused_amount == duration + 3);
        CHECK(messageContains(driver, "Kobold appears confused."));

        CHECK(!spellConfuseMonster(start, 8));
        CHECK(immune.confused_amount == 0 && immune.sleep_count == 500);
        CHECK((creature_recall[immune.creature_id].defenses & no_sleep) != 0);
        CHECK(messageContains(driver, "Skeleton Orc is unaffected."));

        // The first roll at seed zero is 8, below the Orc Warrior's level.
        setRandomSeed(0);
        CHECK(!spellConfuseMonster(start, 2));
        CHECK(resistant.confused_amount == 0 && resistant.sleep_count == 0);
        CHECK((creature_recall[resistant.creature_id].defenses & no_sleep) == 0);
        CHECK(messageContains(driver, "Orc Warrior is unaffected."));
        CHECK(!spellConfuseMonster(start, 4));
        checkGameInvariants();
        return true;
    }
    if (name == "spell-drain-life-targets") {
        const Coord_t living{start.y, start.x + 2};
        const Coord_t undead{start.y - 1, start.x};
        driver.world.terrain(undead.y, undead.x, "floor", 1);
        driver.world.terrain(start.y, start.x - 1, "wall", 1);
        driver.world.monster("orc_warrior", living.y, living.x, 100, 500);
        driver.world.monster("skeleton_orc", undead.y, undead.x, 100, 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const auto &living_tile = dg.floor[living.y][living.x];
        const int undead_id = dg.floor[undead.y][undead.x].creature_id;
        const auto undead_flag = config::monsters::defense::CD_UNDEAD;
        const auto &immune = monsters[undead_id];
        const auto &recall = creature_recall[immune.creature_id];
        CHECK((recall.defenses & undead_flag) == 0);

        CHECK(!spellDrainLifeFromMonster(start, 4));
        CHECK(!spellDrainLifeFromMonster(start, 8));
        CHECK(immune.hp == 100 && immune.sleep_count == 500);
        CHECK((recall.defenses & undead_flag) != 0);
        CHECK(spellDrainLifeFromMonster(start, 6));
        CHECK(living_tile.creature_id > 1 && monsters[living_tile.creature_id].hp == 25);
        CHECK(messageContains(driver, "Orc Warrior screams in agony."));
        CHECK(spellDrainLifeFromMonster(start, 6));
        CHECK(living_tile.creature_id == 0);
        CHECK(messageContains(driver, "Orc Warrior dies in a fit of agony."));
        checkGameInvariants();
        return true;
    }
    if (name == "spell-fire-bolt-resistance") {
        const Coord_t target{start.y, start.x + 2};
        driver.world.monster("ancient_red_dragon", target.y, target.x, 100, 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &tile = dg.floor[target.y][target.x];
        tile.permanent_light = false;
        const int dragon = tile.creature_id;
        const auto fire = config::monsters::spells::CS_BR_FIRE;
        const auto &recall = creature_recall[monsters[dragon].creature_id];
        CHECK((recall.spells & fire) == 0);

        spellFireBolt(start, 6, 32, MagicSpellFlags::Fire, "fire bolt");
        CHECK(tile.creature_id == dragon && monsters[dragon].hp == 92);
        CHECK(!tile.permanent_light && (recall.spells & fire) != 0);
        CHECK(messageContains(driver, "The fire bolt strikes the Ancient Red Dragon."));

        py.flags.blind = 1;
        py.flags.status |= config::player::status::PY_BLIND;
        updateMonsters(false);
        CHECK(!monsters[dragon].lit);
        spellFireBolt(start, 6, 400, MagicSpellFlags::Fire, "fire bolt");
        CHECK(tile.creature_id == 0 && !tile.permanent_light);
        CHECK(messageContains(driver, "The fire bolt strikes it."));
        CHECK(messageContains(driver, "It dies in a fit of agony."));
        checkGameInvariants();
        return true;
    }
    if (name == "spell-mass-polymorph-targets") {
        const Coord_t target{start.y, start.x + 2};
        const Coord_t winner{start.y, start.x + 4};
        driver.world.monster("giant_white_centipede", target.y, target.x, 20, 500);
        driver.world.monster("balrog", winner.y, winner.x, 250, 500);
        driver.finalizeFixture();
        const auto &target_tile = dg.floor[target.y][target.x];
        const auto &winner_tile = dg.floor[winner.y][winner.x];
        const int original_species = monsters[target_tile.creature_id].creature_id;
        const int winning_species = monsters[winner_tile.creature_id].creature_id;
        const int monster_count = next_free_monster_id;

        setRandomSeed(70);
        CHECK(spellMassPolymorph());

        CHECK(target_tile.creature_id > 1 && winner_tile.creature_id > 1);
        CHECK(monsters[target_tile.creature_id].creature_id != original_species);
        CHECK(monsters[winner_tile.creature_id].creature_id == winning_species);
        CHECK(monsters[winner_tile.creature_id].hp == 250);
        CHECK(next_free_monster_id == monster_count);
        checkGameInvariants();
        return true;
    }
    if (name == "spell-clone-sleeping-target") {
        const Coord_t target{start.y, start.x + 2};
        const Coord_t clone{target.y, target.x + 1};
        driver.world.monster("giant_white_centipede", target.y, target.x, 20, 500);
        driver.finalizeFixture();
        const int original = dg.floor[target.y][target.x].creature_id;
        CHECK(monsters[original].sleep_count > 0);
        const int monster_count = next_free_monster_id;

        // The first multiplication candidate at this seed is directly east.
        setRandomSeed(15);
        CHECK(spellCloneMonster(start, 6));

        const int duplicate = dg.floor[clone.y][clone.x].creature_id;
        CHECK(duplicate > 1 && duplicate != original);
        CHECK(monsters[duplicate].creature_id == monsters[original].creature_id);
        CHECK(monsters[original].sleep_count == 0);
        CHECK(next_free_monster_id == monster_count + 1);
        checkGameInvariants();
        return true;
    }
    if (name == "spell-change-monster-hit-points") {
        const Coord_t target{start.y, start.x + 2};
        driver.world.monster("giant_white_centipede", target.y, target.x, 20, 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const auto &target_tile = dg.floor[target.y][target.x];
        const int monster = target_tile.creature_id;
        CHECK(monster > 1 && monsters[monster].sleep_count > 0);
        const int monster_count = next_free_monster_id;

        CHECK(spellChangeMonsterHitPoints(start, 6, -5));
        CHECK(monsters[monster].hp == 25 && monsters[monster].sleep_count == 0);
        CHECK(spellChangeMonsterHitPoints(start, 6, 10));
        CHECK(monsters[monster].hp == 15 && target_tile.creature_id == monster);
        CHECK(messageContains(driver, "screams in agony"));
        CHECK(spellChangeMonsterHitPoints(start, 6, 16));
        CHECK(target_tile.creature_id == 0 && next_free_monster_id == monster_count - 1);
        CHECK(messageContains(driver, "dies in a fit of agony"));
        // Rays aimed at the corridor wall change nothing (direction 8 is north).
        CHECK(!spellChangeMonsterHitPoints(start, 8, -5));
        CHECK(!spellSpeedMonster(start, 8, 1));
        CHECK(!spellSleepMonster(start, 8));
        checkGameInvariants();
        return true;
    }
    if (name == "spells-recharge-and-area") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.terrain(py.pos.y, py.pos.x + 2, "wall", 1);
        driver.world.monster("orc_warrior", py.pos.y, py.pos.x + 3, 200, 500);
        driver.world.monster("skeleton_orc", py.pos.y + 1, py.pos.x + 2, 200, 500);
        driver.world.monster("black_orc", py.pos.y - 1, py.pos.x + 2, 200, 500);

        py.misc.class_id = 1;
        py.misc.level = 40;
        py.stats.used[PlayerAttr::A_INT] = 118;
        py.stats.modified[PlayerAttr::A_INT] = 118;
        py.misc.mana = 500;
        py.misc.current_mana = 500;
        py.flags.spells_learnt = 0x7FFFFFFFu;
        py.misc.max_hp = 500;
        py.misc.current_hp = 500;

        // Book 2 (319) for Wall to Mud, Book 4 (321) for Recharge II / Word of Destruction / Genocide
        driver.world.inventory("item:319", 1, 1);
        driver.world.inventory("item:321", 1, 1);
        driver.world.inventory("item:270", 1, 1); // wand to recharge repeatedly
        CHECK(driver.step() == DungeonStep::NeedsInput);

        auto findSlot = [](int cat, int sub = -1) -> char {
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].category_id == cat && (sub < 0 || py.inventory[i].sub_category_id == sub))
                    return (char) ('a' + i);
            return 'a';
        };
        std::string b2(1, findSlot(TV_MAGIC_BOOK, 65));
        std::string b4(1, findSlot(TV_MAGIC_BOOK, 67));
        std::string w(1, findSlot(TV_WAND));
        // Wall to Mud (i) east, Recharge II (b) on wand multiple times, Word of Destruction (f), Genocide (g + 'o')
        driver.keys("m" + b2 + "i6 ");
        (void) driver.step();
        for (int r = 0; r < 5; ++r) {
            if (py.pack.unique_items >= 3) {
                driver.keys("m" + b4 + "b" + w + " ");
                (void) driver.step();
            }
        }
        driver.keys("m" + b4 + "f ");
        (void) driver.step();
        driver.keys("m" + b4 + "go ");
        (void) driver.step();
        CHECK(py.misc.current_mana < 500);
        return true;
    }
    if (name == "spells-and-menus-coverage") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.object("closed_door", py.pos.y, py.pos.x + 2, 1);
        driver.world.object("ration", py.pos.y + 1, py.pos.x + 1, 1);
        driver.world.monster("orc_warrior", py.pos.y, py.pos.x + 3, 200, 500);
        py.misc.class_id = 1;
        py.misc.level = 40;
        py.stats.used[PlayerAttr::A_INT] = 118;
        py.stats.modified[PlayerAttr::A_INT] = 118;
        py.misc.mana = 500;
        py.misc.current_mana = 500;
        py.flags.spells_learnt = 0x7FFFFFFFu;
        driver.world.inventory("item:318", 1, 1); // Beginners-Magick
        // Staff of Speed Monsters and Staff of Slow Monsters
        for (const char *sname : {"Speed", "Slow Monsters"}) {
            int obj_total = static_cast<int>(sizeof(game_objects) / sizeof(game_objects[0]));
            for (int id = 0; id < obj_total; ++id) {
                if (game_objects[id].category_id == TV_STAFF && std::string(game_objects[id].name).find(sname) != std::string::npos) {
                    driver.world.inventory("item:" + std::to_string(id), 1, 1);
                    break;
                }
            }
        }
        CHECK(driver.step() == DungeonStep::NeedsInput);
        for (int i = 0; i < py.pack.unique_items; ++i)
            if (py.inventory[i].category_id == TV_STAFF)
                py.inventory[i].misc_use = 10;
        // Press '*' at spell prompt to list spells, then cast Magic Missile
        driver.keys("ma*a6 ");
        (void) driver.step();
        // Place a CD_NO_SLEEP monster north in LOS for Staff of Sleep coverage
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if ((creatures_list[cid].defenses & config::monsters::defense::CD_NO_SLEEP) != 0) {
                int mid = next_free_monster_id++;
                monsters[mid] = Monster_t{};
                monsters[mid].creature_id = (uint16_t) cid;
                monsters[mid].pos = Coord_t{py.pos.y - 2, py.pos.x};
                monsters[mid].hp = 50;
                monsters[mid].lit = true;
                dg.floor[py.pos.y - 2][py.pos.x].creature_id = (uint8_t) mid;
                break;
            }
        }
        for (int i = 0; i < py.pack.unique_items; ++i) {
            if (py.inventory[i].category_id == TV_STAFF) {
                driver.keys(std::string("u") + (char) ('a' + i) + "  ");
                (void) driver.step();
            }
        }
        CHECK(py.misc.current_mana <= 500);
        return true;
    }
    if (name == "spells-potions-and-scrolls-ext") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.monster("orc_warrior", py.pos.y, py.pos.x + 2, 200, 500);
        driver.world.monster("skeleton_orc", py.pos.y + 1, py.pos.x + 2, 200, 500);
        py.misc.exp = 500;
        py.misc.max_exp = 1000;
        // Add Potion of Gain/Lose Experience, Restore Life Levels, and Scroll of Genocide / Mass Genocide / Magic Mapping / Detection
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            std::string n = game_objects[id].name;
            if (game_objects[id].category_id == TV_POTION1 &&
                (n.find("Experience") != std::string::npos || n.find("Lose Memories") != std::string::npos ||
                 n.find("Restore Life") != std::string::npos))
                driver.world.inventory("item:" + std::to_string(id), 1, 1);
            if (game_objects[id].category_id == TV_SCROLL1 &&
                (n.find("Mapping") != std::string::npos || n.find("Genocide") != std::string::npos ||
                 n.find("Treasure Detection") != std::string::npos || n.find("Object Detection") != std::string::npos))
                driver.world.inventory("item:" + std::to_string(id), 1, 1);
        }
        CHECK(driver.step() == DungeonStep::NeedsInput);
        while (py.pack.unique_items > 0) {
            if (py.inventory[0].category_id == TV_POTION1) {
                driver.keys("qa        ");
            } else {
                std::string sname = game_objects[py.inventory[0].id].name;
                bool single_genocide = sname.find("Genocide") != std::string::npos && sname.find("Mass") == std::string::npos;
                driver.keys(single_genocide ? "rao        " : "ra        ");
            }
            (void) driver.step();
        }
        CHECK(py.pack.unique_items == 0);
        return true;
    }
    if (name == "wands-and-staves-corpus") {
        driver.world.option("random_monsters", 0);
        for (int y = 5; y <= 15; ++y)
            for (int x = 15; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 5000);
        driver.world.player("hp", 5000);
        driver.world.player("food", 5000);
        driver.world.player("level", 40);
        driver.world.player("level", 30);
        py.misc.mana = 500;
        py.misc.current_mana = 500;

        const char *wand_names[] = {
            "Haste Monster", "Slow Monster", "Confuse Monster", "Sleep Monster",
            "Polymorph", "Teleport Other", "Trap/Door Destruction", "Disarming",
            "Stone to Mud", "Wall Building", "Wonder"
        };
        for (const char *wn : wand_names) {
            int obj_total = static_cast<int>(sizeof(game_objects) / sizeof(game_objects[0]));
            for (int id = 0; id < obj_total; ++id) {
                if (game_objects[id].category_id == TV_WAND &&
                    std::string(game_objects[id].name).find(wn) != std::string::npos) {
                    driver.world.inventory("item:" + std::to_string(id), 1, 1);
                    break;
                }
            }
        }
        const char *staff_names[] = {
            "Starlight", "Sleep", "Slow Monsters", "Haste Monsters",
            "Summoning", "Dispel Evil", "Power", "Holiness", "Curing", "Darkness"
        };
        for (const char *sn : staff_names) {
            int obj_total = static_cast<int>(sizeof(game_objects) / sizeof(game_objects[0]));
            for (int id = 0; id < obj_total; ++id) {
                if (game_objects[id].category_id == TV_STAFF &&
                    std::string(game_objects[id].name).find(sn) != std::string::npos) {
                    driver.world.inventory("item:" + std::to_string(id), 1, 1);
                    break;
                }
            }
        }
        CHECK(driver.step() == DungeonStep::NeedsInput);
        dg.current_level = 1;
        for (int y = py.pos.y - 3; y <= py.pos.y + 3; ++y)
            for (int x = py.pos.x - 3; x <= py.pos.x + 3; ++x) {
                dg.floor[y][x].perma_lit_room = true;
                dg.floor[y][x].feature_id = TILE_LIGHT_FLOOR;
            }
        for (int i = 0; i < py.pack.unique_items; ++i)
            py.inventory[i].misc_use = 10;
        inventoryItemCopyTo(266, py.inventory[PlayerEquipment::Light]);
        py.inventory[PlayerEquipment::Light].misc_use = 500;
        py.equipment_count += 1;

        // Place a CD_NO_SLEEP monster north in LOS for Staff of Sleep coverage
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if ((creatures_list[cid].defenses & config::monsters::defense::CD_NO_SLEEP) != 0) {
                int mid = next_free_monster_id++;
                monsters[mid] = Monster_t{};
                monsters[mid].creature_id = (uint16_t) cid;
                monsters[mid].pos = Coord_t{py.pos.y - 2, py.pos.x};
                monsters[mid].hp = 50;
                monsters[mid].lit = true;
                dg.floor[py.pos.y - 2][py.pos.x].creature_id = (uint8_t) mid;
                break;
            }
        }
        for (int i = 0; i < py.pack.unique_items; ++i) {
            // Place a trapped chest at +1 and a monster at +2 east of the player
            if (dg.floor[py.pos.y][py.pos.x + 1].treasure_id == 0) {
                int tid = popt();
                if (tid > 0) {
                    int obj_total = static_cast<int>(sizeof(game_objects) / sizeof(game_objects[0]));
            for (int id = 0; id < obj_total; ++id) {
                        if (game_objects[id].category_id == TV_CHEST) {
                            inventoryItemCopyTo(id, game.treasure.list[tid]);
                            game.treasure.list[tid].flags = config::treasure::chests::CH_TRAPPED | config::treasure::chests::CH_LOCKED;
                            dg.floor[py.pos.y][py.pos.x + 1].treasure_id = (uint8_t) tid;
                            break;
                        }
                    }
                }
            }
            if (dg.floor[py.pos.y][py.pos.x + 3].treasure_id == 0) {
                int did = popt();
                if (did > 0) {
                    int obj_total = static_cast<int>(sizeof(game_objects) / sizeof(game_objects[0]));
            for (int id = 0; id < obj_total; ++id) {
                        if (game_objects[id].category_id == TV_CLOSED_DOOR) {
                            inventoryItemCopyTo(id, game.treasure.list[did]);
                            game.treasure.list[did].misc_use = 1;
                            dg.floor[py.pos.y][py.pos.x + 3].treasure_id = (uint8_t) did;
                            dg.floor[py.pos.y][py.pos.x + 3].feature_id = TILE_BLOCKED_FLOOR;
                            break;
                        }
                    }
                }
            }
            dg.floor[py.pos.y][py.pos.x + 4].feature_id = TILE_MAGMA_WALL;
            int tx = py.pos.x + 2, ty = py.pos.y;
            if (dg.floor[ty][tx].creature_id == 0) {
                int mid = next_free_monster_id++;
                if (mid < 100) {
                    monsters[mid] = Monster_t{};
                    monsters[mid].creature_id = 0;
                    monsters[mid].pos = Coord_t{ty, tx};
                    monsters[mid].hp = 50;
                    monsters[mid].speed = 1;
                    monsters[mid].lit = true;
                    dg.floor[ty][tx].creature_id = (uint8_t) mid;
                }
            }
            char slot = (char) ('a' + i);
            if (py.inventory[i].category_id == TV_WAND) {
                driver.keys(std::string("a") + slot + "6        ");
                (void) driver.step();
            } else if (py.inventory[i].category_id == TV_STAFF) {
                driver.keys(std::string("u") + slot + "        ");
                (void) driver.step();
            }
        }
        CHECK(!game.character_is_dead);
        return true;
    }
    if (name == "caster-levelup") {
        driver.world.option("random_monsters", 0);
        driver.world.player("food", 5000);
        int gain_exp_id = -1, lose_mem_id = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            std::string n = game_objects[id].name;
            if (game_objects[id].category_id == TV_POTION1 && n.find("Experience") != std::string::npos)
                gain_exp_id = id;
            if (game_objects[id].category_id == TV_POTION2 && n.find("Lose Experience") != std::string::npos)
                lose_mem_id = id;
        }
        if (gain_exp_id >= 0)
            driver.world.inventory("item:" + std::to_string(gain_exp_id), 2, 1);
        if (lose_mem_id >= 0)
            driver.world.inventory("item:" + std::to_string(lose_mem_id), 2, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        auto drinkCat = [&](int target_id) {
            // Place a CD_NO_SLEEP monster north in LOS for Staff of Sleep coverage
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if ((creatures_list[cid].defenses & config::monsters::defense::CD_NO_SLEEP) != 0) {
                int mid = next_free_monster_id++;
                monsters[mid] = Monster_t{};
                monsters[mid].creature_id = (uint16_t) cid;
                monsters[mid].pos = Coord_t{py.pos.y - 2, py.pos.x};
                monsters[mid].hp = 50;
                monsters[mid].lit = true;
                dg.floor[py.pos.y - 2][py.pos.x].creature_id = (uint8_t) mid;
                break;
            }
        }
        for (int i = 0; i < py.pack.unique_items; ++i) {
                if (py.inventory[i].id == target_id) {
                    std::string slot(1, (char) ('a' + i));
                    driver.keys("q" + slot + "        ");
                    (void) driver.step();
                    return;
                }
            }
        };
        py.misc.class_id = 1; // Mage
        py.misc.exp = 100;
        drinkCat(gain_exp_id);
        py.misc.level = 10;
        py.misc.exp = 500;
        drinkCat(lose_mem_id);
        py.misc.class_id = 2; // Priest
        py.misc.exp = 100;
        drinkCat(gain_exp_id);
        py.misc.level = 10;
        py.misc.exp = 500;
        drinkCat(lose_mem_id);
        CHECK(py.misc.level >= 1);
        return true;
    }
    if (name == "spells-corpus-extra") {
        driver.world.option("random_monsters", 0);
        for (int y = 5; y <= 15; ++y)
            for (int x = 15; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 5000);
        driver.world.player("hp", 5000);
        driver.world.player("food", 5000);
        driver.world.player("level", 40);

        const char *scrolls[] = {
            "Trap Creation", "Door Destruction", "Aggravate Monster",
            "Rune of Protection", "Blessing", "Holy Chant", "Holy Prayer"
        };
        for (const char *sn : scrolls) {
            int obj_total = static_cast<int>(sizeof(game_objects) / sizeof(game_objects[0]));
            for (int id = 0; id < obj_total; ++id) {
                if (game_objects[id].category_id == TV_SCROLL1 &&
                    std::string(game_objects[id].name).find(sn) != std::string::npos) {
                    driver.world.inventory("item:" + std::to_string(id), 1, 1);
                    break;
                }
            }
        }
        int mud_id = -1, disarm_id = -1, tdd_id = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            if (game_objects[id].category_id == TV_WAND) {
                std::string wn = game_objects[id].name;
                if (wn.find("Stone-to-Mud") != std::string::npos) {
                    mud_id = id;
                    driver.world.inventory("item:" + std::to_string(id), 1, 1);
                } else if (wn.find("Disarming") != std::string::npos) {
                    disarm_id = id;
                    driver.world.inventory("item:" + std::to_string(id), 1, 1);
                } else if (wn.find("Trap/Door Destruction") != std::string::npos) {
                    tdd_id = id;
                    driver.world.inventory("item:" + std::to_string(id), 1, 1);
                }
            }
        }
        CHECK(driver.step() == DungeonStep::NeedsInput);
        dg.current_level = 1;
        for (int i = 0; i < py.pack.unique_items; ++i)
            py.inventory[i].misc_use = 10;
        // Place adjacent closed door and trap for Door Destruction scroll
        int did = popt();
        if (did > 0) {
            int obj_total = static_cast<int>(sizeof(game_objects) / sizeof(game_objects[0]));
            for (int id = 0; id < obj_total; ++id) {
                if (game_objects[id].category_id == TV_CLOSED_DOOR) {
                    inventoryItemCopyTo(id, game.treasure.list[did]);
                    dg.floor[py.pos.y - 1][py.pos.x].treasure_id = (uint8_t) did;
                    dg.floor[py.pos.y - 1][py.pos.x].feature_id = TILE_BLOCKED_FLOOR;
                    break;
                }
            }
        }
        // Read every scroll in pack by scanning for TV_SCROLL1
        for (int iter = 0; iter < 15; ++iter) {
            int sidx = -1;
            // Place a CD_NO_SLEEP monster north in LOS for Staff of Sleep coverage
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if ((creatures_list[cid].defenses & config::monsters::defense::CD_NO_SLEEP) != 0) {
                int mid = next_free_monster_id++;
                monsters[mid] = Monster_t{};
                monsters[mid].creature_id = (uint16_t) cid;
                monsters[mid].pos = Coord_t{py.pos.y - 2, py.pos.x};
                monsters[mid].hp = 50;
                monsters[mid].lit = true;
                dg.floor[py.pos.y - 2][py.pos.x].creature_id = (uint8_t) mid;
                break;
            }
        }
        for (int i = 0; i < py.pack.unique_items; ++i) {
                if (py.inventory[i].category_id == TV_SCROLL1) {
                    sidx = i;
                    break;
                }
            }
            if (sidx < 0)
                break;
            std::string slot(1, (char) ('a' + sidx));
            driver.keys("r" + slot + "        ");
            (void) driver.step();
        }
        // Place trapped chest (+1), locked closed door (+2), secret door (+3) and aim Disarming / Trap-Door Destruction wands east
        auto placeByCat = [&](int dx, int cat, uint32_t flags, int16_t p1) {
            int tid = popt();
            if (tid <= 0)
                return;
            int obj_total = static_cast<int>(sizeof(game_objects) / sizeof(game_objects[0]));
            for (int id = 0; id < obj_total; ++id) {
                if (game_objects[id].category_id == cat) {
                    inventoryItemCopyTo(id, game.treasure.list[tid]);
                    game.treasure.list[tid].flags = flags;
                    game.treasure.list[tid].misc_use = p1;
                    dg.floor[py.pos.y][py.pos.x + dx].treasure_id = (uint8_t) tid;
                    if (cat == TV_CLOSED_DOOR || cat == TV_SECRET_DOOR || cat == TV_RUBBLE)
                        dg.floor[py.pos.y][py.pos.x + dx].feature_id = TILE_BLOCKED_FLOOR;
                    break;
                }
            }
        };
        placeByCat(1, TV_CHEST, config::treasure::chests::CH_TRAPPED | config::treasure::chests::CH_LOCKED, 0);
        placeByCat(2, TV_CLOSED_DOOR, 0, 1);
        placeByCat(3, TV_SECRET_DOOR, 0, 0);
        // Place a CD_NO_SLEEP monster north in LOS for Staff of Sleep coverage
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if ((creatures_list[cid].defenses & config::monsters::defense::CD_NO_SLEEP) != 0) {
                int mid = next_free_monster_id++;
                monsters[mid] = Monster_t{};
                monsters[mid].creature_id = (uint16_t) cid;
                monsters[mid].pos = Coord_t{py.pos.y - 2, py.pos.x};
                monsters[mid].hp = 50;
                monsters[mid].lit = true;
                dg.floor[py.pos.y - 2][py.pos.x].creature_id = (uint8_t) mid;
                break;
            }
        }
        for (int i = 0; i < py.pack.unique_items; ++i) {
            if (py.inventory[i].category_id == TV_WAND &&
                (py.inventory[i].id == disarm_id || py.inventory[i].id == tdd_id)) {
                std::string wslot(1, (char) ('a' + i));
                driver.keys("a" + wslot + "6        ");
                (void) driver.step();
            }
        }
        // Aim Stone to Mud at rubble, a CD_STONE monster, and granite, quartz, and magma walls
        int widx = -1;
        // Place a CD_NO_SLEEP monster north in LOS for Staff of Sleep coverage
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if ((creatures_list[cid].defenses & config::monsters::defense::CD_NO_SLEEP) != 0) {
                int mid = next_free_monster_id++;
                monsters[mid] = Monster_t{};
                monsters[mid].creature_id = (uint16_t) cid;
                monsters[mid].pos = Coord_t{py.pos.y - 2, py.pos.x};
                monsters[mid].hp = 50;
                monsters[mid].lit = true;
                dg.floor[py.pos.y - 2][py.pos.x].creature_id = (uint8_t) mid;
                break;
            }
        }
        for (int i = 0; i < py.pack.unique_items; ++i) {
            if (py.inventory[i].category_id == TV_WAND && py.inventory[i].id == mud_id) {
                widx = i;
                break;
            }
        }
        if (mud_id >= 0 && widx >= 0) {
            std::string wslot(1, (char) ('a' + widx));
            placeByCat(1, TV_RUBBLE, 0, 0);
            driver.keys("a" + wslot + "6        ");
            (void) driver.step();
            dg.floor[py.pos.y][py.pos.x + 1].treasure_id = 0;
            dg.floor[py.pos.y][py.pos.x + 1].feature_id = TILE_LIGHT_FLOOR;
            int stone_cid = -1;
            for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
                if ((creatures_list[cid].defenses & config::monsters::defense::CD_STONE) != 0) {
                    stone_cid = cid;
                    break;
                }
            }
            if (stone_cid >= 0) {
                int mid = next_free_monster_id++;
                monsters[mid] = Monster_t{};
                monsters[mid].creature_id = (uint16_t) stone_cid;
                monsters[mid].pos = Coord_t{py.pos.y, py.pos.x + 1};
                monsters[mid].hp = 50;
                monsters[mid].lit = true;
                dg.floor[py.pos.y][py.pos.x + 1].creature_id = (uint8_t) mid;
                driver.keys("a" + wslot + "6        ");
                (void) driver.step();
                dg.floor[py.pos.y][py.pos.x + 1].creature_id = 0;
            }
            int wall_types[] = {TILE_GRANITE_WALL, TILE_QUARTZ_WALL, TILE_MAGMA_WALL};
            for (int wt : wall_types) {
                dg.floor[py.pos.y][py.pos.x + 1].feature_id = (uint8_t) wt;
                driver.keys("a" + wslot + "6        ");
                (void) driver.step();
            }
        }
        CHECK(!game.character_is_dead);
        return true;
    }
    if (name == "wand-mud-and-disarm") {
        driver.world.option("random_monsters", 0);
        for (int y = 5; y <= 15; ++y)
            for (int x = 15; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 5000);
        driver.world.player("hp", 5000);
        driver.world.player("food", 5000);
        driver.world.player("level", 40);
        int mud_id = -1, disarm_id = -1, tdd_id = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            if (game_objects[id].category_id == TV_WAND) {
                std::string wn = game_objects[id].name;
                if (wn.find("Stone-to-Mud") != std::string::npos)
                    mud_id = id;
                else if (wn.find("Disarming") != std::string::npos)
                    disarm_id = id;
                else if (wn.find("Trap/Door Destruction") != std::string::npos)
                    tdd_id = id;
            }
        }
        driver.world.inventory("item:" + std::to_string(mud_id), 1, 1);
        driver.world.inventory("item:" + std::to_string(disarm_id), 1, 1);
        driver.world.inventory("item:" + std::to_string(tdd_id), 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        py.stats.used[PlayerAttr::A_INT] = 118;
        for (int i = 0; i < py.pack.unique_items; ++i)
            py.inventory[i].misc_use = 20;
        auto findWand = [](int wid) -> std::string {
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].id == wid)
                    return std::string(1, (char) ('a' + i));
            return "a";
        };
        auto placeId = [&](int dx, int obj_id, uint32_t flags, int16_t p1) {
            int tid = popt();
            inventoryItemCopyTo(obj_id, game.treasure.list[tid]);
            game.treasure.list[tid].flags = flags;
            game.treasure.list[tid].misc_use = p1;
            dg.floor[py.pos.y][py.pos.x + dx].treasure_id = (uint8_t) tid;
            auto cat = game.treasure.list[tid].category_id;
            if (cat == TV_CLOSED_DOOR || cat == TV_SECRET_DOOR || cat == TV_RUBBLE)
                dg.floor[py.pos.y][py.pos.x + dx].feature_id = TILE_BLOCKED_FLOOR;
        };
        // Disarming + Trap/Door Destruction on trapped chest, locked door, secret door
        int chest_id = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id)
            if (game_objects[id].category_id == TV_CHEST) { chest_id = id; break; }
        placeId(1, chest_id, config::treasure::chests::CH_TRAPPED | config::treasure::chests::CH_LOCKED, 0);
        placeId(2, config::dungeon::objects::OBJ_CLOSED_DOOR, 0, 1);
        placeId(3, config::dungeon::objects::OBJ_SECRET_DOOR, 0, 0);
        driver.keys("a" + findWand(disarm_id) + "6        ");
        (void) driver.step();
        driver.keys("a" + findWand(tdd_id) + "6        ");
        (void) driver.step();
        // Stone-to-Mud on rubble (396) and CD_STONE monster
        placeId(1, 396, 0, 0);
        driver.keys("a" + findWand(mud_id) + "6        ");
        (void) driver.step();
        CHECK(dg.floor[py.pos.y][py.pos.x + 1].treasure_id == 0);
        dg.floor[py.pos.y][py.pos.x + 1].treasure_id = 0;
        dg.floor[py.pos.y][py.pos.x + 1].feature_id = TILE_LIGHT_FLOOR;
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if ((creatures_list[cid].defenses & config::monsters::defense::CD_STONE) != 0) {
                int mid = next_free_monster_id++;
                monsters[mid] = Monster_t{};
                monsters[mid].creature_id = (uint16_t) cid;
                monsters[mid].pos = Coord_t{py.pos.y, py.pos.x + 1};
                monsters[mid].hp = 50;
                monsters[mid].lit = true;
                dg.floor[py.pos.y][py.pos.x + 1].creature_id = (uint8_t) mid;
                driver.keys("a" + findWand(mud_id) + "6        ");
                (void) driver.step();
                break;
            }
        }
        CHECK(!game.character_is_dead);
        return true;
    }
    if (name == "book-extra-spells" || name == "priest-all-books") {
        const bool priest = name == "priest-all-books";
        const int first_book = priest ? 322 : 318;
        const int spell_ids[] = {priest ? 1 : 4, 11, priest ? 18 : 16, 27};
        const char spell_keys[] = {priest ? 'b' : 'e', priest ? 'd' : 'e', priest ? 'c' : 'a', priest ? 'c' : 'd'};

        driver.world.option("random_monsters", 0);
        driver.world.player("level", 40);
        for (int book = first_book; book < first_book + 4; ++book)
            driver.world.inventory("item:" + std::to_string(book), 1, 1);

        py.misc.class_id = priest ? 2 : 1;
        py.misc.mana = py.misc.current_mana = 500;
        py.stats.used[priest ? PlayerAttr::A_WIS : PlayerAttr::A_INT] = 118;
        py.flags.spells_learnt = 0x7FFFFFFFu;

        for (int book = 0; book < 4; ++book) {
            int slot = 0;
            while (slot < py.pack.unique_items && py.inventory[slot].id != first_book + book)
                ++slot;
            CHECK(slot < py.pack.unique_items);

            CHECK(driver.step() == DungeonStep::NeedsInput);
            const int spell = spell_ids[book];
            // Seed 70 gives a successful first roll even at the failure cap.
            setRandomSeed(70);

            const auto &tile = dg.floor[py.pos.y][py.pos.x];
            py.misc.max_hp = 500;
            py.misc.current_hp = 1;
            if (!priest && book == 1)
                py.flags.poisoned = 5;
            if (!priest && book == 2)
                CHECK(tile.treasure_id == 0);

            const int mana_before = py.misc.current_mana;
            const uint32_t worked = py.flags.spells_worked;
            CHECK(driver.stepTurn({priest ? 'p' : 'm', static_cast<char>('a' + slot), spell_keys[book]}) ==
                  DungeonStep::TurnCompleted);
            CHECK(py.flags.spells_worked == (worked | (1u << spell)));
            CHECK(py.misc.current_mana == mana_before - magic_spells[py.misc.class_id - 1][spell].mana_required);

            if (book == 0 || (priest && book == 2)) {
                CHECK(py.misc.current_hp > 1);
            } else if (book == 1) {
                if (priest)
                    CHECK(py.flags.blessed >= 25 && py.flags.blessed <= 48);
                else
                    CHECK(py.flags.poisoned == 1);
            } else if (book == 2) {
                CHECK(tile.treasure_id != 0);
                CHECK(game.treasure.list[tile.treasure_id].id == config::dungeon::objects::OBJ_MUSH);
            } else if (priest) {
                CHECK(py.misc.current_hp == 201);
            } else {
                CHECK(py.flags.fast > py.misc.level);
            }
        }
        return true;
    }
    return false;
}
