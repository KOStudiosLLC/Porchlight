#!/usr/bin/env python3
"""The menu's system font: read the glyph sources, build every glyph, write the C table.

    python3 tools/system-font/sysfont.py --write   regenerate navSystemFontData.h
    python3 tools/system-font/sysfont.py --check   exit 1 if the header is stale
    python3 tools/system-font/sysfont.py --show 'Menu Details' [--bold]

Two weights, one character set:
  glyphs.txt       the regular weight, and the aliases and compositions both use
  glyphs-bold.txt  the bold weight's own drawings and marks
Standard library only, so the repository's host tests can import it with
nothing installed. glyphs.txt explains the format and the metrics.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SOURCE = os.path.join(HERE, "glyphs.txt")
BOLD_SOURCE = os.path.join(HERE, "glyphs-bold.txt")
HEADER = os.path.join(ROOT, "romsel_dsimenutheme", "arm9", "source", "graphics",
                      "navSystemFontData.h")
WEIGHTS = ("regular", "bold")

# The packed metric word is 16 bits: width 4 | height 4 | top+TOP_BIAS 4 |
# straight left edge 1 | straight right edge 1 | 2 spare.
TOP_BIAS = 11
MAX_W, MAX_H = 15, 15
# A side is a straight stem when its edge column carries a vertical run of at
# least this many rows that reaches the glyph's first or last row: the stem of
# n, h, l, u, H, M. A round side (o, e, c, the bowl of d) is cut at both ends.
STEM_ROWS = 5


class FontError(Exception):
    pass


class Glyph:
    """One glyph as the console draws it: rows[y][x] in 0/1, `top` is the row of
    rows[0] relative to the baseline, the ink starts at the pen position."""

    def __init__(self, code, top, rows, source, straight=(False, False)):
        self.code = code
        self.top = top
        self.rows = rows
        self.source = source      # "drawn", "alias <c>", "composed <base>+<mark>", "space"
        self.straight = straight  # (left edge, right edge) is a straight stem

    @property
    def w(self):
        return len(self.rows[0]) if self.rows else 0

    @property
    def h(self):
        return len(self.rows)

    def ink(self, x, y):
        return 0 <= y < self.h and 0 <= x < self.w and self.rows[y][x] == 1

    def pixels(self):
        """(x, row) for every inked pixel, row relative to the baseline."""
        return [(x, self.top + y) for y in range(self.h) for x in range(self.w) if self.rows[y][x]]


def _char(token, where):
    if token.upper().startswith("U+") and len(token) > 2:
        return int(token[2:], 16)
    if len(token) != 1:
        raise FontError(f"{where}: '{token}' is not one character or U+XXXX")
    return ord(token)


def _rows(lines, where):
    width = len(lines[0])
    out = []
    for line in lines:
        if len(line) != width:
            raise FontError(f"{where}: rows are not all {width} wide ('{line}')")
        if set(line) - set(".#"):
            raise FontError(f"{where}: row '{line}' holds something other than '.' and '#'")
        out.append([1 if c == "#" else 0 for c in line])
    return out


def parse(path=SOURCE):
    """-> (metrics, drawn {code: (top, rows, line)}, marks {name: {parity: (side, anchor, rows)}},
    compositions [(code, base, mark, dx|None, dy|None, form|None, line)], aliases [(code, target, line)])."""
    metrics, drawn, marks, comps, aliases = {}, {}, {}, [], []
    name = os.path.basename(path)
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    i = 0
    while i < len(lines):
        line = lines[i].strip()
        where = f"{name}:{i + 1}"
        i += 1
        if not line or line.startswith("#"):
            continue
        words = line.split()
        kind = words[0]
        if kind == "metric":
            metrics[words[1]] = int(words[2])
            continue
        if kind == "alias":
            if len(words) != 3:
                raise FontError(f"{where}: alias needs <char> <glyph>")
            aliases.append((_char(words[1], where), _char(words[2], where), where))
            continue
        if kind == "compose":
            if len(words) < 4:
                raise FontError(f"{where}: compose needs <char> <base> <mark>")
            dx = dy = form = None
            for extra in words[4:]:
                if extra.startswith("dx="):
                    dx = int(extra[3:])
                elif extra.startswith("dy="):
                    dy = int(extra[3:])
                elif extra in ("form=odd", "form=even"):
                    form = extra[5:]
                else:
                    raise FontError(f"{where}: unknown option '{extra}'")
            comps.append((_char(words[1], where), _char(words[2], where), words[3], dx, dy, form, where))
            continue
        if kind not in ("glyph", "mark"):
            raise FontError(f"{where}: unknown line '{line}'")
        block = []
        while i < len(lines) and lines[i].strip():
            block.append(lines[i].strip())
            i += 1
        if kind == "glyph":
            code = _char(words[1], where)
            if code in drawn:
                raise FontError(f"{where}: U+{code:04X} drawn twice")
            if words[2] == "space":
                if block:
                    raise FontError(f"{where}: a space glyph has no rows")
                drawn[code] = (None, [], where)
                continue
            if not block:
                raise FontError(f"{where}: glyph with no rows")
            drawn[code] = (int(words[2]), _rows(block, where), where)
        else:
            mname, side = words[1], words[2]
            if side not in ("above", "below", "left"):
                raise FontError(f"{where}: a mark goes above, below or left, not '{side}'")
            rows = _rows(block, where)
            entry = marks.setdefault(mname, {})
            for opt in words[3:]:
                parity, _, anchor = opt.partition("=")
                if parity not in ("odd", "even") or not anchor:
                    raise FontError(f"{where}: '{opt}' is not odd=<a> or even=<a>")
                if parity in entry:
                    raise FontError(f"{where}: mark {mname} has two {parity} forms")
                entry[parity] = (side, anchor, rows)
    return metrics, drawn, marks, comps, aliases


def straight_side(rows, right):
    """Is this edge of the glyph a straight stem? See STEM_ROWS."""
    if not rows:
        return False
    col = len(rows[0]) - 1 if right else 0
    run = [r[col] for r in rows]
    y = 0
    while y < len(run):
        if not run[y]:
            y += 1
            continue
        start = y
        while y < len(run) and run[y]:
            y += 1
        if y - start >= STEM_ROWS and (start == 0 or y == len(run)):
            return True
    return False


def advance(glyphs, metrics, code, next_code):
    """Pen movement, as navSysCharAdvance() moves it: the width plus the tracking,
    one pixel more between two straight stems (n|u, i|l, H|i), a space's advance
    for a glyph with no ink. The button marks are not this file's; a mark is
    never a stem neighbour."""
    g = glyphs[code]
    if not g.w:
        return metrics.get("space", 4)
    adv = g.w + metrics.get("tracking", 1)
    n = glyphs.get(next_code) if next_code is not None else None
    if n is not None and n.w and g.straight[1] and n.straight[0]:
        adv += 1
    return adv


def _box(rows):
    """Trim to the ink: (first column, first row, trimmed rows). No ink -> None."""
    cols = [x for x in range(len(rows[0])) if any(r[x] for r in rows)]
    lines = [y for y in range(len(rows)) if any(rows[y])]
    if not cols:
        return None
    x0, x1, y0, y1 = cols[0], cols[-1], lines[0], lines[-1]
    return x0, y0, [r[x0:x1 + 1] for r in rows[y0:y1 + 1]]


def compose(base, mark_forms, name, dx, dy, where, form=None):
    """Put a mark on a base glyph. Returns (top, rows, how far the base moved right)."""
    parity = form or ("odd" if base.w % 2 else "even")
    if parity not in mark_forms:
        raise FontError(f"{where}: mark {name} has no {parity} form for a base {base.w} wide")
    side, anchor, mrows = mark_forms[parity]
    mw, mh = len(mrows[0]), len(mrows)
    if side == "left":
        # Before the letter at its top, one clear column away (the Greek tonos).
        if dx is None:
            dx = -(mw + 1)
        mtop = base.top
    else:
        if dx is None:
            centre = (base.w - 1) // 2
            if anchor == "c":
                dx = (base.w - mw) // 2
            elif anchor == "right":
                bottom = base.rows[-1]
                dx = max(x for x in range(base.w) if bottom[x])
            else:
                dx = centre - int(anchor)
        # Above: one clear row between the mark's last row and the base's first.
        mtop = base.top - 1 - mh if side == "above" else base.top + base.h
    mtop += dy or 0
    top = min(base.top, mtop)
    bottom = max(base.top + base.h, mtop + mh)
    left = min(0, dx)
    right = max(base.w, dx + mw)
    shift = -left
    grid = [[0] * (right - left) for _ in range(bottom - top)]
    for y, r in enumerate(base.rows):
        for x, v in enumerate(r):
            if v:
                grid[base.top + y - top][x - left] = 1
    for y, r in enumerate(mrows):
        for x, v in enumerate(r):
            if v:
                gy, gx = mtop + y - top, dx + x - left
                if grid[gy][gx]:
                    raise FontError(f"{where}: mark {name} lands on the base's own ink")
                grid[gy][gx] = 1
    return top, grid, shift


def build(path=SOURCE, shared=None):
    """-> (metrics, {code: Glyph}) - every glyph of one weight. `shared` is the
    (aliases, compositions) list the weight takes from glyphs.txt; its own file
    may add or override compositions."""
    metrics, drawn, marks, comps, aliases = parse(path)
    if shared is not None:
        s_aliases, s_comps = shared
        own = {c[0] for c in comps}
        comps = comps + [c for c in s_comps if c[0] not in own]
        own_alias = {a[0] for a in aliases}
        aliases = aliases + [a for a in s_aliases if a[0] not in own_alias]
    glyphs = {}
    for code, (top, rows, where) in drawn.items():
        if top is None:
            glyphs[code] = Glyph(code, 0, [], "space")
            continue
        box = _box(rows)
        if box is None:
            raise FontError(f"{where}: glyph U+{code:04X} has no ink")
        x0, y0, trimmed = box
        if x0 or y0 or len(trimmed[0]) != len(rows[0]) or len(trimmed) != len(rows):
            raise FontError(f"{where}: glyph U+{code:04X} ({chr(code)}) is not tight: "
                            f"draw it without blank rows or columns at its edges")
        glyphs[code] = Glyph(code, top, rows, "drawn",
                             (straight_side(rows, False), straight_side(rows, True)))
    glyphs[0x20] = Glyph(0x20, 0, [], "space")
    for code, target, where in aliases:
        if code in glyphs:
            raise FontError(f"{where}: U+{code:04X} ({chr(code)}) is both drawn and an alias")
        if target not in glyphs or glyphs[target].source != "drawn":
            raise FontError(f"{where}: alias target {chr(target)} is not a drawn glyph")
        t = glyphs[target]
        glyphs[code] = Glyph(code, t.top, t.rows, f"alias {chr(target)}", t.straight)
    for code, base_code, name, dx, dy, form, where in comps:
        if code in glyphs:
            raise FontError(f"{where}: U+{code:04X} ({chr(code)}) is both drawn and composed")
        if base_code not in glyphs or glyphs[base_code].source != "drawn":
            raise FontError(f"{where}: base {chr(base_code)} is not a drawn glyph")
        if name not in marks:
            raise FontError(f"{where}: no mark called {name}")
        base = glyphs[base_code]
        top, grid, left = compose(base, marks[name], name, dx, dy, where, form)
        # A composed letter spaces like its base, except on a side where the
        # mark reaches past the base's own edge.
        straight = (base.straight[0] and left == 0,
                    base.straight[1] and len(grid[0]) == left + base.w)
        glyphs[code] = Glyph(code, top, grid, f"composed {chr(base_code)}+{name}", straight)
    for g in glyphs.values():
        if g.w > MAX_W or g.h > MAX_H or not (-TOP_BIAS <= g.top <= 15 - TOP_BIAS):
            raise FontError(f"U+{g.code:04X} ({chr(g.code)}) does not fit the packed metric word")
    return metrics, glyphs


def build_all():
    """-> {weight: (metrics, glyphs)}; both weights carry exactly the same characters."""
    _, _, _, comps, aliases = parse(SOURCE)
    out = {"regular": build(SOURCE), "bold": build(BOLD_SOURCE, (aliases, comps))}
    reg, bold = set(out["regular"][1]), set(out["bold"][1])
    if reg != bold:
        missing = sorted(reg - bold)
        extra = sorted(bold - reg)
        raise FontError("the two weights carry different characters: bold lacks "
                        + "".join(chr(c) for c in missing[:40]) + (" ..." if len(missing) > 40 else "")
                        + (" and has extra " + "".join(chr(c) for c in extra[:40]) if extra else ""))
    for w in WEIGHTS:
        m = out[w][0]
        for k in ("cap", "xheight", "space"):
            if m.get(k) != out["regular"][0].get(k):
                raise FontError(f"the {w} weight's metric {k} is not the regular weight's")
    return out


def pack(weights):
    """-> (codes, {weight: metric words}, {weight: bit offsets}, bitstream bytes). Identical
    bitmaps - an alias, a letter both weights draw the same - are stored once."""
    codes = sorted(weights["regular"][1])
    words, offsets, bits, seen = {}, {}, [], {}
    for w in WEIGHTS:
        glyphs = weights[w][1]
        words[w], offsets[w] = [], []
        for code in codes:
            g = glyphs[code]
            words[w].append(g.w | (g.h << 4) | ((g.top + TOP_BIAS) << 8)
                            | (int(g.straight[0]) << 12) | (int(g.straight[1]) << 13))
            key = (g.w, tuple(tuple(r) for r in g.rows))
            if key not in seen:
                seen[key] = len(bits)
                for r in g.rows:
                    bits.extend(r)
            offsets[w].append(seen[key])
    if len(bits) >= 1 << 16:
        raise FontError("the bitstream outgrew a 16-bit offset")
    stream = bytearray((len(bits) + 7) // 8)
    for i, b in enumerate(bits):
        if b:
            stream[i >> 3] |= 1 << (i & 7)
    return codes, words, offsets, bytes(stream)


def header_text():
    weights = build_all()
    metrics = weights["regular"][0]
    codes, words, offsets, stream = pack(weights)
    allg = [g for w in WEIGHTS for g in weights[w][1].values() if g.h]
    above = -min(g.top for g in allg)
    below = max(g.top + g.h - 1 for g in allg)
    n = len(codes)
    table_bytes = 2 * n + 2 * 2 * n + 2 * 2 * n + len(stream)

    tt = "\t\t"

    def rows_of(vals, fmt, per, indent="\t"):
        out = []
        for i in range(0, len(vals), per):
            out.append(indent + ", ".join(fmt(v) for v in vals[i:i + per]) + ",")
        return "\n".join(out)

    return f"""#pragma once

