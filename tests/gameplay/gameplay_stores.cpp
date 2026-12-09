// SPDX-License-Identifier: GPL-3.0-or-later
#include "gameplay_common.h"

bool runStoresScenario(GameDriver &driver, const std::string &name, Coord_t start) {
    (void) driver;
    (void) start;
    if (name == "game-store-maintenance-boundary") {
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
        return true;
    }
    if (name.rfind("store-", 0) == 0) {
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
            if (name == "store-sell-ration-insult") {
                stores[store_id].insults_counter = store_owners[0].max_insults;
                sell_insult_offer = 1000;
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
            driver.keys(std::string("6sa\n") + std::to_string(sell_insult_offer) + "\n " + std::string(20, ESCAPE));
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
            bool kicked_msg = false;
            for (const char *speech : speech_get_out_of_my_store) {
                if (messageContains(driver, speech)) {
                    kicked_msg = true;
                    break;
                }
            }
            CHECK(kicked_msg);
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
        return true;
    }
    if (name == "store-haggle-cycles") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:372", target.y, target.x, 1); // General store
        stores[0].unique_items_counter = 1;
        stores[0].inventory[0].cost = 0;
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), stores[0].inventory[0].item);
        stores[0].inventory[0].item.cost = 100;
        stores[0].owner_id = 0;
        store_owners[0].max_cost = 10000;
        store_owners[0].min_inflate = 100;
        store_owners[0].max_inflate = 150;
        store_owners[0].haggles_per = 10;
        py.misc.au = 5000;
        driver.world.inventory("ration", 2, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        // Multi-round purchase haggle then cancel; sell ration with counter-offers
        driver.keys("6pa10\n20\n30\n\x1b" "sa\n100\n50\n1\n\x1b\x1b\x1b");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == target.y && py.pos.x == target.x);
        return true;
    }
    if (name == "store-auto-haggle-and-offers") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:372", target.y, target.x, 1);
        stores[0].unique_items_counter = 1;
        stores[0].inventory[0].cost = 0;
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), stores[0].inventory[0].item);
        stores[0].inventory[0].item.cost = 100;
        stores[0].good_purchases = 20;
        stores[0].owner_id = 0;
        store_owners[0].max_cost = 10000;
        store_owners[0].min_inflate = 100;
        store_owners[0].max_inflate = 150;
        store_owners[0].haggles_per = 10;
        py.misc.au = 5000;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        // Enter store, purchase with auto-haggle ('y') or escape
        driver.keys("6pay\x1b\x1b\x1b");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == target.y && py.pos.x == target.x);
        return true;
    }
    if (name == "store-maintenance-and-bargain") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:372", target.y, target.x, 1);
        stores[0].unique_items_counter = 1;
        stores[0].inventory[0].cost = 0;
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), stores[0].inventory[0].item);
        stores[0].inventory[0].item.cost = 200;
        stores[0].owner_id = 0;
        store_owners[0].max_cost = 10000;
        store_owners[0].min_inflate = 100;
        store_owners[0].max_inflate = 150;
        store_owners[0].haggles_per = 10;
        py.misc.au = 5000;
        driver.world.inventory("dagger", 1, 1);
        py.inventory[0].cost = 0; // worthless item
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        // Enter store, try selling worthless item, exit, run store maintenance
        driver.keys("6sa \x1b\x1b");
        (void) driver.step();
        for (int m = 0; m < 5; ++m)
            storeMaintenance();
        CHECK(stores[0].unique_items_counter >= 1);
        return true;
    }
    if (name == "store-haggle-complete") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:372", target.y, target.x, 1);
        stores[0].unique_items_counter = 1;
        stores[0].inventory[0].cost = 0;
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), stores[0].inventory[0].item);
        stores[0].inventory[0].item.cost = 100;
        stores[0].owner_id = 0;
        store_owners[0].max_cost = 10000;
        store_owners[0].min_inflate = 100;
        store_owners[0].max_inflate = 150;
        store_owners[0].haggles_per = 10;
        py.misc.au = 5000;
        driver.world.inventory("dagger", 1, 1);
        driver.world.inventory("ration", 2, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        // Purchase haggle with incremental +10 offer across multiple rounds to reach Final Offer
        driver.keys("6pa1\n+1\n+1\n+1\n+1\n+1\n\x1b" "sa1000\n-1\n-1\n-1\n-1\n\x1b\x1b\x1b");
        (void) driver.step();
        CHECK(py.pos.y == target.y && py.pos.x == target.x);
        return true;
    }
    if (name == "store-haggle-large-offer") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:372", target.y, target.x, 1);
        stores[0].unique_items_counter = 1;
        stores[0].inventory[0].cost = 0;
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), stores[0].inventory[0].item);
        stores[0].inventory[0].item.cost = 50000;
        stores[0].owner_id = 0;
        store_owners[0].max_cost = 30000;
        store_owners[0].min_inflate = 100;
        store_owners[0].max_inflate = 120;
        store_owners[0].haggles_per = 10;
        py.misc.au = 100000;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        // First offer 1000, then +40000 (> int16_t max), then repeat via empty RET, then ESC out
        driver.keys("6pa1000\n+40000\n\n\x1b\x1b\x1b");
        (void) driver.step();
        CHECK(py.pos.y == target.y && py.pos.x == target.x);
        return true;
    }
    if (name == "store-full-branches") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:373", target.y, target.x, 1); // Armory
        stores[1].unique_items_counter = 1;
        stores[1].inventory[0].cost = 0;
        inventoryItemCopyTo(97, stores[1].inventory[0].item);
        stores[1].inventory[0].item.cost = 200;
        stores[1].owner_id = 1;
        store_owners[1].max_cost = 10000;
        store_owners[1].min_inflate = 100;
        store_owners[1].max_inflate = 150;
        store_owners[1].haggles_per = 10;
        py.misc.au = 5000;
        driver.world.inventory("item:97", 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        // Try invalid offer "abc\n", zero offer "0\n", "+10\n" on first offer, then valid offer and exit
        driver.keys("6paabc\n0\n+10\n50\n\x1b\x1b\x1b");
        (void) driver.step();
        for (int m = 0; m < 15; ++m)
            storeMaintenance();
        CHECK(py.pos.y == target.y && py.pos.x == target.x);
        return true;
    }
    if (name == "store-final-offer-accept") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:372", target.y, target.x, 1);
        stores[0].unique_items_counter = 1;
        stores[0].inventory[0].cost = 0;
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), stores[0].inventory[0].item);
        stores[0].inventory[0].item.cost = 1000;
        stores[0].owner_id = 0;
        store_owners[0].max_cost = 10000;
        store_owners[0].min_inflate = 100;
        store_owners[0].max_inflate = 150;
        store_owners[0].haggles_per = 10;
        store_owners[0].max_insults = 10;
        py.misc.au = 5000;
        driver.world.inventory("dagger", 1, 1);
        py.inventory[0].cost = 1000;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        // Lowball + tiny increments to reach Final Offer, then press RET (\n) to accept Final Offer, then sell with counter-offers
        std::string keys = "6pa950\n";
        for (int i = 0; i < 10; ++i)
            keys += "+5\n";
        keys += "\nsa1050\n";
        for (int i = 0; i < 10; ++i)
            keys += "-5\n";
        keys += "\n";
        driver.keys(keys);
        (void) driver.step();
        // Inside store: exercise max_gold cap on sell, then no-need-to-bargain
        py.misc.au = 50000;
        store_owners[0].max_cost = 1000;
        Inventory_t gem{};
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), gem);
        gem.cost = 5000;
        gem.items_count = 1;
        (void) inventoryCarryItem(gem);
        Inventory_t cheap{};
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), cheap);
        cheap.cost = 200;
        cheap.items_count = 1;
        (void) inventoryCarryItem(cheap);
        driver.keys("say\x1b");
        (void) driver.step();
        stores[0].good_purchases = 200;
        store_owners[0].max_cost = 10000;
        driver.keys("say\x1b");
        (void) driver.step();
        // Purchase with good_purchases = 200 -> storeNoNeedToBargain on purchase, then fill store to evict oldest
        stores[0].unique_items_counter = 24;
        for (int i = 0; i < 24; ++i) {
            stores[0].inventory[i].cost = 500 + i;
            inventoryItemCopyTo(WorldBuilder::itemId("ration"), stores[0].inventory[i].item);
            stores[0].inventory[i].item.sub_category_id = (uint8_t) i;
        }
        driver.keys("pay \x1b\x1b");
        (void) driver.step();
        // Also test insufficient gold on purchase ("You do not have enough gold.")
        py.misc.au = 1;
        stores[0].inventory[0].cost = 5000;
        driver.keys("6pa ");
        (void) driver.step();
        driver.keys("\x1b\x1b");
        (void) driver.step();
        CHECK(py.pos.y == target.y && py.pos.x == target.x);
        return true;
    }
    if (name == "store-sell-caps") {
        driver.world.option("random_monsters", 0);
        driver.world.object("item:372", start.y, start.x + 1, 1);
        py.misc.au = 50000;
        // General Store (stores[0]) buys TV_FOOD, TV_FLASK, TV_SPIKE; keep count=1 so 'sa' skips quantity prompt
        driver.world.inventory("ration", 1, 1);
        driver.world.inventory("flask_of_oil", 1, 1);
        driver.world.inventory("iron_spike", 1, 1);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        // 1) Item worth more than store owner's max_cost -> "I have not the money..."
        stores[0].owner_id = 0;
        store_owners[0].max_cost = 1000;
        for (int i = 0; i < py.pack.unique_items; ++i)
            py.inventory[i].cost = 50000;
        driver.keys("6say ");
        (void) driver.step();
        CHECK(py.misc.au > 50000);
        // 2) good_purchases high -> "After a long bargaining session..."
        store_owners[0].max_cost = 10000;
        stores[0].good_purchases = 200;
        for (int i = 0; i < py.pack.unique_items; ++i)
            py.inventory[i].cost = 200;
        driver.keys("say ");
        (void) driver.step();
        // 3) Haggle sell counter-offers: high (>max_per), middle, and low (<min_per insult)
        stores[0].good_purchases = 0;
        for (int i = 0; i < py.pack.unique_items; ++i)
            py.inventory[i].cost = 1000;
        driver.keys("sa5000\n1200\n1\n   \x1b\x1b");
        (void) driver.step();
        CHECK(!game.character_is_dead);
        return true;
    }
    if (name == "store-all-shops-sell") {
        driver.world.option("random_monsters", 0);
        // Place stores 1..5 (Armory..Magic Shop) east of start and carry one matching item per store
        for (int s = 1; s <= 5; ++s) {
            driver.world.object("item:" + std::to_string(372 + s), start.y, start.x + s, 1);
        }
        driver.world.inventory("soft_leather_armour", 1, 1); // Armory
        driver.world.inventory("dagger", 1, 1);              // Weaponsmith
        driver.world.inventory("mace", 1, 1);                // Temple
        for (int id = 0; id < MAX_OBJECTS_IN_GAME; ++id) {
            if (game_objects[id].category_id == TV_SCROLL1) {
                driver.world.inventory("item:" + std::to_string(id), 1, 1); // Alchemist & Magic Shop
                break;
            }
        }
        CHECK(driver.step() == DungeonStep::NeedsInput);
        for (int s = 1; s <= 5; ++s) {
            // Walk east onto store s, press 's' (evaluates store_buy[s] across all items), then ESC out
            driver.keys("6s\x1b\x1b");
            (void) driver.step();
        }
        CHECK(!game.character_is_dead);
        return true;
    }
    return false;
}
