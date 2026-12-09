// Copyright (c) 1981-86 Robert A. Koeneke
// Copyright (c) 1987-94 James E. Wilson
//
// SPDX-License-Identifier: GPL-3.0-or-later

// Terminal-independent UI, prompts, and keyboard decoding

#include <cstdlib>
#include "headers.h"
#include "input.h"
#include "terminal.h"

#ifndef _WIN32
static char *getLoginName() {
    return getlogin();
}

static struct passwd *getUserById(uid_t uid) {
    return getpwuid(uid);
}
#endif

int eof_flag = 0;
bool panic_save = false;

static bool shouldEndGameOnInputEof(bool character_generated, bool character_saved) {
    return !character_generated || character_saved;
}

bool terminalInitialize() {
    return terminalBackend().initialize();
}
void terminalRestore() { terminalBackend().restore(); }
void terminalSaveScreen() { terminalBackend().saveScreen(); }
void terminalRestoreScreen() { terminalBackend().restoreScreen(); }

ssize_t terminalBellSound() {
    putQIO();

    // The player can turn off beeps if they find them annoying.
    if (config::options::error_beep_sound) {
        terminalBackend().bell();
        return 1;
    }

    return 0;
}

// Dump the IO buffer to terminal -RAK-
void putQIO() {
    // Let inventoryExecuteCommand() know something has changed.
    screen_has_changed = true;

    terminalBackend().refresh();
}

// Flush the buffer -RAK-
void flushInputBuffer() {
    if (eof_flag != 0) {
        return;
    }

    while (checkForNonBlockingKeyPress(0))
        ;
}

// Clears screen
void clearScreen() {
    if (message_ready_to_print) {
        printMessage(CNIL);
    }
    terminalBackend().clear();
}

void clearToBottom(int row) {
    terminalBackend().moveTo(row, 0);
    terminalBackend().clearToBottom();
}

// move cursor to a given y, x position
void moveCursor(Coord_t coord) {
    terminalBackend().moveTo(coord.y, coord.x);
}

void addChar(char ch, Coord_t coord) {
    TerminalCell tile;
    tile.glyph = ch;
    if (ch == '@' && terminalBackend().supportsColor()) {
        tile.foreground = TerminalColor::Cyan;
        tile.bold = true;
    }
    terminalBackend().moveTo(coord.y, coord.x);
    terminalBackend().put(tile);
}

// Dump IO to buffer -RAK-
void putString(const char *out_str, Coord_t coord) {
    // truncate the string, to make sure that it won't go past right edge of screen.
    if (coord.x > 79) {
        coord.x = 79;
    }

    vtype_t str = {'\0'};
    (void) strncpy(str, out_str, (size_t) (79 - coord.x));
    str[79 - coord.x] = '\0';

    terminalBackend().moveTo(coord.y, coord.x);
    terminalBackend().text(str);
}

// Outputs a line to a given y, x position -RAK-
void putStringClearToEOL(const std::string &str, Coord_t coord) {
    if (coord.y == MSG_LINE && message_ready_to_print) {
        printMessage(CNIL);
    }

    terminalBackend().moveTo(coord.y, coord.x);
    terminalBackend().clearToEnd();
    putString(str.c_str(), coord);
}

// Clears given line of text -RAK-
void eraseLine(Coord_t coord) {
    if (coord.y == MSG_LINE && message_ready_to_print) {
        printMessage(CNIL);
    }

    terminalBackend().moveTo(coord.y, coord.x);
    terminalBackend().clearToEnd();
}

// Moves the cursor to a given interpolated y, x position -RAK-
void panelMoveCursor(Coord_t coord) {
    // Real coords convert to screen positions
    coord.y -= dg.panel.row_prt;
    coord.x -= dg.panel.col_prt;

    terminalBackend().moveTo(coord.y, coord.x);
}

// Outputs a char to a given interpolated y, x position -RAK-
// sign bit of a character used to indicate standout mode. -CJS
void panelPutTile(char ch, Coord_t coord) {
    // Real coords convert to screen positions
    coord.y -= dg.panel.row_prt;
    coord.x -= dg.panel.col_prt;

    addChar(ch, coord);
}

static Coord_t currentCursorPosition() {
    auto position = terminalBackend().cursor();
    return Coord_t{position.y, position.x};
}