#include <stdint.h>

// GENERATED - do not hand-edit. Source of truth: tools/system-font/glyphs.txt
// (the regular weight, and the aliases and compositions both weights use) and
// tools/system-font/glyphs-bold.txt (the bold weight), turned into this file by
// tools/system-font/sysfont.py --write, and checked against them by
// tools/host-tests/system_font_lint_test.py.
//
// The menu's system font, the face every control bar prints its words in:
// drawn by hand for this project at one ink level - every stroke one pixel
// wide in the regular weight, every stem two in the bold. The functions that
// read these tables are in navSystemFont.h.
//
// {n} characters in two weights, {table_bytes} bytes of tables.

#define NAV_SYSFONT_COUNT     {n}
#define NAV_SYSFONT_WEIGHTS   2    // 0 regular, 1 bold
#define NAV_SYSFONT_CAP       {metrics.get('cap', 9)}    // capitals: rows -{metrics.get('cap', 9) - 1}..0 from the baseline
#define NAV_SYSFONT_XHEIGHT   {metrics.get('xheight', 7)}
#define NAV_SYSFONT_SPACE     {metrics.get('space', 4)}    // the advance of a space
#define NAV_SYSFONT_TRACKING  {metrics.get('tracking', 1)}    // clear columns between two glyph boxes (+1 between two stems)
#define NAV_SYSFONT_ABOVE     {above}   // the highest ink, in rows above the baseline
#define NAV_SYSFONT_BELOW     {below}    // the lowest ink, in rows below it
#define NAV_SYSFONT_TOP_BIAS  {TOP_BIAS}

