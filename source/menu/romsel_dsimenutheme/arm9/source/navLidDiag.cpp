// Lid and power-management diagnostics: see navLidDiag.h for the ring, where
// the records go and why they are never dropped with the general queue.
//
// What it is meant to settle (the test DSi, v59e35/v59e36: the panel lit white with the
// lid shut): whether the console enters hardware sleep while the lid is shut,
// and what the ARM9 had on its screens and power bits at close, at black, while
// shut and at open.
//  - Calico's ARM9 power-management event handler (PmEvent_OnSleep/OnWakeup/
//    OnReset) only bumps counters here; the counters are logged from the main
//    thread when they move. On this runtime the ARM9's handlers run from the
//    ARM9's own pmEnterSleep() (OnSleep, then OnWakeup) and from exit (OnReset);
//    nothing in the menu calls pmEnterSleep and the menu's ARM7 does not run
//    pmMainLoop, so a non-zero sleep= is itself the finding.
//  - A sleep that bypassed the ARM9 would show anyway: in hardware sleep the
//    VBlanks and the system tick stop while the RTC runs, so "lid open" prints
//    all three over the shut period (shut=..VB ms=.. rtc_shut=..s).
#include "navLidDiag.h"
#include "navTrace.h"
#include "gamePreview.h"
#include "common/twlmenusettings.h"

#include <nds.h>
#include <calico/nds/pm.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>

extern volatile u32 vblankCount;
u32 navLogNextSequence(void);   // navCatalogue.cpp: the general queue's event counter

