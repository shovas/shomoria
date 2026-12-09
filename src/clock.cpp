// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdint>
#include "helpers.h"
#include <ctime>

uint32_t getCurrentUnixTime() {
    return static_cast<uint32_t>(std::time(nullptr));
}
