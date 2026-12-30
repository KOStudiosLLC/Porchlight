// Guest Home start-up and shutdown: what Calico's crt0Startup() and
// systemStartup() do for a normal program, minus everything that would touch
// the paused game's world. Contract: homeGuestAbi.h (ABI 2.1) sections 4-7.
//
// Normal Calico start-up             Guest start-up
// -----------------------------      -------------------------------------------
// CP15 control register, TCMs        not touched (the supervisor owns CP15)
// crt0SetupMPU()                     not called (the session MPU is the supervisor's)
// exception vectors in ITCM          none: IRQs arrive through the BIOS, and
//                                    [DTCM+3FFCh] = header.irqEntry
// PXI sync with the ARM7, 134 MHz    none: the ARM7 is nds-bootstrap's; the clock
//                                    is whatever boot->flags says
// clear DMA 0-3, timers 0-3, NDMA    not touched (the supervisor stopped the
//                                    timers; DMA only in boot->dmaFree)
// EXMEMCNT slot/RAM priority         not touched (later for a row at a time: graphics/memoryFirst.h)
// load lists (TCM/main copies)       one copy: the image's initialised data from
//                                    the arena into lent memory, every entry
// clear BSS                          same, every entry (lent memory is not zeroed)
// newlib heap from linker symbols    the lent ranges (hgHeap.c)
// REG_IE=0, REG_IF=~0, IME=1         IE starts at 0 (ABI); IF is only ever written
//                                    to acknowledge the guest's own sources
// _threadInit()                      same
// _pxiInit()                         none (PXI is a guest stub: no peer)
// systemStartup(): POWCNT, display   none of it; the VBlank IRQ through DISPSTAT's
//   registers, VRAM unmap, pmInit    enable bit only (put back at exit)
// argv from 0x02FFFE70               argv[0] = boot->menuPath, never empty
// exit(): PXI reset handshake        hgExit(): return to the supervisor
#include <calico/types.h>
#include <calico/arm/common.h>
#include <calico/arm/cache.h>
#include <calico/system/irq.h>
#include <calico/system/thread.h>
#include <calico/nds/irq.h>
#include <calico/nds/lcd.h>
#include <calico/nds/dma.h>
#include <calico/nds/timer.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/iosupport.h>
#include "homeGuestAbi.h"
#include "homeGuestRuntime.h"
#include "common/homeGuestFixed.h"
#include "hgInternal.h"
#include "homeGuestReopen.h"

// hgEntry.s cannot include homeGuestAbi.h (C only); its copies must agree.
#include "hgAbiAsm.h"
_Static_assert(HGA_ASM_GUEST_MAGIC == HGA_GUEST_MAGIC, "hgAbiAsm.h: guest magic");
_Static_assert(HGA_ASM_BOOT_MAGIC == HGA_BOOT_MAGIC, "hgAbiAsm.h: boot magic");
_Static_assert(HGA_ASM_ABI_MAJOR == HGA_ABI_MAJOR && HGA_ASM_ABI_MINOR >= 4 && HGA_ASM_ABI_MINOR <= HGA_ABI_MINOR,
               "hgAbiAsm.h: the image says a minor version between 4 and the header's");
// A hardware session (2.5, section 6c) is asked for by the image's flag: only a build that draws with the
// console's engines may set it, it says minor 5, and it never asks for a writable arena.
#if (HG_GUEST_FLAGS) & HGA_GUEST_F_HARDWARE
#ifndef HOME_GUEST_HW
#error "HGA_GUEST_F_HARDWARE is for a guest built with HOME_GUEST_HW=1"
#endif
_Static_assert(HGA_ASM_ABI_MINOR >= 5 && !((HG_GUEST_FLAGS) & HGA_GUEST_F_ARENA_RW), "a hardware session: minor 5, no writable arena");
#endif
_Static_assert(HGA_ASM_GUEST_BASE == HGA_GUEST_BASE, "hgAbiAsm.h: guest base");
_Static_assert(HGA_ASM_LENT_HI_BASE == HGA_LENT_HI_BASE, "hgAbiAsm.h: lent_hi base");
_Static_assert(offsetof(HomeGuestBoot, magic) == HGA_ASM_BOOT_OFF_MAGIC, "hgAbiAsm.h: magic");
_Static_assert(offsetof(HomeGuestBoot, abiMajor) == HGA_ASM_BOOT_OFF_ABI_MAJOR, "hgAbiAsm.h: abiMajor");
_Static_assert(offsetof(HomeGuestBoot, lentCount) == HGA_ASM_BOOT_OFF_LENT_COUNT, "hgAbiAsm.h: lentCount");
_Static_assert(offsetof(HomeGuestBoot, lent) == HGA_ASM_BOOT_OFF_LENT0, "hgAbiAsm.h: lent[0]");
_Static_assert(HG_ASM_FAULT_BAD_BOOT == HG_FAULT_BAD_BOOT, "hgAbiAsm.h: fault code");
_Static_assert(sizeof(HomeGuestHeader) == 64, "the header hgEntry.s lays out is 64 bytes");

// Replaces startup.crt0.o's definition (that member is not linked in a guest).
bool g_isTwlMode;

// Calico's own IRQ bookkeeping word (normally at DTCM+3FF8h, the BIOS's word;
// in a guest it is the guest's, in lent memory, and the game's stays untouched).
volatile IrqMask __irq_flags;

// Read by the IRQ entry (irq_handler.32.s, CALICO_GUEST_MODE).
u32 __hg_irq_owned;
volatile u32 __hg_irq_count;
volatile u32 __hg_irq_strays;
volatile u32 __hg_vblank_count;
volatile uint32_t hgVisit[128];

HgFixedCopy __hg_fixed;

// The return address of the last allocation the heap refused (hgNew.cpp): the
// report's failCaller (ABI 2.2), so a budget that is too small names its user.
u32 __hg_alloc_fail_caller;

extern char __hg_data_lma[], __hg_data_start[], __hg_data_end[];
extern char __hg_bss_start[], __hg_bss_end[];
extern char __hg_lent_end[];
extern u32 __hg_stack_svc_lo[], __hg_stack_irq_lo[];
extern void __libc_init_array(void);
extern int main(int argc, char **argv);
void _threadInit(void);
MK_NORETURN void __hg_leave(u32 code);

