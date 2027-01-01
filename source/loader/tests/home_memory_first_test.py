#!/usr/bin/env python3
"""home_memory_first_test.py <new folder>
Who comes first at the main memory while Home holds a DSi-mode program (cardenginei/arm9/source/homeGuestHook.c, memoryTake): the first processor from the
call to the other side on, until the program goes on with its own setting. The real homeGuestIpcPre9 of the resident part, on stand-in registers."""
from pathlib import Path
import subprocess, sys
root = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
s = (root / 'retail/cardenginei/arm9/source/homeGuestHook.c').read_text()
end = s.index('#ifdef KPR_PART\nbool homeGuestHook(void) {')
start = s.rindex('#ifdef KPR_PART', 0, s.index('#define HG_VCOUNT')) if '#define HG_EXMEMCNT' in s else s.index('#define HG_VCOUNT')
part = s[start:s.rindex('#endif', 0, end)]
for a, b in (('(*(vu16*)0x04000204)', 'exmem'), ('(*(vu16*)0x04000006)', 'line')):
    part = part.replace(a, b)
code = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "home_supervisor.h"
#include "home_hud.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef volatile uint16_t vu16; typedef volatile uint32_t vu32;
#define KPR_PART 1
#undef HOME_HUD
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static union { HsvLink link; uint8_t room[4096]; } page;
#define link page.link
#undef HSV_LINK_BASE
#define HSV_LINK_BASE ((uintptr_t)&page)
static u16 exmem, line = 192, sync; static unsigned calls; static bool quiet = true, handled, sees;
/* every call to the other side: from here on it may wait for this one, out of the main memory */
static u16 *call(void) { CHECK(!(exmem & 0x8000)); ++calls; return &sync; }
#define HG_IPC_SYNC (*call())
typedef struct { int none; } Htp9Start;
static void kprStarting(void) {} static bool kprLinesSeen(void) { return false; } static bool kprWanted(u32 b) { (void)b; return true; } static bool kprLinesReady(u32 q) { (void)q; return true; }
static bool homeGuestRequested(void) { return link.a7.phase == HSV_A7_REQUEST; } static bool homeGuestQuiet9(void) { return quiet; }
static void homeGuestLineDrop(const volatile void *p) { (void)p; } static void homeGuestLineWriteBack(volatile void *p) { (void)p; }
static bool htp9Start(Htp9Start *h) { (void)h; return true; } static bool htp9Pause(const Htp9Start *h) { (void)h; return true; } static void htp9Legacy(u32 w) { (void)w; } static void htp9After(void) {}
static void homeGuestTimersFreeze(void) {} static void homeGuestTimersRestore(void) {}
/* the visit */
static bool homeGuestHook(void) { CHECK(!(exmem & 0x8000)); sees = true; return handled; }
''' + part + r'''
static void tap(void) { link.a7.seq++; link.a7.phase = HSV_A7_REQUEST; }
int main(void) {
	const u32 bios[6] = { 0 };
	for (unsigned n = 0; n < 2; ++n) {                      /* the setting of most programs, and the other one */
		const u16 was = n ? 0x6880 : 0xE880;
		exmem = was;
		CHECK(!homeGuestIpcPre9(bios) && exmem == was && !calls);         /* no tap: nothing is touched */
		tap(); handled = true; sees = false;
		CHECK(homeGuestIpcPre9(bios) && sees && calls && exmem == was);   /* a visit, and the program has its own again */
		link.a7.phase = HSV_A7_IDLE; calls = 0;
		/* the other side does not come at once: it may stand and wait for the next interrupt, so the memory stays ours */
		tap(); handled = false;
		CHECK(!homeGuestIpcPre9(bios) && exmem == 0x6880);
		exmem = was;                                            /* the program writes the word itself meanwhile */
		CHECK(!homeGuestIpcPre9(bios) && calls >= 2 && exmem == 0x6880);  /* called again */
		quiet = false; CHECK(!homeGuestIpcPre9(bios)); quiet = true;
		link.a7x.pausedSeq = link.a7.seq; handled = true;
		CHECK(homeGuestIpcPre9(bios) && exmem == was);
		link.a7.phase = HSV_A7_IDLE; calls = 0;
	}
	puts("PASS the first processor comes first at the main memory for the whole visit, and the program's own setting comes back");
}
'''
f = out / 'home_memory_first.c'; f.write_text(code)
subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wno-unused-function', '-Wno-unused-variable', '-fsanitize=address,undefined', '-I', str(root / 'retail/common/include'), '-o', str(out / 'home_memory_first'), str(f)], check=True)
subprocess.run([str(out / 'home_memory_first')], check=True)
