#!/usr/bin/env python3
"""The system font's glyph lint: every glyph of both weights held to the rules
glyphs.txt and glyphs-bold.txt state.

    python3 tools/host-tests/system_font_lint_test.py

Reads tools/system-font/glyphs.txt and glyphs-bold.txt through sysfont.py - the
same code that writes the table the console draws from - and checks:

  in sync   romsel_dsimenutheme/arm9/source/graphics/navSystemFontData.h is exactly
            what the two sources generate (nobody hand-edited the table)

  THE REGULAR WEIGHT
  stems     every stroke of every glyph is one pixel wide: no 2 x 2 block of ink
            anywhere (a two-pixel stem, a doubled bar or a blob always makes one)
  dots      no isolated pixel except the dots a letter is drawn with - i j ! ? . :
            and the like, and the dots an accent brings (the two of a diaeresis,
            the one of a dot above); counted per glyph, so a stray pixel anywhere,
            or a missing dot, fails it
  heights   capitals and digits exactly rows -8..0; x-height letters -6..0;
            ascenders -8..0; descenders to +2 - Latin, Cyrillic and Greek alike;
            the accents of lower case on rows -10..-8 over a clear row, those of
            capitals on -11..-9; nothing beyond -11..+2, so no glyph can leave
            the 20-row control bar
  family    the button marks (navButtonMarks.h) and the SELECT keycap's letters
            (fontHandler.cpp) are one-pixel strokes too: the same family (the
            arrow D-pads' one solid arm, the pressed one, excepted)

  THE BOLD WEIGHT (a theme whose own lettering is bold, Persona 5)
  stems     every vertical stroke exactly two pixels: no one-pixel run of three
            rows or more with nothing beside it, no ink three wide and four tall
  bars      every horizontal bar one pixel: no ink five wide and two tall
  dots      no lone pixel at all: the i's dot and a diaeresis's are two wide
  grid      every letter and digit on exactly the rows its regular form takes -
            the same capitals, x-height, ascenders, descenders and baseline - and
            every glyph with exactly as many counters as its regular form (a
            doubled stroke that closes the eye of an e fails it); the accents on
            the regular weight's rows
  same set  both weights carry exactly the same characters

  coverage  every letter the menu's European languages write - Latin, Cyrillic,
            Greek - every character of the menu's English strings (language.inl)
            and of every string the Latin, Cyrillic and Greek translations under
            nitrofiles/languages carry, is in the font

Then negative controls, each a real defect that must be caught: in the regular
weight a two-pixel stem, a stray pixel, a letter a row off the x-height, a capital
a row too tall, an i whose dot joins its stem; in the bold a one-pixel stem, a
stem three wide, a bar two rows thick, a stray pixel, a letter a row off the
regular's grid, an o whose counter is cut in two, a character only one weight
carries; a hand-edited table; and the footer the owner saw on 2026-09-22 (the
real v59m capture of "Menu", "Details" and "Browse"), which must fail the
regular stem rule.

Standard library only; needs no ../ds and no .git.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import re
import sys
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True    # no __pycache__ beside glyphs.txt
sys.path.insert(0, str(ROOT / 'tools/system-font'))
import sysfont  # noqa: E402

GFX = ROOT / 'romsel_dsimenutheme/arm9/source/graphics'

# The rows every drawn letter of a class stands on, relative to the baseline.
# Q hangs its tail below and is checked apart; j is an ascender and a descender.
CLASSES = [
    ('capitals and digits', 'ABCDEFGHIJKLMNOPRSTUVWXYZ0123456789'
                            'АБВГЕЖЗИКЛМНОПРСТУФХЧШЪЫЬЭЮЯЄІҒҮҰҺӘӨ'
                            'ΑΒΓΔΕΖΗΘΙΚΛΜΝΞΟΠΡΣΤΥΦΧΨΩ', -8, 0),
    ('capitals with a tail below', 'ДЦЩҚҢ', -8, 1),
    ('Ґ, its arm above the capitals', 'Ґ', -9, 0),
    ('x-height letters', 'acemnorsuvwxzıæœø'
                         'авгежзиклмнопстхчшъыьэюяєғәө'
                         'αεικνοπστυω', -6, 0),
    ('x-height letters with a tail below', 'дцщқң', -6, 1),
    ('ґ, its arm above the x-height', 'ґ', -7, 0),
    ('ascenders', 'bdfhkltßłŀбіһδθλ', -8, 0),
    ('descenders', 'gpqyруүұγημρςχ', -6, 2),
    ('ascending descenders', 'jβζξφψф', -8, 2),
    ('a Q with its tail', 'Q', -8, 1),
]

# The D-pad marks that say WHICH arm (up, down, left, right, up-down, left-right)
# fill that arm solid on purpose - a pressed arm - so they are the one place the
# family is not all outline. The A, B, X, Y rings, the L and R tabs, the plain
# D-pad and the SELECT keycap are all one-pixel strokes.
SOLID_ARM_MARKS = {'0XE079', '0XE07A', '0XE07B', '0XE07C', '0XE07D', '0XE07E'}

# Isolated pixels each drawn glyph of the regular weight is designed with.
# Everything else has none. An alias counts its target's.
DOTS = {'i': 1, 'j': 1, '!': 1, '?': 1, '.': 1, ':': 2, ';': 1, '¡': 1, '¿': 1, '·': 1,
        '…': 3, '÷': 2, 'ŀ': 1, 'Ŀ': 1}
MARK_DOTS = {'diaeresis': 2, 'dot': 1, 'dialytikatonos': 1}

# The letters of the menu's European languages (nitrofiles/languages: ca cs da de
# es fi fr gl hu it nl no pl pt pt-BR ro sv tr val; bg kk ru uk; el).
EUROPEAN = ('ÀÁÂÃÄÅÆÇÈÉÊËÌÍÎÏÑÒÓÔÕÖØÙÚÛÜÝßàáâãäåæçèéêëìíîïñòóôõöøùúûüýÿ'
            'ĂăĄąĆćČčĎďĘęĚěĞğİıŁłŃńŇňŐőŒœŘřŚśŞşŠšŢţŤťŮůŰűŸŹźŻżŽžȘșȚț·ŀĿªº«»¡¿')
CYRILLIC = ('АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдеёжзийклмнопрстуфхцчшщъыьэюя'
            'ЄІЇҐєіїґЎў'                 # Ukrainian, Belarusian
            'ӘҒҚҢӨҰҮҺәғқңөұүһ')           # Kazakh
GREEK = ('ΑΒΓΔΕΖΗΘΙΚΛΜΝΞΟΠΡΣΤΥΦΧΨΩαβγδεζηθικλμνξοπρσςτυφχψω'
         'ΆΈΉΊΌΎΏΪΫάέήίόύώϊϋΐΰ')
LANGUAGES = ['ca', 'cs', 'da', 'de', 'en', 'es', 'fi', 'fr', 'gl', 'hu', 'id', 'it', 'nl', 'no', 'pl',
             'pt', 'pt-BR', 'ro', 'sv', 'tr', 'val', 'bg', 'kk', 'ru', 'uk', 'el']
CONTROL_STRINGS = ['Menu', 'Details', 'Recent', 'Browse', 'Open', 'Back', 'Play', 'Prev', 'Next',
                   'Page 0123456789 / ', 'Turn', 'Zoom', 'Auto', 'Inspect', 'Choose']

# The footer the owner looked at: the real v59m capture's ink, row 176 down,
# ds/tester-fixtures/v59m-cinnamoroll-20260919-1121/menu/recent-games-1x.png.
OWNER_FOOTER = """
.................................................#####.............................................................###........................................................
...##.....##....................................#.....#.......######..........##.........#..#.....................#...#........######.........................................
...###...###...................................#.......#......#....##.........##............#.....................#...#........#....#.........................................
...###...###...###...#.###...#....#...........#..#...#..#.....#.....#...###...###..###...#..#...###.............###...###......#....#..#.#...###...#...#...#..###...###.......
...#.#...#.#..##.##..##..#...#...##...........#...#.#...#.....#.....##.##.##..##..#..##..#..#..#..##...........#.........#.....##.###..##...##.##..##..##..#.#..##.##.##......
...#.##.##.#..#...##.#...##..#...##...........#....#....#.....#.....##.#...##.##.....##..#..#..#...............#.........#.....######..#....#...##..#.###.##.#.....#...##.....
...#..#.#..#..#####..#...##..#...##...........#....#....#.....#.....#..#####..##...####..#..#...###............#.........#.....#....##.#....#....#..#.#.#.#...###..#####......
...#..###..#..#......#...##..#...##...........#....#....#.....#.....#..#......##..#...#..#..#.....##............###...###......#.....#.#....#....#..###.###.....##.#..........
...#..###..#..##..##.#...##..##..##............#.......#......##..###..##..##.##..#..##..#..#..#..##..............#####........##...##.#....##..##...##..##..#..##.##..##.....
...#...#...#...####..#...##...#####.............#.....#.......#####.....####...##.######.#..#..####...............#####........######..#.....####....##..#...####...####......
"""

failures = []


def fail(msg):
    failures.append(msg)


def blocks(rows, bw=2, bh=2):
    """Every bw x bh block of ink: (x, y) of its top left."""
    out = []
    for y in range(len(rows) - bh + 1):
        for x in range(len(rows[y]) - bw + 1):
            if all(rows[y + dy][x + dx] for dy in range(bh) for dx in range(bw)):
                out.append((x, y))
    return out


def isolated(rows):
    """Inked pixels with no ink among their eight neighbours."""
    h, w = len(rows), len(rows[0]) if rows else 0
    out = []
    for y in range(h):
        for x in range(w):
            if not rows[y][x]:
                continue
            if not any(0 <= y + dy < h and 0 <= x + dx < w and rows[y + dy][x + dx]
                       for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy):
                out.append((x, y))
    return out


def thin_run(rows):
    """The longest vertical run of ink one pixel wide - nothing either side of it
    on any of its rows: (rows, x, first row). A stem of the bold is two wide."""
    h, w = len(rows), len(rows[0]) if rows else 0
    best = (0, 0, 0)
    for x in range(w):
        run = 0
        for y in range(h):
            thin = rows[y][x] and not (x > 0 and rows[y][x - 1]) and not (x + 1 < w and rows[y][x + 1])
            run = run + 1 if thin else 0
            if run > best[0]:
                best = (run, x, y - run + 1)
    return best


def counters(rows):
    """How many enclosed counters a glyph has: clear regions the outside cannot reach."""
    h, w = len(rows), len(rows[0]) if rows else 0
    grid = [[0] * (w + 2)] + [[0] + list(r) + [0] for r in rows] + [[0] * (w + 2)]
    seen = set()

    def fill(x, y):
        stack = [(x, y)]
        seen.add((x, y))
        while stack:
            cx, cy = stack.pop()
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = cx + dx, cy + dy
                if 0 <= nx < w + 2 and 0 <= ny < h + 2 and not grid[ny][nx] and (nx, ny) not in seen:
                    seen.add((nx, ny))
                    stack.append((nx, ny))
    fill(0, 0)
    n = 0
    for y in range(h + 2):
        for x in range(w + 2):
            if not grid[y][x] and (x, y) not in seen:
                n += 1
                fill(x, y)
    return n


def ink_rows(g):
    rows = [g.top + y for y in range(g.h) if any(g.rows[y])]
    return (min(rows), max(rows)) if rows else (None, None)


def accents(glyphs, comps, name, code, g, found):
    """The composed letter's mark on the accent rows, over one clear row."""
    comp_of = {c: base for c, base, *_ in comps}
    if code not in comp_of:
        return
    top, bottom = ink_rows(g)
    btop, _ = ink_rows(glyphs[comp_of[code]])
    mark_rows = [g.top + y for y in range(g.h) if g.top + y < btop and any(g.rows[y])]
    if not mark_rows:
        return
    lo, hi = min(mark_rows), max(mark_rows)
    cap = btop <= -8
    allowed = (-11, -9) if cap else (-10, -8)
    if lo < allowed[0] or hi > allowed[1]:
        found.append(f'{name}: accent on rows {lo}..{hi}, accents on '
                     f'{"capitals" if cap else "lower case"} belong on {allowed[0]}..{allowed[1]}')
    if not cap and hi != btop - 2:
        found.append(f'{name}: no clear row between the accent (to row {hi}) and the letter (from {btop})')