// Every character the font draws, ascending, for a binary search. Both weights
// carry exactly these.
static const uint16_t navSysFontCode[NAV_SYSFONT_COUNT] = {{
{rows_of(codes, lambda v: f"0x{v:04X}", 12)}
}};

// Per weight and glyph: width | height << 4 | (top + NAV_SYSFONT_TOP_BIAS) << 8 |
// straight left edge << 12 | straight right edge << 13. `top` is the glyph's
// first row relative to the baseline; the ink starts at the pen position and
// is exactly width x height (the tables are tight). A straight edge is a stem
// (n h l u H M ...); two stems side by side get one more clear column.
static const uint16_t navSysFontMetric[NAV_SYSFONT_WEIGHTS][NAV_SYSFONT_COUNT] = {{
	{{
{rows_of(words['regular'], lambda v: f"0x{v:04X}", 12, tt)}
	}},
	{{
{rows_of(words['bold'], lambda v: f"0x{v:04X}", 12, tt)}
	}},
}};

// Where each glyph's pixels start in navSysFontBits, in bits. A glyph's pixel
// (x, y) is bit offset + y * width + x, bit i being (byte i >> 3) >> (i & 7).
// Identical pictures (an alias, a letter both weights draw alike) share bits.
static const uint16_t navSysFontOffset[NAV_SYSFONT_WEIGHTS][NAV_SYSFONT_COUNT] = {{
	{{
{rows_of(offsets['regular'], lambda v: str(v), 12, tt)}
	}},
	{{
{rows_of(offsets['bold'], lambda v: str(v), 12, tt)}
	}},
}};

