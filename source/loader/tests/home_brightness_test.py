#!/usr/bin/env python3
"""HGA_SD_BRIGHTNESS (homeGuestAbi.h): the real sdServe and power-chip routines of homeGuestService.c on a chip made up here. A level of
0 to 4 changes register 0x41 and nothing else; any other level, a bus in use and a chip that does not answer change nothing and say so.

  python3 tests/home_brightness_test.py"""
import pathlib, re, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[1]
C = (ROOT / 'retail/cardenginei/arm7/source/homeGuestService.c').read_text()
def between(a, b):
    i = C.index(a); return C[i:C.index(b, i)]
SERVE = between('#ifndef B4DS\nstatic int hgsPm(u8 reg, int value);', "/* The card cache's refill at a Home exit")
CHIP = between('#ifdef KPR_PART\n/* A byte under way', '/* Game-side Power entry.')
TEST = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
#include "homeGuestAbi.h"
#define CALM
struct HopBox { u32 going; };
#define HOP_BOX_AT 0x02477000u
#define HGS_SD_READ 7u
#define HGS_SD_COMMIT 8u
#define HGS_SD_READ_MAX 32u
#define HGS_SD_UNCERTAIN 11u
// The chip: device, register, value as three bytes, each with its acknowledge; `deaf`: that many tries are not answered.
static u8 regs[256], was[256]; static int deaf, touched, stage, reg; static u8 data, control;
struct Data { void operator=(u8 v) { ++touched; data = v; } operator u8() { return data; } } HGS_I2CDATA;
struct Control {
	void operator=(u8 v) {
		++touched; control = v & 0x7F;
		if (v == 0xC2) { stage = 1; if (data == 0x4B) stage = 4; else if (data != 0x4A) stage = 0; if (deaf > 0) { --deaf; stage = 0; } if (stage) control |= 0x10; else control &= ~0x10; }
		else if (v == 0xC0) { if (stage == 1) { reg = data; stage = 2; control |= 0x10; } else if (stage == 2) { regs[reg] = data; stage = 3; control |= 0x10; } else control &= ~0x10; }
		else if (v == 0xE0) { if (stage == 4) stage = 5; }
		else if (v == 0xC5) { control = stage == 3 ? 0x55 : 0x45; if (stage == 5) data = regs[reg]; stage = 0; }
	}
	operator u8() { return control; }
} HGS_I2CCNT;
#define HGS_I2C_PM 0x4A
#define HGS_PM_DELAY 1
static void swiDelay(int) {}
struct HsvA7Private { u32 sdServed, sdRefused, sdErrors, sdSectors, sdWrites, sdWriteSectors, sdWroteAny; };
struct HsvLink { struct { u32 count; } lent; HsvA7Private a7p; struct { u32 seq, held; } keys; struct { u32 pad[3]; } romReq; };
struct HgsRecordWork { u32 uncertain; };
static HomeGuestSd box; static HgsRecordWork work;
#define HSV_RES_SD (&box)
#define HSV_SETTINGS_WORK_ADDR (&work)
static bool sdBufferOk(volatile HsvLink *, u32, u32) { puts("FAIL: the card's part was reached"); exit(1); }
static u32 settingsServe(u32, u32, u32, u32) { return 0; }
static u32 lidSleep() { return 0; }
static int my_sdmmc_sdcard_readsectors(u32, u32, u8 *) { puts("FAIL: the card was read"); exit(1); }
static bool my_sdio_ReadSectors(u32, u32, void *) { puts("FAIL: the card was read"); exit(1); }
#define keySample() 0
#define CARD_WRITE(op) false
#define cardWrite(sector, count, from) 0u
''' + 'CHIP_AND_SERVE' + r'''
static HsvLink link_;
static u32 ask(u32 level) {
	box.req.op = HGA_SD_BRIGHTNESS; box.req.sector = level; box.req.count = 0xDEAD; box.req.buffer = 0xBEEF; ++box.req.seq;
	box.rep.status = 99; touched = 0; for (int i = 0; i < 256; ++i) was[i] = regs[i];
	sdServe(&link_);
	if (box.rep.seq != box.req.seq) { puts("FAIL: no answer"); exit(1); }
	return box.rep.status;
}
static int others() { int n = 0; for (int i = 0; i < 256; ++i) n += i != 0x41 && regs[i] != was[i]; return n; }
static void is(bool ok, const char *what) { if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
int main() {
	link_.lent.count = 1;
#if HOME_HOP
    // While the swap service owns its commands, voice must be left for it.
    // The brightness request below must still reach the power chip.
    link_.romReq.pad[0] = 1;
    box.req.op = HGA_SD_HOP_VOICE; ++box.req.seq; sdServe(&link_);
    is(box.rep.seq != box.req.seq && !touched, "voice left to the swap service");
#endif
    for (int i = 0; i < 256; ++i) regs[i] = u8(i * 7 + 3);
	for (u32 level : {4u, 0u, 1u, 2u, 3u}) is(ask(level) == HGA_SD_OK && regs[0x41] == level && box.rep.sectors == level && !others(), "a level is set, and only that");
	for (u32 level : {5u, 255u, 256u, 0x80000001u, 0xFFFFFFFFu}) is(ask(level) == HGA_SD_BAD_REQUEST && regs[0x41] == 3 && !touched, "no such level: the bus stays alone");
	control = 0x80; is(ask(1) == HGA_SD_BUSY_TIMEOUT && regs[0x41] == 3 && !touched, "a byte under way: the bus stays alone");
	control = 0; deaf = 3; is(ask(1) == HGA_SD_OK && regs[0x41] == 1, "a chip that answers late");
	deaf = 100; is(ask(2) == HGA_SD_BUSY_TIMEOUT && regs[0x41] == 1 && !others(), "a chip that does not answer"); deaf = 0;
	is(hgsPmRead(0x20) == regs[0x20] && hgsPmRead(0x41) == 1 && hgsPmWrite(0x12, 1) && regs[0x12] == 1, "the chip's other registers are read and written as before");
	deaf = 100; is(hgsPmRead(0x20) == -1 && !hgsPmWrite(0x12, 0) && regs[0x12] == 1, "and a chip that does not answer says so"); deaf = 0;
	link_.lent.count = 0; ++box.req.seq; touched = 0; sdServe(&link_); is(!touched && box.rep.seq != box.req.seq, "no visit, no order");
	puts("PASS"); return 0;
}
'''
def run(serve, chip, *flags):
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        # the chip's routines stand behind the server in the file; here the declaration at its top is enough, as there
        (td / 't.cpp').write_text(TEST.replace('CHIP_AND_SERVE', (serve + chip).replace('*(vu8*)0x04004501', 'HGS_I2CCNT')))
        b = subprocess.run(['clang++', '-std=c++17', '-O1', '-w', '-fpermissive', *flags, '-I', str(ROOT / 'retail/common/include'), str(td / 't.cpp'), '-o', str(td / 't')], capture_output=True, text=True)
        if b.returncode: sys.exit('FAIL: does not build\n' + b.stderr[:3000])
        r = subprocess.run([str(td / 't')], capture_output=True, text=True); return r.returncode, r.stdout.strip()
for flags in ([], ['-DKPR_PART=1'], ['-DHOME_HOP=1'], ['-DHOME_HOP=1', '-DKPR_PART=1']):
    rc, said = run(SERVE, CHIP, *flags)
    print(' '.join(flags) or 'game', said)
    if rc: sys.exit(1)
for name, a, b, where in (('any level', ' && sector <= 4', '', 's'), ('the bus is not asked for', '(*(vu8*)0x04004501 & 0x80) ? HGA_SD_BUSY_TIMEOUT : ', '', 's'), ('another register', 'hgsPm(0x41,', 'hgsPm(0x40,', 's')):
    text = SERVE if where == 's' else CHIP
    if text.count(a) != 1: sys.exit('FAIL: the planted fault no longer fits: ' + name)
    rc, said = run(text.replace(a, b) if where == 's' else SERVE, text.replace(a, b) if where == 'c' else CHIP)
    if not rc: sys.exit('FAIL: not caught: ' + name)
    print('planted:', name, '-> caught')