// messageLinePrintMessage will print a line of text to the message line (0,0).
// first clearing the line of any text!
void messageLinePrintMessage(std::string message) {
    // save current cursor position
    Coord_t coord = currentCursorPosition();

    // move to beginning of message line, and clear it
    terminalBackend().moveTo(0, 0);
    terminalBackend().clearToEnd();

    // truncate message if it's too long!
    message.resize(79);

    terminalBackend().text(message.c_str());

    // restore cursor to old position
    terminalBackend().moveTo(coord.y, coord.x);
}

// deleteMessageLine will delete all text from the message line (0,0).
// The current cursor position will be maintained.
void messageLineClear() {
    // save current cursor position
    Coord_t coord = currentCursorPosition();

    // move to beginning of message line, and clear it
    terminalBackend().moveTo(0, 0);
    terminalBackend().clearToEnd();

    // restore cursor to old position
    terminalBackend().moveTo(coord.y, coord.x);
}

// Outputs message to top line of screen
// These messages are kept for later reference.
void printMessage(const char *msg) {
    int new_len = 0;
    int old_len = 0;
    bool combine_messages = false;

    if (message_ready_to_print) {
        old_len = (int) strlen(messages[last_message_id]) + 1;

        // If the new message and the old message are short enough,
        // we want display them together on the same line.  So we
        // don't flush the old message in this case.

        if (msg != nullptr) {
            new_len = (int) strlen(msg);
        } else {
            new_len = 0;
        }

        if ((msg == nullptr) || new_len + old_len + 2 >= 73) {
            // ensure that the complete -more- message is visible.
            if (old_len > 73) {
                old_len = 73;
            }

            putString(" -more-", Coord_t{MSG_LINE, old_len});

            char key;
            do {
                key = getKeyInput();
            } while ((key != ' ') && (key != ESCAPE) && (key != '\n') && (key != '\r'));
        } else {
            combine_messages = true;
        }
    }

    if (!combine_messages) {
        terminalBackend().moveTo(MSG_LINE, 0);
        terminalBackend().clearToEnd();
    }

    // Make the null string a special case. -CJS-

    if (msg == nullptr) {
        message_ready_to_print = false;
        return;
    }

    game.command_count = 0;
    message_ready_to_print = true;

    // If the new message and the old message are short enough,
    // display them on the same line.

    if (combine_messages) {
        putString(msg, Coord_t{MSG_LINE, old_len + 2});
        strcat(messages[last_message_id], "  ");
        strcat(messages[last_message_id], msg);
    } else {
        messageLinePrintMessage(msg);
        last_message_id++;

        if (last_message_id >= MESSAGE_HISTORY_SIZE) {
            last_message_id = 0;
        }

        (void) strncpy(messages[last_message_id], msg, MORIA_MESSAGE_SIZE);
        messages[last_message_id][MORIA_MESSAGE_SIZE - 1] = '\0';
    }
}

// Print a message so as not to interrupt a counted command. -CJS-
void printMessageNoCommandInterrupt(const std::string &msg) {
    // Save command count value
    int i = game.command_count;

    printMessage(msg.c_str());

    // Restore count value
    game.command_count = i;
}

// Recognize modified navigation keys without consuming unrelated escape input.
static char readShiftKeypadDirection() {
    char sequence[16] = {};
    int length = 0;
    while (length < (int) sizeof(sequence) - 1) {
        auto input = terminalBackend().read(50);
        int ch = input.key;
        if (input.kind != TerminalInputKind::Key) {
            break;
        }
        sequence[length++] = (char) ch;
        char command = 0;
        EscapeSequenceStatus status = decodeShiftKeypad(sequence, length, command);
        if (status == EscapeSequenceStatus::Complete) {
            return command;
        }
        if (status == EscapeSequenceStatus::Unrecognized) {
            break;
        }
    }

    // Preserve Escape and all following characters for menus and other commands.
    while (length > 0) {
        terminalBackend().unread((unsigned char) sequence[--length]);
    }
    return ESCAPE;
}