typedef struct HgSession {
	const HomeGuestBoot *boot;
	const u16 *pausedFrame;
	u16 dispstatAtEntry;
	bool started;          // the hardware state below is ours to put back
	bool leaving;
	bool canaries;         // the stack canaries are written
	u32 framesShown;
	u32 exitDetail;        // for exits through main()/exit()
	char menuPath[256];
	char *argv[2];
} HgSession;

static HgSession s_hg;
static u32 s_previousHigh, s_previousTop, s_previousFailures;
#ifdef HOME_GUEST_HW
// Not in .data or the BSS. A real entry never consults these leftovers:
// only __hg_reopen can pass the address of the private copy.
static struct {
	HomeGuestBoot boot;
	const HomeGuestBoot *owner;
	u32 high, top, failures, frames;
	bool photo;
} s_reopen __attribute__((section(".hg_keep"), aligned(32)));
bool hgReopened(void) { return s_hg.boot == &s_reopen.boot; }
bool hgReopenedPhoto(void) { return hgReopened() && s_reopen.photo; }
#endif
const HomeGuestBoot *hgLoaderBoot(void)
{
#ifdef HOME_GUEST_HW
	if (hgReopened()) return s_reopen.owner;
#endif
	return s_hg.boot;
}

const HomeGuestBoot *hgBoot(void)
{
	return s_hg.boot;
}

const uint16_t *hgPausedFrame(void)
{
	return s_hg.pausedFrame;
}

void hgNoteFrameShown(void)
{
	s_hg.framesShown++;
}

void hgSetExitDetail(u32 detail)
{
	s_hg.exitDetail = detail;
}

// Leaving from the VBlank interrupt (homeGuestRuntime.h): the interrupt only
// asks. The exit is taken in SYS mode by the first thread at a point where
// nothing of the guest's is in flight outside it: no SD request the ARM7 could
// still be answering into lent memory (the card cache the game gets back).
static volatile u32 s_leaveAsked, s_leaveCode, s_leaveDetail, s_leaveAt;

void hgRequestLeave(u32 code, u32 detail)
{
	if (s_leaveAsked)
		return;
	s_leaveCode = code;
	s_leaveDetail = detail;
	s_leaveAt = __hg_vblank_count;
	s_leaveAsked = 1;
}

bool hgLeaveRequested(void)
{
	return s_leaveAsked != 0;
}

void hgLeaveIfSafe(void)
{
	if (!s_leaveAsked)
		return;
	const u32 irq = armIrqLockByPsr();
	if (hgSdBusy() || (hgSdUnfinished() && __hg_vblank_count - s_leaveAt < 120u)) {   // (two seconds at the most: a change cut off is put right as after a power cut)
		armIrqUnlockByPsr(irq);
		return;   // hgSd.c leaves when its reply is in, or the next vertical blank
	}
	hgExit(s_leaveCode, s_leaveDetail);
}

// ---- 2.6, section 6d: the kept guest ------------------------------------------------------------
#if defined(HOME_GUEST_HW) && (HG_SAYS_ABI_MINOR >= 6 || defined(HG_TEST_KEEP_STANDIN))
#define HG_KEEP_BUILT 1
#ifndef HG_KEEP_PLAIN
#define HG_KEEP_PLAIN 0x7BDAu          // the plain colour at a fresh start, until the theme's is known
#endif
u32 __hg_go_on(const HomeGuestBoot *boot);
const HomeGuestBoot *__hg_aside(u32 code);
HomeGuestAside hgAsideBlock;           // in the BSS: the write window
u16 hgKeepRows[256 * 192] __attribute__((aligned(32)));   // keep->rows: the photo as plain rows (the loader's working room)
// The photo plans are filled in by the image's own video code (zero: no photo wanted yet).
u32 hgLowerRows;                       // keep->lower: the memory the menu lends for the lower screen's picture at a press, 0: none
const HomeGuestKeep __hg_keep_plan __attribute__((used, aligned(4))) = {
	.lower = (u32)&hgLowerRows,
	.magic = HGA_KEEP_MAGIC,
	.goOn = (u32)__hg_go_on,
	.aside = (u32)&hgAsideBlock,
	.rows = (u32)hgKeepRows,
	.mainOnTop = 0,
	.plain = HG_KEEP_PLAIN,
	// [0] the game's main picture on the top screen: Home's own top picture's twelve sprites (topSprites.h:
	// block D as the second engine's sprite memory, the pieces after the marks' 16 KiB, places 116..127).
	// [1] on the bottom, the game's own lower picture (HGA_DISP_BELOW): the last 96 KiB of block B, behind the first row of the page's own twelve
	// sprites, the last third first (draw2d.cpp, the leaf), places 80..91 (SELECT's, never up at Home's top level).
#define HG_PIECE(b) { (u16)((((b) >> 2) * 64) | 0x0C00), (u16)((((b) & 3) * 64) | 0xC000), (u16)((0x80 + (b) * 0x40) | 0x0C00 | 0xF000) }
#define HG_PIECE1(b) { (u16)((((b) >> 2) * 64) | 0x0C00), (u16)((((b) & 3) * 64) | 0xC000), (u16)((0x200 + ((3 - ((b) >> 2)) * 4 + ((b) & 3)) * 0x20) | 0x0C00 | 0xF000) }
	.photo = {{.pieces = 0x06604000u, .blockWord = 0x84u | 3u << 8, .dispcnt = 0x00211050u, .engine = 1, .oamFirst = 116,
	           .oam = {HG_PIECE(0), HG_PIECE(1), HG_PIECE(2), HG_PIECE(3), HG_PIECE(4), HG_PIECE(5),
	                   HG_PIECE(6), HG_PIECE(7), HG_PIECE(8), HG_PIECE(9), HG_PIECE(10), HG_PIECE(11)}},
	          {.pieces = 0x06428000u, .blockWord = 0x8Au | 1u << 8, .dispcnt = 0x00611050u, .engine = 0, .oamFirst = 80,
	           .oam = {HG_PIECE1(0), HG_PIECE1(1), HG_PIECE1(2), HG_PIECE1(3), HG_PIECE1(4), HG_PIECE1(5),
	                   HG_PIECE1(6), HG_PIECE1(7), HG_PIECE1(8), HG_PIECE1(9), HG_PIECE1(10), HG_PIECE1(11)}}},
};
u16 hgAsideLowColour, hgAsideTopColour;
bool hgScreenBelow(void) { const HomeGuestBoot *b = hgBoot(); return b && (b->displayFlags & HGA_DISP_BELOW); }      // the game's lower picture stands by photo[1]
// Those rows from the photo's pieces: a fresh start cleared Home's own memory after the loader had left them in it, and the
// pieces still hold the same dots.
void hgKeepRowsFrom(u32 pieces)
{
	for (u32 y = 0; y < 192; y++)
		for (u32 x = 0; x < 4; x++)
			armCopyMem32(hgKeepRows + y * 256 + x * 64, (const void *)(uintptr_t)(pieces + ((y >> 6) * 4 + x) * 0x2000 + (y & 63) * 128), 128);
}
__attribute__((weak)) void hgHwAsideBack(void) { *(vu16 *)0x05000000u = hgAsideLowColour; }
__attribute__((weak)) void hgHwVisitAgain(void) {}
static u32 s_asidePhoto;
static u16 s_asidePlain;
static u16 s_keptPal0[2];
#ifdef HOME_GUEST_HW
#define HG_SCREEN_WORDS { (vu32 *)0x04000000u, (vu32 *)0x04001000u, (vu16 *)0x05000400u, (vu8 *)0x04000241u, (vu16 *)0x04000304u, 0, 0 }
HgScreenWords hgScreenWords = HG_SCREEN_WORDS;
static struct { u32 dispcnt[2]; u16 plainSub, exchange; u8 vramcntB; } s_stands;   // what they would be, while the loader's picture stands
static void hgScreenWordsFor(const HomeGuestBoot *b)
{
	static const HgScreenWords real = HG_SCREEN_WORDS;
	hgScreenWords = real;
#if HG_SAYS_ABI_MINOR >= 9
	if (b->abiMinor >= 9u && (b->flags & HGA_BOOT_PAGE)) {
		s_stands.dispcnt[0] = HGA_HW_DISPCNT_ENTRY;
		s_stands.vramcntB = 0;
		hgScreenWords.dispcnt = &s_stands.dispcnt[0];
		hgScreenWords.vramcntB = &s_stands.vramcntB;
		hgScreenWords.page = 1;
		return;
	}
#endif
	if (!(b->flags & HGA_BOOT_STANDS))
		return;
	s_stands.dispcnt[0] = s_stands.dispcnt[1] = HGA_HW_DISPCNT_ENTRY;
	s_stands.exchange = *(vu16 *)0x04000304u;
	hgScreenWords.dispcnt = &s_stands.dispcnt[0];
	hgScreenWords.dispcntSub = &s_stands.dispcnt[1];
	hgScreenWords.plainSub = &s_stands.plainSub;
	hgScreenWords.vramcntB = &s_stands.vramcntB;
	hgScreenWords.exchange = &s_stands.exchange;
	hgScreenWords.stands = 1;
}
// In a vertical blank, by the menu's side (d2PageOver), while nobody is in the middle of a change to them.
void hgScreenPageOver(void)
{
	if (!hgScreenWords.page)
		return;
	hgScreenWords.vramcntB = (vu8 *)0x04000241u;
	hgScreenWords.dispcnt = (vu32 *)0x04000000u;
	*hgScreenWords.vramcntB = s_stands.vramcntB;
	*hgScreenWords.dispcnt = s_stands.dispcnt[0];
	hgScreenWords.page = 0;
}
#endif
void hgAsidePhoto(u32 rows, u16 plain) { s_asidePhoto = rows; s_asidePlain = plain; }
#else
#define HG_KEEP_BUILT 0
#endif

