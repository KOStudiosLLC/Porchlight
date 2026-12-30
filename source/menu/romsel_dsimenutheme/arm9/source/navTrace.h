#pragma once
#ifndef __TWILIGHTMENU_NAVTRACE__
#define __TWILIGHTMENU_NAVTRACE__

#include <nds/ndstypes.h>

/*
 * Navigation instrumentation.
 *
 * Gated on NAV_TRACE in [SRLOADER], independent of LOGGING, default 0. With it
 * off every call below is a compare and a return.
 *
 * Clock: Calico system ticks, scaled to legacy 33.514MHz interval units.
 * Actual resolution is /64 (~1.91us); modular32 wraps every ~128s.
 * No timer ownership here: timers 2/3 remain reserved for Calico.
 *
 * NEVER a card write inside a measured span - that is round 15's lesson
 * (twilight_engineering.md:1496, where an instrumentation fwrite at a wrap
 * froze the picture for a whole loop). Spans accumulate into RAM and are
 * written out with the existing 300-vblank stats block.
 *
 * DEVIATION from nav_design.md 1.5, which specified a 256-entry EVENT ring
 * dumped raw. This keeps per-span aggregates and a 40-bucket histogram instead
 * (about 1.3KB rather than 4KB), so the percentiles the acceptance is written
 * against are computed on the console and land in preview.log directly, and
 * nothing is lost when more than 256 events happen between flushes. Saturation
 * is counted, not dropped silently.
 */

enum NavSpanId {
	NavSpanMoveTotal = 0, // entry to exit of moveCursor()
	NavSpanMoveClear,     // clearBoxArt()
	NavSpanArtLookup,     // the WHOLE stock box-art path: open, decode, convert,
	                      // commit, and the TID retry. Named for what it is
	                      // rather than what it measured in 17a.
	NavSpanArtDecode,     // lodepng::decode
	NavSpanArtConvert,    // the pixel loops and the blit
	NavSpanArtCommit,     // the commit, spin included
	NavSpanSwap,          // navSwapTopScreen()
	NavSpanDirScan,       // getDirectoryContents()
	NavSpanInfoEntry,     // one getGameInfo()
	NavSpanInfoPage,      // the whole getFileInfo() loop
	NavSpanCatOpen,       // navOpenFolder(): read and validate the .idx
	NavSpanSaveSettings,  // ms().saveSettings()
	NavSpanRestToF0,      // rest fired -> frame 0 fully on screen
	NavSpanIter,          // one browse-loop iteration
	NavSpanIsrTotal,      // the whole vblank ISR
	NavSpanRingRead,      // one prefetch read
	NavSpanFolderEnter,   // the A press to the new page being up
	NavSpanPageFlip,      // L/R to the new page being up
	// 17d. The pre-slide stretch of moveCursor(): the work between the instant
	// swap and the first vblank of the slide. Run 16 measured 4.87 vblanks from
	// the press to the slide's first frame while the cover itself took 10us, so
	// all of that time is here and none of it was attributed.
	NavSpanTitleUpdate,   // titleUpdate()
	NavSpanTextUpdate,    // clearText + the shoulder prints + updateText()
	NavSpanIconUpdate,    // iconUpdate() for the entry two ahead
	NavSpanBgOps,         // bgOperations(false)
	// 17d. Inside folder entry, which measured 727ms against ~96ms of existing
	// sub-spans. These are the rest of it.
	NavSpanFadeOut,       // the six-frame fade to white on the A press
	NavSpanDirUpdate,     // updateDirectoryContents()
	NavSpanRelist,        // navRelistFolder()
	NavSpanIconPalettes,  // reloadIconPalettes()
	NavSpanFadeWait,      // while (!screenFadedOut()) swiWaitForVBlank()
	NavSpanIsrCommit, NavSpanIsrPreview, NavSpanIsrQueue, NavSpanIsrDraw, NavSpanIsrTail,
	NavSpanCount
};

// Vblank-counted spans, reported separately because a vblank is the unit the
// acceptance is written in.
enum NavVbSpanId {
	// CURPOS changed -> the slide's first frame boundary. This is what the old
	// `move -> top screen` actually bracketed, and Run 16 read 4.87 vb on it. It
	// is kept, under the name of the thing it measures, because the ~4 frames it
	// sees are real work on the press path - they are just not the cover.
	NavVbMoveToSlide = 0,
	// CURPOS changed -> the vblank in which the ISR actually issued the band
	// commit carrying that cover. Stamped by flushBgSubCommit() itself, so it
	// cannot be moved by where a marker sits in the browse loop. THIS is the
	// acceptance: 1 vblank.
	NavVbMoveToPixels,
	NavVbRestToFirst,     // rest fired -> the first video content on screen
	NavVbRowToSlide,      // accepted Browse/Recent input -> first transformed row
	NavVbSpanCount
};

void navTraceInit(void);       // initializes instrumentation once; clock belongs to Calico
bool navTrace(void);           // NAV_TRACE is on
void navTraceHud(unsigned lane, unsigned code); // NAV_TRACE=2 only; lane3 redraws stored stages
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
void navAudioProbeHud(unsigned previousRequest, unsigned savedControls, unsigned flags, bool available);
#endif

u32 navTicks(void);            // modular32 system-clock units, quantized to 64 clocks
u32 navTicksToUs(u32 ticks);
u64 navMonotonicMs(void);      // session deadlines: not subject to navTicks rollover

// One span. Safe to nest different ids; the same id must not nest.
void navSpanBegin(int id);
void navSpanEnd(int id);

// A span whose duration the caller already has, in ticks.
void navSpanAdd(int id, u32 ticks);

// Vblank-counted spans.
void navVbSpanBegin(int id);
void navVbSpanEnd(int id);
// Close a vblank span at a vblank the caller already knows, rather than at
// "now". The ISR records when it committed; the main loop closes the span
// against that number whenever it next looks. Ends nothing if not open.
void navVbSpanEndAt(int id, u32 endVb);

// p95 of a span, in microseconds, from the histogram. 0 when never sampled.
u32 navSpanP95us(int id);
u32 navSpanP50us(int id);

// Append everything gathered so far to an already-open preview.log. Called from
// gamePreview.cpp's stats block, which is the one place that writes that file.
void navTraceReport(void *f);

// Main-thread logging helpers. They never open files. Begin writes a session/
// batch marker to the caller's already safely opened stream; Result records
// fflush/fclose success. A missing checkpoint is an evidence gap, not proof
// of a crash, and successful fclose is not a power-loss guarantee.
void navTraceLogBegin(void *f);
void navTraceLogEnd(void *f);
void navTraceLogResult(bool success);
// RAM-only sparse boundary snapshot; never call from an ISR.
void navTraceState(const char *tag, unsigned held = 0, unsigned action = 0);

// The boot probes, composed once and emitted with the first report.
void navTraceHeapProbe(u32 heapStart, u32 heapEnd, u32 freeBytes, int tier, const char *tierWhy);
void navTraceCardProbe(void);

// True once the ISR_TOTAL p95 has been over budget long enough to act on. The
// caller switches the top-screen commit to alternate vblanks and logs it.
bool navIsrOverBudget(void);
bool navIsrUnderBudget(void);
void navIsrFallbackApplied(void);

#endif
