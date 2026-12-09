// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "memory_terminal.h"

class ScenarioAssertion : public std::runtime_error {
  public:
    const std::string field;
    const std::string expected;
    const std::string actual;
    ScenarioAssertion(const std::string &assertion_field, const std::string &expected_value, const std::string &actual_value)
        : std::runtime_error("Expectation failed: " + assertion_field + " expected " + expected_value + ", actual " + actual_value),
          field(assertion_field), expected(expected_value), actual(actual_value) {
    }
};
inline void expectNumber(const std::string &assertion_field, int expected_value, int actual_value) {
    if (expected_value != actual_value)
        throw ScenarioAssertion(assertion_field, std::to_string(expected_value), std::to_string(actual_value));
}