// The IRQ sources this runtime can own (VBlank for frame pacing, timers 2/3
// for Calico ticks; HBlank and VCount are in the ABI's base set but nothing in
// the guest uses them yet).
#define HG_IRQ_RUNTIME (IRQ_VBLANK | IRQ_HBLANK | IRQ_VCOUNT | IRQ_TIMER2 | IRQ_TIMER3)

#define HG_WANTS_TIMERS ((HG_GUEST_FLAGS) & HGA_GUEST_F_TIMERS23)

static bool hgRangeOk(const HomeGuestRange *r)
{
	return r->start < r->end && !(r->start & 31) && !(r->end & 31)
		&& r->start >= HGA_LENT_LO_BASE && r->end <= HGA_LENT_HI_END;
}

// Stack canaries (ds9_guest.ld): the lowest 32 bytes of the SVC and IRQ stacks.
// An overflow of either reaches them first; exit checks them. (The main
// thread's stack sits on the read-only arena: its overflow aborts.)
#define HG_CANARY_WORDS 8u

static u32 hgCanaryWord(u32 i)
{
	return 0x57AC4E00u | i; // no word of it may look like an address (the image check)
}

static void hgCanaryWrite(u32 *lo)
{
	for (u32 i = 0; i < HG_CANARY_WORDS; i++)
		lo[i] = hgCanaryWord(i);
}

static bool hgCanaryIntact(const u32 *lo)
{
	for (u32 i = 0; i < HG_CANARY_WORDS; i++) {
		if (lo[i] != hgCanaryWord(i))
			return false;
	}
	return true;
}

// Everything the supervisor told us that the runtime relies on. The assembly
// entry already checked magic, major version and lent[0] before touching
// lent memory; this is the full check. 0 = fine, else the reason (exitDetail).
static u32 hgCheckBoot(const HomeGuestBoot *b)
{
	// A 2.5 loader's block ends before gameScroll (2.6); those four values are read only with HGA_BOOT_SCROLL.
	if (b->bytes < offsetof(HomeGuestBoot, gameScroll))
		return 3;
	if (b->lentCount == 0 || b->lentCount > HGA_LENT_MAX)
		return 4;
	for (u32 i = 0; i < b->lentCount; i++) {
		const HomeGuestRange *r = &b->lent[i];
		if (!hgRangeOk(r))
			return 5;
		// none may reach the arena or the supervisor's reserve
		if (r->start < HGA_ARENA_END && r->end > HGA_ARENA_BASE)
			return 6;
		if (r->start < HGA_SV_RESERVE_BASE + HGA_SV_RESERVE_BYTES && r->end > HGA_SV_RESERVE_BASE)
			return 7;
		// pairwise disjoint (the ABI lists lent[0] = lent_hi first, then the rest)
		for (u32 j = 0; j < i; j++) {
			if (r->start < b->lent[j].end && b->lent[j].start < r->end)
				return 8;
		}
	}
	if (b->lent[0].start != HGA_LENT_HI_BASE || b->lent[0].end < (u32)__hg_lent_end)
		return 9;
	// the key sample: one aligned cache line, in the uncached alias (2.1) or,
	// from 2.2, the arena (cached alias; hgService.c invalidates it per read)
	const bool uncached = b->keysAddress >= 0x0C000000u && b->keysAddress < 0x0D000000u;
	const bool arena = b->abiMinor >= 2 && b->keysAddress >= HGA_ARENA_BASE && b->keysAddress < HGA_ARENA_END;
	if ((!uncached && !arena) || (b->keysAddress & 31))
		return 10;
	if (!(b->irqAllowed & IRQ_VBLANK))
		return 11;
	if (HG_WANTS_TIMERS && !(b->flags & HGA_BOOT_TIMERS23))
		return 12;
	return 0;
}

