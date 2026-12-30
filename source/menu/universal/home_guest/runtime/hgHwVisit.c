// A hardware visit (stage 1b; homeGuestAbi.h section 6c): Home draws on the console's own two 2D
// engines. This file is what such a guest has in place of the painter's presenter (hgVideo.c):
//
//   - the visit's own fade. At entry both brightness words are full black and stay so while Home
//     builds its first page behind them; hgHwVisitOpen() brings the picture up over a few frames;
//     hgHwVisitClose() takes it back to full black from wherever the fade stands (a close asked in
//     the middle of the opening turns round without a jump) and only then asks for the exit, so the
//     loader finds both words at full black, as the interface says it must. A visit without a photo
//     that is called with both screens white (HGA_BOOT_WHITE alone) fades from white and back to it.
//   - the menu's own brightness (its folder and launch fades) goes through hgHwMenuBright[]; the
//     visit's fade has the last word on the real ones, once a frame, in the VBlank interrupt.
//   - the thread that takes the exit at a safe point (the presenter did this in a painted guest).
//
// Left out of a painted guest's link (arm9 Makefile).
#ifdef HOME_GUEST_HW
#include <calico/types.h>
#include <calico/arm/common.h>
#include <calico/system/thread.h>
#include "homeGuestAbi.h"
#include "homeGuestRuntime.h"
#include "common/motion_model.h"

extern volatile u32 __hg_vblank_count;

#define HW_BLACK        (16 * 64)          // the fade's level in 1/64 of a brightness step: 16 = full black
#define HW_FADE_FRAMES  6                  // frames from full black to the picture, and back
#define HW_LEAVE_PRIO   0x10u              // above the main thread (the painter's presenter had the same)
#define HW_LEAVE_STACK  0x800u

volatile u16 hgHwMenuBright[2];            // [0] main engine, [1] second engine: the words the menu's own code set

static volatile s32 s_level = HW_BLACK;    // HW_BLACK = full black .. 0 = as the menu has it
static volatile s32 s_step;                // a VBlank's change: below 0 opening, above 0 closing
static volatile u32 s_leaveCode, s_leaveDetail;
static volatile bool s_closing, s_begun, s_hold;
static volatile u32 s_firstShown;
static volatile bool s_asideMode, s_atBlack;   // a close that ends with Home put aside (hgAside), and its fade has arrived
static volatile u32 s_asideWait, s_penWait;
static volatile bool s_toWhite;                // this close is to white: the game ends here, and what follows it is white already
static bool s_paperStands;                       // ... which are there before the close
static volatile bool s_toPaper;                // or to the plain colours that follow it (HGA_BOOT_PAPER): the menu's side melts the picture
#define HW_UPPER_LAST   3950               // the stroke's pose from which the photo goes straight to rest
#define HW_WHITE_FRAMES 12                 // frames of it: the scene that ends the game goes out in it (homeEnding.h)
static u32 s_frameBase;                        // the vertical-blank count at which this visit began (a kept Home's later visits)
#define HW_PEN_WAIT     600u                   // blanks a pen may still lie there when all else is ready to go
#define HW_ASIDE_WAIT   40u                    // frames at black the first thread has to take the aside; then the old exit
static Thread s_leaveThread;
static u8 s_leaveStack[HW_LEAVE_STACK] __attribute__((aligned(8)));

// The photo (interface 2.6): the screen it stands on is never dimmed by the visit's fade while Home's picture
// is still held behind it (s_photoHeld) nor while a close that puts Home aside runs (the photo comes back
// on that screen): 0 = no such screen, else 1 + the engine.
static volatile u8 s_photoScreen;
static volatile bool s_photoHeld;
static volatile bool s_begun;                   // the brightness words are the supervisor's until hgHwVisitBegin
// THE STROKE OF A PHOTO VISIT (interface 2.6; motion_model.h, D1 SNAP). Both screens ride one law: progress 0 is
// the game's side (the photo whole; the other screen the plain colour and nothing else), MO_Q is Home at rest.
// Each vertical blank moves a screen towards its target from wherever it is, so a B during the opening turns
// it round on the next frame without a jump. No brightness is used: neither screen is ever black. The menu's
// side draws the two progresses (menuHome.cpp, visitTick): the lower page slides (d2Slide), the photo is posed
// (topSpritesPose). "Lower" is Home's page on the bottom screen, "upper" the photo on its way to the card on
// the top screen: from that screen itself, or from the bottom one up across the hinge (d2Photo).
// At a put-aside from rest the photo has to be brought back first (two frames of the first thread's); the
// lower waits for it so both leave together, but no longer than STROKE_WAIT frames.
#define STROKE_WAIT     4u
static volatile u8 s_stroke;                    // this visit is one
static volatile s32 s_lower, s_upper, s_strokeTo, s_upperTo;
static volatile bool s_upperOn;                 // the photo stands as sprites that follow s_upper
static volatile u8 s_lowerWait;
static volatile bool s_lowerSlid;               // the menu's side has the lower page out of sight (d2Slide)

