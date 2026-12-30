#!/usr/bin/env python3
"""A press of POWER right behind the A that starts a game opens that game's Home; it never restarts the console.

New Super Mario Bros., A at 900, POWER at 940 (26 Dec 2026, emulator): the start could still be called off, POWER was the menu's until it
was final, and the console restarted into this menu. Now it is the game's from A on (gameLaunch.cpp powerFromHere), the menu's again when
B calls the start off, and the menu's for as long as a question waits for its answer (navDialogInput.h). The sheet that a start is chosen
in (SELECT: the console's menu, the game card) stands to the end and is no such question.

Built here from the real sources: both ways into a start (the row, Details) and the one without a picture, whose POWER is (gameWait.cpp),
the sheets' owner of the pad, and the second processor's half (arm7 main.c). A power chip in twenty lines: in the mode of a game it keeps a
press until somebody reads it, else the press restarts the console. A press at every refresh of every case."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import re, subprocess, sys, tempfile

ROOT = Path(__file__).resolve().parents[2]
A9, A7 = ROOT / 'romsel_dsimenutheme/arm9/source', ROOT / 'romsel_dsimenutheme/arm7/source'
launch, wait, sheet, arm7 = ((f).read_text() for f in (A9 / 'gameLaunch.cpp', A9 / 'gameWait.cpp', A9 / 'navDialogInput.h', A7 / 'main.c'))

def function(text, start):
    a = text.index(start); i = text.index('{', a); depth = 0
    for k in range(i, len(text)):
        depth += (text[k] == '{') - (text[k] == '}')
        if not depth: return text[a:k + 1] + '\n'
    raise AssertionError(start)
def line(text, start):
    a = text.index(start); return text[a:text.index('\n', a) + 1]

def program(launch, wait, sheet, arm7):
    handler = function(arm7, 'static void menuValue32Handler(u32 value, void* data) {')
    cases = re.findall(r"case 0x[0-9A-F]{8}: // 'PWR[GM]'\n\s*powerFor = POWER_FOR_(?:GAME|MENU);\n\s*break;", handler); assert len(cases) == 2
    second = line(arm7, 'static volatile int powerFor') + line(arm7, '#define POWER_FOR_GAME') + line(arm7, '#define POWER_FOR_MENU') + function(arm7, 'static void powerForService(void) {') + \
        'static void hears(u32 value) { switch (value) { ' + '\n'.join(cases) + ' } }\n'
    whose = ''.join(line(wait, s) for s in ('static bool powerGames', 'static int questions', 'static void powerSay()', 'void gameWaitPower(bool game)', 'bool gameWaitQuestion(bool stands)')) + function(wait, 'void gameWaitChosen(int slot, bool held) {')
    start = 'static void launchWords(const u8 *, const char *) {}\n' + line(launch, 'static void powerFromHere(') + function(launch, 'static bool launchPlain(') + function(launch, 'static int launchByCard(') + \
        function(launch, 'bool gameLaunchFromHand(') + function(launch, 'static bool fromCarousel(') + function(launch, 'bool gameLaunchFromCarousel(')
    return HARNESS.replace('@SECOND@', second).replace('@WHOSE@', whose).replace('@SHEET@', sheet[sheet.index('class NavDialogInput {'):]).replace('@START@', start) + TESTS

HARNESS = r'''
#define LAUNCH_CARD 1
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <new>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
// The power chip and the second processor.
enum { IRQ2_MCU = 1, FIFO_USER_02 = 2 };
static u8 chipMode, chipPress; static bool chipHeard = true, restarted; static std::deque<u32> way;
static bool isDSiMode() { return true; } static const bool i2cBricked = false;
static u8 powerChipRead(int r) { if (r == 0x12) return chipMode; const u8 p = chipPress; chipPress = 0; return p; }
static void powerChipWrite(int r, u8 v) { if (r == 0x12) chipMode = v; }
static void irqDisable2(int) { chipHeard = false; } static void irqEnable2(int) { chipHeard = true; }
@SECOND@
static void tapPower() { if (chipMode == 1) chipPress = 1; else restarted = true; }
static void fifoSendValue32(int, u32 v) { way.push_back(v); }
// Time: once a refresh, the pad and the button by the script.
static volatile u32 vblankCount; static u32 tapAt, cancelAt, askFrom, askFor; static int asks;
static void tick() { ++vblankCount; while (!way.empty()) { hears(way.front()); way.pop_front(); } powerForService(); if (vblankCount == tapAt) tapPower(); }
static void swiWaitForVBlank() { tick(); }
static void bgOperations(bool wait) { if (wait) tick(); }
// What the start is made of: 5 refreshes for its label, 20 until it is final once the checks are through, 8 for its way back.
#define RGB15(r, g, b) 0
static const int REG_VCOUNT = 0; static bool showdialogbox;
struct FontGraphic { static u8 textBuf[1][256 * 192]; }; u8 FontGraphic::textBuf[1][256 * 192];
struct Snd { void launchStays(bool) {} void playLaunch() {} } sndOne; static Snd &snd() { return sndOne; }
static u32 readyAt, backAt; static bool hasCard = true; static u16 store[3 * 128 * 128];
static bool launchCardCan() { return hasCard; } static bool gameCaseLaunchStands() { return true; }
static bool gamePreviewClipUp() { return true; } static bool gamePreviewClipComes() { return false; }
static void launchCardPress(bool) {} static void gameCaseLeave(bool) {} static u16 *gameCaseLaunchStore() { return store; }
static void navThingsLaunch(bool) {} static void navFxLaunchBegin() {} static void navFxLaunchEnd(bool) {} static void navCancelInputBegin() {} static void navCancelInputEnd() {}
static bool navCancelInputRequested() { return cancelAt && vblankCount >= cancelAt; }
static void gameCasePausePaint(bool) {} static bool gameCaseLaunchLabel() { for (int i = 0; i < 5; i++) tick(); return true; }
static bool gamePreviewLaunchCard() { return true; } static void gamePreviewTick() {} static void gamePreviewBeginLaunch() {} static bool gamePreviewLaunchHidden() { return true; } static void gamePreviewAdvanceLaunch() {}
static void launchCardFlight() {} static bool launchCardGo(u16 *, const u16 *) { return true; } static void gamePreviewLaunchStage() {}
static void launchCardReady(const u16 *) { readyAt = vblankCount; }
static bool launchCardCommitted() { return readyAt && !backAt && vblankCount - readyAt >= 20; } static bool launchCardBack() { if (launchCardCommitted()) return false; backAt = vblankCount; return true; }
static bool gone() { return backAt && vblankCount - backAt >= 8; }
static bool launchCardHome() { return gone(); } static bool launchCardHoming() { return gone(); } static bool gamePreviewLaunchRestored() { return gone(); } static void gamePreviewCancelLaunch() {}
static bool navTrace() { return false; } static void navLogNote(const char *) {} static void gamePreviewLogNote(const char *) {} static int launchCardWaited() { return 0; }
static void fontTextTouched(bool) {} static void navPresentText() {} static void gamePreviewCommitLaunch() {} static void gamePreviewRelease() {} static void gameSfxRelease() {}
static bool gameCaseLaunchHandComes() { return vblankCount < 4; } static bool gameCaseLaunchHand() { return true; } static void gameCaseLaunchHandHome() {} static void launchCardStageMade() {} static void gameCaseLaunchHandOver() {}
// The row that was chosen.
static struct { bool secondaryDevice, homebrewBootstrap; } settings; static auto &ms() { return settings; } static bool dsiFeatures() { return true; } static bool dsiWareLoader() { return true; }
static int bnrRomType[1]; static bool isDSiWare[1], isHomebrew[1], ahead;
using GameLaunchService = std::function<bool()>; using GameLaunchCheck = std::function<bool(const GameLaunchService &)>; using GameLaunchColours = std::function<bool(u16 *)>;
enum class GameLaunchWords { Cancel, Again, Returning, Home, Starting, Goes };
struct GameLaunchStays { std::function<bool()> waits; std::function<unsigned()> picture; std::function<void()> checked, sure; };
static int launchWaiting(const GameLaunchCheck &, const GameLaunchColours &, const GameLaunchStays &, const std::function<void(GameLaunchWords)> &) { return -1; }   // no game waits here
bool gameLaunchFromHand(const GameLaunchCheck &, const GameLaunchColours &, const std::function<void(GameLaunchWords)> &, bool &, const GameLaunchStays & = {}); bool gameLaunchFromCarousel(const GameLaunchCheck &, const GameLaunchColours &, const GameLaunchStays & = {});
@WHOSE@
// The sheets' owner of the pad.
struct NavDpadPause { void end() {} }; namespace NavArb { enum { FReadOnly = 1, FPromptShown = 2, KB = 4, CtxDialog = 5, ActDialogCancel = 6 }; }
static unsigned navArbiterContext() { return 0; } static u32 navArbiterConditionBits() { return 0; } static unsigned navKeyCatcherResync() { return 0; } static void navArbiterEnter(unsigned, u32, unsigned = 0) {}
static void navArbiterJudge() {} static void navArbiterConditions(u32) {} static unsigned navDialogTake() { return 0; } static void navPadBackToRow() {}
// the box on the stage: it goes at once
static bool gameCaseMayGo() { return true; } static bool gameCaseGoes() { return false; } static void gameCaseTick() {} static void gameCaseLeaveSoon() {}
@SHEET@
@START@
'''
TESTS = r'''
// The checks of a start: 12 refreshes, and in one case a question that waits for its answer.
static bool checks(const GameLaunchService &service) {
    for (int i = 0; i < 12; i++) {
        if (i == 6 && askFor) { ++asks; NavDialogInput pad(NavArb::CtxDialog); askFrom = vblankCount; for (u32 n = 0; n < askFor; n++) tick(); }
        if (service) { if (!service()) return false; } tick();
    }
    return true;
}
enum Way { Row, Details, Plain };
struct Run { bool play, home, restart; u32 end; };
// `guess`: what is said at A (the row's own settings may not be read yet); `held`: what is so
static Run run(Way w, u32 tap, u32 cancel, u32 ask, bool guess, bool held) {
    chipMode = chipPress = 0; chipHeard = true; restarted = false; way.clear(); hears(0x4D525750); powerForService();
    vblankCount = 0; tapAt = tap; cancelAt = cancel; askFor = ask; askFrom = 0; readyAt = backAt = 0; hasCard = w != Plain; powerGames = false; questions = 0;
    bnrRomType[0] = held ? 0 : 1; bool play = false;
    const GameLaunchColours colours = [&](u16 *two) { return guess && (!two || true); };
    if (w == Details) gameLaunchFromHand(checks, colours, [](GameLaunchWords) {}, play); else play = gameLaunchFromCarousel(checks, colours);
    if (play) gameWaitChosen(0, false);
    const u32 end = vblankCount; for (int i = 0; i < 30; i++) tick();       // (the loader is brought in, or the menu goes on)
    return {play, chipPress != 0, restarted, end};
}
// SELECT's sheet stands while "DSi Menu" or the game card is started from it (fileBrowse.cpp selectMenu): gameWaitPower(true), then the fade.
static Run leave(bool open, u32 tap, u32 ask) {
    run(Plain, 0, 0, 0, false, false); chipMode = chipPress = 0; restarted = false; way.clear(); hears(0x4D525750); powerForService(); vblankCount = 0; tapAt = tap; askFrom = 0; powerGames = false; questions = 0;
    { std::unique_ptr<NavDialogInput> sheet(open ? new NavDialogInput(NavArb::CtxDialog) : nullptr);
      for (int i = 0; i < 3; i++) tick(); gameWaitPower(true); for (int i = 0; i < 20; i++) tick();
      if (ask) { NavDialogInput question(NavArb::CtxDialog); askFrom = vblankCount; for (u32 n = 0; n < ask; n++) tick(); }
      for (int i = 0; i < 37; i++) tick(); }
    const u32 end = vblankCount; for (int i = 0; i < 5; i++) tick(); return {questions == 0, chipPress != 0, restarted, end};
}
static int wrong; static void must(bool right, const char *what, Way w, u32 tap) { if (!right && wrong++ < 6) printf("WRONG: %s, %s, POWER %u refreshes after A\n", what, w == Row ? "from the row" : w == Details ? "from Details" : "without a picture", (unsigned)tap); }
int main() {
    for (Way w : {Row, Details, Plain}) {
        const Run quiet = run(w, 0, 0, 0, true, true); must(quiet.play && !quiet.home && !quiet.restart, "a start with no press", w, 0);
        for (u32 t = 1; t < quiet.end + 30; t++) { const Run r = run(w, t, 0, 0, true, true); must(r.play && r.home && !r.restart, "a press after A opens Home", w, t); }
        // called off with B: afterwards the button is the menu's, and an older press is not kept for the next start
        if (w != Plain) for (u32 t = 1; t < 60; t++) { const Run r = run(w, t, 15, 0, true, true); must(!r.play && !r.home, "a start that is called off keeps no press", w, t); if (t > r.end + 1 && t < r.end + 30) must(r.restart, "after B the menu has its button again", w, t); }
        // a question on the way: the menu's while it stands, the game's before (the press goes with the question) and after
        for (u32 t = 1; t < quiet.end + 70; t++) {
            const Run r = run(w, t, 0, 40, true, true); must(r.play, "the question is answered with yes", w, t);
            if (t > askFrom + 1 && t < askFrom + 40) must(r.restart, "while a question waits the button is the menu's", w, t);
            if (t > askFrom + 41) must(r.home && !r.restart, "after the answer a press opens Home", w, t);
        }
        // not a program that the loader holds: as ever; and thought to be one at A
        for (u32 t = 1; t < quiet.end + 30; t++) { const Run r = run(w, t, 0, 0, false, false); must(r.restart && !r.home, "a program that is not held", w, t); }
        for (u32 t = quiet.end + 2; t < quiet.end + 30; t++) { const Run r = run(w, t, 0, 0, true, false); must(r.restart && !r.home, "it was no program that is held after all", w, t); }
    }
    for (bool open : {false, true}) {
        for (u32 t = 5; t < 65; t++) { const Run r = leave(open, t, 0); must(r.play && r.home && !r.restart, open ? "leaving through SELECT's open sheet" : "leaving with no sheet", Plain, t); }
        for (u32 t = 5; t < 95; t++) { const Run r = leave(open, t, 30); must(r.play, "every sheet that counted is given back", Plain, t);
            if (t > askFrom + 1 && t < askFrom + 30) must(r.restart, "a question on the way out is the menu's", Plain, t);
            if (t > askFrom + 31) must(r.home && !r.restart, "and after its answer Home opens again", Plain, t); }
    }
    for (u32 t = 1; t < 4; t++) { const Run r = leave(true, t, 0); must(r.restart && !r.home, "in the sheet itself, before anything was chosen", Plain, t); }
    return wrong != 0;
}
'''

def holds(*texts):
    with tempfile.TemporaryDirectory(prefix='launch-power-') as d:
        (Path(d) / 'test.cpp').write_text(program(*texts))
        subprocess.run(['clang++', '-std=c++17', '-O1', '-w', str(Path(d) / 'test.cpp'), '-o', str(Path(d) / 'test')], check=True)
        r = subprocess.run([str(Path(d) / 'test')], capture_output=True, text=True); return r.returncode == 0, r.stdout

right, said = holds(launch, wait, sheet, arm7)
if not right: sys.exit('FAIL\n' + said)
# Each of these brings a fault back, and has to be seen.
PLANTS = [('POWER is the menu\'s until the start is final', 0, "    launchCardPress(!up && !coming);\n    powerFromHere(colours);\n", "    launchCardPress(!up && !coming);\n"),
          ('the same from Details', 0, 'navCancelInputBegin();powerFromHere(colours);', 'navCancelInputBegin();'),
          ('the same without a picture', 0, '    powerFromHere(colours);\n    gamePreviewRelease();', '    gamePreviewRelease();'),
          ('called off on the row it stays the game\'s', 0, '    if(!play) gameWaitPower(false);\n    return play;', '    return play;'),
          ('called off in the hand it stays the game\'s', 0, 'if(returning) { gameWaitPower(false);', 'if(returning) { '),
          ('a question leaves it with the game', 2, 'asks = gameWaitQuestion(true);', 'asks = false;'),
          ('the sheet that the start was chosen in counts', 1, 'if (stands && !powerGames) return false; ', ''),
          ('an answer does not give it back', 2, '        if (asks) gameWaitQuestion(false);\n', ''),
          ('a wrong guess at A stays', 1, 'gameWaitPower(game || held);', 'if (game || held) gameWaitPower(true);')]
for what, n, a, b in PLANTS:
    texts = [launch, wait, sheet, arm7]; assert texts[n].count(a) == 1, (what, texts[n].count(a)); texts[n] = texts[n].replace(a, b)
    if holds(*texts)[0]: sys.exit('FAIL: not seen: ' + what)
print('PASS: POWER is the starting game\'s from A on (row, Details, without a picture), the menu\'s after B and while a question waits, also out of SELECT\'s open sheet; %d planted faults seen' % len(PLANTS))
