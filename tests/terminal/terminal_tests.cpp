// SPDX-License-Identifier: GPL-3.0-or-later
#include "headers.h"
#include "input.h"
#include "curses.h"
#include "terminal.h"
#include "check.h"
#include "world.h"
#include <csignal>
#include <cstdlib>
#include <unistd.h>

static void finishExpectedAbort(int) {
    static const char message[] = "EXPECTED_ABORT\n";
    (void) write(STDOUT_FILENO, message, sizeof(message) - 1);
    std::exit(0);
}

static void queue(const std::string &keys) {
    for (auto it = keys.rbegin(); it != keys.rend(); ++it)
        CHECK(ungetch((unsigned char) *it) != ERR);
}

static void checkPlayer(chtype tile, bool color) {
    CHECK((tile & A_CHARTEXT) == '@');
    if (color) {
        short fg, bg;
        CHECK(PAIR_NUMBER(tile) != 0);
        CHECK(pair_content(PAIR_NUMBER(tile), &fg, &bg) == OK);
        CHECK(fg == COLOR_CYAN);
        CHECK((tile & A_BOLD) != 0);
    } else {
        CHECK(PAIR_NUMBER(tile) == 0);
        CHECK((tile & A_BOLD) == 0);
    }
}

static void test(const std::string &name) {
    CHECK(terminalInitialize());
    if (name == "color" || name == "monochrome") {
        bool color = terminalBackend().supportsColor();
        if (name == "monochrome")
            CHECK(!color);
        else
            CHECK(color);
        loadWorld("fixtures/corridor.txt");
        addChar('@', Coord_t{2, 2});
        checkPlayer(mvinch(2, 2), color);
        addChar('.', Coord_t{2, 3});
        CHECK(PAIR_NUMBER(mvinch(2, 3)) == 0);
        putString("ordinary text", Coord_t{3, 2});
        CHECK(PAIR_NUMBER(mvinch(3, 2)) == 0);
        drawDungeonPanel();
        int y = py.pos.y - dg.panel.row_prt;
        int x = py.pos.x - dg.panel.col_prt;
        checkPlayer(mvinch(y, x), color);
        terminalSaveScreen();
        clearScreen();
        terminalRestoreScreen();
        checkPlayer(mvinch(y, x), color);
        clearScreen();
        drawDungeonPanel();
        queue(" ");
        dungeonDisplayMap();
        checkPlayer(mvinch(y, x), color);
        playerMove(6, false);
        checkPlayer(mvinch(py.pos.y - dg.panel.row_prt, py.pos.x - dg.panel.col_prt), color);
        CHECK(PAIR_NUMBER(mvinch(y, x)) == 0);
    } else if (name == "empty-save" || name == "truncated-header" || name == "incompatible-save") {
        config::files::save_game = "invalid.sav";
        FILE *file = fopen("invalid.sav", "wb");
        CHECK(file != nullptr);
        if (name == "truncated-header")
            fputc(5, file);
        if (name == "incompatible-save") {
            const unsigned char header[] = {99, 0, 0, 0};
            CHECK(fwrite(header, 1, sizeof(header), file) == sizeof(header));
        }
        CHECK(fclose(file) == 0);
        queue(" ");
        bool generate = false;
        loadGame(generate); // Rejected saves use exitProgram(), so the runner checks the diagnostic.
    } else if (name == "input") {
        queue("\033[1;2Az");
        char key = getKeyInput();
        CHECK((unsigned char) key == KEYPAD_RUN_BASE + 8);
        CHECK(normalizeCommandInput(key, false) == 'K');
        CHECK(normalizeCommandInput(key, true) == 'K');
        CHECK(getKeyInput() == 'z');
        struct ShiftKey {
            const char *sequence;
            int direction;
            char command;
        };
        const ShiftKey run_keys[] = {{"\033[1;2F", 1, 'B'}, {"\033[4;2~", 1, 'B'}, {"\033[1;2B", 2, 'J'}, {"\033[6;2~", 3, 'N'}, {"\033[1;2D", 4, 'H'}, {"\033[1;2C", 6, 'L'},
                                     {"\033[1;2H", 7, 'Y'}, {"\033[1;2~", 7, 'Y'}, {"\033[7;2~", 7, 'Y'}, {"\033[8;2~", 1, 'B'}, {"\033[1;2A", 8, 'K'}, {"\033[5;2~", 9, 'U'}};
        for (const auto &run_key : run_keys) {
            queue(run_key.sequence);
            key = getKeyInput();
            CHECK((unsigned char) key == KEYPAD_RUN_BASE + run_key.direction);
            CHECK(normalizeCommandInput(key, false) == run_key.command);
            CHECK(normalizeCommandInput(key, true) == run_key.command);
        }
        for (auto sequence : {"\033[A", "\033[1;5A", "\033x", "\033[1;2", "\033"}) {
            queue(sequence);
            CHECK(getKeyInput() == ESCAPE);
            for (int i = 1; sequence[i]; ++i)
                CHECK(getKeyInput() == sequence[i]);
        }
        queue("8");
        CHECK(getKeyInput() == '8');
    } else if (name == "split-input") {
        std::cout << "READY_FOR_SPLIT_INPUT" << std::flush;
        char key = getKeyInput();
        CHECK((unsigned char) key == KEYPAD_RUN_BASE + 8);
        CHECK(getKeyInput() == 'z');
    } else if (name == "backend-operations") {
        TerminalBackend &backend = terminalBackend();
        backend.refresh(true);
        backend.moveTo(4, 4);
        WINDOW *saved_window = stdscr;
        stdscr = nullptr;
        TerminalPosition invalid_position = backend.cursor();
        CHECK(invalid_position.y == ERR && invalid_position.x == ERR);
        backend.restoreScreen();
        stdscr = saved_window;
        backend.clearToBottom();
        backend.bell();
        queue("q");
        CHECK(backend.inputReady());
        CHECK(backend.read(0).key == 'q');
        CHECK(!backend.inputReady());
        CHECK(backend.read(0).kind == TerminalInputKind::Timeout);
        backend.unread('z');
        CHECK(backend.inputReady());
        CHECK(backend.read(0).key == 'z');
        CHECK(backend.pollInterrupt(0).kind == TerminalInputKind::Timeout);
        std::cout << "READY_FOR_INTERRUPT_INPUT" << std::flush;
        TerminalInput interrupt = backend.pollInterrupt(1000000);
        CHECK(interrupt.kind == TerminalInputKind::Key && interrupt.key == 'x');
        backend.restore();
        backend.restore();
    } else if (name == "backend-fail-move") {
        std::signal(SIGABRT, finishExpectedAbort);
        terminalBackend().moveTo(-1, -1);
    } else if (name == "backend-fail-put") {
        std::signal(SIGABRT, finishExpectedAbort);
        terminalBackend().moveTo(LINES - 1, COLS - 1);
        terminalBackend().put(TerminalCell{'@'});
    } else if (name == "backend-fail-text") {
        std::signal(SIGABRT, finishExpectedAbort);
        terminalBackend().moveTo(LINES - 1, COLS - 1);
        terminalBackend().text("x");
    } else if (name == "backend-fail-unread-overflow") {
        std::signal(SIGABRT, finishExpectedAbort);
        for (int i = 0; i < 10000; ++i)
            terminalBackend().unread('x');
    } else {
        throw std::runtime_error("Unknown terminal scenario: " + name);
    }
    terminalRestore();
}
int main(int argc, char **argv) {
    return runTest(argc, argv, test);
}