// THE OPENING (interface 2.7, section 6e). The loader brings the screen without the photo to full white and plays
// the photo's way to the card while it exchanges the memory: the photo waits there, as large as in quick swap, and goes on from there, and
// Home's page comes up out of the white over OPEN_SPAN lines, not from below the screen's edge. The way back to
// the game is the whole stroke, as ever; a close during the opening goes on from the place the page is at.
#define STROKE_SPAN     192
#define OPEN_SPAN       40
#define WHITE_STEP      (HW_BLACK / 8)
static volatile s32 s_white;                    // the white over the screen without the photo, 1/64 of a brightness step
static volatile bool s_whiteGoes;               // the page under it stands: it thins out
static volatile s32 s_span = STROKE_SPAN;       // lines the lower page travels between s_lower 0 and MO_Q
static volatile bool s_upperGoes;               // the loader has the photo on its way already
static volatile bool s_upperAsks;               // ... and nobody has said yet whether it is for the card or for quick swap
// A hidden visit (HGA_BOOT_PREPARE): nobody asked for Home, the screens are held by brightness words that are not
// Home's to write, and no key, tap or lid is meant for it.
static volatile bool s_prepare;
// The page at once (HGA_BOOT_PAGE, interface 2.9, section 6f): a picture of the page is at rest on its screen, by the
// loader's hand, and the page itself takes its place when it is complete. Nothing of it moves, and it is lit throughout.
static volatile bool s_page;
#if HG_SAYS_ABI_MINOR >= 9
// Back to the game while that picture stands: the stroke backwards with it, and the photo's way back as from Home at rest. The
// first thread is in the middle of the start then, so the exit thread takes it (leaveMain). Home is not kept: such a program has its memory back.
static volatile bool s_early, s_earlyGone;
static u16 s_earlyPlain;                        // what both screens have around the photo and under the page
extern const HomeGuestKeep __hg_keep_plan;      // (hgStartup.c)
#endif

// What both screens are held at when no photo stands: black, or white where the loader left them so.
u16 hgHwHeldWord(void)
{
	const HomeGuestBoot *boot = hgBoot();
	return boot && boot->abiMinor >= 7u && (boot->flags & (HGA_BOOT_WHITE | HGA_BOOT_PHOTO)) == HGA_BOOT_WHITE ? 0x4010u : 0x8010u;
}

