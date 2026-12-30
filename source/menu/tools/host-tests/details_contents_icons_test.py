#!/usr/bin/env python3
"""The Details chooser's two pictures - the Manual and the Game Card - as gameOverview.cpp draws them.

Owner, 2026-09-18 to 2026-09-22: one generic pair for every game that looks like a real DS Game Card
and the booklet from a DS game box; then, twice, "a chunk of it is taken off" at the card's lower left
- the card's thickness was drawn as layers stepping out of its outline. The pair the lead accepted
under the owner's delegation on 2026-09-22 (V2) draws each object as one clean outline with its
thickness only as darker bands inside it; the card's corners are the real card's (three square, the
lower left one pixel round) and the diagonal cut is the label's.

Everything here is read out of the tree's own gameOverview.cpp - the two tables, the character ->
palette-entry map, the object colours and the palette writes - and checked:

  art      both tables, pixel for pixel, against the approved exemplar below
  shape    20 x 20 cells; each picture centred on its cell (columns lo + hi = 19); nothing clear inside
           a silhouette (Persona 5's pattern would show through an unchosen tile); a closed outline one
           pixel thick; the longest 45-degree run on either outline is one step (no staircase); the
           card's corners: three square, the lower left one step - never more than one step above the
           others; the label keeps its diagonal cut at its lower left; the card 18 x 19 (real 0.943),
           the booklet 18 x 18 (square, like the real booklet); both stand on row 18
  depth    the thickness bands exist and are darker than the faces they border (k < K, w < W)
  palette  every entry the pictures can put on screen, in every state, is one of the chooser's own
           (the word ink 4*p+3, the frame pink 42) or one of the thirteen contentsPalette() writes; no
           other file in arm9/source writes BG_PALETTE entries 48..69; the dialog saves and restores
           28..43 and 48..69; the object colours are the same on every theme; an absent item's colours
           are each closer to the dialog's inside than the ordinary ones, on light and dark themes
Prints PASS and exits 0, or names every failure and exits 1.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SRC = os.path.join(ROOT, "romsel_dsimenutheme", "arm9", "source")
OVERVIEW = os.path.join(SRC, "gameOverview.cpp")

# The approved exemplar: V2, lead-accepted under the owner's delegation, 2026-09-22 17:40.
#        01234567890123456789
MANUAL = [
    "                    ",
    " ################## ",
    " #WWWwWWWWWWWWWWWw# ",
    " #WWWwWWWWWWWWWWWw# ",
    " #WGWwWpppppppppWw# ",
    " #WGWwWpppppppppWw# ",
    " #WGWwWpppppppppWw# ",
    " #WWWwWWWWWWWWWWWw# ",
    " #WgWwWWWWWWWWWWWw# ",
    " #WgWwWgggggggggWw# ",
    " #WgWwWWWWWWWWWWWw# ",
    " #WgWwWggggggWWWWw# ",
    " #WgWwWWWWWWWWWWWw# ",
    " #WgWwWgggggggWWWw# ",
    " #WgWwWWWWWWWWWWWw# ",
    " #WWWwWWWWWWWWWWWw# ",
    " #WWWwWWWWWWWWWWWw# ",
    " #wwwwwwwwwwwwwwww# ",
    " ################## ",
    "                    ",
]
CARD = [
    " ################## ",
    " #KKKKKKKKKKKKKKKk# ",
    " #KKWWWWWWWWWWKKKk# ",
    " #KWWGGGGGKKKWWKKk# ",
    " #KWWWWWWWWWWWWKKk# ",
    " #KppppppppppppKKk# ",
    " #KppppppppppppKKk# ",
    " #KppppppppppppKKk# ",
    " #KppppppppppppKKk# ",
    " #KppppppppppppKKk# ",
    " #KppppppppppppKKk# ",
    " #KppppppppppppKKk# ",
    " #KWWWWWWWWWWWWKKk# ",
    " #KKWWWWgggggWWKKk# ",
    " #KKKWWWWWWWWWKKKk# ",
    " #KKKKKKkkKKKKKKKk# ",
    " #KKKKKKKKKKKKKKKk# ",
    " #kkkkkkkkkkkkkkkk# ",
    "  ################# ",
    "                    ",
]

failures = []


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        failures.append(what)


def source():
    with open(OVERVIEW, encoding="utf-8") as f:
        return f.read()


def tables(src):
    start = src.index("shapes[2][20]={")
    rows = re.findall(r'"([^"]*)"', src[start:src.index("};", start)])
    assert len(rows) == 40, len(rows)
    return rows[:20], rows[20:]


# ------------------------------------------------------------------------------------ shape rules ---
DIRS = [(-1, 0), (-1, -1), (0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1)]


def opaque(rows):
    return [[ch != " " for ch in r] for r in rows]


def bounds(rows):
    pts = [(x, y) for y, r in enumerate(rows) for x, ch in enumerate(r) if ch != " "]
    xs, ys = [p[0] for p in pts], [p[1] for p in pts]
    return min(xs), max(xs), min(ys), max(ys)


def contour(mask):
    """The silhouette's outer boundary in order (Moore-neighbour trace, 8-connected)."""
    H, W = len(mask), len(mask[0])
    start = next((x, y) for y in range(H) for x in range(W) if mask[y][x])
    path, cur, back = [start], start, 0
    for _ in range(4 * H * W):
        for k in range(8):
            d = (back + 1 + k) % 8
            nx, ny = cur[0] + DIRS[d][0], cur[1] + DIRS[d][1]
            if 0 <= nx < W and 0 <= ny < H and mask[ny][nx]:
                back, cur = (d + 5) % 8, (nx, ny)
                break
        else:
            break
        if cur == start:
            break
        path.append(cur)
    return path