def heights(name, ch, g, found):
    top, bottom = ink_rows(g)
    if top < -11 or bottom > 2:
        found.append(f'{name}: ink on rows {top}..{bottom}, outside -11..+2 (the control bar is 20 rows)')
    for what, chars, t, b in CLASSES:
        if ch in chars and (top, bottom) != (t, b):
            found.append(f'{name}: rows {top}..{bottom}, {what} are {t}..{b}')


def lint(glyphs, marks, comps, aliases, label=''):
    """Every rule of the REGULAR weight. Returns the failures it found."""
    found = []
    comp_of = {code: (base, name) for code, base, name, *_ in comps}
    alias_of = {code: target for code, target, _ in aliases}
    for code, g in sorted(glyphs.items()):
        ch = chr(code)
        name = f'{label}U+{code:04X} {ch!r}'
        if not g.h:
            continue
        for x, y in blocks(g.rows):
            found.append(f'{name}: a 2x2 block of ink at ({x},{g.top + y}) - a stroke two pixels wide')
            break
        expect = DOTS.get(chr(alias_of.get(code, code)), 0)
        if code in comp_of:
            base, mark = comp_of[code]
            expect = DOTS.get(chr(base), 0) + MARK_DOTS.get(mark, 0)
            if chr(base) == 'ı':
                expect = MARK_DOTS.get(mark, 0)
        got = len(isolated(g.rows))
        if got != expect:
            found.append(f'{name}: {got} isolated pixel(s), it is drawn with {expect}')
        heights(name, ch, g, found)
        accents(glyphs, comps, name, code, g, found)
    return found


