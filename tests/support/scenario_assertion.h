// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "memory_terminal.h"

class ScenarioAssertion : public std::runtime_error {
  public:
    const std::string field;
    const std::string expected;
    const std::string actual;
    ScenarioAssertion(const std::string &field, const std::string &expected, const std::string &actual)
        : std::runtime_error("Expectation failed: " + field + " expected " + expected + ", actual " + actual), field(field), expected(expected), actual(actual) {
    }
};
inline void expectNumber(const std::string &field, int expected, int actual) {
    if (expected != actual)
        throw ScenarioAssertion(field, std::to_string(expected), std::to_string(actual));
}
