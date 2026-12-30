// Stage 0c frame-time probe (STUDY-A-MENU-AS-HOME.md section 11, 0c).
//
// Question: does the normal menu fit its frames at the DS clock (67 MHz) that
// a paused DS game locks the CPU to? Build: make -C romsel_dsimenutheme probe.
// The probe build is the normal menu plus this file; it changes nothing the
// menu does, it only (1) times every frame, (2) presses keys on a fixed
// script, and (3) switches the ARM9 clock between passes.
//
// Frame time = from the VBlank interrupt that starts a frame to the moment the
// menu's main loop next waits for VBlank (the ISR's gl2d drawing included).
// Over 16,715 us means that frame missed its slot. Measured with Calico's
// system tick (33,513,982 / 64 Hz, 1.91 us), which runs off the bus clock and
// is therefore the same unit at 67 and 133 MHz.
//
// Script (60 frames = 1 s), three passes: A at 133 MHz, B at 67 MHz, C at 133
// MHz again (A vs C shows run-to-run noise). In each pass:
//   settle 2 s | browse 6 s idle | carousel: hold Right 3 s, Left 3 s |
//   Y opens Details | details 6 s (case turning by itself) |
//   case: hold Right 4 s, Left 4 s (turning the case by hand) | B back.
// Frames between phases are counted as "transition". The whole run takes about
// two minutes after the menu is ready; then the log is written once to
//   sd:/_nds/TWiLightMenu/stage0-frameprobe.log
// and the probe stops pressing keys (the menu is then usable as normal).
#ifdef STAGE0_FRAMEPROBE
#include <nds.h>
#include <calico.h>
#include <stdio.h>
#include <string.h>
#include "navLibrary.h"
#include "gameCase.h"

extern "C" {
void __real_irqSet(IrqMask mask, IrqHandler handler);
u32 __real_threadIrqWait(bool next_irq, IrqMask mask);
void __real_scanKeys(void);
u32 __real_keysDown(void);
u32 __real_keysHeld(void);
u32 __real_keysUp(void);
u32 __real_keysDownRepeat(void);
u32 __real_keysCurrent(void);
}