static void photoOfThisVisit(void)
{
	const HomeGuestBoot *boot = hgBoot();
	s_white = 0;
	s_whiteGoes = s_upperGoes = s_upperAsks = false;
	s_span = STROKE_SPAN;
	s_prepare = false;
	s_toWhite = hgHwHeldWord() == 0x4010u;
	s_photoScreen = 0;
	s_photoHeld = false;
	s_stroke = 0;
	s_lower = s_upper = s_strokeTo = 0;
	s_upperTo = MO_Q;
	s_upperOn = false;
	s_lowerWait = 0;
#if HG_SAYS_ABI_MINOR >= 6
	extern const HomeGuestKeep __hg_keep_plan;
	if (boot && (boot->flags & HGA_BOOT_PHOTO)) {
		s_photoScreen = (u8)(1u + __hg_keep_plan.photo[boot->gameFrameBank & 1u].engine);
		s_photoHeld = true;
		s_stroke = 1;
		s_upperOn = true;
#if HG_SAYS_ABI_MINOR >= 7
		if (boot->abiMinor >= 7u) {
			if (boot->flags & HGA_BOOT_WHITE)
				s_white = HW_BLACK;
			if (s_photoScreen == 2u && boot->photoShrink) {
				s_upper = boot->photoShrink > MO_Q ? MO_Q : boot->photoShrink;
				s_upperTo = HGA_PHOTO_WAITS;    // so far it is the same way for Home (hgHwVisitOpen) and for quick swap (hgHwStrokeUpperTo)
				s_upperGoes = s_upperAsks = true;
			}
		}
#endif
	}
#if HG_SAYS_ABI_MINOR >= 7
	s_prepare = boot && boot->abiMinor >= 7u && (boot->flags & HGA_BOOT_PREPARE);
#endif
#if HG_SAYS_ABI_MINOR >= 9
	s_page = s_photoScreen == 2u && boot->abiMinor >= 9u && (boot->flags & HGA_BOOT_PAGE);
	if (s_page) {
		s_lower = s_strokeTo = MO_Q;
		s_white = 0;
	}
#endif
#else
	(void)boot;
#endif
}
void hgHwPhotoReleased(void) { s_photoHeld = false; s_upperOn = false; }
bool hgHwStroke(void) { return s_stroke != 0; }
bool hgHwPreparing(void) { return s_prepare; }
bool hgHwPageStands(void) { return s_page; }
void hgHwPageOver(void) { s_page = false; }
#if HG_SAYS_ABI_MINOR >= 9
// The picture on its way down: twelve sprites over the plain colour, as the loader let it come up (sv_main.c, hwPageRise). Whole
// tables at every blank: the start may still write its own into them.
void hgHwPageDown(void)
{
	if (!s_page || !s_closing || s_strokeTo || s_level)
		return;
	const s32 down = hgHwStrokeDown();
	volatile u16 *const o = (volatile u16 *)0x07000000u;
	for (unsigned i = 0; i < 128u; i++) {
		const u32 to = (i >> 2) * 64u + (u32)down;
		if (i >= 12u || to >= 192u) {
			o[i * 4u] = 0x0200u;
			continue;
		}
		o[i * 4u] = (u16)(to | 0x0C00u);
		o[i * 4u + 1u] = (u16)((i & 3u) * 64u | 0xC000u);
		o[i * 4u + 2u] = (u16)((i >> 2) * 256u | (i & 3u) * 8u | 0xF000u);
	}
	*(vu16 *)0x05000000u = s_earlyPlain;
	// Sprite memory is the picture's block alone: one the start has mapped there would be read into it.
	*(vu8 *)0x04000240u = *(vu8 *)0x04000244u = *(vu8 *)0x04000245u = *(vu8 *)0x04000246u = 0;
	*(vu8 *)0x04000241u = 0x82;
	*(vu32 *)0x04000000u = 0x00011020u;
}
#endif
s32 hgHwStrokeDown(void) { return (s_span * (MO_Q - s_lower) + MO_Q / 2) >> 12; }
// Back to the whole stroke, the page staying where it is.
static void spanWhole(void)
{
	if (s_span != STROKE_SPAN && s_lower)
		s_lower = MO_Q - s_span * (MO_Q - s_lower) / STROKE_SPAN;
	s_span = STROKE_SPAN;
}
s32 hgHwStrokeLower(void) { return s_lower; }
s32 hgHwStrokeUpper(void) { return s_upper; }
bool hgHwStrokeUpperOn(void) { return s_stroke && s_upperOn; }
#if QUICK_SWAP
static void writeWords(void);
// The page has gone out of sight in this vertical blank, after this refresh's words were written: they said black for it (writeWords).
void hgHwStrokeLowerSlid(bool slid) { const bool now = slid && !s_lowerSlid; s_lowerSlid = slid; if (now && s_stroke && !s_lower) writeWords(); }
#else
void hgHwStrokeLowerSlid(bool slid) { s_lowerSlid = slid; }
#endif
bool hgHwStrokeLowerSlidNow(void) { return s_lowerSlid; }
// The photo comes back into its sprites at the next vertical blank, from the card at rest: both screens go.
void hgHwStrokeUpperBack(void)
{
	const u32 irq = armIrqLockByPsr();
	s_upper = MO_Q;
	s_upperOn = true;
	s_lowerWait = 0;
	s_atBlack = false;                      // the lower screen alone may have arrived already (a late first thread)
	s_asideWait = 0;
	armIrqUnlockByPsr(irq);
}
#if QUICK_SWAP
void hgHwStrokeUpperFrom(s32 pose) { s_upper = pose; }
// The game's picture sets out for the card, and it alone: nobody has opened this visit.
void hgHwStrokeUpperGo(void) { if (s_stroke && !s_closing && s_upperOn) s_upperGoes = true; }
// It rests at this pose (MO_Q: the card), from where it is: either way.
void hgHwStrokeUpperTo(s32 pose) { s_upperTo = pose; s_upperAsks = false; hgHwStrokeUpperGo(); }
// It is as small as the two ways are one, and has to know in this refresh where to: it stood here until Home was ready to open, one refresh on the emulator and six to ten on a console
// The step was small and still seen.
bool hgHwStrokeUpperAsks(void) { return s_upperAsks && s_upperOn && !s_closing && s_upper >= s_upperTo; }
bool hgHwStrokeUpperRests(void) { return s_upper == s_upperTo; }
// Home's page has taken its place in this blank, without a way (d2CrossHome).
void hgHwStrokeLowerIs(void) { if (!s_closing) { s_lower = s_strokeTo = MO_Q; s_span = STROKE_SPAN; s_lowerSlid = false; s_white = 0; hgHwStep(HG_HW_STEP_OPENING); } }
// The way back has been made already, by the choice's own picture: the lower page is out of sight, and nothing waits for it.
void hgHwStrokeLowerGone(void) { const u32 irq = armIrqLockByPsr(); if (s_closing && s_asideMode && s_stroke) { s_lower = s_strokeTo = 0; s_lowerWait = 0; s_white = 0; } armIrqUnlockByPsr(irq); }
// The camera leads both screens (homeWayBack.cpp): the page stands at this place from the next blank on. MO_Q: at rest.
void hgHwStrokeLowerAt(s32 at) { const u32 irq = armIrqLockByPsr(); if (s_stroke && !s_closing) { s_span = STROKE_SPAN; s_lower = s_strokeTo = at; } armIrqUnlockByPsr(irq); }
// The page that is still coming up goes down again, and it alone.
void hgHwStrokeLowerBack(void) { if (s_stroke && !s_closing && s_strokeTo == MO_Q && s_lower < MO_Q && (!s_upperOn || s_upperGoes)) s_strokeTo = 0; }
void hgHwVisitRest(void)
{
	hgHwVisitOpen();
	const u32 irq = armIrqLockByPsr();
	if (!s_closing) { s_lower = s_upper = s_strokeTo = MO_Q; s_white = 0; s_span = STROKE_SPAN; s_level = 0; s_step = 0; s_lowerSlid = true; }
	armIrqUnlockByPsr(irq);
}
#endif
bool hgHwPhotoVisit(void) { return s_photoScreen != 0 || hgReopenedPhoto(); }

