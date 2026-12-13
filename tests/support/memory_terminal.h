// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "terminal.h"
#include <deque>
#include <vector>

class MemoryTerminal : public TerminalBackend {
    struct ScheduledInput {
        int turn;
        TerminalInput input;
    };
    std::vector<TerminalCell> cells;
    std::vector<TerminalCell> saved_cells;
    TerminalPosition position{0, 0};
    std::deque<ScheduledInput> inputs;
    std::deque<ScheduledInput> interrupts;
    std::deque<unsigned char> pushed_back;
    bool color;
    bool auto_paginate = false;
    int current_turn = 0;
    int index(int y, int x) const;

  public:
    static constexpr int width = 80;
    static constexpr int height = 24;
    explicit MemoryTerminal(bool color = true);
    bool initialize() override;
    void restore() override {
    }
    void configure() override {
    }
    bool supportsColor() const override {
        return color;
    }
    void refresh(bool = false) override {
    }
    void clear() override;
    void moveTo(int y, int x) override;
    TerminalPosition cursor() const override {
        return position;
    }
    void put(TerminalCell cell) override;
    void text(const char *value) override;
    void clearToEnd() override;
    void clearToBottom() override;
    void saveScreen() override;
    void restoreScreen() override;
    void bell() override {
        ++bells;
    }
    TerminalInput read(int timeout_ms) override;
    void unread(unsigned char key) override {
        pushed_back.push_front(key);
    }
    bool inputReady() override;
    void autoPaginate(bool enabled) {
        auto_paginate = enabled;
    }
    TerminalInput pollInterrupt(int microseconds) override;
    void exitGame() override {
        throw TerminalExit{};
    }
    void keys(const std::string &bytes, int turn = 0);
    void clearInput() {
        inputs.clear();
        interrupts.clear();
        pushed_back.clear();
    }
    void timeout(int turn = 0);
    void endOfInput(int turn = 0);
    void interrupt(int turn, unsigned char key = ' ');
    void setTurn(int turn) {
        current_turn = turn;
    }
    const TerminalCell &cell(int y, int x) const;
    std::string screenText() const;
    std::string cellsJson() const;
    std::vector<std::string> trace;
    int bells = 0;
};

std::string jsonString(const std::string &value);