// The copies HG_RELOC() reads (homeGuestFixed.h). Values the supervisor did
// not mark valid read as zero, like a fresh console's unset settings.
static void hgFillFixed(const HomeGuestBoot *b)
{
	HgFixedCopy *f = &__hg_fixed;
	f->valid = b->fixedValid;
	if (b->fixedValid & HGA_FIXED_DSI_SETTINGS)
		memcpy(f->twlSettings, b->dsiSettings, sizeof(f->twlSettings));
	if (b->fixedValid & HGA_FIXED_PERSONAL)
		memcpy(f->personalData, b->personalData, sizeof(f->personalData));
	if (b->fixedValid & HGA_FIXED_BACKLIGHT)
		f->backlightLevel = b->backlightLevel;
	// 0x02FFE1A0 is the menu's OWN DSi-header MBK word; the ABI's mbkWord is the
	// loader's (ABI caveat a), so the guest carries the menu's value itself.
	f->twlHeaderMbk = HG_MENU_TWL_HEADER_MBK;
	// 0x02FFFDF0 reads 0 when the ARM7 SCFG is locked, which is always true in a
	// DS-mode session; an unknown value is taken as locked.
	f->twlScfgBackup = ((b->fixedValid & HGA_FIXED_SCFG7) && !b->arm7ScfgLocked) ? 1u : 0u;
}

// Keep the exact capture before data/BSS initialization and before present2
// can consume its VRAM bank. This tail is reserved from the declared heap
// below; constructors and subsequent allocations cannot overwrite it.
// No globals here: the session's data and BSS have not been initialized.
#ifdef HG_ENTRY_BEAT
__attribute__((noinline)) static u16 *hgEntryCapture(const HomeGuestBoot *b)
{
	if (b->abiMinor < 2 || b->firstFrameShown || !b->gameFrame || b->gameFrameBank > 3 ||
	    b->gameFrame != HGA_VRAM_LCDC(b->gameFrameBank) || !b->present ||
	    HG_HEAP_BUDGET_BYTES <= HGA_FRAME_BYTES)
		return NULL;
	const u32 base = ((u32)__hg_lent_end + 31u) & ~(u32)31u;
	if (base < (u32)__hg_lent_end || base < b->lent[0].start || base > b->lent[0].end ||
	    HGA_FRAME_BYTES > b->lent[0].end - base)
		return NULL;
	u16 *frame = (u16 *)base;
	const vu32 *dispcapcnt = (const vu32 *)0x04000064;
	const volatile u16 *cap = (const volatile u16 *)b->gameFrame;
	for (u32 y = 0; y < 192; y++) {
		for (;;) {
			if (!(*dispcapcnt & 0x80000000u))
				break;
			const u32 v = REG_VCOUNT;
			if (v < 192 && v > y)
				break;
		}
		for (u32 x = 0; x < 256; x++)
			frame[y * 256 + x] = cap[y * 256 + x];
	}
	// Exact pixels, including the first/last rows. The old six-row lift lost
	// those rows and left an unowned scratch buffer for the later transition.
	((HomeGuestPresent)(uintptr_t)b->present)(frame);
	return frame;
}
#endif

// Clearing Home's memory takes more than two refreshes. While a picture of the loader's stands, its last beads fly on
// meanwhile (menuHome.cpp): one step in each blank. Nothing in it may use a global.
__attribute__((weak)) u32 hgStandsStep(void) { return 0; }
static void hgClear(const HomeGuestBoot *boot)
{
	const bool stands = boot && boot->magic == HGA_BOOT_MAGIC && (boot->flags & HGA_BOOT_STANDS);
	bool was = REG_VCOUNT >= 192;
	for (char *at = __hg_bss_start; at < __hg_bss_end;) {
		const u32 left = (u32)(__hg_bss_end - at);
		u32 bytes = left < 8192 ? left : 8192;
#ifdef HG_KEEP_BUILT
		// A normal start clears everything. Only a restart within this
		// pause has a current photo whose sprites have already been reused.
		if (boot == &s_reopen.boot && s_reopen.photo) {
			const uintptr_t gap = (uintptr_t)hgKeepRows - (uintptr_t)at;
			if (!gap) { at += sizeof hgKeepRows; continue; }
			if (gap < bytes) bytes = gap;
		}
#endif
		armFillMem32(at, 0, bytes);
		at += bytes;
		const bool now = REG_VCOUNT >= 192;
		if (stands && now && !was) {
			const u32 word = hgStandsStep();
			volatile HomeGuestSd *const sd = (volatile HomeGuestSd *)(uintptr_t)boot->sdMailbox;
			if (word && sd) {               // for their sound, as hgSdWord() does it later
				sd->req.reserved[0] = word;
				armDCacheFlush((void *)&sd->req, sizeof(sd->req));
			}
		}
		was = now;
	}
}

