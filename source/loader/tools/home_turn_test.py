#!/usr/bin/env python3
"""When Home may pause a game (sv_turn9.h): one that draws its two screens in turn (turnMoment), and any (wholeMoment), on the host.

turnMoment is cut out of sv_turn9.h, compiled for this machine and asked at each vertical blank of made-up games, before
the game's own handler runs, exactly as ce9 asks it. The register words are LEGO Batman's and Pac-Pix's (emulator
traces, 22 Dec 2026). For a tap at every blank it checks after how many blanks the request is taken, and that the main
engine's word is kept (turnA: the block captured into stands for the picture) only where that block is fresh.
Exit 0 = every case as written. Needs a C compiler (cc).
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = Path(__file__).resolve().parents[1] / "retail/homesupervisor/source/sv_turn9.h"
C = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
static uint32_t rA, rCap, rPow, rIF, rIE, rStat = 8, rAt = 0x0200CB54, rWord = 0xE5810000, rBld = BLD; static uint8_t rV[4];
enum { R_DISPCNT_A = 1, R_DISPCAPCNT, R_POWCNT1, R_VCOUNT, R_IF, R_IE, R_DISPSTAT };
static uint32_t rd(uint32_t a) {
    switch (a) { case 1: return rA; case 2: return rCap; case 3: return rPow; case 4: return 192; case 5: return rIF; case 6: return rIE; case 7: return rStat; case 0x04000050u: return rBld; }
    if (a - 0x04000240u > 3u) { if (a != rAt) abort(); return rWord; }     /* the one word of the game's program it may read */
    return rV[a & 3u];
}
#define REG32(a) rd(a)
#define REG16(a) rd(a)
#define REG8(a) rd(a)
#define HW_SMALL
typedef struct { struct { uint32_t seq, retries; } a7; struct { uint32_t waitFrames; } a7x; } HsvLink;
static HsvLink L_; static HsvLink *hsvLink(void) { return &L_; }
#define hsvDcInvalidateLine(p) (void)(p)
typedef struct { uint32_t turnA, turnLast, turnLooks, turnStood, turnTaken; } HsvState;
/* sv_lines.h: none of these games changes its picture line by line */
static bool byLines(void) { return false; }
static bool hsvLinesReady(bool now) { return now; }
''' + "%s" + r'''
int main(int n_, char **v) {
    if (n_ > 1) {                                /* IF IE DISPSTAT back word frames */
        uint32_t x[6]; for (int i = 0; i < 6; ++i) x[i] = (uint32_t)strtoul(v[i + 1], 0, 16);
        rIF = x[0]; rIE = x[1]; rStat = x[2]; rAt = x[3] - 8; rWord = x[4]; L_.a7x.waitFrames = x[5];
        printf("%%d", wholeMoment(x[3])); return 0;
    }
    HsvState S = { .turnTaken = 0x13 };              /* Home's photo pieces: block D with the main engine on top, B below */
    static struct { uint32_t a, cap, pw, c, d, vb; } f[64]; int n = 0;
    while (scanf("%%x %%x %%x %%x %%x %%x", &f[n].a, &f[n].cap, &f[n].pw, &f[n].c, &f[n].d, &f[n].vb) == 6) n++;
    for (int t = 0; t + 12 <= n; ++t) {
        L_.a7.seq++; int k; bool go = false;
        for (k = 0; k < 12 && !go; ++k) {
            rA = f[t + k].a; rCap = f[t + k].cap; rPow = f[t + k].pw; rV[2] = f[t + k].c; rV[3] = f[t + k].d; rIF = f[t + k].vb & 1; rIE = !(f[t + k].vb & 2);
            L_.a7x.waitFrames = k + LATE; S.turnA = 0; go = pauseMoment(&S, 0x0200CB5C);
        }
        printf("%%d:%%d:%%x ", go ? k - 1 : -1, S.turnA != 0, S.turnA ? rCap >> 16 & 3 : 0);
    }
    return 0;
}
'''
TOP = (0x0001155C, 0x00330010, 0x820F, 0x84, 0x80, 1)   # the main engine on top, its picture captured into D
LOW = (0x0001015C, 0x01320010, 0x020F, 0x80, 0x84, 1)   # below, into C


def with_(p, **k):
    n = ("a", "cap", "pw", "c", "d", "vb")
    return tuple(k.get(x, v) for x, v in zip(n, p))


def main():
    src = SRC.read_text()
    at = src.index("enum { TURN_NONE")
    fn = src[at:]
    d = Path(tempfile.mkdtemp())
    (d / "t.c").write_text(C.replace("%s", "@@", 1).replace("%%", "%").replace("@@", fn))
    subprocess.run(["cc", "-O1", "-Wall", "-Werror", "-Wno-unused-function", "-DLATE=0", "-DBLD=0", "-o", d / "t", d / "t.c"], check=True)
    for exe, late, bld in (("t9", 9, 0), ("t84", 0, 0x84), ("t81", 0, 0x81)):
        subprocess.run(["cc", "-O1", "-w", "-DLATE=%d" % late, "-DBLD=%d" % bld, "-o", d / exe, d / "t.c"], check=True)
    ask = lambda g, exe="t": [tuple(map(lambda v: int(v, 16), x.split(":"))) if x[0] != "-" else None for x in
                     subprocess.run([d / exe], input="".join("%x %x %x %x %x %x\n" % r for r in g), text=True, capture_output=True, check=True).stdout.split()]
    bad = 0

    def want(name, game, rule, exe="t"):
        nonlocal bad
        got = ask(game, exe)
        ok = bool(got) and all(rule(g) for g in got)
        bad += not ok
        print("%-74s %s %s" % (name, "ok" if ok else "WRONG", sorted(set(got), key=str)))

    turn = [TOP, LOW] * 12
    held = lambda g: g and g[1] == 1 and g[2] == 2              # held, from block C: never the photo pieces' own block D
    want("exchanged every frame: held after 1 or 2 more frames", turn, lambda g: held(g) and g[0] in (1, 2))
    want("exchanged every second frame: held after at most 4", [TOP, TOP, LOW, LOW] * 6, lambda g: g and g[1] == 1 and g[0] <= 4)
    want("the pattern stands, nothing exchanged: as any game, after 4", [LOW] * 24, lambda g: g == (4, 0, 0))
    want("blocks exchanged, the screens never: as any game, after 1", [TOP, with_(LOW, pw=0x820F)] * 12, lambda g: g == (1, 0, 0))
    want("screens exchanged, the block never: as any game, after 1", [TOP, with_(LOW, cap=0x00330010, c=0x84, d=0x80)] * 12, lambda g: g == (1, 0, 0))
    want("its capture is not finished at the blank: never held", [with_(TOP, cap=0x80330010), with_(LOW, cap=0x81320010)] * 12, lambda g: g == (4, 0, 0))
    late = [x for p in turn for x in (with_(p, vb=0), p)]       # asked after the handler first, then at the next blank
    want("asked after its handler has run: not taken there, held at a blank", late, held)
    want("the same, the first look nine frames after the press (card reads)", late, held, "t9")
    want("every blank passes without a look: as any game, after 16 frames", [with_(p, vb=0) for p in turn], lambda g: g == (7, 0, 0), "t9")
    now = lambda g: g == (0, 0, 0)
    # Speed Racer: only the 3D layer captured and shown; a brightness effect is set for a layer that is not shown (BLDCNT 0084)
    racer = [with_(TOP, a=0x00010108, cap=0x01330010), with_(LOW, a=0x00010108, cap=0x01320010)] * 12
    after = lambda g: [x for p in g for x in (with_(p, vb=0), p)]
    want("Speed Racer: held after 1 or 2 more frames", racer, lambda g: held(g) and g[0] in (1, 2), "t84")
    want("Speed Racer, asked after its handler has run: held at a blank", after(racer), held, "t84")
    want("the effect does change the 3D layer: at once, handler run or not", after(racer), now, "t81")
    # games whose main engine shows the very block it captures into (library 374, 122, 296, 146): the blank before the handler, the capture done,
    # nothing put in its place (the block is on the screen already). 319 captures in a way not known here: as ever
    blank = lambda g: g in ((0, 0, 0), (1, 0, 0))
    for n, a, c in (("374", 0x000E0108, 0x00330010), ("122", 0x000E1108, 0x01330010), ("296", 0x000E0308, 0x01330010), ("146", 0x401E1518, 0x00330010)):
        shown = [with_(TOP, a=a, cap=c), with_(LOW, a=a ^ 0x40000, cap=c ^ 0x10000)] * 12
        got = ask(after(shown))
        want("shows a stored picture (%s): at the blank before its handler" % n, after(shown), blank)
        ok = all(g == ((1, 0, 0) if i % 2 == 0 else (0, 0, 0)) for i, g in enumerate(got) if g)
        bad += not ok
        print("%-74s %s" % ("... one blank on when the handler has run, at once when not", "ok" if ok else "WRONG"))
        want("... its capture never done (%s): as ever after 16 frames" % n, [with_(p, cap=p[1] | 0x80000000) for p in shown], lambda g: g == (7, 0, 0), "t9")
    shown = [with_(TOP, a=0x001E1118, cap=0x40330010), with_(LOW, a=0x001A1118, cap=0x40320010)] * 12
    want("shows a stored picture (319): at once, handler run or not", after(shown), now)
    want("shows the other block than the one it captures into: at once", after([with_(TOP, a=0x000A0108, cap=0x00330010), with_(LOW, a=0x000E0108, cap=0x00320010)] * 12), now)
    want("whole screen captured, no pair (library 170): at once, handler run or not", after([with_(TOP, a=0x00211118, cap=0x00370010, d=0x84)] * 24), now)
    plain = [(0x0021F118, 0, 0x820F, 0x83, 0x83, 1)] * 24
    want("Tony Hawk: at the blank before its handler", after(plain), lambda g: g in ((0, 0, 0), (1, 0, 0)))
    want("only the 3D layer captured while others are shown: at once", [with_(TOP, cap=0x01330010), with_(LOW, a=0x0001155C)] * 12, now)
    want("the main engine shows a block itself: at once", [with_(TOP, a=0x000E115C), with_(LOW, a=0x000A015C)] * 12, now)
    want("it takes no interrupt at the blank: at once", [with_(p, vb=2) for p in turn], now)
    want("a game without the pattern: at once", [(0x00010108, 0, 0x820F, 0x83, 0x83, 1)] * 24, now)
    want("a small capture: at once", [with_(TOP, cap=0x00130010), with_(LOW, cap=0x01120010)] * 12, now)

    def whole(name, right, *a):
        nonlocal bad
        r = subprocess.run([d / "t"] + ["%x" % v for v in a], text=True, capture_output=True)
        ok = r.returncode == 0 and r.stdout == str(right)
        bad += not ok
        print("%-74s %s %s" % (name, "ok" if ok else "WRONG", r.stdout or r.returncode))

    IE, WAIT, WORK = 0x50809, 0xEE070F90, 0xE5810000            # Tony Hawk's interrupts; the CP15 wait; a store
    whole("before the game's handler: taken", 1, 0x200001, IE, 8, 0x0200CB5C, WORK, 0)
    whole("after it, the program at work: waits (Tony Hawk, line 195)", 0, 0x240000, IE, 8, 0x0200CB5C, WORK, 0)
    whole("after it, the program halted: taken", 1, 0x240000, IE, 8, 0x0200CB5C, WAIT, 0)
    whole("the same with another register in the wait", 1, 0x240000, IE, 8, 0x0200CB5C, WAIT | 0x3000, 0)
    whole("in the BIOS: waits, its memory is not read", 0, 0x240000, IE, 8, 0xFFFF07F4, WAIT, 0)
    whole("in 16-bit code: waits, nothing is read", 0, 0x240000, IE, 8, 0x0200CB5E, WAIT, 0)
    whole("no interrupt at the blank (IE): as ever", 1, 0x240000, IE & ~1, 8, 0x0200CB5C, WORK, 0)
    whole("no interrupt at the blank (DISPSTAT): as ever", 1, 0x240000, IE, 0, 0x0200CB5C, WORK, 0)
    whole("seven frames without such a moment: waits", 0, 0x240000, IE, 8, 0x0200CB5C, WORK, 7)
    whole("eight: as ever", 1, 0x240000, IE, 8, 0x0200CB5C, WORK, 8)
    print("home_turn_test: %s" % ("FAILED %d" % bad if bad else "ok"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