def lint_bold(bold, regular, comps, label=''):
    """Every rule of the BOLD weight, against the regular weight's grid."""
    found = []
    if set(bold) != set(regular):
        only = ''.join(sorted(chr(c) for c in set(bold) ^ set(regular)))
        found.append(f'{label}the two weights carry different characters: {only}')
    for code, g in sorted(bold.items()):
        ch = chr(code)
        name = f'{label}bold U+{code:04X} {ch!r}'
        if not g.h or code not in regular:
            continue
        run, x, y = thin_run(g.rows)
        if run >= 3:
            found.append(f'{name}: a one-pixel stem, {run} rows at x {x} from row {g.top + y} - '
                         f'a bold stem is two pixels')
        for x, y in blocks(g.rows, 3, 4)[:1]:
            found.append(f'{name}: ink 3 wide and 4 tall at ({x},{g.top + y}) - a stem wider than two pixels')
        for x, y in blocks(g.rows, 5, 2)[:1]:
            found.append(f'{name}: ink 5 wide and 2 tall at ({x},{g.top + y}) - a bar two pixels thick')
        for x, y in isolated(g.rows)[:1]:
            found.append(f'{name}: a lone pixel at ({x},{g.top + y}) - the bold draws its dots two wide')
        r = regular[code]
        if unicodedata.category(ch)[0] in 'LN' and ink_rows(g) != ink_rows(r):
            found.append(f'{name}: rows {ink_rows(g)[0]}..{ink_rows(g)[1]}, its regular form stands on '
                         f'{ink_rows(r)[0]}..{ink_rows(r)[1]}')
        if counters(g.rows) != counters(r.rows):
            found.append(f'{name}: {counters(g.rows)} counter(s), its regular form has {counters(r.rows)}')
        heights(name, ch, g, found)
        accents(bold, comps, name, code, g, found)
    return found


