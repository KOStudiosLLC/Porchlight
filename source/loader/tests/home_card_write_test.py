#!/usr/bin/env python3
"""What the guest may write, and when: cardWrite() of homeGuestService.c itself. With controls that must fail."""
import subprocess, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[1]; S = (R / "retail/cardenginei/arm7/source/homeGuestService.c").read_text()
a = S.index("static __attribute__((noinline, target(\"thumb\"), optimize(\"Os\"))) u32 cardWrite("); F = S[a:S.index("\n}\n", a) + 3].replace('target("thumb"), optimize("Os")', "used")
READY = next(l for l in S.splitlines() if l.startswith("static int settingsReady(void *ctx) {")) + "\n"   # its question to the card: asked twice, the controller set back in between
PRE = r"""
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
typedef struct { u32 magic, code, check; } HomeGuestExit; typedef struct { u32 enabled; } HgsRecordWork; typedef struct { u32 x; } HsvProtect;
enum { HGA_EXIT_MAGIC = 77, HGA_EXIT_CLOSE = 3, HGA_SD_OK = 0, HGA_SD_WRITES_OFF, HGA_SD_PROTECTED, HGS_SD_UNCERTAIN, HGA_SD_IO_ERROR, HSV_SAVE_LOST = 0x8000 };
static HomeGuestExit ex; static HgsRecordWork work; static HsvProtect prot; static int timer, written; static bool card = true;
#define HSV_RES_EXIT (&ex)
#define HSV_SETTINGS_WORK_ADDR (&work)
#define HSV_PROTECT_ADDR (&prot)
static u32 hsvExitCheck(const HomeGuestExit *r) { return r->code + 5; }
static u16 homeGuestSaveTimer(void) { return timer; }
static bool hcgMayWrite(const HsvProtect *p, u32 s, const u8 *b) { return s < 100 || s >= 200; }   /* 100 to 199 are the save's */
static int stops, late; static bool home_sdmmc_ready(void) { return card && !(late && late--); }
static void home_sdmmc_stop(void) { stops++; }
static bool home_sdmmc_write_record(u32 s, const u8 *b) { written++; return true; }
"""
POST = r"""
static int bad; static u8 b[4 * 512];
static void is(const char *what, u32 sector, u32 count, u32 want, int pieces) {
    written = 0; const u32 got = cardWrite(sector, count, b);
    if (got != want || written != pieces) { printf("%s: %u, %d written\n", what, got, written); bad = 1; }
}
int main(void) {
    work.enabled = 1;
    for (int t = 0; t < 60; t += 30) { timer = t;   /* the count of a visit stands still: whatever it was at the press, it is for all of it */
        is("held, a free place", 300, 4, HGA_SD_OK, 4); is("held, the save", 150, 1, HGA_SD_PROTECTED, 0); is("held, into the save", 98, 4, HGA_SD_PROTECTED, 0); }
    timer = HSV_SAVE_LOST | 30; is("held, a save that is lost", 300, 1, HGA_SD_OK, 1);
    timer = 30; work.enabled = 0; is("no lock", 300, 1, HGA_SD_WRITES_OFF, 0); work.enabled = 1;
    ex = (HomeGuestExit){ HGA_EXIT_MAGIC, HGA_EXIT_CLOSE, HGA_EXIT_CLOSE + 5 };
    is("closed, a save on its way", 300, 1, HGA_SD_WRITES_OFF, 0); timer = 0; is("closed", 150, 1, HGA_SD_OK, 1);
    ex.check++; is("half a record", 300, 1, HGA_SD_WRITES_OFF, 0); ex.check--; ex.code = 4; ex.check = 9; is("another end", 300, 1, HGA_SD_WRITES_OFF, 0);
    memset(&ex, 0, sizeof ex); stops = 0; late = 1; is("a card that is ready at the second question", 300, 2, HGA_SD_OK, 2); if (stops != 1) { puts("not set back"); bad = 1; }
    card = false; is("no card", 300, 1, HGS_SD_UNCERTAIN, 0); is("place 0", 0, 1, HGA_SD_WRITES_OFF, 0);
    return bad;
}
"""


def run(text):
    with tempfile.TemporaryDirectory() as t:
        c = Path(t) / "x.c"; c.write_text(PRE + READY + text + POST)
        subprocess.run(["cc", "-std=gnu11", "-w", "-fsanitize=address,undefined", str(c), "-o", t + "/x"], check=True)
        return subprocess.run([t + "/x"], capture_output=True, text=True)


r = run(F); assert r.returncode == 0, r.stdout + r.stderr[-1500:]
C = [("(r->magic && (homeGuestSaveTimer()", "((homeGuestSaveTimer()"), ("(r->magic && (homeGuestSaveTimer()", "(0 && (homeGuestSaveTimer()"), ("if (!r->magic)", "if (0)"), ("->enabled ||", "->enabled && 0 ||")]
for a, b in C:
    assert F.count(a) == 1, (a, F.count(a)); assert run(F.replace(a, b)).returncode, "goes through: " + b
print("home_card_write_test: ok, %d controls fail" % len(C))