namespace {
constexpr u32 kFrameUs = 16715;            // 1 / 59.8261 Hz
constexpr int kBuckets = 600;              // 100 us each: 0..60 ms
constexpr int kBucketUs = 100;
enum Phase : u8 { PhSettle, PhBrowse, PhCarousel, PhDetails, PhCase, PhTransition, PhCount };
const char *const kPhaseName[PhCount] = {"settle", "browse", "carousel", "details", "case", "transition"};
constexpr int kPasses = 3;
const int kPassMhz[kPasses] = {133, 67, 133};
const char kPassName[kPasses] = {'A', 'B', 'C'};

struct Stat {
	u32 frames, over, sumUs, maxUs, isrMaxUs, inDetails, inRecent;
	u16 hist[kBuckets + 1];
	u16 isrHist[kBuckets + 1];
};
Stat s_stat[kPasses][PhCount];

// ---- time
inline u64 now() { return tickGetCount(); }
inline u32 toUs(u64 t) { return (u32)((t * 1000000ull) / TICK_FREQ); }

// ---- frame meter (ISR + main thread)
IrqHandler s_menuVblank = nullptr;
volatile u64 s_frameStart = 0;
volatile bool s_frameOpen = false, s_waited = true;
volatile u32 s_vblanks = 0;
volatile u32 s_lastIsrUs = 0;

// ---- script state
volatile bool s_started = false, s_done = false, s_written = false;
volatile int s_pass = 0;
volatile Phase s_phase = PhSettle;
u32 s_scriptHeld = 0, s_prevScriptHeld = 0, s_scriptDown = 0, s_scriptUp = 0, s_scriptRepeat = 0;
u32 s_repeatCount = 0;
u32 s_firstScanVb = 0;
bool s_sawScan = false;
u16 s_clockBefore[kPasses], s_clockAfter[kPasses];
bool s_detailsReached[kPasses];

void record(u32 us) {
	if (!s_started || s_done || s_pass < 0 || s_pass >= kPasses) return;
	Stat &st = s_stat[s_pass][s_phase];
	st.frames++;
	st.sumUs += us;
	if (us > st.maxUs) st.maxUs = us;
	if (us > kFrameUs) st.over++;
	int b = us / kBucketUs; if (b > kBuckets) b = kBuckets;
	if (st.hist[b] < 0xFFFF) st.hist[b]++;
	int ib = s_lastIsrUs / kBucketUs; if (ib > kBuckets) ib = kBuckets;
	if (st.isrHist[ib] < 0xFFFF) st.isrHist[ib]++;
	if (s_lastIsrUs > st.isrMaxUs) st.isrMaxUs = s_lastIsrUs;
	if (gameCaseInDetails()) st.inDetails++;
	if (navLibraryRecent()) st.inRecent++;
}

void probeVblank() {
	const u64 t = now();
	s_vblanks++;
	if (s_waited || !s_frameOpen) { s_frameStart = t; s_frameOpen = true; s_waited = false; }
	if (s_menuVblank) s_menuVblank();
	s_lastIsrUs = toUs(now() - t);
}

void setClock(bool fast) {
	u16 v = REG_SCFG_CLK;
	v = fast ? (v | 1) : (v & ~1);
	REG_SCFG_CLK = v;
	for (volatile int i = 0; i < 64; i++) {}
}

// ---- the script, advanced once per scanKeys() on the main thread
enum Step : u8 { StWaitReady, StLeaveRecent, StSettle, StBrowse, StRight, StGap1, StLeft, StGap2,
                 StPressY, StWaitDetails, StOpenGap, StDetails, StCaseRight, StGap3, StCaseLeft, StGap4,
                 StPressB, StWaitBrowse, StNextPass, StWrite, StIdle, StNudge };
Step s_step = StWaitReady;
u32 s_stepVb = 0;
int s_tries = 0;

void go(Step st) { s_step = st; s_stepVb = s_vblanks; }
u32 age() { return s_vblanks - s_stepVb; }

void writeLog();

void advance() {
	u32 held = 0;
	switch (s_step) {
	case StWaitReady:
		if (!s_sawScan) { s_sawScan = true; s_firstScanVb = s_vblanks; }
		if (s_vblanks - s_firstScanVb >= 600) { s_started = true; s_tries = 0; s_phase = PhTransition; go(StLeaveRecent); }
		break;
	case StLeaveRecent:
		if (!navLibraryRecent()) { go(StNextPass); s_pass = -1; break; }
		if (age() < 4) held = KEY_DOWN;
		else if (age() > 120) { if (++s_tries > 3) { go(StNextPass); s_pass = -1; } else go(StLeaveRecent); }
		break;
	case StNextPass:
		if (s_pass >= 0) s_clockAfter[s_pass] = REG_SCFG_CLK;
		s_pass++;
		if (s_pass >= kPasses) { s_pass = kPasses - 1; s_done = true; go(StWrite); break; }
		s_clockBefore[s_pass] = REG_SCFG_CLK;
		setClock(kPassMhz[s_pass] == 133);
		s_phase = PhSettle; go(StSettle);
		break;
	case StSettle: if (age() >= 120) { s_phase = PhBrowse; go(StBrowse); } break;
	case StBrowse: if (age() >= 360) { s_phase = PhCarousel; go(StRight); } break;
	case StRight: held = KEY_RIGHT; if (age() >= 180) { s_phase = PhTransition; go(StGap1); } break;
	case StGap1: if (age() >= 30) { s_phase = PhCarousel; go(StLeft); } break;
	case StLeft: held = KEY_LEFT; if (age() >= 180) { s_phase = PhTransition; go(StGap2); } break;
	case StGap2: if (age() >= 60) { s_tries = 0; go(StPressY); } break;
	case StPressY: if (age() < 4) held = KEY_Y; else go(StWaitDetails); break;
	case StWaitDetails:
		if (gameCaseInDetails()) { s_detailsReached[s_pass] = true; go(StOpenGap); }
		else if (age() >= 180) {
			if (++s_tries > 4) go(StNextPass);            // no game under the cursor: skip Details
			else go(StNudge);                              // try the next item
		}
		break;
	case StOpenGap: if (age() >= 60) { s_phase = PhDetails; go(StDetails); } break;
	case StDetails: if (age() >= 360) { s_phase = PhCase; go(StCaseRight); } break;
	case StCaseRight: held = KEY_RIGHT; if (age() >= 240) { s_phase = PhTransition; go(StGap3); } break;
	case StGap3: if (age() >= 30) { s_phase = PhCase; go(StCaseLeft); } break;
	case StCaseLeft: held = KEY_LEFT; if (age() >= 240) { s_phase = PhTransition; go(StGap4); } break;
	case StGap4: if (age() >= 30) go(StPressB); break;
	case StPressB: if (age() < 4) held = KEY_B; else go(StWaitBrowse); break;
	case StWaitBrowse:
		if (!gameCaseInDetails() && age() >= 90) go(StNextPass);
		else if (age() >= 300) go(StPressB);
		break;
	case StWrite:
		if (!s_written) { s_written = true; writeLog(); }
		go(StIdle);
		break;
	case StIdle: break;
	case StNudge: if (age() < 2) held = KEY_RIGHT; else if (age() >= 60) go(StPressY); break;
	}
	s_prevScriptHeld = s_scriptHeld;
	s_scriptHeld = held;
	s_scriptDown = held & ~s_prevScriptHeld;
	s_scriptUp = s_prevScriptHeld & ~held;
	// key repeat like libnds (delay 25 scans, then every 5) for scripted holds
	if (!held || s_scriptDown) s_repeatCount = 0; else s_repeatCount++;
	s_scriptRepeat = s_scriptDown | ((s_repeatCount >= 25 && (s_repeatCount - 25) % 5 == 0) ? held : 0);
}

u32 pct(const u16 *h, u32 n, u32 num) {
	if (!n) return 0;
	const u32 target = (n * num + 99) / 100;
	u32 seen = 0;
	for (int b = 0; b <= kBuckets; b++) { seen += h[b]; if (seen >= target) return (u32)(b + 1) * kBucketUs; }
	return (u32)(kBuckets + 1) * kBucketUs;
}

void writeLog() {
	FILE *f = fopen("sd:/_nds/TWiLightMenu/stage0-frameprobe.log", "wb");
	if (!f) return;
	fprintf(f, "stage0-frameprobe v1 compiled=%s %s tick_hz=%lu frame_us=%lu bucket_us=%d\r\n", __DATE__, __TIME__,
	        (unsigned long)TICK_FREQ, (unsigned long)kFrameUs, kBucketUs);
	for (int p = 0; p < kPasses; p++) {
		fprintf(f, "pass=%c want_mhz=%d scfg_clk_before=0x%04X scfg_clk_after=0x%04X details_reached=%d\r\n", kPassName[p], kPassMhz[p],
		        s_clockBefore[p], s_clockAfter[p], s_detailsReached[p] ? 1 : 0);
		for (int ph = PhBrowse; ph < PhCount; ph++) {
			const Stat &st = s_stat[p][ph];
			fprintf(f, "phase=%s pass=%c mhz=%d frames=%lu busy_mean_us=%lu busy_p50_us=%lu busy_p95_us=%lu busy_p99_us=%lu busy_max_us=%lu over_16715us=%lu isr_p95_us=%lu isr_max_us=%lu in_details=%lu in_recent=%lu\r\n",
			        kPhaseName[ph], kPassName[p], kPassMhz[p], (unsigned long)st.frames,
			        (unsigned long)(st.frames ? st.sumUs / st.frames : 0), (unsigned long)pct(st.hist, st.frames, 50),
			        (unsigned long)pct(st.hist, st.frames, 95), (unsigned long)pct(st.hist, st.frames, 99), (unsigned long)st.maxUs,
			        (unsigned long)st.over, (unsigned long)pct(st.isrHist, st.frames, 95), (unsigned long)st.isrMaxUs,
			        (unsigned long)st.inDetails, (unsigned long)st.inRecent);
		}
		// raw histograms (bucket index:count, non-zero only) for re-analysis
		for (int ph = PhBrowse; ph < PhTransition; ph++) {
			const Stat &st = s_stat[p][ph];
			fprintf(f, "hist phase=%s pass=%c", kPhaseName[ph], kPassName[p]);
			for (int b = 0; b <= kBuckets; b++) if (st.hist[b]) fprintf(f, " %d:%u", b, st.hist[b]);
			fprintf(f, "\r\n");
		}
	}
	fprintf(f, "end\r\n");
	fclose(f);
}
} // namespace

