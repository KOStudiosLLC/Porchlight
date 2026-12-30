#!/usr/bin/env python3
"""The running row over the shipped change-over (navStepTogether.h) and row movement (navRowPass.h): a step every six refreshes, a box that takes 2 to 3 of them to draw. In every refresh the
name, the box and the tile in the frame (a sprite, seen one refresh after it was told) are one game's; but for one step in a hundred, whose drawing ends at the very edge of a blank; the box seldom waits; the tile told is the one nearest to the frame or beside it."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile
from pathlib import Path
S = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source'
H, R = (S / 'graphics/navStepTogether.h').read_text(), (S / 'graphics/navRowPass.h').read_text()
T = r'''
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "navStepTogether.h"
#include "navRowPass.h"
int main() {
    int apart = 0, late = 0, far = 0, steps = 0, shownSteps = 0; const int R = NavStepTogether::Refresh; std::srand(1);
    // The menu and Home: how long the handler takes, the work before the half and after it, and how much both differ from box to box.
    for (int home = 0; home < 2; ++home) for (int way = -1; way < 2; way += 2) for (int run = 0; run < 400; ++run) {
        NavStepTogether t; NavRowPass row; int cur = way > 0 ? 2 : 36, pos = cur * 58, goal = pos; row.at(pos);
        int name = cur, box = cur, tile = cur, nextTile = cur, soonest = -1; long work = -1, half = 0;   // work: lines of drawing still to do
        const int H = home ? 95 : 40;
        const int phase = std::rand() % 263;
        for (int blank = 0; blank < 30 * 6; ++blank) {
            const uint32_t now = (1000 + blank) * R;
            tile = nextTile;                                                          // what the last blank drew stands now
            const bool ready = t.state == NavStepTogether::Done;
            if (ready && soonest < 0) soonest = blank;                                // the blank it could have gone in
            if (t.blank(now)) { name = box = cur; ++shownSteps; if (blank > soonest) ++late; soonest = -1; }
            row.tick(pos, goal, true, t.slot); nextTile = row.shown(goal);
            if (std::abs(nextTile * 58 - pos) > 58) ++far;
            if (blank > 8 && (name != box || box != tile)) ++apart;
            t.handled(H);
            int at = H;                                                               // the main loop, from the handler's end to the next blank
            if (blank % 6 == 0 && blank < 25 * 6) { cur += way; goal = cur * 58; at = std::max(H, phase + std::rand() % 40 - 20); if (at > R - 1) at = R - 1;
                t.begins(cur); half = 190 + std::rand() % 70; work = half + 310 + std::rand() % 24; half = work - half; ++steps; }
            if (work >= 0) {
                const int can = R - at;
                if (!t.halved && work - can <= half) t.half(now + at + (work - half));
                if (work <= can) { t.done(now + at + work); work = -1; }
                else work -= can;
            }
        }
        if (name != cur || tile != cur || pos != goal) { std::printf("WRONG: it does not end on the last one\n"); return 1; }
    }
    std::printf("%d steps, %d shown; refreshes with two games: %d; boxes a refresh later than they could go: %d; a tile away from the frame: %d\n", steps, shownSteps, apart, late, far);
    return apart * 100 > steps || late * 100 > 8 * steps || far || shownSteps != steps;
}
'''
def run(h, r):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'navStepTogether.h').write_text(h); (d / 'navRowPass.h').write_text(r); (d / 't.cpp').write_text(T)
        subprocess.run(['c++', '-std=c++20', '-O1', '-o', str(d / 't'), str(d / 't.cpp')], check=True)
        p = subprocess.run([str(d / 't')], capture_output=True, text=True); return p.returncode, p.stdout
code, out = run(H, R); print(out, end='')
if code: sys.exit('step_together: FAIL')
for a, b, what in ((H, H.replace('told = true; toldAt = now; slot = next; }', 'told = true; toldAt = now; } else if (state == Done) slot = next;'), 'the tile told late'),
                   (H, H.replace('slot = next; }', 'slot = -1; }'), 'the row counts for itself'),
                   (H, H.replace('away = away + lines;', ''), 'the handler is not counted apart'), (H, H.replace('state == Done || (halved', 'state == Done || (false && halved'), 'nothing told ahead')):
    assert a != b, what
    if not run(b, R)[0]: sys.exit('step_together: a break is not seen: ' + what)
# A page that waits for its box is older than words written onto the page on the screen (up or down in the middle of a step): it never comes over them.
text = (S / 'graphics/navSheetText.cpp').read_text()
def body(name):
    i = text.index('\nvoid ' + name + '(') + 1; j = text.index('\n', i); return text[i:j if text[i:j].endswith('}') else text.index('\n}\n', i) + 3]
P = 'static bool holding, frontModal, pendingModal, published, pagesAlike; static int heldBack, pending;\n' + body('navTextHold') + '\n%s\nint main() { holding = true; heldBack = 6; pending = -1; navSheetTextOvertaken(); navTextHold(false); return pending != -1; }\n'
def page(over):
    with tempfile.TemporaryDirectory() as d:
        c = Path(d) / 'p.cpp'; c.write_text(P % over); subprocess.run(['c++', '-std=c++20', '-o', str(c) + '.e', str(c)], check=True); return subprocess.run([str(c) + '.e']).returncode
over = body('navSheetTextOvertaken'); broken = over.replace('heldBack >= 0 &&', 'false &&'); assert broken != over
if page(over): sys.exit('step_together: FAIL, an older name comes back over newer words')
if not page(broken): sys.exit('step_together: a break is not seen: the page that waits is forgotten')
print('step_together: PASS, 5 breaks seen')
