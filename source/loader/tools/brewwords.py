#!/usr/bin/env python3
"""brewwords.py <the menu's source> : the words a homebrew game's start and its hold show, with the letters they need, as C headers.

The words stand here and nowhere else. They are laid out here too: each line is its place and the numbers of its glyphs, so the console only puts dots.
  retail/arm9/include/brewPageWords.h            the page at a game's start (arm9/source/brewPage.c)
  retail/bootloaderi3/resident/say9Words.h       the message while a program is held (resident/say9.c)
Fonts as in the menu's dialogs: its large one for a title, its small one for the text, its system font and its button marks for the hints."""
import re, struct, sys
from pathlib import Path
import numpy as np

PAGES = [                                           # in the order of BSV_ASK_* (home_brewsave.h)
    ('ASK_BESIDE', 'Another save was found',
     ["You're using your own progress.", 'If you switch, yours is kept', 'in a file ending in .old.'], [('A', 'Keep mine'), ('X', 'Switch')]),
    ('ASK_EMPTY', "This save can't be used",
     ['The save next to the game', 'is empty or damaged.', 'You keep your own progress.'], [('A', 'OK')]),
    ('ASK_NONE', "Saving won't work this time",
     ['You can play, but your progress', 'will be lost when you quit.'], [('A', 'OK')]),
]
SAYS = [                                            # BREW_SAY_* (home_brew.h), from 1 on; four lines at most, '': a gap
    ['The SD card was changed, so Home', "can't open.", '', 'You can keep playing, but your', 'progress may not be saved.'],
    ["This game's progress can't be saved."],
    ["Your progress couldn't be saved."],
    ["The SD card isn't working, so Home", "can't open.", '', 'You can keep playing, but your', 'progress may not be saved.'],
]
TITLE, TEXT, STEP, HINTS, GAP = 40, 68, 17, 155, 20         # rows of the page: the title's box, the text's first box, from line to line; the hints' middle; columns between two hints
SAY_STEP, SAY_GAP = 20, 8                           # and from line to line of the message; a gap
WIDE, HIGH = 256, 192
ROUND = 20                                          # a pen counts for an answer so far around its words; two answers share what is between them


class Nftr:
    """a font of the menu: glyphs of two bits a dot, the first one on top"""
    def __init__(self, path):
        self.d = d = path.read_bytes()
        self.map, at = {}, 0x10
        while at < len(d):
            kind, size = d[at:at + 4], struct.unpack_from('<I', d, at + 4)[0]
            if kind == b'PLGC':
                self.w, self.h, self.size = struct.unpack_from('<BBH', d, at + 8)
                self.glyphs = at + 16
            elif kind == b'HDWC':
                self.widths = at + 16
            elif kind == b'PAMC':
                first, last, way = struct.unpack_from('<HHI', d, at + 8)
                p = at + 0x14
                if way == 0:
                    self.map.update((c, struct.unpack_from('<H', d, p)[0] + c - first) for c in range(first, last + 1))
                elif way == 1:
                    self.map.update((c, struct.unpack_from('<H', d, p + 2 * (c - first))[0]) for c in range(first, last + 1))
                else:
                    self.map.update(struct.unpack_from('<HH', d, p + 2 + 4 * i) for i in range(struct.unpack_from('<H', d, p)[0]))
            at += size

    def line(self, text):
        """[(name of the glyph, its dots, how far to the next)]"""
        out = []
        for c in text:
            n = self.map[ord(c)]
            left, _, step = self.d[self.widths + 3 * n:self.widths + 3 * n + 3]
            raw = self.d[self.glyphs + n * self.size:][:self.size]
            dots = np.array([raw[i >> 2] >> (3 - (i & 3)) * 2 & 3 for i in range(self.w * self.h)], np.uint8).reshape(self.h, self.w)
            out.append((c, np.pad(dots, ((0, 0), (left, 0))), step))
        return out