extern "C" {
void __wrap_irqSet(IrqMask mask, IrqHandler handler) {
	if (mask == IRQ_VBLANK) { s_menuVblank = handler; __real_irqSet(mask, probeVblank); return; }
	__real_irqSet(mask, handler);
}

u32 __wrap_threadIrqWait(bool next_irq, IrqMask mask) {
	if (mask & IRQ_VBLANK) {
		if (s_frameOpen && !s_waited) {
			s_waited = true;
			record(toUs(now() - s_frameStart));
		}
	}
	return __real_threadIrqWait(next_irq, mask);
}

void __wrap_scanKeys(void) { __real_scanKeys(); advance(); }
u32 __wrap_keysDown(void) { return __real_keysDown() | s_scriptDown; }
u32 __wrap_keysHeld(void) { return __real_keysHeld() | s_scriptHeld; }
u32 __wrap_keysUp(void) { return __real_keysUp() | s_scriptUp; }
u32 __wrap_keysDownRepeat(void) { return __real_keysDownRepeat() | s_scriptRepeat; }
u32 __wrap_keysCurrent(void) { return __real_keysCurrent() | s_scriptHeld; }

// navInput.cpp samples the pad register directly for its D-pad timing.
u32 stage0ProbeRawKeys(void) { return s_scriptHeld & 0x3FF; }
}
#endif
