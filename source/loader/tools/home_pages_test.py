#!/usr/bin/env python3
"""After a Close that stayed, the console's restart opens Settings or the manual itself (HGA_BOOT_PAGES, home_then.h): the supervisor's own endHold (sv_main.c), compiled with fake registers and memory.

  python3 tools/home_pages_test.py <new output folder>

The ARM7's record names the menu; with the flag and one of these two requests it names that file, with a sum that checks, also when the page is as white as the ARM7's colours and when an old record stood there first.
Without the flag, for a request without the menu's ground, for every other one, for a Switch, a Close and a record that names main.srldr the name stays. No device writes."""
from pathlib import Path
import re, subprocess, sys
root = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=False)
s = (root / 'retail/homesupervisor/source/sv_main.c').read_text()
body = s[s.index('static __attribute__((noreturn, noinline, optimize("Os"), target("thumb"))) void endHold('):s.index('#if HOME_HARDWARE\n/* The end of a guest that had closed')]
body = body.replace('__attribute__((noreturn, noinline, optimize("Os"), target("thumb"))) ', '').replace('(volatile uint16_t *)UNCACHED(0x02000800u)', '(volatile uint16_t *)(area + 0x800)').replace('UNCACHED(0x02000000u + HOME_CLOSE_OFFSET)', '(area + HOME_CLOSE_OFFSET)')
body = body.replace('for (;;) {} /* ARM7 is rebooting', 'longjmp(done, 1); /* ARM7 is rebooting')
(out / 't.c').write_text(r'''
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define letArm7Run() ((void)0)
#define HGA_EXIT_SWITCH 7u
#define HGA_EXIT_CLOSE 6u
#include "home_close.h"
#include "home_then.h"
static uint8_t area[0x1000]; static jmp_buf done; static uint32_t lines, regs[64]; static uint16_t reg16[64];
static struct { uint32_t homePages; } install; static void arm7(void);
#define hsvInstall() (&install)
static uint16_t *r16(uint32_t a) { if (a == 0x04000006u) { ++lines; arm7(); if (lines > 4000u) longjmp(done, 1); reg16[3] = lines % 263u; return &reg16[3]; } return &reg16[(a >> 1 & 31u) | (a >> 12 & 1u) << 5]; }
#define REG16(a) (*r16(a))
#define REG32(a) regs[(a) >> 2 & 63u]
#define R_VCOUNT 0x04000006u
#define R_MBRIGHT_A 0x0400000Cu
#define R_MBRIGHT_B 0x0400100Cu
#define R_POWCNT1 0x04000024u
#define HW_ENGINE(e) ((e) * 4u)
static uint16_t HW_PAL_A[4], HW_PAL_B[4];
''' + body + r'''
static uint32_t crc(const uint16_t *p, uint32_t n) { uint32_t c = 0xFFFF; while (n--) { c ^= *p++; for (int b = 0; b < 16; ++b) c = c >> 1 ^ (c & 1 ? 0xA001u : 0); } return c; }
static const char *names; static uint32_t when, half;
static void write7(int whole) {                                     /* unlaunchSetFilename (cardenginei/arm7) */
    uint16_t *r = (uint16_t *)(area + 0x800); memset(r, 0, 0x400); r[6] = 0x3F0; r[8] = 3; r[10] = r[11] = 0x7FFF;
    for (int i = 0; names[i]; ++i) r[0x1C + i] = names[i];
    r[7] = whole ? crc(r + 8, 0x3F0 / 2) : 0x1234;
}
static void arm7(void) { if (lines == when) write7(!half); if (half && lines == when + 300u) { half = 0; write7(1); } }
static int bad, noGround; static const char *own = "";
static void run(const char *what, uint32_t kind, unsigned row, uint32_t flag, uint16_t c0, uint16_t c1, const char *stand, int old, const char *want) {
    static struct { char own[32]; HomeSwitchRequest q; } x; memset(&x, 0, sizeof x); strcpy(x.own, own);
#define q x.q
    memset(area, 0, sizeof area); memset(reg16, 0, sizeof reg16); lines = 0; names = stand; when = 900; half = 1; install.homePages = flag;
    uint32_t close[11] = { 0, 0, 0, 0, 0, 0, 0, 0, HOME_CLOSE_MARK, ~HOME_CLOSE_MARK, 0x80008000u | c0 | (uint32_t)c1 << 16 };
    q.pathBytes = 40; const uint16_t two[2] = { c0, c1 }; homeSwitchPaperSet(&q, two); if (row) homeThenSet(&q, row, 0, 0x12345678u); if (!noGround) homeThenGroundSet(&q, two);
    if (old) write7(1);
    if (!setjmp(done)) endHold(kind == HGA_EXIT_SWITCH ? (const void *)&q : (const void *)(close + 8), kind);
    uint16_t *r = (uint16_t *)(area + 0x800); char name[80] = ""; for (int i = 0; i < 79 && r[0x1C + i]; ++i) name[i] = (char)r[0x1C + i];
    const int ok = !strcmp(name, want) && r[7] == crc(r + 8, 0x3F0 / 2) && r[10] == c0 && r[11] == c1; bad += !ok; printf("%s %s: %s\n", ok ? "ok  " : "BAD ", what, name);
}
#define D "sdmc:/_nds/TWiLightMenu/"
int main(void) {
    const uint32_t F = 1u << 25; const char *m = D "dsimenu.srldr";
    run("Settings", 7, HOME_THEN_SETTINGS, F, 0x1234, 0x0421, m, 0, D "settings.srldr");
    run("manual", 7, HOME_THEN_MANUAL, F, 0x1234, 0x0421, m, 0, D "manual.srldr");
    run("Settings, white page", 7, HOME_THEN_SETTINGS, F, 0x7FFF, 0x7FFF, m, 0, D "settings.srldr");
    run("manual, an old record first", 7, HOME_THEN_MANUAL, F, 0x1234, 0x0421, m, 1, D "manual.srldr");
    run("Settings, an old record first, white", 7, HOME_THEN_SETTINGS, F, 0x7FFF, 0x7FFF, m, 1, D "settings.srldr");
    run("Settings without the flag", 7, HOME_THEN_SETTINGS, 0, 0x1234, 0x0421, m, 0, m);
    noGround = 1; run("Settings, a Home that has not looked", 7, HOME_THEN_SETTINGS, F, 0x1234, 0x0421, m, 0, m); noGround = 0;
    run("another row", 7, HOME_THEN_ROW + 2, F, 0x1234, 0x0421, m, 0, m);
    run("X on a tile", 7, HOME_THEN_X, F, 0x1234, 0x0421, m, 0, m);
    run("a Switch", 7, 0, F, 0x1234, 0x0421, m, 0, m);
    run("a Close", 6, 0, F, 0x1234, 0x0421, m, 0, m);
    run("the ordinary way", 7, HOME_THEN_SETTINGS, F, 0x1234, 0x0421, D "main.srldr", 0, D "main.srldr");
    /* a game that only the restart can start (home_next.h): this loader itself, which stands one folder higher */
    noGround = 1; own = "nds-bootstrap-nightly.nds";
    run("the loader itself", 7, 0, F, 0x1234, 0x0421, m, 0, "sdmc:/_nds/nds-bootstrap-nightly.nds");
    run("the loader itself, an old record first, white", 7, 0, F, 0x7FFF, 0x7FFF, m, 1, "sdmc:/_nds/nds-bootstrap-nightly.nds");
    run("the loader itself, the ordinary way", 7, 0, 0, 0x1234, 0x0421, D "main.srldr", 0, D "main.srldr");
    run("a Close, which names nothing", 6, 0, F, 0x1234, 0x0421, m, 0, m);
    own = "nds-bootstrap-release.nds"; run("the other loader", 7, 0, F, 0x1234, 0x0421, m, 0, "sdmc:/_nds/nds-bootstrap-release.nds");
    own = "TWiLightMenu/settings.srldr"; run("a longer name", 7, 0, F, 0x1234, 0x0421, m, 0, D "settings.srldr");
    puts(bad ? "FAIL" : "PASS"); return bad != 0;
}
''')
subprocess.run(['cc', '-w', '-O1', '-fsanitize=address,undefined', '-I', str(root / 'retail/common/include'), '-o', str(out / 't'), str(out / 't.c')], check=True)
sys.exit(subprocess.run([str(out / 't')]).returncode)
