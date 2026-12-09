// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdexcept>
#include <string>

class GameInvariantError : public std::runtime_error {
  public:
    const std::string code;
    GameInvariantError(const std::string &code, const std::string &detail) : std::runtime_error("Invariant failed: " + code + ": " + detail), code(code) {
    }
};
void checkGameInvariants();
