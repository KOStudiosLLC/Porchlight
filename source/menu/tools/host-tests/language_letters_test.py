#!/usr/bin/env python3
"""Every letter of every language stands in the menu's own two fonts, and the fonts are in the order the menu looks a letter up in (FontGraphic::getCharIndex halves).
Until 25 Dec 2026 eleven letters of Kazakh were in neither: "Қазақша" was "аза ша" with holes. Known gap: two vowel marks of Arabic (see KNOWN)."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import copy, sys
from pathlib import Path
import desk_gate  # noqa: F401  (one at a time on a Mac)
ROOT = Path(__file__).resolve().parents[2]; sys.path.insert(0, str(ROOT / 'tools/fonts'))
import kazakh_letters as K
KNOWN = {'ar': {'\u064D', '\u0651', '\u064F', '\u0650'}}   # the first two are drawn by the menu (navArabicMarks.h)
fonts = {n: K.Font(K.FONTS / f'{n}.nftr') for n in ('small', 'large')}
def gaps(fonts):
    out = {}
    for f in sorted(ROOT.glob('*/nitrofiles/languages/*/*.ini')):
        used = {c for l in f.read_text(encoding='utf-8', errors='replace').splitlines() if '=' in l and not l.startswith(';') for c in l.split('=', 1)[1] if ord(c) >= 32}
        for n, have in fonts.items():
            lost = {c for c in used if ord(c) not in have} - KNOWN.get(f.parent.name, set())
            if lost: out.setdefault((f.parent.name, n), set()).update(lost)
    return out
have = {n: set(f.of) for n, f in fonts.items()}
bad = [f'{l}, {n}: ' + ' '.join(f'{c} U+{ord(c):04X}' for c in sorted(s)) for (l, n), s in gaps(have).items()]
bad += [f'{n}: the letters are not in order' for n, f in fonts.items() if not f.ordered()]
bad += [f'{n}: read and written again it is another file' for n, f in fonts.items() if f.bytes() != f.data]
for n, f in fonts.items():   # the way the menu looks
    def index(c):
        a, b = 0, len(f.of) - 1
        while a <= b:
            m = (a + b) // 2
            if f.of[m] == c: return m
            if f.of[m] < c: a = m + 1
            else: b = m - 1
    bad += [f'{n}: {c} is not found' for c in (K.SMALL if n == 'small' else K.LARGE) if index(ord(c)) is None or not any(map(any, f.dots(index(ord(c)))))]
if bad: sys.exit('FAIL\n  ' + '\n  '.join(bad))
if ('kk', 'small') not in gaps({'small': have['small'] - {0x49B}}): sys.exit('FAIL: a font without қ was not caught')
print('PASS: every language has its letters in both fonts, and each is found; a font without one is caught')