def mark_family():
    """The marks and SELECT's letters: one-pixel strokes."""
    text = (GFX / 'navButtonMarks.h').read_text()
    table = re.findall(r'\{(0x[0-9A-F]{4}),\s*(\d+),\s*(\d+),\s*(\d+)\}', text)
    ink = [int(v, 16) for v in re.findall(r'0x([0-9A-F]{4})',
                                          text.split('navMarkInk[NAV_MARK_ROWS] = {')[1].split('};')[0])]
    if len(table) < 13 or not ink:
        fail('navButtonMarks.h: could not read the marks')
        return 0
    for code, w, h, row in table:
        w, h, row = int(w), int(h), int(row)
        if code.upper() in SOLID_ARM_MARKS:
            continue
        rows = [[(ink[row + y] >> x) & 1 for x in range(w)] for y in range(h)]
        for x, y in blocks(rows):
            fail(f'button mark {code}: a 2x2 block of ink at ({x},{y})')
            break
    handler = (GFX / 'fontHandler.cpp').read_text()
    letters = re.search(r'letters\[6\]\[5\] = \{(.*?)\};', handler, re.S)
    if not letters:
        fail('fontHandler.cpp: could not find the SELECT keycap letters')
        return len(table)
    for n, rowset in enumerate(re.findall(r'\{([\d,]+)\}', letters.group(1))):
        rows = [[(int(v) >> (2 - x)) & 1 for x in range(3)] for v in rowset.split(',')]
        for x, y in blocks(rows):
            fail(f'SELECT keycap letter {n}: a 2x2 block of ink at ({x},{y})')
            break
    return len(table)