static void writeWords(void)
{
	if (s_prepare)
		return;
	const u32 level = ((u32)s_level + 63u) / 64u;      // rounded towards black: never brighter than the fade says
	for (unsigned screen = 0; screen < 2; screen++) {
		u16 word = hgHwMenuBright[screen];
		if (s_photoScreen == screen + 1u && (s_photoHeld || s_asideMode)) {
			if (s_photoHeld)
				word = 0;                                 // the photo as it was taken
		} else if (s_page && !level && !screen) {
			word = 0;                                     // the menu's own start has nothing to say about it
		} else if (s_stroke && !level && s_photoScreen != screen + 1u && s_white) {
			word = (u16)(0x4000u | ((u32)s_white + 63u) / 64u);
		} else if (s_stroke && !level && s_photoScreen != screen + 1u && s_lower == 0) {
			// the plain colour, which the loader has there already; black only while a page still in its place would be seen
			word = screen || s_lowerSlid || !(*(volatile u32 *)0x04000000 & 0x1F00u) ? 0 : 0x8010u;
		} else if (level && s_toPaper) {
			if (s_level >= HW_BLACK) word = 0;            // nothing but the colours is left
		} else if (level && s_toWhite) {
			word = (u16)(0x4000u | level);
		} else if (level) {
			// The visit's fade is to black. The menu's own fade to black adds to it only where it is darker.
			u32 own = (word >> 14) == 2u ? (word & 31u) : 0u;
			if (own > 16u)
				own = 16u;
			word = (u16)(0x8000u | (own > level ? own : level));
		}
		*(volatile u16 *)(screen ? HGA_MASTER_BRIGHT_B : HGA_MASTER_BRIGHT_A) = word;
	}
}

