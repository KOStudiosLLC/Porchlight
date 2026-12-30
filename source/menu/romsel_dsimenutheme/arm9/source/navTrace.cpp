#include "navTrace.h"
#include "navSelectSheetView.h"
#include "gameCover.h"
#include "gameCase.h"
#include "gamePreview.h"
#include "gameSfx.h"
#include "cardRun.h"
#include "navCatalogue.h"
#include "navInput.h"
#include "navTransition.h"
#include "navLidDiag.h"
#include "sound.h"
#include "common/navHooks.h"
#include "graphics/FontGraphic.h"
#include <time.h>
#include <malloc.h>

#include <nds.h>
#include <calico/nds/wlmgr.h>
#include <calico/system/tick.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#ifdef HOME_GUEST_HW
#include "homeGuestRuntime.h"
#endif

extern volatile u32 vblankCount;

// The SD mailbox's own evidence, from my_sd.c and from the ARM7's side of the
// shared block. Always reported, never gated on NAV_TRACE: this is how anyone
// checks that the card driver ran each request exactly once
// (universal/include/common/sdMailbox.h).
extern "C" u32 my_sdio_mailboxRequests;
extern "C" u32 my_sdio_mailboxOverlaps;
extern "C" u32 my_sdio_mailboxRefusals;
extern "C" u32 my_sdio_mailboxTimeouts;
extern "C" u32 my_sdio_mailboxRetracted;
extern "C" u32 my_sdio_mailboxStalled;
extern "C" u32 my_sdio_mailboxRerings;
extern "C" u32 my_sdio_mailboxFatal;
extern "C" u32 sdMailboxArm9Cached;
extern "C" u32 my_sdio_arm7Executed(void);
extern "C" u32 my_sdio_arm7Ignored(void);
extern "C" u32 my_sdio_arm7LastRequest(void);
extern "C" bool my_sdio_arm7HoldsAsyncMailbox(void);

// Linker-script symbol: the end of .bss, which is where the heap starts.
extern "C" char __end__[];
extern "C" char *fake_heap_end;

