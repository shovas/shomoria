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
    if (name == "store-sell-caps") {
        driver.world.inventory("ration", 1, 1);
        driver.world.player("gold", 500);
        driver.finalizeFixture();
        driver.enableInvariantChecks();
        driver.terminal.autoPaginate(true);

        auto &store = stores[0];
        store.owner_id = 0;
        store.unique_items_counter = 0;
        store_owners[0].max_cost = 1000;
        py.inventory[0].cost = 50000;
        const int sold_id = py.inventory[0].id;

        driver.keys(std::string("sa1000\n") + ESCAPE);
        storeEnter(0);

        CHECK(messageContains(driver, "I have not the money to afford such a fine item"));
        CHECK(messageContains(driver, "You've sold"));
        CHECK(py.misc.au == 1500);
        CHECK(py.pack.unique_items == 0 && py.pack.weight == 0);
        CHECK(store.unique_items_counter == 1);
        CHECK(store.inventory[0].item.id == sold_id && store.inventory[0].item.items_count == 1);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "store-buy-final-retry" || name == "store-buy-final-rejected" || name == "store-buy-final-kicked" ||
        name == "store-sell-final-rejected" || name == "store-sell-final-kicked") {
        const bool retry = name == "store-buy-final-retry";
        const bool buying = retry || name == "store-buy-final-rejected" || name == "store-buy-final-kicked";
        const bool kicked = name == "store-buy-final-kicked" || name == "store-sell-final-kicked";
        driver.world.player("gold", 2000);
        if (!buying)
            driver.world.inventory("ration", 1, 1);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.stats.used[PlayerAttr::A_CHR] = 18;

        auto &store = stores[0];
        store.owner_id = 0;
        auto &owner = store_owners[0];
        owner.race = py.misc.race_id;
        owner.max_cost = 2000;
        owner.min_inflate = owner.max_inflate = 150;
        owner.haggles_per = 1;
        owner.max_insults = kicked ? 0 : 1;

        const int ration = WorldBuilder::itemId("ration");
        if (buying) {
            store.unique_items_counter = 1;
            auto &stock = store.inventory[0];
            inventoryItemCopyTo(ration, stock.item);
            stock.item.cost = 1000;
            stock.cost = 0;
        } else {
            py.inventory[0].cost = 1000;
        }

        // Equal inflation bounds put the opening price at the final price.
        // Keep making concessions without matching it to exhaust the limit.
        std::string keys = buying ? "pa690\n900\n1100\n1300\n" : "sa810\n760\n710\n660\n";
        if (retry)
            keys = "pa690\n+900\n+810\n";
        if (!kicked)
            keys += ESCAPE;
        setRandomSeed(70);
        driver.keys(keys);
        storeEnter(0);

        if (retry) {
            CHECK(py.misc.au == 500 && store.good_purchases == 1);
            CHECK(py.pack.unique_items == 1 && py.inventory[0].id == ration);
            CHECK(store.unique_items_counter == 0 && store.insults_counter == 0);
            CHECK(std::any_of(std::begin(speech_sorry), std::end(speech_sorry),
                              [&](const char *reply) { return messageContains(driver, reply); }));
            CHECK(!driver.terminal.inputReady());
            checkGameInvariants();
            return true;
        }

        CHECK(py.misc.au == 2000 && store.good_purchases == 0);
        CHECK(py.pack.unique_items == (buying ? 0 : 1));
        CHECK(store.unique_items_counter == (buying ? 1 : 0));
        const auto &item = buying ? store.inventory[0].item : py.inventory[0];
        CHECK(item.id == ration && item.items_count == 1 && item.cost == 1000);
        CHECK(store.insults_counter == (kicked ? 0 : 1));
        CHECK(store.bad_purchases == (kicked ? 1 : 0));
        CHECK((store.turns_left_before_closing > dg.game_turn) == kicked);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "store-sell-final-relative" || name == "store-sell-final-repeat" || name == "store-sell-final-reputation" ||
        name == "store-sell-final-retry") {
        const bool reputation = name == "store-sell-final-reputation";
        driver.world.inventory("ration", 1, 1);
        driver.world.player("gold", 100);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.stats.used[PlayerAttr::A_CHR] = 18;
        py.inventory[0].cost = 1000;
        const int item_id = py.inventory[0].id;

        auto &store = stores[0];
        store.owner_id = 0;
        store.good_purchases = reputation ? SHRT_MAX : 0;
        store_owners[0].race = py.misc.race_id;
        store_owners[0].max_cost = 1000;
        store_owners[0].min_inflate = 150;
        store_owners[0].max_inflate = 150;
        store_owners[0].haggles_per = 10;
        setRandomSeed(70);

        // Both inflation bounds give an offer of 500. A first ask above
        // that value drives a counteroffer before the player accepts it.
        std::string keys = "sa";
        if (!reputation)
            keys += "810\n";
        if (name == "store-sell-final-retry")
            keys += "-400\n";
        keys += name == "store-sell-final-relative" || name == "store-sell-final-retry" ? "-310\n" : "\n";
        keys += ESCAPE;
        driver.keys(keys);
        storeEnter(0);

        CHECK(py.misc.au == 600 && py.pack.unique_items == 0);
        CHECK(store.unique_items_counter == 1 && store.inventory[0].item.id == item_id);
        CHECK(store.good_purchases == (reputation ? SHRT_MAX : 1));
        CHECK(messageContains(driver, "You've sold"));
        if (reputation)
            CHECK(messageContains(driver, "After a long bargaining session"));
        if (name == "store-sell-final-retry")
            CHECK(std::any_of(std::begin(speech_sorry), std::end(speech_sorry),
                              [&](const char *reply) { return messageContains(driver, reply); }));
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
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
        // First offer 1000, then an empty increment, then +40000 (> int16_t max), then repeat via empty RET, then ESC out
        driver.keys("6pa1000\n+\n+40000\n\n\x1b\x1b\x1b");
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
        driver.world.player("gold", 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto &store = stores[0];
        store.owner_id = 0;
        store.good_purchases = SHRT_MAX;
        store.unique_items_counter = 1;
        auto &stock = store.inventory[0];
        inventoryItemCopyTo(WorldBuilder::itemId("ration"), stock.item);
        stock.cost = 0;
        const int item_id = stock.item.id;
        int32_t min_price = 0, max_price = 0;
        CHECK(storeItemSellPrice(store, min_price, max_price, stock.item) > 0);
        const int expected_price = std::max(1, min_price * playerStatAdjustmentCharisma() / 100);

        driver.keys(std::string("pa\n") + ESCAPE);
        storeEnter(0);

        CHECK(messageContains(driver, "After a long bargaining session"));
        CHECK(py.misc.au == 500 - expected_price);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].id == item_id);
        CHECK(store.unique_items_counter == 0 && store.good_purchases == SHRT_MAX);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "store-all-shops-sell") {
        driver.world.player("gold", 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const int items[] = {WorldBuilder::itemId("ration"), 103, WorldBuilder::itemId("dagger"), 185, 185, 185};
        for (int shop = 0; shop < MAX_STORES; ++shop) {
            auto &store = stores[shop];
            store.owner_id = 0;
            store.unique_items_counter = 0;
            store_owners[0].max_cost = 1000;
            Inventory_t item{};
            inventoryItemCopyTo(items[shop], item);
            item.cost = 50000;
            itemIdentifyAsStoreBought(item);
            CHECK(inventoryCarryItem(item) == 0);

            driver.keys(std::string("sa1000\n") + ESCAPE);
            storeEnter(shop);

            CHECK(py.misc.au == 500 + (shop + 1) * 1000);
            CHECK(py.pack.unique_items == 0 && store.unique_items_counter == 1);
            CHECK(store.inventory[0].item.id == items[shop]);
            CHECK(!driver.terminal.inputReady());
            checkGameInvariants();
        }
        return true;
    }
    if (name == "store-purchase-second-page") {
        driver.world.option("random_monsters", 0);
        Coord_t target{start.y, start.x + 1};
        driver.world.object("item:372", target.y, target.x, 1); // General store
        auto &store = stores[0];
        store.owner_id = 0;
        store.unique_items_counter = 14;
        store_owners[0].max_cost = 10000;
        for (int i = 0; i < 14; ++i) {
            inventoryItemCopyTo(WorldBuilder::itemId("ration"), store.inventory[i].item);
            store.inventory[i].item.items_count = 1;
            store.inventory[i].cost = 10;
        }
        py.misc.au = 1000;
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.enableInvariantChecks();
        // Page to the second half of the stock and buy the first item there.
        driver.keys("6bpa\x1b\x1b\x1b");
        CHECK(driver.step() == DungeonStep::TurnCompleted);
        CHECK(py.pos.y == target.y && py.pos.x == target.x);
        CHECK(py.misc.au == 990);
        CHECK(store.unique_items_counter == 13);
        CHECK(py.pack.unique_items == 1);
        return true;
    }
    if (name == "store-sell-rejected-by-shops") {
        driver.world.inventory("ration", 1, 1);
        driver.world.player("gold", 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        const int ration_id = py.inventory[0].id;
        for (int shop = 1; shop < MAX_STORES; ++shop) {
            auto &store = stores[shop];
            store.owner_id = 0;
            store.unique_items_counter = 0;
            store_owners[0].max_cost = 1000;
            driver.keys(std::string("s") + ESCAPE);
            storeEnter(shop);
            CHECK(messageContains(driver, "You have nothing to sell to this store!"));
            CHECK(py.misc.au == 500);
            CHECK(py.pack.unique_items == 1 && py.inventory[0].id == ration_id);
            CHECK(store.unique_items_counter == 0);
            CHECK(!driver.terminal.inputReady());
        }
        checkGameInvariants();
        return true;
    }
    if (name == "store-sell-haggle-counteroffer") {
        driver.world.inventory("ration", 1, 1);
        driver.world.player("gold", 100);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.stats.used[PlayerAttr::A_CHR] = 18;
        py.inventory[0].cost = 1000;
        const int item_id = py.inventory[0].id;

        auto &store = stores[0];
        store.owner_id = 0;
        store.unique_items_counter = 0;
        store.good_purchases = 0;
        store.insults_counter = 0;
        auto &owner = store_owners[0];
        owner.race = py.misc.race_id;
        owner.max_cost = 800;
        owner.min_inflate = 100;
        owner.max_inflate = 180;
        owner.haggles_per = 10;
        owner.max_insults = 5;
        setRandomSeed(70);
        // Ask 1240 against a 200 opening bid (final price capped at 800).
        // The empty "+" increment is ignored, then -600 asks 640; abort.
        driver.keys(std::string("sa1240\n+\n-600\n") + ESCAPE + ESCAPE);
        storeEnter(0);

        CHECK(py.misc.au == 100);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].id == item_id && py.inventory[0].cost == 1000);
        CHECK(store.unique_items_counter == 0);
        const bool counteroffer = messageContains(driver, "is more like it") || messageContains(driver, "How about") || messageContains(driver, "for that junk") ||
                                  messageContains(driver, "be thankful") || messageContains(driver, "Try about") || messageContains(driver, "war surplus") ||
                                  messageContains(driver, "piece of junk") || messageContains(driver, "buy it as scrap") || messageContains(driver, "for your children") ||
                                  messageContains(driver, "too much") || messageContains(driver, "not a copper more") || messageContains(driver, "*CHOKE*") ||
                                  messageContains(driver, "Let's be reasonable") || messageContains(driver, "NEVER!");
        CHECK(counteroffer);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "store-sell-haggle-exact-counter") {
        driver.world.inventory("ration", 1, 1);
        driver.world.player("gold", 100);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.stats.used[PlayerAttr::A_CHR] = 18;
        py.inventory[0].cost = 1000;
        const int item_id = py.inventory[0].id;

        auto &store = stores[0];
        store.owner_id = 0;
        store.unique_items_counter = 0;
        store.good_purchases = 0;
        store.insults_counter = 0;
        auto &owner = store_owners[0];
        owner.race = py.misc.race_id;
        owner.max_cost = 800;
        owner.min_inflate = 100;
        owner.max_inflate = 180;
        owner.haggles_per = 10;
        owner.max_insults = 5;
        setRandomSeed(70);
        // After the 1240 ask the counter rises to 513; asking exactly one
        // more (514) makes the raised counter meet the ask, so the sale
        // settles at the player's price.
        driver.keys(std::string("sa1240\n514\n") + ESCAPE);
        storeEnter(0);

        CHECK(py.misc.au == 614);
        CHECK(py.pack.unique_items == 0);
        CHECK(store.unique_items_counter == 1 && store.inventory[0].item.id == item_id);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "store-sell-insult-kick") {
        driver.world.inventory("ration", 1, 1);
        driver.world.player("gold", 100);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.stats.used[PlayerAttr::A_CHR] = 18;
        py.inventory[0].cost = 1000;
        const int item_id = py.inventory[0].id;

        auto &store = stores[0];
        store.owner_id = 0;
        store.unique_items_counter = 0;
        store.good_purchases = 0;
        store.insults_counter = 0;
        auto &owner = store_owners[0];
        owner.race = py.misc.race_id;
        owner.max_cost = 10000;
        owner.min_inflate = 100;
        owner.max_inflate = 180;
        owner.haggles_per = 50;
        owner.max_insults = 0;
        setRandomSeed(70);
        // Asking far too close to the maximum inflates the owner's anger.
        driver.keys("sa1700\n");
        storeEnter(0);

        CHECK(py.misc.au == 100);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].id == item_id && py.inventory[0].cost == 1000);
        CHECK(store.unique_items_counter == 0);
        CHECK(store.turns_left_before_closing > dg.game_turn);
        const bool thrown_out =
            std::any_of(std::begin(speech_get_out_of_my_store), std::end(speech_get_out_of_my_store), [&](const char *reply) { return messageContains(driver, reply); });
        CHECK(thrown_out);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "store-purchase-haggle-clamp") {
        driver.world.player("gold", 5000);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.stats.used[PlayerAttr::A_CHR] = 18;
        auto &store = stores[0];
        store.owner_id = 0;
        store.unique_items_counter = 1;
        store.good_purchases = 0;
        store.insults_counter = 0;
        auto &owner = store_owners[0];
        owner.race = py.misc.race_id;
        owner.max_cost = 10000;
        owner.min_inflate = 100;
        owner.max_inflate = 150;
        owner.haggles_per = 10;
        const int ration_id = WorldBuilder::itemId("ration");
        auto &stock = store.inventory[0];
        inventoryItemCopyTo(ration_id, stock.item);
        stock.item.cost = 1000;
        stock.cost = 0;
        setRandomSeed(70);
        // Offer 850 against a 1500 asking price, then raise it by 400.
        driver.keys(std::string("pa850\n+400\n") + ESCAPE + ESCAPE);
        storeEnter(0);

        CHECK(py.misc.au == 5000);
        CHECK(py.pack.unique_items == 0);
        CHECK(store.unique_items_counter == 1);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "store-purchase-price-clamps") {
        driver.world.player("gold", 500);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.stats.used[PlayerAttr::A_CHR] = 18;
        auto &store = stores[0];
        store.owner_id = 0;
        store.unique_items_counter = 1;
        store.good_purchases = 0;
        auto &owner = store_owners[0];
        owner.race = py.misc.race_id;
        owner.max_cost = 10000;
        owner.min_inflate = 50;
        owner.max_inflate = 50;
        owner.haggles_per = 10;
        const int ration_id = WorldBuilder::itemId("ration");
        auto &stock = store.inventory[0];
        inventoryItemCopyTo(ration_id, stock.item);
        stock.item.cost = 1;
        stock.cost = 0;
        setRandomSeed(70);
        // Both inflated prices round to zero and clamp up to one gold.
        driver.keys(std::string("pa1\n") + ESCAPE);
        storeEnter(0);

        CHECK(py.misc.au == 499);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].id == ration_id);
        CHECK(store.unique_items_counter == 0);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "store-sell-adjustment-clamps") {
        driver.world.player("gold", 100);
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        py.stats.used[PlayerAttr::A_CHR] = 17;
        auto &store = stores[0];
        store.owner_id = 0;
        store.unique_items_counter = 0;
        store.good_purchases = 0;
        store.insults_counter = 0;
        auto &owner = store_owners[0];
        owner.race = py.misc.race_id;
        owner.haggles_per = 10;
        owner.max_insults = 5;
        const int ration_id = WorldBuilder::itemId("ration");
        Inventory_t item{};
        inventoryItemCopyTo(ration_id, item);
        item.cost = 1;
        CHECK(inventoryCarryItem(item) == 0);

        // A one-gold item at low charisma drives the adjusted cost to zero,
        // and the reversed inflation bounds clamp the minimum buy price.
        owner.min_inflate = 200;
        owner.max_inflate = 0;
        owner.max_cost = 10000;
        setRandomSeed(70);
        driver.keys(std::string("sa2\n") + ESCAPE + ESCAPE);
        storeEnter(0);
        CHECK(py.misc.au == 100);
        CHECK(py.pack.unique_items == 1 && py.inventory[0].id == ration_id);
        CHECK(store.unique_items_counter == 0);

        // A zero shop purse caps the opening bid at one gold instead.
        owner.min_inflate = 150;
        owner.max_inflate = 150;
        owner.max_cost = 0;
        store.insults_counter = 0;
        driver.keys(std::string("sa1\n") + ESCAPE);
        storeEnter(0);
        CHECK(py.misc.au == 101);
        CHECK(py.pack.unique_items == 0);
        CHECK(store.unique_items_counter == 1);
        CHECK(!driver.terminal.inputReady());
        checkGameInvariants();
        return true;
    }
    if (name == "store-item-value-branches") {
        storeInitializeOwners();
        auto &store = stores[0];
        store.owner_id = 0;
        store.unique_items_counter = 0;
        auto &owner = store_owners[0];
        const uint8_t player_race = py.misc.race_id;

        auto makeItem = [](int id) {
            Inventory_t item{};
            inventoryItemCopyTo(id, item);
            item.items_count = 1;
            return item;
        };

        // Identified weapons and armor with negative bonuses are worthless.
        Inventory_t weapon = makeItem(29); // dagger
        itemIdentifyAsStoreBought(weapon);
        weapon.to_hit = -1;
        CHECK(storeItemValue(weapon) == 0);

        Inventory_t armor = makeItem(103); // soft leather armor
        itemIdentifyAsStoreBought(armor);
        armor.to_ac = -1;
        CHECK(storeItemValue(armor) == 0);

        // Unknown ammo uses the base template cost; identified damaged ammo is worthless.
        Inventory_t ammo = makeItem(80); // arrow
        CHECK(!spellItemIdentified(ammo));
        CHECK(storeItemValue(ammo) == game_objects[ammo.id].cost);
        ammo = makeItem(80);
        itemIdentifyAsStoreBought(ammo);
        ammo.to_hit = -1;
        CHECK(storeItemValue(ammo) == 0);

        // Unidentified potions and rings use their fixed buy prices.
        Inventory_t potion = makeItem(222);
        CHECK(storeItemValue(potion) == 20);
        Inventory_t ring = makeItem(132);
        CHECK(storeItemValue(ring) == 45);

        // A known ring type without identified plusses uses the base template cost.
        ring = makeItem(132);
        itemSetAsIdentified(ring.category_id, ring.sub_category_id);
        CHECK(itemSetColorlessAsIdentified(ring.category_id, ring.sub_category_id, ring.identification));
        CHECK(!spellItemIdentified(ring));
        CHECK(storeItemValue(ring) == game_objects[ring.id].cost);

        // Unknown wands and staves use their fixed buy prices.
        Inventory_t wand = makeItem(269);
        CHECK(storeItemValue(wand) == 50);
        Inventory_t staff = makeItem(293);
        CHECK(storeItemValue(staff) == 70);

        // A known device type without identified charges uses the item cost.
        wand = makeItem(269);
        itemSetAsIdentified(wand.category_id, wand.sub_category_id);
        wand.cost = 123;
        CHECK(storeItemValue(wand) == 123);
        staff = makeItem(293);
        itemSetAsIdentified(staff.category_id, staff.sub_category_id);
        staff.cost = 77;
        CHECK(storeItemValue(staff) == 77);

        // Digging tools fall back to template cost, reject negative charges,
        // and clamp a negative computed value to zero.
        Inventory_t pick = makeItem(349);
        CHECK(!spellItemIdentified(pick));
        CHECK(storeItemValue(pick) == game_objects[pick.id].cost);
        pick = makeItem(349);
        itemIdentifyAsStoreBought(pick);
        pick.misc_use = -1;
        CHECK(storeItemValue(pick) == 0);
        pick = makeItem(349);
        itemIdentifyAsStoreBought(pick);
        pick.misc_use = 0; // template `misc_use` is 1, so the computed value is negative
        CHECK(storeItemValue(pick) == 0);

        // A zero-cost item cannot be sold.
        int32_t min_price = -1;
        int32_t max_price = -1;
        Inventory_t worthless = makeItem(21); // ration
        worthless.cost = 0;
        CHECK(storeItemSellPrice(store, min_price, max_price, worthless) == 0);

        // A race adjustment can reduce the price below one, which is clamped.
        owner.race = 5; // dwarf
        py.misc.race_id = 5;
        Inventory_t cheap = makeItem(21);
        cheap.cost = 1;
        CHECK(storeItemSellPrice(store, min_price, max_price, cheap) == 1);
        CHECK(min_price == 1 && max_price == 1);

        // Keep the minimum price from exceeding the maximum.
        py.misc.race_id = player_race;
        owner.race = player_race;
        owner.min_inflate = 150;
        owner.max_inflate = 100;
        Inventory_t valuable = makeItem(21);
        valuable.cost = 100;
        CHECK(storeItemSellPrice(store, min_price, max_price, valuable) == 100);
        CHECK(min_price == 100 && max_price == 100);

        // A full store accepts a matching group stack.
        store.unique_items_counter = STORE_MAX_DISCRETE_ITEMS;
        Inventory_t arrow = makeItem(80);
        store.inventory[0].item = arrow;
        store.inventory[0].item.items_count = 5;
        store.inventory[0].item.misc_use = 0;
        CHECK(arrow.sub_category_id > ITEM_GROUP_MIN);
        CHECK(storeCheckPlayerItemsCount(store, arrow));

        // A worthless item is refused.
        store.unique_items_counter = 0;
        int index_id = 123;
        storeCarryItem(0, index_id, worthless);
        CHECK(index_id == -1 && store.unique_items_counter == 0);

        // A group stack merges and its stored price is recalculated.
        store.unique_items_counter = 1;
        store.inventory[0].item = arrow;
        store.inventory[0].item.items_count = 5;
        store.inventory[0].item.misc_use = 0;
        store.inventory[0].cost = 0;
        Inventory_t more = arrow;
        more.items_count = 3;
        storeCarryItem(0, index_id, more);
        CHECK(index_id == 0 && store.inventory[0].item.items_count == 8);
        int32_t expected_min = 0;
        int32_t expected_max = 0;
        CHECK(storeItemSellPrice(store, expected_min, expected_max, store.inventory[0].item) > 0);
        CHECK(store.inventory[0].cost == -expected_max);

        py.misc.race_id = player_race;
        checkGameInvariants();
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
    return false;
}
