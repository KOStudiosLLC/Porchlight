#!/usr/bin/env python3
"""The game A was pressed on is the game that launches, whatever the pad does next.

On 2026-09-16 the owner pressed A on one program and then Right before the
hand-off, and Super Princess Peach - the next item - launched. That menu
prepared the launch while the browse loop kept running, so Right moved the
cursor and the launch followed it. Replayed on integration/v59e30 (ccca4317b)
in the emulator with the recorded timing (A 100 ms, then Right 90 ms), the
item A was pressed on launches (ds/agent-coordination-20260916/v59e31-lost/
item3/). Today's menu is safe for three reasons, and this test pins each one
so the bug cannot come back unnoticed:

  1. The activation handler in browseForFile() binds the entry under the
     cursor once, at the press, and for a game it runs the whole preparation
     and seating inside the handler - gameLaunchFromCarousel() or
     prepareGameLaunch() - then returns THAT entry's name for the hand-off.
     Every return in the game branch returns entry->name; nothing in it moves
     the cursor.
  2. The launch pump, gameLaunchRun(), with navInput.cpp's cancel sampler
     (both built here from the real source),
     keeps the frames until the game is seated or the launch is cancelled, and
     only B cancels: Right, Left, Up, Down, L, R and A during preparation or
     the seating neither end it early nor cancel it; B does, before the
     commitment point, and never after.
  3. Only fileBrowse.cpp and navLibrary.cpp (NavGameLocation's save and
     restore) write the cursor, and neither the pump nor the per-frame
     service it calls (gameLaunch.cpp, bgOperations() in main.cpp) does. A
     new cursor writer anywhere else fails this test, because it could run
     during a launch.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'


def block(text, start):
    begin = text.index('{', start)
    depth = 0
    for i in range(begin, len(text)):
        depth += (text[i] == '{') - (text[i] == '}')
        if depth == 0:
            return text[begin:i + 1]
    raise AssertionError('unterminated block')


def function(text, signature):
    start = text.index(signature)
    return text[start:text.index('{', start)] + block(text, start)


def code(text):
    """Source with comments and string literals blanked."""
    text = re.sub(r'//[^\n]*', '', text)
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    return re.sub(r'"(?:\\.|[^"\\])*"', '""', text)


# 1. The activation handler.
fb = (SRC / 'fileBrowse.cpp').read_text()
start = fb.index('// Startup...')
handler = block(fb, start)
bind = 'DirEntry *entry = &dirContents[scrn].at(CURPOS + PAGENUM * 40);'
assert handler.count(bind) == 1, 'the activation handler must bind the entry under the cursor once, at the press'
d = handler.index('if (entry->isDirectory) {')
dir_body = block(handler, d)
after_dir = handler[handler.index(dir_body, d) + len(dir_body):]
assert after_dir.lstrip().startswith('else'), 'the game branch must follow the folder branch'
game = block(after_dir, 0)
assert handler.index(bind) < d, 'the entry must be bound before either branch runs'
calls = [c for c in ('gameLaunchFromCarousel(prepareGameLaunch,[&](u16 *two) {', 'prepareGameLaunch({})') if c in game]
assert len(calls) == 2, 'the game branch must run the launch preparation itself (carousel and plain paths)'
# The colours the start ends in are asked for in the same call: a small function with returns of its own, for the game A was pressed on.
colours = block(game, game.index(calls[0]))
assert 'entry->name' in colours and 'dirContents' not in colours, 'the colours must be those of the entry bound at the press'
rest = game.replace(colours, '')
returns = re.findall(r'\breturn\b[^;]*;', code(rest))
assert returns and all(r == 'return entry->name;' for r in returns), \
    'every hand-off from the game branch must return the entry bound at the press, not the live cursor: %r' % returns
assert max(game.index(c) for c in calls) < game.index('return entry->name;')
writes = re.compile(r'\bmoveCursor\s*\(|\bCURPOS\s*(?:[-+*/]?=(?!=)|\+\+|--)|(?:\+\+|--)\s*CURPOS\b'
                    r'|\bPAGENUM\s*(?:[-+*/]?=(?!=)|\+\+|--)|\b(?:cursorPosition|pagenum)\s*\[[^\]]*\]\s*[-+*/]?=(?!=)')
assert not writes.search(code(game)), 'the game branch must not move the cursor before the hand-off'

# 3. Who writes the cursor.
writers = sorted(str(p.relative_to(SRC)) for p in SRC.rglob('*') if p.suffix in ('.cpp', '.c', '.h')
                 and writes.search(code(p.read_text(errors='replace'))))
# homeSwitch.cpp puts it on the first place before there is a list, for a Switch's start that needs none.
assert writers == ['fileBrowse.cpp', 'homeSwitch.cpp', 'navLibrary.cpp'], \
    'a new file writes the cursor (%s): it must not run during a launch, or the launch must stop reading the live cursor' % writers
launch_src = (SRC / 'gameLaunch.cpp').read_text()
assert not writes.search(code(launch_src))
main = (SRC / 'main.cpp').read_text()
bg = function(main, 'void bgOperations(bool waitFrame, bool yieldToNavInput) {')
assert not writes.search(code(bg)) and 'browseForFile' not in code(bg)

# 2. The pump, from the real source.
run = function(launch_src, 'bool gameLaunchRun(const GameLaunchCheck &checks, const GameLaunchPresentation &view) {')
nav = (SRC / 'navInput.cpp').read_text()
cancel = [nav[nav.index('static volatile bool cancelActive'):nav.index('\n', nav.index('static volatile bool cancelActive')) + 1],
          function(nav, 'static void sampleCancel(unsigned keys) {'),
          function(nav, 'void navCancelInputBegin() {'),
          function(nav, 'void navCancelInputEnd() {'),
          function(nav, 'bool navCancelInputRequested() {')]
harness = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "gameLaunch.h"
typedef uint32_t u32;
enum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_RIGHT = 16, KEY_LEFT = 32, KEY_UP = 64, KEY_DOWN = 128, KEY_R = 256, KEY_L = 512 };
volatile u32 vblankCount = 0;
static std::vector<unsigned> pad;          // held keys per frame
static unsigned held() { return vblankCount < pad.size() ? pad[vblankCount] : 0; }
// navInput.cpp's real cancel sampler reads the pad through these.
static int enterCriticalSection() { return 0; }
static void leaveCriticalSection(int) {}
static unsigned sampleKeysForTrace() { return held(); }
// Since the input arbiter (lane/input-arbiter), the cancel sampler reads the judged pad;
// the arbiter's own tests cover judging, so here it passes the pad through.
static unsigned readPad() { return held(); }
// The seating animation: committed after `commitAt` frames of it, finished after `finishAt`.
static int seatStart = -1, commitAt = 20, finishAt = 40; static bool cancelled, readied;
static int age() { return seatStart < 0 ? -1 : int(vblankCount) - seatStart; }
void gameCasePrepareLaunch() {}
void gameCasePausePaint(bool) {}
// FX ownership is covered by nav_fx_platform_test; it does not judge launch input.
void navFxLaunchBegin() {}
void navFxLaunchEnd(bool) {}
void gameCaseLaunchReady() { readied = true; seatStart = int(vblankCount); }
void gameCaseLaunchCancel() { cancelled = true; }
void gameWaitAhead() {}   // reads the scene ahead while the cartridge settles: no part in the input
bool gameCaseLaunchCommitted() { return age() >= commitAt; }
bool gameCaseLaunchClick() { return age() == commitAt; }
bool gameCaseLaunchFinished() { return !cancelled && age() >= finishAt; }
bool gameCaseLaunchActive() { return !cancelled && seatStart >= 0 && age() < finishAt; }
namespace NavThings { enum { SlotLatch }; } struct Snd { void playLaunch() {} void playThing(int) {} } sndObj; Snd &snd() { return sndObj; }
static int frames = 0;
void bgOperations(bool) { ++frames; ++vblankCount; }
bool navTrace() { return false; }
void navLogNote(const char *) {}
// The waiting scene is told the place of what was chosen: the cursor is read for it, never written (3. above).
static const int CURPOS = 3; static int chosenPlace = -1;
void gameWaitChosen(int at) { chosenPlace = at; }
'''
tests = r'''
struct Outcome { bool play; int checks; u32 endedAt; bool cancelled; int seatedFrom; };
static Outcome launch(std::vector<unsigned> script, int prepFrames) {
    pad = script; vblankCount = 0; frames = 0; seatStart = -1; cancelled = readied = false;
    cancelActive = cancelRequested = cancelHeld = false;
    int checks = 0;
    GameLaunchPresentation view;
    const bool play = gameLaunchRun([&](const GameLaunchService &service) {
        for (int i = 0; i < prepFrames; i++) { ++checks; if (!service()) return false; }
        return true;
    }, view);
    return {play, checks, vblankCount, cancelled, seatStart};
}
static std::vector<unsigned> script(unsigned key, int from, int to, int len = 200) {
    std::vector<unsigned> s(len, 0);
    for (int f = 0; f < 6; f++) s[f] = KEY_A;              // A held 100 ms: the press that started it
    for (int f = from; f < to && f < len; f++) s[f] |= key;
    return s;
}
int main() {
    const Outcome quiet = launch(script(0, 0, 0), 30);
    assert(quiet.play && !quiet.cancelled && quiet.checks == 30 && chosenPlace == CURPOS);
    assert(quiet.seatedFrom > 30 && quiet.endedAt == u32(quiet.seatedFrom + finishAt));   // the pump returns only once seated
    // The recorded case: Right 90 ms, pressed ~220 ms after A. And every other key, early and late.
    for (unsigned key : {KEY_RIGHT, KEY_LEFT, KEY_UP, KEY_DOWN, KEY_R, KEY_L, KEY_A, KEY_START, KEY_SELECT})
        for (int from : {6, 13, 29, 45}) {
            const Outcome o = launch(script(key, from, from + 6), 30);
            assert(o.play && !o.cancelled && o.checks == quiet.checks && o.endedAt == quiet.endedAt);
        }
    // B cancels while preparing, and during the seating up to the commitment point...
    for (int from : {8, 20, 40, 45}) {
        const Outcome o = launch(script(KEY_B, from, from + 6), 30);
        assert(!o.play && o.cancelled);
    }
    // ...and never after it.
    const Outcome late = launch(script(KEY_B, 30 + 1 + 25, 30 + 1 + 31), 30);
    assert(late.play && !late.cancelled);
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix='launch-identity-') as d:
    path = Path(d)
    source = path / 'test.cpp'
    (path / 'nds.h').write_text('#pragma once\n#include <cstdint>\ntypedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef int16_t s16; typedef uint32_t u32; typedef int32_t s32;\n')   # what graphics/launchCard.h asks of it
    (path / 'gl2d.h').write_text((ROOT / 'tools/host-tests/case_power_tap/stubs/gl2d.h').read_text())
    source.write_text(harness + '\n'.join(cancel) + '\n' + run + '\n' + tests)
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all', '-I' + str(SRC), '-I' + str(path), str(source), '-o', str(path / 'test')],
                   check=True)
    subprocess.run([str(path / 'test')], check=True)
print('PASS: the game A was pressed on launches: entry bound at the press and handed off as is; '
      'the pump ignores every key but B (before commitment); only fileBrowse/navLibrary write the cursor (ASan/UBSan)')
