// SPDX-License-Identifier: GPL-3.0-or-later
#include "gameplay_common.h"

bool runItemsScenario(GameDriver &driver, const std::string &name, Coord_t start) {
    (void) driver;
    (void) start;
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
                int offset = objectPositionOffset(food.category_id, food.sub_category_id);
                if (offset >= 0) {
                    int known_id = (offset << 6) + (food.sub_category_id & (ITEM_SINGLE_STACK_MIN - 1));
                    objects_identified[known_id] &= (uint8_t) ~config::identification::OD_KNOWN1;
                }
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
        return true;
    }
    if (name == "game-inventory-command-resume") {
        driver.world.inventory("arrow", 1);
        game.doing_inventory_command = 'i';
        driver.enableInvariantChecks();
        driver.keys(std::string(1, ESCAPE));
        DungeonStep result = driver.step();
        CHECK(result == DungeonStep::ActionCompleted || result == DungeonStep::TurnCompleted);
        CHECK(game.doing_inventory_command == 0);
        checkGameInvariants();
        return true;
    }
    if (name == "inventory-drop-core") {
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
        return true;
    }
    if (name == "inventory-attacks") {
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
                if (randomNumber(100) < (int) chance)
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
        return true;
    }
    if (name == "item-description-corpus") {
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
        return true;
    }
    if (name == "item-identification-state") {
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
        return true;
    }
    if (name.rfind("item-inscribe-", 0) == 0) {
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
        return true;
    }
    if (name == "equipment-wield") {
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
        return true;
    }
    if (name == "lamp-refill-not-lamp" || name == "lamp-refill-no-oil" || name == "lamp-refill-less-half" || name == "lamp-refill-half" ||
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
        return true;
    }
    if (name.rfind("scroll-", 0) == 0) {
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
                             : name == "scroll-identify" || name == "scroll-identify-scroll" || name == "scroll-identify-cancel"     ? 176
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
        return true;
    }
    if (name.rfind("staff-", 0) == 0 || name.rfind("wand-", 0) == 0) {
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
        return true;
    }
    if (name.rfind("quaff-", 0) == 0) {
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
        return true;
    }
    if (name.rfind("eat-", 0) == 0) {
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
        return true;
    }
    if (name == "throw-hidden-kill" || name == "throw-visible-kill" || name == "throw-negative-damage" || name == "throw-range" ||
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
        return true;
    }
    if (name == "throw-empty") {
        driver.enableInvariantChecks();
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys("f");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pack.unique_items == 0);
        CHECK(messageContains(driver, "But you are not carrying anything."));
        checkGameInvariants();
        return true;
    }
    if (name == "throw-cancel-item" || name == "throw-cancel-direction") {
        driver.world.inventory("arrow", 2);
        driver.enableInvariantChecks();
        int initial_weight = py.pack.weight;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(name == "throw-cancel-item" ? std::string("f") + '\x1b' : std::string("fa") + '\x1b');
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].items_count == 2);
        CHECK(py.pack.weight == initial_weight);
        checkGameInvariants();
        return true;
    }
    if (name == "throw-arrow-hit" || name == "throw-arrow-miss") {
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
        return true;
    }
    if (name == "ui-inventory-commands") {
        driver.world.option("random_monsters", 0);
        auto itemByCat = [](int cat) -> std::string {
            for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id)
                if (game_objects[id].category_id == cat)
                    return "item:" + std::to_string(id);
            return "dagger";
        };
        driver.world.inventory("dagger", 1, 1);
        driver.world.inventory(itemByCat(TV_SOFT_ARMOR), 1, 1);
        driver.world.inventory(itemByCat(TV_RING), 1, 1);
        driver.world.inventory(itemByCat(TV_AMULET), 1, 1);
        driver.world.inventory(itemByCat(TV_LIGHT), 1, 1);
        driver.world.inventory("ration", 3, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        auto findCat = [](int cat) -> std::string {
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].category_id == cat)
                    return std::string(1, (char) ('a' + i));
            return "a";
        };
        driver.keys("w" + findCat(TV_LIGHT) + "  ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_SWORD) + "  ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_SOFT_ARMOR) + "  ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_AMULET) + "  ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_RING) + "l  ");
        (void) driver.step();
        driver.keys("x  ");
        (void) driver.step();
        driver.keys("ta  ");
        (void) driver.step();
        driver.keys("d" + findCat(TV_FOOD) + "1\n  ");
        (void) driver.step();
        driver.keys("ie\x1b");
        (void) driver.step();
        CHECK(py.pack.unique_items <= 6);
        return true;
    }
    if (name == "throw-missiles-and-oil") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.inventory("item:79", 1, 1);  // Sling
        driver.world.inventory("item:82", 5, 1);  // Pebbles
        driver.world.inventory("item:75", 1, 1);  // Long Bow
        driver.world.inventory("item:80", 5, 1);  // Arrows
        driver.world.inventory("item:78", 1, 1);  // Heavy Crossbow
        driver.world.inventory("item:81", 5, 1);  // Bolts
        driver.world.inventory("item:268", 2, 1); // Flask of Oil
        driver.world.monster("giant_white_centipede", py.pos.y, py.pos.x + 3, 500, 500);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        auto findSub = [](int cat, int misc_use) -> std::string {
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].category_id == cat && (misc_use < 0 || py.inventory[i].misc_use == misc_use))
                    return std::string(1, (char) ('a' + i));
            return "a";
        };
        driver.keys("w" + findSub(TV_BOW, 1) + "  ");
        (void) driver.step();
        driver.keys("f" + findSub(TV_SLING_AMMO, -1) + "6  ");
        (void) driver.step();
        driver.keys("w" + findSub(TV_BOW, 3) + "  ");
        (void) driver.step();
        driver.keys("f" + findSub(TV_ARROW, -1) + "6  ");
        (void) driver.step();
        driver.keys("w" + findSub(TV_BOW, 6) + "  ");
        (void) driver.step();
        driver.keys("f" + findSub(TV_BOLT, -1) + "6  ");
        (void) driver.step();
        driver.keys("f" + findSub(TV_FLASK, -1) + "6  ");
        (void) driver.step();
        CHECK(dg.floor[py.pos.y][py.pos.x + 3].creature_id != 0 || messageContains(driver, "hits") || messageContains(driver, "misses"));
        return true;
    }
    if (name == "item-description-corpus-ext") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        obj_desc_t desc{};
        const int categories[] = {TV_CHEST, TV_SLING_AMMO, TV_BOLT, TV_ARROW, TV_SPIKE, TV_LIGHT, TV_BOW, TV_HAFTED,
                                  TV_POLEARM, TV_SWORD, TV_DIGGING, TV_BOOTS, TV_GLOVES, TV_CLOAK, TV_HELM, TV_SHIELD,
                                  TV_HARD_ARMOR, TV_SOFT_ARMOR, TV_AMULET, TV_RING, TV_STAFF, TV_WAND, TV_SCROLL1,
                                  TV_POTION1, TV_FLASK, TV_FOOD, TV_MAGIC_BOOK, TV_PRAYER_BOOK};
        for (int cat : categories) {
            for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
                if (game_objects[id].category_id == cat) {
                    Inventory_t item{};
                    inventoryItemCopyTo(id, item);
                    item.identification = 0;
                    itemDescription(desc, item, true);
                    item.identification = config::identification::ID_KNOWN2 | config::identification::ID_MAGIK | config::identification::ID_DAMD;
                    item.special_name_id = SpecialNameIds::SN_SD;
                    item.to_hit = 3;
                    item.to_damage = 2;
                    item.to_ac = 4;
                    item.items_count = 3;
                    itemReplaceInscription(item, "ego");
                    itemDescription(desc, item, true);
                    itemDescription(desc, item, false);
                    CHECK(desc[0] != '\0');
                    break;
                }
            }
        }
        return true;
    }
    if (name == "ui-inventory-edges") {
        driver.world.option("random_monsters", 0);
        auto itemByCat = [](int cat) -> std::string {
            for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id)
                if (game_objects[id].category_id == cat)
                    return "item:" + std::to_string(id);
            return "dagger";
        };
        py.stats.used[PlayerAttr::A_STR] = 3;
        py.stats.modified[PlayerAttr::A_STR] = 3;
        // Heavy weapon (Battle Axe / Two-Handed Sword) + cursed dagger
        int heavy_id = WorldBuilder::itemId("dagger");
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id)
            if (game_objects[id].category_id == TV_SWORD && game_objects[id].weight >= 200) {
                heavy_id = id;
                break;
            }
        driver.world.inventory("item:" + std::to_string(heavy_id), 1, 1);
        driver.world.inventory(itemByCat(TV_RING), 1, 1);
        driver.world.inventory(itemByCat(TV_BOOTS), 1, 1);
        driver.world.inventory(itemByCat(TV_GLOVES), 1, 1);
        driver.world.inventory(itemByCat(TV_CLOAK), 1, 1);
        driver.world.inventory(itemByCat(TV_HELM), 1, 1);
        driver.world.inventory(itemByCat(TV_SHIELD), 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        auto findCat = [](int cat) -> std::string {
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].category_id == cat)
                    return std::string(1, (char) ('a' + i));
            return "a";
        };
        driver.keys("w" + findCat(TV_SWORD) + "  ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_RING) + "r  ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_BOOTS) + "  ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_GLOVES) + "  ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_CLOAK) + "  ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_HELM) + "  ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_SHIELD) + "  ");
        (void) driver.step();
        // Curse wielded weapon and try taking it off + exchanging
        py.inventory[PlayerEquipment::Wield].identification |= config::identification::ID_DAMD;
        driver.keys("ta  x  ");
        (void) driver.step();
        (void) driver.step();
        // Show equipment/inventory help
        driver.keys("i?\x1b");
        (void) driver.step();
        CHECK(py.equipment_count >= 6);
        return true;
    }
    if (name == "throw-missiles-ext") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.inventory("item:74", 1, 1); // Short Bow (misc_use=2)
        driver.world.inventory("item:76", 1, 1); // Composite Bow (misc_use=4)
        driver.world.inventory("item:77", 1, 1); // Light Crossbow (misc_use=5)
        driver.world.inventory("item:80", 5, 1); // Arrows
        driver.world.inventory("item:81", 5, 1); // Bolts
        driver.world.inventory("healing_potion", 2, 1);
        driver.world.monster("giant_white_centipede", py.pos.y, py.pos.x + 3, 1, 500);
        driver.world.terrain(py.pos.y, py.pos.x + 3, "dark_floor", 0);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        auto findSub = [](int cat, int misc_use) -> std::string {
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].category_id == cat && (misc_use < 0 || py.inventory[i].misc_use == misc_use))
                    return std::string(1, (char) ('a' + i));
            return "a";
        };
        driver.keys("w" + findSub(TV_BOW, 2) + "  ");
        (void) driver.step();
        driver.keys("f" + findSub(TV_ARROW, -1) + "6  ");
        (void) driver.step();
        driver.keys("w" + findSub(TV_BOW, 4) + "  ");
        (void) driver.step();
        driver.keys("f" + findSub(TV_ARROW, -1) + "6  ");
        (void) driver.step();
        driver.keys("w" + findSub(TV_BOW, 5) + "  ");
        (void) driver.step();
        driver.keys("f" + findSub(TV_BOLT, -1) + "6  ");
        (void) driver.step();
        py.flags.confused = 3;
        driver.keys("f" + findSub(TV_POTION1, -1) + "  ");
        (void) driver.step();
        // Surround player with floor objects so thrown item disappears when landing
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if ((dy != 0 || dx != 0) && dg.floor[py.pos.y + dy][py.pos.x + dx].treasure_id == 0) {
                    int tid = popt();
                    dg.floor[py.pos.y + dy][py.pos.x + dx].treasure_id = (uint8_t) tid;
                    inventoryItemCopyTo(WorldBuilder::itemId("ration"), game.treasure.list[tid]);
                }
        py.flags.confused = 0;
        driver.keys("f" + findSub(TV_POTION1, -1) + "6  ");
        (void) driver.step();
        CHECK(py.pack.unique_items <= 6);
        return true;
    }
    if (name == "ui-inventory-submenus") {
        driver.world.option("random_monsters", 0);
        driver.world.inventory("dagger", 1, 1);
        driver.world.inventory("ration", 2, 1);
        itemReplaceInscription(py.inventory[0], "w1");
        itemReplaceInscription(py.inventory[1], "d1");
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        // Exercise inventory menu subcommands: i -> w -> a -> t -> a -> x -> d -> b -> 1 -> ESC
        driver.keys("iwat ax db1\n \x1b");
        for (int k = 0; k < 5; ++k)
            (void) driver.step();
        // Exercise equipment menu subcommands: e -> ? -> i -> * -> ESC
        driver.keys("e?i*\x1b");
        (void) driver.step();
        CHECK(py.pack.unique_items <= 2);
        return true;
    }
    if (name == "identify-dungeon-symbols") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        const char symbols[] = "#\"$&;^|.+':<>*%,~!?/=\\_-()[]{}@ABCDEFGHJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ";
        for (char sym : symbols) {
            if (sym == '\0')
                continue;
            driver.keys(std::string("/") + sym);
            (void) driver.step();
        }
        config::options::highlight_seams = true;
        driver.keys("/%");
        (void) driver.step();
        config::options::highlight_seams = false;
        CHECK(driver.terminal.trace.size() > 0);
        return true;
    }
    if (name == "ui-inventory-wield-cursed-weapon") {
        driver.world.inventory("dagger", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &weapon = py.inventory[0];
        weapon.flags |= config::treasure::flags::TR_CURSED;
        CHECK((weapon.identification & config::identification::ID_DAMD) == 0);
        const int item_id = weapon.id;
        const int weight = py.pack.weight;

        driver.keys(std::string("An") + ESCAPE);
        inventoryExecuteCommand('w');
        CHECK(game.player_free_turn && py.pack.unique_items == 1 && py.equipment_count == 0);
        CHECK(!driver.terminal.inputReady());

        driver.keys("a");
        inventoryExecuteCommand('w');

        const auto &wielded = py.inventory[PlayerEquipment::Wield];
        CHECK(wielded.id == item_id && inventoryItemIsCursed(wielded));
        CHECK((wielded.identification & config::identification::ID_DAMD) != 0 && wielded.cost == -1);
        CHECK(py.pack.unique_items == 0 && py.equipment_count == 1 && py.pack.weight == weight);
        CHECK(messageContains(driver, "Oops! It feels deathly cold!"));
        CHECK(!game.player_free_turn && !driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "ui-inventory-equip-stacked-torch") {
        driver.world.inventory("item:365", 3, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const int weight = py.pack.weight;
        const int fuel = py.inventory[0].misc_use;
        CHECK(py.inventory[0].items_count == 3);

        driver.keys("a");
        inventoryExecuteCommand('w');

        const auto &light = py.inventory[PlayerEquipment::Light];
        CHECK(light.id == 365 && light.items_count == 1 && light.misc_use == fuel);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].id == light.id);
        CHECK(py.inventory[0].items_count == 2 && py.inventory[0].misc_use == fuel);
        CHECK(py.equipment_count == 1 && py.pack.weight == weight);
        CHECK(!game.player_free_turn && !driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "ui-inventory-swap-equipped-weapons" || name == "ui-inventory-drop-last-equipped") {
        const bool swap = name == "ui-inventory-swap-equipped-weapons";
        if (!swap)
            driver.world.object("ration", start.y, start.x, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &primary = py.inventory[PlayerEquipment::Wield];
        auto &auxiliary = py.inventory[PlayerEquipment::Auxiliary];
        const int dagger = WorldBuilder::itemId("dagger");
        const int broadsword = 37;
        inventoryItemCopyTo(dagger, primary);
        py.equipment_count = 1;
        py.pack.weight = primary.weight;
        if (swap) {
            inventoryItemCopyTo(broadsword, auxiliary);
            py.equipment_count++;
            py.pack.weight += auxiliary.weight;
        }
        const int weight = py.pack.weight;

        if (!swap) {
            const int existing = dg.floor[start.y][start.x].treasure_id;
            driver.keys(std::string("d") + ESCAPE);
            inventoryExecuteCommand('e');
            CHECK(game.player_free_turn && primary.id == dagger);
            CHECK(dg.floor[start.y][start.x].treasure_id == existing);
            CHECK(messageContains(driver, "There's no room to drop anything here."));
            CHECK(!driver.terminal.inputReady());
            dungeonDeleteObject(start);
        }

        driver.keys(swap ? "x" : "da");
        inventoryExecuteCommand('e');

        if (swap) {
            CHECK(primary.id == broadsword && auxiliary.id == dagger);
            CHECK(py.equipment_count == 2 && py.pack.weight == weight);
            CHECK(messageContains(driver, "Primary weapon"));
        } else {
            const int dropped = dg.floor[start.y][start.x].treasure_id;
            CHECK(dropped != 0 && game.treasure.list[dropped].id == dagger);
            CHECK(primary.category_id == TV_NOTHING && py.equipment_count == 0 && py.pack.weight == 0);
        }
        CHECK(py.pack.unique_items == 0 && !game.player_free_turn && !driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "ui-inventory-ring-hand-confirm" || name == "ui-inventory-ring-hand-cancel" ||
        name == "ui-inventory-ring-hand-left") {
        driver.world.inventory("item:142", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &left = py.inventory[PlayerEquipment::Left];
        auto &right = py.inventory[PlayerEquipment::Right];
        inventoryItemCopyTo(140, left);
        inventoryItemCopyTo(141, right);
        py.equipment_count = 2;
        py.pack.weight += left.weight + right.weight;
        const int weight = py.pack.weight;

        if (name == "ui-inventory-ring-hand-confirm")
            driver.keys("aLnRy");
        else if (name == "ui-inventory-ring-hand-cancel")
            driver.keys(std::string("a") + ESCAPE + ESCAPE);
        else
            driver.keys("al");
        inventoryExecuteCommand('w');

        CHECK(py.equipment_count == 2 && py.pack.unique_items == 1 && py.pack.weight == weight);
        if (name == "ui-inventory-ring-hand-confirm") {
            CHECK(left.id == 140 && right.id == 142 && py.inventory[0].id == 141);
            CHECK(!game.player_free_turn);
        } else if (name == "ui-inventory-ring-hand-cancel") {
            CHECK(left.id == 140 && right.id == 141 && py.inventory[0].id == 142);
            CHECK(game.player_free_turn);
        } else {
            CHECK(left.id == 142 && right.id == 141 && py.inventory[0].id == 140);
            CHECK(!game.player_free_turn);
        }
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "ui-inventory-drop-by-inscription") {
        driver.world.inventory("ration", 1, 1);
        driver.world.inventory("dagger", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const int ration = WorldBuilder::itemId("ration");
        const int slot = py.inventory[0].id == ration ? 0 : 1;
        CHECK(py.inventory[slot].id == ration);
        itemReplaceInscription(py.inventory[slot], "7");
        config::options::error_beep_sound = true;
        const int bells = driver.terminal.bells;

        driver.keys("67");
        inventoryExecuteCommand('d');

        CHECK(driver.terminal.bells == bells + 1);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].id == WorldBuilder::itemId("dagger"));
        const int dropped = dg.floor[start.y][start.x].treasure_id;
        CHECK(dropped != 0 && game.treasure.list[dropped].id == ration);
        CHECK(std::string(game.treasure.list[dropped].inscription) == "7");
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "ui-inventory-switch-to-equipment-drop") {
        driver.world.inventory("ration", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const int dagger = WorldBuilder::itemId("dagger");
        auto &wielded = py.inventory[PlayerEquipment::Wield];
        inventoryItemCopyTo(dagger, wielded);
        py.pack.weight += wielded.weight;
        py.equipment_count = 1;

        driver.keys("d/a");
        inventoryExecuteCommand('i');

        CHECK(py.equipment_count == 0 && wielded.category_id == TV_NOTHING);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].id == WorldBuilder::itemId("ration"));
        const int dropped = dg.floor[start.y][start.x].treasure_id;
        CHECK(dropped != 0 && game.treasure.list[dropped].id == dagger);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "ui-inventory-interrupted-menu") {
        driver.world.inventory("ration", 1, 1);
        driver.finalizeFixture();
        auto interrupt_drop = [] {
            game.doing_inventory_command = 'd';
            game.screen.current_screen_id = Screen::Inventory;
            screen_has_changed = true;
        };
        interrupt_drop();
        driver.keys(std::string(1, ESCAPE));
        inventoryExecuteCommand(' ');
        CHECK(game.doing_inventory_command == 0 && py.pack.unique_items == 1);
        CHECK(!driver.terminal.inputReady());

        interrupt_drop();
        driver.keys(std::string("n") + ESCAPE);
        inventoryExecuteCommand('d');
        CHECK(game.doing_inventory_command == 0 && py.pack.unique_items == 1);
        CHECK(dg.floor[start.y][start.x].treasure_id == 0);
        CHECK(!driver.terminal.inputReady());

        interrupt_drop();
        driver.keys("ya ");
        inventoryExecuteCommand('d');
        CHECK(py.pack.unique_items == 0 && !game.player_free_turn);
        const int dropped = dg.floor[start.y][start.x].treasure_id;
        CHECK(dropped != 0 && game.treasure.list[dropped].id == WorldBuilder::itemId("ration"));
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "ui-inventory-full-pack") {
        driver.world.option("random_monsters", 0);
        for (int i = 0; i < PlayerEquipment::Wield; ++i)
            driver.world.inventory("dagger", 1, 1);
        driver.world.object("ration", start.y, start.x, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &equipped = py.inventory[PlayerEquipment::Wield];
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), equipped);
        py.equipment_count = 1;
        py.pack.weight += equipped.weight;
        const int initial_weight = py.pack.weight;
        const int removed_id = equipped.id;
        const int removed_weight = equipped.weight;
        auto &floor = dg.floor[start.y][start.x];
        const int ration_id = floor.treasure_id;
        CHECK(py.pack.unique_items == PlayerEquipment::Wield);

        inventoryExecuteCommand('t');
        CHECK(messageContains(driver, "drop something first"));
        CHECK(!driver.terminal.inputReady());

        // Resumed selection reaches the item-level guard after the preflight.
        screen_has_changed = false;
        game.doing_inventory_command = 't';
        driver.keys(std::string("a") + ESCAPE);
        inventoryExecuteCommand('t');
        CHECK(floor.treasure_id == ration_id);
        CHECK(py.equipment_count == 1 && py.pack.weight == initial_weight);
        CHECK(messageContains(driver, "can't carry it"));
        CHECK(!driver.terminal.inputReady());

        (void) dungeonDeleteObject(start);
        screen_has_changed = false;
        game.doing_inventory_command = 't';
        driver.keys(std::string("an") + ESCAPE);
        inventoryExecuteCommand('t');
        CHECK(floor.treasure_id == 0);
        CHECK(py.equipment_count == 1 && py.pack.weight == initial_weight);
        CHECK(!driver.terminal.inputReady());

        screen_has_changed = false;
        game.doing_inventory_command = 't';
        driver.keys("ay");
        inventoryExecuteCommand('t');
        CHECK(floor.treasure_id != 0 && game.treasure.list[floor.treasure_id].id == removed_id);
        CHECK(py.equipment_count == 0 && equipped.category_id == TV_NOTHING);
        CHECK(py.pack.unique_items == PlayerEquipment::Wield && py.pack.weight == initial_weight - removed_weight);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "item-description-chests-and-charges") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        obj_desc_t desc{};
        // Chest states
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            if (game_objects[id].category_id == TV_CHEST) {
                Inventory_t chest{};
                inventoryItemCopyTo(id, chest);
                chest.identification = config::identification::ID_KNOWN2;
                for (uint32_t fl : {0u, (uint32_t) config::treasure::chests::CH_LOCKED, (uint32_t) config::treasure::chests::CH_TRAPPED,
                                    (uint32_t) config::treasure::chests::CH_LOSE_STR, (uint32_t) config::treasure::chests::CH_POISON,
                                    (uint32_t) config::treasure::chests::CH_PARALYSED, (uint32_t) config::treasure::chests::CH_EXPLODE,
                                    (uint32_t) config::treasure::chests::CH_SUMMON}) {
                    chest.flags = fl;
                    itemDescription(desc, chest, true);
                    CHECK(desc[0] != '\0');
                }
                break;
            }
        }
        // Wands/staves/lights with 0, 1, 5 charges, known vs unknown
        for (int cat : {TV_WAND, TV_STAFF, TV_LIGHT}) {
            for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
                if (game_objects[id].category_id == cat) {
                    Inventory_t item{};
                    inventoryItemCopyTo(id, item);
                    for (int ch : {0, 1, 5}) {
                        item.misc_use = (int16_t) ch;
                        item.identification = 0;
                        itemDescription(desc, item, true);
                        item.identification = config::identification::ID_KNOWN2;
                        itemDescription(desc, item, true);
                        CHECK(desc[0] != '\0');
                    }
                    break;
                }
            }
        }
        return true;
    }
    if (name == "throw-corpus-effects") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.inventory("item:75", 1, 1);  // Long Bow
        driver.world.inventory("item:80", 10, 1); // Arrows
        driver.world.inventory("healing_potion", 2, 1);
        driver.world.inventory("item:268", 2, 1); // Flask of Oil
        driver.world.monster("giant_white_centipede", py.pos.y, py.pos.x + 2, 200, 500);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        // Wield bow, brand arrows as Slay Animal, fire at monster, throw potion & oil
        auto findCat = [](int cat) -> std::string {
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].category_id == cat)
                    return std::string(1, (char) ('a' + i));
            return "a";
        };
        driver.keys("w" + findCat(TV_BOW) + " ");
        (void) driver.step();
        for (int i = 0; i < py.pack.unique_items; ++i) {
            if (py.inventory[i].category_id == TV_ARROW) {
                py.inventory[i].special_name_id = SpecialNameIds::SN_SA;
                py.inventory[i].to_hit = 50;
                py.inventory[i].to_damage = 50;
                break;
            }
        }
        driver.keys("f" + findCat(TV_ARROW) + "6  ");
        (void) driver.step();
        driver.keys("f" + findCat(TV_POTION1) + "6  ");
        (void) driver.step();
        driver.keys("f" + findCat(TV_FLASK) + "6  ");
        (void) driver.step();
        CHECK(py.pack.unique_items <= 4);
        return true;
    }
    if (name == "ui-inventory-all-slots") {
        driver.world.option("random_monsters", 0);
        auto itemByCat = [](int cat) -> std::string {
            for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id)
                if (game_objects[id].category_id == cat)
                    return "item:" + std::to_string(id);
            return "dagger";
        };
        driver.world.inventory(itemByCat(TV_RING), 1, 1);
        driver.world.inventory(itemByCat(TV_RING), 1, 1);
        driver.world.inventory("dagger", 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        // Equip all slots directly after step for full playerItemWearingDescription coverage
        for (int slot = PlayerEquipment::Wield; slot < PLAYER_INVENTORY_SIZE; ++slot) {
            if (py.inventory[slot].category_id == TV_NOTHING) {
                inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[slot]);
                py.equipment_count++;
                py.pack.weight += py.inventory[slot].weight;
            }
        }
        auto findCat = [](int cat) -> std::string {
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].category_id == cat)
                    return std::string(1, (char) ('a' + i));
            return "a";
        };
        py.inventory[PlayerEquipment::Wield].identification |= config::identification::ID_DAMD;
        // Try wielding over weapon, then show equipment (e), help (?), flip (/), inventory (i), flip (/)
        driver.keys("w" + findCat(TV_SWORD) + " ");
        (void) driver.step();
        driver.keys("e?/i/\x1b");
        (void) driver.step();
        // Wear rings with L, R, invalid 'z', and ESC (confirm replacing existing slot item with 'y')
        driver.keys("w" + findCat(TV_RING) + "Ly ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_RING) + "zRy ");
        (void) driver.step();
        driver.keys("w" + findCat(TV_RING) + "\x1b");
        (void) driver.step();
        // Now mark Wield and Body cursed and exercise cursed wield + cursed take-off
        py.inventory[PlayerEquipment::Wield].flags |= config::treasure::flags::TR_CURSED;
        py.inventory[PlayerEquipment::Body].flags |= config::treasure::flags::TR_CURSED;
        driver.keys("w" + findCat(TV_SWORD) + "   \x1b");
        (void) driver.step();
        driver.keys("ta \x1b");
        (void) driver.step();
        driver.keys("tc \x1b");
        (void) driver.step();
        // Drop onto an occupied floor tile
        int tid = popt();
        dg.floor[py.pos.y][py.pos.x].treasure_id = (uint8_t) tid;
        inventoryItemCopyTo(WorldBuilder::itemId("ration"), game.treasure.list[tid]);
        driver.keys("da ");
        (void) driver.step();
        // Full pack take-off: first on occupied floor ("You can't carry it."), then empty floor ("Drop it?" -> y)
        while (py.pack.unique_items < 22) {
            Inventory_t filler{};
            inventoryItemCopyTo(WorldBuilder::itemId("dagger"), filler);
            filler.items_count = 1;
            if (inventoryCarryItem(filler) < 0)
                break;
        }
        driver.keys("tb \x1b");
        (void) driver.step();
        (void) dungeonDeleteObject(py.pos);
        driver.keys("tby \x1b");
        (void) driver.step();
        CHECK(py.equipment_count >= 10);
        return true;
    }
    if (name == "wand-corpus-effects") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.player("max_hp", 5000);
        driver.world.player("hp", 5000);
        driver.world.monster("giant_white_centipede", py.pos.y, py.pos.x + 2, 200, 500);
        driver.world.monster("orc_warrior", py.pos.y, py.pos.x + 4, 200, 500);
        driver.world.object("closed_door", py.pos.y, py.pos.x + 1, 1);
        const char *wands[] = {"Light", "Sleep Monster", "Slow Monster", "Haste Monster", "Confuse Monster",
                               "Fear Monster", "Stone to Mud", "Disarming", "Trap/Door", "Stinking Cloud", "Wonder"};
        for (const char *wname : wands) {
            for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
                if (game_objects[id].category_id == TV_WAND && std::string(game_objects[id].name).find(wname) != std::string::npos) {
                    driver.world.inventory("item:" + std::to_string(id), 1, 1);
                    break;
                }
            }
        }
        CHECK(driver.step() == DungeonStep::NeedsInput);
        for (int i = 0; i < py.pack.unique_items; ++i)
            py.inventory[i].misc_use = 10;
        for (int i = 0; i < py.pack.unique_items; ++i) {
            std::string slot(1, (char) ('a' + i));
            driver.keys("a" + slot + "6  ");
            (void) driver.step();
        }
        CHECK(py.misc.current_hp <= py.misc.max_hp);
        return true;
    }
    if (name == "ui-inventory-picker-flip-erase-equipment") {
        driver.world.inventory("ration", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const int dagger_id = WorldBuilder::itemId("dagger");
        for (int slot = PlayerEquipment::Wield; slot <= PlayerEquipment::Body; ++slot) {
            inventoryItemCopyTo(dagger_id, py.inventory[slot]);
            py.pack.weight += py.inventory[slot].weight;
        }
        py.equipment_count = 4;

        int selected = -1;
        // Activate the list, flip pack -> equipment -> pack (erasing the wider
        // equipment list), then abort the selection.
        driver.keys(std::string("*//") + ESCAPE);
        CHECK(!inventoryGetInputForItemId(selected, "Select an item", 0, PLAYER_INVENTORY_SIZE, CNIL, CNIL));
        CHECK(py.pack.unique_items == 1 && py.equipment_count == 4);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "ui-inventory-picker-equipment-gap") {
        driver.world.inventory("ration", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &head = py.inventory[PlayerEquipment::Head];
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), head);
        py.equipment_count = 1;
        py.pack.weight += head.weight;

        int selected = -1;
        // Only the head slot is equipped, so the equipment entry skips the
        // empty wield slot before reporting the head item.
        driver.keys("*/a");
        CHECK(inventoryGetInputForItemId(selected, "Select an item", 0, PLAYER_INVENTORY_SIZE, CNIL, CNIL));
        CHECK(selected == PlayerEquipment::Head);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "ui-inventory-picker-input") {
        driver.world.inventory("ration", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        itemReplaceInscription(py.inventory[0], "7");
        int selected = -1;

        // Acknowledge the empty Equipment menu, then reject an invalid digit
        // before selecting the ration by its inscription.
        driver.keys("/67");
        CHECK(inventoryGetInputForItemId(selected, "Select an item", 0, PLAYER_INVENTORY_SIZE,
                                         CNIL, "Choose a carried item."));
        CHECK(selected == 0 && py.inventory[selected].id == WorldBuilder::itemId("ration"));
        CHECK(messageContains(driver, "Choose a carried item."));
        CHECK(!driver.terminal.inputReady());

        game.player_free_turn = false;
        driver.keys("An");
        CHECK(!inventoryGetInputForItemId(selected, "Select an item", 0, PLAYER_INVENTORY_SIZE, CNIL, CNIL));
        CHECK(game.player_free_turn && py.pack.unique_items == 1);
        CHECK(!driver.terminal.inputReady());

        inventoryDestroyItem(0);
        auto &wielded = py.inventory[PlayerEquipment::Wield];
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), wielded);
        py.equipment_count = 1;
        py.pack.weight += wielded.weight;
        // The empty-pack notice stays on screen until the next selection.
        driver.terminal.autoPaginate(false);
        driver.keys("*/ a");
        CHECK(inventoryGetInputForItemId(selected, "Select an item", 0, PLAYER_INVENTORY_SIZE, CNIL, CNIL));
        CHECK(selected == PlayerEquipment::Wield && py.pack.unique_items == 0);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "ui-inventory-select-across-menus") {
        driver.world.inventory("ration", 1, 1);
        driver.world.inventory("healing_potion", 1, 1);
        driver.finalizeFixture();

        auto &wielded = py.inventory[PlayerEquipment::Wield];
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), wielded);
        wielded.items_count = 1;
        py.equipment_count = 1;
        py.pack.weight += wielded.weight;

        int selected = -1;
        driver.keys("*//a");
        CHECK(inventoryGetInputForItemId(selected, "Select an item", 0, PLAYER_INVENTORY_SIZE, CNIL, CNIL));
        CHECK(selected == 0);
        CHECK(!driver.terminal.inputReady());

        CHECK(!spellItemIdentified(wielded));
        driver.keys("*/a");
        CHECK(spellIdentifyItem());
        CHECK(spellItemIdentified(wielded));
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "ui-inventory-flip-empty") {
        driver.world.option("random_monsters", 0);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        // Empty pack + empty equipment: 'i', 't', and 'e/' -> "carrying anything"
        driver.keys("i t e/ \x1b");
        (void) driver.step();
        // Pack larger than equipment: 3 items in pack, 1 equipped
        Inventory_t w{};
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), w);
        py.inventory[PlayerEquipment::Wield] = w;
        py.equipment_count = 1;
        for (int k = 0; k < 3; ++k) {
            Inventory_t obj{};
            inventoryItemCopyTo(WorldBuilder::itemId("ration"), obj);
            obj.items_count = 1;
            (void) inventoryCarryItem(obj);
        }
        driver.keys("i/ \x1b" "e/ \x1b");
        (void) driver.step();
        // Equipment larger than pack: 1 item in pack, 4 equipped
        while (py.pack.unique_items > 1)
            inventoryDestroyItem(py.pack.unique_items - 1);
        for (int slot = PlayerEquipment::Head; slot <= PlayerEquipment::Body; ++slot) {
            if (py.inventory[slot].category_id == TV_NOTHING) {
                inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[slot]);
                py.equipment_count++;
            }
        }
        driver.keys("e/ \x1b" "i/ \x1b");
        (void) driver.step();
        // Wear TV_BOOTS (ui_inventory.cpp:591-593) and drop an equipped item via d -> / ("Throw off", 877-880)
        int boots_id = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id)
            if (game_objects[id].category_id == TV_BOOTS) { boots_id = id; break; }
        Inventory_t boots{};
        inventoryItemCopyTo(boots_id >= 0 ? boots_id : WorldBuilder::itemId("dagger"), boots);
        boots.items_count = 1;
        int bslot = inventoryCarryItem(boots);
        if (bslot >= 0) {
            driver.keys(std::string("w") + (char) ('a' + bslot) + " ");
            (void) driver.step();
        }
        driver.keys("d/a \x1b");
        (void) driver.step();
        driver.keys("x i*\x1b" "e*\x1b");
        (void) driver.step();
        // Exercise 'x' with Auxiliary weapon equipped, then empty Wield + 'x', and 'w' with only non-wearable ration
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), py.inventory[PlayerEquipment::Auxiliary]);
        driver.keys("x ");
        (void) driver.step();
        py.inventory[PlayerEquipment::Wield] = Inventory_t{};
        driver.keys("x ");
        (void) driver.step();
        driver.keys("w ");
        (void) driver.step();
        CHECK(!game.character_is_dead);
        return true;
    }
    if (name == "throw-missile-facts-edges") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        driver.world.inventory("dagger", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);

        // A weightless thrown item exercises the minimum-weight fallback.
        py.inventory[0].weight = 0;
        py.pack.weight = 0;
        driver.keys("a6");
        playerThrowItem();
        CHECK(py.pack.unique_items == 0);

        // An unrecognized bow missile mode exercises the default switch arm.
        Inventory_t bow{};
        inventoryItemCopyTo(74, bow); // short bow
        bow.items_count = 1;
        bow.misc_use = 0;
        py.inventory[PlayerEquipment::Wield] = bow;
        py.equipment_count = 1;
        py.pack.weight += bow.weight;

        Inventory_t dagger{};
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), dagger);
        dagger.items_count = 1;
        CHECK(inventoryCarryItem(dagger) == 0);
        driver.keys("a6");
        playerThrowItem();

        CHECK(py.pack.unique_items == 0 && py.pack.weight == bow.weight);
        checkGameInvariants();
        return true;
    }
    if (name == "throw-crossbows") {
        driver.world.option("random_monsters", 0);
        for (int y = 4; y <= 14; ++y)
            for (int x = 14; x <= 32; ++x)
                driver.world.terrain(y, x, "floor", 1);
        int lcb = -1, hcb = -1, bolt = -1;
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            std::string n = game_objects[id].name;
            if (game_objects[id].category_id == TV_BOW && n.find("Light Crossbow") != std::string::npos)
                lcb = id;
            if (game_objects[id].category_id == TV_BOW && n.find("Heavy Crossbow") != std::string::npos)
                hcb = id;
            if (game_objects[id].category_id == TV_BOLT && bolt < 0)
                bolt = id;
        }
        if (lcb >= 0)
            driver.world.inventory("item:" + std::to_string(lcb), 1, 1);
        if (hcb >= 0)
            driver.world.inventory("item:" + std::to_string(hcb), 1, 1);
        if (bolt >= 0)
            driver.world.inventory("item:" + std::to_string(bolt), 4, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.terminal.autoPaginate(true);
        auto findId = [](int tid) -> std::string {
            for (int i = 0; i < py.pack.unique_items; ++i)
                if (py.inventory[i].id == tid)
                    return std::string(1, (char) ('a' + i));
            return "a";
        };
        if (lcb >= 0 && bolt >= 0) {
            driver.keys("w" + findId(lcb));
            (void) driver.step();
            CHECK(py.inventory[PlayerEquipment::Wield].id == lcb && py.inventory[PlayerEquipment::Wield].misc_use == 5);
            driver.keys("f" + findId(bolt) + "6");
            (void) driver.step();
        }
        if (hcb >= 0 && bolt >= 0) {
            driver.keys("w" + findId(hcb));
            (void) driver.step();
            CHECK(py.inventory[PlayerEquipment::Wield].id == hcb && py.inventory[PlayerEquipment::Wield].misc_use == 6);
            driver.keys("f" + findId(bolt) + "6");
            (void) driver.step();
        }
        // Throw a dagger into a wall with 3x3 neighborhood blocked/occupied -> "The ... disappears."
        Inventory_t dag{};
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), dag);
        dag.items_count = 1;
        int dslot = inventoryCarryItem(dag);
        if (dslot >= 0) {
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if (dy != 0 || dx != 0)
                        dg.floor[py.pos.y + dy][py.pos.x + dx].feature_id = TILE_GRANITE_WALL;
            int tid = popt();
            inventoryItemCopyTo(WorldBuilder::itemId("ration"), game.treasure.list[tid]);
            dg.floor[py.pos.y][py.pos.x].treasure_id = (uint8_t) tid;
            driver.keys(std::string("f") + (char) ('a' + dslot) + "6");
            (void) driver.step();
            CHECK(messageContains(driver, "disappears"));
        }
        CHECK(!game.character_is_dead);
        return true;
    }
    return false;
}