MK_NORETURN void __hg_start(const HomeGuestBoot *boot)
{
	// No global may be read or written above this line: the data run copy and
	// the BSS live in lent memory, which holds card-cache leftovers.
	u16 *paused = NULL;
#ifdef HG_ENTRY_BEAT
	if (boot && boot->magic == HGA_BOOT_MAGIC && boot->lentCount && boot->lent[0].start == HGA_LENT_HI_BASE)
		paused = hgEntryCapture(boot);
#endif
	armCopyMem32(__hg_data_start, __hg_data_lma, (u32)(__hg_data_end - __hg_data_start));
	hgClear(boot);
	hgCanaryWrite(__hg_stack_svc_lo); // nothing has run on SVC or IRQ yet
	hgCanaryWrite(__hg_stack_irq_lo);
	s_hg.canaries = true;

	s_hg.boot = boot;
#ifdef HOME_GUEST_HW
	if (hgReopened()) {
		s_previousHigh = s_reopen.high;
		s_previousTop = s_reopen.top;
		s_previousFailures = s_reopen.failures;
		s_hg.framesShown = s_reopen.frames;
	}
#endif
	s_hg.pausedFrame = paused;
	u32 why = hgCheckBoot(boot);
	if (why)
		hgExit(HG_FAULT_BAD_BOOT, why);

#ifdef HOME_GUEST_HW
	hgScreenWordsFor(boot);
#endif
	g_isTwlMode = false; // a DS-mode session (the SCFG is locked; nothing DSi-only is ours)
	hgFillFixed(boot);
	// The end of it is left out for the next start's launch voice (homeGuest/homeAhead.cpp): the longest in four bits, 90 refreshes of 44,096 Hz.
	// Without that the voice had a place only as long as Home had not grown up to it.
	if (!hgHeapInitReserved(boot->lent, boot->lentCount, (u32)__hg_lent_end, HG_HEAP_BUDGET_BYTES - HG_VOICE_KEEPS,
	                        paused ? HGA_FRAME_BYTES : 0))
		hgExit(HG_FAULT_BAD_BOOT, 13);
	HgHeapStats hs;
	hgHeapGetStats(&hs);
	if (hs.total + HG_VOICE_KEEPS < HG_MIN_HEAP_BYTES)
		hgExit(HG_FAULT_BAD_BOOT, 14);
	hgHeapPublishEnd();
	hgSdBegin();
	hgServiceInit(boot);

	// IRQs: IE is 0 at entry. The guest owns what boot->irqAllowed grants and
	// this runtime knows; the timers only when both the header asked and the
	// session granted them.
	u32 owned = boot->irqAllowed & HG_IRQ_RUNTIME;
	if (!HG_WANTS_TIMERS || !(boot->flags & HGA_BOOT_TIMERS23))
		owned &= ~(IRQ_TIMER2 | IRQ_TIMER3);
	__hg_irq_owned = owned;
	s_hg.dispstatAtEntry = REG_DISPSTAT;
	s_hg.started = true;

	_threadInit();

	irqSet(IRQ_VBLANK, hgVBlankIsr);
	lcdSetIrqMask(DISPSTAT_IE_VBLANK, DISPSTAT_IE_VBLANK);
#ifdef HG_PROFILE
	hgProfileStart(owned);
#endif
	irqEnable(IRQ_VBLANK);
	REG_IME = 1;
	armIrqUnlockByPsr(ARM_PSR_F); // CPSR I=0 (F stays set): the guest's IRQ entry takes over

	__libc_init_array();

	// argv[0]: the menu's own .nds, so NitroFS finds its files. A guest never
	// takes the no-argv path (that path guesses main.srldr and, with its files
	// missing, the v59e31 menu reads NULL). ABI 2.1 always fills menuPath (the
	// standard install path until the launch record carries the real one).
	const char *path = boot->menuPath;
	size_t n = strnlen(path, sizeof(boot->menuPath));
	if (n == 0 || n >= sizeof(boot->menuPath)) {
		path = HG_STANDARD_MENU_PATH;
		n = sizeof(HG_STANDARD_MENU_PATH) - 1;
	}
	memcpy(s_hg.menuPath, path, n);
	s_hg.menuPath[n] = 0;
	s_hg.argv[0] = s_hg.menuPath;
	s_hg.argv[1] = NULL;

	exit(main(1, s_hg.argv)); // newlib runs atexit/fini, then _exit() -> __syscall_exit() -> hgExit()
}

#ifdef HOME_GUEST_HW
static inline bool hgPrepared(const HomeGuestBoot *b)
{
	return b->abiMinor >= 7u && (b->flags & HGA_BOOT_PREPARE);
}
#endif

#ifdef HOME_GUEST_HW
MK_NORETURN void __hg_reopen(const HomeGuestBoot *copy);
void hgReopen(void)
{
	// From the foreground at a page boundary, after all card callbacks.
	const u32 irq = armIrqLockByPsr();
	const HomeGuestBoot *owner = hgLoaderBoot();
	if (!s_hg.started || s_hg.leaving || s_leaveAsked || hgSdBusy() || hgHwVisitClosing() ||
	    !hgReopenCopy(&s_reopen.boot, owner)) {
		armIrqUnlockByPsr(irq);
		return;
	}
	REG_IME = 0;
	REG_IE = 0;
	if (!hgCanaryIntact(__hg_stack_irq_lo) || !hgCanaryIntact(__hg_stack_svc_lo))
		hgExit(HG_FAULT_STACK, 0);
	if (__hg_irq_owned & (IRQ_TIMER2 | IRQ_TIMER3)) {
		REG_TMxCNT_H(2) = 0;
		REG_TMxCNT_H(3) = 0;
	}
	for (unsigned ch = 0; ch < 4; ++ch)
		if (owner->dmaFree & (1u << ch))
			while (REG_DMAxCNT_H(ch) & DMA_START) {}
	*(vu16 *)HGA_MASTER_BRIGHT_A = *(vu16 *)HGA_MASTER_BRIGHT_B = 0x8010;
	// The four write-only words must be the game's before a second
	// measurement. The caller's DISPSTAT is what the fresh visit must see.
	extern void hgHwScrollPutBack(void);
	hgHwScrollPutBack();
	const u16 mine = DISPSTAT_IE_ALL | 0xFF80;
	REG_DISPSTAT = (REG_DISPSTAT & ~mine) | (s_hg.dispstatAtEntry & mine);
	REG_IF = __hg_irq_owned;
	HgHeapStats hs;
	hgHeapGetStats(&hs);
	s_reopen.owner = owner;
	s_reopen.high = hgReopenPeak(s_previousHigh, hs.highWater);
	s_reopen.top = hgReopenPeak(s_previousTop, hgHeapWrittenTop());
	s_reopen.failures = s_previousFailures + hs.failures;
	s_reopen.frames = s_hg.framesShown;
	s_reopen.photo = (owner->flags & HGA_BOOT_PHOTO) != 0;
	armDCacheFlushAll();
	__hg_reopen(&s_reopen.boot);
}
#endif