namespace {

bool traceOn = false;
bool clockStarted = false;
time_t sessionRtc = 0;
long sessionOffset = -1;
bool sessionCommitted = false;
u32 batchAttempt = 0, batchCommitted = 0, logFailures = 0, lastCommittedVb = 0;
u32 resourceSamples = 0, resourceMinFree = ~0u, resourceMaxUsed = 0, allocationFailures = 0;
#ifndef NAV_DIAG_BUILD
#define NAV_DIAG_BUILD "unlabelled"
#endif

// 250us at 33513982Hz. Buckets 0..31 are 250us each, covering 0..8ms; 32..39
// are 8/12/16/24/32/48/64/96ms+. p95 is therefore exact to 250us below 8ms,
// which is what the 4.0ms ISR_TOTAL gate needs.
const u32 TICKS_PER_BUCKET = 8378;
const int LIN_BUCKETS = 32;
const int LOG_BUCKETS = 15;
const int BUCKETS = LIN_BUCKETS + LOG_BUCKETS;
// Upper edges of the log buckets, in MICROSECONDS.
//
// This used to stop at 96ms, which made p50 and p95 read a flat 96000 - and
// therefore mean nothing at all - for the four spans that legitimately run
// longer than that: move total (~150-170ms, nine vblanks of deliberate slide),
// rest->f0 (~200ms), folder enter (250-350ms) and page flip. Those are four of
// the numbers the acceptance is written against. mean and max were always exact
// because they come from running totals rather than the histogram, but a
// percentile that is really a saturation marker is worse than no percentile.
const u32 logEdgeUs[LOG_BUCKETS] = {12000,  16000,  24000,  32000,  48000,
                                    64000,  96000,  128000, 160000, 200000,
                                    250000, 300000, 400000, 600000, 0xFFFFFFFFu};

struct Span {
	u32 count;
	// 64-bit on purpose. At 33.5MHz a 20ms browse-loop iteration is 670,000
	// ticks, so a u32 sum wraps after about 6,400 iterations - two minutes -
	// and the reported mean would then be nonsense for exactly the spans that
	// run longest. Round 13's lesson was the instrument, not the clip.
	u64 sumTicks;
	u32 maxTicks;
	u32 t0;
	bool open;
	// u32 rather than u16: an hour of browsing is ~180,000 iterations and a
	// saturating bucket would silently skew every percentile computed from it.
#ifndef HOME_GUEST
	u32 hist[BUCKETS];      // not in Home: 6 KB of the window that a kept Home has in every game. Count, mean and longest are there
#endif
};

Span spans[NavSpanCount];
u32 histSaturated = 0;

struct VbSpan {
	u32 count;
	u32 sumVb;
	u32 maxVb;
	u32 v0;
	u32 dropped;   // samples thrown away as fabricated; see navVbSpanEndAt()
	bool open;
};
VbSpan vbSpans[NavVbSpanCount];

const char *spanName[NavSpanCount] = {
    "move total", "move clear",  "art fallback", "art decode", "art convert",
    "art commit", "swap",        "dir scan",   "info entry", "info page",
    "cat open",   "savesettings", "rest->f0",  "iteration",  "isr total",
    "ring read",  "folder enter", "page flip",
    "titleupdate", "textupdate", "iconupdate", "bgops",
    "fade out",   "dir update",  "relist",     "icon pals",  "fade wait",
    "isr commit", "isr preview", "isr queue", "isr draw", "isr tail"};

const char *vbSpanName[NavVbSpanCount] = {"move -> slide start",
                                          "move -> pixels",
                                          "rest -> first frame", "row -> slide start"};

char probeLine[2][192] = {{0}, {0}};
bool probePending[2] = {false, false};

int isrOverCount = 0;
bool isrFallbackDone = false;

#ifndef HOME_GUEST
int bucketOf(u32 ticks) {
	const u32 lin = ticks / TICKS_PER_BUCKET;
	if (lin < (u32)LIN_BUCKETS) return (int)lin;
	const u32 us = navTicksToUs(ticks);
	for (int i = 0; i < LOG_BUCKETS; i++)
		if (us < logEdgeUs[i]) return LIN_BUCKETS + i;
	return BUCKETS - 1;
}

// Upper edge of a bucket, in microseconds, for reporting a percentile.
u32 bucketEdgeUs(int b) {
	if (b < LIN_BUCKETS) return (u32)(b + 1) * 250u;
	// The overflow bucket reports the last finite edge, so "600000" reads as
	// "at least 600ms" rather than as a number that is quietly wrong.
	return logEdgeUs[b - LIN_BUCKETS] == 0xFFFFFFFFu ? 600000u : logEdgeUs[b - LIN_BUCKETS];
}
#endif

#ifdef HOME_GUEST
u32 percentileUs(const Span &, u32, u32) { return 0; }
#else
u32 percentileUs(const Span &s, u32 pctNum, u32 pctDen) {
	if (!s.count) return 0;
	const u32 target = (u32)(((u64)s.count * pctNum + pctDen - 1) / pctDen); // ceil
	u32 seen = 0;
	for (int b = 0; b < BUCKETS; b++) {
		seen += s.hist[b];
		if (seen >= target) return bucketEdgeUs(b);
	}
	return bucketEdgeUs(BUCKETS - 1);
}
#endif

} // namespace

u32 navTicks(void) {
	if (!clockStarted) return 0;
	// Preserve modular system-clock units; Calico samples at /64 (~1.91 us).
	return (u32)(tickGetCount() << 6);
}

u64 navMonotonicMs(void) {
	return tickGetCount() * 1000ull / TICK_FREQ;
}

u32 navTicksToUs(u32 ticks) {
	// 33513982 ticks per second. 64-bit so a 128-second span cannot overflow;
	// this only runs when a span is reported, never inside one.
	return (u32)(((u64)ticks * 1000000ull) / 33513982ull);
}

