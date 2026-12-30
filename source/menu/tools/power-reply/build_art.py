#!/usr/bin/env python3
"""Build the POWER-tap reply's sprites: authored grids -> DS 16-colour tiles.

  build_art.py            write romsel_dsimenutheme/arm9/source/navPowerReplyArt.h
  build_art.py --check    fail if the header is not what the grids produce

The review sheets (8x per frame, 1x on the three themes) come from
tools/power-reply/review.py, which draws these tiles through the product's own
palette rule (navPowerReply.h) via the reply harness.

Every frame is AUTHORED on a grid below - no picture is scaled, thresholded or
resampled; a smaller pop frame is its own drawing. The grids are the ones in
the owner-approved option clip (ds/agent-coordination-20260916/hud-system/
nothing-paused/src/opt_huh.py and fxart_bubbles.py), plus the shake arcs. One
legend (the project's FX vocabulary: an outline, a fill, one shade, plus the
few colours of Home's window in miniature):

  .  transparent        o  outline (ink)      w  fill (white)     s  shade
  k  key (pause tab)    g  Home's rim grey    d  empty glass      h  glint

Colour index = legend order, so one 16-colour OBJ palette per theme colours
every frame (PowerReply::palette() in navPowerReply.h).
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
HEADER = ROOT / "romsel_dsimenutheme" / "arm9" / "source" / "navPowerReplyArt.h"
LEGEND = ".owskgdh"

# ----------------------------------------------------------------------------- the "?"
# At rest: 16 x 21. A round hook, a short stem, a dot; 1 px outline all round,
# white fill, the shade on the lower-right of each stroke (the stage light is
# up and to the left, StageLight).
Q_REST = [
    ".....oooooo.....",
    "...oowwwwwwoo...",
    "..owwwwwwwwwwo..",
    ".owwwwwwwwwwwso.",
    ".owwwoooooowwso.",
    "owwwo......owwso",
    "owwwo......owwso",
    ".ooo......owwwso",
    "........oowwwso.",
    ".......owwwwso..",
    "......owwwsso...",
    "......owwso.....",
    "......owwso.....",
    "......owwso.....",
    "......ooooo.....",
    "................",
    "......oooo......",
    ".....owwwwo.....",
    ".....owwwso.....",
    ".....owwsso.....",
    "......oooo......",
]
# The pop: one frame a size smaller before it lands at rest (12 x 13), drawn.
Q_SMALL = [
    "....oooo....",
    "..oowwwwoo..",
    ".owwwooowwo.",
    ".owwo...owso",
    "..oo...owwso",
    "......owwso.",
    ".....owwso..",
    ".....owso...",
    ".....oooo...",
    "............",
    ".....ooo....",
    ".....owo....",
    ".....ooo....",
]
# The pop's three ticks, over the head (24 x 3).
TICKS_POP = [
    ".o.........o.........o..",
    "..o........o........o...",
    "...o.......o.......o....",
]
# A further tap: a pair of small shake arcs either side of the "?" (24 x 4),
# 2 px clear of its sides, while it hops (whole pixels; navPowerReply.h). They
# flick for as long as the pop's ticks do. The one frame this lane added to the
# approved option; the rest are the grids that were chosen.
TICKS_SHAKE = [
    ".o....................o.",
    "o......................o",
    "o......................o",
    ".o....................o.",
]

# ----------------------------------------------------------------------------- the first-press thought
# A thought cloud holding Home's window in miniature: its rim (g), the empty
# glass (d), the pink pause tab (k, with w bars) and a glint (h). 40 x 36.
# The cloud is a union of pixel circles with a 4-connected outline and the
# shade on the lower-right, checked and fixed by eye at 10x and 1x; the window
# inside is drawn by hand.
CLOUD = [
    "...................ooooo................",
    ".................oowwwwsoo..............",
    "................owwwwwwwwso.............",
    ".........ooooo.owwwwwwwwwwso............",
    "........owwwwsowwwwwwwwwwwwsooooo.......",
    ".......owwwwwwwwwwwwwwwwwwwwwwwwso......",
    "......owwwwwwwwwwwwwwwwwwwwwwwwwwso.....",
    ".....owwwwwwwwwwwwwwwwwwwwwwwwwwwwso....",
    "....owwwwwwwwwwwwwwwwwwwwwwwwwwwwwwso...",
    "....owwwwggggggggggggggggggggggwwwwwso..",
    "....owwwwgkkkkkddddddddddddddhgwwwwwso..",
    "....owwwwgkwkwkdddddddddddddhdgwwwwwso..",
    "...owwwwwgkwkwkddddddddddddhddgwwwwwso..",
    "..owwwwwwgkkkkkdddddddddddhdddgwwwwwso..",
    ".owwwwwwwgddddddddddddddddhdddgwwwwwso..",
    ".owwwwwwwgdddddddddddddddhddddgwwwwwwso.",
    ".owwwwwwwgddddddddddddddhdddddgwwwwwwso.",
    ".owwwwwwwgdddddddddddddhddddddgwwwwwwso.",
    ".oswwwwwwgddddddddddddhdddddddgwwwwwwso.",
    "..oswwwwwgdddddddddddhddddddddgwwwwwwso.",
    "...oswwwwgddddddddddddddddddddgwwwwwso..",
    "....ossswggggggggggggggggggggggwwwwso...",
    ".....ooowwwwwwwwwwwwwwwwwwwwwwwsssso....",
    ".......oswwwwwwwwwwwwwwwwwwwwwsoooo.....",
    "........oswwwwwwwwwswwwwwwwwwso.........",
    ".........oswwwwwwwsoswwwwwwwso..........",
    "........oooswwwwwso.oswwwwwso...........",
    ".......owwsossssso...ossssso............",
    "......owwwwsooooo.....ooooo.............",
    "......owwwwso...........................",
    "......oswwwso...........................",
    "....o..ossso............................",
    "...oso..ooo.............................",
    "..oswso.................................",
    "...oso..................................",
    "....o...................................",
]
# The thought's pop frame, in and out: the same cloud a size smaller, empty (26 x 24).
CLOUD_SMALL = [
    "..........................",
    ".............ooo..........",
    ".......ooo.oowwsoo........",
    ".....oowwsowwwwwwsooo.....",
    "....owwwwwwwwwwwwwwwsoo...",
    "....owwwwwwwwwwwwwwwwwso..",
    "...owwwwwwwwwwwwwwwwwwso..",
    "...owwwwwwwwwwwwwwwwwwwso.",
    "...owwwwwwwwwwwwwwwwwwwso.",
    "..owwwwwwwwwwwwwwwwwwwwso.",
    ".owwwwwwwwwwwwwwwwwwwwso..",
    ".owwwwwwwwwwwwwwwwwwwwwso.",
    ".oswwwwwwwwwwwwwwwwwwwwso.",
    "..oswwwwwwwwwwwwwwwwwwwso.",
    "...oswwwwwwwwwwwwwwwwwso..",
    "....oswwwwwwwwwwwwwssso...",
    ".....owwwwwwwwwwwwsooo....",
    ".....osswwwssswwwsso......",
    "......oosssooosssoo.......",
    ".....osoooo...ooo.........",
    "....oswso.................",
    ".....oso..................",
    "......o...................",
    "..........................",
]

# The glint crosses the tiny glass once while the thought is up (the approved
# clip's _cloud_rest): at step k (0..GlintSteps-1) it lights the glass pixels on
# the line x = GlintX0 + k - (y - GlassTop). The resting cloud is therefore
# drawn with its glass empty; navPowerReply.h lights the line in the tiles.
GLINT_X0, GLINT_STEPS = 10, 34


def cloud_rest():
    return [r.replace("h", "d") for r in CLOUD]


# (name, grid, [(piece w, piece h, x, y)]) - pieces are real DS OBJ shapes.
FRAMES = [
    ("QRest", Q_REST, [(16, 32, 0, 0)]),
    ("QSmall", Q_SMALL, [(16, 16, 0, 0)]),
    ("TicksPop", TICKS_POP, [(32, 8, 0, 0)]),
    ("TicksShake", TICKS_SHAKE, [(32, 8, 0, 0)]),
    ("Cloud", cloud_rest(), [(32, 32, 0, 0), (8, 32, 32, 0), (32, 8, 0, 32), (8, 8, 32, 32)]),
    ("CloudSmall", CLOUD_SMALL, [(32, 32, 0, 0)]),
]
# DS OBJ shape/size codes (attr0 bits 14-15, attr1 bits 14-15).
SHAPES = {(8, 8): (0, 0), (16, 16): (0, 1), (32, 32): (0, 2), (64, 64): (0, 3),
          (16, 8): (1, 0), (32, 8): (1, 1), (32, 16): (1, 2), (64, 32): (1, 3),
          (8, 16): (2, 0), (8, 32): (2, 1), (16, 32): (2, 2), (32, 64): (2, 3)}


def index_grid(rows):
    w = max(len(r) for r in rows)
    for r in rows:
        if len(r) != w:
            raise SystemExit(f"ragged grid row: {r!r}")
        for ch in r:
            if ch not in LEGEND:
                raise SystemExit(f"unknown legend character {ch!r}")
    return [[LEGEND.index(ch) for ch in r] for r in rows], w, len(rows)


def piece_tiles(idx, pw, ph, px, py):
    """One OBJ piece in 1D tile order: tiles row-major, each tile 8 rows of 4
    bytes, the low nibble the left pixel (GBATEK, 4bpp OBJ tiles)."""
    out = []
    H, W = len(idx), len(idx[0])
    for ty in range(ph // 8):
        for tx in range(pw // 8):
            tile = bytearray(32)
            for y in range(8):
                for x in range(0, 8, 2):
                    gx, gy = px + tx * 8 + x, py + ty * 8 + y
                    lo = idx[gy][gx] if gy < H and gx < W else 0
                    hi = idx[gy][gx + 1] if gy < H and gx + 1 < W else 0
                    tile[y * 4 + x // 2] = lo | (hi << 4)
            out.append(bytes(tile))
    return out


def build():
    """Every frame is one block of tiles; each piece starts on a 128-byte
    boundary INSIDE its block (SpriteMapping_Bmp_1D_128 counts OBJ tile
    numbers in 128-byte units), so a block copied to any 128-byte-aligned slot
    is displayable as it is."""
    tiles, frames = [], []
    for name, grid, pieces in FRAMES:
        idx, w, h = index_grid(grid)
        if max(p[0] + p[2] for p in pieces) < w or max(p[1] + p[3] for p in pieces) < h:
            raise SystemExit(f"{name}: the pieces do not cover the {w}x{h} drawing")
        first = len(tiles)
        parts = []
        for pw, ph, px, py in pieces:
            if (pw, ph) not in SHAPES:
                raise SystemExit(f"{name}: {pw}x{ph} is not a DS OBJ size")
            while (len(tiles) - first) % 4:
                tiles.append(bytes(32))
            parts.append((len(tiles) - first, pw, ph, px, py))
            tiles.extend(piece_tiles(idx, pw, ph, px, py))
        while (len(tiles) - first) % 4:
            tiles.append(bytes(32))
        covered = [[0] * w for _ in range(h)]
        for _, pw, ph, px, py in parts:
            for y in range(py, min(h, py + ph)):
                for x in range(px, min(w, px + pw)):
                    covered[y][x] += 1
        for y in range(h):
            for x in range(w):
                if idx[y][x] and covered[y][x] != 1:
                    raise SystemExit(f"{name}: pixel ({x},{y}) is in {covered[y][x]} pieces")
        frames.append((name, first, len(tiles) - first, w, h, parts))
    return tiles, frames


def glass_rows():
    """Per glass row: the first and last glass column (the glass must be one
    run per row; the pause tab sits to its left in the top rows)."""
    rows = []
    for y, r in enumerate(CLOUD):
        cols = [x for x, ch in enumerate(r) if ch in "dh"]
        if not cols:
            continue
        if cols != list(range(cols[0], cols[-1] + 1)):
            raise SystemExit(f"cloud glass row {y} is not one run")
        rows.append((y, cols[0], cols[-1]))
    ys = [y for y, _, _ in rows]
    if ys != list(range(ys[0], ys[-1] + 1)):
        raise SystemExit("cloud glass rows are not contiguous")
    return rows


def header_text(tiles, frames):
    words = []
    for t in tiles:
        for i in range(0, 32, 4):
            words.append(int.from_bytes(t[i:i + 4], "little"))
    glass = glass_rows()
    L = []
    L.append("#pragma once")
    L.append("// GENERATED by tools/power-reply/build_art.py from the authored grids in that")
    L.append("// file - do not edit by hand (tools/host-tests/power_reply_test.py checks it).")
    L.append("// The POWER-tap reply's sprites (\"huh?\"): the \"?\" and its pop frame, the")
    L.append("// pop ticks and the shake arcs, and the first-press thought cloud holding")
    L.append("// Home's window in miniature, with its pop frame. 16-colour (4bpp) OBJ tiles,")
    L.append("// 1D order; colour index = the grids' legend (Colour below). No frame is a")
    L.append("// scaled copy of another: every size is its own drawing.")
    L.append("#include <cstdint>")
    L.append("")
    L.append("namespace NavReplyArt {")
    L.append("")
    L.append("enum Colour : uint8_t { Clear, Outline, Fill, Shade, Key, Rim, Glass, Glint, ColourCount };")
    L.append("")
    L.append(f"constexpr unsigned TileCount = {len(tiles)};   // {len(tiles) * 32} bytes in ROM; at most 896 are in VRAM at once")
    L.append("alignas(4) static const uint32_t Tiles[TileCount * 8] = {")
    for i in range(0, len(words), 8):
        L.append("    " + ", ".join(f"0x{w:08X}" for w in words[i:i + 8]) + ",")
    L.append("};")
    L.append("")
    L.append("// One OBJ of a frame: its first tile inside the frame's block (a multiple of")
    L.append("// 4, i.e. 128 bytes), its size, its DS shape/size codes, and where it sits.")
    L.append("struct Piece { uint8_t tile, w, h, shape, size; int8_t x, y; };")
    L.append("// A frame: its block of tiles in Tiles[], the drawing's size, its pieces.")
    L.append("struct Frame { uint16_t firstTile, tileCount; uint8_t w, h, pieceCount; Piece pieces[4]; };")
    for name, first, count, w, h, parts in frames:
        ps = ", ".join(f"{{{t}, {pw}, {ph}, {SHAPES[(pw, ph)][0]}, {SHAPES[(pw, ph)][1]}, {px}, {py}}}" for t, pw, ph, px, py in parts)
        L.append(f"constexpr Frame {name}{{{first}, {count}, {w}, {h}, {len(parts)}, {{{ps}}}}};")
    L.append("")
    L.append("// The glass of Home's window in the cloud (Cloud's coordinates): one run of")
    L.append("// columns per row. The glint lights x = GlintX0 + k - (y - GlassTop) on it.")
    L.append(f"constexpr int GlassTop = {glass[0][0]}, GlassRows = {len(glass)};")
    L.append("static const uint8_t GlassSpan[GlassRows][2] = {" + ", ".join(f"{{{a}, {b}}}" for _, a, b in glass) + "};")
    L.append(f"constexpr int GlintX0 = {GLINT_X0}, GlintSteps = {GLINT_STEPS};")
    L.append("")
    L.append("}  // namespace NavReplyArt")
    return "\n".join(L) + "\n"


def main():
    tiles, frames = build()
    text = header_text(tiles, frames)
    if "--check" in sys.argv:
        if not HEADER.exists() or HEADER.read_text() != text:
            sys.exit(f"FAIL: {HEADER.name} is not what build_art.py produces - regenerate it")
        print(f"{HEADER.name} matches the grids ({len(tiles)} tiles, {len(tiles) * 32} bytes)")
        return
    HEADER.write_text(text)
    print(f"wrote {HEADER} ({len(tiles)} tiles, {len(tiles) * 32} bytes)")


if __name__ == "__main__":
    main()
