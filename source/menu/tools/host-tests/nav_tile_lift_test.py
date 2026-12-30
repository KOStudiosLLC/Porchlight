#!/usr/bin/env python3
"""A still icon rises once per landing, stands, and comes down when left; quiet while anything else moves; one switch turns it off."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
root = Path(__file__).resolve().parents[2]; src = root / 'romsel_dsimenutheme/arm9/source'
head = (src / 'graphics/navTileLift.h').read_text(); gfx = (src / 'graphics/graphics.cpp').read_text()
test = r'''
#include "lift.h"
#include <cstdio>
#include <vector>
static int fails; 
#define CHECK(c) do { if (!(c)) { ++fails; std::printf("FAIL %d %s\n", __LINE__, #c); } } while (0)
struct In { int page = 0, slot = 5; bool still = true, there = true, busy = false, away = false; };
static std::vector<int> run(NavTileLift &l, const In &i, int n, int slot = -1) {
    std::vector<int> h; if (slot < 0) slot = i.slot; int last = l.height(slot);
    for (int k = 0; k < n; ++k) { const bool c = l.tick(i.page, i.slot, i.still, i.there, i.busy, i.away); const int now = l.height(slot); if (now != last) CHECK(c); last = now; h.push_back(now); }
    return h;
}
static int starts(const std::vector<int> &h) { int n = 0, was = 0; for (int x : h) { if (x && !was) ++n; was = x; } return n; }
int main() {
    { NavTileLift l; In i; auto h = run(l, i, 4000); int top = 0; for (int x : h) if (x > top) top = x;       // once, a little over, then still for good
      CHECK(starts(h) == 1 && top == 3 && h.back() == 2); for (size_t k = 40; k < h.size(); ++k) CHECK(h[k] == 2);
      i.busy = true; auto b = run(l, i, 300); i.busy = false; auto a = run(l, i, 300); for (int x : b) CHECK(x == 2); for (int x : a) CHECK(x == 2); }   // a dialog or preview over it moves nothing
    { NavTileLift l; In i; i.there = false; for (int x : run(l, i, 200)) CHECK(x == 0); i.there = true; CHECK(run(l, i, 40).back() == 2); }     // not before the row rests
    { NavTileLift l; In i; run(l, i, 40); i.slot = 6; i.there = false; auto h = run(l, i, 10, 5); CHECK(h[0] == 1 && h.back() == 0 && starts(h) == 1); CHECK(l.height(6) == 0); i.there = true; CHECK(run(l, i, 40).back() == 2); }
    { NavTileLift l; In i; i.busy = true; run(l, i, 20); i.busy = false; CHECK(run(l, i, 40).back() == 2); }                                      // a short wait is waited out
    { NavTileLift l; In i; i.busy = true; run(l, i, 200); i.busy = false; for (int x : run(l, i, 400)) CHECK(x == 0); }                          // a long one: flat for this landing, never late
    { NavTileLift l; In i; i.still = false; for (int x : run(l, i, 200)) CHECK(x == 0); }                                                       // folder, settings, own animation
    { NavTileLift l; In i; run(l, i, 40); i.away = true; for (int x : run(l, i, 60)) CHECK(x == 0); i.away = false; CHECK(starts(run(l, i, 100)) <= 1); }
    { NavTileLift l; In i; run(l, i, 40); i.page = 1; CHECK(run(l, i, 1)[0] == 0); CHECK(run(l, i, 40).back() == 2); }                           // a new page: flat at once, one landing
    { NavTileLift l; In i; for (int s = 0; s < 40; ++s) { i.slot = s; i.there = false; auto h = run(l, i, 6); CHECK(starts(h) == 0); } }        // running through the row lifts nothing
    return fails != 0;
}
'''
def build(h, d):
    (d / 'lift.h').write_text(h); (d / 't.cpp').write_text(test)
    subprocess.run(['c++', '-std=c++17', '-Wall', '-Werror', '-o', str(d / 't'), str(d / 't.cpp')], check=True)
    r = subprocess.run([str(d / 't')], capture_output=True, text=True); return r.returncode, r.stdout
with tempfile.TemporaryDirectory() as t:
    t = Path(t); rc, out = build(head, t)
    if rc: sys.exit('nav_tile_lift_test: FAIL\n' + out)
    for name, a, b in (('rises again and again', 'open = false; age = 0;', 'age = 0;'), ('lifts while the row moves', 'if (!open || !there)', 'if (!open)'),
                       ('rises late', 'if (++waited > Patience) open = false;', ''), ('lifts while busy', 'if (busy)', 'if (false)'),
                       ('a new page keeps it up', 'nowPage != page || away', 'away')):
        assert head.count(a) == 1, name
        m = head.replace(a, b)
        if name == 'rises again and again': m = m.replace('if (age < 9)', 'if (age > 60) { age = -1; open = true; } else if (true)')
        if build(m, t)[0] == 0: sys.exit('nav_tile_lift_test: FAIL: control not caught: ' + name)
# the menu's side: one switch around every use, and no card work in it
uses = [m.start() for m in re.finditer(r'\btileLift', gfx)]
assert len(uses) >= 3, 'graphics.cpp does not use the lift'
on = [bool(re.findall(r'#(?:if NAV_STILL_ICON_LIFT|endif // NAV_STILL_ICON_LIFT)', gfx[:u])) and re.findall(r'#(?:if NAV_STILL_ICON_LIFT|endif // NAV_STILL_ICON_LIFT)', gfx[:u])[-1].startswith('#if') for u in uses]
assert all(on), 'a use of the lift outside its switch'
assert len(re.findall(r'^#define NAV_STILL_ICON_LIFT [01]$', head, re.M)) == 1
print('PASS nav_tile_lift_test: one rise per landing, stands, quiet while anything else moves, off by one switch; 5 controls caught')