bool navTrace(void) { return traceOn; }

// NAV_TRACE=2: photographable breadcrumbs even when the SD log tail is lost.
// Three six-digit lanes: state-tag hash, main span, IRQ span; each ends in VB.
// Write the existing 8-bit text bitmap with halfwords (VRAM rejects byte stores).
void navTraceHud(unsigned lane, unsigned code) {
    if (!traceOn || ms().navTrace < 2 || ms().macroMode ||
        ms().theme != TWLSettings::EThemeDSi || !(REG_DISPCNT & DISPLAY_BG2_ACTIVE)) return;
    static u32 marks[3] = {};
    static const u16 glyph[16] = {0x7B6F,0x2492,0x73E7,0x73CF,0x5BC9,0x79CF,0x79EF,0x7249,
        0x7BEF,0x7BCF,0x7BED,0x6BAE,0x7927,0x6B6E,0x79E7,0x79E4};
    const int irq = enterCriticalSection();
    if (lane < 3) marks[lane] = ((code & 0xffff) << 8) | (vblankCount & 255);
    BG_PALETTE[254] = RGB15(0,0,0); BG_PALETTE[255] = RGB15(31,31,31);
#ifdef HOME_GUEST_HW
    // The marks are drawn into a bitmap text layer. A hardware visit's text layer is tiles (graphics/draw2d.h)
    // and the library's layer table is not in its image: no marks on the screen there.
    volatile u16 *const pixels = nullptr;
    if (!pixels) { leaveCriticalSection(irq); return; }
#else
    volatile u16 *pixels = reinterpret_cast<volatile u16 *>(bgGetGfxPtr(2));
#endif
    for (unsigned field = 0; field < 3; ++field) for (unsigned digit = 0; digit < 6; ++digit) {
        const u16 bits = glyph[(marks[field] >> ((5-digit)*4)) & 15];
        for (unsigned y = 0; y < 6; ++y) for (unsigned x = 0; x < 4; x += 2) {
            unsigned pair = 0;
            for (unsigned k = 0; k < 2; ++k) {
                const bool ink = y < 5 && x+k < 3 && (bits & (1u << (14-y*3-x-k)));
                pair |= (ink ? 255u : 254u) << (k*8);
            }
            const unsigned offset = (162+y)*256 + 4+field*110+digit*4+x;
            FontGraphic::pageBuf[false][offset] = pair & 255;
            FontGraphic::pageBuf[false][offset+1] = pair >> 8;
            pixels[offset/2] = pair;
        }
    }
    FontGraphic::textTouched[false] = true;   // the bitmap changed: the next publication carries it (navSheetText.cpp)
    leaveCriticalSection(irq);
}

