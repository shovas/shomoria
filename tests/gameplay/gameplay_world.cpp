// SPDX-License-Identifier: GPL-3.0-or-later
#include "gameplay_common.h"
#include <sstream>

bool runWorldScenario(GameDriver &driver, const std::string &name, Coord_t start) {
    (void) driver;
    (void) start;
    if (name == "score-coverage") {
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
        return true;
    }
    if (name == "file-help") {
        std::string screen_before = driver.terminal.screenText();
        driver.keys(std::string(1, '\x1b'));
        displayTextHelpFile(config::files::welcome_screen);
        CHECK(driver.terminal.screenText() == screen_before);
        return true;
    }
    if (name == "file-help-missing") {
        displayTextHelpFile("missing-help-file.txt");
        CHECK(driver.terminal.screenText().find("Can not find help file 'missing-help-file.txt'.") != std::string::npos);
        return true;
    }
    if (name == "file-splash") {
        driver.keys("x");
        displaySplashScreen();
        CHECK(driver.terminal.screenText().find("D U N G E O N S") != std::string::npos);
        std::string const splash_file = config::files::splash_screen;
        CHECK(std::rename(splash_file.c_str(), "data/splash-temp.txt") == 0);
        displaySplashScreen();
        CHECK(std::rename("data/splash-temp.txt", splash_file.c_str()) == 0);
        return true;
    }
    if (name == "file-death") {
        displayDeathFile(config::files::death_tomb);
        CHECK(driver.terminal.screenText().find("RIP") != std::string::npos);
        displayDeathFile("missing-death-file.txt");
        std::ofstream long_death_file("long-death.txt");
        for (int line = 0; line < 30; ++line)
            long_death_file << "line " << line << '\n';
        long_death_file.close();
        displayDeathFile("long-death.txt");
        std::remove("long-death.txt");
        return true;
    }
    if (name == "file-random-objects") {
        driver.keys("1\n5\nyobjects.txt\n");
        setRandomSeed(123);
        outputRandomLevelObjectsToFile();
        std::ifstream objects_file("objects.txt");
        std::string objects((std::istreambuf_iterator<char>(objects_file)), std::istreambuf_iterator<char>());
        CHECK(objects.find("*** Random Object Sampling:") != std::string::npos);
        CHECK(objects.find("*** 5 objects") != std::string::npos);
        CHECK(objects.find("*** For Level 1") != std::string::npos);
        CHECK(std::count(objects.begin(), objects.end(), '\n') >= 10);
        return true;
    }
    if (name == "file-random-objects-cancel") {
        driver.keys(std::string(1, '\x1b'));
        outputRandomLevelObjectsToFile();
        std::ifstream objects_file("objects.txt");
        CHECK(!objects_file.good());
        return true;
    }
    if (name == "file-random-objects-invalid-count") {
        driver.keys("1\n0\n");
        outputRandomLevelObjectsToFile();
        CHECK(driver.terminal.screenText().find("Parameters no good.") != std::string::npos);
        return true;
    }
    if (name == "file-random-objects-invalid-level-range") {
        driver.keys("-1\n1\n");
        outputRandomLevelObjectsToFile();
        CHECK(driver.terminal.screenText().find("Parameters no good.") != std::string::npos);
        driver.keys("1201\n1\n");
        outputRandomLevelObjectsToFile();
        CHECK(driver.terminal.screenText().find("Parameters no good.") != std::string::npos);
        return true;
    }
    if (name == "file-random-objects-cancel-count") {
        driver.keys(std::string("1\n") + '\x1b');
        outputRandomLevelObjectsToFile();
        return true;
    }
    if (name == "file-random-objects-cancel-file") {
        driver.keys(std::string("1\n1\ny") + '\x1b');
        outputRandomLevelObjectsToFile();
        return true;
    }
    if (name == "file-random-objects-invalid-level-text") {
        driver.keys("x\n");
        outputRandomLevelObjectsToFile();
        return true;
    }
    if (name == "file-random-objects-invalid-count-text") {
        driver.keys("1\nx\n");
        outputRandomLevelObjectsToFile();
        return true;
    }
    if (name == "file-random-objects-empty-filename") {
        driver.keys("1\n1\ny\n");
        outputRandomLevelObjectsToFile();
        return true;
    }
    if (name == "file-random-objects-count-cap") {
        driver.keys("1\n10001\nyobjects-cap.txt\n");
        setRandomSeed(123);
        outputRandomLevelObjectsToFile();
        std::remove("objects-cap.txt");
        return true;
    }
    if (name == "file-random-objects-open-failure") {
        driver.keys("1\n1\nymissing-dir/objects.txt\n");
        outputRandomLevelObjectsToFile();
        return true;
    }
    if (name == "ui-string-input") {
        char value[16] = {};
        config::options::error_beep_sound = false;
        driver.keys(std::string(1, CTRL_KEY('A')) + std::string(1, CTRL_KEY('H')) + "a" + std::string(1, CTRL_KEY('H')) + "bc  \n");
        CHECK(getStringInput(value, Coord_t{0, 75}, 10));
        CHECK(std::string(value) == "bc");
        return true;
    }
    if (name == "ui-eof-input") {
        driver.terminal.endOfInput();
        CHECK(getKeyInput() == ESCAPE);
        CHECK(eof_flag == 1);
        return true;
    }
    if (name == "ui-eof-before-character") {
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
        return true;
    }
    if (name == "ui-eof-panic-save-failure") {
        config::files::save_game = "missing-directory/eof-panic-save.sav";
        (void) std::remove(config::files::save_game.c_str());
        game.character_generated = true;
        game.character_saved = false;
        game.character_is_dead = false;
        dg.game_turn = 100;
        for (int i = 0; i <= 100; ++i)
            driver.terminal.endOfInput();
        driver.keys(std::string(1000, ESCAPE));
        bool exited = false;
        for (int i = 0; i <= 100 && !exited; ++i) {
            try {
                (void) getKeyInput();
            } catch (const TerminalExit &) {
                exited = true;
            }
        }
        CHECK(exited);
        CHECK(std::string(game.character_died_from) == "panic: unexpected eof");
        CHECK(game.character_is_dead);
        (void) std::remove(config::files::save_game.c_str());
        return true;
    }
    if (name == "ui-eof-panic-save") {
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
        return true;
    }
    if (name == "game-save-negative-turn") {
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
        return true;
    }
    if (name == "game-start-quit") {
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
        return true;
    }
    if (name == "game-start-level-transition") {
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
        return true;
    }
    if (name == "game-regeneration-overflow") {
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
        return true;
    }
    if (name == "game-start-dead-save") {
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
        return true;
    }
    if (name == "game-start-wizard-decline") {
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
        return true;
    }
    if (name == "game-start-eof-save-failure") {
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
        return true;
    }
    if (name == "game-start-eof-save") {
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
        return true;
    }
    if (name == "ui-render-states") {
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
        return true;
    }
    if (name == "look-centre-second-ray") {
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        config::options::highlight_seams = true;
        for (int y = start.y - 6; y <= start.y + 16; ++y)
            for (int x = start.x - 4; x <= start.x + 22; ++x) {
                auto &tile = dg.floor[y][x];
                tile.feature_id = TILE_CORR_FLOOR;
                tile.permanent_light = true;
                tile.temporary_light = false;
                tile.treasure_id = 0;
            }
        dg.floor[start.y][start.x].creature_id = 1;
        const int object_id = popt();
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), game.treasure.list[object_id]);
        bool aborted = false;
        // Shallow-angle positions in each quadrant: the second centre ray
        // covers the mirror half of each quadrant before the next
        // quadrant's first ray is tried.
        const int positions[][2] = {{3, -1}, {2, -1}, {4, -1}, {3, -2}, {5, -1}, {5, -2}, {6, -2},  {8, -3}, {-3, -1}, {-5, -2},
                                    {1, 3},  {2, 3},  {1, 5},  {2, 5},  {-1, 3}, {-2, 4}, {-4, -2}, {6, -1}, {10, -2}, {12, -3}};
        for (const auto &position : positions) {
            auto &tile = dg.floor[start.y + position[0]][start.x + position[1]];
            tile.treasure_id = (uint8_t) object_id;
            driver.terminal.clearInput();
            message_ready_to_print = false;
            driver.keys(std::string("5") + ESCAPE + std::string(100, ' '));
            look();
            aborted = aborted || messageContains(driver, "--Aborting look--");
            tile.treasure_id = 0;
        }
        CHECK(aborted);
        dg.floor[start.y][start.x + 1].treasure_id = (uint8_t) object_id;
        config::options::highlight_seams = false;
        checkGameInvariants();
        return true;
    }
    if (name == "look-opaque-window-find") {
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        config::options::highlight_seams = true;
        for (int y = start.y - 6; y <= start.y + 16; ++y)
            for (int x = start.x - 4; x <= start.x + 22; ++x) {
                auto &tile = dg.floor[y][x];
                tile.feature_id = TILE_CORR_FLOOR;
                tile.permanent_light = true;
                tile.temporary_light = false;
                tile.treasure_id = 0;
            }
        dg.floor[start.y][start.x].creature_id = 1;
        const int object_id = popt();
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), game.treasure.list[object_id]);
        bool aborted = false;
        // Ray rows 8-9 south start at x=16/18 within sight range. Put an
        // opaque granite tile first in the row and a floor object tile
        // next: the scan advances past the opaque tile and finds the
        // object while looking for the next window.
        for (int dy : {8, 9}) {
            const int wall_dx = dy == 8 ? 16 : 18;
            auto &wall = dg.floor[start.y + dy][start.x + wall_dx];
            wall.feature_id = TILE_GRANITE_WALL;
            wall.permanent_light = true;
            for (int dx = wall_dx + 1; dx <= wall_dx + 2; ++dx) {
                auto &tile = dg.floor[start.y + dy][start.x + dx];
                tile.feature_id = TILE_CORR_FLOOR;
                tile.permanent_light = true;
                tile.treasure_id = (uint8_t) object_id;
                for (char direction : {'6', '3', '5'}) {
                    driver.terminal.clearInput();
                    message_ready_to_print = false;
                    driver.keys(std::string(1, direction) + ESCAPE + std::string(100, ' '));
                    look();
                    aborted = aborted || messageContains(driver, "--Aborting look--");
                }
                tile.treasure_id = 0;
            }
            wall.feature_id = TILE_CORR_FLOOR;
        }
        CHECK(aborted);
        dg.floor[start.y][start.x + 1].treasure_id = (uint8_t) object_id;
        config::options::highlight_seams = false;
        checkGameInvariants();
        return true;
    }
    if (name == "look-sweep") {
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        config::options::highlight_seams = true;
        // Open a lit floor area around the player (farther east for the
        // sight-limit windows) and sweep one object through it, looking
        // in every direction from each position.
        for (int y = start.y - 6; y <= start.y + 16; ++y)
            for (int x = start.x - 4; x <= start.x + 22; ++x) {
                auto &tile = dg.floor[y][x];
                tile.feature_id = TILE_CORR_FLOOR;
                tile.permanent_light = true;
                tile.temporary_light = false;
                tile.treasure_id = 0;
            }
        dg.floor[start.y][start.x].creature_id = 1;
        const int object_id = popt();
        inventoryItemCopyTo(WorldBuilder::itemId("dagger"), game.treasure.list[object_id]);

        message_ready_to_print = false;
        driver.keys("5" + std::string(200, ' '));
        look();
        CHECK(messageContains(driver, "You see nothing of interest."));
        // ESC is queued after each direction below: it is the pause key
        // that makes lookSee report a find and abort the scan.

        bool aborted = false;
        auto note_abort = [&]() {
            for (const auto &message : driver.snapshot().messages)
                aborted = aborted || message.find("--Aborting look--") != std::string::npos;
        };

        for (char direction : {'1', '3', '6', '9'}) {
            for (int dy = -6; dy <= 16; ++dy)
                for (int dx = -4; dx <= 20; ++dx) {
                    if (dy == 0 && dx == 0)
                        continue;
                    auto &tile = dg.floor[start.y + dy][start.x + dx];
                    tile.treasure_id = (uint8_t) object_id;
                    message_ready_to_print = false;
                    driver.keys(std::string(1, direction) + ESCAPE + std::string(100, ' '));
                    look();
                    note_abort();
                    tile.treasure_id = 0;
                }
        }
        for (int dy = -6; dy <= 16; ++dy)
            for (int dx = -4; dx <= 20; ++dx) {
                if (dy == 0 && dx == 0)
                    continue;
                auto &tile = dg.floor[start.y + dy][start.x + dx];
                tile.treasure_id = (uint8_t) object_id;
                message_ready_to_print = false;
                driver.keys(std::string("5") + ESCAPE + std::string(100, ' '));
                look();
                note_abort();
                tile.treasure_id = 0;
            }
        // Objects on wall tiles can be found while scanning for the next
        // window past an opaque tile.
        for (int dy = -6; dy <= 16; ++dy) {
            auto &tile = dg.floor[start.y + dy][start.x + 18];
            tile.feature_id = TILE_GRANITE_WALL;
            tile.permanent_light = true;
            tile.treasure_id = (uint8_t) object_id;
            for (char direction : {'6', '5'}) {
                message_ready_to_print = false;
                driver.keys(std::string(1, direction) + ESCAPE + std::string(100, ' '));
                look();
                note_abort();
            }
            tile.treasure_id = 0;
            tile.feature_id = TILE_CORR_FLOOR;
        }
        // Focused centre looks at shallow angles (each repeated once so a
        // leftover ESC from a previous direction prompt cannot skip it).
        for (int dy : {-2, -1, 1, 2})
            for (int dx = 1; dx <= 5; ++dx) {
                auto &tile = dg.floor[start.y + dy][start.x + dx];
                tile.treasure_id = (uint8_t) object_id;
                for (int attempt = 0; attempt < 2; ++attempt) {
                    message_ready_to_print = false;
                    driver.keys(std::string("5") + ESCAPE + std::string(100, ' '));
                    look();
                    note_abort();
                }
                tile.treasure_id = 0;
            }
        // Objects on wall tiles outside the room, in rows the ray windows
        // enter through an opaque first tile.
        for (int dy : {-8, -7, 17, 18})
            for (int dx = 5; dx <= 15; dx += 5) {
                auto &tile = dg.floor[start.y + dy][start.x + dx];
                const auto original_feature = tile.feature_id;
                tile.feature_id = TILE_GRANITE_WALL;
                tile.permanent_light = true;
                tile.treasure_id = (uint8_t) object_id;
                for (char direction : {'6', '3', '9', '5'})
                    for (int attempt = 0; attempt < 2; ++attempt) {
                        message_ready_to_print = false;
                        driver.keys(std::string(1, direction) + ESCAPE + std::string(100, ' '));
                        look();
                        note_abort();
                    }
                tile.treasure_id = 0;
                tile.feature_id = original_feature;
            }
        CHECK(aborted);
        dg.floor[start.y][start.x + 1].treasure_id = (uint8_t) object_id;
        config::options::highlight_seams = false;
        checkGameInvariants();
        return true;
    }
    if (name == "dungeon-allocate-unknown-type") {
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        auto count_objects = [&]() {
            int count = 0;
            for (int y = 0; y < dg.height; ++y)
                for (int x = 0; x < dg.width; ++x)
                    count += dg.floor[y][x].treasure_id != 0;
            return count;
        };
        const int before = count_objects();
        setRandomSeed(1);
        dungeonAllocateAndPlaceObject([](int) { return true; }, 99, 1);
        CHECK(count_objects() == before);
        return true;
    }
    if (name == "dungeon-tile-symbols") {
        driver.finalizeFixture();
        driver.terminal.autoPaginate(true);
        config::options::highlight_seams = true;
        auto &magma = dg.floor[start.y - 1][start.x + 1];
        magma.feature_id = TILE_MAGMA_WALL;
        magma.permanent_light = true;
        magma.treasure_id = 0;
        CHECK(caveGetTileSymbol(Coord_t{start.y - 1, start.x + 1}) == '%');
        auto &granite = dg.floor[start.y + 1][start.x + 1];
        granite.feature_id = TILE_GRANITE_WALL;
        granite.permanent_light = true;
        granite.treasure_id = 0;
        CHECK(caveGetTileSymbol(Coord_t{start.y + 1, start.x + 1}) == '#');
        config::options::highlight_seams = false;
        CHECK(caveGetTileSymbol(Coord_t{start.y - 1, start.x + 1}) == '#');
        return true;
    }
    if (name == "score-open-failure") {
        // With no score file present, both writers report the open failure.
        (void) std::remove(config::files::scores.c_str());
        driver.terminal.autoPaginate(true);
        game.noscore = 0;
        panic_save = false;
        recordNewHighScore();
        CHECK(messageContains(driver, "Error opening score file '" + config::files::scores + "'."));
        showScoresScreen();
        CHECK(messageContains(driver, "Error opening score file '" + config::files::scores + "'."));
        return true;
    }
    if (name == "look-basic") {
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
        return true;
    }
    if (name == "game-options") {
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
        return true;
    }
    if (name == "game-status-branches") {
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

        return true;
    }
    if (name == "game-food-fainting") {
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
        return true;
    }
    if (name == "game-poison-adjustments") {
        driver.world.option("random_monsters", 0);
        DungeonSession session;
        initializeDungeonSession(session);
        session.random_monsters = false;
        py.misc.max_hp = 20000;
        py.flags.food = 7500;
        const struct {
            int constitution;
            int even_turn_damage;
            int odd_turn_damage;
        } cases[] = {
            {0, 0, 0}, {3, 4, 4}, {4, 3, 3}, {5, 3, 3}, {6, 2, 2},
            {7, 1, 1}, {17, 1, 0}, {18, 1, 0}, {94, 1, 0}, {117, 0, 1},
        };
        for (const auto &test : cases) {
            py.stats.used[PlayerAttr::A_CON] = test.constitution;
            for (int turn : {2, 3}) {
                py.misc.current_hp = py.misc.max_hp;
                py.flags.poisoned = 2;
                session.turn_prepared = false;
                dg.game_turn = turn - 1;
                CHECK(advanceDungeonSession(session, false) == DungeonStep::NeedsInput);
                CHECK(py.flags.poisoned == 1);
                int damage = turn == 2 ? test.even_turn_damage : test.odd_turn_damage;
                CHECK(py.misc.current_hp == py.misc.max_hp - damage);
            }
        }
        return true;
    }
    if (name == "game-session-boundaries") {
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
        CHECK(monster_seed < 10000);
        setRandomSeed(monster_seed);
        int monsters_before = next_free_monster_id;
        CHECK(advanceDungeonSession(session, false) == DungeonStep::NeedsInput);
        CHECK(next_free_monster_id == monsters_before + 1);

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
        return true;
    }
    if (name == "game-enchantment-detection") {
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
        return true;
    }
    if (name == "game-start-new") {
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
        return true;
    }
    if (name == "game-start-mage" || name == "game-start-priest") {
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
        return true;
    }
    if (name == "game-timer-expirations") {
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
        return true;
    }
    if (name == "game-direction") {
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
        return true;
    }
    if (name == "player-stats") {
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
        return true;
    }
    if (name == "player-misc-edges") {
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
        py.misc.current_hp = (int16_t) old_hp;
        game.character_is_dead = false;
        dg.generate_new_level = false;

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
        return true;
    }
    if (name == "player-math-edges") {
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
        return true;
    }
    if (name == "player-rest-edges") {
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
        return true;
    }
    if (name == "player-takeoff-positions") {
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
        return true;
    }
    if (name == "object-compaction") {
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
        return true;
    }
    if (name == "character-create" || name == "character-create-female" || name == "character-create-exit" || name == "character-create-troll" ||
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

        return true;
    }
    if (name == "wizard-toggle-command") {
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(1, CTRL_KEY('W')) + " y");
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(game.wizard_mode && (game.noscore & 0x2) != 0);
        CHECK(driver.step() == DungeonStep::NeedsInput);
        driver.keys(std::string(1, CTRL_KEY('W')));
        CHECK(driver.step() == DungeonStep::ActionCompleted);
        CHECK(!game.wizard_mode);
        return true;
    }
    if (name == "load-upstream-fixture") {
        checkLifecycleSave("fixtures/upstream-3bf8abc.sav", false);
        return true;
    }
    if (name == "save-roundtrip" || name == "load-fixture") {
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
                bool generate_attempt = true;
                (void) loadGame(generate_attempt);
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
                bool generate_attempt = true;
                (void) loadGame(generate_attempt);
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
                bool generate_attempt = true;
                (void) loadGame(generate_attempt);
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
                bool generate_attempt = true;
                (void) loadGame(generate_attempt);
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
                bool generate_attempt = true;
                (void) loadGame(generate_attempt);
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
                bool generate_attempt = true;
                (void) loadGame(generate_attempt);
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
                    bool generate_file = true;
                    (void) loadGame(generate_file);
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
            next_free_monster_id = config::monsters::MON_MIN_INDEX_ID;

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
                bool generate_attempt = true;
                (void) loadGame(generate_attempt);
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
        return true;
    }
    if (name == "load-old-version") {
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
        return true;
    }
    if (name == "load-alive-attempt") {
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
        return true;
    }
    if (name == "missing-save") {
        config::files::save_game = "does-not-exist.sav";
        bool generate = false;
        CHECK(!loadGame(generate));
        CHECK(generate);
        return true;
    }
    if (name == "wizard-enter") {
        driver.keys(" n y");
        CHECK(!enterWizardMode());
        CHECK(!game.wizard_mode);
        CHECK(game.noscore == 0);
        CHECK(enterWizardMode());
        CHECK(game.wizard_mode);
        CHECK((game.noscore & 0x2) != 0);
        return true;
    }
    if (name == "wizard-enter-noscore") {
        game.noscore = 1;
        CHECK(enterWizardMode());
        CHECK(game.wizard_mode);
        CHECK(game.noscore == 3);
        return true;
    }
    if (name == "wizard-cure") {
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
        return true;
    }
    if (name == "wizard-jump") {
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
        return true;
    }
    if (name == "wizard-experience") {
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
        return true;
    }
    if (name == "wizard-character-adjustment-boundaries") {
        driver.keys(wizardCharacterAdjustmentInput({"2", "2", "2", "2", "2", "2", "0", "-1", "-1", "-1", "-2", "-1", "-1", "-1", "-1", "-1"}));
        wizardCharacterAdjustment();
        driver.keys(wizardCharacterAdjustmentInput({"119", "119", "119", "119", "119", "119", "32768", "32768", "0", "201", "19", "201", "201", "201", "201", "999"}));
        wizardCharacterAdjustment();
        driver.keys(wizardCharacterAdjustmentInput({"x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x", "x"}));
        wizardCharacterAdjustment();
        return true;
    }
    if (name == "wizard-character-adjustment") {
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
        return true;
    }
    if (name.find("wizard-character-adjustment-cancel-") == 0) {
        int cancel_at = std::stoi(name.substr(name.rfind('-') + 1));
        std::string input;
        for (int i = 1; i < cancel_at; ++i)
            input += "20\n";
        input += '\x1b';
        driver.keys(input);
        wizardCharacterAdjustment();
        return true;
    }
    if (name.find("wizard-create-object-cancel-") == 0) {
        static const char *values[] = {"10\n", "x\n", "1\n", "10\n", "1\n", "1\n", "4\n", "1\n", "1\n", "0\n", "0\n", "0\n", "0\n", "100\n", "1\n"};
        int cancel_at = std::stoi(name.substr(name.rfind('-') + 1));
        std::string input = " "; // Dismiss the warning message before entering the first field.
        for (int i = 1; i < cancel_at; ++i)
            input += values[i - 1];
        input += '\x1b';
        driver.keys(input);
        wizardCreateObjects();
        return true;
    }
    if (name == "wizard-command-branches") {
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
        return true;
    }
    if (name == "wizard-command-dispatch") {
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
        return true;
    }
    if (name == "wizard-drop-random-items") {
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
        return true;
    }
    if (name == "wizard-summon-monster") {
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
        return true;
    }
    if (name == "wizard-light") {
        dg.floor[py.pos.y][py.pos.x].permanent_light = false;
        wizardLightUpDungeon();
        CHECK(dg.floor[py.pos.y][py.pos.x].permanent_light);
        wizardLightUpDungeon();
        CHECK(!dg.floor[py.pos.y][py.pos.x].permanent_light);
        return true;
    }
    if (name == "wizard-generate-object") {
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
        return true;
    }
    if (name == "wizard-generate-object-boundaries") {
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
        return true;
    }
    if (name == "wizard-generate-object-cancel" || name == "wizard-generate-object-invalid") {
        driver.keys(name == "wizard-generate-object-cancel" ? std::string(1, '\x1b') : "abc\n");
        wizardGenerateObject();
        return true;
    }
    if (name == "wizard-create-object-allocate" || name == "wizard-create-object-abort") {
        driver.keys(wizardObjectInput(name == "wizard-create-object-allocate" ? 'y' : 'n'));
        wizardCreateObjects();
        int object_id = dg.floor[py.pos.y][py.pos.x].treasure_id;
        if (name == "wizard-create-object-allocate") {
            CHECK(object_id != 0);
            CHECK(game.treasure.list[object_id].id == config::dungeon::objects::OBJ_WIZARD);
            CHECK(game.treasure.list[object_id].cost == 100);
            CHECK(game.treasure.list[object_id].flags == 0x80000001u);
            CHECK(messageContains(driver, "Allocated."));
            driver.keys(wizardObjectInput('y'));
            wizardCreateObjects();
            CHECK(dg.floor[py.pos.y][py.pos.x].treasure_id != 0);
        } else {
            CHECK(object_id == 0);
            CHECK(messageContains(driver, "Aborted."));
        }
        return true;
    }
    if (name == "wizard-create-object-invalid-numbers") {
        driver.keys(wizardObjectInvalidNumbers());
        wizardCreateObjects();
        CHECK(messageContains(driver, "Aborted."));
        return true;
    }
    return false;
}

