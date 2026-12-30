#!/usr/bin/env python3
"""After the yes to GO (home_hop.h HopBox.going) Home writes nothing to the card any more: the real sdServe of homeGuestService.c. The box is asked only while the hop's
own code is lent and with the box's own address: else that page is the game's card store. With controls that must fail.

  python3 tests/home_card_goes_test.py"""
import pathlib, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[1]
C = (ROOT / 'retail/cardenginei/arm7/source/homeGuestService.c').read_text()
i = C.index('#ifndef B4DS\nstatic int hgsPm(u8 reg, int value);'); SERVE = C[i:C.index("/* The card cache's refill at a Home exit", i)]
TEST = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
#define HOME_HOP 1
#include "homeGuestAbi.h"
#define HGS_SD_READ 7u
#define HGS_SD_COMMIT 8u
#define HGS_SD_READ_MAX 32u
#define HGS_SD_UNCERTAIN 11u
struct HopBox { u32 before[4]; volatile u32 going; }; static HopBox page; static u32 at = 0x02477000u;
static int looked; static const volatile HopBox *boxAt() { ++looked; return &page; }
#define HOP_BOX_AT 0x02477000u
struct HsvA7Private { u32 sdServed, sdRefused, sdErrors, sdSectors, sdWrites, sdWriteSectors, sdWroteAny; };
struct HsvLink { struct { u32 count; } lent; HsvA7Private a7p; struct { u32 seq, held; } keys; struct { u32 pad[3]; } romReq; };
struct HgsRecordWork { u32 uncertain; };
static HomeGuestSd box; static HgsRecordWork work; static int wrote, kept;
#define HSV_RES_SD (&box)
#define HSV_SETTINGS_WORK_ADDR (&work)
static bool sdBufferOk(volatile HsvLink *, u32, u32) { return true; }
static u32 settingsServe(u32, u32, u32, u32) { ++kept; return 0; }
static u32 lidSleep() { return 0; }
static bool my_sdio_ReadSectors(u32, u32, void *) { return true; }
#define keySample() 0
#define CALM
#define CARD_WRITE(op) ((op) == HGA_SD_WRITE)
static u32 cardWrite(u32, u32, const u8 *) { ++wrote; return 0; }
static int hgsPm(u8, int) { return 0; }
SERVE_HERE
static HsvLink L;
static u32 ask(u32 op) { box.req.op = op; box.req.sector = 900; box.req.count = 1; box.req.buffer = 64; ++box.req.seq; box.rep.status = 99; sdServe(&L); return box.rep.status; }
static void is(bool ok, const char *what) { if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
int main() {
	L.lent.count = 1;
	page.going = 1; L.romReq.pad[1] = at;                      /* (the address may still stand there from a visit before) */
	is(ask(HGA_SD_WRITE) == 0 && wrote == 1 && !looked, "no hop: the page is the game's and is not looked at");
	L.romReq.pad[0] = 0x02000000; L.romReq.pad[1] = 0x1234; is(ask(HGA_SD_WRITE) == 0 && wrote == 2 && !looked, "lent to something else");
	L.romReq.pad[1] = at; page.going = 0; is(ask(HGA_SD_WRITE) == 0 && wrote == 3 && looked == 1, "a hop, nothing chosen");
	page.going = 1; const u32 refused = L.a7p.sdRefused;
	is(ask(HGA_SD_WRITE) == HGA_SD_WRITES_OFF && wrote == 3 && L.a7p.sdRefused == refused + 1, "chosen: no write any more, and it is counted");
	is(ask(HGS_SD_COMMIT) == 0 && kept == 1, "Home's settings still are kept"); is(ask(HGA_SD_READ) == 0, "and it still reads");
	puts("home_card_goes_test: ok"); return 0;
}
'''
def run(serve):
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td); a = '((const volatile HopBox *)HOP_BOX_AT)'; assert serve.count(a) == 1
        (td / 't.cpp').write_text(TEST.replace('SERVE_HERE', serve.replace(a, 'boxAt()').replace('*(vu8*)0x04004501', '0')))
        b = subprocess.run(['clang++', '-std=c++17', '-O1', '-w', '-fpermissive', '-I', str(ROOT / 'retail/common/include'), str(td / 't.cpp'), '-o', str(td / 't')], capture_output=True, text=True)
        if b.returncode: sys.exit('FAIL: does not build\n' + b.stderr[:3000])
        r = subprocess.run([str(td / 't')], capture_output=True, text=True); return r.returncode, r.stdout.strip()
rc, said = run(SERVE); print(said)
if rc: sys.exit(1)
for a, b in (('goes ? HGA_SD_WRITES_OFF : ', ''), ('(L)->romReq.pad[0] && ', ''), ('(L)->romReq.pad[1] == HOP_BOX_AT && ', '')):
    if SERVE.count(a) != 1: sys.exit('FAIL: the planted fault no longer fits: ' + a)
    if not run(SERVE.replace(a, b))[0]: sys.exit('FAIL: not caught without: ' + a)
print('home_card_goes_test: ok, 3 controls fail')
