#!/usr/bin/env python3
"""The case's picture that missed its blank by a little goes out by itself in Home (graphics/ThemeTextures.cpp, caseStageLate). The program's own code, asked
on every line of a refresh, for every place of the picture: what goes never meets the beam, and it goes where there is time; not before the last one has
stood for two refreshes, not over what is no case's, not once Home is leaving. The main loop goes on at once then, and only then. Wrong versions must be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import shutil
import subprocess
import tempfile
from pathlib import Path

SRC = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source'
theme, case, main, home = ((SRC / f).read_text() for f in ('graphics/ThemeTextures.cpp', 'gameCase.cpp', 'main.cpp', 'homeGuest/menuHome.cpp'))
i = theme.index('bool ThemeTextures::caseStageMayLate() {')
code = theme[i:theme.index('\n}\n', theme.index('bool ThemeTextures::caseStageLate() {', i)) + 3].replace('ThemeTextures::', '')
# Who asks: after the case's tick, for a picture this pass drew, and one that took longer than its refresh.
assert 'return drew && vblankCount != passVb && ThemeTextures::caseStageLate();' in case and case.count('casePictured = straight && !Sways::alone;') == 1
assert main.count('gameCaseWentLate(caseVb)') == 1 and 'if (waitFrame && !caseGone && !(' in main and main.index('caseVb = vblankCount') < main.index('gameCaseTick();\n		navBgOpsObjTicks')
# The word that the screens are the menu's comes from the blank that ran its handler, after it.
hook = home[home.index('extern "C" void hgVBlankHook(void)'):]
assert hook.index('vBlankHandler();') < hook.index('s_menuBlank = __hg_vblank_count;') < hook.index('visitTick();            // after') and home.count('s_menuBlank = ') == 1
assert 'return s_menuVBlank && !s_leaving && s_menuBlank == __hg_vblank_count;' in home
FIRST = r'''
#include <cstdint>
#include <cstdio>
#include <algorithm>
using u32 = uint32_t;
static bool _bgSubCommitPending, _caseStageHeld, stands, met, off; static int _bgSubCommitY0, last, REG_VCOUNT; static u32 vblankCount, _bgSubCommitVb; static double rows;
static int enterCriticalSection() { off = true; return 0; } static void leaveCriticalSection(int) { off = false; }
static bool homeBlankStands() { return off && stands; }
static void flushBgSubCommit() {
    double now = REG_VCOUNT >= 192 ? REG_VCOUNT - 192 : REG_VCOUNT + 71; now += 1.5;      // lines since the blank began; the line may be nearly over
    if (!off) met = true;                       // the blank's handler could come in between
    for (int y = _bgSubCommitY0; y < last; ++y) { now += 1 / rows; if (now > 71 + y) met = true; }
    _bgSubCommitPending = false; _bgSubCommitVb = vblankCount;
}
'''
LAST = r'''
int main() {
    int went = 0;
    for (int k = 0; k < 5; ++k) for (int y0 = 0; y0 < 170; y0 += 5) for (int line = 0; line < 263; ++line) for (int stood = 0; stood < 5; ++stood) for (int what = 0; what < 4; ++what) {
        rows = 4 + k * .5; _bgSubCommitY0 = y0; last = 172; REG_VCOUNT = line; vblankCount = 100; _bgSubCommitVb = 100 - stood;
        _bgSubCommitPending = what != 1; _caseStageHeld = what != 2; stands = what != 3; met = false;
        const bool gone = caseStageLate(); const int since = line >= 192 ? line - 192 : line + 71;
        const auto no = [&](const char *why) { printf("%s: line %d, first row %d, stood %d, case %d\n", why, line, y0, stood, what); return 1; };
        if (met) return no("it meets the beam");
        if (off) return no("interrupts stay off");
        if (gone && (what || stood < 2 || y0 < 20)) return no("it should have waited");
        if (gone && _bgSubCommitPending) return no("said to be gone, and is not");
        if (!gone && !what && stood >= 2 && y0 >= 20 && since < 71 + y0 - 12) return no("there was time");
        went += gone;
    }
    printf("%d went, none met the beam\n", went); return 0;
}
'''
cxx = shutil.which('c++') or shutil.which('g++') or shutil.which('clang++')
assert cxx, 'no compiler'


def run(text, name, folder):
    s, e = folder / (name + '.cpp'), folder / name
    s.write_text(FIRST + text + LAST)
    b = subprocess.run([cxx, '-std=c++17', '-O2', '-w', str(s), '-o', str(e)], capture_output=True, text=True)
    assert not b.returncode, b.stderr[:2000]
    return subprocess.run([str(e)], capture_output=True, text=True, timeout=120)


with tempfile.TemporaryDirectory(prefix='home-case-late-') as d:
    d = Path(d)
    r = run(code, 'right', d)
    print('as it is:', r.stdout.strip())
    assert r.returncode == 0
    for n, (what, a, b) in enumerate((
            ('no lines to spare', 'Spare = 8', 'Spare = 0'),
            ('the blank taken for the picture', 'line >= 192 ? line - 192 : line + 71', 'line'),
            ('after one refresh', '_bgSubCommitVb >= 2', '_bgSubCommitVb >= 1'),
            ('while Home leaves', ' && homeBlankStands()', ''),
            ('not the case', ' && _caseStageHeld', ''),
            ('interrupts on', 'const int irq = enterCriticalSection();', 'const int irq = 0;'),
            ('never', 'since + Spare < 71', 'since + Spare < 0'))):
        assert code.count(a) == 1, what
        r = run(code.replace(a, b), 'wrong%d' % n, d)
        print('%s:' % what, r.stdout.strip()[:120])
        assert r.returncode == 1, what + ' is not caught'
print('home_case_late_test: PASS')
