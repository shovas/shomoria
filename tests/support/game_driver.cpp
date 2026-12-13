// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_driver.h"
#include "world.h"
#include "game_invariants.h"
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <memory>
#include <sstream>

namespace {
void writeFile(const std::string &path, const std::string &value) {
    std::unique_ptr<FILE, decltype(&fclose)> file(fopen(path.c_str(), "wb"), fclose);
    if (!file || fwrite(value.data(), 1, value.size(), file.get()) != value.size())
        throw std::runtime_error("Cannot write artifact: " + path);
}
} // namespace
GameDriver::GameDriver(bool color) : previous(&terminalBackend()), terminal(color) {
    setTerminalBackend(&terminal);
    if (!terminalInitialize())
        throw std::runtime_error("Cannot initialize memory terminal");
}
GameDriver::~GameDriver() {
    if (std::uncaught_exception()) {
        try {
            writeArtifacts("failure");
        } catch (...) {
        }
    }
    terminalRestore();
    setTerminalBackend(previous);
}
void GameDriver::load(const std::string &fixture) {
    if (initialized)
        throw std::runtime_error("Use a fresh process for each scenario");
    loadWorld(fixture.c_str());
    initializeDungeonAllocationTables();
    playerInitializeBaseExperienceLevels();
    py.flags.food = 7500;
    py.flags.food_digested = 2;
    py.misc.experience_factor = 100;
    for (int i = 0; i < 6; ++i) {
        py.stats.max[i] = py.stats.current[i] = py.stats.used[i] = 10;
        py.stats.modified[i] = 10;
    }
    for (auto &item : py.inventory)
        inventoryItemCopyTo(config::dungeon::objects::OBJ_NOTHING, item);
    initializeDungeonSession(session);
    initialized = true;
    terminal.setTurn(dg.game_turn);
    terminal.trace.push_back("fixture=" + fixture + " seed=42 clock=1700000000");
}
void GameDriver::finalizeFixture() {
    if (world.freeze()) {
        initializeDungeonSession(session);
        session.random_monsters = world.randomMonsters();
        printCharacterStatsBlock();
        drawDungeonPanel();
    }
}
void GameDriver::enableInvariantChecks() {
    finalizeFixture();
    invariant_checks = true;
    checkGameInvariants();
}
void GameDriver::keys(const std::string &bytes) {
    terminal.keys(bytes);
}
void GameDriver::run(int direction) {
    const char *sequences[] = {nullptr, "\033[1;2F", "\033[1;2B", "\033[6;2~", "\033[1;2D", nullptr, "\033[1;2C", "\033[1;2H", "\033[1;2A", "\033[5;2~"};
    if (direction < 1 || direction > 9 || direction == 5)
        throw std::runtime_error("Invalid running direction");
    keys(sequences[direction]);
}
void GameDriver::scheduleInterrupt(int after_turns) {
    if (after_turns < 1)
        throw std::runtime_error("Interrupt offset must be positive");
    terminal.interrupt(dg.game_turn + after_turns);
}
DungeonStep GameDriver::step() {
    if (!initialized)
        throw std::runtime_error("Load a scenario before stepping");
    if (exited)
        return DungeonStep::Exited;
    finalizeFixture();
    bool prepared = session.turn_prepared;
    int prior_turn = dg.game_turn;
    terminal.setTurn(dg.game_turn + (session.turn_prepared ? 0 : 1));
    DungeonStep result;
    try {
        result = advanceDungeonSession(session, false);
    } catch (const TerminalExit &) {
        exited = true;
        result = DungeonStep::Exited;
    }
    if (result == DungeonStep::Exited)
        exited = true;
    if (invariant_checks) {
        checkGameInvariants();
        if (result != DungeonStep::Exited && result != DungeonStep::LevelChanged && dg.game_turn != prior_turn + (prepared ? 0 : 1))
            throw GameInvariantError("turn_progression", "prepared turns must not tick again on free actions or input waits");
    }
    terminal.trace.push_back("step turn=" + std::to_string(dg.game_turn) + " result=" + stepName(result) + " player=" + std::to_string(py.pos.y) + "," + std::to_string(py.pos.x));
    return result;
}
DungeonStep GameDriver::stepTurn(const std::string &action) {
    if (exited)
        return DungeonStep::Exited;
    if (terminal.inputReady())
        throw std::runtime_error("Turn action requires an empty command queue");

    keys(action.empty() ? (config::options::use_roguelike_keys ? "." : "5") : action);
    terminal.autoPaginate(true);
    try {
        DungeonStep result = step();
        terminal.autoPaginate(false);
        // Forced turns (such as paralysis) can complete without reading the
        // default rest command. Discard that fallback before the next turn.
        if (action.empty() && terminal.inputReady())
            (void) terminal.read(0);
        if (result == DungeonStep::ActionCompleted || result == DungeonStep::NeedsInput ||
            (result == DungeonStep::TurnCompleted && terminal.inputReady()))
            throw std::runtime_error("Turn action did not complete and consume its input");
        return result;
    } catch (...) {
        terminal.autoPaginate(false);
        throw;
    }
}
DungeonStep GameDriver::advance(int max_steps, bool until_stopped) {
    if (max_steps < 1)
        throw std::runtime_error("Step budget must be positive");
    for (int i = 0; i < max_steps; ++i) {
        DungeonStep result = step();
        if (result == DungeonStep::NeedsInput || result == DungeonStep::LevelChanged || result == DungeonStep::Exited)
            return result;
        if (until_stopped && py.running_tracker == 0 && py.flags.rest == 0 && game.command_count == 0)
            return result;
    }
    throw std::runtime_error("Scenario exceeded step budget " + std::to_string(max_steps));
}
GameSnapshot GameDriver::snapshot() const {
    GameSnapshot value{py.pos, dg.game_turn, py.misc.current_hp, py.misc.au, py.running_tracker != 0, game.character_is_dead, game.character_saved, {}, {}, {}};
    for (int i = 0; i < MESSAGE_HISTORY_SIZE; ++i) {
        int index = (last_message_id + 1 + i) % MESSAGE_HISTORY_SIZE;
        if (messages[index][0])
            value.messages.emplace_back(messages[index]);
    }
    value.inventory.assign(py.inventory, py.inventory + PLAYER_INVENTORY_SIZE);
    for (const auto &row : dg.floor)
        value.tiles.insert(value.tiles.end(), row, row + MAX_WIDTH);
    return value;
}
std::string GameDriver::stateJson() const {
    auto value = snapshot();
    std::ostringstream out;
    out << "{\"turn\":" << value.turn << ",\"player\":{\"y\":" << value.player.y << ",\"x\":" << value.player.x << ",\"hp\":" << value.hp << ",\"gold\":" << value.gold
        << ",\"max_hp\":" << py.misc.max_hp << ",\"level\":" << py.misc.level << "},\"running\":" << (value.running ? "true" : "false")
        << ",\"dead\":" << (value.dead ? "true" : "false") << ",\"saved\":" << (value.saved ? "true" : "false") << ",\"rng_state\":" << getRandomSeed() << ",\"messages\":[";
    for (size_t i = 0; i < value.messages.size(); ++i) {
        if (i)
            out << ',';
        out << jsonString(value.messages[i]);
    }
    out << "],\"player_status\":{\"max_hp\":" << py.misc.max_hp << ",\"poisoned\":" << py.flags.poisoned << ",\"blind\":" << py.flags.blind << ",\"confused\":" << py.flags.confused
        << ",\"paralysis\":" << py.flags.paralysis << ",\"food\":" << py.flags.food << "},\"monsters\":[";
    for (int id = config::monsters::MON_MIN_INDEX_ID; id < std::min((int) next_free_monster_id, (int) MON_TOTAL_ALLOCATIONS); ++id) {
        if (id != config::monsters::MON_MIN_INDEX_ID)
            out << ',';
        const auto &monster = monsters[id];
        out << "{\"id\":" << id << ",\"kind_id\":" << monster.creature_id
            << ",\"name\":" << jsonString(monster.creature_id < MON_MAX_CREATURES ? creatures_list[monster.creature_id].name : "<invalid>") << ",\"y\":" << monster.pos.y
            << ",\"x\":" << monster.pos.x << ",\"hp\":" << monster.hp << ",\"sleep\":" << monster.sleep_count << '}';
    }
    out << "],\"objects\":[";
    bool first_object = true;
    for (int y = 0; y < std::min((int) dg.height, (int) MAX_HEIGHT); ++y)
        for (int x = 0; x < std::min((int) dg.width, (int) MAX_WIDTH); ++x) {
            int id = dg.floor[y][x].treasure_id;
            if (!id || id >= LEVEL_MAX_OBJECTS)
                continue;
            if (!first_object)
                out << ',';
            first_object = false;
            const auto &item = game.treasure.list[id];
            out << "{\"id\":" << id << ",\"kind_id\":" << item.id << ",\"y\":" << y << ",\"x\":" << x << ",\"count\":" << (int) item.items_count << '}';
        }
    out << "],\"inventory\":[";
    for (size_t i = 0; i < value.inventory.size(); ++i) {
        if (i)
            out << ',';
        const auto &item = value.inventory[i];
        out << "{\"slot\":" << i << ",\"kind_id\":" << item.id << ",\"category\":" << (int) item.category_id << ",\"count\":" << (int) item.items_count << '}';
    }
    auto cursor = terminal.cursor();
    out << "],\"exited\":" << (exited ? "true" : "false") << ",\"turn_prepared\":" << (session.turn_prepared ? "true" : "false") << ",\"cursor\":{\"y\":" << cursor.y
        << ",\"x\":" << cursor.x << "},\"dungeon\":{\"height\":" << dg.height << ",\"width\":" << dg.width << ",\"tiles\":[";
    for (int y = 0; y < std::min((int) dg.height, (int) MAX_HEIGHT); ++y)
        for (int x = 0; x < std::min((int) dg.width, (int) MAX_WIDTH); ++x) {
            if (y || x)
                out << ',';
            const auto &tile = dg.floor[y][x];
            out << "{\"feature\":" << (int) tile.feature_id << ",\"creature\":" << (int) tile.creature_id << ",\"treasure\":" << (int) tile.treasure_id << '}';
        }
    out << "]},\"screen\":" << terminal.cellsJson() << '}';
    return out.str();
}
void GameDriver::writeArtifacts(const std::string &prefix) const {
    writeFile(prefix + "-state.json", stateJson() + "\n");
    writeFile(prefix + "-screen.txt", terminal.screenText());
    std::string trace;
    for (const auto &event : terminal.trace)
        trace += event + '\n';
    writeFile(prefix + "-trace.txt", trace);
}
const char *stepName(DungeonStep result) {
    switch (result) {
        case DungeonStep::NeedsInput:
            return "needs_input";
        case DungeonStep::ActionCompleted:
            return "action_completed";
        case DungeonStep::TurnCompleted:
            return "turn_completed";
        case DungeonStep::LevelChanged:
            return "level_changed";
        case DungeonStep::Exited:
            return "exited";
    }
    return "unknown";
}