void checkLifecycleSave(const char *path, bool resumed) {
    config::files::save_game = path;
    py = Player_t{};
    dg = Dungeon_t{};
    dg.game_turn = -1;
    game = Game_t{};
    bool generate = true;
    CHECK(loadGame(generate));
    CHECK(!generate);
    CHECK(std::string(py.misc.name) == "Upstream Hero");
    CHECK(py.misc.race_id == 0 && py.misc.class_id == 0 && py.misc.level == 1);
    CHECK(py.misc.current_hp == 20 && py.misc.au == 242 && py.pack.unique_items == 5);
    const int expected_ids[] = {344, 103, 123, 30, 365};
    const int expected_counts[] = {5, 1, 1, 1, 5};
    for (int slot = 0; slot < py.pack.unique_items; ++slot) {
        const auto &item = py.inventory[slot];
        CHECK(item.id == expected_ids[slot] && item.items_count == expected_counts[slot]);
    }
    CHECK(py.equipment_count == 0);
    for (int slot = PlayerEquipment::Wield; slot < PLAYER_INVENTORY_SIZE; ++slot)
        CHECK(py.inventory[slot].category_id == TV_NOTHING);

    const int expected_turn = resumed ? 4 : 2;
    const int expected_x = resumed ? 62 : 63;
    if (dg.game_turn != expected_turn || dg.current_level != 0 || py.pos.y != 20 || py.pos.x != expected_x) {
        std::ostringstream error;
        error << "Expected turn " << expected_turn << ", depth 0, position (20," << expected_x
              << "). Observed turn " << dg.game_turn << ", depth " << dg.current_level
              << ", position (" << py.pos.y << ',' << py.pos.x << ").";
        throw std::runtime_error(error.str());
    }
    CHECK(dg.floor[20][expected_x].creature_id == 1);
}