#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
// Previous Home interval only. PREV+request high byte, request low 24 bits,
// then rotating full flags / saved SOUNDCNT / capture controls. NAV_TRACE off.
void navAudioProbeHud(unsigned previousRequest, unsigned savedControls, unsigned flags, bool available) {
    if (ms().macroMode || ms().theme != TWLSettings::EThemeDSi ||
        !(REG_DISPCNT & DISPLAY_BG2_ACTIVE)) return;
    static const u16 glyph[] = {0x7B6F,0x2492,0x73E7,0x73CF,0x5BC9,0x79CF,0x79EF,0x7249,
        0x7BEF,0x7BCF,0x7BED,0x6BAE,0x7927,0x6B6E,0x79E7,0x79E4,
        0x7BE4,0x6BAD,0x5B6A,0x5FFD,0x7B6F,0x79CF,0x7927,0x0000}; // P R V N O S C space
    u8 chars[3][6];
    if (!available) {
        const u8 noPrev[6] = {19,20,16,17,14,18};
        for (unsigned i = 0; i < 6; ++i) chars[0][i] = noPrev[i];
        for (unsigned row = 1; row < 3; ++row)
            for (unsigned i = 0; i < 6; ++i) chars[row][i] = 23;
    } else {
        chars[0][0]=16; chars[0][1]=17; chars[0][2]=14; chars[0][3]=18;
        chars[0][4]=(previousRequest >> 28) & 15; chars[0][5]=(previousRequest >> 24) & 15;
        for (unsigned i = 0; i < 6; ++i) chars[1][i] = (previousRequest >> ((5-i)*4)) & 15;
        const unsigned page = (vblankCount / 90u) % 3u;
        const u32 value = page == 0 ? flags : page == 1 ? savedControls & 0xFFFFu : savedControls >> 16;
        chars[2][0] = page == 0 ? 15 : page == 1 ? 21 : 22; // F, S, C
        for (unsigned i = 1; i < 6; ++i) chars[2][i] = (value >> ((5-i)*4)) & 15;
    }
    const int irq = enterCriticalSection();
    BG_PALETTE[254] = RGB15(0,0,0); BG_PALETTE[255] = RGB15(31,31,31);
#ifdef HOME_GUEST_HW
    // The marks are drawn into a bitmap text layer. A hardware visit's text layer is tiles (graphics/draw2d.h)
    // and the library's layer table is not in its image: no marks on the screen there.
    volatile u16 *const pixels = nullptr;
    if (!pixels) { leaveCriticalSection(irq); return; }
#else
    volatile u16 *pixels = reinterpret_cast<volatile u16 *>(bgGetGfxPtr(2));
#endif
    for (unsigned field = 0; field < 3; ++field) for (unsigned digit = 0; digit < 6; ++digit) {
        const u16 bits = glyph[chars[field][digit]];
        for (unsigned y = 0; y < 6; ++y) for (unsigned x = 0; x < 4; x += 2) {
            unsigned pair = 0;
            for (unsigned k = 0; k < 2; ++k) {
                const bool ink = y < 5 && x+k < 3 && (bits & (1u << (14-y*3-x-k)));
                pair |= (ink ? 255u : 254u) << (k*8);
            }
            const unsigned offset = (162+y)*256 + 4+field*110+digit*4+x;
            FontGraphic::pageBuf[false][offset] = pair & 255;
            FontGraphic::pageBuf[false][offset+1] = pair >> 8;
            pixels[offset/2] = pair;
        }
    }
    FontGraphic::textTouched[false] = true;
    leaveCriticalSection(irq);
}
#endif

void navTraceInit(void) {
	if (clockStarted) return;
	traceOn = (ms().navTrace != 0);

	// Calico owns the system clock, including timers 2/3. Do not reprogram it.
	clockStarted = true;
	if (traceOn) sessionRtc = time(NULL);

	memset(spans, 0, sizeof(spans));
	memset(vbSpans, 0, sizeof(vbSpans));
	// The lid ring and the ARM9 power-management handler, once traceOn is known.
	navLidDiagInit();
}

void navSpanBegin(int id) {
	if (!traceOn || id < 0 || id >= NavSpanCount) return;
	navTraceHud(1, 0x100 + id);
	Span &s = spans[id];
	s.t0 = navTicks();
	s.open = true;
}

void navSpanAdd(int id, u32 ticks) {
	if (id < 0 || id >= NavSpanCount) return;
	if (id == NavSpanIsrTotal || id >= NavSpanIsrCommit) navTraceHud(2, 0x300 + id);
	if (id == NavSpanIsrTotal) {
		// Always, trace or no trace. 4.0ms is the budget nav_design.md 5.1
		// sets. Only SUSTAINED overruns count: a single long ISR is a card
		// stall, not a design problem, and the counter decays so the fallback
		// can be taken back off again.
		if (navTicksToUs(ticks) > 4000) {
			if (isrOverCount < 1000) isrOverCount++;
		} else if (isrOverCount > 0) {
			isrOverCount--;
		}
	}
	if (!traceOn) return;
	Span &s = spans[id];
	if(id==NavSpanIsrTotal)navSelectViewIsrCost(navTicksToUs(ticks));
	s.count++;
	s.sumTicks += ticks;
	if (ticks > s.maxTicks) s.maxTicks = ticks;
#ifndef HOME_GUEST
	const int b = bucketOf(ticks);
	if (s.hist[b] == 0xFFFFFFFFu) histSaturated++;
	else s.hist[b]++;
#endif
}

