// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <fstream>
#include "headers.h"
#include "input.h"
#include "check.h"

#include "world.h"
#include "game_driver.h"
#include "game_invariants.h"
#include "fixed_clock.h"
#include "version.h"
#include "scores.h"
#include <algorithm>
#include <csetjmp>
#include <csignal>
#include <clocale>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/wait.h>
#endif

void monsterExecuteCastingOfSpell(Monster_t &monster, int monster_id, int spell_id, uint8_t level, char *monster_name, char *death_description);

class ReturningMemoryTerminal : public MemoryTerminal {
  public:
    void exitGame() override {}
};

class EscapeOnPromptTerminal : public MemoryTerminal {
  public:
    int fallback_reads = 0;

    TerminalInput read(int timeout_ms) override {
        if (MemoryTerminal::inputReady())
            return MemoryTerminal::read(timeout_ms);
        if (timeout_ms >= 0)
            return {TerminalInputKind::Timeout};
        ++fallback_reads;
        return {TerminalInputKind::Key, ESCAPE};
    }

    void unread(unsigned char) override {}
};

class EndOfInputInterruptTerminal : public MemoryTerminal {
  public:
    TerminalInput pollInterrupt(int) override {
        return {TerminalInputKind::EndOfInput};
    }
};

class ScopedTerminalBackend {
    TerminalBackend *previous;

  public:
    explicit ScopedTerminalBackend(TerminalBackend *backend) : previous(&terminalBackend()) {
        setTerminalBackend(backend);
    }
    ~ScopedTerminalBackend() {
        setTerminalBackend(previous);
    }
};

class AutoQuitTerminal : public MemoryTerminal {
    int fallback_reads = 0;

  public:
    explicit AutoQuitTerminal(const std::string &initial_keys = "") {
        keys(initial_keys);
    }

    TerminalInput read(int timeout_ms) override;
};

class WizardDeclineTerminal : public MemoryTerminal {
  public:
    TerminalInput read(int timeout_ms) override;
};

class AutoSpaceTerminal : public MemoryTerminal {
  public:
    TerminalInput read(int timeout_ms) override {
        if (MemoryTerminal::inputReady())
            return MemoryTerminal::read(timeout_ms);
        return {TerminalInputKind::Key, ' '};
    }
};

extern std::jmp_buf abort_environment;
extern volatile std::sig_atomic_t abort_was_caught;

void catchAbort(int);
void writeScoreFixture(const std::string &path, const std::vector<HighScore_t> &entries);
HighScore_t scoreFixture(int points, const char *died_from, int birth_date = 1);
bool messageContains(const GameDriver &driver, const std::string &text);
int addCombatant(GameDriver &driver, const std::string &kind, int hp, int sleep);
void castMonsterSpell(int monster_id, uint32_t spell);
void prepareCombatAction(GameDriver &driver, uint32_t seed, const std::string &key);
void prepareBashAction(GameDriver &driver, uint32_t seed);
void equipDiggingTool(int item_id, int misc_use);
void equipWornItem(PlayerEquipment slot, int item_id);
PlayerEquipment scrollArmorSlot(const std::string &name);
int scrollArmorItem(PlayerEquipment slot);
uint32_t seedForRandomOne(int bound, bool choose_one);
std::string wizardObjectInput(char confirmation);
std::string wizardObjectInvalidNumbers();
std::string wizardCharacterAdjustmentInput(const std::vector<std::string> &values);
int makeTestDirectory(const char *path);
int removeTestDirectory(const char *path);
void prepareMageSpell(GameDriver &driver, int book_id, int spell_id, int level);
void prepareTunnelAction(GameDriver &driver, uint32_t seed, char direction = '6', DungeonStep expected = DungeonStep::TurnCompleted);
void clearRunningTestArea(Coord_t center);
void prepareEatAction(GameDriver &driver, uint32_t seed, const std::string &keys = "Ea          ", DungeonStep expected = DungeonStep::TurnCompleted);
void prepareQuaffAction(GameDriver &driver, uint32_t seed, const std::string &keys = "qa          ", DungeonStep expected = DungeonStep::TurnCompleted);
void prepareStaffAction(GameDriver &driver, uint32_t seed, const std::string &keys = "ua          ", DungeonStep expected = DungeonStep::TurnCompleted);
void prepareWandAction(GameDriver &driver, uint32_t seed, const std::string &keys = "aa6          ", DungeonStep expected = DungeonStep::TurnCompleted);
void prepareScrollAction(GameDriver &driver, uint32_t seed, const std::string &keys = "ra          ", DungeonStep expected = DungeonStep::TurnCompleted);
void preparePrayerAction(GameDriver &driver, uint32_t seed, const std::string &keys = "pab          ", DungeonStep expected = DungeonStep::TurnCompleted);
int prayerChoiceForScenario(const std::string &name);

bool runWorldScenario(GameDriver &driver, const std::string &name, Coord_t start);
bool runMovementScenario(GameDriver &driver, const std::string &name, Coord_t start);
bool runItemsScenario(GameDriver &driver, const std::string &name, Coord_t start);
bool runMagicScenario(GameDriver &driver, const std::string &name, Coord_t start);
bool runCombatScenario(GameDriver &driver, const std::string &name, Coord_t start);
bool runStoresScenario(GameDriver &driver, const std::string &name, Coord_t start);

void checkLifecycleSave(const char *path, bool resumed);