MK_NORETURN void hgExit(u32 code, u32 detail)
{
	armIrqLockByPsr();
	REG_IME = 0;
	if (s_hg.leaving)
		__hg_leave(code); // a fault while leaving (a destructor, a handler): go now
	s_hg.leaving = true;
	// Every asked exit has seen to it (hgSdBusy). A fault has not: the ARM7 may be writing into memory the game gets back.
	for (u32 last = REG_VCOUNT & 0x1FF, lines = 0; hgSdPostOpen() && lines < 263u * 2u;) {
		const u32 v = REG_VCOUNT & 0x1FF;
		lines += v != last;
		last = v;
	}

#ifdef HOME_GUEST_HW
	// Every way out of a hardware visit leaves both screens full black by the
	// guest's own write: a normal leave has faded there already (hgHwVisit.c);
	// a fault or a refused memory request arrives here with Home's picture up.
	// (Not a hidden visit: what its screens show is not Home's.)
	if (s_hg.started) {
		if (!hgPrepared(s_hg.boot)) {
			extern bool hgHwVisitWhite(void);          // the game's own end has faded to white, which the loader goes on with
#if QUICK_SWAP
			extern bool hgHwVisitStood;                // a hop: two pictures stand until the other game's take their place
			const u16 word = hgHwVisitStood || hgHwVisitPaperGone() == 16 ? 0 : hgHwVisitWhite() ? 0x4010 : hgHwHeldWord();
#else
			const u16 word = hgHwVisitPaperGone() == 16 ? 0 : hgHwVisitWhite() ? 0x4010 : hgHwHeldWord();
#endif
			*(vu16 *)HGA_MASTER_BRIGHT_A = word;
			*(vu16 *)HGA_MASTER_BRIGHT_B = word;
		}
		extern void hgHwScrollPutBack(void);
		hgHwScrollPutBack();
	}
#endif

	// A stack that overflowed has written memory it does not own: say so,
	// whatever the exit was (the supervisor logs the fault and resumes).
	if (s_hg.canaries) {
		u32 gone = (hgCanaryIntact(__hg_stack_irq_lo) ? 0u : 1u) | (hgCanaryIntact(__hg_stack_svc_lo) ? 0u : 2u);
		if (gone) {
			code = HG_FAULT_STACK;
			detail = gone;
		}
	}

	HomeGuestReport *r = s_hg.boot ? (HomeGuestReport *)&hgLoaderBoot()->report : NULL;
	if (r)
		r->exitDetail = detail;

	if (s_hg.started) {
		// The guest's timers stop and every IRQ it enabled goes away. The
		// supervisor puts the game's timers and IF bits 5-6 back itself.
		if (__hg_irq_owned & (IRQ_TIMER2 | IRQ_TIMER3)) {
			REG_TMxCNT_H(2) = 0;
			REG_TMxCNT_H(3) = 0;
		}
		REG_IE = 0; // IE was 0 at entry (ABI section 4)
		// DISPSTAT: only its IRQ-enable bits and the VCount setting were ours.
		const u16 mine = DISPSTAT_IE_ALL | 0xFF80;
		REG_DISPSTAT = (REG_DISPSTAT & ~mine) | (s_hg.dispstatAtEntry & mine);
		// A DMA the guest started must be finished (ABI section 6).
		for (unsigned ch = 0; ch < 4; ch++) {
			if (s_hg.boot->dmaFree & (1u << ch)) {
				while (REG_DMAxCNT_H(ch) & DMA_START)
					;
			}
		}

		HgHeapStats hs;
		hgHeapGetStats(&hs);
		r->heapHighWater = hgReopenPeak(s_previousHigh, hs.highWater);
		r->allocFailures = s_previousFailures + hs.failures;
		r->framesShown = s_hg.framesShown;
		// Lent memory is the game's card cache: the supervisor empties the slots
		// below this (and this image's own span) and the game keeps the rest.
		// Everything the runtime writes in lent memory is the span or the heap.
		r->writtenTop = hgReopenPeak(s_previousTop, hgHeapWrittenTop());
		r->failCaller = __hg_alloc_fail_caller;
        if (s_hg.boot->flags & (1u << 9)) {
            volatile uint32_t *out = (volatile uint32_t *)((uintptr_t)hgLoaderBoot() + 0xa00);
            hgVisit[HV_vblanks] = __hg_vblank_count;
            for (unsigned i=16; i<127; ++i) out[i]=hgVisit[i];
        }
	}

	armDCacheFlushAll(); // clean + invalidate: no dirty lent line may reach the game later
	__hg_leave(code);
}

// May this visit end with the guest put aside? (The loader says it keeps it; or the stand-in below.)
bool hgAsideAllowed(void)
{
#if HG_KEEP_BUILT
	const HomeGuestBoot *b = s_hg.boot;
	if (!b || !s_hg.started || s_hg.leaving || hgSdWriteLost())
		return false;
#ifdef HG_TEST_KEEP_STANDIN
	return true;
#else
	return b->abiMinor >= 6u && (b->flags & HGA_BOOT_HARDWARE) && (b->flags & HGA_BOOT_KEEP);
#endif
#else
	return false;
#endif
}

#if HG_KEEP_BUILT
// The display words of both engines a hardware guest may write and can read back (section 6c):
// kept over the time aside, written again at goOn (every hardware word is as at a fresh entry then).
static const u16 s_keptWords[] = { 0x008, 0x00A, 0x00C, 0x00E, 0x048, 0x04A, 0x050, 0x052 };
#define HG_KEPT_WORDS (sizeof(s_keptWords) / sizeof(s_keptWords[0]))
static struct {
	u32 dispcnt[2];
	u16 word[2][HG_KEPT_WORDS];
	u16 exchange, dispstat;
	u32 ie;
} s_kept;

#ifdef HG_TEST_KEEP_STANDIN
// TEST IMAGES ONLY (emulator, never a card): no loader keeps a guest yet, so the time aside is stood in
// for here: every word the game would own is set as a fresh entry finds it, HG_TEST_KEEP_STANDIN
// frames pass with interrupts off, and the same boot block comes back.
static const HomeGuestBoot *hgAsideStandIn(void)
{
	for (unsigned e = 0; e < 2; e++) {
		const u32 base = e ? 0x04001000u : 0x04000000u;
		*(vu32 *)base = HGA_HW_DISPCNT_ENTRY;
		for (unsigned i = 0; i < HG_KEPT_WORDS; i++)
			*(vu16 *)(base + s_keptWords[i]) = 0;
	}
	// Blocks A to G, H, I: each word by its own address (a loop's end address would be the
	// work-memory word between them, which the image check refuses to see anywhere in the code).
	static const u16 blockWords[9] = {0x240, 0x241, 0x242, 0x243, 0x244, 0x245, 0x246, 0x248, 0x249};
	volatile u8 *const io = (volatile u8 *)0x04000000u;
	for (unsigned i = 0; i < 9; i++)
		io[blockWords[i]] = 0;
	{   // "the game's" scroll words differ from the last visit's
		volatile u16 *const hidden = (volatile u16 *)0x04000014;
		hidden[0] = 37; hidden[1] = 411; hidden[2] = 5; hidden[3] = 96;
	}
	bool below = REG_VCOUNT >= 192;
	for (u32 frames = 0; frames < (u32)(HG_TEST_KEEP_STANDIN);) {
		const bool now = REG_VCOUNT >= 192;
		if (now && !below)
			frames++;
		below = now;
	}
	return s_hg.boot;
}
#endif

