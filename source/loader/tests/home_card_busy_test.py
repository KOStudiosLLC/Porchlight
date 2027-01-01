#!/usr/bin/env python3
"""home_card_busy_test.py <new folder>
The resident part's own look at the memory card's controller (homekeeper/source7/k7_main.c, cardBusy): a tap waits for a transfer, not for a note that a
driver left standing in the status. The real functions, on stand-in registers."""
from pathlib import Path
import subprocess, sys
root = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
s = (root / 'retail/homekeeper/source7/k7_main.c').read_text()
part = s[s.index('#define SD16(a)'):s.index('static const u16 sdPlace[]')]
for a, b in (('(*(vu16*)(0x04004800 + (a)))', 'sd[(a) / 2]'), ('(*(vu32*)(0x04004104 + 4 * (i)))', 'ndma[i]'), ('*(vu32*)0x04000218', 'ie2'), ('*(vu32*)0x0400021C', 'if2')):
    assert part.count(a) == 1, a
    part = part.replace(a, b)
code = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "home_supervisor.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef volatile uint16_t vu16; typedef volatile uint32_t vu32;
#define BIT(n) (1u << (n))
static u16 sd[0x200], writes; static u32 ndma[28], ie2, if2; static HsvLink link;
#undef HSV_LINK_BASE
#define HSV_LINK_BASE ((uintptr_t)&link)
''' + part + r'''
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { READ = 0x3C12, WRITE = 0x2C19, READY = 0x0100, ROOM = 0x0200, WORKS = 0x4000, FULL = 0x0100, SOME = 0x0200 };
static void at(u16 command, u32 place, u16 status) { sd[0] = command; sd[2] = (u16)place; sd[3] = (u16)(place >> 16); sd[0x1E / 2] = status; }
static void words(bool on, u16 flags) { sd[0x100 / 2] = (u16)(on ? 2 : 0) | flags; sd[0xD8 / 2] = on ? 2 : 0; }
static u32 place = 0x1000;
static unsigned wait(unsigned most) { unsigned n = 0; while (n < most) { link.a7.retries = n; cardWatch(); if (!cardBusy()) break; ++n; } link.a7.retries = 0; return n; }   /* pictures a tap is put off */
int main(void) {
	/* nothing under way */
	words(false, 0); at(READ, ++place, 0); CHECK(wait(9) == 0);
	/* a write is long over, its "a block may come" was never taken back, and reads came behind it (WordleDS) */
	at(READ, ++place, ROOM); CHECK(wait(9) == 0);
	at(WRITE, ++place, ROOM); CHECK(wait(9) == 0);
	/* a driver that moves its data by words looks at that buffer only: both notes stand for ever, while it goes on reading */
	words(true, 0);
	for (unsigned n = 0; n < 40; ++n) { at(READ, ++place, READY | ROOM); CHECK(wait(9) == 0); }
	/* and what really waits there is waited for */
	words(true, FULL | SOME); at(READ, ++place, 0); cardWatch(); CHECK(cardBusy());
	words(true, SOME); CHECK(cardBusy());
	words(true, 0); CHECK(!cardBusy());
	/* by halfwords: the note is the block */
	words(false, 0); at(READ, ++place, READY); cardWatch(); CHECK(cardBusy());
	sd[0x1E / 2] = 0; CHECK(!cardBusy());
	/* unless it stands there at every try: left over as well, also while the program goes on reading; the next tap looks anew */
	at(READ, ++place, READY); { const unsigned n = wait(99); CHECK(n == 4); }
	at(READ, ++place, READY); cardWatch(); CHECK(cardBusy());
	/* the controller at work: as long as it takes, reading or writing, whatever stands there */
	at(READ, ++place, WORKS); CHECK(wait(99) == 99);
	at(WRITE, ++place, WORKS | ROOM); CHECK(wait(99) == 99);
	sd[0x1E / 2] = ROOM; CHECK(wait(9) == 0);
	/* and a read that was at work for long has its whole time for the last block */
	at(READ, ++place, WORKS); wait(50); sd[0x1E / 2] = READY; cardWatch(); CHECK(cardBusy());
	/* as before: its interrupt is about to come, a channel waits for it, a command of finding the card */
	at(READ, ++place, 0); ie2 = if2 = 0x100; CHECK(wait(9) == 9); ie2 = 0; CHECK(!cardBusy());
	ndma[6] = 0x88000000; CHECK(wait(9) == 9); ndma[6] = 0; CHECK(!cardBusy());
	at(0x0437, ++place, 0); CHECK(wait(9) == 9);
	puts("PASS a tap waits for the card's transfers, not for notes that were left standing");
}
'''
f = out / 'home_card_busy.c'; f.write_text(code)
subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wno-unused-function', '-fsanitize=address,undefined', '-I', str(root / 'retail/common/include'), '-o', str(out / 'home_card_busy'), str(f)], check=True)
subprocess.run([str(out / 'home_card_busy')], check=True)
