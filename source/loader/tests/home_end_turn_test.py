#!/usr/bin/env python3
"""home_end_turn_test.py <new folder>
The end of a DSi-mode program that Home has closed (homesupervisor/source/sv_main.c, endDispatch): the other processor's code lies in the main memory, where
this one comes first, so it answers only if the wait for its answer leaves it a turn. The real endDispatch, and a stand-in that answers in such a turn."""
from pathlib import Path
import subprocess, sys
root = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
s = (root / 'retail/homesupervisor/source/sv_main.c').read_text()
def whole(start):
    at = s.index(start); return s[at:s.index('\n}\n', at) + 3]
turn = ''
if 'void letArm7Run(void)' in s:
    at = s.index('static inline void letArm7Run(void)'); turn = s[at:s.index('\n', at) + 1].replace('__asm__ volatile ("")', 'aTurn()')
end = whole('static __attribute__((noinline, optimize("Os") HOP_T)) bool endDispatch(')
for a, b in (('HSV_LINK_BASE', 'BASE'), ('optimize("Os") HOP_T', 'noclone')): end = end.replace(a, b)
code = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "home_supervisor.h"
#define HSV_KEPT 1
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static _Alignas(32) uint8_t page[8192];
#define BASE ((uintptr_t)page)
#define UNCACHED(a) (a)
static uint16_t reg16; static uint32_t reg32;
#define REG16(a) reg16
#define REG32(a) reg32
static HsvLink *hsvLink(void) { return (HsvLink *)page; }
static void hsvDcCleanLine(const volatile void *p) { (void)p; }
static void setPhase9(uint32_t p) { hsvLink()->a9.phase = p; }
static unsigned turns; static uint32_t says;
/* the other side: some hundred turns for its way to the answer */
static void aTurn(void) {
    if (hsvLink()->a9.phase != HSV_A9_END || ++turns < 500) return;
    volatile HsvLinkEndAns *a = (volatile HsvLinkEndAns *)(page + HSV_END_ANS_OFFSET);
    a->seq = hsvLink()->end.seq; a->barrierStatus = says;
}
static void endHold(const void *record, uint32_t kind) { (void)record; CHECK(says == 2 && kind == HGA_EXIT_SWITCH); puts("home end turn: passed"); exit(0); }
''' + turn + end + r'''
int main(void) {
    alarm(5);                                               /* no turn, no answer: it stands for good */
    hsvLink()->a9.seq = 7; says = 1;
    CHECK(!endDispatch(HGA_EXIT_SWITCH, 0) && turns >= 500);  /* refused, the program goes on */
    hsvLink()->a9.seq = 8; turns = 0; says = 2;
    endDispatch(HGA_EXIT_SWITCH, 1);                         /* taken: the last colour until the restart */
    CHECK(!"came back"); return 0;
}
'''
(out / 'end.c').write_text(code)
subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wno-unused', '-I' + str(root / 'retail/common/include'), str(out / 'end.c'), '-o', str(out / 'end')], check=True)
r = subprocess.run([str(out / 'end')])
if r.returncode: sys.exit('home end turn: FAILED (%s)' % ('it waits for ever' if r.returncode == -14 else r.returncode))
