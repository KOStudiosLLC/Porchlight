#pragma once
#ifndef __TWILIGHTMENU_NAVLIDDIAG__
#define __TWILIGHTMENU_NAVLIDDIAG__

#include <nds/ndstypes.h>
#include <stdio.h>
#include <string.h>

/*
 * Lid and power-management diagnostics (NAV_TRACE >= 1; with it off every call
 * below is a compare and a return, and nothing is registered).
 *
 * Why a ring of its own: the general diagnostic queue (navLog, navCatalogue.cpp)
 * keeps the newest 32 lines and drops the oldest when a long stretch passes
 * without a safe flush. The test DSi's v59e36 log lost every lid line that way ("diag
 * queue dropped=258 truncated=4 retained=32"). Lid, sleep, wake and power-
 * management records go here instead, and are written by the same safe flush
 * (navLogService: main thread, an idle iteration, never inside a measured span,
 * never from an interrupt, never while the lid is shut - customSleep does not
 * return to the browse loop until it opens), after the general queue's lines.
 * The general queue overflowing cannot touch them.
 *
 * Bounded: one lid cycle writes at most close + black + kShutSamplesMax shut
 * samples + open + a few power-management records, well inside kSlots. If the
 * ring fills anyway (several cycles with no flush between), the oldest SHUT
 * SAMPLE goes first; a close/black/open/pm record goes only when no shut sample
 * is left, and either loss is counted and printed ("lid ring: ... evicted_shut=
 * evicted_key="), never silent.
 *
 * Record text on the card (preview.log), one line each:
 *   [lid=<n> event=<seq> vb=<vblankCount> tick=<navTicks>] <text>
 * `event=` is the general queue's own sequence, so the two interleave by number.
 */

enum NavLidDiagEvent {
	NavLidDiagClose = 0,   // customSleep() entry, before the fade
	NavLidDiagBlack,       // the page is black and the sound held
	NavLidDiagShut,        // every pass of the shut loop; samples once per 60 VB, capped
	NavLidDiagOpen,        // the shut loop saw the lid open, before anything is lit
};

// Main thread only (customSleep, bgOperations). Never from an interrupt.
void navLidDiag(NavLidDiagEvent e);
// The console's own stop (common/lidSleep.h). power: the power chip's register 0 just before it; bits 2 and 3 are the lights.
void navLidDiagSleep(bool slept, unsigned stops, unsigned power, const char *why, bool cardGone);
// Once a frame from bgOperations(): logs power-management counters that moved.
void navLidDiagFrame(void);
// navTraceInit(): registers the ARM9 power-management event handler.
void navLidDiagInit(void);
// The flush (navLogService only, on its already open preview.log).
bool navLidDiagPending(void);
int navLidDiagWrite(void *f);         // returns how many records it wrote
void navLidDiagWritten(int count);    // after a successful fclose: those are on the card

// ---- the ring (header-only so the host test compiles exactly this) --------------
struct NavLidRing {
	static const int kSlots = 16;
	static const int kLen = 200;
	enum Kind : u8 { Key = 0, Shut = 1 };
	struct Rec {
		u32 number, seq, vb, tick;
		u8 kind;
		char text[kLen];
	};
	Rec rec[kSlots];      // oldest first, rec[0 .. count)
	int count;
	u32 total;            // records ever pushed (the lid= number)
	u32 evictedShut;      // shut samples pushed out by a full ring
	u32 evictedKey;       // close/black/open/pm records pushed out (only when no shut sample was left)
	u32 truncated;

	void clear() { count = 0; total = evictedShut = evictedKey = truncated = 0; }

	void removeAt(int i) {
		for (int j = i; j + 1 < count; ++j) rec[j] = rec[j + 1];
		--count;
	}

	void push(Kind kind, u32 seq, u32 vb, u32 tick, const char *text) {
		if (count >= kSlots) {
			int victim = -1;
			for (int i = 0; i < count; ++i)
				if (rec[i].kind == Shut) { victim = i; break; }
			if (victim >= 0) ++evictedShut;
			else { victim = 0; ++evictedKey; }
			removeAt(victim);
		}
		Rec &r = rec[count++];
		r.number = ++total;
		r.seq = seq; r.vb = vb; r.tick = tick; r.kind = (u8)kind;
		const size_t n = text ? strlen(text) : 0;
		if (n >= (size_t)kLen) ++truncated;
		const size_t keep = n < (size_t)kLen - 1 ? n : (size_t)kLen - 1;
		if (keep) memcpy(r.text, text, keep);
		r.text[keep] = 0;
	}

	// Every record, oldest first, then one summary line. Returns the records written.
	int write(FILE *f) const {
		if (!f || !count) return 0;
		for (int i = 0; i < count; ++i)
			fprintf(f, "[lid=%lu event=%lu vb=%lu tick=%lu] %s\r\n", (unsigned long)rec[i].number,
			        (unsigned long)rec[i].seq, (unsigned long)rec[i].vb, (unsigned long)rec[i].tick, rec[i].text);
		fprintf(f, "lid ring: records=%d total=%lu evicted_shut=%lu evicted_key=%lu truncated=%lu\r\n", count,
		        (unsigned long)total, (unsigned long)evictedShut, (unsigned long)evictedKey, (unsigned long)truncated);
		return count;
	}

	// The first `n` records reached the card: forget exactly those.
	void drop(int n) {
		if (n <= 0) return;
		if (n > count) n = count;
		for (int j = 0; j + n < count; ++j) rec[j] = rec[j + n];
		count -= n;
	}
};

#endif
