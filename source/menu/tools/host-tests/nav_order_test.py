#!/usr/bin/env python3
"""The order the games stand in (navOrder.h, navSelectMenuItems.h): what a place offers, what is in force, a hand-made order put aside and back, and the list's last line."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, tempfile
root = Path(__file__).resolve().parents[2]; src = root / 'romsel_dsimenutheme/arm9/source'
code = r'''
#include "navOrder.h"
#include "navSelectMenuItems.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
using namespace NavOrder;
#define IS(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main() {
	const Here plain{}, mine{true, false, false}, aside{true, true, false}, all{false, false, true};
	IS(offered(plain).n == 3 && offered(mine).n == 4 && offered(aside).n == 4 && offered(all).n == 4);
	IS(offered(mine).by[0] == By::Mine && offered(plain).by[0] == By::Name && offered(all).by[3] == By::Type);
	for (int m = 0; m < 5; ++m) IS(inForce(mine, m) == By::Mine && inForce(aside, m) != By::Mine);
	IS(inForce(plain, 0) == By::Name && inForce(plain, 1) == By::Recent && inForce(plain, 2) == By::Played && inForce(plain, 3) == By::Name && inForce(plain, 4) == By::Name && inForce(all, 3) == By::Type);
	for (const Here &h : {plain, mine, aside, all, Here{true, false, true}}) for (int m = 0; m < 5; ++m) {   // whatever is in force is offered; round and back
		const Offer o = offered(h); const By from = inForce(h, m); By b = from; bool there = false;
		for (int i = 0; i < o.n; ++i) there |= o.by[i] == from;
		IS(there);
		for (int i = 0; i < o.n; ++i) { const By next = step(o, b, 1); IS(next != b && step(o, next, -1) == b); b = next; }
		IS(b == from);
		for (int i = 0; i < o.n; ++i) if (o.by[i] != By::Mine) { Here then = h; then.aside = h.mine; IS(inForce(then, method(o.by[i], m)) == o.by[i]); }   // what is chosen is in force
		if (h.mine) { Here back = h; back.aside = false; IS(method(By::Mine, m) == m && inForce(back, m) == By::Mine); }                                // the setting stays for the other folders
	}
	for (int c = 0; c < 128; ++c) {   // every console: the same lines in the same places, Sort behind them
		NavSelectMenu::Console k; k.kiosk = c & 1; k.dsiFeatures = c & 2; k.bothSdAndFlashcard = c & 4; k.flashcardFound = c & 8; k.regularDs = c & 16; k.slotGbaFlashcard = c & 32; k.gbar2 = c & 64;
		const auto without = NavSelectMenu::items(k); k.sorts = true; const auto with = NavSelectMenu::items(k);
		IS(with.count == without.count + 1 && with.op[without.count] == NavSelectMenu::Sort && !memcmp(with.op, without.op, without.count));
	}
	puts("nav_order_test: ok"); return 0;
}
'''
with tempfile.TemporaryDirectory() as t:
    p = Path(t); (p / 'a.cpp').write_text(code)
    subprocess.run(['clang++', '-std=c++17', '-Wall', '-Wextra', '-fsanitize=address,undefined', '-I', str(src), '-I', str(src.parent / 'include'), '-I', str(root / 'universal/include'), str(p / 'a.cpp'), '-o', str(p / 'a')], check=True)
    subprocess.run([str(p / 'a')], check=True)
