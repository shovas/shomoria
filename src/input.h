// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

constexpr unsigned char KEYPAD_RUN_BASE = 0x80;

enum class EscapeSequenceStatus { Incomplete, Complete, Unrecognized };

// Input excludes the initial Escape. No terminal access or timing assumptions.
EscapeSequenceStatus decodeShiftKeypad(const char *bytes, size_t length, char &command);
char normalizeCommandInput(char command, bool roguelike_keys);
