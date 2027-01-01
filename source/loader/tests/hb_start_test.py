#!/usr/bin/env python3
"""hb_start_test.py <new folder>
Homebrew's start routine says where memory ends. The loader makes that end the resident part's start (bootloaderi3/source/hbPatch.c): in the routine of today's
libraries, and in the one of libnds up to 1.8 (a number for DSi mode, the step down for DS mode)."""
from pathlib import Path
import subprocess, sys
root = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
code = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hbPatch.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { N = 0x800, AT = 0x95C / 4, NUMBER = 0xAD4 / 4, BASE = 0x02000000 };
static uint32_t nine[N], seven[N], side[4096];
static HbPlaces to; static HbFound f;
static void run(void) { HbImage a = { nine, BASE, sizeof nine }, b = { seven, 0x037F8000, sizeof seven }; memset(side, 0, sizeof side); hbPatch(&a, &b, &to, &f); }
/* cmp r11, #1; ldreq r8, =number; subne r8, r8, #0xC000; str r8, [r1] */
static void older(uint32_t number) {
	for (unsigned i = 0; i < N; ++i) nine[i] = seven[i] = 0xE1A00000;
	nine[AT] = 0xE35B0001; nine[AT + 1] = 0x059F8000 | ((NUMBER - AT - 3) * 4); nine[AT + 2] = 0x12488903; nine[AT + 3] = 0xE5818000; nine[NUMBER] = number;
}
static uint32_t goesTo(unsigned i) { return BASE + 4 * i + 8 + (uint32_t)((int32_t)(nine[i] << 8) >> 6); }
static bool untouched(uint32_t number) { return nine[AT + 2] == 0x12488903 && nine[NUMBER] == number && !f.end9; }
int main(void) {
	to.handler9 = 0x02F71000; to.handler7 = 0x02F6C100; to.end = 0x02F68000; to.end9 = 0x02F68100; to.side9 = 0x02F69000; to.side = side;
	older(0x02FF0000); run();
	CHECK(f.end9 == 1 && nine[NUMBER] == to.end);
	CHECK(nine[AT + 2] >> 24 == 0x1B && goesTo(AT + 2) == to.end9);                 /* still for DS mode only */
	CHECK(nine[AT] == 0xE35B0001 && nine[AT + 3] == 0xE5818000);
	older(0x02F00000); run(); CHECK(untouched(0x02F00000));                         /* it ends below us already */
	older(0x037F8000); run(); CHECK(untouched(0x037F8000));                         /* no end of this memory */
	older(0x02FF0000); nine[AT + 40] = 0xE59F0000 | ((NUMBER - AT - 42) * 4); run(); CHECK(untouched(0x02FF0000));      /* somebody else means that number, too */
	older(0x02FF0000); nine[AT + 3] = 0xE5828000; run(); CHECK(untouched(0x02FF0000));
	older(0x02FF0000); nine[AT + 2] = 0xE2488903; run();                             /* today's: one step down, always */
	CHECK(f.end9 == 1 && nine[AT + 2] >> 24 == 0xEB && goesTo(AT + 2) == to.end9 && nine[NUMBER] == 0x02FF0000);
	puts("PASS the end of memory in today's start routine and in the older one");
}
'''
c = out / 'hb_start.c'; c.write_text(code); src = root / 'retail/bootloaderi3/source'
subprocess.run(['cc', '-std=gnu11', '-O1', '-g', '-fsanitize=address', '-I', str(src), '-I', str(root / 'retail/common/include'), '-o', str(out / 'hb_start'), str(c), str(src / 'hbPatch.c')], check=True)
subprocess.run([str(out / 'hb_start')], check=True)