def longest_diagonal(mask):
    path = contour(mask)
    moves = [(b[0] - a[0], b[1] - a[1]) for a, b in zip(path, path[1:] + path[:1])]
    best = run = 0
    prev = None
    for m in moves + moves[:2]:
        diag = abs(m[0]) == 1 and abs(m[1]) == 1
        run = (run + 1 if m == prev else 1) if diag else 0
        best = max(best, run)
        prev = m
    return best


def corner_radii(rows):
    """Clear pixels in the 4 x 4 box at each corner of the bounding box, as a radius in steps
    (0 clear = square, 1 = one step, 3 = two, 6 = three)."""
    x0, x1, y0, y1 = bounds(rows)
    out = {}
    for name, (cx, cy, sx, sy) in {"upper left": (x0, y0, 1, 1), "upper right": (x1, y0, -1, 1),
                                   "lower right": (x1, y1, -1, -1), "lower left": (x0, y1, 1, -1)}.items():
        clear = sum(1 for dy in range(4) for dx in range(4) if rows[cy + sy * dy][cx + sx * dx] == " ")
        r = 0
        while r * (r + 1) // 2 < clear:
            r += 1
        out[name] = r
    return out


def shape_rules(name, rows, vocab):
    mask = opaque(rows)
    check(len(rows) == 20 and all(len(r) == 20 for r in rows), f"{name}: 20 rows of exactly 20 characters")
    used = {ch for r in rows for ch in r} - {" "}
    check(used <= set(vocab), f"{name}: characters {''.join(sorted(used))} all drawable ({vocab})")
    x0, x1, y0, y1 = bounds(rows)
    check(x0 + x1 == 19, f"{name}: centred on its cell (columns {x0}..{x1})")
    holes = 0
    for y in range(20):
        xs = [x for x in range(20) if mask[y][x]]
        if xs:
            holes += sum(1 for x in range(xs[0], xs[-1] + 1) if not mask[y][x])
    for x in range(20):
        ys = [y for y in range(20) if mask[y][x]]
        if ys:
            holes += sum(1 for y in range(ys[0], ys[-1] + 1) if not mask[y][x])
    check(holes == 0, f"{name}: nothing clear inside the silhouette ({holes})")
    rim = [(x, y) for y in range(20) for x in range(20) if mask[y][x] and any(
        not (0 <= x + dx < 20 and 0 <= y + dy < 20) or not mask[y + dy][x + dx]
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))]
    check(all(rows[y][x] == "#" for x, y in rim), f"{name}: the outline is closed ({len(rim)} rim pixels, all '#')")
    thick = sum(1 for y in range(19) for x in range(19)
                if rows[y][x] == rows[y][x + 1] == rows[y + 1][x] == rows[y + 1][x + 1] == "#")
    check(thick == 0, f"{name}: the outline is one pixel thick ({thick} 2 x 2 blocks)")
    run = longest_diagonal(mask)
    check(run <= 1, f"{name}: longest 45-degree run on the outline is {run} step(s) - no staircase")
    return (x0, x1, y0, y1)


