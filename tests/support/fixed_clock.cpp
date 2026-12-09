// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdint>
#include "helpers.h"

static uint32_t fixed_unix_time = 1700000000;

void setFixedUnixTime(uint32_t timestamp) {
    fixed_unix_time = timestamp;
}

// The production clock lives in its own archive member. Gameplay test executables
// supply this definition instead, without adding a runtime override to the game.
uint32_t getCurrentUnixTime() {
    return fixed_unix_time;
}