def scratch(text):
    path = Path(os.environ.get('TMPDIR', '/tmp')) / f'system-font-lint-{os.getpid()}.txt'
    path.write_text(text, encoding='utf-8')
    return path


def build_from(text):
    """A build of the regular weight from glyphs.txt text (for the negative controls)."""
    path = scratch(text)
    try:
        metrics, glyphs = sysfont.build(str(path))
        _, _, marks, comps, aliases = sysfont.parse(str(path))
        return glyphs, marks, comps, aliases
    finally:
        path.unlink()


def build_bold_from(text, regular_text):
    """A build of the bold weight from glyphs-bold.txt text, with the regular's
    aliases and compositions, as sysfont.build_all() builds it."""
    reg = scratch(regular_text)
    try:
        _, _, _, comps, aliases = sysfont.parse(str(reg))
    finally:
        reg.unlink()
    path = scratch(text)
    try:
        _, glyphs = sysfont.build(str(path), (aliases, comps))
        return glyphs, comps
    finally:
        path.unlink()


def mutate(text, glyph_header, old_rows, new_rows):
    block = glyph_header + '\n' + '\n'.join(old_rows) + '\n'
    if block not in text:
        raise SystemExit(f'FAIL the negative control cannot find {glyph_header!r} and its rows')
    return text.replace(block, glyph_header + '\n' + '\n'.join(new_rows) + '\n')