void navSpanEnd(int id) {
	if (!traceOn || id < 0 || id >= NavSpanCount) return;
	Span &s = spans[id];
	if (!s.open) return;
	s.open = false;
	navSpanAdd(id, navTicks() - s.t0);
	navTraceHud(1, 0x200 + id);
}

void navVbSpanBegin(int id) {
	if (!traceOn || id < 0 || id >= NavVbSpanCount) return;
	vbSpans[id].v0 = vblankCount;
	vbSpans[id].open = true;
}

void navVbSpanEnd(int id) {
	if (!traceOn || id < 0 || id >= NavVbSpanCount) return;
	navVbSpanEndAt(id, vblankCount);
}

void navVbSpanEndAt(int id, u32 endVb) {
	if (!traceOn || id < 0 || id >= NavVbSpanCount) return;
	VbSpan &v = vbSpans[id];
	if (!v.open) return;
	// endVb is a vblank the ISR already passed, so it can only be at or after v0
	// - unless the ticket is stale: a commit cancelled by cancelBgSubCommit() or
	// superseded while the span was open leaves a stamp from BEFORE it began.
	// Recording that as 0 was the wrong repair - a fabricated sample, pulling the
	// mean toward the answer we expect, and indistinguishable from a genuinely
	// instant commit. Throw it away and count that it happened.
	v.open = false;
	if (endVb - v.v0 >= 0x80000000u) { v.dropped++; return; }
	const u32 d = endVb - v.v0;
	v.count++;
	v.sumVb += d;
	if (d > v.maxVb) v.maxVb = d;
}

u32 navSpanP95us(int id) {
	if (id < 0 || id >= NavSpanCount) return 0;
	return percentileUs(spans[id], 95, 100);
}

u32 navSpanP50us(int id) {
	if (id < 0 || id >= NavSpanCount) return 0;
	return percentileUs(spans[id], 50, 100);
}

bool navIsrOverBudget(void) { return isrOverCount >= 60; }
// Hysteresis, so the fallback comes back OFF. Leaving it latched made every
// flushBgSubCommit two vblanks for the rest of the session, including
// restoreTopScreen's S7 batch - and S7's "back in one vblank" is a matrix row.
bool navIsrUnderBudget(void) { return isrOverCount == 0; }
void navIsrFallbackApplied(void) { isrFallbackDone = true; }

void navTraceHeapProbe(u32 heapStart, u32 heapEnd, u32 freeBytes, int tier, const char *tierWhy) {
	snprintf(probeLine[0], sizeof(probeLine[0]),
	         "nav: heap start 0x%08lX end 0x%08lX free %lu bytes; bss end 0x%08lX; tier T%d (%s)\r\n",
	         (unsigned long)heapStart, (unsigned long)heapEnd, (unsigned long)freeBytes,
	         (unsigned long)(u32)(uintptr_t)__end__, tier, tierWhy ? tierWhy : "");
	probePending[0] = true;
}