static int leaveMain(void *arg)
{
	(void)arg;
	for (;;) {
		threadWaitForVBlank();
		if (s_hold)
			continue;
#if HG_SAYS_ABI_MINOR >= 9
		// This thread comes before the first one, which is in the middle of the start and writes to what is seen now: it gets
		// no turn until the way back is over. Only a card request of its own it may end (hgHwEarlyStop); one that nobody waits for
		// ends here.
		if (s_early) hgSdFinish();
		while (s_early && !hgSdBusy())
			armWaitForIrq();
		if (s_earlyGone) {
			hgKeepRowsFrom(__hg_keep_plan.photo[0].pieces);   // (the start may not have come to it)
			hgAsidePhoto((u32)hgKeepRows, s_earlyPlain);
			if (!hgAside(s_leaveDetail, s_earlyPlain)) {   // not that way after all: the exit of before, black
				const u32 irq = armIrqLockByPsr();
				s_early = s_earlyGone = s_page = s_photoHeld = false;
				s_level = HW_BLACK;
				writeWords();
				armIrqUnlockByPsr(irq);
				hgRequestLeave(s_leaveCode, s_leaveDetail);
			}
		}
#endif
		hgLeaveIfSafe();                    // nothing until an exit was asked; then at the first safe point
	}
	return 0;
}

#if HG_SAYS_ABI_MINOR >= 9
// From the first thread, no card request of its own open: it goes no further while the early way back is under way.
void hgHwEarlyStop(void)
{
	while (s_early || s_earlyGone)
		threadWaitForVBlank();
}
#endif

volatile uint32_t hgHwScrollInfo[6];
volatile uint32_t hgHwScrollTest[11];

// The block a hardware guest hands the supervisor (interface 2.5, section 6c): its address in
// boot->report.reserved[0] from the first moment, its marks in reserved[1].
HomeGuestHwReport hgHwReport;

// Called before the menu's first write to any of the four words: the supervisor writes back what this says.
void hgHwStep(uint32_t step)
{
	hgHwReport.counters[0] = step;
}

void hgHwCounter(unsigned index, uint32_t value)
{
	if (index >= 4u && index <= 11u)
		hgHwReport.counters[index] = value;
}

void hgHwLidCount(uint32_t sleeps, uint32_t framesShut, uint32_t notSwitched)
{
	hgHwReport.counters[13] = 0xA0000000u | (sleeps > 255u ? 255u : sleeps) | (framesShut > 65535u ? 65535u : framesShut) << 8 |
	                          (notSwitched > 15u ? 15u : notSwitched) << 24;
}

void hgHwScrollMeasured(const uint16_t words[4], unsigned why1, unsigned why2, uint32_t detail, uint32_t frames)
{
	const int exact = !why1 && !why2;
	hgHwReport.counters[12] = (why1 & 15u) | ((why2 & 15u) << 4) | (detail << 8);
	hgHwReport.counters[7] = frames;
	for (unsigned i = 0; i < 4; i++) {
		hgHwScrollInfo[1 + i] = exact ? (words[i] & 511u) : 0u;
		hgHwReport.scroll[i] = (uint16_t)hgHwScrollInfo[1 + i];
	}
	hgHwScrollInfo[5] = frames;
	hgHwScrollInfo[0] = exact ? 1u : 2u;
	const HomeGuestBoot *boot = hgBoot();
	if (boot && (boot->flags & HGA_BOOT_HARDWARE)) {       // a session under today's loader has no such fields
		HomeGuestReport *r = (HomeGuestReport *)&hgLoaderBoot()->report;
		r->reserved[1] |= exact ? HGA_HW_REPORT_SCROLL_MEASURED : HGA_HW_REPORT_SCROLL_UNKNOWN;
	}
}

