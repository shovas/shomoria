// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdexcept>
#include <string>

class GameInvariantError : public std::runtime_error {
  public:
    const std::string code;
    GameInvariantError(const std::string &error_code, const std::string &error_detail)
        : std::runtime_error("Invariant failed: " + error_code + ": " + error_detail), code(error_code) {
    }
};
void checkGameInvariants();