namespace {

NavLidRing ring;
bool initDone = false;

// ---- Calico's power-management events (ARM9) ---------------------------------------
// The handler runs in whatever context Calico calls it from (pmEnterSleep's
// caller, or exit): it only counts and stamps. No logging, no allocation.
PmEventCookie pmCookie;
volatile u32 pmSleeps = 0, pmWakes = 0, pmResets = 0;
volatile u32 pmLastEvent = 0xFF, pmLastVb = 0, pmLastTick = 0;
u32 pmSeenSleeps = 0, pmSeenWakes = 0, pmSeenResets = 0;

void onPmEvent(void *, PmEvent event) {
	if (event == PmEvent_OnSleep) ++pmSleeps;
	else if (event == PmEvent_OnWakeup) ++pmWakes;
	else if (event == PmEvent_OnReset) ++pmResets;
	pmLastEvent = (u32)event;
	pmLastVb = vblankCount;
	pmLastTick = navTicks();
}

// ---- one lid cycle ------------------------------------------------------------------
const unsigned kShutSamplesMax = 5;   // one a second for the first five seconds shut
const u32 kShutSampleEveryVb = 60;
u32 closeVb = 0, lastShutVb = 0;
u64 closeMs = 0;
long closeRtc = 0;
unsigned shutSamples = 0, shutSkipped = 0;

void note(NavLidRing::Kind kind, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void note(NavLidRing::Kind kind, const char *fmt, ...) {
	char text[NavLidRing::kLen + 1];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(text, sizeof(text), fmt, ap);   // one past kLen: the ring counts a truncation
	va_end(ap);
	ring.push(kind, navLogNextSequence(), vblankCount, navTicks(), text);
}

// What the ARM9 can see of the screens and of power management, in one fixed form.
//   sleepok  pmIsSleepAllowed() on the ARM9 (0 expected: mainAll.cpp clears it)
//   powcnt   REG_POWERCNT, the ARM9's POWCNT (LCD, 2D A/B, 3D, the LCD swap)
//   mb       REG_MASTER_BRIGHT / REG_MASTER_BRIGHT_SUB (main engine / sub engine)
//   disp     REG_DISPCNT / REG_DISPCNT_SUB, whole (mode bits 16-17, forced blank bit 7, layers)
//   preview  owns the top screen / still loading / lid hold after opening
//   pm       the handler's sleep / wakeup / reset counts
int state(char *out, size_t size) {
	return snprintf(out, size,
	                "sleepok=%d powcnt=%04lX mb=%04X/%04X disp=%08lX/%08lX preview=%d/%d/%d pm=%lu/%lu/%lu",
	                pmIsSleepAllowed() ? 1 : 0, (unsigned long)(REG_POWERCNT & 0xFFFF),
	                (unsigned)REG_MASTER_BRIGHT, (unsigned)REG_MASTER_BRIGHT_SUB,
	                (unsigned long)REG_DISPCNT, (unsigned long)REG_DISPCNT_SUB,
	                gamePreviewOwnsTopScreen() ? 1 : 0, gamePreviewBusy() ? 1 : 0, gamePreviewLidHolding() ? 1 : 0,
	                (unsigned long)pmSleeps, (unsigned long)pmWakes, (unsigned long)pmResets);
}

// The handler's counters, logged from here when they have moved.
void pmCheck() {
	const u32 s = pmSleeps, w = pmWakes, r = pmResets;
	if (s == pmSeenSleeps && w == pmSeenWakes && r == pmSeenResets) return;
	pmSeenSleeps = s; pmSeenWakes = w; pmSeenResets = r;
	note(NavLidRing::Key, "pm event sleep=%lu wake=%lu reset=%lu last=%lu at vb=%lu tick=%lu",
	     (unsigned long)s, (unsigned long)w, (unsigned long)r, (unsigned long)pmLastEvent,
	     (unsigned long)pmLastVb, (unsigned long)pmLastTick);
}

} // namespace

void navLidDiagInit(void) {
	if (initDone) return;
	initDone = true;
	ring.clear();
	if (!navTrace()) return;
	pmAddEventHandler(&pmCookie, onPmEvent, NULL);
	// With sleep mode off bgOperations() never calls customSleep(), and this ring
	// then records no lid at all: say which it is, once, first.
	char st[NavLidRing::kLen];
	state(st, sizeof(st));
	note(NavLidRing::Key, "lid diag on sleepmode=%d %s", ms().sleepMode ? 1 : 0, st);
}

void navLidDiag(NavLidDiagEvent e) {
	if (!navTrace()) return;
	pmCheck();
	char st[NavLidRing::kLen];
	switch (e) {
	case NavLidDiagClose:
		closeVb = lastShutVb = vblankCount;
		closeMs = navMonotonicMs();
		closeRtc = (long)time(NULL);
		shutSamples = shutSkipped = 0;
		state(st, sizeof(st));
		note(NavLidRing::Key, "lid close rtc=%ld %s", closeRtc, st);
		break;
	case NavLidDiagBlack:
		state(st, sizeof(st));
		note(NavLidRing::Key, "lid black after=%luVB %s", (unsigned long)(vblankCount - closeVb), st);
		break;
	case NavLidDiagShut:
		if (vblankCount - lastShutVb < kShutSampleEveryVb) return;
		lastShutVb = vblankCount;
		if (shutSamples >= kShutSamplesMax) { ++shutSkipped; return; }
		++shutSamples;
		state(st, sizeof(st));
		note(NavLidRing::Shut, "lid shut n=%u for=%luVB %s", shutSamples, (unsigned long)(vblankCount - closeVb), st);
		break;
	case NavLidDiagOpen: {
		const long rtc = (long)time(NULL);
		state(st, sizeof(st));
		// shut= VBlanks, ms= the system tick, rtc_shut= the RTC, all over the same
		// stretch: equal (60 VB a second) while awake; in hardware sleep the first
		// two stop and only the RTC runs on.
		note(NavLidRing::Key, "lid open shut=%luVB ms=%lu rtc_shut=%lds samples=%u+%u %s",
		     (unsigned long)(vblankCount - closeVb), (unsigned long)(navMonotonicMs() - closeMs),
		     rtc - closeRtc, shutSamples, shutSkipped, st);
		break;
	}
	}
}

void navLidDiagSleep(bool slept, unsigned stops, unsigned power, const char *why, bool cardGone) {
	if (!navTrace()) return;
	note(NavLidRing::Key, "lid sleep: %s stops=%u power=%02X lights=%s why=%s card=%s", slept ? "yes" : "no", stops, power,
	     power & 0x0C ? "on" : "off", why, cardGone ? "gone" : "there");
}

void navLidDiagFrame(void) {
	if (!navTrace()) return;
	pmCheck();
}

bool navLidDiagPending(void) { return ring.count > 0; }
int navLidDiagWrite(void *f) { return ring.write(static_cast<FILE *>(f)); }
void navLidDiagWritten(int count) { ring.drop(count); }
