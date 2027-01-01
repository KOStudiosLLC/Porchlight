#!/usr/bin/env python3
"""The files that start the console from the card are no games: hidden at the top of the card, listed anywhere else and with "show hidden files"."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, tempfile
root = Path(__file__).resolve().parents[2]
code = r'''
#include "navListing.h"
#include <cassert>
int main() {
	using NavListing::startsTheCard;
	for (const char *top : {"own:", "own:/", "none:/"}) assert(!startsTheCard(top, "title", true, false) && !startsTheCard(top, "Title", true, false) && startsTheCard(top, "boot.nds", false, false));   // a folder of the person's
	for (const char *top : {"sd:", "sd:/", "fat:/"}) {
		assert(startsTheCard(top, "BOOT.NDS", false, false)); assert(startsTheCard(top, "boot.nds", false, false));
		assert(startsTheCard(top, "ntrboot.nds", false, false)); assert(startsTheCard(top, "title", true, false));
		assert(startsTheCard(top, "launcher.nds", false, false)); assert(startsTheCard(top, "UNLAUNCH.DSI", false, false)); assert(!startsTheCard(top, "UNLAUNCH.DSI", false, true));
		assert(startsTheCard(top, "Porchlight.nds", false, false)); assert(!startsTheCard(top, "Porchlight.nds", true, false));
		assert(!startsTheCard(top, "BOOT.NDS", false, true)); assert(!startsTheCard(top, "title", true, true));
		assert(!startsTheCard(top, "title", false, false)); assert(!startsTheCard(top, "boot.nds", true, false));
		assert(!startsTheCard(top, "Boot Camp.nds", false, false)); assert(!startsTheCard(top, "roms", true, false));
	}
	for (const char *deep : {"sd:/roms", "sd:/roms/", "sd:/title", "fat:/homebrew/x", "", "recent"})
		assert(!startsTheCard(deep, "BOOT.NDS", false, false) && !startsTheCard(deep, "LAUNCHER.nds", false, false) && !startsTheCard(deep, "title", true, false));
}
'''
with tempfile.TemporaryDirectory() as t:
    (Path(t) / 't.cpp').write_text(code)
    subprocess.run(['c++', '-std=c++20', '-Wall', '-I', str(root / 'romsel_dsimenutheme/arm9/source'), '-I', str(root / 'romsel_dsimenutheme/arm9/include'), '-o', t + '/t', t + '/t.cpp'], check=True)
    for f in ('sd:/title/00030004/4b51394a', 'sd:/title/00030017', 'fat:/title/0003000f', 'own:/title/Title Fight.nds', 'own:/title/00030004x', 'own:/title/saves'): (Path(t) / f).mkdir(parents=True)
    subprocess.run([t + '/t'], cwd=t, check=True)
s = (root / 'romsel_dsimenutheme/arm9/source/fileBrowse.cpp').read_text()
assert s.count('NavListing::startsTheCard(') == 3, 'the scan, the scan ahead and a changed row all ask'
print('PASS card files')
