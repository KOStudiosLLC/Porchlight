#!/usr/bin/env python3
"""Up and down as fast as a thumb goes while the browse loop is stuck in card reads of any length (navInput.cpp, sampleArrows and navInputTurnsAhead;
navTransition.cpp, rideNow ... ride): the row on the screen is the one the thumb asked for, two refreshes after every press, and the loop lands on it.
The shipped functions run against a model of the loop. Two controls: without either half of it the row falls behind."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
S = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source'; T, I, H = [(S / f).read_text() for f in ('navTransition.cpp', 'navInput.cpp', 'navInput.h')]
def cut(t, head):
    a = t.index(head); return t[a:t.index('\n}\n', a) + 3]
a = H.rindex('class', 0, H.index('void sample(unsigned held, uint32_t tick)')); dpad = H[a:H.index('\n};\n', a) + 4]
rows = ''.join(cut(T, h) for h in ('static bool rideNow(', 'static void turnRound() {', 'bool navTransitionTurnAhead(')) + 'unsigned navTransitionAhead() { return ahead; }\n' \
     + ''.join(cut(T, h) for h in ('void navTransitionCaughtUp(', 'void navTransitionEarlyBack() {', 'static bool ride('))
keys = cut(I, 'static void sampleArrows(unsigned keys) {') + cut(I, 'void navInputTurnsAhead() {')
src = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
enum { KEY_RIGHT = 16, KEY_LEFT = 32, KEY_UP = 64, KEY_DOWN = 128, KEY_R = 256, KEY_L = 512 };
''' + dpad + r'''
enum { Idle, Snapshot, Holding, Playing } phase = Idle; bool kept[2] = {true, true}, riding = false, vertical = true, active = true; unsigned ahead = 0; int direction = 1, travel = 0, frame, outgoing = 0, incoming = -1;
struct { unsigned reversals; } motionStats; int extent() { return 88; } void place() {} int enterCriticalSection() { return 0; } void leaveCriticalSection(int) {}
int view = 0; int navLibraryRecent() { return view; } uint32_t vblankCount = 0; NavDpad dpad; struct { unsigned queued = 0; uint32_t slotAt[1] = {}; } catcher;
unsigned earlyArrows = 0, earlyTaken = 0; unsigned navEarlyStarted() { return earlyTaken; } bool navEarlyTake(unsigned k) { if (earlyTaken != k) return false; earlyTaken = 0; return true; }
void swiWaitForVBlank();
''' + rows.replace('static bool rideNow', 'bool navTransitionEarly(int);\nstatic bool rideNow', 1) + r'''
bool navTransitionEarly(int way) { return rideNow(view, way); }
void navEarlyStart(unsigned k) { const unsigned may = earlyArrows; earlyArrows = 0; if ((may & k) && navTransitionEarly(k == KEY_UP ? -1 : 1)) earlyTaken = k; }
''' + keys + r'''
std::mt19937 r(11); int burst = 0, next = 0, down = 0, gap = 7; unsigned key = 0; int asked = 0, since = 0, worst = 0, late = 0, presses = 0, bad = 0; bool upNext = true;
int shown() { return phase == Snapshot || phase == Holding ? incoming : view; }
void swiWaitForVBlank() {   // a refresh: the interrupt, then the picture
    ++vblankCount;
    if (phase == Snapshot) phase = Holding; else if (phase == Playing && (frame += 1) > 10) phase = Idle;
    if (burst && --next <= 0) { key = upNext ? KEY_UP : KEY_DOWN; upNext = !upNext; asked ^= 1; since = 0; down = 3; next = gap; --burst; ++presses; }
    else if (down && !--down) key = 0;
    sampleArrows(key);
    if (shown() == asked) since = 0; else if (++since > worst) worst = since;
    if (since == 3) ++late;
}
void work(int n) { while (n--) swiWaitForVBlank(); }
bool turnedOn() {
    navInputTurnsAhead();
    while (const unsigned a = navTransitionAhead()) {
        const unsigned k = dpad.pop(vblankCount); if (k != (view ? KEY_DOWN : KEY_UP)) { ++bad; navTransitionCaughtUp(a, true); break; }
        if (a == 1) return true;
        dpad.pop(vblankCount); navTransitionCaughtUp(2, false);
    }
    return false;
}
void turnRow() { const int to = view ^ 1; if (!ride(view, to ? -1 : 1)) { ++bad; std::printf("no ride, phase %d\n", phase); std::exit(1); } view = to; navInputTurnsAhead(); }
int main() {
    for (int round = 0; round < 4000; ++round) {
        burst = 2 + r() % 16; gap = 5 + r() % 5; next = 1 + r() % 20;
        for (int calm = 0; calm < 3;) {                     // one pass of the loop: a read of any length, then the pad
            earlyArrows = view ? KEY_DOWN : KEY_UP; work(1);
            if (r() % 2) work(r() % 16);
            const unsigned k = dpad.pop(vblankCount); earlyArrows = 0;
            if (!k) { if (earlyTaken) ++bad; calm = burst || key ? 0 : calm + 1; continue; }
            calm = 0;
            if (k != (view ? KEY_DOWN : KEY_UP)) { ++bad; continue; }
            for (turnRow();;) {
                work(4 + r() % 14);                         // the other row's list
                if (turnedOn()) { turnRow(); continue; }
                if (ahead) { ++bad; break; }
                riding = false; incoming = -1; phase = Playing; frame = 0; break;     // it lands (navTransitionPlay)
            }
        }
        if (view != asked || shown() != asked || ahead || dpad.pending() || earlyTaken) ++bad;
    }
    std::printf("%d presses, %d later than two refreshes, the longest wait %d, %d wrong\n", presses, late, worst, bad);
    return bad || late;
}'''
BEGUN = 'waiting == navTransitionAhead() + begun'; ALL = '    navInputTurnsAhead();\n    while (const'
runs = [('as shipped', src, True), ('control: a press behind the one under way waits for the loop', src.replace(BEGUN, 'waiting == navTransitionAhead()'), False),
        ('control: the loop takes one press a pass', src.replace(cut(I, 'void navInputTurnsAhead() {'), 'void navInputTurnsAhead() {}\n').replace(BEGUN, 'waiting == navTransitionAhead()'), False)]
ok = True
with tempfile.TemporaryDirectory() as d:
    for name, s, good in runs:
        assert good or s != src, name
        (Path(d) / 't.cpp').write_text(s); subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-o', d + '/t', d + '/t.cpp'], check=True)
        q = subprocess.run([d + '/t'], capture_output=True, text=True, timeout=60); print('%s: %s' % (name, q.stdout.strip())); ok &= (q.returncode == 0) == good
print('RESULT:', 'PASS' if ok else 'FAIL'); sys.exit(not ok)