// From hgExit, interrupts off, both screens black. The supervisor of a hardware session writes the four
// words back itself from the report; the guest does it too on its own ways out, so that they are right
// from the moment it lets go. Before a reading the menu has written none of them: nothing to write back.
void hgHwScrollPutBack(void)
{
	hgHwReport.counters[3] = __hg_vblank_count - s_frameBase;
	if (hgHwScrollInfo[0]) {
		volatile u16 *const hidden = (volatile u16 *)0x04000014;   // layer 1 x, y; layer 2 x, y (HGA_HW_MAIN_WO)
		for (unsigned i = 0; i < 4; i++)
			hidden[i] = (u16)hgHwScrollInfo[1 + i];
	}
	hgHwStep(HG_HW_STEP_RETURNED);        // the supervisor copies the report the moment the guest stops
}

// A few frames in which the exit must not be taken although no card request is open: the scroll reading
// (block B, the display word and the palette are not the menu's then, and a capture may be running).
void hgHwLeaveHold(bool hold)
{
	s_hold = hold;
}

void hgHwVisitBegin(void)
{
	if (s_begun)
		return;
	s_begun = true;
	s_level = HW_BLACK;
	s_step = 0;
	hgHwMenuBright[0] = hgHwMenuBright[1] = 0;
	photoOfThisVisit();
	s_begun = true;
	if (s_stroke) {
		s_level = 0;                        // no fade: the photo and the plain colour stand
		s_lowerSlid = !s_page;              // a fresh start finds no layer on: only the plain colour
	}
	// The report block, in place from the first moment: the supervisor copies it whenever the guest stops.
	hgHwReport.counters[0] = HG_HW_STEP_ENTERED;
	hgHwReport.counters[1] = 0x454D4F48u;   // 'HOME'
	hgHwReport.counters[12] = HG_HW_WHY_NOT_TRIED | (HG_HW_WHY_NOT_TRIED << 4);
	hgHwReport.counters[13] = 0xFFFFFFFFu;  // no write watch of its own
	const HomeGuestBoot *boot = hgBoot();
	if (boot && (boot->flags & HGA_BOOT_HARDWARE))
		((HomeGuestReport *)&hgLoaderBoot()->report)->reserved[0] = (uint32_t)&hgHwReport;
	const u32 irq = armIrqLockByPsr();
	writeWords();                           // full black already in a hardware session; said again here
	armIrqUnlockByPsr(irq);
	threadPrepare(&s_leaveThread, leaveMain, NULL, &s_leaveStack[sizeof(s_leaveStack)], HW_LEAVE_PRIO);
	threadAttachLocalStorage(&s_leaveThread, NULL);
	threadStart(&s_leaveThread);
}

void hgHwVisitOpen(void)
{
	const u32 irq = armIrqLockByPsr();
	if (!s_closing) {
		s_strokeTo = s_upperTo = MO_Q;
		s_upperAsks = false;
		if (s_white) {
			s_whiteGoes = true;
			if (s_photoScreen == 2u)                // the page's screen is the white one
				s_span = OPEN_SPAN;
		}
		if (!s_stroke)
			s_step = -(HW_BLACK / HW_FADE_FRAMES);
		hgHwStep(HG_HW_STEP_OPENING);
	}
	armIrqUnlockByPsr(irq);
}

void hgHwVisitClose(u32 code, u32 detail)
{
	const u32 irq = armIrqLockByPsr();
	if (!s_closing) {                       // the first close wins, as the first exit request does
		s_closing = true;
		hgHwStep(HG_HW_STEP_CLOSING);
		s_leaveCode = code;
		s_leaveDetail = detail;
		s_photoHeld = false;                // this way out is black on both screens, from where they stand
		s_whiteGoes = true;
		s_strokeTo = s_lower;
		s_step = HW_BLACK / HW_FADE_FRAMES;
#if HG_SAYS_ABI_MINOR >= 6
		// The game's own end (Close, Switch): the loader holds both screens white until the console starts again.
		if ((code == HGA_EXIT_CLOSE || code == HGA_EXIT_SWITCH) && s_level == 0) {
			s_toWhite = !s_toPaper;
			s_step = s_paperStands ? HW_BLACK : HW_BLACK / HW_WHITE_FRAMES;   // (the next tick then asks for the exit)
		} else {
			s_toPaper = false;
		}
#endif
		if (s_level >= HW_BLACK)            // nothing was shown yet: there is nothing to close
			hgRequestLeave(code, detail);
	}
	armIrqUnlockByPsr(irq);
}

