#!/usr/bin/env python3
"""A side of a cover without a scan gets no page: the sides there are (gameCoverSides), where the page opens and whether Y turns it (gameCoverInspect, NavReaderButtons)."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
cover, keys, over = ((SRC / f).read_text() for f in ('gameCover.cpp', 'navInput.h', 'gameOverview.cpp'))
NAMES = ROOT / 'romsel_dsimenutheme/arm9/include/navGameIdentity.h'
def part(text, start, end): i = text.index(start); return text[i:text.index(end, i) + len(end)]
def program(cover, keys):
    return '''#include "NAMES"
#include <cstdio>
#include <string>
#include <unistd.h>
#define CURPOS 0
static unsigned own; namespace GameCaseDrawn { static bool is(const char *id) { return *id == '~'; } static unsigned pictures(int) { return own; } static bool booklet(const char *) { return false; } }   // a program's own box
struct M { bool macroMode = false, secondaryDevice = false; } m; M &ms() { return m; }
#define COVER_STAYS
''' + part(keys, 'struct NavReaderMoves', '};') + part(keys, 'struct NavReaderButtons', '\n};') + part(cover, 'bool inspectable(', '\nbool flips = false;') + '''
static int opened = -1, y = 0;
static void inspect(const std::string &, bool back, int pages) {
    opened = back; NavReaderButtons r; r.reset(int(back), BEGIN, 0); r.sample(2048); y = r.target != int(back); r.sample(0); r.sample(1); if (r.target != (y ? !back : back)) y = 9;
}
''' .replace('BEGIN', re.search(r'navReaderInputBegin\(pages \? page : int\(back\), (.+?), bool\(low\)\)', cover)[1]) + part(cover, 'unsigned gameCoverSides(', '\n}\n') + part(cover, 'void gameCoverInspect(', '\n}') + '''
int main() {
    int bad = 0; const auto must = [&](const char *id, unsigned sides, bool towards, int side, int turns) {
        opened = -1; y = 0; const unsigned s = gameCoverSides(id); gameCoverInspect(id, towards, s);
        if (s != sides || opened != side || (side >= 0 && y != turns)) { ++bad; printf("  %s seen from the %s: sides %u, opened %d, Y %d\\n", id, towards ? "back" : "front", s, opened, y); }
    };
    for (const bool b : {false, true}) { must("BOTH", 3, b, b, 1); must("FRNT", 1, b, 0, 0); must("BACK", 2, b, 1, 0); must("NONE", 0, b, -1, 0); must("long name", 0, b, -1, 0);
        must("en/BOTH", 3, b, b, 1); must("en/FRNT", 3, b, b, 1); must("en/ENGL", 1, b, 0, 0); must("ENGL", 0, b, -1, 0);      // in English: a side that is not there in English is the one it was made with
        own = 3; must("~12345678", 3, b, b, 1); own = 1; must("~12345678", 1, b, 0, 0); own = 0; must("~12345678", 0, b, -1, 0); }
    puts(bad ? "FAIL" : "PASS: the page opens on a side that is there, and Y turns only what has two"); return bad;
}
'''
def run(cover=cover, keys=keys):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); at = d / 'sd:/_nds/TWiLightMenu/coverart'; at.mkdir(parents=True); (at.parent / 'en/coverart').mkdir(parents=True)
        for n in ('BOTH-front', 'BOTH-back', 'FRNT-front', 'BACK-back', '../en/coverart/FRNT-back', '../en/coverart/ENGL-front'): (at / (n + '.bin')).write_bytes(b'x')
        (d / 't.cpp').write_text(program(cover, keys).replace('NAMES', str(NAMES))); subprocess.run(['c++', '-std=c++20', '-w', str(d / 't.cpp'), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], cwd=d, capture_output=True, text=True)
r = run(); print(r.stdout, end=''); assert r.returncode == 0
for name, a, b in (('it opens on a side that is not there', 'inspect(id, flips ? back : sides == 2, 0)', 'inspect(id, back, 0)'), ('Y turns a cover with one side', 'pages || flips ? pages : -1', 'pages'), ('no scan at all and a page', 'if (!sides) return;', ''), ('only what there is in English', 'if (key == bare || access(path, F_OK) == 0) return;', 'return;')):
    assert cover.count(a) == 1, name; assert run(cover.replace(a, b)).returncode, name + ': not noticed'
assert 'scan.reads(); ++chunk) {' in cover and 'if (scan.reads()) {' in cover and 'bool reads() const { return file || own; }' in cover, "the page does not go on with a picture out of the program itself: it stays away"
assert 'else if (flips) printSmall(false, 20, 162' in cover, 'Flip is offered for one side'
assert 'cartridge || drawnBox || !sides ? 3 : 4' in over and '!drawnBox && sides > 0) {' in over, 'Inspect is offered without a scan'
print('four broken ones refused')