void navTraceCardProbe(void) {
	if (!traceOn) return;
	// Three timed reads of a file that is always there, and one timed miss in
	// the flat box-art directory. Replaces the design's "3 MB/s +-30%" estimate
	// with four measurements. Runs once, at boot, before anything is timed.
	const char *mod = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr"
	                                      : "fat:/_nds/TWiLightMenu/dsimenu.srldr";
	u32 us[3] = {0, 0, 0};
	const u32 sizes[3] = {4096, 32768, 262144};
	// The reads' 32 KiB buffer is on the heap for these reads only; it was a
	// static array for the whole session (memory round 2). No memory, no probe.
	constexpr u32 kBufBytes = 32768;
	u8 *const buf = (u8 *)malloc(kBufBytes);
	if (!buf) return;
	for (int i = 0; i < 3; i++) {
		FILE *f = fopen(mod, "rb");
		if (!f) continue;
		const u32 t0 = navTicks();
		u32 left = sizes[i];
		while (left) {
			const u32 want = left > kBufBytes ? kBufBytes : left;
			if (fread(buf, 1, want, f) != want) break;
			left -= want;
		}
		us[i] = navTicksToUs(navTicks() - t0);
		fclose(f);
	}
	free(buf);
	char missPath[128];
	snprintf(missPath, sizeof(missPath), "%s:/_nds/TWiLightMenu/boxart/navprobe-no-such-file.png",
	         sys().isRunFromSD() ? "sd" : "fat");
	const u32 t0 = navTicks();
	access(missPath, F_OK);
	const u32 missUs = navTicksToUs(navTicks() - t0);

	snprintf(probeLine[1], sizeof(probeLine[1]),
	         "nav: card 4KB %luus 32KB %luus 256KB %luus (%lu KB/s); flat boxart miss %luus\r\n",
	         (unsigned long)us[0], (unsigned long)us[1], (unsigned long)us[2],
	         (unsigned long)(us[2] ? 262144ull * 1000ull / us[2] : 0), (unsigned long)missUs);
	probePending[1] = true;
}

void navTraceReport(void *fv) {
    gameCoverMemoryReport(fv);
	if (!traceOn || !fv) return;
	FILE *f = (FILE *)fv;

	for (int i = 0; i < 2; i++) {
		if (probePending[i]) {
			fputs(probeLine[i], f);
			probePending[i] = false;
		}
	}

	bool any = false;
	for (int i = 0; i < NavSpanCount; i++)
		if (spans[i].count) any = true;
	if (!any) return;

#ifdef HOME_GUEST
	fputs("  nav spans (us): span  n  mean  -  -  max (Home keeps no p50 and p95)\r\n", f);
#else
	fputs("  nav spans (us): span  n  mean  p50  p95  max\r\n", f);
#endif
	for (int i = 0; i < NavSpanCount; i++) {
		const Span &s = spans[i];
		if (!s.count) continue;
		fprintf(f, "    %-13s %6lu %7lu %7lu %7lu %7lu\r\n", spanName[i], (unsigned long)s.count,
		        (unsigned long)navTicksToUs((u32)(s.sumTicks / s.count)), (unsigned long)percentileUs(s, 50, 100),
		        (unsigned long)percentileUs(s, 95, 100), (unsigned long)navTicksToUs(s.maxTicks));
	}
	for (int i = 0; i < NavVbSpanCount; i++) {
		const VbSpan &v = vbSpans[i];
		// A span that only ever dropped samples still has to appear: "nothing was
		// measured" is a result, and a blank line in the table reads as "never
		// happened", which is a different and wrong conclusion.
		if (!v.count && !v.dropped) continue;
		if (!v.count) {
			fprintf(f, "    %-20s n 0 (all %lu samples dropped as fabricated)\r\n",
			        vbSpanName[i], (unsigned long)v.dropped);
			continue;
		}
		fprintf(f, "    %-20s n %lu mean %lu.%02lu vb max %lu vb dropped %lu\r\n", vbSpanName[i],
		        (unsigned long)v.count,
		        (unsigned long)(v.sumVb / v.count), (unsigned long)((v.sumVb * 100 / v.count) % 100),
		        (unsigned long)v.maxVb, (unsigned long)v.dropped);
	}
	if (histSaturated)
		fprintf(f, "    histogram buckets saturated %lu times\r\n", (unsigned long)histSaturated);
}