#if HG_SAYS_ABI_MINOR >= 9
// Back before Home's own page stands. false: not this way (hgHwVisitClose).
bool hgHwVisitCloseEarly(u32 detail)
{
	const u32 irq = armIrqLockByPsr();
	const bool goes = s_page && s_upperOn && !s_closing && !s_level && hgAsideAllowed();
	if (goes) {
		s_closing = s_early = true;
		hgHwStep(HG_HW_STEP_CLOSING);
		s_leaveCode = HGA_EXIT_RESUME;
		s_leaveDetail = detail;
		s_earlyPlain = *(vu16 *)0x05000400u;
		s_strokeTo = 0;
		s_lowerWait = 0;
	}
	armIrqUnlockByPsr(irq);
	return goes;
}
#endif

#if QUICK_SWAP
// The end of a hop: Home's last two pictures stand as the loader wants them (home_hop.h), both words of brightness 0. No fade: out at the next safe point.
bool hgHwVisitStood;
void hgHwVisitStand(u32 detail)
{
	const u32 irq = armIrqLockByPsr();
	if (!s_closing) {
		s_closing = hgHwVisitStood = true;
		hgHwStep(HG_HW_STEP_CLOSING);
		hgRequestLeave(HGA_EXIT_RESUME, detail);
	}
	armIrqUnlockByPsr(irq);
}
#endif

void hgHwVisitCloseAside(u32 detail)
{
	const u32 irq = armIrqLockByPsr();
	if (!s_closing) {
		s_closing = true;
		s_asideMode = true;
		s_asideWait = 0;
		hgHwStep(HG_HW_STEP_CLOSING);
		s_leaveCode = HGA_EXIT_RESUME;      // should the first thread not come in time
		s_leaveDetail = detail;
		if (s_stroke) {
#if HG_SAYS_ABI_MINOR >= 9
			s_earlyPlain = *(vu16 *)0x05000400u;
#endif
			s_strokeTo = 0;
			s_whiteGoes = true;
			spanWhole();
			s_lowerWait = s_upperOn ? 0 : STROKE_WAIT;   // turned round in the opening: the photo is there already
		} else
			s_step = HW_BLACK / HW_FADE_FRAMES;
		if (s_level >= HW_BLACK)
			s_atBlack = true;
	}
	armIrqUnlockByPsr(irq);
}

bool hgHwVisitWhite(void) { return s_toWhite && s_level >= HW_BLACK; }
// `stands`: both screens show nothing but the colours already, and no fade is needed.
void hgHwVisitPaper(bool stands) { s_toPaper = true; s_paperStands = stands; }
int hgHwVisitPaperGone(void) { return s_toPaper && s_closing ? (s_level + 63) / 64 : 0; }
bool hgHwVisitAtBlack(void) { return s_asideMode && s_atBlack; }
u32 hgHwVisitFrame(void) { return __hg_vblank_count - s_frameBase; }

void hgHwVisitAgain(void)
{
	const u32 irq = armIrqLockByPsr();
	s_level = HW_BLACK;
	s_step = 0;
	s_closing = s_asideMode = s_atBlack = false;
#if HG_SAYS_ABI_MINOR >= 9
	s_early = s_earlyGone = false;
#endif
	photoOfThisVisit();
	if (s_stroke)
		s_level = 0;
	s_asideWait = 0;
	s_penWait = 0;
	s_firstShown = 0;
	s_frameBase = __hg_vblank_count;
	for (unsigned i = 0; i < 14; i++)
		hgHwReport.counters[i] = 0;
	for (unsigned i = 0; i < 4; i++)
		hgHwReport.scroll[i] = 0;
	hgHwScrollInfo[0] = 0;                   // the game's scroll words are read anew before Home writes them
	hgHwReport.counters[0] = HG_HW_STEP_ENTERED;
	hgHwReport.counters[1] = 0x454D4F48u;
	hgHwReport.counters[12] = HG_HW_WHY_NOT_TRIED | (HG_HW_WHY_NOT_TRIED << 4);
	hgHwReport.counters[13] = 0xFFFFFFFFu;
	const HomeGuestBoot *boot = hgBoot();
	if (boot && (boot->flags & HGA_BOOT_HARDWARE))
		((HomeGuestReport *)&hgLoaderBoot()->report)->reserved[0] = (uint32_t)&hgHwReport;
	writeWords();
	armIrqUnlockByPsr(irq);
}

