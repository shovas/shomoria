// SPDX-License-Identifier: GPL-3.0-or-later
#include "gameplay_common.h"

static void test(const std::string &name) {
    GameDriver driver;
    const char *fixture = name == "junction" ? "fixtures/junction.txt" : name == "corner" ? "fixtures/corner.txt" : "fixtures/corridor.txt";
    if (name == "save-roundtrip" || name == "load-fixture" || name == "load-upstream-fixture" || name == "load-alive-attempt" || name == "load-old-version" || name == "missing-save")
        loadWorld(fixture);
    else
        driver.load(fixture);
    Coord_t start = py.pos;

    if (runWorldScenario(driver, name, start))
        return;
    if (runMovementScenario(driver, name, start))
        return;
    if (runItemsScenario(driver, name, start))
        return;
    if (runMagicScenario(driver, name, start))
        return;
    if (runCombatScenario(driver, name, start))
        return;
    if (runStoresScenario(driver, name, start))
        return;
    throw std::runtime_error("Unknown gameplay scenario: " + name);
}

int main(int argc, char **argv) {
    if (argc == 4 && std::string(argv[1]) == "--check-lifecycle-save") {
        try {
            const std::string stage = argv[2];
            CHECK(stage == "created" || stage == "resumed");
            GameDriver driver;
            checkLifecycleSave(argv[3], stage == "resumed");
            return 0;
        } catch (const std::exception &error) {
            std::cerr << argv[2] << " save: " << error.what() << '\n';
            return 1;
        }
    }
    return runTest(argc, argv, test);
}