// Returns a single character input from the terminal. -CJS-
//
// This silently consumes ^R to redraw the screen and reset the
// terminal, so that this operation can always be performed at
// any input prompt. getKeyInput() never returns ^R.
char getKeyInput() {
    putQIO();               // Dump IO buffer
    game.command_count = 0; // Just to be safe -CJS-

    while (true) {
        auto input = terminalBackend().read(-1);
        int ch = input.kind == TerminalInputKind::EndOfInput ? EOF : input.key;

        if (ch == ESCAPE) {
            return readShiftKeypadDirection();
        }

        // some machines may not sign extend.
        if (ch == EOF) {
            // avoid infinite loops while trying to call getKeyInput() for a -more- prompt.
            message_ready_to_print = false;

            eof_flag++;

            terminalBackend().refresh();

            if (shouldEndGameOnInputEof(game.character_generated, game.character_saved)) {
                endGame();
            }

            playerDisturb(1, 0);

            if (eof_flag > 100) {
                // just in case, to make sure that the process eventually dies
                panic_save = true;

                (void) strcpy(game.character_died_from, "(end of input: panic saved)");
                if (!saveGame()) {
                    (void) strcpy(game.character_died_from, "panic: unexpected eof");
                    game.character_is_dead = true;
                }
                endGame();
            }
            return ESCAPE;
        }

        if (ch != CTRL_KEY('R')) {
            return (char) ch;
        }

        terminalBackend().refresh(true);
        terminalBackend().configure();
    }
}

// Prompts (optional) and returns ord value of input char
// Function returns false if <ESCAPE> is input
bool getCommand(const std::string &prompt, char &command) {
    if (!prompt.empty()) {
        putStringClearToEOL(prompt, Coord_t{0, 0});
    }
    command = getKeyInput();

    messageLineClear();

    return command != ESCAPE;
}

// NOTE: currently this just wraps the getCommand() function, but better defines the different usages. -MRC-
bool getTileCharacter(const std::string &prompt, char &command) {
    return getCommand(prompt, command);
}
// NOTE: currently this just wraps the getCommand() function, but better defines the different usages. -MRC-
bool getMenuItemId(const std::string &prompt, char &command) {
    return getCommand(prompt, command);
}

// Gets a string terminated by <RETURN>
// Function returns false if <ESCAPE> is input
bool getStringInput(char *in_str, Coord_t coord, int slen) {
    terminalBackend().moveTo(coord.y, coord.x);

    for (int i = slen; i > 0; i--) {
        terminalBackend().put(TerminalCell{});
    }

    terminalBackend().moveTo(coord.y, coord.x);

    int start_col = coord.x;
    int end_col = coord.x + slen - 1;

    if (end_col > 79) {
        end_col = 79;
    }

    char *p = in_str;

    bool flag = false;
    bool aborted = false;

    while (!flag && !aborted) {
        int key = getKeyInput();
        switch (key) {
            case ESCAPE:
                aborted = true;
                break;
            case CTRL_KEY('J'):
            case CTRL_KEY('M'):
                flag = true;
                break;
            case DELETE:
            case CTRL_KEY('H'):
                if (coord.x > start_col) {
                    coord.x--;
                    putString(" ", coord);
                    moveCursor(coord);
                    *--p = '\0';
                }
                break;
            default:
                if ((isprint(key) == 0) || coord.x > end_col) {
                    terminalBellSound();
                } else {
                    terminalBackend().moveTo(coord.y, coord.x);
                    terminalBackend().text(std::string(1, (char) key).c_str());
                    *p++ = (char) key;
                    coord.x++;
                }
                break;
        }
    }

    if (aborted) {
        return false;
    }

    // Remove trailing blanks
    while (p > in_str && p[-1] == ' ') {
        p--;
    }
    *p = '\0';

    return true;
}

// Used to verify a choice - user gets the chance to abort choice. -CJS-
bool getInputConfirmation(const std::string &prompt) {
    int confirmed = getInputConfirmationWithAbort(0, prompt);
    return confirmed == 1;
}

// Used to verify a choice, with the option of aborting (useful for "drop all items")
// and with the option of setting the column for displaying the prompt.
int getInputConfirmationWithAbort(int column, const std::string &prompt) {
    putStringClearToEOL(prompt, Coord_t{0, column});

    auto position = terminalBackend().cursor();
    if (position.x > 73) {
        terminalBackend().moveTo(0, 73);
    }
    terminalBackend().text(" [y/n]");

    char key = ' ';
    while (key == ' ') {
        key = getKeyInput();
    }

    messageLineClear();

    if (key == 'N' || key == 'n') {
        return 0;
    } else if (key == 'Y' || key == 'y') {
        return 1;
    } else {
        return -1;
    }
}

