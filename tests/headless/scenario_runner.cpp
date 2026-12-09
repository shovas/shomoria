// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_driver.h"
#include "scenario_assertion.h"
#include "game_invariants.h"
#include <sstream>
#include <memory>

namespace {
std::string hexKeys(const std::string &value) {
    if (value.empty() || value.size() % 2)
        throw std::runtime_error("Keys must be a nonempty even-length hexadecimal string");
    std::string result;
    for (size_t i = 0; i < value.size(); i += 2) {
        auto digit = [](char ch) -> int {
            if (ch >= '0' && ch <= '9')
                return ch - '0';
            if (ch >= 'a' && ch <= 'f')
                return ch - 'a' + 10;
            if (ch >= 'A' && ch <= 'F')
                return ch - 'A' + 10;
            throw std::runtime_error("Invalid hexadecimal key");
        };
        result += (char) (digit(value[i]) * 16 + digit(value[i + 1]));
    }
    return result;
}
int number(std::istringstream &line) {
    int value;
    if (!(line >> value))
        throw std::runtime_error("Expected integer argument");
    return value;
}
void setup(GameDriver &driver, std::istringstream &line) {
    std::string field;
    line >> field;
    if (field == "done")
        driver.finalizeFixture();
    else if (field == "seed")
        driver.world.seed(number(line));
    else if (field == "player") {
        std::string name;
        line >> name;
        driver.world.player(name, number(line));
    } else if (field == "position") {
        int y = number(line), x = number(line);
        driver.world.position(y, x);
    } else if (field == "option") {
        std::string name;
        line >> name;
        driver.world.option(name, number(line));
    } else if (field == "inventory") {
        std::string kind;
        line >> kind;
        int count = number(line), identified = number(line);
        driver.world.inventory(kind, count, identified);
    } else if (field == "terrain") {
        int y = number(line), x = number(line);
        std::string kind;
        line >> kind;
        driver.world.terrain(y, x, kind, number(line));
    } else if (field == "object") {
        std::string kind;
        line >> kind;
        int y = number(line), x = number(line);
        int count = number(line), identified = number(line);
        driver.world.object(kind, y, x, count, identified);
    } else if (field == "monster") {
        std::string kind;
        line >> kind;
        int y = number(line), x = number(line), hp = number(line), sleep = number(line);
        driver.world.monster(kind, y, x, hp, sleep);
    } else
        throw std::runtime_error("Unknown setup field: " + field);
}
void assertion(GameDriver &driver, std::istringstream &line) {
    auto state = driver.snapshot();
    std::string field;
    line >> field;
    if (field == "position") {
        int y = number(line), x = number(line);
        if (state.player.y != y || state.player.x != x)
            throw ScenarioAssertion("position", "[" + std::to_string(y) + "," + std::to_string(x) + "]",
                                    "[" + std::to_string(state.player.y) + "," + std::to_string(state.player.x) + "]");
    } else if (field == "turn")
        expectNumber(field, number(line), state.turn);
    else if (field == "running") {
        int value = number(line);
        if (value != 0 && value != 1)
            throw std::runtime_error("running must be 0 or 1");
        expectNumber(field, value, state.running);
    } else if (field == "player") {
        std::string name;
        line >> name;
        expectNumber("player." + name, number(line), WorldBuilder::playerValue(name));
    } else if (field == "inventory") {
        std::string kind;
        line >> kind;
        expectNumber("inventory." + kind, number(line), WorldBuilder::inventoryCount(kind));
    } else if (field == "inventory_count") {
        int count = 0;
        for (int i = 0; i < py.pack.unique_items; ++i)
            count += py.inventory[i].items_count;
        expectNumber(field, number(line), count);
    } else if (field == "inventory_stacks")
        expectNumber(field, number(line), py.pack.unique_items);
    else if (field == "monster_count")
        expectNumber(field, number(line), next_free_monster_id - config::monsters::MON_MIN_INDEX_ID);
    else if (field == "message") {
        std::string encoded;
        line >> encoded;
        std::string expected = hexKeys(encoded), actual = "[";
        bool found = false;
        for (size_t i = 0; i < state.messages.size(); ++i) {
            if (i)
                actual += ',';
            actual += jsonString(state.messages[i]);
            if (state.messages[i].find(expected) != std::string::npos)
                found = true;
        }
        if (!found)
            throw ScenarioAssertion("message_contains", jsonString(expected), actual + "]");
    } else if (field == "cell") {
        int y = number(line), x = number(line);
        std::string glyph, color;
        line >> glyph >> color;
        const auto &cell = driver.terminal.cell(y, x);
        if (glyph.size() != 1 || (color != "cyan" && color != "default"))
            throw std::runtime_error("expect cell requires one glyph and cyan/default");
        if (cell.glyph != glyph[0])
            throw ScenarioAssertion("cell.glyph", jsonString(glyph), jsonString(std::string(1, cell.glyph)));
        int expected = color == "cyan";
        expectNumber("cell.cyan", expected, cell.foreground == TerminalColor::Cyan);
    } else if (field == "no_object" || field == "no_monster") {
        int y = number(line), x = number(line);
        if (!coordInBounds(Coord_t{y, x}))
            throw std::runtime_error("Assertion position outside dungeon interior");
        const auto &tile = dg.floor[y][x];
        expectNumber(field, 0, field == "no_object" ? tile.treasure_id : tile.creature_id > 1 ? tile.creature_id : 0);
    } else if (field == "terrain" || field == "object" || field == "monster" || field == "monster_hp" || field == "monster_sleep") {
        int y = number(line), x = number(line);
        if (!coordInBounds(Coord_t{y, x}))
            throw std::runtime_error("Assertion position outside dungeon interior");
        const auto &tile = dg.floor[y][x];
        if (field == "terrain") {
            std::string kind;
            line >> kind;
            expectNumber(field, WorldBuilder::featureId(kind), tile.feature_id);
        } else if (field == "object") {
            std::string kind;
            line >> kind;
            int count = number(line);
            if (!tile.treasure_id)
                throw ScenarioAssertion("object", jsonString(kind), "null");
            int id = WorldBuilder::itemId(kind);
            const auto &item = game.treasure.list[tile.treasure_id];
            expectNumber("object.category", game_objects[id].category_id, item.category_id);
            expectNumber("object.sub_category", game_objects[id].sub_category_id, item.sub_category_id);
            expectNumber("object.count", count, item.items_count);
        } else {
            if (tile.creature_id < 2)
                throw ScenarioAssertion(field, "\"monster present\"", "null");
            const auto &monster = monsters[tile.creature_id];
            if (field == "monster") {
                std::string kind;
                line >> kind;
                expectNumber("monster.kind", WorldBuilder::creatureId(kind), monster.creature_id);
            } else
                expectNumber(field, number(line), field == "monster_hp" ? monster.hp : monster.sleep_count);
        }
    } else
        throw std::runtime_error("Unknown expectation field: " + field);
}
} // namespace
int main(int argc, char **argv) {
    if (argc < 2 || argc > 3) {
        std::cerr << "Usage: umoria_scenario_runner MAP [SCRIPT]\nRead script lines from stdin when SCRIPT is omitted. See tests/README.md.\n";
        return 2;
    }
    int step = 0;
    std::unique_ptr<GameDriver> driver;
    try {
        driver.reset(new GameDriver);
        driver->load(argv[1]);
        std::unique_ptr<FILE, decltype(&fclose)> file(argc == 3 ? fopen(argv[2], "r") : nullptr, fclose);
        FILE *input = argc == 3 ? file.get() : stdin;
        if (!input)
            throw std::runtime_error("Cannot open scenario script");
        char buffer[4096];
        while (fgets(buffer, sizeof(buffer), input)) {
            std::string source(buffer);
            if (source.back() != '\n' && !feof(input))
                throw std::runtime_error("Script line exceeds 4095 bytes");
            std::istringstream line(source);
            std::string operation;
            line >> operation;
            if (operation.empty() || operation[0] == '#')
                continue;
            ++step;
            driver->terminal.trace.push_back("script step=" + std::to_string(step) + " " + source);
            std::string result = "ok";
            bool emit_snapshot = false;
            if (operation != "setup")
                driver->finalizeFixture();
            if (operation == "setup")
                setup(*driver, line);
            else if (operation == "check-invariants")
                driver->enableInvariantChecks();
            else if (operation == "keys") {
                std::string bytes;
                line >> bytes;
                driver->keys(hexKeys(bytes));
            } else if (operation == "run")
                driver->run(number(line));
            else if (operation == "interrupt")
                driver->scheduleInterrupt(number(line));
            else if (operation == "step")
                result = stepName(driver->step());
            else if (operation == "advance")
                result = stepName(driver->advance(number(line)));
            else if (operation == "until-stopped")
                result = stepName(driver->advance(number(line), true));
            else if (operation == "snapshot")
                emit_snapshot = true;
            else if (operation == "expect")
                assertion(*driver, line);
            else
                throw std::runtime_error("Unknown operation: " + operation);
            std::string extra;
            if (line >> extra)
                throw std::runtime_error("Unexpected trailing argument: " + extra);
            std::cout << "{\"step\":" << step << ",\"operation\":" << jsonString(operation) << ",\"result\":" << jsonString(result);
            if (emit_snapshot)
                std::cout << ",\"state\":" << driver->stateJson();
            std::cout << "}" << std::endl;
        }
        if (ferror(input))
            throw std::runtime_error("Cannot read scenario script");
        return 0;
    } catch (const std::exception &error) {
        if (driver) {
            try {
                driver->writeArtifacts("failure");
            } catch (const std::exception &artifact_error) {
                std::cerr << artifact_error.what() << '\n';
            }
        }
        std::cout << "{\"step\":" << step << ",\"error\":" << jsonString(error.what());
        if (const auto *invariant = dynamic_cast<const GameInvariantError *>(&error))
            std::cout << ",\"invariant\":" << jsonString(invariant->code);
        if (const auto *assertion = dynamic_cast<const ScenarioAssertion *>(&error)) {
            std::cout << ",\"assertion\":{\"field\":" << jsonString(assertion->field) << ",\"expected\":" << assertion->expected << ",\"actual\":" << assertion->actual << '}';
        }
        std::cout << "}" << std::endl;
        return 1;
    }
}
