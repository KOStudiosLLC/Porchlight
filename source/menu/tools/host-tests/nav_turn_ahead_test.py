#!/usr/bin/env python3
"""Up/down again while the other row's list is still being read (navTransition.cpp, navTransitionTurnAhead ... navTransitionPlay):
the slide turns round at once, the browse loop catches up, and it always lands the row that is shown."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; T = (R / 'romsel_dsimenutheme/arm9/source/navTransition.cpp').read_text()
def cut(head):
    a = T.index(head); return T[a:T.index('\n}\n', a) + 3]
body = ''.join(cut(h) for h in ('static void turnRound() {', 'bool navTransitionTurnAhead(', 'void navTransitionCaughtUp('))
play = T[T.index('bool navTransitionPlay('):]; assert 'if (ahead) { leaveCriticalSection(irq); return false; }' in play[:900], 'a row lands although presses wait'
src = r'''
#include <cstdio>
#include <deque>
#include <random>
enum { Idle, Holding, Playing } phase = Idle; bool riding = false; unsigned ahead = 0; int direction, travel, frame, outgoing, incoming, wordsTurned, besideDue;
struct { unsigned reversals; } motionStats; int extent() { return 88; } void place() {} int enterCriticalSection() { return 0; } void leaveCriticalSection(int) {}
''' + body + r'''
int main() {
    std::mt19937 r(7); int bad = 0, turns = 0;
    for (int round = 0; round < 20000; ++round) {
        int loaded = r() & 1, first = loaded; std::deque<int> queue; unsigned presses = 1;      // the first press began the ride
        direction = loaded ? 1 : -1; outgoing = loaded; incoming = loaded ^ 1; travel = 0; phase = Holding; riding = true; ahead = 0; loaded ^= 1;
        auto press = [&] {   // the player answers what is on the screen: up shows row 1, down row 0
            const int way = incoming ? 1 : -1; const bool lead = queue.size() == ahead;
            travel = r() % 89; const int seen = travel;
            queue.push_back(way); ++presses;
            if (!lead || !navTransitionTurnAhead(way) || travel != 88 - seen) ++bad; else ++turns;
        };
        for (;;) {
            for (int n = r() % 4; n--;) press();                       // while the list is read
            bool again = false;
            while (ahead) {
                const int key = queue.front(); queue.pop_front(); if (key != (loaded ? 1 : -1)) ++bad;
                if (ahead == 1) { again = true; break; }
                queue.pop_front(); navTransitionCaughtUp(2, false);
            }
            if (again) { navTransitionCaughtUp(1, false); loaded ^= 1; continue; }
            break;
        }
        if (loaded != incoming || loaded != (first ^ (presses & 1)) || !queue.empty()) ++bad;
        // The presses are gone (a dialog took them): the slide goes back to the row that is loaded.
        const int lost = r() % 3; for (int i = 0; i < lost; ++i) press();
        queue.clear(); navTransitionCaughtUp(ahead, true); if (incoming != loaded || ahead) ++bad;
    }
    printf("%d turns, %d wrong\n", turns, bad); return bad || turns < 1000;
}'''
with tempfile.TemporaryDirectory() as d:
    (Path(d) / 't.cpp').write_text(src)
    subprocess.run(['c++', '-std=c++17', '-o', d + '/t', d + '/t.cpp'], check=True)
    r = subprocess.run([d + '/t']).returncode
print('RESULT:', 'FAIL' if r else 'PASS'); sys.exit(r)