static const uint8_t navSysFontBits[{len(stream)}] = {{
{rows_of(list(stream), lambda v: f"0x{v:02X}", 16)}
}};
"""


def render(metrics, glyphs, text):
    """Lay a string out the way navSysTextDraw does, marks excepted: -> (width, {(x, row): 1})."""
    x, ink = 0, {}
    for i, ch in enumerate(text):
        g = glyphs.get(ord(ch))
        if g is None:
            raise FontError(f"'{ch}' is not in the font")
        for px, row in g.pixels():
            ink[(x + px, row)] = 1
        x += advance(glyphs, metrics, ord(ch), ord(text[i + 1]) if i + 1 < len(text) else None)
    return x, ink


def show(metrics, glyphs, text):
    width, ink = render(metrics, glyphs, text)
    rows = sorted({r for _, r in ink}) or [0]
    out = []
    for r in range(min(rows), max(rows) + 1):
        out.append(f"{r:+3d} " + "".join("#" if (x, r) in ink else "." for x in range(width)))
    return "\n".join(out)


def main(argv):
    if len(argv) >= 2 and argv[1] == "--write":
        text = header_text()
        with open(HEADER, "w", encoding="utf-8") as f:
            f.write(text)
        print(f"wrote {os.path.relpath(HEADER, ROOT)}")
        return 0
    if len(argv) >= 2 and argv[1] == "--check":
        text = header_text()
        try:
            with open(HEADER, encoding="utf-8") as f:
                current = f.read()
        except OSError:
            current = None
        if current != text:
            print(f"FAIL {os.path.relpath(HEADER, ROOT)} is not what the glyph sources say; "
                  f"run sysfont.py --write")
            return 1
        print("PASS header matches the glyph sources")
        return 0
    if len(argv) >= 3 and argv[1] == "--show":
        weights = build_all() if os.path.exists(BOLD_SOURCE) else {"regular": build()}
        metrics, glyphs = weights["bold" if "--bold" in argv else "regular"]
        print(show(metrics, glyphs, argv[2]))
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
