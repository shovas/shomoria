// SPDX-License-Identifier: GPL-3.0-or-later
#include "input.h"
#include <cstring>

EscapeSequenceStatus decodeShiftKeypad(const char *bytes, size_t length, char &command) {
    struct ShiftDirection {
        const char *sequence;
        int direction;
    };
    static const ShiftDirection directions[] = {
        {"[1;2F", 1}, {"[4;2~", 1}, {"[1;2B", 2}, {"[6;2~", 3}, {"[1;2D", 4}, {"[1;2C", 6}, {"[1;2H", 7}, {"[1;2~", 7}, {"[7;2~", 7}, {"[8;2~", 1}, {"[1;2A", 8}, {"[5;2~", 9},
    };
    bool prefix = false;
    for (const auto &key : directions) {
        size_t size = std::strlen(key.sequence);
        if (length <= size && std::memcmp(bytes, key.sequence, length) == 0) {
            if (length == size) {
                command = (char) (KEYPAD_RUN_BASE + key.direction);
                return EscapeSequenceStatus::Complete;
            }
            prefix = true;
        }
    }
    return prefix ? EscapeSequenceStatus::Incomplete : EscapeSequenceStatus::Unrecognized;
}