static void hgReportFill(u32 detail)
{
	HomeGuestReport *r = (HomeGuestReport *)&hgLoaderBoot()->report;
	HgHeapStats hs;
	hgHeapGetStats(&hs);
	r->exitDetail = detail;
	r->heapHighWater = hgReopenPeak(s_previousHigh, hs.highWater);
	r->allocFailures = s_previousFailures + hs.failures;
	r->framesShown = s_hg.framesShown;
	r->writtenTop = hgReopenPeak(s_previousTop, hgHeapWrittenTop());
	r->failCaller = __hg_alloc_fail_caller;
	if (s_hg.boot->flags & (1u << 9)) {
		volatile uint32_t *out = (volatile uint32_t *)((uintptr_t)hgLoaderBoot() + 0xa00);
		hgVisit[HV_vblanks] = __hg_vblank_count;
		for (unsigned i = 16; i < 127; ++i)
			out[i] = hgVisit[i];
	}
}
#endif

#if HG_KEEP_BUILT && QUICK_SWAP
// A HOP (HGA_SD_HOP_GO): Home stays over it. Its own words are noted before its last two pictures take both screens, and those stand:
// nothing gets dark here. The next call may be in another game.
static bool s_noted;
bool hgAsideStands;
void hgAsideNote(void)
{
	for (unsigned e = 0; e < 2; e++) {
		const u32 base = e ? 0x04001000u : 0x04000000u;
		s_kept.dispcnt[e] = e ? REG_DISPCNT_SUB : REG_DISPCNT;
		for (unsigned i = 0; i < HG_KEPT_WORDS; i++)
			s_kept.word[e][i] = *(vu16 *)(base + s_keptWords[i]);
	}
	s_kept.exchange = *hgScreenWords.exchange & 0x8000u;
	s_noted = true;
}
#endif

// The guest is put aside and the game goes on (HGA_EXIT_ASIDE). Called by the first thread with both
// screens already full black by the visit's own fade. Returns false, having changed nothing, when this
// visit cannot end that way (the caller then leaves as before, HGA_EXIT_RESUME). Returns true MUCH LATER:
// the next visit has begun, hgBoot() is its boot block, interrupts and the readable display words are
// back as they were; the caller writes the block-mapping words and the hidden words again and reads
// the game's scroll words anew before it lights anything.
// Its memory is in pieces: what needs a large one is refused, and would be from now on. The game goes on as always, and the next visit is a fresh start.
bool hgAsideWorn;

