// SPDX-License-Identifier: GPL-3.0-or-later
#include "memory_terminal.h"
#include <cstring>
#include <algorithm>
#include <sstream>
#include <iomanip>

std::string jsonString(const std::string &value) {
    std::ostringstream out;
    out << '"';
    for (unsigned char ch : value) {
        if (ch == '"' || ch == '\\')
            out << '\\' << ch;
        else if (ch < 32 || ch >= 127)
            out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << (int) ch << std::dec;
        else
            out << ch;
    }
    out << '"';
    return out.str();
}
MemoryTerminal::MemoryTerminal(bool use_color) : cells(static_cast<size_t>(width) * static_cast<size_t>(height)), color(use_color) {
}
int MemoryTerminal::index(int y, int x) const {
    if (y < 0 || y >= height || x < 0 || x >= width)
        throw std::runtime_error("Screen coordinate out of bounds: " + std::to_string(y) + "," + std::to_string(x));
    return y * width + x;
}
bool MemoryTerminal::initialize() {
    clear();
    return true;
}
void MemoryTerminal::clear() {
    std::fill(cells.begin(), cells.end(), TerminalCell{});
    position = {0, 0};
}
void MemoryTerminal::moveTo(int y, int x) {
    (void) index(y, x);
    position = {y, x};
}
void MemoryTerminal::put(TerminalCell cell) {
    if (!color) {
        cell.foreground = TerminalColor::Default;
        cell.bold = false;
    }
    cells[index(position.y, position.x)] = cell;
    if (++position.x == width) {
        position.x = 0;
        if (++position.y == height)
            position = {height - 1, width - 1};
    }
}
void MemoryTerminal::text(const char *value) {
    for (; *value; ++value) {
        if (*value == '\n') {
            clearToEnd();
            moveTo(std::min(position.y + 1, height - 1), 0);
        } else if (*value == '\r')
            position.x = 0;
        else if (*value == '\t') {
            int count = 8 - position.x % 8;
            while (count--)
                put(TerminalCell{});
        } else {
            TerminalCell cell;
            cell.glyph = *value;
            put(cell);
        }
    }
}
void MemoryTerminal::clearToEnd() {
    for (int x = position.x; x < width; ++x)
        cells[index(position.y, x)] = TerminalCell{};
}
void MemoryTerminal::clearToBottom() {
    std::fill(cells.begin() + index(position.y, position.x), cells.end(), TerminalCell{});
}
void MemoryTerminal::saveScreen() {
    saved_cells = cells;
}
void MemoryTerminal::restoreScreen() {
    if (saved_cells.empty())
        throw std::runtime_error("No saved screen");
    cells = saved_cells;
}
bool MemoryTerminal::inputReady() {
    return !pushed_back.empty() || (!inputs.empty() && inputs.front().turn <= current_turn);
}
TerminalInput MemoryTerminal::read(int timeout_ms) {
    const char *marker = " -more";
    int marker_length = static_cast<int>(std::strlen(marker));
    if (auto_paginate && timeout_ms < 0 && position.y == 0 && position.x >= marker_length) {
        // The fixed-width UI can clip the final hyphen in column 79.
        int end = position.x;
        if (cell(0, end - 1).glyph == '-')
            --end;
        int start = end - marker_length;
        int matched = 0;
        while (start >= 0 && matched < marker_length && cell(0, start + matched).glyph == marker[matched])
            ++matched;
        if (matched == marker_length) {
            trace.push_back("acknowledge -more-");
            return {TerminalInputKind::Key, ' '};
        }
    }
    if (!pushed_back.empty()) {
        unsigned char key = pushed_back.front();
        pushed_back.pop_front();
        return {TerminalInputKind::Key, key};
    }
    if (!inputs.empty() && inputs.front().turn <= current_turn) {
        auto input = inputs.front().input;
        inputs.pop_front();
        trace.push_back("read turn=" + std::to_string(current_turn) + " kind=" + std::to_string((int) input.kind) + " key=" + std::to_string(input.key));
        if (input.kind == TerminalInputKind::Timeout && timeout_ms < 0)
            throw std::runtime_error("Scripted timeout during blocking input");
        return input;
    }
    if (timeout_ms >= 0)
        return {TerminalInputKind::Timeout};
    throw std::runtime_error("Unexpected input request at turn " + std::to_string(current_turn) + " cursor=" + std::to_string(position.y) + "," + std::to_string(position.x) +
                             "\n" + screenText());
}
TerminalInput MemoryTerminal::pollInterrupt(int) {
    if (interrupts.empty() || interrupts.front().turn > current_turn)
        return {TerminalInputKind::Timeout};
    trace.push_back("interrupt turn=" + std::to_string(current_turn));
    auto result = interrupts.front().input;
    interrupts.pop_front();
    return result;
}
void MemoryTerminal::keys(const std::string &bytes, int turn) {
    for (unsigned char key : bytes)
        inputs.push_back({turn, {TerminalInputKind::Key, key}});
    trace.push_back("queue keys=" + jsonString(bytes) + " turn=" + std::to_string(turn));
}
void MemoryTerminal::timeout(int turn) {
    inputs.push_back({turn, {TerminalInputKind::Timeout}});
}
void MemoryTerminal::endOfInput(int turn) {
    inputs.push_back({turn, {TerminalInputKind::EndOfInput}});
}
void MemoryTerminal::interrupt(int turn, unsigned char key) {
    interrupts.push_back({turn, {TerminalInputKind::Key, key}});
    std::stable_sort(interrupts.begin(), interrupts.end(), [](const ScheduledInput &a, const ScheduledInput &b) { return a.turn < b.turn; });
    trace.push_back("schedule interrupt turn=" + std::to_string(turn));
}
const TerminalCell &MemoryTerminal::cell(int y, int x) const {
    return cells[index(y, x)];
}
std::string MemoryTerminal::screenText() const {
    std::string result;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x)
            result += cell(y, x).glyph;
        result += '\n';
    }
    return result;
}
std::string MemoryTerminal::cellsJson() const {
    std::ostringstream out;
    out << '[';
    bool first = true;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const auto &value = cell(y, x);
            if (!first)
                out << ',';
            first = false;
            out << "{\"y\":" << y << ",\"x\":" << x << ",\"glyph\":" << jsonString(std::string(1, value.glyph))
                << ",\"foreground\":" << jsonString(value.foreground == TerminalColor::Cyan ? "cyan" : "default")
                << ",\"background\":\"default\",\"bold\":" << (value.bold ? "true" : "false") << '}';
        }
    out << ']';
    return out.str();
}