def main():
    text = Path(sysfont.SOURCE).read_text(encoding='utf-8')
    bold_text = Path(sysfont.BOLD_SOURCE).read_text(encoding='utf-8')
    try:
        weights = sysfont.build_all()
    except sysfont.FontError as e:
        print(f'FAIL the font does not build: {e}')
        return 1
    metrics, glyphs = weights['regular']
    _, bold = weights['bold']
    _, _, marks, comps, aliases = sysfont.parse()

    # in sync
    header = Path(sysfont.HEADER).read_text(encoding='utf-8')
    if header != sysfont.header_text():
        fail('navSystemFontData.h is not what glyphs.txt and glyphs-bold.txt generate - '
             'run tools/system-font/sysfont.py --write')

    for f in lint(glyphs, marks, comps, aliases):
        fail(f)
    for f in lint_bold(bold, glyphs, comps):
        fail(f)
    marks_checked = mark_family()

    for ch in EUROPEAN + CYRILLIC + GREEK + ''.join(CONTROL_STRINGS):
        if ord(ch) not in glyphs:
            fail(f'{ch!r} (U+{ord(ch):04X}) is not in the font')
    strings = 0
    english = (ROOT / 'romsel_dsimenutheme/arm9/source/language.inl').read_text(encoding='utf-8')
    for value in re.findall(r'STRING\(\s*\w+\s*,\s*"((?:[^"\\]|\\.)*)"\s*\)', english):
        strings += 1
        for ch in value:
            if ch not in '\\' and not 0xE000 <= ord(ch) <= 0xE0FF and ord(ch) not in glyphs:
                fail(f'English string "{value}": {ch!r} is not in the font')
    for lang in LANGUAGES:
        ini = ROOT / f'romsel_dsimenutheme/nitrofiles/languages/{lang}/language.ini'
        for line in ini.read_text(encoding='utf-8', errors='replace').splitlines():
            key, sep, value = line.partition('=')
            if not sep:
                continue
            strings += 1
            for ch in value.strip():
                # A control character draws nothing (el carries three stray tabs).
                if unicodedata.category(ch) == 'Cc':
                    continue
                if ch not in '\\' and not 0xE000 <= ord(ch) <= 0xE0FF and ord(ch) not in glyphs:
                    fail(f'{lang} {key.strip()}: {ch!r} (U+{ord(ch):04X}) is not in the font')

    # The metrics the header announces are the ones the glyphs keep.
    if metrics.get('cap') != 9 or metrics.get('xheight') != 7:
        fail(f'glyphs.txt metrics cap={metrics.get("cap")} xheight={metrics.get("xheight")}, the bars need 9 and 7')

    # Negative controls.
    missed = 0

    def control(name, hit):
        nonlocal missed
        print(f'negative control {name:52s} {"caught" if hit else "MISSED"}')
        missed += not hit

    def regular_caught(source):
        g, m, c, a = build_from(source)
        return bool(lint(g, m, c, a, 'control: '))

    def bold_caught(source):
        try:
            g, c = build_bold_from(source, text)
        except sysfont.FontError:
            return True
        return bool(lint_bold(g, glyphs, c, 'control: '))

    control('regular: a two-pixel stem (l drawn 2 wide)',
            regular_caught(mutate(text, 'glyph l -8', ['#'] * 9, ['##'] * 9)))
    control('regular: a stray pixel inside H',
            regular_caught(mutate(text, 'glyph H -8', ['#....#', '#....#'], ['#....#', '#.#..#'])))
    control('regular: x a row below the x-height',
            regular_caught(text.replace('glyph x -6\n', 'glyph x -5\n')))
    control('regular: T a row taller than the capitals',
            regular_caught(mutate(text, 'glyph T -8', ['#####'], ['#####', '..#..'])))
    control('regular: i with its dot joined to the stem',
            regular_caught(mutate(text, 'glyph i -8', ['#', '.'], ['#', '#'])))
    control('bold: a one-pixel stem (l drawn 1 wide)',
            bold_caught(mutate(bold_text, 'glyph l -8', ['##'] * 9, ['#'] * 9)))
    control('bold: a stem three wide (l drawn 3 wide)',
            bold_caught(mutate(bold_text, 'glyph l -8', ['##'] * 9, ['###'] * 9)))
    control('bold: a bar two rows thick (E\'s top)',
            bold_caught(mutate(bold_text, 'glyph E -8', ['######', '##....'], ['######', '######'])))
    control('bold: a stray pixel inside H',
            bold_caught(mutate(bold_text, 'glyph H -8', ['##...##', '##...##'], ['##...##', '##.#.##'])))
    control('bold: x a row off the regular\'s x-height',
            bold_caught(bold_text.replace('glyph x -6\n', 'glyph x -5\n')))
    control('bold: o with its counter cut in two',
            bold_caught(mutate(bold_text, 'glyph o -6', ['.####.', '##..##', '##..##'],
                               ['.####.', '##..##', '######'])))
    control('bold: a character only one weight carries',
            bold_caught(mutate(bold_text, 'glyph x -6',
                               ['##...##', '##...##', '.##.##.', '..###..', '.##.##.', '##...##', '##...##'],
                               []).replace('glyph x -6\n', '')))
    tampered = header.replace('0x', '0X', 1)
    control('a hand-edited table', tampered != sysfont.header_text())
    owner = [[1 if c == '#' else 0 for c in line] for line in OWNER_FOOTER.strip().split('\n')]
    control(f'the footer the owner saw (v59m capture, {len(blocks(owner))} two-pixel blocks)', bool(blocks(owner)))

    for f in failures:
        print('FAIL ' + f)
    if failures or missed:
        print(f'FAIL {len(failures)} failure(s), {missed} negative control(s) missed')
        return 1
    drawn = sum(1 for g in glyphs.values() if g.h)
    print(f'PASS system font lint: {len(glyphs)} characters in two weights - the regular every stroke one '
          f'pixel, the bold every stem two and every bar one, both on one grid (capitals -8..0, x-height '
          f'-6..0), no stray pixel; {drawn} glyphs each; {marks_checked} button marks and the SELECT keycap '
          f'one pixel; every character of {strings} English, Latin, Cyrillic and Greek strings covered; the '
          f'table in sync; 14 negative controls caught')
    return 0


if __name__ == '__main__':
    sys.exit(main())
