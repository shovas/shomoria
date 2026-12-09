// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdexcept>
#include <string>

enum class TerminalColor { Default, Cyan };
struct TerminalCell {
    char glyph = ' ';
    TerminalColor foreground = TerminalColor::Default;
    TerminalColor background = TerminalColor::Default;
    bool bold = false;
};
struct TerminalPosition {
    int y;
    int x;
};
enum class TerminalInputKind { Key, Timeout, EndOfInput };
struct TerminalInput {
    TerminalInputKind kind;
    unsigned char key = 0;
};
struct TerminalExit : std::exception {
    const char *what() const noexcept override {
        return "Game requested exit";
    }
};

// The backend owns terminal mechanics; game UI code owns presentation and prompts.
class TerminalBackend {
  public:
    virtual ~TerminalBackend() = default;
    virtual bool initialize() = 0;
    virtual void restore() = 0;
    virtual void configure() = 0;
    virtual bool supportsColor() const = 0;
    virtual void refresh(bool redraw = false) = 0;
    virtual void clear() = 0;
    virtual void moveTo(int y, int x) = 0;
    virtual TerminalPosition cursor() const = 0;
    virtual void put(TerminalCell cell) = 0;
    virtual void text(const char *text) = 0;
    virtual void clearToEnd() = 0;
    virtual void clearToBottom() = 0;
    virtual void saveScreen() = 0;
    virtual void restoreScreen() = 0;
    virtual void bell() = 0;
    // Negative timeout blocks; zero polls; positive values wait milliseconds.
    virtual TerminalInput read(int timeout_ms) = 0;
    virtual void unread(unsigned char key) = 0;
    virtual bool inputReady() = 0;
    // An interrupt consumes one byte, matching the interactive game's behavior.
    virtual TerminalInput pollInterrupt(int microseconds) = 0;
    virtual void exitGame() = 0;
};

TerminalBackend &terminalBackend();
// Caller retains ownership. nullptr selects the normal curses backend.
void setTerminalBackend(TerminalBackend *backend);
