// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <iostream>
#include <stdexcept>
#include <string>

inline void checkCondition(bool condition, const char *expression, const char *file, int line) {
    if (!condition) {
        throw std::runtime_error(std::string(file) + ":" + std::to_string(line) + ": " + expression);
    }
}

#define CHECK(condition) checkCondition(static_cast<bool>(condition), #condition, __FILE__, __LINE__)

inline int runTest(int argc, char **argv, void (*test)(const std::string &)) {
    try {
        CHECK(argc == 2);
        test(argv[1]);
        std::cout << "PASS " << argv[1] << std::endl;
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