// Every VBlank, in the interrupt, after the menu's own handler (so its words of this frame are in).
// The way back to the game under a loader that lets the photo grow on by itself (HGA_BOOT_GROWS): the page is gone in five
// refreshes, the photo goes on for three or four more while the loader begins to bring the game's memory back.
static bool growsOn(void)
{
	const HomeGuestBoot *boot = hgBoot();
	return s_closing && s_asideMode && boot && boot->flags & HGA_BOOT_GROWS;
}
#define HW_LOWER_LAST 240                       // from here on the page goes out at once

void hgHwVisitTick(void)
{
	if (!s_begun)                           // a vertical blank inside the constructors: a photo may be standing
		return;
	s32 level = s_level + s_step;
	if (level <= 0) {
		level = 0;
		s_step = 0;
	}
	if (level >= HW_BLACK) {
		level = HW_BLACK;
		s_step = 0;
	}
	s_level = level;
	if (s_whiteGoes)
		s_white = s_white > WHITE_STEP ? s_white - WHITE_STEP : 0;
	if (s_stroke && s_step == 0 && level == 0) {
		if (s_lowerWait)
			--s_lowerWait;
		else
			s_lower = growsOn() && s_lower <= HW_LOWER_LAST ? 0 : mo_snap_toward(s_lower, s_strokeTo);
		if (s_upperOn && growsOn()) {
			s_upper = hgaGrow(s_upper);
		} else if (s_upperOn) {
			const s32 target = s_upperGoes && !s_closing ? s_upperTo : s_strokeTo;
			// smaller on its way out of the game: a new size in every refresh, so that it does not stand between the loader's part and this one
			s_upper = s_upperGoes && !s_closing && s_upper < target ? (s32)hgaShrink((u32)s_upper, (u32)target) : mo_snap_toward(s_upper, target);
			// The stroke's last poses round to one size (topPhotoBox): it stood a frame, then moved once more. The
			// pose before them goes straight to rest.
			if (s_upperGoes && !s_closing && s_upperTo == MO_Q && s_upper > HW_UPPER_LAST)
				s_upper = MO_Q;
		}
	}
	writeWords();
	if (level < HW_BLACK && (!s_stroke || s_lower > 0) && !s_page && !s_firstShown) {
		s_firstShown = __hg_vblank_count;
		hgHwReport.counters[2] = s_firstShown - s_frameBase;
	}
#if HG_SAYS_ABI_MINOR >= 9
	if (s_early) {
		if (s_lower == 0 && s_upper == 0) {     // the photo whole, nothing but the plain colour on the other screen
			s_early = false;
			s_earlyGone = true;
		}
		return;
	}
#endif
	bool arrived = s_stroke && s_asideMode ? s_lower == 0 && !s_white && (!s_upperOn || s_upper == 0 || growsOn()) : level >= HW_BLACK;
	// A pen Home has taken is not the game's: Home goes when it is lifted, or after ten seconds, as the loader waits for keys.
	if (s_closing && arrived && hgServicePenDown() && s_penWait < HW_PEN_WAIT) {
		s_penWait++;
		arrived = false;
	}
	if (s_closing && arrived) {
		if (s_asideMode) {
			s_atBlack = true;                             // the first thread puts Home aside (hgAside) ...
			if (++s_asideWait > HW_ASIDE_WAIT) {          // ... or it is busy elsewhere for too long: the old exit
				s_asideMode = false;
				s_photoHeld = false;
				s_level = HW_BLACK;
				writeWords();                             // that exit wants both words full black
				hgRequestLeave(s_leaveCode, s_leaveDetail);
			}
		} else
			hgRequestLeave(s_leaveCode, s_leaveDetail);   // both words are full black from this frame on
	}
}

bool hgHwVisitMoving(void) { return s_step != 0 || (s_stroke && s_lower != s_strokeTo); }
bool hgHwVisitClosing(void) { return s_closing; }
u32 hgHwVisitFirstShown(void) { return s_firstShown; }
#endif
