#!/usr/bin/env python3
"""When Home's hidden visit may be taken (sv_main.c: plainWord, hiddenMoment, hiddenOver, hsvWanted), on the host.

The functions are cut out of sv_main.c, compiled for this machine and asked at each interrupt of made-up starts, as ce9
asks them. Words of Pac'n Roll's and Mario Kart's starts (emulator traces, 22 Dec 2026).
Exit 0 = every case as written. Needs a C compiler (cc).
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = Path(__file__).resolve().parents[1] / "retail/homesupervisor/source/sv_main.c"
C = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
static uint32_t cnt[2], bright[2], line, pow_ = 0x820F; static uint16_t pal[2][1];
#define HW_SMALL
#define HSV_HW_WHITE 0x4010u
#define HGA_HW_BRIGHT_BLACK 0x8010u
#define HSV_PM_ASKED 0x20000u
#define HW_ENGINE(e) (0x100u * (e))
enum { R_MBRIGHT_A = 0x900, R_MBRIGHT_B, R_POWCNT1, R_VCOUNT };
#define HW_PAL_A pal[0]
#define HW_PAL_B pal[1]
static uint32_t rd(uint32_t a) {
    switch (a) { case R_MBRIGHT_A: return bright[0]; case R_MBRIGHT_B: return bright[1]; case R_POWCNT1: return pow_; case R_VCOUNT: return line; }
    return (a & 0xFFu) == 0x50u ? 0u : cnt[a >> 8];
}
#define REG32(a) rd(a)
#define REG16(a) rd(a)
typedef struct { struct { uint32_t seq, retries; } a7; struct { uint32_t pmMode; } a7p; struct { uint32_t waitFrames; } a7x; } HsvLink;
static HsvLink L_; static HsvLink *hsvLink(void) { return &L_; }
#define hsvDcInvalidateLine(p) (void)(p)
typedef struct { uint32_t hold[2], sessions, hiddenTries, turnA, stands; uint8_t blankSeen, firstBlank; } HsvState;
static HsvState hsvState;
static uint32_t pressMet;                /* which press was looked at (hsvWanted) or has been waited for (letIn) */
static uint32_t pauseMoment(HsvState *S, uint32_t back) { (void)S; (void)back; return 7u; }
#define HOME_PREPARE 1
''' + "%s" + r'''
int main(void) {
    HsvState *S = &hsvState; char w[32]; unsigned a, b, ma, mb, pa, pb, wait, asked_, sess, l;
    while (scanf("%31s %x %x %x %x %x %x %u %u %u %u", w, &a, &b, &ma, &mb, &pa, &pb, &l, &wait, &asked_, &sess) == 11) {
        if (w[0] != '-') *S = (HsvState){ .stands = w[0] == 'S' };
        cnt[0] = a; cnt[1] = b; bright[0] = ma; bright[1] = mb; pal[0][0] = pa; pal[1][0] = pb; line = l;
        L_.a7x.waitFrames = wait; L_.a7p.pmMode = asked_ ? HSV_PM_ASKED : 0; S->sessions = sess;
        S->hold[0] = S->hold[1] = 0; L_.a7.seq = 9; L_.a7.retries = 2; pressMet = 0; const uint32_t r = hsvWanted(0);
        if (pressMet != (asked_ ? 7u : 0u)) return 1;      /* the press's number, the same through every deferral; only when somebody tapped */
        printf("%u %x %x\n", r, S->hold[0], S->hold[1]);
    }
}
'''


def cut(s, start, end):
    i = s.index(start)
    return s[i:s.index(end, i)]


s = SRC.read_text()
body = "\n".join(re.findall(r"^#define HW_(?:HIDDEN|FIRST)_\w+ .*$", s, re.M)) + "\n"
body += cut(s, "HW_SMALL static uint32_t plainWord", "/* A game that changes its top picture line by line itself")
body += cut(s, "uint32_t hsvWanted(uint32_t back)", "\n}\n") + "\n}\n"
W, B = 0x4010, 0x8010
ON_A, ON_B = 0x211F1D, 0x11225
# start?, DISPCNT A B, brightness A B, backdrop A B, line, frames waited, asked for, sessions -> taken, held A, held B
cases = [
    ("N", 0, 0, 0, 0, 0, 0, 192, 3, 0, 0, (1, W, W), "display off: taken, white"),
    ("N", ON_A, ON_B, 0, 0, 0, 0, 192, 5, 0, 0, (1, W, W), "Pac'n Roll's first blank, layers on: taken, white"),
    ("-", ON_A, ON_B, 0, 0, 0, 0, 192, 6, 0, 0, (0, 0, 0), "its second blank (the first was put off): not taken"),
    ("N", ON_A, ON_B, 0, 0, 0, 0, 100, 4, 0, 0, (0, 0, 0), "an interrupt in the picture: not asked"),
    ("-", ON_A, ON_B, 0, 0, 0, 0, 192, 5, 0, 0, (1, W, W), "and does not count as the first blank"),
    ("N", ON_A, ON_B, 0, 0, 0, 0, 192, 40, 0, 0, (0, 0, 0), "a late first blank with layers on: may have shown something"),
    ("-", 0x10000, 0x10000, 0, 0, 0, 0, 200, 60, 0, 0, (1, B, B), "no layer, black backdrop, any blank: taken, black"),
    ("N", 0x10000, 0x10000, 0, 0, 0, 0, 192, 5, 0, 0, (1, B, B), "a first blank that is plain keeps its own colour"),
    ("N", ON_A, ON_B, 0, 0, 0, 0, 192, 5, 1, 0, (7, 0, 0), "somebody tapped: the other rule"),
    ("S", ON_A, ON_B, 0, 0, 0, 0, 192, 50, 0, 0, (1, 0, 0), "before the game, the loader's picture stands: taken, nothing held"),
    ("N", ON_A, ON_B, 0, 0, 0, 0, 192, 5, 0, 1, (1, None, None), "a visit was made already: over, the request ends"),
]
with tempfile.TemporaryDirectory() as d:
    c, x = Path(d) / "t.c", Path(d) / "t"
    c.write_text(C.replace("%s", body, 1))
    subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wno-unused", "-o", str(x), str(c)], check=True)
    text = "".join("%s %x %x %x %x %x %x %d %d %d %d\n" % k[:11] for k in cases)
    out = subprocess.run([str(x)], input=text, capture_output=True, text=True, check=True).stdout.split("\n")
bad = 0
for k, line in zip(cases, out):
    r = line.split()
    got = (int(r[0]), int(r[1], 16), int(r[2], 16))
    ok = all(w is None or w == g for w, g in zip(k[11], got)) if k[11][0] != 0 else got[0] == 0
    bad += not ok
    print("ok  " if ok else "FAIL", k[12], "" if ok else got)
sys.exit(1 if bad or len(out) < len(cases) else 0)
