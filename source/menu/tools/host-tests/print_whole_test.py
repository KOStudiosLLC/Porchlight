#!/usr/bin/env python3
"""printWhole.c: the menu's printf family is the one without decimal points, so no text of the menu's programs may ask for one."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; ARM9 = ROOT / 'romsel_dsimenutheme/arm9'
NUMBER = r'(?:\d+|\*)?(?:\.(?:\d+|\*)?)?[lL]?[aefgAEFG]'
POINT = re.compile('%[-+#0]*' + NUMBER + '|%[-+ #0]*' + NUMBER + '(?![A-Za-z0-9])')      # "%.1fMB" is one, "50% free" is not
def texts(code):   # the string literals, comments left out
    code = re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|//[^\n]*|/\*.*?\*/', lambda m: m[0] if m[0][0] == '"' else ' ', code, flags=re.S)
    return re.findall(r'"((?:\\.|[^"\\\n])*)"', code)
def asks(code): return [t for t in texts(code) if POINT.search(t.replace('%%', ''))]
files = [p for d in (ARM9 / 'source', ARM9 / 'include', ARM9 / 'start-picture', *(ROOT / 'universal' / u for u in ('source', 'include', 'arm9', 'home_guest', 'wlan_diag'))) for p in sorted(d.rglob('*')) if p.suffix in ('.c', '.cpp', '.h', '.inl')]
assert len(files) > 300, 'the sources are not where they were'
CLOCK = {'%a %d %b %Y'}                                       # strftime's, no number of ours
bad = [(p.relative_to(ROOT), t) for p in files for t in asks(p.read_text(errors='replace')) if t not in CLOCK and 'strftime' not in t]
for p, t in bad: print('  %s: "%s"' % (p, t))
assert not bad, 'printWhole.c cannot print these'
assert asks('f("a %.2f b")') and asks('f("%g")') and asks('f("%5.1lf ms")') and asks('f("%.1fMB")') and asks('f("%.1fs")') and not asks('f("50% free")') and not asks('f("100%% fine") // %f') and not asks('f("%u %s %08lx")'); print(len(files), 'files, no decimal point asked for')
# The spaces newlib's own table has (libg.a, libc_a-categories.o), character for character.
space = re.search(r'int iswspace\(wint_t c\) \{\n\treturn (.*);', (ARM9 / 'source/printWhole.c').read_text())[1].replace('&&', ' and ').replace('||', ' or ')
SPACES = {*range(9, 14), 0x20, 0xA0, 0x1680, *range(0x2000, 0x200B), 0x2028, 0x2029, 0x202F, 0x205F, 0x3000}
assert {c for c in range(0x110000) if eval(space, {'c': c})} == SPACES; print(len(SPACES), 'spaces, as in newlib')