#ifdef HOME_GUEST_HW
// A batch goes out between Begin and Result, in one call, and is whole then: with LOGGING on, a tap on POWER in the half second after one waited (hgSdUnfinished).
static bool batchAlone;
#endif
void navTraceLogBegin(void *fv) {
#ifdef HOME_GUEST_HW
    batchAlone = !hgSdUnfinished();
#endif
    if ((!ms().navTrace && !ms().logging) || !fv) return;
    FILE *f=static_cast<FILE *>(fv);
    if (sessionOffset<0) { if (!sessionRtc) sessionRtc=time(NULL); if (!fseek(f,0,SEEK_END)) sessionOffset=ftell(f); }
    if (!sessionCommitted) {
        fprintf(f,"\r\ndiag session rtc=%ld offset=%ld vb=%lu build=%s compile=%s %s\r\n",
            (long)sessionRtc,sessionOffset,(unsigned long)vblankCount,NAV_DIAG_BUILD,__DATE__,__TIME__);
        fprintf(f,"diag settings trace=%d logging=%d async=%d preview=%d sfx=%d model=%d dsi=%d fromSD=%d cpu=%u heapBoot=%lu\r\n",
            ms().navTrace,ms().logging,ms().cardAsync,ms().gamePreview,ms().gameSfx,int(ms().consoleModel),
            isDSiMode(),sys().isRunFromSD(),isDSiMode()?unsigned(*(volatile u16*)0x04004004):0u,(unsigned long)navFreeHeap());
        fprintf(f,"diag theme name=%.80s music=%d\r\n",ms().dsi_theme.c_str(),int(ms().dsiMusic));
        fputs("diag evidence prior_end=unknown rtc=device_clock compile=translation_unit_marker; unflushed_tail_may_be_lost; fclose_not_powerloss_proof\r\n",f);
    }
    fprintf(f,"diag batch rtc=%ld offset=%ld attempt=%lu vb=%lu previous_ok=%lu previous_vb=%lu io_failures=%lu\r\n",
        (long)sessionRtc,sessionOffset,(unsigned long)++batchAttempt,(unsigned long)vblankCount,
        (unsigned long)batchCommitted,(unsigned long)lastCommittedVb,(unsigned long)logFailures);
}
void navTraceLogEnd(void *fv) {
    navSelectViewReport(fv);
    navHookReport(fv);
    if (fv && resourceSamples) fprintf(static_cast<FILE *>(fv),
        "resource totals samples=%lu minFree=%lu maxUsed=%lu previewAllocFailures=%lu; boundary_samples_not_continuous\r\n",
        (unsigned long)resourceSamples, (unsigned long)resourceMinFree,
        (unsigned long)resourceMaxUsed, (unsigned long)allocationFailures);
    navTransitionReport(fv);
    themeAudioReport(static_cast<FILE *>(fv));
    // The card mailbox, in plain numbers.
    //   sent/ran  - requests published by this core and executed by the ARM7. They should
    //               match apart from one in flight. Both counts include the async engine's
    //               arm and kick doorbells, which carry no result of their own.
    //   ignored   - inter-CPU sync interrupts that carried no request and were correctly
    //               not acted on. Expected to be large with a wireless link up, small with
    //               it down. This is the number that shows the guard is doing work.
    //   waited    - times a caller found the mailbox owned by someone else, and refused -
    //               times it then gave up. Both must be 0; anything else means a second
    //               caller exists and this driver needs real serialisation.
    //   timeouts  - completion passes that ran out of time (about 3 seconds each). Must be 0.
    //   retracted - always 0 now, and kept only so this line keeps its shape. The driver no
    //   stalled     longer takes a request back, and there is no separate stall path, so
    //               neither case exists any more (universal/include/common/sdMailbox.h).
    //   rerings   - deadlines that rang the doorbell again and carried on waiting. Must be 0;
    //               a non-zero value means a doorbell was missed and healed, which is worth
    //               knowing even though nothing was lost.
    //   fatal     - the driver stopped for good. It can only ever read 0 here, because the
    //               stop does not return and this line is never written afterwards; it is in
    //               the line so the value can be found in a debugger or a RAM dump.
    //   cached    - the 0x0CFFFA00 uncached view was NOT available and both cache lines are
    //               being maintained by hand. 0 on any real DSi.
    //   asyncheld - the ARM7 is still holding the card engine's mailbox.
    if (fv) fprintf(static_cast<FILE *>(fv),
        "sd mailbox: sent=%lu ran=%lu ignored=%lu waited=%lu refused=%lu "
        "timeouts=%lu retracted=%lu stalled=%lu asyncheld=%d last=0x%08lX "
        "rerings=%lu fatal=%lu cached=%lu\r\n",
        (unsigned long)my_sdio_mailboxRequests,(unsigned long)my_sdio_arm7Executed(),
        (unsigned long)my_sdio_arm7Ignored(),(unsigned long)my_sdio_mailboxOverlaps,
        (unsigned long)my_sdio_mailboxRefusals,(unsigned long)my_sdio_mailboxTimeouts,
        (unsigned long)my_sdio_mailboxRetracted,(unsigned long)my_sdio_mailboxStalled,
        my_sdio_arm7HoldsAsyncMailbox()?1:0,
        (unsigned long)my_sdio_arm7LastRequest(),
        (unsigned long)my_sdio_mailboxRerings,(unsigned long)my_sdio_mailboxFatal,
        (unsigned long)sdMailboxArm9Cached);
    if (fv) fprintf(static_cast<FILE *>(fv),"diag checkpoint attempt=%lu vb=%lu tail=RAM_until_next_safe_flush\r\n",
        (unsigned long)batchAttempt,(unsigned long)vblankCount);
}
void navTraceLogResult(bool success) {
#ifdef HOME_GUEST_HW
    if (success && batchAlone) hgSdWhole();
    batchAlone = false;
#endif
    if(success){sessionCommitted=true;batchCommitted=batchAttempt;lastCommittedVb=vblankCount;}
    else ++logFailures;
}
void navTraceState(const char *tag, unsigned held, unsigned action) {
    if (!navTrace()) return;
    unsigned hash = 0; for (const char *p = tag; p && *p; ++p) hash = (hash * 33 + (unsigned char)*p) & 0xffff;
    navTraceHud(0, hash);
    navTraceHud(1, 0x4500);
    char note[158];
    snprintf(note,sizeof(note),"state %.28s held=%x action=%x pending=%d card=%d budget=%d preview=%d/%d case=%d/%d item=%d",
        tag?tag:"",held,action,navInputPending(),cardRunBusy(),navCardBudgetTaken(),gamePreviewBusy(),gamePreviewOwnsTopScreen(),
        gameCaseInDetails(),gameCaseInteriorView(),gameCaseSelectedItem());
    navLogNote(note);
    navTraceHud(1, 0x4501);
    const auto info=mallinfo();
    navTraceHud(1, 0x4502);
    const auto top=reinterpret_cast<uintptr_t>(sbrk(0));
    const auto end=reinterpret_cast<uintptr_t>(fake_heap_end);
    const u32 freeBytes=u32(info.fordblks)+(end>top?u32(end-top):0);
    ++resourceSamples;
    if (freeBytes < resourceMinFree) resourceMinFree = freeBytes;
    if (u32(info.uordblks) > resourceMaxUsed) resourceMaxUsed = u32(info.uordblks);
    if (tag && strncmp(tag, "alloc.fail", 10) == 0) ++allocationFailures;
    snprintf(note,sizeof(note),"resource %.28s heapUsed=%lu heapFree=%lu heapTail=%lu sfx=%d/%d stalls=%lu",
        tag?tag:"",(unsigned long)info.uordblks,(unsigned long)freeBytes,
        (unsigned long)(end>top?end-top:0),gameSfxPriming(),gameSfxAudible(),(unsigned long)gameSfxStalls());
    navTraceHud(1, 0x4503);
    navLogNote(note);
    navTraceHud(1, 0x4504);
}