class System:
    """the menu's system font and button marks: one bit a dot"""
    CAP = 12                                        # the baseline's row in the box: the capitals' middle, 8, is the marks' too

    def __init__(self, graphics):
        def table(name, file):
            body = re.search(r'static const \w+ ' + name + r'\[[^=;]*=\s*\{(.*?)\};', (graphics / file).read_text(), re.S).group(1)
            return [int(x, 0) for x in re.findall(r'0x[0-9A-Fa-f]+|\b\d+\b', re.sub(r'//.*', '', body))]
        self.code, self.metric, self.at, self.bits = (table('navSysFont' + n, 'navSystemFontData.h') for n in ('Code', 'Metric', 'Offset', 'Bits'))
        self.marks = table('navMarkInk', 'navButtonMarks.h')

    def line(self, text):
        out = []
        for i, c in enumerate(text):
            m, box = self.metric[self.code.index(ord(c))], np.zeros((16, 16), np.uint8)
            w, h, top, at = m & 15, m >> 4 & 15, self.CAP + (m >> 8 & 15) - 11, self.at[self.code.index(ord(c))]
            for k in range(w * h):
                box[top + k // w, k % w] = 3 * (self.bits[at + k >> 3] >> (at + k & 7) & 1)
            step = w + 1 if w else 4                # two straight stems side by side get a column more (navSystemFont.h)
            if m >> 13 & 1 and i + 1 < len(text) and self.metric[self.code.index(ord(text[i + 1]))] >> 12 & 1:
                step += 1
            out.append((c + '|' * (step - w - 1 if w else 0), box, step))
        return out

    def mark(self, key):
        box, first = np.zeros((16, 16), np.uint8), 'ABXY'.index(key) * 11
        for y in range(11):
            for x in range(11):
                box[3 + y, x] = 3 * (self.marks[first + y] >> x & 1)
        return [('(%s)' % key, box, 11), ('space of 5', np.zeros((16, 16), np.uint8), 5)]


def ink(line):
    """the first column with a dot and the one behind the last"""
    at, on = 0, []
    for _, dots, step in line:
        on += [at + x for x in np.flatnonzero(dots.any(0))]
        at += step
    return min(on), max(on) + 1


class Header:
    """glyphs, each once, and lines that name them. A glyph is one word: where its dots begin (bytes), 12 bits; then 4 each: columns, rows, first row, first column,
    and how far to the next. Its dots: row by row, two bits each, the lowest first."""
    END = 255

    def __init__(self, name):
        self.name, self.number, self.glyphs, self.dots, self.lines, self.boxes = name, {}, [], bytearray(), [], []

    def glyph(self, font, name, dots, step):
        if (font, name) not in self.number:
            rows, cols = np.flatnonzero(dots.any(1)), np.flatnonzero(dots.any(0))
            top, left, box = (rows[0], cols[0], dots[rows[0]:rows[-1] + 1, cols[0]:cols[-1] + 1]) if len(rows) else (0, 0, dots[:0, :0])
            fields = (box.shape[1], box.shape[0], top, left, step)
            assert len(self.dots) < 4096 and all(0 <= f < 16 for f in fields), (font, name, fields)
            self.number[font, name] = len(self.glyphs)
            self.glyphs.append((len(self.dots) | sum(int(f) << 12 + 4 * i for i, f in enumerate(fields)), font, name))
            flat = list(box.flat) + [0] * 3
            self.dots += bytes(flat[i] | flat[i + 1] << 2 | flat[i + 2] << 4 | flat[i + 3] << 6 for i in range(0, box.size, 4))
        return self.number[font, name]

    def put(self, font, line, x, y, said):
        first, last = ink(line)
        assert x + first >= 8 and x + last <= WIDE - 8, 'too wide: ' + said
        numbers = [self.glyph(font, *g) for g in line]
        assert len(self.glyphs) < self.END
        self.lines[-1][1].append(([x, y] + numbers + [self.END], said))

    def middle(self, font, line, y, said):
        first, last = ink(line)
        self.put(font, line, (WIDE - (last - first)) // 2 - first, y, said)

    def write(self, path, about):
        out = ['/* Generated by tools/brewwords.py from the menu\'s fonts: do not change it here. %s */' % about, '#pragma once', '#include <stdint.h>',
               '/* where its dots begin, 12 bits; then 4 each: columns, rows, first row, first column, how far to the next */', 'static const uint32_t %sGlyph[%d] = {' % (self.name, len(self.glyphs))]
        out += ['    ' + ' '.join('0x%08X,' % g[0] for g in self.glyphs[i:i + 12]) for i in range(0, len(self.glyphs), 12)] + ['};']
        out += ['/* two bits a dot, the lowest first, row by row */', 'static const uint8_t %sDots[%d] = {' % (self.name, len(self.dots))]
        out += ['    ' + ' '.join('0x%02X,' % b for b in self.dots[i:i + 32]) for i in range(0, len(self.dots), 32)] + ['};']
        out += ['/* lines: column, row, glyphs, %d; behind the last one %d once more */' % (self.END, self.END)]
        for name, lines in self.lines:
            out += ['static const uint8_t %s[] = {' % name]
            out += ['    %s  /* %s */' % (' '.join('%d,' % b for b in numbers), said) for numbers, said in lines] + ['    %d' % self.END, '};']
        if self.boxes:
            out += ['/* where a pen means an answer, page by page: first column, last column, first row, last row; none: 1, 0 */', 'static const uint8_t %sTouch[%d][2][4] = {' % (self.name, len(self.boxes))]
            out += ['    {%s},' % ', '.join('{%d, %d, %d, %d}' % b for b in (boxes + [(1, 0, 1, 0)])[:2]) for boxes in self.boxes] + ['};']
        path.write_text('\n'.join(out) + '\n')
        print('%s: %d glyphs, %d bytes of dots, %d bytes in all' % (path.name, len(self.glyphs), len(self.dots), 4 * len(self.glyphs) + len(self.dots) + sum(len(n) for _, l in self.lines for n, _ in l) + len(self.lines) + 8 * len(self.boxes)))


def main():
    menu, here = Path(sys.argv[1]), Path(__file__).resolve().parents[1]
    fonts = menu / '7zfile/_nds/TWiLightMenu/extras/fonts/Default'
    small, large = Nftr(fonts / 'small.nftr'), Nftr(fonts / 'large.nftr')
    system = System(menu / 'romsel_dsimenutheme/arm9/source/graphics')

    page = Header('page')
    for name, title, text, hints in PAGES:
        page.lines.append((name, []))
        down = (3 - len(text)) * STEP // 2          # a shorter one stands lower: the middle of the screen stays its middle
        page.middle('large', large.line(title), TITLE + down, title)
        for i, t in enumerate(text):
            page.middle('small', small.line(t), TEXT + down + i * STEP, t)
        lines = [system.mark(key) + system.line(word) for key, word in hints]
        x = (WIDE - sum(ink(l)[1] for l in lines) - GAP * (len(lines) - 1)) // 2
        page.boxes.append([])
        for i, ((key, word), l) in enumerate(zip(hints, lines)):
            page.put('system', l, x, HINTS - 8, '(%s) %s' % (key, word))
            left, right = (GAP // 2 if i else ROUND), (GAP // 2 if i + 1 < len(lines) else ROUND)
            page.boxes[-1].append((max(x - left, 0), min(x + ink(l)[1] + right, WIDE) - 1, HINTS - 5 - ROUND, min(HINTS + 6 + ROUND, HIGH) - 1))
            x += ink(l)[1] + GAP
    page.write(here / 'retail/arm9/include/brewPageWords.h', 'The page at a homebrew game\'s start (arm9/source/brewPage.c).')

    say = Header('say')
    for n, text in enumerate(SAYS):
        say.lines.append(('say%d' % (n + 1), []))
        y = (HIGH - 16 - sum(SAY_STEP if t else SAY_GAP for t in text) + SAY_STEP) // 2
        for t in text:
            if t:
                say.middle('small', small.line(t), y, t)
            y += SAY_STEP if t else SAY_GAP
    say.write(here / 'retail/bootloaderi3/resident/say9Words.h', 'The message while a homebrew program is held (say9.c).')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main()