# ---------------------------------------------------------------------------------------- palette ---
def entry_map(src):
    body = src[src.index("void contentsIcon("):src.index("const u8 objectTone")]
    faded = int(re.search(r"const int faded=absent\?(\d+):0;", body).group(1))
    table = {c: e.strip() for c, e in re.findall(r"case '(.)': entry=([^;]+); break;", body)}
    default = re.search(r"default:\s*entry=([^;]+); break;", body).group(1).strip()
    return table, default, faded


def palette_writers(exclude):
    """Every BG_PALETTE[...] = in arm9/source outside `exclude`, as (file, line, text)."""
    hits = []
    for dirpath, _, files in os.walk(SRC):
        for fn in files:
            if not fn.endswith((".cpp", ".c", ".h", ".inl")):
                continue
            path = os.path.join(dirpath, fn)
            if os.path.abspath(path) == os.path.abspath(exclude):
                continue
            with open(path, encoding="utf-8", errors="replace") as f:
                for n, line in enumerate(f, 1):
                    if re.search(r"\bBG_PALETTE\s*\[", line) and re.search(r"\]\s*=[^=]", line):
                        hits.append((os.path.relpath(path, ROOT), n, line.strip()))
    return hits


def luma(c):
    return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]


def main():
    src = source()
    manual, card = tables(src)
    print("art")
    check(manual == MANUAL, "the Manual table is the approved exemplar, pixel for pixel")
    check(card == CARD, "the Game Card table is the approved exemplar, pixel for pixel")
    for n, (got, want) in enumerate(zip(manual + card, MANUAL + CARD)):
        if got != want:
            print(f"        row {n % 20} of {'Manual' if n < 20 else 'Game Card'}: {got!r} != {want!r}")

    table, default, faded = entry_map(src)
    vocab = "".join(sorted(set(table) | {"p"}))
    print("shape")
    mx0, mx1, my0, my1 = shape_rules("Manual", manual, vocab)
    cx0, cx1, cy0, cy1 = shape_rules("Game Card", card, vocab)
    check((cx1 - cx0 + 1, cy1 - cy0 + 1) == (18, 19), f"Game Card is 18 x 19 (real card 0.943; this {18 / 19:.3f})")
    check((mx1 - mx0 + 1, my1 - my0 + 1) == (18, 18), "Manual is 18 x 18: square, like the real booklet")
    check(my1 == cy1 == 18, f"both pictures stand on row 18 (Manual {my1}, Game Card {cy1})")
    radii = corner_radii(card)
    others = [radii[k] for k in ("upper left", "upper right", "lower right")]
    check(len(set(others)) == 1 and radii["lower left"] <= others[0] + 1,
          f"Game Card corners {radii}: the lower left at most one step above the other three, which match")
    check(radii == {"upper left": 0, "upper right": 0, "lower right": 0, "lower left": 1},
          "Game Card corners are the real card's: three square, the lower left one step")
    check(set(corner_radii(manual).values()) == {0}, "Manual corners are square, as paper is")
    label = [y for y in range(20) if any(ch in "Wp" for ch in card[y])]
    starts = [next(x for x in range(20) if card[y][x] in "Wpg") for y in label[-3:]]
    check(starts[1] - starts[0] == 1 and starts[2] - starts[1] == 1,
          f"the label keeps its diagonal cut at its lower left (rows {label[-3]}..{label[-1]} start at {starts})")

    print("depth")
    tones = [tuple(int(v) for v in t.split(",")) for t in
             re.findall(r"\{([^}]*)\}", re.search(r"const u8 objectTone\[6\]\[3\]=\{(.+?)\};", src).group(1))]
    order = "KkWwgG"                       # contentsIcon() maps these onto 48..53 in this order
    colour = {c: tones[i] for i, c in enumerate(order)}
    check(all(table[c] == f"{48 + i}+faded" for i, c in enumerate(order)), "K k W w g G map onto 48..53, in order")
    check(luma(colour["K"]) - luma(colour["k"]) >= 3, f"the card's thickness band is darker than its face ({colour['k']} < {colour['K']})")
    check(luma(colour["W"]) - luma(colour["w"]) >= 3, f"the booklet's page band is darker than its cover ({colour['w']} < {colour['W']})")
    check(all(ch == "k" for ch in card[17][2:18]) and all(r[17] == "k" for r in card[1:18]),
          "the card's thickness is one band inside the outline: down the right (column 17) and along the foot (row 17)")
    check(all(ch == "w" for ch in manual[17][2:18]) and all(r[17] == "w" for r in manual[2:18]),
          "the booklet's pages are one band inside the outline: down the right and along the foot")

    print("palette")
    check(table.get("#") == "4*(int)palette+3", "the outline is the word's own strongest ink (4*palette+3)")
    check(default == "42+faded", "'p' is entry 42, the line of the chosen field")
    check(faded == 16, "an absent item's colours sit 16 entries above the ordinary ones")
    used = set()
    for p in (7, 8, 9):                    # headingPalette, bodyPalette, mutedPalette
        used.add(4 * p + 3)
    for c in set("".join(manual + card)) - {" ", "#"}:
        base = 42 if c == "p" else int(table[c].split("+")[0])
        used |= {base, base + faded}
    body = src[src.index("void contentsPalette("):src.index("// FontGraphic centres a line")]
    written = {58} | {48 + i for i in range(6)} | {64 + i for i in range(6)}
    check("BG_PALETTE[58]=fade(pink);" in body and "BG_PALETTE[48+i]=RGB15(objectTone" in body
          and "BG_PALETTE[64+i]=fade(objectTone" in body, "contentsPalette() writes 48..53, 58 and 64..69")
    objects = used - {31, 35, 39, 42}
    check(objects <= written, f"every object entry the pictures use is one contentsPalette() writes: {sorted(objects)}")
    check("for (int i = 0; i < 16; ++i) originalPalette[i] = early && i < 12 ? inksBefore[i] : BG_PALETTE[28 + i];" in src
          and "inksBefore[i] = BG_PALETTE[28 + i]; BG_PALETTE[28 + i] = inksKept[i];" in src
          and "for (int i = 0; i < 22; ++i) originalObjects[i] = BG_PALETTE[48 + i];" in src
          and "BG_PALETTE[28 + i] = originalPalette[i];" in src and "BG_PALETTE[48 + i] = originalObjects[i];" in src,
          "the dialog saves and restores 28..43 and 48..69")
    others_ = palette_writers(OVERVIEW)
    clash = []
    for f, n, line in others_:
        for m in re.finditer(r"BG_PALETTE\s*\[\s*(\d+)\s*\]", line):
            if 48 <= int(m.group(1)) <= 69:
                clash.append((f, n, line))
    check(not clash, f"no other file writes BG_PALETTE 48..69 ({len(others_)} other writes read; clashes: {clash})")
    # tones per theme: the object colours do not depend on the theme; the faded ones move toward the inside
    check("objectTone[i][0],objectTone[i][1],objectTone[i][2]" in body and "darkInk" not in
          body[body.index("BG_PALETTE[48+i]"):body.index("BG_PALETTE[48+i]") + 80],
          "the object colours are the same on every theme")
    inside_expr = re.search(r"const int inside\[3\]=\{([^}]*)\};", body).group(1)
    for dark_ink in (True, False):
        inside = [int(a if dark_ink else b) for a, b in re.findall(r"darkInk\?(\d+):(\d+)", inside_expr)]
        fade = lambda c: tuple((c[i] * 3 + inside[i] * 5 + 4) // 8 for i in range(3))
        closer = all(abs(luma(fade(colour[c])) - luma(inside)) <= abs(luma(colour[c]) - luma(inside)) for c in order)
        check(closer, f"{'light' if dark_ink else 'dark'} themes: every absent-item colour is nearer the dialog's inside")
    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        for f in failures:
            print("  - " + f)
        return 1
    print("PASS: the Details chooser's Manual and Game Card are the approved pixels, one clean outline each, "
          "no staircase, the real card's corners, and a palette nothing else touches")
    return 0


if __name__ == "__main__":
    sys.exit(main())
