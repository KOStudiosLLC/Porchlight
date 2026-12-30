#!/usr/bin/env python3
"""pieces_ahead_test.py : d2Ahead() cuts the pieces of a coming image before the blank does (graphics/draw2d.cpp).

The code of the cut pieces, texApply's part for dots and d2Ahead() are compiled as they are, on plain arrays for the video memory. Random
textures come, change and go, scenes draw some of them, the blank applies what changed. Always: a piece on screen holds the dots of its
texture as last applied; a piece the shown scene uses is not taken; the call ahead neither sweeps nor takes the last room; a piece made ahead
is not made again at its first showing; one that is never shown is let go;
a scene that needs their room gets it, no sprite is missing; the room of a texture that is deleted while it is on screen is not written until
the next scene is shown. Controls: the source with one thing broken must fail."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]
S = (R / 'romsel_dsimenutheme/arm9/source/graphics/draw2d.cpp').read_text()
def cut(a, b): i = S.index(a); return S[i:S.index(b, i)]
cells = cut('inline u32 hashKey(', '// ================================================================== the scene\nvoid emit(')
ahead = cut('void d2Ahead(const glImage *image) {', 'void d2TexOwner(')
loop = cut("            if (!(pix & 1) || !tex[id].used) continue;\n            cellsOf(id, false);", '            if (panelTex == id) panelOnLayer')
HEAD = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int16_t s16;
#define target(x) unused
#define D2_PROF(...)
constexpr int MaxTex = 96, MaxCells = 256, HashSize = 1024, CellFirstUnit = 460, FillSub = 15;
constexpr u16 NoCell = 0xFFFF, FillOwner = 0xFFFF;
struct Tex { bool used; u8 sub; u16 w, h; const u8 *data; };
static Tex tex[MaxTex];
struct Cell { u16 owner; s16 u, v; u8 w, h, pw, ph; u16 unit, units; u32 scene; };
static Cell cells[MaxCells]; static u32 unitMap[32]; static int cellCount, unitsUsed;
static u16 hashMem[HashSize], *const cellHash = hashMem;
alignas(8) static u8 vram[1024 * 128]; static const uintptr_t ObjBase = reinterpret_cast<uintptr_t>(vram);
static u32 scene = 10, shownScene = 10, pixDirty[3], texOwner[MaxTex], texOwnerNext[MaxTex]; static int panelTex;
static struct { u32 cellUnitsPeak, cellSweeps, cellsBuilt, cellsAhead, aheadNoRoom; } d2Stats;
struct glImage { int textureID, width, height, u_off, v_off; };
static int irqOff() { return 0; } static void irqBack(int) {}
'''
TAIL = r'''
#define NEED(x, why) do { if (!(x)) { printf("FAIL: step %d: %s\n", step, why); return 1; } } while (0)
alignas(4) static u8 dots[MaxTex][128 * 64 / 2], applied[MaxTex][128 * 64 / 2];
static u32 appliedOwner[MaxTex];
static bool holds(const Cell &c) {
    const Tex &t = tex[c.owner];
    for (int y = 0; y < c.h; ++y) for (int x = 0; x < c.w; ++x) {
        const int su = c.u + x, sv = c.v + y; const u8 b = applied[c.owner][sv * (t.w / 2) + su / 2]; const int d = su & 1 ? b >> 4 : b & 15;
        const u8 got = vram[c.unit * 128 + ((y >> 3) * (c.pw >> 3) + (x >> 3)) * 64 + (y & 7) * 8 + (x & 7)];
        if (got != (d ? d + t.sub * 16 : 0)) return false;
    }
    return true;
}
static void blank() {
    for (int word = 0; word < 3; ++word) { u32 pix = pixDirty[word]; pixDirty[word] = 0; for (int id = word * 32; pix; ++id, pix >>= 1) { if (pix & 1) { memcpy(applied[id], dots[id], sizeof dots[id]); appliedOwner[id] = texOwnerNext[id]; }
''' + loop + r'''        } }
}
int main() {
    srand(7); int step = 0, first = 0, refused = 0; hashRebuild();
    for (; step < 100000; ++step) {
        const int id = 1 + rand() % 40, what = rand() % 10;
        Tex &t = tex[id];
        if (what == 0) { if (t.used) { cellsOf(id, true); t.used = false; pixDirty[id >> 5] &= ~(1u << (id & 31)); } }
        else if (what <= 2) {
            if (!t.used) { cellsOf(id, true); t.used = true; t.sub = rand() % 15; t.w = 32 << rand() % 3; t.h = 32 << rand() % 2; t.data = dots[id]; }
            for (u8 &b : dots[id]) b = rand(); texOwnerNext[id] = rand(); pixDirty[id >> 5] |= 1u << (id & 31);
        } else if (what <= 6) {
            const glImage im = {id, 8 + rand() % 57, 8 + rand() % 25, 0, 0}; if (t.used && (im.width > t.w || im.height > t.h)) continue;
            const u32 sweeps = d2Stats.cellSweeps, made = d2Stats.cellsAhead, before = d2Stats.cellsBuilt; const bool dirty = pixDirty[id >> 5] >> (id & 31) & 1;
            bool old = false; for (const Cell &c : cells) old |= c.owner == id;
            d2Ahead(&im);
            NEED(d2Stats.cellSweeps == sweeps, "a sweep outside the blank");
            NEED(d2Stats.cellsAhead == made || (cellCount <= MaxCells - 48 && CellFirstUnit + unitsUsed <= 1024 - 160), "it took the last room");
            NEED(!(dirty && old) || d2Stats.cellsAhead == made, "cut from dots that the blank has yet to apply");
            const bool now = dirty && !(pixDirty[id >> 5] >> (id & 31) & 1);   // applied here, whether there was room for the piece or not
            NEED(!now || !old, "called applied while old pieces stand");
            if (now) { memcpy(applied[id], dots[id], sizeof dots[id]); appliedOwner[id] = texOwnerNext[id]; }
            if (d2Stats.cellsAhead != made) {
                NEED(!dirty || now, "the blank would cut it once more");
                NEED(d2Stats.cellsBuilt == before + 1, "one piece, once"); NEED(texOwner[id] == appliedOwner[id], "the name of the dots");
                if (rand() % 3 == 0) { blank(); ++scene; if (rand() % 8 == 0) cellSweep(); /* the blank needs room before it comes to this piece */ const u32 b = d2Stats.cellsBuilt; Cell *c = cellFor(id, 0, 0, im.width, im.height); NEED(c && d2Stats.cellsBuilt == b, "made again at its first showing"); NEED(c->scene == scene, "it keeps the number of a scene to come"); NEED(holds(*c), "other dots"); shownScene = scene; ++first; }
            }
        } else {
            blank(); ++scene;
            Cell *seen[12]; int n = 0;
            for (int k = 0; k < 12; ++k) { const int d = 1 + rand() % 40; if (!tex[d].used) continue; Cell *c = cellFor(d, 0, 0, tex[d].w < 64 ? tex[d].w : 64, 32); if (!c) { ++refused; continue; } seen[n++] = c; }
            for (int k = 0; k < n; ++k) NEED(seen[k]->owner && seen[k]->scene == scene && holds(*seen[k]), "a piece of this scene holds other dots");
            shownScene = scene;
        }
    }
    // The room is wanted back: as many pieces ahead as go, then a scene of other textures that fills nearly all of it.
    auto clean = [&] { for (int d = 1; d < 95; ++d) { cellsOf(d, true); tex[d] = {true, u8(d % 15), 64, 32, dots[d]}; pixDirty[d >> 5] &= ~(1u << (d & 31)); memcpy(applied[d], dots[d], sizeof dots[d]); } ++scene; shownScene = scene; };
    clean();
    const u32 aheadWas = d2Stats.cellsAhead; for (int d = 1; d < 45; ++d) { const glImage im = {d, 64, 32, 0, 0}; d2Ahead(&im); }
    NEED(d2Stats.cellsAhead - aheadWas >= 20, "the case itself: too few pieces ahead"); ++scene;
    for (int d = 50; d < 50 + (1024 - CellFirstUnit) / 16; ++d) { Cell *const c = cellFor(d, 0, 0, 64, 32); NEED(c && holds(*c), "a sprite is missing because pieces ahead keep the room"); }
    // A texture on the screen is deleted: its place is not written before the next scene is shown.
    clean(); ++scene; Cell *const seen = cellFor(50, 0, 0, 64, 32); NEED(seen, "the case itself"); shownScene = scene;
    static u8 was[16 * 128]; u8 *const place = vram + seen->unit * 128; memcpy(was, place, sizeof was); cellsOf(50, true); tex[50].used = false;
    for (int d = 1; d < 30; ++d) { const glImage im = {d, 64, 32, 0, 0}; d2Ahead(&im); }
    NEED(!memcmp(was, place, sizeof was), "other dots in the place of a picture that is still on the screen");
    ++scene; shownScene = scene; const u32 before = d2Stats.cellsAhead; { const glImage im = {31, 64, 32, 0, 0}; d2Ahead(&im); } NEED(d2Stats.cellsAhead == before + 1, "it never begins again");
    // All room taken by pieces nobody shows any more: it asks, the blank clears them and not one that is on the screen, and then it is cut.
    clean(); for (int d = 40; d < 40 + (1024 - CellFirstUnit) / 16; ++d) cellFor(d, 0, 0, 64, 32);
    ++scene; shownScene = scene; Cell *const onScreen = cellFor(40, 0, 0, 64, 32); NEED(onScreen, "the case itself");
    { const glImage im = {5, 64, 32, 0, 0}; const u32 cut = d2Stats.cellsAhead, sweeps = d2Stats.cellSweeps; d2Ahead(&im); NEED(d2Stats.cellsAhead == cut && d2Stats.cellSweeps == sweeps, "it took room itself");
      cellRoom(); NEED(cellCount == 1 && onScreen->owner == 40 && holds(*onScreen), "the wrong ones are cleared"); d2Ahead(&im); NEED(d2Stats.cellsAhead == cut + 1, "it never gets the room it asked for");
      const u32 now = d2Stats.cellSweeps; cellRoom(); NEED(d2Stats.cellSweeps == now, "cleared again without being asked"); }
    // Asked for again and again it stays, however long; and one that is drawn is not lengthened by it.
    clean(); { const glImage im = {33, 64, 32, 0, 0}; d2Ahead(&im); const u32 cut = d2Stats.cellsAhead; for (int k = 0; k < 300; ++k) { ++scene; shownScene = scene; cellSweep(); if (k % 16 == 15) d2Ahead(&im); } NEED(d2Stats.cellsAhead == cut, "cut again during a long rest"); 
      Cell *const c = cellFor(33, 0, 0, 64, 32); NEED(c && c->scene == scene, "the case itself"); d2Ahead(&im); NEED(c->scene == scene, "a piece on screen is taken for one ahead"); }
    // One that was shown before and lies there still, unseen: asked for ahead it is kept as well.
    clean(); { const glImage im = {33, 64, 32, 0, 0}; cellFor(33, 0, 0, 64, 32); shownScene = scene; for (int k = 0; k < 5; ++k) { ++scene; shownScene = scene; cellFor(34, 0, 0, 64, 32); }
      d2Ahead(&im); const u32 built = d2Stats.cellsBuilt; for (int k = 0; k < 3; ++k) { ++scene; shownScene = scene; cellFor(34, 0, 0, 64, 32); } cellSweep(); ++scene; Cell *const c = cellFor(33, 0, 0, 64, 32);
      NEED(c && holds(*c) && d2Stats.cellsBuilt == built, "asked for ahead while an old piece of it lay there, and cut again all the same"); }
    clean(); { const u32 was = d2Stats.cellsAhead; for (int d = 1; d < 9; ++d) { const glImage im = {d, 64, 32, 0, 0}; d2Ahead(&im); } NEED(d2Stats.cellsAhead == was + 8, "the case itself"); }
    for (int k = 0; k < 200; ++k) { ++scene; shownScene = scene; } cellSweep();
    NEED(cellCount == 0 && unitsUsed == 0, "what is never shown stays for good");
    printf("shown at once %d, no room %u, sweeps %u, ahead %u, refused %d\n", first, d2Stats.aheadNoRoom, d2Stats.cellSweeps, d2Stats.cellsAhead, refused);
    NEED(first > 500 && d2Stats.aheadNoRoom > 20 && d2Stats.cellSweeps > 20, "too little of it came up");
    NEED(!refused, "a scene found no room");
    printf("PASS: %u pieces cut ahead, %d of them shown at once, %u times no room\n", d2Stats.cellsAhead, first, d2Stats.aheadNoRoom); return 0;
}
'''
def run(code):
    with tempfile.TemporaryDirectory() as d:
        c, x = Path(d) / 't.cpp', Path(d) / 't'; c.write_text(HEAD + code + TAIL)
        p = subprocess.run(['c++', '-std=c++17', '-O1', '-fsanitize=address,undefined', '-w', str(c), '-o', str(x)], capture_output=True, text=True)
        if p.returncode: sys.exit('FAIL: does not compile\n' + p.stderr[:3000])
        r = subprocess.run([str(x)], capture_output=True, text=True); return r.returncode, r.stdout + r.stderr[:1500]
whole = cells + ahead
rc, out = run(whole); print(out, end='')
if rc: sys.exit(1)
bad = 0
for name, was, now in (('old pieces of a changed texture are not looked for', 'go = cells[i].owner != id', 'go = true'),
                       ('the change stays marked', 'pixDirty[id >> 5] &= ~bit; ', ''),
                       ('the name of the dots is left', ' texOwner[id] = texOwnerNext[id]; }', ' }'),
                       ('the last room is taken', 'CellFirstUnit + unitsUsed + units + AheadSpare > 1024', 'false'),
                       ('it is an ordinary piece of this scene', 'c.units = units; c.scene = scene + AheadScenes', 'c.units = units; c.scene = 0'),
                       ('the blank cannot take the room back', 'attempt < 3', 'attempt < 2'),
                       ('a deleted picture on the screen is not minded', 'if (shownScene <= dropScene) { irqBack(s); return; }', ''),
                       ('nobody is asked for room', 'roomAsked = true; ++d2Stats.aheadNoRoom; return false; }\n    const int unit', '++d2Stats.aheadNoRoom; return false; }\n    const int unit'),
                       ('a long rest loses it', 'if (c.scene > scene || c.scene < shownScene) c.scene = scene + AheadScenes;', ''),
                       ('one on screen is lengthened', 'if (c.scene > scene || c.scene < shownScene) c.scene = scene + AheadScenes;', 'c.scene = scene + AheadScenes;'),
                       ('it stays for good', 'c.units = units; c.scene = scene + AheadScenes', 'c.units = units; c.scene = 0xFFFFFFFFu'),
                       ('it is not found again', '    cellHash[slot] = i;\n    cellRender(c);\n    ++d2Stats.cellsAhead;', '    cellRender(c);\n    ++d2Stats.cellsAhead;')):
    assert whole.count(was) == 1, name
    ok = run(whole.replace(was, now))[0] != 0; bad += not ok
    print(('PASS: caught - ' if ok else 'FAIL: not caught - ') + name)
sys.exit(1 if bad else 0)