bool hgAside(u32 detail, u16 plain)
{
#if HG_KEEP_BUILT
	if (!hgAsideAllowed())
		return false;
	u32 irq;
	for (;;) {
		irq = armIrqLockByPsr();
		if (s_leaveAsked) {                           // the old way out was asked meanwhile: that one wins
			armIrqUnlockByPsr(irq);
			return false;
		}
		if (!hgSdBusy())
			break;
		armIrqUnlockByPsr(irq);
		threadWaitForVBlank();
	}
	// A timer of the guest's running would have to be started again as its owner started it: not kept.
	if ((__hg_irq_owned & (IRQ_TIMER2 | IRQ_TIMER3)) && ((REG_TMxCNT_H(2) | REG_TMxCNT_H(3)) & 0x80u)) {
		armIrqUnlockByPsr(irq);
		return false;
	}
	if (s_hg.canaries && (!hgCanaryIntact(__hg_stack_irq_lo) || !hgCanaryIntact(__hg_stack_svc_lo)))
		hgExit(HGA_EXIT_RESUME, detail);              // says the stack fault and never comes back
	const u32 ime = REG_IME;
	REG_IME = 0;

#if QUICK_SWAP
	if (!s_noted)
		hgAsideNote();
	s_noted = false;
#else
	for (unsigned e = 0; e < 2; e++) {
		const u32 base = e ? 0x04001000u : 0x04000000u;
		s_kept.dispcnt[e] = e ? REG_DISPCNT_SUB : REG_DISPCNT;
		for (unsigned i = 0; i < HG_KEPT_WORDS; i++)
			s_kept.word[e][i] = *(vu16 *)(base + s_keptWords[i]);
	}
	s_kept.exchange = *hgScreenWords.exchange & 0x8000u;
#endif
	s_kept.ie = REG_IE;
	s_kept.dispstat = REG_DISPSTAT;

	s_keptPal0[0] = *(vu16 *)0x05000000u;
	s_keptPal0[1] = *hgScreenWords.plainSub;
	if (s_asidePhoto) {
		// The photo's way back: the photo stands on its screen as Home's twelve sprites (the caller put
		// it there); the other screen shows the plain colour and nothing else; both brightness words 0.
		const HomeGuestPhotoCase *plan = &__hg_keep_plan.photo[s_hg.boot->gameFrameBank & 1u];
		if (plan->engine) {
			*(vu32 *)0x04000000u = HGA_HW_DISPCNT_ENTRY;
		} else {                                      // the main engine's layers go before their scroll words do
			*(vu32 *)0x04000000u = plan->dispcnt;
			*(vu32 *)0x04001000u = HGA_HW_DISPCNT_ENTRY;
		}
		*(vu16 *)0x05000000u = s_asidePlain;
		*(vu16 *)0x05000400u = s_asidePlain;
		*(vu16 *)HGA_MASTER_BRIGHT_A = 0;
		*(vu16 *)HGA_MASTER_BRIGHT_B = 0;
#if QUICK_SWAP
	} else if (hgAsideStands) {
#endif
	} else if (!hgPrepared(s_hg.boot)) {
		*(vu16 *)HGA_MASTER_BRIGHT_A = *(vu16 *)HGA_MASTER_BRIGHT_B = hgHwHeldWord();
	}
	extern void hgHwScrollPutBack(void);
	hgHwScrollPutBack();
	REG_IE = 0;
	const u16 mine = DISPSTAT_IE_ALL | 0xFF80;
	REG_DISPSTAT = (REG_DISPSTAT & ~mine) | (s_hg.dispstatAtEntry & mine);
	for (unsigned ch = 0; ch < 4; ch++)
		if (s_hg.boot->dmaFree & (1u << ch))
			while (REG_DMAxCNT_H(ch) & DMA_START)
				;
	hgReportFill(detail);

	HomeGuestAside *a = &hgAsideBlock;
	a->magic = HGA_ASIDE_MAGIC;
	a->session = s_hg.boot->session;
	a->photo = s_asidePhoto;
	a->plain = plain;
	a->pose = s_asidePhoto && s_hg.boot->flags & HGA_BOOT_GROWS && hgHwStrokeUpperOn() ? (u16)hgHwStrokeUpper() : 0;
	a->giveStart = a->giveEnd = 0;
	a->sumAddress = HGA_GUEST_BASE;                   // the image's first 64 KiB: its header and code
#ifdef HG_TEST_KEEP_NOSUM   // TEST IMAGES ONLY: for a loader that takes the sum's stretch in the write window only
	a->sumBytes = 0;
#else
	a->sumBytes = HGA_ASIDE_SUM_MAX;
#endif
	a->worn = hgAsideWorn;
	{
		u32 sum = 0;
		const u32 *w = (const u32 *)HGA_GUEST_BASE;
		for (u32 i = 0; i < HGA_ASIDE_SUM_MAX / 4u; i++)
			sum += w[i];
#ifdef HG_TEST_KEEP_NOSUM
		sum = 0;                                      // with 0 bytes the sum word is 0 too (loader build 052633 compares it)
#endif
		a->sum = sum;
	}
	armDCacheFlushAll();                              // no dirty line of the window may reach the game later

#ifdef HG_TEST_KEEP_STANDIN
	const HomeGuestBoot *boot = hgAsideStandIn();
#else
	const HomeGuestBoot *boot = __hg_aside(HGA_EXIT_ASIDE);
#endif

	// ---- the next visit ----
	s_hg.boot = boot;
	const u32 why = hgCheckBoot(boot);
	if (why)
		hgExit(HG_FAULT_BAD_BOOT, why);
	hgScreenWordsFor(boot);                           // the real ones from here on
	s_hg.exitDetail = 0;
	s_hg.framesShown = 0;
	s_leaveAsked = 0;
	hgFillFixed(boot);
	hgSdBegin();
	hgServiceInit(boot);
	u32 owned = boot->irqAllowed & HG_IRQ_RUNTIME;
	if (!HG_WANTS_TIMERS || !(boot->flags & HGA_BOOT_TIMERS23))
		owned &= ~(IRQ_TIMER2 | IRQ_TIMER3);
	__hg_irq_owned = owned;
	s_hg.dispstatAtEntry = REG_DISPSTAT;

	// Black until the caller's fade says otherwise. With a photo standing nothing is black: the photo's screen
	// is the photo, the other one the plain colour. (The main engine's page may have been put aside in sight,
	// by a visit without a photo: hgHwAsideBack takes it out of the way before a layer is on.)
	const bool photoNow = (boot->flags & HGA_BOOT_PHOTO) != 0;
	const bool photoMain = photoNow && __hg_keep_plan.photo[boot->gameFrameBank & 1u].engine == 0;
	// The screen without the photo stays white where the loader left it so (interface 2.7).
	const u16 other = photoNow && boot->abiMinor >= 7u && (boot->flags & HGA_BOOT_WHITE) ? 0x4010 : 0;
	*(vu16 *)HGA_MASTER_BRIGHT_A = !photoNow ? hgHwHeldWord() : photoMain ? 0 : other;
	*(vu16 *)HGA_MASTER_BRIGHT_B = !photoNow ? hgHwHeldWord() : photoMain ? other : 0;
	// Entry 0 of both layer palettes was the plain colour's. Under a photo it goes on standing on both screens (hgHwAsideBack).
	hgAsideLowColour = s_keptPal0[0];
	hgAsideTopColour = s_keptPal0[1];
	if (!photoNow)
		*(vu16 *)0x05000400u = s_keptPal0[1];
	hgHwAsideBack();                                  // the menu's side: its sprites fit this visit's photo before a layer is on
	if (photoNow && !photoMain && !other && !hgHwStrokeLowerSlidNow())
		*(vu16 *)HGA_MASTER_BRIGHT_A = 0x8010;       // its page is still in its place (none of its layers has been on until here)
	s_asidePhoto = 0;
	for (unsigned e = 0; e < 2; e++) {
		const u32 base = e ? 0x04001000u : 0x04000000u;
		for (unsigned i = 0; i < HG_KEPT_WORDS; i++)
			*(vu16 *)(base + s_keptWords[i]) = s_kept.word[e][i];
		*(vu32 *)base = s_kept.dispcnt[e];
	}
	*(vu16 *)0x04000304u = (*(vu16 *)0x04000304u & 0x7FFFu) | s_kept.exchange;
	// The visit's own state from the beginning, before a vertical blank can come: one between here and the caller would
	// run the last visit's (a flash of black or of the plain colour, or its old way out).
	hgHwVisitAgain();
	REG_DISPSTAT = (REG_DISPSTAT & ~mine) | (s_kept.dispstat & mine);
	REG_IE = s_kept.ie & owned;
	REG_IME = ime;
	armIrqUnlockByPsr(irq);
	return true;
#else
	(void)detail; (void)plain;
	return false;
#endif
}

// exit(n) from newlib, after atexit handlers and destructors.
void __SYSCALL(exit)(int rc)
{
	u32 code = (u32)rc;
	if (code > HGA_EXIT_RESET)
		hgExit(HG_FAULT_EXIT_CODE, code);
	hgExit(code, s_hg.exitDetail);
}

void __SYSCALL(abort)(void)
{
	hgExit(HG_FAULT_ABORT, 0);
}

void __SYSCALL(assert_func)(const char *file, int line, const char *func, const char *failedexpr)
{
	(void)file; (void)func; (void)failedexpr;
	hgExit(HG_FAULT_ASSERT, (u32)line);
}

uintptr_t hgRelocateFixedSlow(uintptr_t addr)
{
	hgExit(HG_FAULT_FIXED_ADDR, (u32)addr);
}

void hgGuestUnreachable(unsigned line)
{
	hgExit(HG_FAULT_UNREACHABLE, line);
}
