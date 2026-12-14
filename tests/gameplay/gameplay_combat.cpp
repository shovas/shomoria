// SPDX-License-Identifier: GPL-3.0-or-later
#include "gameplay_common.h"
#include <sstream>

bool runCombatScenario(GameDriver &driver, const std::string &name, Coord_t start) {
    (void) driver;
    (void) start;
    if (name == "bash-monster-kill" || name == "bash-monster-stun" || name == "bash-monster-stun-cap" || name == "bash-monster-max-hp-stun" ||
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
        return true;
    }
    if (name == "jam-door-no-spikes" || name == "jam-door-with-spikes" || name == "jam-door-locked-single-spike" || name == "jam-door-monster-blocks" ||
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
        return true;
    }
    if (name == "combat-hit" || name == "combat-miss" || name == "combat-confuse") {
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
        return true;
    }
    if (name == "combat-kill") {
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
        return true;
    }
    if (name == "combat-arrow-consume") {
        int monster_id = addCombatant(driver, "giant_white_centipede", 100, 500);
        monsters[monster_id].speed = 0;
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        auto &wielded = py.inventory[PlayerEquipment::Wield];
        inventoryItemCopyTo(WorldBuilder::itemId("arrow"), wielded);
        wielded.items_count = 1;
        py.equipment_count = 1;
        py.pack.weight += wielded.weight;
        py.misc.plusses_to_hit = 100;
        const int initial_hp = monsters[monster_id].hp;
        setRandomSeed(16);
        driver.keys("6          ");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(monsters[monster_id].hp < initial_hp);
        CHECK(messageContains(driver, "You hit the Giant White Centipede."));
        // The single wielded arrow is spent on the hit and the slot empties.
        CHECK(wielded.category_id == TV_NOTHING && py.equipment_count == 0);
        checkGameInvariants();
        return true;
    }
    if (name == "combat-negative-damage") {
        int monster_id = addCombatant(driver, "giant_white_centipede", 100, 500);
        monsters[monster_id].speed = 0;
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        auto &wielded = py.inventory[PlayerEquipment::Wield];
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), wielded);
        wielded.to_damage = -100;
        py.equipment_count = 1;
        py.pack.weight += wielded.weight;
        playerRecalculateBonuses();
        py.misc.plusses_to_hit = 100;
        const int initial_hp = monsters[monster_id].hp;
        setRandomSeed(16);
        driver.keys("6          ");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(messageContains(driver, "You hit the Giant White Centipede."));
        // Negative total damage is clamped to zero.
        CHECK(monsters[monster_id].hp == initial_hp);
        checkGameInvariants();
        return true;
    }
    if (name == "combat-confuse-immune") {
        int monster_id = addCombatant(driver, "skeleton_orc", 100, 500);
        monsters[monster_id].speed = 0;
        py.flags.confuse_monster = true;
        py.misc.plusses_to_hit = 100;
        const int initial_hp = monsters[monster_id].hp;
        prepareCombatAction(driver, 16, "6");
        CHECK(monsters[monster_id].hp < initial_hp);
        CHECK(!py.flags.confuse_monster);
        CHECK(messageContains(driver, "Your hands stop glowing."));
        CHECK(messageContains(driver, "is unaffected."));
        CHECK(monsters[monster_id].confused_amount == 0);
        checkGameInvariants();
        return true;
    }
    if (name == "combat-confuse-extend") {
        int monster_id = addCombatant(driver, "kobold", 100, 500);
        monsters[monster_id].speed = 0;
        monsters[monster_id].confused_amount = 4;
        py.flags.confuse_monster = true;
        py.misc.plusses_to_hit = 100;
        const int initial_hp = monsters[monster_id].hp;
        prepareCombatAction(driver, 16, "6");
        CHECK(monsters[monster_id].hp < initial_hp);
        CHECK(!py.flags.confuse_monster);
        CHECK(messageContains(driver, "appears confused."));
        // A successful hit extends the existing confusion by three turns.
        CHECK(monsters[monster_id].confused_amount == 7);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-attack-sustained-effects") {
        int monster_id = addCombatant(driver, "kobold", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.ac = -100;
        const int creature_id = monsters[monster_id].creature_id;
        const Coord_t target = monsters[monster_id].pos;
        auto strike = [&](uint8_t attack_id, const char *expected) {
            creatures_list[creature_id].damage[0] = attack_id;
            for (uint32_t seed = 1; seed <= 200; ++seed) {
                auto &monster = monsters[monster_id];
                if ((monster.pos.y != target.y || monster.pos.x != target.x) && dg.floor[monster.pos.y][monster.pos.x].creature_id == monster_id)
                    dg.floor[monster.pos.y][monster.pos.x].creature_id = 0;
                monster.pos = target;
                dg.floor[target.y][target.x].creature_id = (uint8_t) monster_id;
                monster.sleep_count = 0;
                py.misc.current_hp = py.misc.max_hp;
                const size_t before = driver.snapshot().messages.size();
                setRandomSeed(seed);
                updateMonsters(true);
                const auto &messages = driver.snapshot().messages;
                bool hit = false;
                for (size_t i = before; i < messages.size(); ++i)
                    hit = hit || messages[i].find(expected) != std::string::npos;
                if (hit)
                    return;
            }
        };

        py.flags.sustain_str = true;
        strike(80, "You feel weaker for a moment, but it passes.");
        py.flags.sustain_dex = true;
        strike(176, "You feel clumsy for a moment, but it passes.");
        py.flags.sustain_con = true;
        strike(183, "Your body resists the effects of the disease.");
        py.flags.sustain_int = true;
        strike(184, "But your mind quickly clears.");
        CHECK(messageContains(driver, "You have trouble thinking clearly."));
        py.flags.sustain_wis = true;
        strike(185, "Your wisdom is sustained.");
        checkGameInvariants();
        return true;
    }
    if (name == "monster-attack-paralysis-outcomes") {
        int monster_id = addCombatant(driver, "kobold", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.ac = -100;
        const int creature_id = monsters[monster_id].creature_id;
        creatures_list[creature_id].damage[0] = 145;
        const Coord_t target = monsters[monster_id].pos;
        auto strike = [&]() {
            auto &monster = monsters[monster_id];
            if ((monster.pos.y != target.y || monster.pos.x != target.x) && dg.floor[monster.pos.y][monster.pos.x].creature_id == monster_id)
                dg.floor[monster.pos.y][monster.pos.x].creature_id = 0;
            monster.pos = target;
            dg.floor[target.y][target.x].creature_id = (uint8_t) monster_id;
            monster.sleep_count = 0;
            py.misc.current_hp = py.misc.max_hp;
            py.flags.free_action = false;
            setRandomSeed(70);
            updateMonsters(true);
        };

        py.misc.saving_throw = 1000;
        py.flags.paralysis = 0;
        strike();
        CHECK(messageContains(driver, "You resist the effects!"));
        CHECK(py.flags.paralysis == 0);

        py.misc.saving_throw = -100;
        strike();
        CHECK(messageContains(driver, "You are paralyzed."));
        CHECK(py.flags.paralysis > 0);

        // Already paralyzed: a failed save leaves the counter untouched.
        py.flags.paralysis = 5;
        strike();
        CHECK(py.flags.paralysis == 5);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-attack-steal-all-gold") {
        int monster_id = addCombatant(driver, "kobold", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const int creature_id = monsters[monster_id].creature_id;
        creatures_list[creature_id].damage[0] = 148;
        const Coord_t target = monsters[monster_id].pos;
        py.stats.used[PlayerAttr::A_DEX] = 0;
        py.flags.paralysis = 0;
        bool stole = false;
        for (uint32_t seed = 1; seed <= 100 && !stole; ++seed) {
            auto &monster = monsters[monster_id];
            if ((monster.pos.y != target.y || monster.pos.x != target.x) && dg.floor[monster.pos.y][monster.pos.x].creature_id == monster_id)
                dg.floor[monster.pos.y][monster.pos.x].creature_id = 0;
            monster.pos = target;
            dg.floor[target.y][target.x].creature_id = (uint8_t) monster_id;
            monster.sleep_count = 0;
            monster.distance_from_player = 1;
            py.misc.au = 1;
            setRandomSeed(seed);
            updateMonsters(true);
            stole = py.misc.au == 0;
        }
        CHECK(stole);
        CHECK(messageContains(driver, "Your purse feels lighter."));
        checkGameInvariants();
        return true;
    }
    if (name == "monster-attack-disenchant") {
        int monster_id = addCombatant(driver, "kobold", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.ac = -100;
        const int creature_id = monsters[monster_id].creature_id;
        creatures_list[creature_id].damage[0] = 204;
        const Coord_t target = monsters[monster_id].pos;
        auto &wielded = py.inventory[PlayerEquipment::Wield];
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), wielded);
        py.equipment_count = 1;
        py.pack.weight += wielded.weight;
        bool disenchanted = false;
        for (uint32_t seed = 1; seed <= 300 && !disenchanted; ++seed) {
            wielded.to_hit = 3;
            wielded.to_damage = 3;
            auto &monster = monsters[monster_id];
            if ((monster.pos.y != target.y || monster.pos.x != target.x) && dg.floor[monster.pos.y][monster.pos.x].creature_id == monster_id)
                dg.floor[monster.pos.y][monster.pos.x].creature_id = 0;
            monster.pos = target;
            dg.floor[target.y][target.x].creature_id = (uint8_t) monster_id;
            monster.sleep_count = 0;
            const size_t before = driver.snapshot().messages.size();
            setRandomSeed(seed);
            updateMonsters(true);
            const auto &messages = driver.snapshot().messages;
            for (size_t i = before; i < messages.size(); ++i)
                disenchanted = disenchanted || messages[i].find("static feeling") != std::string::npos;
        }
        CHECK(disenchanted);
        CHECK(wielded.to_hit < 3 || wielded.to_damage < 3);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-confusing-hands-extend") {
        int monster_id = addCombatant(driver, "kobold", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.ac = -100;
        const Coord_t target = monsters[monster_id].pos;
        bool extended = false;
        for (uint32_t seed = 1; seed <= 500 && !extended; ++seed) {
            auto &monster = monsters[monster_id];
            if ((monster.pos.y != target.y || monster.pos.x != target.x) && dg.floor[monster.pos.y][monster.pos.x].creature_id == monster_id)
                dg.floor[monster.pos.y][monster.pos.x].creature_id = 0;
            monster.pos = target;
            dg.floor[target.y][target.x].creature_id = (uint8_t) monster_id;
            monster.sleep_count = 0;
            monster.confused_amount = 4;
            py.flags.confuse_monster = true;
            py.misc.current_hp = py.misc.max_hp;
            setRandomSeed(seed);
            updateMonsters(true);
            extended = !py.flags.confuse_monster && monsters[monster_id].confused_amount == 6;
        }
        CHECK(extended);
        CHECK(!py.flags.confuse_monster);
        CHECK(messageContains(driver, "appears confused"));
        checkGameInvariants();
        return true;
    }
    if (name == "monster-confusing-hands-recall") {
        int monster_id = addCombatant(driver, "skeleton_orc", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.ac = -100;
        const int creature_id = monsters[monster_id].creature_id;
        const Coord_t target = monsters[monster_id].pos;
        bool recalled = false;
        for (uint32_t seed = 1; seed <= 300 && !recalled; ++seed) {
            auto &monster = monsters[monster_id];
            if ((monster.pos.y != target.y || monster.pos.x != target.x) && dg.floor[monster.pos.y][monster.pos.x].creature_id == monster_id)
                dg.floor[monster.pos.y][monster.pos.x].creature_id = 0;
            monster.pos = target;
            dg.floor[target.y][target.x].creature_id = (uint8_t) monster_id;
            monster.sleep_count = 0;
            monster.confused_amount = 0;
            py.flags.confuse_monster = true;
            py.misc.current_hp = py.misc.max_hp;
            setRandomSeed(seed);
            updateMonsters(true);
            recalled = (creature_recall[creature_id].defenses & config::monsters::defense::CD_NO_SLEEP) != 0;
        }
        CHECK(recalled);
        CHECK(messageContains(driver, "is unaffected."));
        checkGameInvariants();
        return true;
    }
    if (name == "monster-four-attacks") {
        int monster_id = addCombatant(driver, "kobold", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.ac = -100;
        const int creature_id = monsters[monster_id].creature_id;
        auto &creature = creatures_list[creature_id];
        creature.damage[1] = creature.damage[2] = creature.damage[3] = creature.damage[0];
        const int initial_hp = py.misc.current_hp;
        setRandomSeed(70);
        updateMonsters(true);
        CHECK(py.misc.current_hp < initial_hp);
        CHECK(creature_recall[creature_id].attacks[3] > 0);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-kills-player-recall") {
        int monster_id = addCombatant(driver, "kobold", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.ac = -100;
        py.misc.current_hp = 0;
        const int creature_id = monsters[monster_id].creature_id;
        setRandomSeed(70);
        updateMonsters(true);
        CHECK(game.character_is_dead);
        CHECK(creature_recall[creature_id].deaths == 1);
        return true;
    }
    if (name == "monster-spell-kills-player-recall") {
        int monster_id = addCombatant(driver, "kobold", 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        py.misc.current_hp = 0;
        py.misc.saving_throw = -100;
        const int creature_id = monsters[monster_id].creature_id;
        castMonsterSpell(monster_id, config::monsters::spells::CS_SER_WND);
        CHECK(game.character_is_dead);
        CHECK(creature_recall[creature_id].deaths >= 1);
        return true;
    }
    if (name == "monster-resting-single-attack") {
        int monster_id = addCombatant(driver, "kobold", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.ac = -100;
        monsters[monster_id].speed = 5;
        py.flags.rest = 1;
        const int creature_id = monsters[monster_id].creature_id;
        const int attacks_before = creature_recall[creature_id].attacks[0];
        setRandomSeed(70);
        updateMonsters(true);
        CHECK(creature_recall[creature_id].attacks[0] == attacks_before + 1);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-only-magic-recall") {
        int monster_id = addCombatant(driver, "kobold", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const int creature_id = monsters[monster_id].creature_id;
        creatures_list[creature_id].movement = config::monsters::move::CM_ONLY_MAGIC;
        for (int i = 0; i < 25; ++i)
            updateMonsters(true);
        CHECK(creature_recall[creature_id].attacks[0] >= 21);
        CHECK((creature_recall[creature_id].movement & config::monsters::move::CM_ONLY_MAGIC) != 0);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-aggravate-wake") {
        int monster_id = addCombatant(driver, "kobold", 100, 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.ac = -100;
        py.flags.aggravate = true;
        monsters[monster_id].lit = true;
        const int initial_hp = py.misc.current_hp;
        setRandomSeed(70);
        updateMonsters(true);
        CHECK(monsters[monster_id].sleep_count == 0);
        CHECK(py.misc.current_hp < initial_hp);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-stun-instant-recover") {
        int monster_id = addCombatant(driver, "balrog", 1000, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        monsters[monster_id].lit = true;
        monsters[monster_id].stunned_amount = 1;
        setRandomSeed(1);
        updateMonsters(true);
        CHECK(monsters[monster_id].stunned_amount == 0);
        CHECK(messageContains(driver, "recovers and glares at you"));
        return true;
    }
    if (name == "monster-dead-record-skip") {
        int monster_id = addCombatant(driver, "kobold", 100, 0);
        driver.finalizeFixture();
        monsters[monster_id].hp = -1;
        updateMonsters(true);
        // The stale record is blanked (the tile was cleared by its killer).
        CHECK(monsters[monster_id].creature_id == 0);
        return true;
    }
    if (name == "monster-cast-after-death") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("kobold", start.y, start.x + 3, 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        driver.terminal.autoPaginate(true);
        const int monster_id = dg.floor[start.y][start.x + 3].creature_id;
        CHECK(monster_id > 1);
        const Coord_t origin{start.y, start.x + 3};
        const int creature_id = monsters[monster_id].creature_id;
        creatures_list[creature_id].spells = config::monsters::spells::CS_FREQ | config::monsters::spells::CS_SER_WND;
        monsters[monster_id].lit = true;
        // Harmless melee (eat-food attack against an empty pack) so only
        // the spell can kill the player during the five moves.
        creatures_list[creature_id].damage[0] = 210;
        int kills = 0;
        for (uint32_t seed = 1; seed <= 1000 && kills < 10; ++seed) {
            game.character_is_dead = false;
            dg.generate_new_level = false;
            py.misc.current_hp = 0;
            py.misc.saving_throw = -100;
            auto &monster = monsters[monster_id];
            if ((monster.pos.y != origin.y || monster.pos.x != origin.x) && dg.floor[monster.pos.y][monster.pos.x].creature_id == monster_id)
                dg.floor[monster.pos.y][monster.pos.x].creature_id = 0;
            monster.pos = origin;
            dg.floor[origin.y][origin.x].creature_id = (uint8_t) monster_id;
            monster.sleep_count = 0;
            monster.speed = 5;
            monster.lit = true;
            setRandomSeed(seed);
            updateMonsters(true);
            kills += game.character_is_dead ? 1 : 0;
        }
        // Repeated kills guarantee the monster acts again after a lethal
        // cast on an earlier move of some trial (dead-cast and
        // dead-attack guards), not only on the final move.
        CHECK(kills >= 10);
        CHECK(game.character_is_dead);
        return true;
    }
    if (name == "monster-dies-in-wall") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("kobold", start.y, start.x + 2, 100, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.terminal.autoPaginate(true);
        const int monster_id = dg.floor[start.y][start.x + 2].creature_id;
        CHECK(monster_id > 1);
        auto &monster = monsters[monster_id];
        monster.hp = 1;
        monster.speed = 3;
        monster.sleep_count = 0;
        for (int y = monster.pos.y - 1; y <= monster.pos.y + 1; ++y)
            for (int x = monster.pos.x - 1; x <= monster.pos.x + 1; ++x)
                dg.floor[y][x].feature_id = TILE_GRANITE_WALL;
        updateMonsters(true);
        CHECK(monsters[monster_id].hp <= 0);
        CHECK(dg.floor[monster.pos.y][monster.pos.x].creature_id == 0);
        CHECK(messageContains(driver, "scream muffled by rock"));
        return true;
    }
    if (name == "monster-boundary-wall-block") {
        int monster_id = addCombatant(driver, "kobold", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        dg.floor[py.pos.y][py.pos.x].feature_id = TILE_BOUNDARY_WALL;
        const int initial_hp = py.misc.current_hp;
        setRandomSeed(70);
        updateMonsters(true);
        // The boundary tile stops the kobold's move (and its attack).
        CHECK(py.misc.current_hp == initial_hp);
        CHECK(monsters[monster_id].pos.x == py.pos.x + 1);
        dg.floor[py.pos.y][py.pos.x].feature_id = TILE_CORR_FLOOR;
        checkGameInvariants();
        return true;
    }
    if (name == "monster-cast-unknown-spell") {
        int monster_id = addCombatant(driver, "kobold", 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        const int initial_hp = py.misc.current_hp;
        castMonsterSpell(monster_id, 1u << 29);
        CHECK(messageContains(driver, "cast unknown spell."));
        CHECK(py.misc.current_hp == initial_hp);
        return true;
    }
    if (name == "monster-multiply-at-capacity") {
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        for (int y = 1; y < dg.height - 1; ++y)
            for (int x = 1; x < dg.width - 1; ++x) {
                dg.floor[y][x].feature_id = TILE_CORR_FLOOR;
                dg.floor[y][x].treasure_id = 0;
                dg.floor[y][x].creature_id = 0;
            }
        dg.floor[py.pos.y][py.pos.x].creature_id = 1;
        const int balrog_id = WorldBuilder::creatureId("balrog");
        int origin_id = -1;
        Coord_t origin{0, 0};
        for (int y = 1; y < dg.height - 1 && next_free_monster_id < MON_TOTAL_ALLOCATIONS; ++y)
            for (int x = 1; x < dg.width - 1 && next_free_monster_id < MON_TOTAL_ALLOCATIONS; ++x) {
                if (dg.floor[y][x].creature_id != 0)
                    continue;
                if (!monsterPlaceNew(Coord_t{y, x}, balrog_id, false))
                    break;
                origin_id = dg.floor[y][x].creature_id;
                origin = Coord_t{y, x};
            }
        CHECK(next_free_monster_id == MON_TOTAL_ALLOCATIONS);
        CHECK(origin_id > 1);
        // From the last-placed Balrog, a valid neighbouring tile always
        // fails to allocate: empty tiles directly, occupied tiles after
        // the (non-freeing) removal of the cannibalised target.
        for (uint32_t seed = 1; seed <= 30; ++seed) {
            setRandomSeed(seed);
            CHECK(!monsterMultiply(origin, balrog_id, origin_id));
        }
        CHECK(next_free_monster_id == MON_TOTAL_ALLOCATIONS);
        return true;
    }
    if (name == "monster-death-object-drop") {
        int monster_id = addCombatant(driver, "kobold", 1, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        Coord_t death_position = monsters[monster_id].pos;
        int creature_id = monsters[monster_id].creature_id;
        monsters[monster_id].lit = true;
        creatures_list[creature_id].movement = config::monsters::move::CM_CARRY_OBJ | config::monsters::move::CM_1D2_OBJ;
        creature_recall[creature_id].movement |= (3u << config::monsters::move::CM_TR_SHIFT);
        int result = monsterTakeHit(monster_id, 1000);
        CHECK(result == creature_id);
        CHECK(dg.floor[death_position.y][death_position.x].creature_id == 0);
        CHECK(creature_recall[creature_id].kills > 0);
        CHECK((creature_recall[creature_id].movement & config::monsters::move::CM_TREASURE) == (3u << config::monsters::move::CM_TR_SHIFT));
        int dropped_objects = 0;
        for (int y = death_position.y - 3; y <= death_position.y + 3; ++y)
            for (int x = death_position.x - 3; x <= death_position.x + 3; ++x) {
                uint8_t item_id = dg.floor[y][x].treasure_id;
                if (item_id != 0)
                    dropped_objects += game.treasure.list[item_id].category_id != TV_GOLD;
            }
        CHECK(dropped_objects > 0);
        return true;
    }
    if (name == "combat-retaliation") {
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
        return true;
    }
    if (name == "monster-breeding") {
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
        return true;
    }
    if (name == "monster-undead-flee") {
        driver.world.option("random_monsters", 0);
        driver.world.monster("skeleton_kobold", py.pos.y, py.pos.x + 1, 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        int monster_id = dg.floor[py.pos.y][py.pos.x + 1].creature_id;
        CHECK(monster_id > 1);
        Coord_t mon_start = monsters[monster_id].pos;
        monsters[monster_id].speed = 1;
        monsters[monster_id].lit = true;
        monsters[monster_id].confused_amount = 2;
        setRandomSeed(42);
        updateMonsters(true);
        CHECK(monsters[monster_id].pos.x > mon_start.x);
        CHECK(monsters[monster_id].confused_amount == 1);
        return true;
    }
    if (name == "monster-exits-wall") {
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
        return true;
    }
    if (name == "monster-spell-status-effects") {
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
        for (uint32_t spell : {config::monsters::spells::CS_LGHT_WND, config::monsters::spells::CS_HOLD_PER,
                               config::monsters::spells::CS_CONFUSE, config::monsters::spells::CS_FEAR,
                               config::monsters::spells::CS_SLOW_PER}) {
            castMonsterSpell(monster_id, spell);
            CHECK(py.misc.current_hp == initial_hp);
            CHECK(py.flags.paralysis == 0 && py.flags.confused == 0 && py.flags.afraid == 0 && py.flags.slow == 0);
        }
        CHECK(messageContains(driver, "You resist the effects of the spell."));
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
        return true;
    }
    if (name == "monster-spell-mana-drain") {
        int monster_id = addCombatant(driver, "ancient_red_dragon", 1000, 0);
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(64, ' '));
        py.misc.current_mana = 1;
        py.misc.current_mana_fraction = 123;
        int initial_hp = monsters[monster_id].hp;
        castMonsterSpell(monster_id, config::monsters::spells::CS_DRAIN_MANA);
        CHECK(py.misc.current_mana == 0);
        CHECK(py.misc.current_mana_fraction == 0);
        CHECK(monsters[monster_id].hp == initial_hp + 6);
        initial_hp = monsters[monster_id].hp;
        castMonsterSpell(monster_id, config::monsters::spells::CS_DRAIN_MANA);
        CHECK(monsters[monster_id].hp == initial_hp);
        return true;
    }
    if (name == "monster-spell-summoning") {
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
        return true;
    }
    if (name == "monster-spell-breaths") {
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
        return true;
    }
    if (name == "monster-spell-teleports") {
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
        return true;
    }
    if (name == "objects-compaction-at-capacity") {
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
        return true;
    }
    if (name == "monsters-compaction-at-capacity") {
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
        return true;
    }
    if (name == "monster-manager-edges") {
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
        return true;
    }
    if (name == "monster-winning-placement") {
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
        return true;
    }
    if (name == "monster-death-drops") {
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
        return true;
    }
    if (name == "recall-awareness-and-treasure") {
        auto recall = [&](int creature_id) {
            clearScreen();
            driver.keys(" ");
            CHECK(memoryRecall(creature_id) == ' ');
            std::istringstream screen(driver.terminal.screenText());
            std::string text, word;
            while (screen >> word)
                text += word + ' ';
            return text;
        };
        const struct {
            const char *creature;
            const char *awareness;
        } cases[] = {
            {"mean_looking_mercenary", "prefers to ignore"},
            {"squint_eyed_rogue", "pays very little attention to"},
            {"giant_black_ant", "pays little attention to"},
            {"mangy_looking_leper", "tends to overlook"},
            {"giant_yellow_centipede", "takes quite a while to see"},
            {"metallic_blue_centipede", "takes a while to see"},
            {"filthy_street_urchin", "takes quite a while to see"},
            {"novice_warrior", "is observant of"},
            {"copperhead_snake", "is vigilant for"},
            {"blubbering_idiot", "is ever vigilant for"},
        };
        for (const auto &test : cases) {
            const int id = WorldBuilder::creatureId(test.creature);
            creature_recall[id] = Recall_t{};
            creature_recall[id].wake = 255;
            if (creatures_list[id].sleep_counter == 0)
                creature_recall[id].kills = 10;
            const auto description = recall(id);
            if (description.find(test.awareness) == std::string::npos)
                throw std::runtime_error(std::string(test.creature) + ": " + description);
        }

        const int rogue = WorldBuilder::creatureId("squint_eyed_rogue");
        auto &memory = creature_recall[rogue];
        const auto quantity = 1u << config::monsters::move::CM_TR_SHIFT;
        memory.movement = config::monsters::move::CM_CARRY_OBJ | quantity;
        CHECK(recall(rogue).find("carry an object.") != std::string::npos);
        memory.movement = config::monsters::move::CM_CARRY_GOLD | quantity;
        CHECK(recall(rogue).find("carry treasure.") != std::string::npos);
        memory.movement = config::monsters::move::CM_CARRY_GOLD | (2 * quantity);
        CHECK(recall(rogue).find("carry one or two treasures.") != std::string::npos);
        CHECK(!driver.terminal.inputReady());
        return true;
    }
    if (name == "recall-display") {
        driver.world.option("random_monsters", 0);
        driver.world.player("level", 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);

        // Wizard-mode recall across diverse monster categories (Balrog, Quylthulg, Dragon, Townsman).
        game.wizard_mode = true;
        driver.keys("/By\x1b/Qy\x1b/Dy\x1b/py\x1b");
        for (int k = 0; k < 4; ++k) {
            CHECK(driver.step() == DungeonStep::ActionCompleted);
        }
        // Abort prompt.
        driver.keys("/Bn");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        game.wizard_mode = false;

        // Non-wizard recall with populated creature_recall[] covering ordinals, loot, weaknesses, and attacks.
        int dragon_id = WorldBuilder::creatureId("ancient_red_dragon");
        int townsman_id = WorldBuilder::creatureId("filthy_street_urchin");
        int quylthulg_id = WorldBuilder::creatureId("quylthulg");
        int wight_id = WorldBuilder::creatureId("barrow_wight");
        for (int id : {dragon_id, townsman_id, quylthulg_id, wight_id}) {
            creature_recall[id] = Recall_t{};
        }
        creature_recall[dragon_id].deaths = 2;
        creature_recall[dragon_id].kills = 50;
        creature_recall[dragon_id].wake = 255;
        creature_recall[dragon_id].ignore = 255;
        creature_recall[dragon_id].movement = config::monsters::move::CM_ALL_MV_FLAGS | config::monsters::move::CM_INVISIBLE |
                                              config::monsters::move::CM_OPEN_DOOR | config::monsters::move::CM_CARRY_OBJ |
                                              config::monsters::move::CM_CARRY_GOLD | (2u << config::monsters::move::CM_TR_SHIFT);
        creature_recall[dragon_id].defenses = config::monsters::defense::CD_EVIL | config::monsters::defense::CD_INFRA |
                                              config::monsters::defense::CD_NO_SLEEP | config::monsters::defense::CD_WEAKNESS;
        creature_recall[dragon_id].spells = creatures_list[dragon_id].spells | config::monsters::spells::CS_FREQ;
        for (int a = 0; a < MON_MAX_ATTACKS; ++a)
            creature_recall[dragon_id].attacks[a] = 255;

        creature_recall[townsman_id].deaths = 1;
        creature_recall[townsman_id].kills = 0;
        creature_recall[townsman_id].movement = config::monsters::move::CM_ATTACK_ONLY | config::monsters::move::CM_CARRY_OBJ |
                                                config::monsters::move::CM_SMALL_OBJ | (1u << config::monsters::move::CM_TR_SHIFT);
        creature_recall[quylthulg_id].kills = 1;
        creature_recall[quylthulg_id].movement = config::monsters::move::CM_ONLY_MAGIC;
        creature_recall[quylthulg_id].attacks[0] = 20;
        creature_recall[wight_id].kills = 20;
        creature_recall[wight_id].attacks[0] = 200;

        for (int lvl : {1, 2, 3, 8, 11, 18, 20}) {
            py.misc.level = (uint16_t) lvl;
            driver.keys(std::string("/") + (char) creatures_list[dragon_id].sprite + "y\x1b");
            CHECK(driver.step() == DungeonStep::ActionCompleted);
        }
        driver.keys(std::string("/") + (char) creatures_list[townsman_id].sprite + "y\x1b");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        driver.keys(std::string("/") + (char) creatures_list[quylthulg_id].sprite + "y\x1b");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        driver.keys(std::string("/") + (char) creatures_list[wight_id].sprite + "y\x1b");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        // Slow creatures (speed <= 0) for recall.cpp speed-adverb branches
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if (creatures_list[cid].speed <= 9) {
                creature_recall[cid] = Recall_t{};
                creature_recall[cid].kills = 1;
                creature_recall[cid].movement = config::monsters::move::CM_MOVE_NORMAL;
                driver.keys(std::string("/") + (char) creatures_list[cid].sprite + "y\x1b");
                (void) driver.step();
                if (creatures_list[cid].speed <= 8)
                    break;
            }
        }
        return true;
    }
    if (name == "recall-memory-branches") {
        driver.world.option("random_monsters", 0);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        auto recall = [&](int creature_id) {
            clearScreen();
            driver.keys(" ");
            CHECK(memoryRecall(creature_id) == ' ');
            std::istringstream screen(driver.terminal.screenText());
            std::string text, word;
            while (screen >> word)
                text += word + ' ';
            return text;
        };
        const int id = WorldBuilder::creatureId("kobold");
        const Creature_t saved_creature = creatures_list[id];
        const uint16_t saved_level = py.misc.level;
        py.misc.level = 1;
        auto reset = [&]() {
            creatures_list[id] = saved_creature;
            creature_recall[id] = Recall_t{};
        };

        // An unknown monster introduces movement with its own sentence.
        reset();
        creatures_list[id].level = 1;
        creature_recall[id].movement = config::monsters::move::CM_MOVE_NORMAL;
        CHECK(recall(id).find("It moves at normal speed") != std::string::npos);

        // Speed adverbs for very slow and very fast creatures.
        reset();
        creatures_list[id].speed = 8;
        creature_recall[id].movement = config::monsters::move::CM_MOVE_NORMAL;
        CHECK(recall(id).find("incredibly slowly") != std::string::npos);

        reset();
        creatures_list[id].speed = 14;
        creature_recall[id].movement = config::monsters::move::CM_MOVE_NORMAL;
        CHECK(recall(id).find("unbelievably quickly") != std::string::npos);

        // Non-moving monsters and pure spellcasters introduce themselves.
        reset();
        creature_recall[id].movement = config::monsters::move::CM_ATTACK_ONLY;
        CHECK(recall(id).find("does not deign to chase intruders") != std::string::npos);

        reset();
        creature_recall[id].movement = config::monsters::move::CM_ONLY_MAGIC;
        CHECK(recall(id).find("always moves and attacks by using magic") != std::string::npos);

        // Animal kill description and a singular experience value.
        reset();
        creature_recall[id].kills = 1;
        creatures_list[id].defenses = config::monsters::defense::CD_ANIMAL;
        creatures_list[id].kill_exp_value = 1;
        creatures_list[id].level = 1;
        auto text = recall(id);
        CHECK(text.find("natural") != std::string::npos);
        CHECK(text.find("worth 1.00 point for a 1st level character") != std::string::npos);

        // Breath resistance when the spell frequency is unknown.
        reset();
        creatures_list[id].spells = config::monsters::spells::CS_BR_LIGHT;
        creature_recall[id].spells = config::monsters::spells::CS_BR_LIGHT;
        CHECK(recall(id).find("It is resistant to") != std::string::npos);

        // Three weaknesses exercise both list separators.
        reset();
        const uint16_t weaknesses = config::monsters::defense::CD_FROST | config::monsters::defense::CD_FIRE | config::monsters::defense::CD_POISON;
        creatures_list[id].defenses = weaknesses;
        creature_recall[id].defenses = weaknesses;
        text = recall(id);
        CHECK(text.find("susceptible to") != std::string::npos);
        CHECK(text.find(" and ") != std::string::npos);

        // Awareness extremes for fairly and very observant creatures.
        reset();
        creatures_list[id].sleep_counter = 8;
        creature_recall[id].wake = 255;
        CHECK(recall(id).find("is fairly observant of") != std::string::npos);

        reset();
        creatures_list[id].sleep_counter = 3;
        creature_recall[id].wake = 255;
        CHECK(recall(id).find("is very observant of") != std::string::npos);

        // A frequent carrier with both random treasure bits.
        reset();
        creature_recall[id].movement = config::monsters::move::CM_CARRY_GOLD | (2u << config::monsters::move::CM_TR_SHIFT);
        creatures_list[id].movement = config::monsters::move::CM_60_RANDOM | config::monsters::move::CM_90_RANDOM;
        CHECK(recall(id).find("often carry") != std::string::npos);

        // Out-of-range attack description and damage type ids are clamped.
        reset();
        creatures_list[id].damage[0] = 1;
        creature_recall[id].attacks[0] = 255;
        monster_attacks[1].description_id = 20;
        monster_attacks[1].type_id = 0;
        monster_attacks[1].dice = Dice_t{0, 0};
        CHECK(recall(id).find("It can") != std::string::npos);
        monster_attacks[1].description_id = 0;

        reset();
        creatures_list[id].damage[0] = 2;
        creature_recall[id].attacks[0] = 255;
        monster_attacks[2].description_id = 0;
        monster_attacks[2].type_id = 25;
        monster_attacks[2].dice = Dice_t{0, 0};
        CHECK(recall(id).find("It can") != std::string::npos);
        monster_attacks[2].type_id = 0;

        // Experience-draining attacks use "by" before the damage dice.
        reset();
        creatures_list[id].damage[0] = 3;
        creatures_list[id].level = 1;
        creature_recall[id].attacks[0] = 255;
        monster_attacks[3].description_id = 0;
        monster_attacks[3].type_id = 19;
        monster_attacks[3].dice = Dice_t{1, 1};
        CHECK(recall(id).find("by 1d1") != std::string::npos);
        monster_attacks[3].type_id = 0;
        monster_attacks[3].dice = Dice_t{0, 0};

        // Warm-blooded creatures that cannot be slept join both clauses.
        reset();
        const uint16_t warm = config::monsters::defense::CD_INFRA | config::monsters::defense::CD_NO_SLEEP;
        creatures_list[id].defenses = warm;
        creature_recall[id].defenses = warm;
        CHECK(recall(id).find("and cannot be charmed or slept") != std::string::npos);

        // Wizard-mode recall of a creature without a spell frequency.
        reset();
        creatures_list[id].spells = 0;
        game.wizard_mode = true;
        (void) recall(id);
        game.wizard_mode = false;

        // A memory with only attack knowledge is still considered known.
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid)
            creature_recall[cid] = Recall_t{};
        creature_recall[id].attacks[0] = 1;
        driver.keys("y ");
        recallMonsterAttributes((char) creatures_list[id].sprite);

        creatures_list[id] = saved_creature;
        py.misc.level = saved_level;
        checkGameInvariants();
        return true;
    }
    if (name == "monster-ai-and-attacks") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 20000);
        driver.world.player("hp", 20000);
        driver.world.player("gold", 5000);
        driver.world.player("food", 5000);
        driver.world.inventory("ration", 2);
        driver.world.inventory("item:268", 1); // flask of oil
        py.misc.mana = 100;
        py.misc.current_mana = 100;

        // Place diverse monsters around the player (poison, acid, fire, cold, drain, steal, eat, blind, confuse, paralyze, door-opener)
        const char *kinds[] = {"killer_brown_beetle", "black_ooze", "fire_spirit", "frost_giant", "ghost", "novice_rogue", "gelatinous_cube", "giant_yellow_centipede"};
        const int dy[] = {-1, -1, -1, 0, 0, 1, 1, 1};
        const int dx[] = {-1, 0, 1, -1, 1, -1, 0, 1};
        for (int i = 0; i < 8; ++i)
            driver.world.monster(kinds[i], py.pos.y + dy[i], py.pos.x + dx[i], 500, 0);
        driver.world.object("closed_door", py.pos.y, py.pos.x + 3, 1);
        driver.world.monster("orc_warrior", py.pos.y, py.pos.x + 4, 200, 0);

        CHECK(driver.step() == DungeonStep::NeedsInput);
        inventoryItemCopyTo(97, py.inventory[PlayerEquipment::Body]);
        py.equipment_count++;
        py.pack.weight += py.inventory[PlayerEquipment::Body].weight;
        inventoryItemCopyTo(266, py.inventory[PlayerEquipment::Light]);
        py.equipment_count++;
        py.pack.weight += py.inventory[PlayerEquipment::Light].weight;
        py.inventory[PlayerEquipment::Light].misc_use = 500;

        driver.enableInvariantChecks();
        for (int t = 0; t < 8; ++t) {
            py.flags.paralysis = 0;
            py.flags.confused = 0;
            py.flags.blind = 0;
            driver.keys(" " + std::string(16, ' '));
            (void) driver.step();
        }
        CHECK(py.misc.current_hp <= py.misc.max_hp);
        return true;
    }
    if (name == "monster-spells-and-movement") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 20000);
        driver.world.player("hp", 20000);
        driver.world.monster("novice_mage", py.pos.y, py.pos.x + 4, 200, 0);
        driver.world.monster("ancient_red_dragon", py.pos.y - 2, py.pos.x + 4, 500, 0);
        driver.world.monster("lich", py.pos.y + 2, py.pos.x + 4, 500, 0);
        driver.world.object("ration", py.pos.y, py.pos.x + 3, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        for (int t = 0; t < 10; ++t) {
            py.flags.paralysis = 0;
            py.flags.confused = 0;
            py.flags.blind = 0;
            driver.keys(" " + std::string(16, ' '));
            (void) driver.step();
        }
        CHECK(py.misc.current_hp <= py.misc.max_hp);
        return true;
    }
    if (name == "monster-special-behaviors") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 20000);
        driver.world.player("hp", 20000);
        driver.world.monster("green_worm_mass", py.pos.y, py.pos.x + 2, 50, 0);
        driver.world.monster("gelatinous_cube", py.pos.y, py.pos.x - 2, 200, 0);
        driver.world.object("ration", py.pos.y, py.pos.x - 1, 1);
        driver.world.monster("ghost", py.pos.y - 2, py.pos.x, 200, 0);
        driver.world.terrain(py.pos.y - 1, py.pos.x, "wall", 1);
        driver.world.monster("kobold", py.pos.y + 2, py.pos.x, 50, 0);
        driver.world.object("dagger", py.pos.y + 1, py.pos.x, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        for (int t = 0; t < 12; ++t) {
            py.flags.paralysis = 0;
            py.flags.confused = 0;
            py.flags.blind = 0;
            driver.keys(" " + std::string(16, ' '));
            (void) driver.step();
        }
        CHECK(py.misc.current_hp <= py.misc.max_hp);
        return true;
    }
    if (name == "monster-chasing-and-win") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 20000);
        driver.world.player("hp", 20000);
        driver.world.monster("balrog", py.pos.y, py.pos.x + 1, 1, 500);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[PlayerEquipment::Wield]);
        py.inventory[PlayerEquipment::Wield].to_hit = 100;
        py.inventory[PlayerEquipment::Wield].to_damage = 100;
        py.misc.level = 50;
        py.misc.bth = 500;
        py.equipment_count++;
        py.pack.weight += py.inventory[PlayerEquipment::Wield].weight;
        playerRecalculateBonuses();
        driver.keys("6   ");
        (void) driver.step();
        CHECK(game.total_winner);
        return true;
    }
    if (name == "monster-all-attack-effects") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 20000);
        driver.world.player("hp", 20000);
        driver.world.player("gold", 5000);
        driver.world.player("food", 5000);
        driver.world.inventory("ration", 2, 1);
        driver.world.inventory("dagger", 1, 1);
        driver.world.inventory("healing_potion", 2, 1);
        py.misc.exp = 1000;
        py.misc.max_exp = 1000;
        py.misc.mana = 200;
        py.misc.current_mana = 200;
        py.flags.aggravate = true;

        // Spawn diverse attackers around player + breeder with room to multiply
        const char *kinds[] = {"black_ooze", "barrow_wight", "umber_hulk", "green_naga", "quasit", "giant_yellow_centipede", "green_worm_mass", "vampire"};
        const int dy[] = {-1, -1, -1, 0, 0, 1, 1, 1};
        const int dx[] = {-1, 0, 1, -1, 1, -1, 0, 1};
        for (int i = 0; i < 8; ++i)
            driver.world.monster(kinds[i], py.pos.y + dy[i], py.pos.x + dx[i], 500, 0);

        CHECK(driver.step() == DungeonStep::NeedsInput);
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[PlayerEquipment::Wield]);
        py.inventory[PlayerEquipment::Wield].to_hit = 5;
        py.inventory[PlayerEquipment::Wield].to_damage = 5;
        inventoryItemCopyTo(97, py.inventory[PlayerEquipment::Body]);
        py.inventory[PlayerEquipment::Body].to_ac = 5;
        py.equipment_count += 2;
        py.pack.weight += py.inventory[PlayerEquipment::Wield].weight + py.inventory[PlayerEquipment::Body].weight;

        driver.enableInvariantChecks();
        for (int t = 0; t < 20; ++t) {
            py.flags.paralysis = 0;
            py.flags.confused = 0;
            py.flags.blind = 0;
            py.flags.afraid = 0;
            driver.keys(" " + std::string(16, ' '));
            (void) driver.step();
        }
        CHECK(py.misc.current_hp <= py.misc.max_hp);
        return true;
    }
    if (name == "monster-door-and-attacks-ext") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 20000);
        driver.world.player("hp", 20000);
        // Stuck/locked door between player and orc_warrior
        driver.world.terrain(py.pos.y - 1, py.pos.x + 2, "wall", 1);
        driver.world.terrain(py.pos.y + 1, py.pos.x + 2, "wall", 1);
        driver.world.object("closed_door", py.pos.y, py.pos.x + 2, 1);
        game.treasure.list[dg.floor[py.pos.y][py.pos.x + 2].treasure_id].misc_use = -5; // stuck door
        driver.world.monster("orc_warrior", py.pos.y, py.pos.x + 3, 200, 0);
        // Fire elemental & dragon & killer beetle around player
        driver.world.monster("fire_elemental", py.pos.y - 1, py.pos.x, 500, 0);
        driver.world.monster("red_dragon_bat", py.pos.y + 1, py.pos.x, 500, 0);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        for (int t = 0; t < 15; ++t) {
            py.flags.paralysis = 0;
            py.flags.confused = 0;
            py.flags.blind = 0;
            driver.keys(" " + std::string(16, ' '));
            (void) driver.step();
        }
        CHECK(py.misc.current_hp <= py.misc.max_hp);
        return true;
    }
    if (name == "monster-attack-type-corpus") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 30000);
        driver.world.player("hp", 30000);
        driver.world.player("gold", 5000);
        driver.world.player("food", 5000);
        driver.world.inventory("ration", 5, 1);
        driver.world.inventory("dagger", 1, 1);
        py.misc.exp = 5000;
        py.misc.max_exp = 5000;
        py.misc.mana = 200;
        py.misc.current_mana = 200;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        inventoryItemCopyTo(266, py.inventory[PlayerEquipment::Light]);
        py.inventory[PlayerEquipment::Light].misc_use = 500;
        py.equipment_count += 1;
        py.pack.weight += py.inventory[PlayerEquipment::Light].weight;

        // Experience drain recalculates HP from the level table during combat.
        for (auto &base_hp : py.base_hp_levels)
            base_hp = 29000;

        // Place first creature matching each attack type 1..24 and description 1..19
        for (int pass = 0; pass < 2; ++pass) {
            int max_val = (pass == 0) ? 24 : 19;
            for (int target = 1; target <= max_val; ++target) {
                int found_cid = -1;
                for (int cid = 0; cid < MON_MAX_CREATURES && found_cid < 0; ++cid) {
                    for (int a = 0; a < MON_MAX_ATTACKS; ++a) {
                        int atk = creatures_list[cid].damage[a];
                        if (atk <= 0)
                            continue;
                        int val = (pass == 0) ? monster_attacks[atk].type_id : monster_attacks[atk].description_id;
                        if (val == target) {
                            found_cid = cid;
                            break;
                        }
                    }
                }
                if (found_cid < 0)
                    continue;
                for (int y = 4; y <= 14; ++y)
                    for (int x = 14; x <= 32; ++x)
                        if (dg.floor[y][x].creature_id > 1)
                            dg.floor[y][x].creature_id = 0;
                next_free_monster_id = config::monsters::MON_MIN_INDEX_ID;
                int mid = next_free_monster_id++;
                monsters[mid] = Monster_t{};
                monsters[mid].creature_id = (uint16_t) found_cid;
                monsters[mid].hp = 500;
                monsters[mid].speed = 2;
                monsters[mid].lit = true;
                int nturns = (pass == 1 && target == 19) ? 60 : ((pass == 1 && target >= 15) ? 25 : 12);
                for (int t = 0; t < nturns; ++t) {
                    if (dg.floor[py.pos.y][py.pos.x + 1].creature_id != (uint8_t) mid) {
                        dg.floor[monsters[mid].pos.y][monsters[mid].pos.x].creature_id = 0;
                        monsters[mid].pos = Coord_t{py.pos.y, py.pos.x + 1};
                        dg.floor[py.pos.y][py.pos.x + 1].creature_id = (uint8_t) mid;
                    }
                    monsters[mid].distance_from_player = 1;
                    py.flags.paralysis = 0;
                    py.flags.confused = 0;
                    py.flags.blind = 0;
                    py.flags.afraid = 0;
                    py.flags.poisoned = 0;
                    py.flags.free_action = (t % 2 == 0);
                    for (int s = 0; s < 6; ++s) {
                        py.stats.max[s] = 118;
                        py.stats.current[s] = 118;
                        py.stats.used[s] = 118;
                    }
                    py.misc.au = 5000;
                    py.misc.max_hp = 30000;
                    py.misc.current_hp = 30000;
                    if (py.pack.unique_items == 0) {
                        Inventory_t obj{};
                        inventoryItemCopyTo(266, obj);
                        obj.items_count = 1;
                        (void) inventoryCarryItem(obj);
                    }
                    CHECK(driver.stepTurn() == DungeonStep::TurnCompleted);
                }
            }
        }
        CHECK(py.misc.max_hp == 30000);
        return true;
    }
    if (name == "monster-spell-corpus") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 16; ++y)
            for (int x = 14; x <= 34; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 30000);
        driver.world.player("hp", 30000);
        driver.world.player("food", 5000);
        driver.world.inventory("ration", 5, 1);
        py.misc.mana = 200;
        py.misc.current_mana = 200;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        inventoryItemCopyTo(266, py.inventory[PlayerEquipment::Light]);
        py.inventory[PlayerEquipment::Light].misc_use = 500;
        py.equipment_count += 1;

        // Exercise each monster spell bit (bits 4..23: teleport, wounds, status, summon, drain, breaths)
        for (int bit = 4; bit <= 23; ++bit) {
            uint32_t mask = 1u << bit;
            int found_cid = -1;
            for (int cid = 0; cid < MON_MAX_CREATURES && found_cid < 0; ++cid) {
                if ((creatures_list[cid].spells & mask) != 0)
                    found_cid = cid;
            }
            if (found_cid < 0)
                continue;
            for (int y = 4; y <= 16; ++y)
                for (int x = 14; x <= 34; ++x)
                    if (dg.floor[y][x].creature_id > 1)
                        dg.floor[y][x].creature_id = 0;
            next_free_monster_id = config::monsters::MON_MIN_INDEX_ID;
            int mid = next_free_monster_id++;
            monsters[mid] = Monster_t{};
            monsters[mid].creature_id = (uint16_t) found_cid;
            monsters[mid].pos = Coord_t{py.pos.y, py.pos.x + 2};
            monsters[mid].hp = 500;
            monsters[mid].speed = 12;
            monsters[mid].distance_from_player = 2;
            monsters[mid].lit = true;
            dg.floor[py.pos.y][py.pos.x + 2].creature_id = (uint8_t) mid;

            // Place a dummy monster adjacent to player so breath/area effects hit another monster too
            int did = next_free_monster_id++;
            monsters[did] = Monster_t{};
            monsters[did].creature_id = 0;
            monsters[did].pos = Coord_t{py.pos.y + 1, py.pos.x};
            monsters[did].hp = 100;
            monsters[did].speed = 1;
            monsters[did].distance_from_player = 1;
            monsters[did].lit = true;
            dg.floor[py.pos.y + 1][py.pos.x].creature_id = (uint8_t) did;

            for (int t = 0; t < 20; ++t) {
                py.flags.paralysis = 0;
                py.flags.confused = 0;
                py.flags.blind = 0;
                py.flags.afraid = 0;
                py.flags.slow = 0;
                py.misc.current_hp = py.misc.max_hp;
                py.misc.current_mana = py.misc.mana;
                (void) driver.stepTurn();
                if (game.character_is_dead)
                    break;
            }
        }
        CHECK(!game.character_is_dead);
        return true;
    }
    if (name == "monster-multiply-eats-processed-prey" || name == "monster-multiply-eats-pending-prey") {
        const bool processed = name == "monster-multiply-eats-processed-prey";
        const Coord_t parent{start.y, start.x + 3};
        const Coord_t prey{start.y, start.x + 4};
        if (processed) {
            driver.world.monster("blubbering_icky_thing", parent.y, parent.x, 20, 0);
            driver.world.monster("giant_white_centipede", prey.y, prey.x, 20, 0);
        } else {
            driver.world.monster("giant_white_centipede", prey.y, prey.x, 20, 0);
            driver.world.monster("blubbering_icky_thing", parent.y, parent.x, 20, 0);
        }
        driver.finalizeFixture();
        auto &parent_tile = dg.floor[parent.y][parent.x];
        auto &prey_tile = dg.floor[prey.y][prey.x];
        const int parent_id = parent_tile.creature_id;
        const int prey_id = prey_tile.creature_id;
        const int eater = monsters[parent_id].creature_id;
        CHECK((parent_id < prey_id) == processed);

        // The first candidate at this seed is the prey directly east.
        setRandomSeed(15);
        CHECK(monsterMultiply(parent, eater, parent_id));
        CHECK(prey_tile.creature_id > 1 && monsters[prey_tile.creature_id].creature_id == eater);
        if (!processed)
            CHECK(monsters[prey_id].hp == -1);
        updateMonsters(false);
        CHECK(monsters[parent_tile.creature_id].creature_id == eater);
        CHECK(monsters[prey_tile.creature_id].creature_id == eater);
        CHECK(next_free_monster_id == config::monsters::MON_MIN_INDEX_ID + 2);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-adjacent-sleep-and-wake") {
        const int sleeper = addCombatant(driver, "kobold", 40, 0);
        const Coord_t undead{start.y, start.x - 1};
        driver.world.terrain(undead.y, undead.x, "floor", 1);
        driver.world.monster("skeleton_orc", undead.y, undead.x, 40, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &kobold = monsters[sleeper];
        const int immune = dg.floor[undead.y][undead.x].creature_id;
        const auto no_sleep = config::monsters::defense::CD_NO_SLEEP;
        auto &immune_recall = creature_recall[monsters[immune].creature_id];
        auto &sleeper_recall = creature_recall[kobold.creature_id];
        CHECK(immune > sleeper && kobold.lit && monsters[immune].lit);
        CHECK((immune_recall.defenses & no_sleep) == 0 && sleeper_recall.wake == 0);

        setRandomSeed(70);
        CHECK(monsterSleep(start));
        CHECK(kobold.sleep_count == 500 && monsters[immune].sleep_count == 0);
        CHECK((immune_recall.defenses & no_sleep) != 0);
        CHECK(messageContains(driver, "Skeleton Orc is unaffected."));
        CHECK(messageContains(driver, "Kobold falls asleep."));

        dungeonDeleteMonster(immune);
        py.misc.stealth_factor = 0;
        for (int remaining = 400; remaining >= 0; remaining -= 100) {
            setRandomSeed(70);
            updateMonsters(true);
            CHECK(kobold.sleep_count == remaining);
            CHECK(sleeper_recall.wake == (remaining == 0 ? 1 : 0));
        }
        CHECK(sleeper_recall.ignore == 4);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-protection-from-evil") {
        const int attacker = addCombatant(driver, "orc_warrior", 100, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &monster = monsters[attacker];
        const auto evil = config::monsters::defense::CD_EVIL;
        auto &recall = creature_recall[monster.creature_id];
        CHECK(monster.lit && (recall.defenses & evil) == 0);
        py.misc.level = creatures_list[monster.creature_id].level;
        py.misc.ac = -100;
        py.flags.protect_evil = 10;
        const int hp = py.misc.current_hp;

        setRandomSeed(70);
        updateMonsters(true);
        CHECK(py.misc.current_hp == hp);
        CHECK(messageContains(driver, "Orc Warrior is repelled."));
        CHECK((recall.defenses & evil) != 0);

        py.flags.protect_evil = 0;
        setRandomSeed(70);
        updateMonsters(true);
        CHECK(py.misc.current_hp < hp);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-opens-locked-door" || name == "monster-opens-secret-door") {
        const bool secret = name == "monster-opens-secret-door";
        const Coord_t door{start.y, start.x + 1};
        const Coord_t origin{start.y, start.x + 2};
        const int door_id = secret ? config::dungeon::objects::OBJ_SECRET_DOOR : config::dungeon::objects::OBJ_CLOSED_DOOR;
        driver.world.object("item:" + std::to_string(door_id), door.y, door.x, 1);
        driver.world.monster("orc_warrior", origin.y, origin.x, 500, 0);
        driver.finalizeFixture();
        auto &tile = dg.floor[door.y][door.x];
        const int monster = dg.floor[origin.y][origin.x].creature_id;
        CHECK(monster > 1 && tile.treasure_id != 0);
        auto &item = game.treasure.list[tile.treasure_id];
        CHECK(item.id == door_id && tile.feature_id >= MIN_CLOSED_SPACE);

        setRandomSeed(70);
        if (!secret) {
            item.misc_use = 5;
            updateMonsters(true);
            CHECK(item.id == door_id && item.misc_use == 0);
            CHECK(tile.feature_id >= MIN_CLOSED_SPACE);
            CHECK(dg.floor[origin.y][origin.x].creature_id == monster);
        }

        updateMonsters(true);
        CHECK(item.id == config::dungeon::objects::OBJ_OPEN_DOOR);
        CHECK(tile.feature_id == TILE_CORR_FLOOR && tile.creature_id == 0);
        CHECK(dg.floor[origin.y][origin.x].creature_id == monster);

        updateMonsters(true);
        CHECK(tile.creature_id == monster && dg.floor[origin.y][origin.x].creature_id == 0);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-glyph-blocks-and-breaks") {
        const int attacker = addCombatant(driver, "green_mold", 40, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.misc.ac = -100;
        auto &player_tile = dg.floor[start.y][start.x];
        const Coord_t attacker_pos = monsters[attacker].pos;
        spellWardingGlyph();
        const int glyph = player_tile.treasure_id;
        CHECK(glyph != 0 && game.treasure.list[glyph].id == config::dungeon::objects::OBJ_SCARE_MON);
        const int hp = py.misc.current_hp;

        setRandomSeed(70);
        updateMonsters(true);
        CHECK(player_tile.treasure_id == glyph && py.misc.current_hp == hp);
        CHECK(dg.floor[attacker_pos.y][attacker_pos.x].creature_id == attacker);

        // The first protection roll at this seed is below the mold's level.
        setRandomSeed(771);
        updateMonsters(true);
        CHECK(player_tile.treasure_id == 0 && py.misc.current_hp < hp);
        CHECK(messageContains(driver, "The rune of protection is broken!"));
        CHECK(dg.floor[attacker_pos.y][attacker_pos.x].creature_id == attacker);
        checkGameInvariants();
        return true;
    }
    if (name == "monster-confusing-hands-hit" || name == "monster-confusing-hands-resisted") {
        const bool resisted = name == "monster-confusing-hands-resisted";
        const int monster = addCombatant(driver, resisted ? "skeleton_orc" : "kobold", 40, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.flags.confuse_monster = true;
        py.misc.ac = -100;
        const int previous_hp = py.misc.current_hp;
        setRandomSeed(70);
        updateMonsters(true);
        CHECK(py.misc.current_hp < previous_hp);
        CHECK(!py.flags.confuse_monster);
        CHECK((monsters[monster].confused_amount == 0) == resisted);
        CHECK(messageContains(driver, resisted ? "unaffected" : "appears confused"));
        checkGameInvariants();
        return true;
    }
    if (name == "monster-sight-and-recall") {
        const Coord_t invisible{start.y, start.x + 2};
        const Coord_t warm{start.y, start.x + 4};
        driver.world.monster("clear_icky_thing", invisible.y, invisible.x, 20, 0);
        driver.world.terrain(warm.y, warm.x, "dark_floor", 0);
        driver.world.monster("kobold", warm.y, warm.x, 20, 0);
        driver.finalizeFixture();
        const int invisible_id = dg.floor[invisible.y][invisible.x].creature_id;
        const int warm_id = dg.floor[warm.y][warm.x].creature_id;

        monsterUpdateVisibility(invisible_id);
        monsterUpdateVisibility(warm_id);
        CHECK(!monsters[invisible_id].lit && !monsters[warm_id].lit);

        py.flags.see_invisible = true;
        py.flags.see_infra = 5;
        monsterUpdateVisibility(invisible_id);
        monsterUpdateVisibility(warm_id);
        CHECK(monsters[invisible_id].lit && monsters[warm_id].lit);
        CHECK((creature_recall[monsters[invisible_id].creature_id].movement & config::monsters::move::CM_INVISIBLE) != 0);
        CHECK((creature_recall[monsters[warm_id].creature_id].defenses & config::monsters::defense::CD_INFRA) != 0);

        py.flags.status |= config::player::status::PY_BLIND;
        monsterUpdateVisibility(invisible_id);
        monsterUpdateVisibility(warm_id);
        CHECK(!monsters[invisible_id].lit && !monsters[warm_id].lit);
        return true;
    }
    if (name == "monster-trapped-in-rock-survives" || name == "monster-trapped-in-rock-dies") {
        const bool survives = name == "monster-trapped-in-rock-survives";
        const Coord_t target{start.y - 2, start.x};
        driver.world.terrain(target.y, target.x, "floor", 1);
        driver.world.monster("giant_white_centipede", target.y, target.x, survives ? 100 : 1, 0);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &tile = dg.floor[target.y][target.x];
        tile.feature_id = TILE_GRANITE_WALL;
        monsters[tile.creature_id].speed = 1;

        setRandomSeed(70);
        updateMonsters(true);
        if (survives) {
            CHECK(tile.creature_id > 1 && tile.feature_id <= MAX_OPEN_SPACE);
            CHECK(monsters[tile.creature_id].hp < 100);
            CHECK(messageContains(driver, "digs itself out"));
        } else {
            CHECK(tile.creature_id == 0 && tile.feature_id == TILE_GRANITE_WALL);
            CHECK(messageContains(driver, "scream muffled by rock"));
        }
        checkGameInvariants();
        return true;
    }
    if (name == "monster-door-bash-ext") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 5000);
        driver.world.player("hp", 5000);
        driver.world.player("food", 5000);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        // 1) Stuck closed door (misc_use = -1) + high-HP monster with CM_OPEN_DOOR
        int d1 = popt();
        inventoryItemCopyTo(config::dungeon::objects::OBJ_CLOSED_DOOR, game.treasure.list[d1]);
        game.treasure.list[d1].misc_use = -1;
        dg.floor[py.pos.y][py.pos.x + 1].treasure_id = (uint8_t) d1;
        dg.floor[py.pos.y][py.pos.x + 1].feature_id = TILE_BLOCKED_FLOOR;
        int opener_cid = -1, basher_cid = -1;
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if (opener_cid < 0 && (creatures_list[cid].movement & config::monsters::move::CM_OPEN_DOOR) != 0 &&
                (creatures_list[cid].movement & config::monsters::move::CM_MOVE_NORMAL) != 0)
                opener_cid = cid;
            if (basher_cid < 0 && (creatures_list[cid].movement & config::monsters::move::CM_OPEN_DOOR) == 0 &&
                (creatures_list[cid].movement & config::monsters::move::CM_MOVE_NORMAL) != 0)
                basher_cid = cid;
        }
        int m1 = next_free_monster_id++;
        monsters[m1] = Monster_t{};
        monsters[m1].creature_id = (uint16_t) opener_cid;
        monsters[m1].pos = Coord_t{py.pos.y, py.pos.x + 2};
        monsters[m1].hp = 500;
        monsters[m1].speed = 5;
        monsters[m1].lit = true;
        dg.floor[py.pos.y][py.pos.x + 2].creature_id = (uint8_t) m1;

        // 2) Closed door (misc_use = 0) + high-HP monster without CM_OPEN_DOOR
        int d2 = popt();
        inventoryItemCopyTo(config::dungeon::objects::OBJ_CLOSED_DOOR, game.treasure.list[d2]);
        game.treasure.list[d2].misc_use = 0;
        dg.floor[py.pos.y][py.pos.x - 1].treasure_id = (uint8_t) d2;
        dg.floor[py.pos.y][py.pos.x - 1].feature_id = TILE_BLOCKED_FLOOR;
        int m2 = next_free_monster_id++;
        monsters[m2] = Monster_t{};
        monsters[m2].creature_id = (uint16_t) basher_cid;
        monsters[m2].pos = Coord_t{py.pos.y, py.pos.x - 2};
        monsters[m2].hp = 500;
        monsters[m2].speed = 5;
        monsters[m2].lit = true;
        dg.floor[py.pos.y][py.pos.x - 2].creature_id = (uint8_t) m2;

        for (int t = 0; t < 15; ++t) {
            py.misc.current_hp = py.misc.max_hp;
            (void) driver.stepTurn();
        }
        // 3) Glyph of Warding protection (monster.cpp:542-559)
        int rtid = popt();
        inventoryItemCopyTo(config::dungeon::objects::OBJ_SCARE_MON, game.treasure.list[rtid]);
        dg.floor[py.pos.y][py.pos.x].treasure_id = (uint8_t) rtid;
        int m4 = next_free_monster_id++;
        monsters[m4] = Monster_t{};
        monsters[m4].creature_id = (uint16_t) WorldBuilder::creatureId("balrog");
        monsters[m4].pos = Coord_t{py.pos.y - 1, py.pos.x};
        monsters[m4].hp = 500;
        monsters[m4].speed = 3;
        monsters[m4].lit = true;
        dg.floor[py.pos.y - 1][py.pos.x].creature_id = (uint8_t) m4;
        int m5 = next_free_monster_id++;
        monsters[m5] = Monster_t{};
        monsters[m5].creature_id = (uint16_t) WorldBuilder::creatureId("kobold");
        monsters[m5].pos = Coord_t{py.pos.y + 1, py.pos.x};
        monsters[m5].hp = 50;
        monsters[m5].speed = 3;
        monsters[m5].lit = true;
        dg.floor[py.pos.y + 1][py.pos.x].creature_id = (uint8_t) m5;
        for (int t = 0; t < 10; ++t) {
            py.misc.current_hp = py.misc.max_hp;
            (void) driver.stepTurn();
        }
        // 4) Multiplying monster in open floor
        for (int cid = 0; cid < MON_MAX_CREATURES; ++cid) {
            if ((creatures_list[cid].movement & config::monsters::move::CM_MULTIPLY) != 0) {
                int m3 = next_free_monster_id++;
                monsters[m3] = Monster_t{};
                monsters[m3].creature_id = (uint16_t) cid;
                monsters[m3].pos = Coord_t{py.pos.y + 2, py.pos.x};
                monsters[m3].hp = 100;
                monsters[m3].speed = 3;
                monsters[m3].lit = true;
                dg.floor[py.pos.y + 2][py.pos.x].creature_id = (uint8_t) m3;
                for (int t = 0; t < 20; ++t) {
                    py.flags.rest = 0;
                    py.misc.current_hp = py.misc.max_hp;
                    (void) driver.stepTurn();
                }
                break;
            }
        }
        CHECK(!game.character_is_dead);
        return true;
    }
    return false;
}
