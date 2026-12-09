// SPDX-License-Identifier: GPL-3.0-or-later
#include "terminal.h"
#include "curses.h"
#undef refresh
#undef clear
#include <cstdio>
#include <cstdlib>
#ifndef _WIN32
#include <sys/select.h>
#include <unistd.h>
#endif

namespace {
static bool terminalHasColorSupport() {
    return has_colors();
}

static int terminalStartColor() {
    return start_color();
}

static int terminalColorPairCount() {
    return COLOR_PAIRS;
}

static int terminalUseDefaultColors() {
    return use_default_colors();
}

static int terminalAddCharacter(chtype ch) {
    return addch(ch);
}

static int terminalAddText(const char *value) {
    return addstr(value);
}

class CursesTerminal : public TerminalBackend {
    bool active = false;
    bool color = false;
    WINDOW *saved = nullptr;

  public:
    bool initialize() override {
        initscr();
        color = false;
        if (terminalHasColorSupport() && terminalStartColor() != ERR && terminalColorPairCount() > 1) {
            short background = terminalUseDefaultColors() == OK ? -1 : COLOR_BLACK;
            color = init_pair(1, COLOR_CYAN, background) != ERR;
        }
        if (LINES < 24 || COLS < 80) {
            endwin();
            std::fprintf(stderr, "Screen too small for moria.\n");
            return false;
        }
        saved = newwin(0, 0, 0, 0);
        if (!saved) {
            endwin();
            return false;
        }
        configure();
        clear();
        refresh();
        active = true;
        return true;
    }
    void configure() override {
        raw();
        noecho();
        nonl();
        keypad(stdscr, false);
#ifdef __APPLE__
        set_escdelay(50);
#endif
    }
    void restore() override {
        if (!active)
            return;
        refresh();
        auto position = cursor();
        mvcur(position.y, position.x, LINES - 1, 0);
        delwin(saved);
        saved = nullptr;
        endwin();
        std::fflush(stdout);
        active = false;
    }
    bool supportsColor() const override {
        return color;
    }
    void refresh(bool redraw = false) override {
        if (redraw)
            (void) wrefresh(curscr);
        else
            (void) wrefresh(stdscr);
    }
    void clear() override {
        (void) wclear(stdscr);
    }
    void moveTo(int y, int x) override {
        if (::move(y, x) == ERR)
            std::abort();
    }
    TerminalPosition cursor() const override {
        int y, x;
        getyx(stdscr, y, x);
        return {y, x};
    }
    void put(TerminalCell cell) override {
        chtype ch = (unsigned char) cell.glyph;
        if (color && cell.foreground == TerminalColor::Cyan)
            ch |= COLOR_PAIR(1);
        if (cell.bold)
            ch |= A_BOLD;
        if (terminalAddCharacter(ch) == ERR)
            std::abort();
    }
    void text(const char *value) override {
        if (terminalAddText(value) == ERR)
            std::abort();
    }
    void clearToEnd() override {
        (void) clrtoeol();
    }
    void clearToBottom() override {
        (void) clrtobot();
    }
    void saveScreen() override {
        overwrite(stdscr, saved);
    }
    void restoreScreen() override {
        overwrite(saved, stdscr);
        touchwin(stdscr);
    }
    void bell() override {
        std::fputc('\007', stdout);
        std::fflush(stdout);
    }
    TerminalInput read(int timeout_ms) override {
        wtimeout(stdscr, timeout_ms);
        int ch = getch();
        wtimeout(stdscr, -1);
        if (ch == ERR)
            return {timeout_ms < 0 ? TerminalInputKind::EndOfInput : TerminalInputKind::Timeout};
        return {TerminalInputKind::Key, (unsigned char) ch};
    }
    void unread(unsigned char key) override {
        if (ungetch(key) == ERR)
            std::abort();
    }
    bool inputReady() override {
        auto value = read(0);
        if (value.kind != TerminalInputKind::Key)
            return false;
        unread(value.key);
        return true;
    }
    TerminalInput pollInterrupt(int microseconds) override {
#ifdef _WIN32
        (void) microseconds;
        return read(8);
#else
        timeval timeout{0, microseconds};
        fd_set inputs;
        FD_ZERO(&inputs);
        FD_SET(STDIN_FILENO, &inputs);
        if (select(1, &inputs, nullptr, nullptr, &timeout) == 1)
            return read(-1);
        return {TerminalInputKind::Timeout};
#endif
    }
    void exitGame() override {
        std::exit(0);
    }
};
CursesTerminal curses_terminal;
TerminalBackend *selected = nullptr;
} // namespace
TerminalBackend &terminalBackend() {
    return selected ? *selected : curses_terminal;
}
void setTerminalBackend(TerminalBackend *backend) {
    selected = backend;
}