// Pauses for user response before returning -RAK-
void waitForContinueKey(int line_number) {
    putStringClearToEOL("[ press any key to continue ]", Coord_t{line_number, 23});
    (void) getKeyInput();
    eraseLine(Coord_t{line_number, 0});
}

// Provides for a timeout on input. Does a non-blocking read, consuming the data if
// any, and then returns 1 if data was read, zero otherwise.
//
// Porting:
//
// In systems without the select call, but with a sleep for fractional numbers of
// seconds, one could sleep for the time and then check for input.
//
// In systems which can only sleep for whole number of seconds, you might sleep by
// writing a lot of nulls to the terminal, and waiting for them to drain, or you
// might hack a static accumulation of times to wait. When the accumulation reaches
// a certain point, sleep for a second. There would need to be a way of resetting
// the count, with a call made for commands like run or rest.
bool checkForNonBlockingKeyPress(int microseconds) {
    auto input = terminalBackend().pollInterrupt(microseconds);
    if (input.kind == TerminalInputKind::EndOfInput) ++eof_flag;
    return input.kind == TerminalInputKind::Key;
}

// Find a default user name from the system.
void getDefaultPlayerName(char *buffer) {
    // Gotta have some name
    const char *default_name = "X";

#ifdef _WIN32
    unsigned long bufCharCount = PLAYER_NAME_SIZE;

    if (!GetUserName(buffer, &bufCharCount)) {
        (void) strcpy(buffer, default_name);
    }
#else
    char *p = getLoginName();

    if ((p != nullptr) && (p[0] != 0)) {
        (void) strcpy(buffer, p);
    } else {
        struct passwd *pwline = getUserById((int) getuid());
        if (pwline != nullptr) {
            (void) strcpy(buffer, pwline->pw_name);
        }
    }

    if (buffer[0] == 0) {
        (void) strcpy(buffer, default_name);
    }
#endif
}

#ifndef _WIN32
// On unix based systems we should expand `~` to the users home path,
// otherwise on Windows we can ignore all of this. -MRC-

// undefine these so that tfopen and topen will work
#undef fopen
#undef open

// open a file just as does fopen, but allow a leading ~ to specify a home directory
FILE *tfopen(const char *file, const char *mode) {
    char expanded[1024];
    if (tilde(file, expanded)) {
        return (fopen(expanded, mode));
    }
    errno = ENOENT;
    return nullptr;
}

// open a file just as does open, but expand a leading ~ into a home directory name
int topen(const char *file, int flags, int mode) {
    char expanded[1024];
    if (tilde(file, expanded)) {
        return (open(expanded, flags, mode));
    }
    errno = ENOENT;
    return -1;
}

// expands a tilde at the beginning of a file name to a users home directory
bool tilde(const char *file, char *expanded) {
    if (file == nullptr) {
        return false;
    }

    *expanded = '\0';

    if (*file == '~') {
        char user[128];
        struct passwd *pw = nullptr;
        int i = 0;

        user[0] = '\0';
        file++;
        while (*file != '/' && i < (int) sizeof(user) - 1) {
            user[i++] = *file++;
        }
        user[i] = '\0';
        if (i == 0) {
            char *login = getLoginName();

            if (login != nullptr) {
                (void) strcpy(user, login);
            } else if ((pw = getUserById(getuid())) == nullptr) {
                return false;
            }
        }
        if (pw == nullptr && (pw = getpwnam(user)) == nullptr) {
            return false;
        }
        (void) strcpy(expanded, pw->pw_dir);
    }

    (void) strcat(expanded, file);

    return true;
}

#endif

// Check user permissions on Unix based systems,
// or if on Windows just return. -MRC-
bool checkFilePermissions() {
#ifndef _WIN32
    int setuid_result = 0;
        setuid_result = setuid(getuid());
    if (0 != setuid_result) {
        perror("Can't set permissions correctly!  Setuid call failed.\n");
        return false;
    }
    int setgid_result = 0;
        setgid_result = setgid(getgid());
    if (0 != setgid_result) {
        perror("Can't set permissions correctly!  Setgid call failed.\n");
        return false;
    }
#endif

    return true;
}

