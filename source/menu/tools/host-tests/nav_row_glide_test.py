#!/usr/bin/env python3
"""The glide of L and R (fileBrowse.cpp moveCursor, its own lines) over the shipped row movement (navRowPass.h): in every refresh, until the row rests, each tile in view has its own picture in its bank; also when presses turn the row on the way. And its loop is done at least three refreshes before the row rests. Two controls have to fail."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile
from pathlib import Path
S = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source'; s = (S / 'fileBrowse.cpp').read_text()
a = '\t\t\tint &rowPx = titleboxXpos['; z = 'for (int i = restFirst; i < restFirst + restCount; i++) bring(i);\n'; assert s.count(a) == s.count(z) == 1; glide = s[s.index(a):s.index(z) + len(z)]
w = s[s.index('void navSlotWindowAt(int tile, int &first, int &count) {'):]; w = w[:w.index('\n}\n') + 3]
T = r'''
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "graphics/navRowPass.h"
struct Ms { int secondaryDevice = 0; }; static Ms ms() { return {}; }
static int titleboxXpos[2], titleboxXdest[2], titlewindowXdest[2], last_used_box, CURPOS, movingApp = -1, rowAhead, rowAheadTile, loadedFirst, loadedLast; static const int titleboxXspacing = 58; static bool navSlidePending;
static int held[6], dirContents, bad, refresh, turnAt[2], turnTo[2]; static NavRowPass row;
static void navIconUpdate(int, int i) { if (i >= 0 && i <= last_used_box) held[i % 6] = i; }
static void look() {      // what the refresh now drawn shows
    const int px = titleboxXpos[0];
    for (int i = std::max(0, (px - 144 + 58 * 64) / 58 - 64 + 1); i <= std::min(last_used_box, (px + 143) / 58); i++) if (held[i % 6] != i) { if (bad++ < 5) std::printf("WRONG: tile %d shows %d (last %d, goal %d, refresh %d)\n", i, held[i % 6], last_used_box, CURPOS, refresh); }
}
static bool step() { look(); ++refresh; return row.tick(titleboxXpos[0], titleboxXdest[0], false); }
static void swiWaitForVBlank() { step(); }
struct Press { int at, key; }; static Press queue[4]; static int asked, answered;      // key: -1, +1 a step, -9, +9 to the end
static int rowGoal() {
    if (asked) { int g = CURPOS; rowAhead = 0; for (int k = answered; k < asked && queue[k].at <= refresh; ++k, ++rowAhead) g = queue[k].key == 9 ? last_used_box : queue[k].key == -9 ? 0 : std::clamp(g + queue[k].key, 0, last_used_box); return g; }
    int g = CURPOS; for (int k = 0; k < 2; ++k) if (turnAt[k] && refresh >= turnAt[k]) g = turnTo[k]; rowAhead = g != CURPOS; return g; }
WINDOW
static void glide() {
GLIDE
}
// Three or four presses, some refreshes apart: each is answered in turn, by the source's own lines; at rest every tile in view is its own.
static int presses() {
    int wrong = 0;
    for (last_used_box = 7; last_used_box < 40; ++last_used_box) for (int run = 0; run < 3000; ++run) {
        CURPOS = std::rand() % (last_used_box + 1); titleboxXpos[0] = titleboxXdest[0] = CURPOS * 58; row = NavRowPass(); row.at(CURPOS * 58); refresh = rowAhead = answered = 0; loadedFirst = 0; loadedLast = 39; rowAheadTile = CURPOS;
        for (int &h : held) h = -1;
        for (int i = std::max(0, CURPOS - 2); i <= std::min(last_used_box, CURPOS + 2); ++i) held[i % 6] = i;
        asked = 2 + std::rand() % 3; for (int k = 0, t = 0; k < asked; ++k) queue[k] = {t += 5 + std::rand() % 8, (const int[]){-9, 9, -1, 1}[std::rand() % 4]};
        const int was = bad;
        while (answered < asked) {
            if (queue[answered].at > refresh) { step(); continue; }
            const int key = queue[answered++].key, jumpTo = key == 9 ? last_used_box : key == -9 ? 0 : -1, to = jumpTo >= 0 ? jumpTo : std::clamp(CURPOS + key, 0, last_used_box); const bool right = to > CURPOS;
            if (to == CURPOS) { if (rowAhead > 0 && --rowAhead == 0) titleboxXdest[0] = CURPOS * 58; continue; }
            CURPOS = to; if (jumpTo >= 0) { glide(); continue; }
            GOAL
            titleboxXdest[0] = goal * 58; const int pos = CURPOS + (right ? 2 : -2);
            if (LOAD) navIconUpdate(dirContents, pos);
        }
        for (int n = 0; n < 200 && step(); ++n) {}
        bad = was; look(); if (bad > was) ++wrong; bad = was;
    }
    asked = 0; std::printf("presses: %d of 99000 runs rest with a wrong tile\n", wrong); return wrong;
}
int main() {
    int least = 99; std::srand(2); const int resting = presses(); std::srand(1);
    for (last_used_box = 1; last_used_box < 40; ++last_used_box) for (int from = 0; from <= last_used_box; ++from) for (int side = 0; side < 2; ++side) for (int turn = 0; turn < 24; ++turn) {
        CURPOS = side ? last_used_box : 0; if (CURPOS == from) continue;
        titleboxXpos[0] = titleboxXdest[0] = from * 58; row = NavRowPass(); row.at(from * 58); refresh = rowAhead = 0; loadedFirst = 0; loadedLast = 39;
        for (int &h : held) h = -1;
        for (int i = std::max(0, from - 2); i <= std::min(last_used_box, from + 2); ++i) held[i % 6] = i;
        turnAt[0] = turn; turnTo[0] = std::clamp(CURPOS + (side ? -1 : 1) * (turn % 3 ? 1 : 2), 0, last_used_box);      // a step or two back on the way
        turnAt[1] = turn && turn % 4 == 0 ? turn + 1 + std::rand() % 8 : 0; turnTo[1] = side ? 0 : last_used_box;            // and then the other end
        glide(); const int done = refresh; int n = 0; while (step() && n < 200) ++n; look();
        if (!turn && std::abs(from - CURPOS) > 6) least = std::min(least, refresh - 1 - done);
        if (titleboxXpos[0] != rowAheadTile * 58) { if (bad++ < 5) std::printf("WRONG: rests elsewhere\n"); }
    }
    std::printf("%d wrong, the loop is done %d refreshes before the row rests\n", bad, least); return bad || resting || least < 3;
}
'''
goal = s[s.index('const int goal = rowAhead > 0 && --rowAhead'):].split(';')[0] + ';'
load = s[s.index('if (jumpTo < 0 && !rowAhead && ') + 4:].split(' && !(carryStep')[0]; load += ' && pos >= 0 && pos <= last_used_box'
def run(g, load=load):
    with tempfile.TemporaryDirectory() as d:
        c = Path(d) / 't.cpp'; c.write_text(T.replace('WINDOW', w).replace('GLIDE', g).replace('GOAL', goal).replace('LOAD', load)); subprocess.run(['c++', '-std=c++17', '-O2', '-Wall', '-I', str(S), str(c), '-o', d + '/t'], check=True); return subprocess.run([d + '/t'], capture_output=True, text=True)
q = run(glide); print(q.stdout.strip())
if q.returncode: sys.exit('nav_row_glide_test: FAIL')
for a, b, what in (('last_used_box - 5));', 'last_used_box - 2));', 'a window that leaves tiles in view out of it'), ('if (!away && from >=', 'if (from >=', 'a loop that ends while the row still runs on the other way')):
    assert glide.count(a) == 1
    if not run(glide.replace(a, b)).returncode: sys.exit('the control passed: ' + what)
    print('control (%s) fails, as it must' % what)
if not run(glide, load.replace('!rowAhead && ', '')).returncode: sys.exit('the control passed: a step that loads beside the glide')
print('control (a step that loads into the banks the glide has filled) fails, as it must')
print('nav_row_glide_test: all right')
