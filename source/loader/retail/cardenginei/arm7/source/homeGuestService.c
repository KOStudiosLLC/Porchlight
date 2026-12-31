/*
 * Guest Home (supervisor v2, HOME_GUEST=1): ce7's part. Called from the ARM7
 * VBlank hook. On a Home-hotkey press it asks the ARM9 supervisor for a
 * session (IPC sync 9), retries each VBlank while a card read is in flight,
 * and while the session is open runs the key service: the game's ARM7 code is
 * frozen (IRQs off) and the keys are published to the supervisor's mailbox,
 * where the guest reads them. The ARM7 stays the loader's; nothing of the
 * menu runs here. There is deliberately no sleep path (a lid closed during
 * Home only shows up as a key bit).
 * Contract: retail/common/include/home_supervisor.h, homeGuestAbi.h.
 */
#if defined(HOME_GUEST) && !defined(TWLSDK)
#if defined(__GNUC__) && !defined(__clang__)
/* The ARM7 engine has a fixed 61 KiB region. Keep the Home service compact;
 * its rendezvous uses explicit timer/VCOUNT deadlines, not instruction counts. */
#pragma GCC optimize ("Os")
#endif
#include <nds/ndstypes.h>
#include <nds/bios.h>
#include <nds/ipc.h>
#include <nds/interrupts.h>
#include <nds/input.h>
#include <nds/arm7/audio.h>
#include "home_supervisor.h"
#include "home_exit.h"
#include "homeGuestInput.h"
#include "home_settings_service.h"
#include "home_trace.h"
#include "home_card_guard.h"
#include "home_hud.h"
#include "home_guard.h"
#ifdef HOME_SWITCH
#include "home_switch.h"
extern bool homeGuestSwitchValid(const HomeSwitchRequest *request);
extern void homeGuestSwitchTake(const HomeSwitchRequest *request);
#endif
extern u16 igmHotkey;
extern u16 homeGuestSaveTimer(void);
extern void homeGuestPowerOff(void);

#define REG_EXTKEYINPUT (*(vuint16*)0x04000136)
#define HGS_SOUNDCNT    (*(vuint16*)0x04000500)
#define HGS_TM_L(n)     (*(vuint16*)(0x04000100 + 4 * (n)))
#define HGS_TM_H(n)     (*(vuint16*)(0x04000102 + 4 * (n)))
#define HGS_IF          (*(vuint32*)0x04000214)

/* The sound hold. On a real DSi (photographed) the master enable
 * (SOUNDCNT bit 15) loses every voice when it goes off, while the sound power
 * bit (ARM7 POWCNT2 bit 0) holds the mixer, every channel and the capture
 * units where they are and lets them continue from there: that one is the
 * hold. HOME_SOUND_POWER_HOLD=0 keeps the September behaviour (master enable
 * and volume) for comparison in an emulator that models it the other way. */
#ifndef HOME_SOUND_POWER_HOLD
#define HOME_SOUND_POWER_HOLD 1
#endif
#if HOME_SOUND_POWER_HOLD
#define HGS_HOLD_REG    (*(vuint16*)0x04000304)
#define HTP_HOLD_ADDR   0x04000304u
#define HGS_HOLD_OFF(v) ((u16)((v) & ~0x0001))
#else
#define HGS_HOLD_REG    HGS_SOUNDCNT
#define HTP_HOLD_ADDR   0x04000500u
#define HGS_HOLD_OFF(v) ((u16)((v) & ~0x807F))
#endif

#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
/* The ARM7 only publishes registers. ARM9 validates and samples the rings. */
typedef struct HgsAudioMetadata {
	u32 generation, session, controls;
	u32 destination[2], lengths;
} HgsAudioMetadata;
_Static_assert(sizeof(HgsAudioMetadata) == 24 && sizeof(((HsvLink*)0)->pad2) == 24,
	"audio metadata must fit the unchanged link-page tail");
__attribute__((unused)) static void audioMetadata(volatile HsvLink* L) {
	volatile HgsAudioMetadata* m = (volatile HgsAudioMetadata*)L->pad2;
	const u32 odd = (m->generation + 1u) | 1u;
	m->generation = odd;
	m->session = L->a7.seq;
	m->controls = (u32)REG_SNDCAP0CNT | ((u32)REG_SNDCAP1CNT << 8) |
		((u32)HGS_SOUNDCNT << 16);
	m->destination[0] = REG_SNDCAP0DAD;
	m->destination[1] = REG_SNDCAP1DAD;
	m->lengths = 0; /* capture LEN is write-only; no guessed ring extent */
	m->generation = odd + 1u;
}
#endif

extern int tryLockMutex(int* addr);
extern int unlockMutex(int* addr);
#ifndef KPR_PART
extern bool my_sdio_ReadSectors(u32 sector, u32 numSectors, void *buffer);   /* one that breaks off is done again (my_sd.c) */
#endif

/* ce7's SD driver state (common/source/my_sdmmc.c: struct mmcdevice handleSD,
 * 72 bytes): the service's reads change its buffer pointer, size and status
 * words. The paused game's side must be exactly as it was (the Stage 1 oracle
 * compares ce7's data byte for byte), so it is kept in the link page for the
 * session and put back before the game's ARM7 runs again. */
#include "my_sdmmc.h"
extern struct mmcdevice handleSD;
#if HOME_HOP
#include "home_hop.h"
#include "locations.h"
extern int my_sdmmc_sdcard_writesectors(u32 sector_no, u32 numsectors, const u8 *in);
extern u32 fileCluster, saveCluster, saveSize, valueBits;
#define hopSound (*(volatile HopSound*)(HSV_LINK_BASE + HOP_SOUND_AT))
static __attribute__((noinline)) u32 hopLine(void) { const u32 v = REG_VCOUNT; return v >= 192u ? v - 192u : v + 71u; }   /* HOP_LINE */
/* from the start routine, its last store just done: args = its stack (6 loop, 7 length, 10 period) */
void hopNote(u32 channel, const u32* args, u32 address) {
	volatile HopNote* n = &hopSound.note[(channel >> 4) & 15];
	u32 line = hopLine();
	n->address = address; n->loop = args[6]; n->length = args[7]; n->period = args[10];
	if ((REG_IF & 1) && line < 200u) line += 263u;                               /* (the blank came, its count not yet) */
	n->time = hopSound.blanks * 263u + line - hopSound.held;
}
/* every blank: a channel that is noted but does not sound yet begins now at the earliest. Stream libraries set their channels up first and start them together
 * pictures later (The World Ends with You: 3.2): the note alone put the music that far ahead of the game that fills its loop. Up to a picture early is
 * harmless, the other half of the loop is filled by then; late is not. */
void hopBlank(void) {
	volatile HopSound* const s = &hopSound;
	const u32 b = s->blanks + 1u, now = b * 263u - s->held;
	s->blanks = b;
	for (int i = 0xF0; i >= 0; i -= 16) if (*(vs8*)(0x04000403 + i) >= 0) *(vu32*)((u32)&s->note[0].time + i) = now;      /* (a note is as long as a channel's registers) */
}
_Static_assert(sizeof(HopNote) == 16, "hopBlank walks both alike");
static __attribute__((noinline)) void hopHeld(int way) { hopSound.held += (u32)way * hopLine(); }   /* no blank is counted while the chip stands */
#define HOP_CUT()  hopHeld(-1)
#define HOP_ON()   hopHeld(1)
#else
#define HOP_CUT()  ((void)0)
#define HOP_ON()   ((void)0)
#endif
_Static_assert(sizeof(struct mmcdevice) <= sizeof(((HsvA7Private *)0)->sdDevice), "handleSD fits the link page's copy");

/* Everything this service keeps between calls lives in the link page (the
 * Home arena: HsvA7Private), never in ce7's own data, which must be exactly
 * as it was when Home opened (the Stage 1 oracle compares it byte for byte).
 *
 * The game's ARM7 is paused from the instant this side sends a request: its
 * four timers stop there (counter, reload and control kept) and its interrupt
 * flags are noted, and all of it goes back when the request ends (a deferral
 * costs the game a few lines of timer time) or, for a session, on the line the
 * request was sent on, in the frame the ARM9 resumes in. GBATEK: reading
 * TMxCNT_L gives the counter; the reload is copied into the counter when the
 * start bit goes 0->1, so a restart at F/1024 reads the reload back. */
static void timers7Freeze(volatile HsvA7Private* P) {
	for (int t = 0; t < 4; t++) {
		const u16 ctl = HGS_TM_H(t);
		HGS_TM_H(t) = ctl & ~0x0080;
		const u16 cnt = HGS_TM_L(t);
		HGS_TM_H(t) = 0x0083;
		const u16 rel = HGS_TM_L(t);
		HGS_TM_H(t) = 0x0003;
		P->timers[t][0] = cnt;
		P->timers[t][1] = rel;
		P->timers[t][2] = ctl;
	}
}

/* After a session: interrupt flags as they were at the send. A timer flag
 * that was pending is never lost (nothing here acknowledges one); one raised
 * since, and VBlank/HBlank/VCount flags raised by frames the game did not live
 * through, are acknowledged. After a deferral the few lines waited were real
 * time in the same frame: their flags stand. Then the timers, cascade targets
 * first. */
static void timers7Restore(volatile HsvA7Private* P, bool session) {
	const u32 raised = HGS_IF & ~P->ifAtSend & 0x7F;
	if (session && raised) {
		HGS_IF = raised;
	}
	for (int t = 3; t >= 0; t--) {
		HGS_TM_H(t) = 0;
		HGS_TM_L(t) = P->timers[t][0];
		HGS_TM_H(t) = 0x0083;
		HGS_TM_H(t) = P->timers[t][2];
		HGS_TM_L(t) = P->timers[t][1];
	}
	if (P->soundFrozen) { /* the sound unit starts again at the same instant as the timers */
		HGS_HOLD_REG = P->soundcnt;
		HOP_ON();
		P->soundFrozen = 0;
	}
}

#if HOME_TIMER_PHASE
/* ---- Exact timer phase -------------------------------------------------------
 * Full parity needs every clock the game's ARM7 keeps time with to be frozen
 * for exactly the display's shift: a whole number of frames, to the cycle. The
 * game's sound thread runs on its timers (TM0, the OS tick, and TM1, its
 * alarms); its VBlank work and the ARM9's messages run on the display. If the
 * timers come back even a fraction of a tick off the display, work that ran
 * just before a sound write can run just after it, and the write moves by the
 * whole length of that work (rig-method lane, EVENTS.md).
 *
 * The old stop/start (timers7Freeze/Restore) could not do that: the timers
 * stopped one by one at the request and came back one by one, in the other
 * order, when the ARM9's GO arrived (not when the display was back at the
 * request's instant); each start edge zeroed a prescaler fraction, and the way
 * back ran a few cycles at F/1024: TM0 came back 197-279 cycles late, TM1
 * 68-148 (the lane's STATUS.md).
 *
 * Here nothing is timed against the display: a frame is 560190 cycles of the
 * same clock the timers count, so "the same instant N frames later" is a
 * count. A stopwatch runs from the request to the resume: two timers the game
 * had stopped, the low one at F/1 and the next one counting its overflows (32
 * bits; the key service counts the high half's wraps, so any session length).
 *  - The request instant is one burst of five writes (htpBurst5): slot 0
 *    starts the stopwatch, slots 1-3 pause the running TM1-3 by setting their
 *    count-up bit (a timer in count-up mode counts only its neighbour's
 *    overflows, and that neighbour is stopped or paused too, so they hold
 *    still, prescaler fraction and all), slot 4 stops the sound unit (a quiet
 *    request).
 *  - TM0 cannot pause that way (it has no neighbour) and a stop loses its
 *    fraction, so TM0 runs on for a while: its ticks are sampled, each sample
 *    timed by the stopwatch (htpVernier), which gives its count and phase at
 *    any instant; its freeze instant is taken HTP_PHI cycles before slot 0.
 *    Then it stops. (That measure is in F/64 ticks, the OS tick's rate: a TM0
 *    at any other rate, no free stopwatch pair, or a TM0 about to overflow
 *    takes the old stop/start, and the record says why.)
 *  - The resume, after EXITING (the ARM9 sets it in the frame it resumes the
 *    game in, before the request's line): N = the next whole frame count on
 *    the stopwatch. The stopwatch's high half is re-based as a fresh F/1
 *    stopwatch whose start is placed on the old one exactly, then two timed
 *    writes (htpTimedWrites): TM0's start edge at its freeze instant +
 *    N x 560190 - its phase (its counter starts from its count with no
 *    fraction, so it starts that many cycles early), and the resume burst
 *    (the same five slots with the game's values) at exactly the burst's
 *    instant + N x 560190. The CPU leaves on GO right after.
 *  - The one data-dependent step between an exact stopwatch sample and a
 *    timed write (htpTimedWrites' sled) is measured at the request with the
 *    same code (a marker timer started by it), and so is the spacing of two
 *    loads: nothing here assumes what the emulator or the console charges for
 *    a branch, and a timer's start latency cancels (every placement compares
 *    two start edges).
 * Every timer then counts again exactly one frame shift after it stopped, and
 * the sound unit resumes on the same instant. The CPU itself leaves on GO, a
 * little later: that is the request's own cost (a transient). */
typedef struct HtpTimed { u32 sw, lim, target, k, result; u32 slot[10]; } HtpTimed;   /* homeTimerPhase.s */
extern void htpBurst5(const u32* pairs);
extern u32 htpPairRead(u32 a, u32 b);
extern u32 htpVernier(u32 tm0, u32 sw, u16* out, u32 n);
extern void htpTimedWrites(HtpTimed* t, u32 n);
extern u32 htpTimedPair(HtpTimed* t);

/* The descriptors of the timed writes and bursts live in ce7's own memory, not
 * on the stack: Home runs on the game's ARM7 IRQ stack, which can be small
 * (Super Princess Peach's is 512 bytes, and its handler with the old Home code
 * already reached 344 of them), and two descriptors are 120 bytes. ce7's
 * memory is the ARM7's alone (no ARM9 access can stall a load there), and the
 * calibration reads its descriptor from the same memory as the resume. Every
 * user clears it on its way out, so ce7's memory reads the same after a
 * request as before it. */
#ifndef KPR_PART
static HtpTimed htpScratch[2] __attribute__((section(".data")));

extern void htpZero120(void* p);   /* homeTimerPhase.s: 30 words, ~40 cycles */
#else
/* The resident part's own memory is main memory, where an access takes as long as the other processor lets it: the
 * routines run, and their descriptors lie, in what the card engine lends (homekeeper/source7/k7_main.c). */
static void kprFastMake(void);
extern u32 kprFastMove;            /* from a routine's place to its copy's */
extern void* kprFastScratch;
#define htpScratch ((HtpTimed*)kprFastScratch)
#define KPR_FAST(f) ((__typeof__(&f))((u32)&f + kprFastMove))
#define htpBurst5(...)      KPR_FAST(htpBurst5)(__VA_ARGS__)
#define htpPairRead(...)    KPR_FAST(htpPairRead)(__VA_ARGS__)
#define htpVernier(...)     KPR_FAST(htpVernier)(__VA_ARGS__)
#define htpTimedWrites(...) KPR_FAST(htpTimedWrites)(__VA_ARGS__)
#define htpTimedPair(...)   KPR_FAST(htpTimedPair)(__VA_ARGS__)
#endif
HSV_STATIC_ASSERT(sizeof(HtpTimed) * 2 == 120, "htpZero120 clears exactly the scratch");

static void htpScratchClear(void) {
#ifndef KPR_PART
	htpZero120(htpScratch);
#endif
}

#define HTP_L(n)        (0x04000100u + 4u * (n))
#define HTP_H(n)        (0x04000102u + 4u * (n))
#define HTP_R16(a)      (*(vu16*)(a))
#define HTP_SOUNDCNT    0x04000500u
#define HTP_FRAME       560190u
#define HTP_PHI         (-128) /* TM0's freeze instant: stopwatch cycles from slot 0 (before it: TM0 restarts
                                  ahead of the resume burst, so the CPU can leave right after the burst) */
#define HTP_POLL_EARLY  14    /* the timed write's poll stops this many cycles before its sample */
#define HTP_APPROACH    40000 /* the final stopwatch starts at most this many cycles before the resume burst */
#define HTP_MIN_AHEAD   2000  /* a resume that reads the stopwatch less than this before its burst is late */
#define HTP_LOW_MIN     1024u /* hiRun: the burst at least this long after the low half's wrap */
#define HTP_HI_NEAR     512u  /* hiRun: a high half this close to its overflow starts early (htpResume) */
#define HTP_HI_LEAD     160u  /* ... this many cycles before the burst when no TM0 write goes first */
#define HTP_TM0_GUARD   128u  /* TM0 this many ticks before its overflow: its measure could run into it */
#ifndef HTP_ARM9_AHEAD
#define HTP_ARM9_AHEAD  8000u /* the ARM9's resume at least this long after GO (its a7x read, the approach and
                                 its timed start edges, 3000 cycles ahead at least: sv_main.c, H9_MIN_AHEAD) */
#endif

static volatile HsvTimerPhase* htpRec(void) {
	return (volatile HsvTimerPhase*)(HSV_LINK_BASE + HSV_TIMER_PHASE_OFFSET);
}

/* A timer the game had stopped, lent to us: its counter, reload (read through
 * a start at F/1024, stopped at once) and control noted; left stopped, reload
 * 0. htpGiveBack puts the game's counter, reload and control back. */
static void htpBorrow(volatile HsvTimerPhase* H, u32 i, u32 t) {
	const u16 ctl = HTP_R16(HTP_H(t));
	H->gameCnt[i] = HTP_R16(HTP_L(t));
	HTP_R16(HTP_H(t)) = 0x0083;
	H->gameRel[i] = HTP_R16(HTP_L(t));
	HTP_R16(HTP_H(t)) = 0;
	H->gameCtl[i] = ctl;
	HTP_R16(HTP_L(t)) = 0;
}

static void htpGiveBack(volatile HsvTimerPhase* H, u32 i, u32 t) {
	HTP_R16(HTP_H(t)) = 0;
	HTP_R16(HTP_L(t)) = H->gameCnt[i];
	HTP_R16(HTP_H(t)) = 0x0083;
	HTP_R16(HTP_H(t)) = H->gameCtl[i];
	HTP_R16(HTP_L(t)) = H->gameRel[i];
}

/* A write that changes nothing, for a slot with nothing to do: 0 into the
 * stopwatch's low half's reload, which is 0 already (a reload is only used at
 * the next start or overflow). */
#define HTP_NOP_ADDR(H) HTP_L((H)->w)

/* The resume burst: the same five slots in the same order as the request's
 * burst (htpPause): slot 0 (the stopwatch's start then) writes nothing; slots
 * 1-3 put the paused timers back on the game's control; slot 4 restarts the
 * sound unit when it was stopped. nop: the no-op slots' address, a reload of 0
 * that stays 0 (the low half's while both halves are ours, else the high
 * half's). */
static void htpSlots(volatile HsvTimerPhase* H, u32* s, u16 sound, bool soundSlot, u32 nop) {
	s[0] = nop;
	s[1] = 0;
	u32 k = 1;
	for (u32 t = 1; t < 4; t++) {
		if (H->paused[t]) {
			s[2 * k] = HTP_H(t);
			s[2 * k + 1] = H->ctl[t];
			k++;
		}
	}
	for (; k < 4; k++) {
		s[2 * k] = nop;
		s[2 * k + 1] = 0;
	}
	s[8] = soundSlot ? HTP_HOLD_ADDR : nop;
	s[9] = soundSlot ? sound : 0;
}

/* TM0 (the OS tick, F/64) is within HTP_TM0_GUARD ticks of its overflow, or a
 * build that forces this for the first HOME_TP_FORCE_NOTNOW asks of a press:
 * a pause now would let the overflow fall into TM0's measure, where a paused
 * TM1 would count it. Nothing pauses: the ARM7 answers "busy", the ARM9
 * defers, and the request goes out again at the next VBlank, where TM0 is
 * 8753 ticks further on. One tap in 512 opens Home a frame later for this. */
#ifndef HOME_TP_FORCE_NOTNOW
#define HOME_TP_FORCE_NOTNOW 0
#endif
static bool htpNotNow(volatile HsvLink* L) {
	volatile HsvTimerPhase* H = htpRec();
	const u16 c = HTP_R16(HTP_H(0));
	bool soon = (c & 0x83) == 0x81 && HTP_R16(HTP_L(0)) > 0xFFFF - HTP_TM0_GUARD - 8u;
#if HOME_TP_FORCE_NOTNOW
	soon = soon || L->a7.retries < (u32)(HOME_TP_FORCE_NOTNOW);
#else
	(void)L;
#endif
	if (soon) {
		H->notNow = H->notNow + 1;
	}
	return soon;
}

/* The request instant. Returns false when this request uses the old stop
 * (why: HsvTimerPhase.why); the caller then runs timers7Freeze. Only what the
 * burst needs comes before it; the record is written after. */
static bool htpPause(volatile HsvA7Private* P, bool quiet) {
	volatile HsvTimerPhase* H = htpRec();
	u16 ctl[4];
	for (u32 t = 0; t < 4; t++) {
		ctl[t] = HTP_R16(HTP_H(t));
	}
	/* the stopwatch: two neighbours the game has stopped, w at F/1 and w+1
	 * counting w's overflows; w+1's own overflow must reach no running timer */
	int w = -1;
	for (int t = 2; t >= 0; t--) {
		if (!(ctl[t] & 0x80) && !(ctl[t + 1] & 0x80) && (t + 1 == 3 || !(ctl[t + 2] & 0x80))) {
			w = t;
			break;
		}
	}
	/* No such pair: the high half may be a timer the game itself runs at F/1
	 * (no prescaler, no count-up). Such a timer has no fraction to lose: its
	 * slot in the burst stops it, the same slot of the resume burst starts it
	 * again from its count (loaded through its reload), exactly the session
	 * later, and in between it is ours (19 library games: TM0 and TM1 on the
	 * OS tick, TM3 at F/1 for a sample clock, TM2 alone stopped). */
	bool hiRun = false;
	for (int t = 2; w < 0 && t >= 0; t--) {
		if (!(ctl[t] & 0x80) && (ctl[t + 1] & 0x87) == 0x80 && (t + 1 == 3 || !(ctl[t + 2] & 0x80))) {
			w = t;
			hiRun = true;
		}
	}
	/* the marker: TM0 (stopped by us once measured), or another timer the game
	 * has stopped whose overflow reaches no running timer */
	int m = -1;
	if (w > 0) {
		m = 0;
	} else if (w == 0 && !(ctl[2] & 0x80) && !(ctl[3] & 0x80)) {
		m = 2;
	}
	const bool tm0 = (ctl[0] & 0x80) != 0;
	u32 why = 0;
	if (w < 0 || m < 0) {
		why = HSV_TP_WHY_NO_FREE;
	} else if (tm0 && (ctl[0] & 0x03) != 0x01) {
		why = HSV_TP_WHY_TM0_RATE;               /* its phase is measured in F/64 ticks (the OS tick's rate) */
	} else if (tm0 && HTP_R16(HTP_L(0)) > 0xFFFF - HTP_TM0_GUARD) {
		why = HSV_TP_WHY_TM0_OVERFLOW;           /* (htpNotNow keeps requests away from here) */
	}
	if (why) {
		H->magic = HSV_TIMER_PHASE_MAGIC;
		H->requests = H->requests + 1;
		H->mode = HSV_TP_MODE_LEGACY;
		H->why = why;
		H->legacy = H->legacy + 1;
		return false;
	}
	/* the stopwatch's low half: its game state noted, then stopped at F/1
	 * from 0 (the high half is set up after the burst: it has 65536 cycles) */
	const u16 wCnt = HTP_R16(HTP_L(w));
	HTP_R16(HTP_H(w)) = 0x0083;
	const u16 wRel = HTP_R16(HTP_L(w));
	HTP_R16(HTP_H(w)) = 0;
	HTP_R16(HTP_L(w)) = 0;
	/* the burst: slot 0 starts the stopwatch; the running TM1-3 pause; the sound unit */
	u32* const s = htpScratch[0].slot;
	s[0] = HTP_H(w);
	s[1] = 0x0080;
	u32 k = 1;
	for (u32 t = 1; t < 4; t++) {
		if ((ctl[t] & 0x84) == 0x80) {
			s[2 * k] = HTP_H(t);
			s[2 * k + 1] = (hiRun && (int)t == w + 1) ? (ctl[t] & ~0x0080) : (ctl[t] | 0x0004);
			k++;
		}
	}
	for (; k < 4; k++) {
		s[2 * k] = HTP_L(w);                     /* the stopwatch's reload, 0 already: no change */
		s[2 * k + 1] = 0;
	}
	const u16 snd = HGS_HOLD_REG;
	s[8] = quiet ? HTP_HOLD_ADDR : HTP_L(w);
	s[9] = quiet ? HGS_HOLD_OFF(snd) : 0;
	htpBurst5(s);                                /* the request instant */
	htpBorrow(H, 1, (u32)w + 1);                 /* the high half: counts the low half's overflows */
	if (hiRun) {
		H->gameCtl[1] = ctl[w + 1];              /* (the burst stopped it: the register no longer says) */
	}
	HTP_R16(HTP_H(w + 1)) = 0x0084;

	u16 cnt[4];
	for (u32 t = 0; t < 4; t++) {
		cnt[t] = HTP_R16(HTP_L(t));
	}
	H->magic = HSV_TIMER_PHASE_MAGIC;
	H->requests = H->requests + 1;
	H->mode = HSV_TP_MODE_EXACT;
	H->why = 0;
	H->w = (u8)w;
	H->m = (u8)m;
	H->tm0 = tm0 ? 1 : 0;
	H->hiRun = hiRun ? 1 : 0;
	H->swHigh = 0;
	H->swLastHi = 0;
	H->gameCnt[0] = wCnt;
	H->gameRel[0] = wRel;
	H->gameCtl[0] = ctl[w];
	H->exitBurst = H->exitTm0 = 0;
	H->frames = 0;
	for (u32 t = 0; t < 4; t++) {
		H->ctl[t] = ctl[t];
		H->paused[t] = (t > 0 && (ctl[t] & 0x84) == 0x80) ? 1 : 0;
		H->cntAtPause[t] = cnt[t];
	}
	if (m != 0 || !tm0) {
		htpBorrow(H, 2, (u32)m);                 /* a marker the game had stopped */
	}
	H->soundcnt = snd;
	H->soundInBurst = quiet ? 1 : 0;
	/* the record the rig's timer rule reads: counter, reload, control per timer
	 * (the paused ones' reloads cannot be read without a stop: 0) */
	for (u32 t = 0; t < 4; t++) {
		P->timers[t][0] = cnt[t];
		P->timers[t][1] = 0;
		P->timers[t][2] = ctl[t];
	}
	for (u32 i = 0; i < 2; i++) {
		P->timers[w + i][0] = H->gameCnt[i];
		P->timers[w + i][1] = H->gameRel[i];
	}
	if (quiet) {
		P->soundcnt = snd;
		P->soundFrozen = 1; HOP_CUT();
	}
	return true;
}

/* TM0's tick phase, while it runs: three ticks seen coarsely (htpVernier),
 * then single samples steered into what is left of the window by the timed
 * path (htpTimedPair); every sample is timed exactly by the stopwatch read
 * beside it, so each one bounds the first tick's instant to 64 cycles and a
 * sample aimed at the window's middle halves it. The steering learns where
 * the path lands from its own first sample (no calibration needed). Returns
 * the window's width (1 = exact); *tau = the first tick's instant (stopwatch
 * cycles), *c1 = the count it made. */
static u32 htpTm0Phase(u32 sw, s32 sld, s32* tauOut, u16* c1Out) {
	volatile u16* b = (volatile u16*)(HSV_LINK_BASE + HSV_TIMER_PHASE_SAMPLES);
	htpVernier(HTP_L(0), sw, (u16*)b, 3);
	const u16 c1 = b[2];
	s32 lo = -0x7FFFFFFF, hi = 0x7FFFFFFF;
	for (u32 k = 0; k < 3; k++) {
		const s32 m = (s32)(u16)(b[3 * k + 2] - c1);
		const s32 a = (s32)b[3 * k] - sld + 1 - 64 * m;
		const s32 c = (s32)b[3 * k + 1] - sld - 64 * m;
		if (a > lo) lo = a;
		if (c < hi) hi = c;
	}
	HtpTimed* const t = &htpScratch[0];
	t->sw = sw;
	t->k = 0;
	t->result = 0;
	t->slot[0] = HTP_L(0);
	t->slot[1] = 0;
	t->slot[2] = sw;
	for (u32 i = 3; i < 10; i++) {
		t->slot[i] = 0;
	}
	s32 delta = 0;                                   /* where the path samples, minus its target */
	bool learned = false;
	for (u32 n = 0; n < 16 && hi > lo; n++) {
		const s32 p = lo + (hi - lo - 1) / 2;        /* is the tick at or before p? */
		const s32 now = (s32)HTP_R16(sw);
		const s32 m = (now + 200 - p + 63) / 64;
		const s32 want = p + 64 * m;
		t->target = (u32)(want - delta);
		t->lim = t->target - HTP_POLL_EARLY;
		const u32 pr = htpTimedPair(t);
		const s32 ts = (s32)(pr >> 16) - sld;        /* TM0's sample instant */
		const s32 q = (s32)(u16)((pr & 0xFFFF) - c1);  /* ticks since the first */
		if (!learned) {
			delta = ts - (s32)t->target;
			learned = true;
		}
		const s32 a = ts - 64 * q - 63, c = ts - 64 * q;
		if (a > lo) lo = a;
		if (c < hi) hi = c;
	}
	if (hi < lo) {                                   /* inconsistent samples: not exact */
		*tauOut = (s32)b[1] - sld;
		*c1Out = c1;
		return 64;
	}
	*tauOut = lo + (hi - lo) / 2;
	*c1Out = c1;
	return (u32)(hi - lo + 1);
}

/* Right after the request went out (the timers held since the burst): TM0's
 * freeze, and the calibration. About a line; the ARM9 cannot answer that early. */
static void htpMeasure(volatile HsvA7Private* P) {
	volatile HsvTimerPhase* H = htpRec();
	if (H->mode != HSV_TP_MODE_EXACT) {
		return;
	}
	const u32 w = H->w, m = H->m, sw = HTP_L(w);
	u32 pr = htpPairRead(sw, sw);
	const s32 sld = (s32)(u16)((pr >> 16) - pr);

	/* TM0: its ticks against the stopwatch, then its count and phase at HTP_PHI */
	if (H->tm0) {
		s32 tau;
		u16 c1;
		const u32 width = htpTm0Phase(sw, sld, &tau, &c1);
		HTP_R16(HTP_H(0)) = H->ctl[0] & ~0x0080;          /* now it stops */
		HTP_R16(HTP_H(0)) = 0x0083;
		H->r0 = HTP_R16(HTP_L(0));
		HTP_R16(HTP_H(0)) = 0;
		HTP_R16(HTP_L(0)) = 0;
		if (width != 1) {
			H->why = HSV_TP_WHY_VERNIER;                 /* TM0 comes back within half the window */
		}
		const s32 d = HTP_PHI - tau;
		const s32 q = d >= 0 ? d / 64 : -((63 - d) / 64);
		H->c0 = (u16)(c1 + q);
		H->phi0 = (u16)(d - 64 * q);
		H->tau = (u16)(tau & 63);
		H->width = (u16)width;
		P->timers[0][0] = H->c0;
		P->timers[0][1] = H->r0;
		P->timers[0][2] = H->ctl[0];
	}

	/* the timed write, measured with itself: slot 0 starts the marker at F/1;
	 * the marker and the stopwatch read together place that start exactly */
	HtpTimed* const t = &htpScratch[0];
	t->sw = sw;
	t->k = 0;
	t->target = (u32)HTP_R16(sw) + 200;
	t->lim = t->target - HTP_POLL_EARLY;
	t->result = 0;
	t->slot[0] = HTP_H(m);
	t->slot[1] = 0x0080;
	for (u32 i = 1; i < 5; i++) {
		t->slot[2 * i] = HTP_NOP_ADDR(H);
		t->slot[2 * i + 1] = 0;
	}
	htpTimedWrites(t, 1);
	pr = htpPairRead(HTP_L(m), sw);
	HTP_R16(HTP_H(m)) = 0;
	const s32 start = (s32)(pr >> 16) - (s32)(pr & 0xFFFF) - sld;   /* marker start - stopwatch start */
	H->calib = t->result;
	H->k = start - (s32)(t->result & 0xFFFF) - (s32)((t->result >> 16) & 0xF);
	H->sld = (u16)sld;
	H->exact = H->exact + 1;
	htpScratchClear();
}

/* The key service's pass: count the stopwatch's high half's wraps (every 128
 * s), so a session of any length keeps the count. */
static void htpTrack(void) {
	volatile HsvTimerPhase* H = htpRec();
	if (H->mode != HSV_TP_MODE_EXACT) {
		return;
	}
	const u16 hi = HTP_R16(HTP_L(H->w + 1));
	if (hi < H->swLastHi) {
		H->swHigh = H->swHigh + 1;
	}
	H->swLastHi = hi;
}

/* floor(t / 560190), shift-and-subtract (no library division in ce7). */
static u32 htpFrames(u64 t) {
	u32 q = 0;
	for (int b = 31; b >= 0; b--) {
		const u64 f = (u64)HTP_FRAME << b;
		if (t >= f) {
			t -= f;
			q |= 1u << b;
		}
	}
	return q;
}

/* The stopwatch now, 48 bits, and its low half as read (for placing a start). */
static u64 htpNow(volatile HsvTimerPhase* H, u16* lowOut) {
	const u32 w = H->w;
	u16 hi = HTP_R16(HTP_L(w + 1));
	u16 lo = HTP_R16(HTP_L(w));
	const u16 hi2 = HTP_R16(HTP_L(w + 1));
	if (hi2 != hi) {
		hi = hi2;
		lo = HTP_R16(HTP_L(w));
	}
	if (hi < H->swLastHi) {
		H->swHigh = H->swHigh + 1;
	}
	H->swLastHi = hi;
	*lowOut = lo;
	return ((u64)H->swHigh << 32) | ((u64)hi << 16) | lo;
}

/* Everything back at once (a request that did not become a session, or a
 * resume that came too late): as the old restore, the wait costs the timers
 * its length. */
static void htpRestoreNow(volatile HsvA7Private* P) {
	volatile HsvTimerPhase* H = htpRec();
	u32* const pairs = htpScratch[0].slot;
	const u32 hi = H->w + 1u;
	if (H->hiRun) {                              /* its slot starts it: from its count */
		HTP_R16(HTP_H(hi)) = 0;
		HTP_R16(HTP_L(hi)) = H->gameCnt[1];
	}
	htpSlots(H, pairs, P->soundcnt, P->soundFrozen != 0, HTP_NOP_ADDR(H));
	htpBurst5(pairs);
	if (H->hiRun) {
		HTP_R16(HTP_L(hi)) = H->gameRel[1];          /* at once: it may be cycles from its overflow (htpResume) */
	}
	if (P->soundFrozen) HOP_ON();
	P->soundFrozen = 0;
	if (H->tm0) {
		HTP_R16(HTP_L(0)) = H->c0;
		HTP_R16(HTP_H(0)) = H->ctl[0];
		HTP_R16(HTP_L(0)) = H->r0;
	}
	htpGiveBack(H, 0, H->w);
	if (!H->hiRun) {
		htpGiveBack(H, 1, hi);
	}
	if (H->m != 0 || !H->tm0) {
		htpGiveBack(H, 2, H->m);
	}
	htpScratchClear();
}

/* The resume, after EXITING (in the frame the ARM9 resumes the game in, before
 * the request's line): every timer counts again exactly N frames after it
 * stopped, N whole frames of 560190 cycles. */
__attribute__((noinline)) static void htpResume(volatile HsvA7Private* P) {
	volatile HsvTimerPhase* H = htpRec();
	const u32 w = H->w, m = H->m, tm0 = H->tm0, hiRun = H->hiRun;
	u16 lo;
	u64 now = htpNow(H, &lo);
	const u16 v = REG_VCOUNT;
	H->lineX = v;
	H->tExitLo = (u32)now;
	H->tExitHi = (u32)(now >> 32);
	u32 n = htpFrames(now) + 1u;
	u64 d = (u64)n * HTP_FRAME;
	/* The ARM9 resumes about as long after its own pause, and only after GO,
	 * which it gives at the start of this frame's VBlank once the display is
	 * the game's again (sv_main.c). If that resume would come before GO plus
	 * the ARM9's own preparation, both CPUs resume a frame later (MKDS: both
	 * pause within line 192, so N frames later is right at GO). */
	const u64 toGo = v < 192 ? (u64)(192u - v) * 2130u : 0;
	if (d - now < toGo + HTP_ARM9_AHEAD) {
		n++;
		d += HTP_FRAME;
	}
	/* (the high half is the game's timer: the low half times the burst itself,
	 * and its poll cannot cross a wrap. A burst less than HTP_LOW_MIN cycles
	 * after one goes a frame later, which moves it 35902 cycles on: 1 exit in 64) */
	if (hiRun && (u16)d < HTP_LOW_MIN) {
		n++;
		d += HTP_FRAME;
	}
	H->frames = n;
	/* (N comes from the stopwatch alone, so EXITING may come on any line: the
	 * old rule that it come before the pause's line in the resume frame made a
	 * pause on lines 150-176 late for nothing) */
	volatile HsvLink* L = (volatile HsvLink*)HSV_LINK_BASE;
	if (d - now < HTP_MIN_AHEAD) {
		H->why = HSV_TP_WHY_LATE;
		H->lateExits = H->lateExits + 1;
		L->a7x.frames = 0;                           /* the ARM9 resumes at once too */
		L->a7x.exitSeq = L->a7.seq;
		htpRestoreNow(P);
		return;
	}
	/* the ARM9 resumes N frames after its own pause (sv_main.c, htp9Resume) */
	L->a7x.frames = n;
	L->a7x.resumeFrame = d - now > (u64)(263u - v) * 2130u ? 1 : 0;
	L->a7x.exitSeq = L->a7.seq;
	u64 s3 = 0;
	if (!hiRun) {
		while ((s64)(d - now) > HTP_APPROACH) {
			now = htpNow(H, &lo);
		}
		/* the final stopwatch: the high half re-based as a fresh F/1 stopwatch;
		 * its start against the low half (both start edges: their latency cancels) */
		now = htpNow(H, &lo);
		HTP_R16(HTP_H(w + 1)) = 0;
		HTP_R16(HTP_L(w + 1)) = 0;
		HTP_R16(HTP_H(w + 1)) = 0x0080;
		const u32 pr = htpPairRead(HTP_L(w + 1), HTP_L(w));
		const u16 s3lo = (u16)((pr >> 16) - (pr & 0xFFFF) - H->sld);
		s3 = now + (u16)(s3lo - lo);
		/* the low half is done: the game's again now, not after the burst (the
		 * no-op slots write the high half's reload, 0, instead) */
		htpGiveBack(H, 0, w);
	}
	H->s3 = (u32)s3;
	/* (hiRun: the low half, running since the request's burst, is the final
	 * stopwatch: targets are its own counts, 16 bits) */
	const u32 fin = hiRun ? w : w + 1;
	const u32 nop = HTP_L(fin);
	/* [0] TM0's start edge (its freeze instant is before the burst's), [1] the
	 * resume burst: one call, back to back */
	HtpTimed* const tw = htpScratch;
	/* hiRun: the high half goes back to the game with its count in its reload
	 * register (a start edge loads it), and the game's own reload follows after
	 * the burst, about 110 cycles later. A count that close to its overflow
	 * wrapped onto the count again, not onto the game's reload, once or many
	 * times, and the timer stayed late for good (file 269: 4 cycles before the
	 * overflow, 28 turns of 4 cycles, every tick 112 cycles late; file 153: 70
	 * before, 70 late; sound not clean in both). Such a timer starts in the
	 * first timed write instead, in the slot it has in the burst, so exactly
	 * `lead` cycles before its place there, from its count that many cycles
	 * earlier, and the very next slot writes the game's reload. It is the same
	 * timer from the burst's instant on, and no overflow falls in between. */
	const u32 lead = tm0 ? (u32)(-HTP_PHI) + H->phi0 : HTP_HI_LEAD;
	u32 hiSlot = 1;
	bool early = false;
	if (hiRun) {
		for (u32 t = 1; t < w + 1; t++) {
			if (H->paused[t]) {
				hiSlot++;
			}
		}
		const u32 cnt = H->gameCnt[1], rel = H->gameRel[1];
		early = 0x10000u - cnt <= HTP_HI_NEAR && (cnt >= rel ? cnt - rel : cnt) >= lead && hiSlot < 4;
	}
	const bool two = tm0 || early;
	HtpTimed* tb = two ? &tw[1] : &tw[0];
	const u32 sw = nop;
	const u32 mask = hiRun ? 0xFFFFu : 0xFFFFFFFFu;
	tw[0].sw = tw[1].sw = sw;
	tw[0].k = tw[1].k = (u32)H->k;
	tw[0].result = tw[1].result = 0;
	tw[0].target = (u32)(d - lead - s3) & mask;
	tw[0].lim = tw[0].target - (u32)H->k - HTP_POLL_EARLY;
	tw[0].slot[0] = tm0 ? HTP_H(0) : nop;
	tw[0].slot[1] = tm0 ? H->ctl[0] : 0;
	for (u32 i = 1; i < 5; i++) {
		tw[0].slot[2 * i] = nop;
		tw[0].slot[2 * i + 1] = 0;
	}
	if (early) {
		tw[0].slot[2 * hiSlot] = HTP_H(w + 1);
		tw[0].slot[2 * hiSlot + 1] = H->ctl[w + 1];
		tw[0].slot[2 * hiSlot + 2] = HTP_L(w + 1);
		tw[0].slot[2 * hiSlot + 3] = H->gameRel[1];
	}
	tb->target = (u32)(d - s3) & mask;
	tb->lim = tb->target - (u32)H->k - HTP_POLL_EARLY;
	htpSlots(H, tb->slot, P->soundcnt, P->soundFrozen != 0, nop);
	if (early) {
		tb->slot[2 * hiSlot] = nop;                /* it runs already */
		tb->slot[2 * hiSlot + 1] = 0;
	}
	HTP_R16(HTP_H(m)) = 0;
	if (tm0) {
		HTP_R16(HTP_H(0)) = 0;
		HTP_R16(HTP_L(0)) = H->c0;                 /* TM0's count, loaded at its start edge */
	}
	if (hiRun) {
		/* everything is set: wait for the low half's turn the burst is in,
		 * then the high half goes back to the game, stopped, its count in its
		 * reload for the start edge its slot gives it */
		while ((s64)(d - now) > (s64)(u16)d) {
			now = htpNow(H, &lo);
		}
		HTP_R16(HTP_H(w + 1)) = 0;
		HTP_R16(HTP_L(w + 1)) = early ? H->gameCnt[1] - lead : H->gameCnt[1];
	}
	htpTimedWrites(tw, two ? 2 : 1);                 /* TM0 (and an early high half), then the resume burst */
	if (tm0) {
		HTP_R16(HTP_L(0)) = H->r0;
	}
	H->exitTm0 = two ? tw[0].result : 0;
	H->exitBurst = tb->result;
	if (P->soundFrozen) HOP_ON();
	P->soundFrozen = 0;
	if (hiRun) {
		HTP_R16(HTP_L(w + 1)) = H->gameRel[1];
		htpGiveBack(H, 0, w);
	} else {
		htpGiveBack(H, 1, w + 1);
	}
	if (m != 0 || !tm0) {
		htpGiveBack(H, 2, m);
	}
	/* display flags raised by frames the game did not live through:
	 * acknowledged. No timer could raise one while held. */
	const u32 raised = HGS_IF & ~P->ifAtSend & 0x7;
	if (raised) {
		HGS_IF = raised;
	}
	htpScratchClear();
}
#endif

/* 1 = held: KEYINPUT bits 0-9, X, Y, pen down, hinge closed (homeGuestAbi.h). */
static u16 keySample(void) {
	const u16 k = ~REG_KEYINPUT & 0x3FF;
	const u16 x = REG_EXTKEYINPUT;
	return k | ((~x & 0x3) << 10) | ((~x & 0x40) << 6) | ((x & 0x80) << 6);
}

/* THE GAME'S SOUND AROUND A VISIT. Its master volume (0x04000500, bits 0-6, nothing else) falls to 0 in four even
 * steps from the button's way DOWN on, one a picture, while the game runs on as it does until the release: nothing waits
 * for it, and the hold stays where it is. After the visit it comes up again in eight. The voices themselves are never
 * touched, and what the game captures is taken before this volume. A chip that says nothing of the way down: down at once
 * with the request, up in eight.
 *   step 255: down; 254..251: 6, 4, 2, 0 eighths; then 0 down to 8; 7..0: 1 to 8 eighths. */
#define HGS_MASTER      (*(vuint8*)0x04000500)
/* Once a picture, the same instructions in every one (homeGuestPowerFrame says why). The supervisor has it begin its way up
 * when a visit ends. */
static __attribute__((noinline)) void soundFrame(HsvHud* P) {   /* (nobody else writes these four bytes meanwhile; a volatile store costs four bytes of code more) */
	const u32 was = P->soundWas, now = HGS_MASTER & 127u;
	u32 own = 0u - (now ^ was), full = P->soundFull;
	__asm__ ("" : "+r" (own));                       /* (or a branch comes of it) */
	full ^= (full ^ now) & (u32)((s32)own >> 31);    /* the game wrote it: that is what it wants now */
	P->soundFull = (u8)full;
	s32 s = P->soundStep;
	s += -s >> 31;
	P->soundStep = (u8)s;
	const s32 up = 8 - s, down = s - 251;
	const u32 word = (full * (u32)((up & ~(up >> 31)) + 2 * (down & ~(down >> 31))) + 4u) >> 3;
	P->soundWas = (u8)word;
	__asm__ volatile ("strb %0, [%1]" : : "l" (word), "l" (&HGS_MASTER) : "memory");
}

/* The request instant: the line, the keys, the flags, the timers, and (for a
 * quiet request, which the ARM9 commits unless its own card side is busy) the
 * sound unit: master enable off (in melonDS the mixer, every channel and sound
 * capture then stand still, so the game's sound continues exactly where it
 * was, in step with its sequencer's frozen timers) and master volume 0
 * (silent on any console). A deferred quiet request costs the sound a few
 * lines; a busy one never stops it. */
static void pauseGameArm7(volatile HsvLink* L, bool quiet) {
	volatile HsvA7Private* P = &L->a7p;
#ifndef KPR_PART
	if (P->soundFrozen) quiet = false; /* before the game (homeGuestEarly.c): the sound of the loader's scene goes on, its word is noted */
#endif
#if HOME_TIMER_PHASE
	/* The burst first, the request's records (main-RAM stores) after it: the
	 * timers stop as early in the game's VBlank handler as they can, and the
	 * resume burst, on the same phase N frames later, lets the game go that
	 * much earlier too. */
#ifdef KPR_PART
	kprFastMake();
#endif
	const u16 line = REG_VCOUNT;
	const u32 ifAtSend = HGS_IF;
	const bool exact = htpPause(P, quiet);
	P->sendLine = line;
	L->a7.sendLine = line;
	L->a7.keysAtSend = keySample();
	P->ifAtSend = ifAtSend;
	L->a7x.saveTimerAtPause = homeGuestSaveTimer();
	L->a7x.homeKeys = igmHotkey & 0x0FFFu;
	if (exact) {
		return;
	}
#else
	P->sendLine = REG_VCOUNT;
	L->a7.sendLine = P->sendLine;
	L->a7.keysAtSend = keySample();
	P->ifAtSend = HGS_IF;
	L->a7x.saveTimerAtPause = homeGuestSaveTimer();
	L->a7x.homeKeys = igmHotkey & 0x0FFFu;
#endif
	timers7Freeze(P);
	if (quiet) {
		P->soundcnt = HGS_HOLD_REG;
		HGS_HOLD_REG = HGS_HOLD_OFF(P->soundcnt);
		P->soundFrozen = 1; HOP_CUT();
	}
}

/* The timers back at once (a request that did not become a session). */
static void timersBackNow(volatile HsvA7Private* P) {
#if HOME_TIMER_PHASE
	if (htpRec()->mode == HSV_TP_MODE_EXACT) {
		htpRestoreNow(P);
		return;
	}
#endif
	timers7Restore(P, false);
}

/* The ARM9 writes the answer, then the sequence number (two write-backs). */
static u32 waitAnswer(volatile HsvLink* L, u32 seq) {
	u32 lines = 0;
	u16 last = REG_VCOUNT;
	while (lines < 2 * 263) {
		if (L->a9.seq == seq) {
			return L->a9.answer;
		}
		const u16 v = REG_VCOUNT;
		if (v != last) {
			last = v;
			lines++;
		}
	}
	return HSV_ANS_NONE;
}

/* The Stage 1 state oracle stops the ARM7 on these two (breakpoints): the
 * game's ARM7 is frozen from the first to the second. Empty on purpose. */
__attribute__((noinline)) void hgs7OracleEnter(void) { __asm__ volatile (""); }
__attribute__((noinline)) void hgs7OracleLeave(void) { __asm__ volatile (""); }

/* The SD sector service (ABI 2.2, homeGuestAbi.h section 3a): a request the
 * guest posted in its mailbox (HSV_RES_SD, main RAM) is answered here, between
 * key samples, with nds-bootstrap's own SD driver (the card is idle: the
 * request was quiet, no chunked read in flight). Only reads, and only into
 * the session's lent[], which the supervisor publishes in the link page
 * (count > 0 while the guest runs): the guest's write window is enforced here
 * too, so no buffer the ARM7 fills can be the game's card cache outside it. */
static bool sdBufferOk(volatile HsvLink* L, u32 buf, u32 bytes) {
	const u32 n = L->lent.count;
	if (n == 0 || n > HSV_LINK_LENT_MAX || (buf & 31) || bytes == 0) {
		return false;
	}
	for (u32 i = 0; i < n; i++) {
		const u32 s = L->lent.r[i].start, e = L->lent.r[i].end;
		if (buf >= s && buf < e && bytes <= e - buf) {
			return true;
		}
	}
	return false;
}

/* What is in no hurry is built small in the game's part, whose room ends here; the keeper's is built small as a whole, and there a call of its own would only cost. */
#ifdef KPR_PART
#define CALM
#else
#define CALM __attribute__((noinline, optimize("Os")))
#endif
extern int home_sdmmc_record(u32 cmd, u32 sector, u8 *data);
#define home_sdmmc_read_record(sector, data)  home_sdmmc_record(0x33C12, sector, data)
#define home_sdmmc_write_record(sector, data) home_sdmmc_record(0x52C19, sector, (u8*)(data))
extern int home_sdmmc_ready(void), home_sdmmc_wait(void);
extern void home_sdmmc_stop(void);
static int settingsRead(void *ctx, uint32_t sector, uint8_t *data) {
    (void)ctx; return home_sdmmc_read_record(sector, data);
}
static int settingsWrite(void *ctx, uint32_t sector, const uint8_t *data) {
    (void)ctx; return home_sdmmc_write_record(sector, data);
}
/* (asked twice: an answer may be broken too. And then half a second long: one that has just been written to may take longer than the 5 ms that two
 * questions last, and Home, refused here, writes no more in this visit and is not kept) */
static int settingsReady(void *ctx) { (void)ctx; return home_sdmmc_ready() || (home_sdmmc_stop(), home_sdmmc_wait()); }
/* Nobody enters the ordinary, unbounded SD reader while a timed-out settings command may still be active. The bounded driver is asked first, and a
 * card that is ready is certain again (else one slow moment cost Home every picture, letter and sound of the visit). */
static inline bool cardUncertain(void) {
    HgsRecordWork *const work = (HgsRecordWork *)HSV_SETTINGS_WORK_ADDR;
    return work->uncertain && (work->uncertain = !home_sdmmc_ready());
}
static CALM u32 settingsServe(u32 op, u32 index, u32 count, u32 buffer) {
    const HsvSettingsMap *map = (const HsvSettingsMap *)HSV_SETTINGS_MAP_ADDR;
    HgsRecordWork *work = (HgsRecordWork *)HSV_SETTINGS_WORK_ADDR;
    if (!work->enabled || map->magic != HGS_MAP_MAGIC || map->crc != hgsMapCrc(map)) return HGA_SD_WRITES_OFF;
    if (op == HGS_SD_READ) {
        if (index >= HGS_STORE_SECTORS || count > HGS_STORE_SECTORS - index) return HGA_SD_BAD_REQUEST;
        if (!settingsReady(0)) return HGS_SD_UNCERTAIN;
        // Bounded mapped reads only. Partial data is never acknowledged as
        // successful; powerServe runs before and after this bounded request.
        for (u32 i = 0; i < count; ++i)
            if (!settingsRead(0, map->sectors[index + i], (u8 *)buffer + i * 512u)) return HGS_SD_UNCERTAIN;
        return HGA_SD_OK;
    }
    for (unsigned i = 0; i < 512; ++i) work->candidate[i] = ((const volatile u8 *)buffer)[i];
    const HgsRecordIo io = {0, settingsRead, settingsWrite, settingsReady};
    return hgsCommitRecord(map, index, work, &io);
}

#ifndef B4DS
extern int writePowerManagement(int reg, int command);   /* cardengine's, as the in-game menu's sleep uses it */
/* The lid during a visit (homeGuestAbi.h, HGA_SD_SLEEP): sound amplifier off, then both backlights, until the
 * lid has been open for two frames; backlights on, then the amplifier, two frames for it to settle. Returns
 * the frames the lid was shut, 0 with nothing switched when it was open. When the paused game has a transfer
 * open on the power chip's bus (chip select held, or a byte under way: it stays so for the whole visit) nothing
 * is switched, the wait is the same, and bit 31 says so: the guest stays up behind its own black (the lead's
 * ruling of 17 Dec: a shut lid never goes back to the game). The loop in the middle is the whole of the
 * waiting: the real sleep replaces only that. */
/* Waits n frames, then says whether the lid is shut. (The lid is read here and not in lidSleep so that
 * lidSleep keeps few values across its calls: the card driver after this code is aligned to 64 bytes, and
 * eight bytes more here cost the region its last 64.) */
static __attribute__((noinline, target("thumb"), optimize("Os"))) u32 lidFrames(u32 n) {
	while (n--) {
		while (REG_VCOUNT != 191) swiDelay(100);
		while (REG_VCOUNT == 191) swiDelay(100);
	}
	return REG_EXTKEYINPUT & BIT(7);
}
static __attribute__((noinline, target("thumb"), optimize("Os"))) u32 lidSleep(void) {
	if (!lidFrames(0)) return 0;
#if defined(HOME_LID_TEST_BUSY) && HOME_LID_TEST_BUSY
	const bool busy = true;                                 /* proof builds only: as if the bus were in use */
#else
	const bool busy = (*(vu16*)0x040001C0 & 0x0880u) != 0;
#endif
	int power = 0;
	if (!busy) {
		power = writePowerManagement(0x80, 0);              /* read the control register */
		writePowerManagement(0, power & ~1);                /* amplifier */
#if defined(HOME_LID_STOP) && HOME_LID_STOP
		writePowerManagement(0, (power & ~0x3D) | 0x10);    /* both backlights, and the power light as in a sleeping game */
#else
		writePowerManagement(0, power & ~0xD);              /* and both backlights */
#endif
	}
	u32 frames = 0;
#if defined(HOME_LID_STOP) && HOME_LID_STOP
	/* The real sleep (the lead's ruling of 17 Dec: the step after the first lid kit, with its own console
	 * trial): this processor stops until the lid's interrupt, as the console's own library does it for every
	 * program built with it (libnds, arm7 system.c: IE = the lid, the BIOS's sleep, IE back). The flag is
	 * acknowledged here: the held game never saw this lid close, so it must not find a lid interrupt waiting.
	 * The loop below stays as the way on if the stop returns early. frames then counts only the frames awake.
	 * Not with the bus in use: the backlights are still on then, and a stopped picture must not stand lit. */
	if (!busy) {
		vu32 *irq = (vu32*)0x04000210;                     /* IE, then IF */
		__asm__("" : "+r"(irq));                           /* one address held, IF as its second word */
		const u32 ie = irq[0];
		irq[0] = IRQ_LID;
		swiSleep();
		irq[0] = ie;
		irq[1] = IRQ_LID;
	}
#endif
#if defined(HOME_LID_STOP) && HOME_LID_STOP
#define LID_OPEN_FRAMES 6u      /* a tenth of a second awake before anything is switched on, as the console's library waits */
#else
#define LID_OPEN_FRAMES 2u
#endif
	for (u32 open = 0; open < LID_OPEN_FRAMES; frames++) open = lidFrames(1) ? 0 : open + 1;
	if (busy) return frames | 0x80000000u;
	writePowerManagement(0, power & ~1);
	writePowerManagement(0, power);
	lidFrames(2);
	return frames;
}
#endif

#if !defined(B4DS) && !defined(KPR_PART)
/* Home uses both screens and has its sound: a game may have switched one screen's light off, or the amplifier. Returns the power chip's word
 * to be put back, or -1: all are on, or the game has a transfer open on that bus, which stays so for the whole visit.
 * (In the hold: homekeeper/source7/k7_main.c homeServe.) */
#define HGS_PM_HOME_NEEDS 0x0D
static __attribute__((noinline, optimize("Os"))) int lights(int back) {
	const u16 bus = REG_SPICNT;             /* (as the game left it) */
	if (bus & 0x0880u) return -1;
	int power = back;
	if (back < 0) {
		back = writePowerManagement(0x80, 0);
		if ((back & HGS_PM_HOME_NEEDS) != HGS_PM_HOME_NEEDS) {
			power = back;
			back |= HGS_PM_HOME_NEEDS;
		}
	}
	if (power >= 0) writePowerManagement(0, back);
	REG_SPICNT = bus;
	return power;
}
#endif

/* Not in the keeper's part, which has no room for it: a DSi title's Home asks the whole menu, as before. */
#ifdef KPR_PART
#define CARD_WRITE(op) false
#define cardWrite(sector, count, from) HGA_SD_WRITES_OFF
#else
#define CARD_WRITE(op) ((op) == HGA_SD_WRITE)
/* The guest writes to the card itself, once the held game is given up for good (the whole record of a Close that stays,
 * HGA_BOOT_STAYS: from then on nothing goes back to it) and nothing of its save is on the way; asked anew at every request.
 * A sector after the other through the bounded driver, as the records: each waits for the card, the last one as well, so that
 * OK means "it is on the card".
 * While the game is held (no record of an end) the same, but for what is its own: its file, its save, what is kept for it and
 * their links (home_card_guard.h). Such a request is refused whole, before its first sector. The count since its last save is no
 * question then: it goes on in the game's own interrupt only, which this visit holds, and would refuse all of a visit that began
 * within a second of a save. */
static __attribute__((noinline, target("thumb"), optimize("Os"))) u32 cardWrite(u32 sector, u32 count, const u8 *from) {
	const HomeGuestExit *r = (const HomeGuestExit *)HSV_RES_EXIT;
	if (!((const HgsRecordWork *)HSV_SETTINGS_WORK_ADDR)->enabled ||   /* the card's lock is not this visit's */
		(r->magic && (r->magic != HGA_EXIT_MAGIC || r->code != HGA_EXIT_CLOSE || r->check != hsvExitCheck(r))) || !sector ||
		(r->magic && (homeGuestSaveTimer() & ~HSV_SAVE_LOST))) return HGA_SD_WRITES_OFF;
	if (!r->magic)
		for (u32 i = 0; i < count; i++)
			if (!hcgMayWrite((const HsvProtect *)HSV_PROTECT_ADDR, sector + i, from + (i << 9))) return HGA_SD_PROTECTED;
	if (!settingsReady(0)) return HGS_SD_UNCERTAIN;
	while (count && home_sdmmc_write_record(sector, from)) { sector++; from += 512; count--; }
	return !settingsReady(0) ? HGS_SD_UNCERTAIN : count ? HGA_SD_IO_ERROR : HGA_SD_OK;
}
#endif

#ifndef B4DS
static int hgsPm(u8 reg, int value);   /* below, with the power chip's bus */
#endif
#if HOME_HOP && !defined(KPR_PART)
#define HOP_GOES(L) ((L)->romReq.pad[0] && (L)->romReq.pad[1] == HOP_BOX_AT && ((const volatile HopBox *)HOP_BOX_AT)->going)
#else
#define HOP_GOES(L) false
#endif
static CALM void sdServe(volatile HsvLink* L) {
	if (L->lent.count == 0) {
		return;
	}
	volatile HomeGuestSd* sd = (volatile HomeGuestSd*)HSV_RES_SD;
	const u32 seq = sd->req.seq;
	if (seq == sd->rep.seq) {
		return;
	}
	#if HOME_HOP
	if (sd->req.op - HGA_SD_HOP_GO <= HGA_SD_HOP_LAST - HGA_SD_HOP_GO && L->romReq.pad[0]) return;            /* the hop's own code answers (hop7.c), at the next turn */
	#endif
	/* After the yes to GO (hop7.c answerTo) the game that comes is not looked at again: its files must stay as they are from then on. (Without a hop the box's
	 * page is the game's card store: it is one only while the hop's own code is lent, and with that address.) Home's settings have a place of their own. */
	const bool goes = HOP_GOES(L);
	volatile HsvA7Private* P = &L->a7p;
	const u32 op = sd->req.op, sector = sd->req.sector, count = sd->req.count, buf = sd->req.buffer;
	u32 status, done = 0;
	if (op == HGS_SD_READ || op == HGS_SD_COMMIT || CARD_WRITE(op)) {
        if (!count || count > (op == HGS_SD_READ ? HGS_SD_READ_MAX : CARD_WRITE(op) ? HGA_SD_MAX_SECTORS : 1u)) status = HGA_SD_BAD_REQUEST;
        else if (!sdBufferOk(L, buf, count << 9)) status = HGA_SD_BAD_BUFFER;
        else {
            status = CARD_WRITE(op) ? goes ? HGA_SD_WRITES_OFF : cardWrite(sector, count, (const u8 *)buf) : settingsServe(op, sector, count, buf);
            HgsRecordWork *work = (HgsRecordWork *)HSV_SETTINGS_WORK_ADDR;
            if (status == HGS_SD_UNCERTAIN) work->uncertain = 1;
            if (status == HGA_SD_OK) work->uncertain = 0;
            if (status == HGA_SD_OK) {
                done = count;
                if (op != HGS_SD_READ) { P->sdWrites++; P->sdWriteSectors += count; P->sdWroteAny = 1; }
            }
        }
        if (status != HGA_SD_OK) P->sdRefused++;
#ifndef B4DS
    } else if (op == HGA_SD_SLEEP) {
        done = lidSleep();
        status = HGA_SD_OK;
        if (done >> 31) { done &= 0x7FFFFFFFu; status = HGA_SD_BUSY_TIMEOUT; }   /* waited, nothing switched */
        L->keys.seq = L->keys.seq + 1;     /* the keys as they are now, before the answer: the guest must not */
        L->keys.held = keySample();        /* read the lid as still shut from the sample of before the sleep */
        L->keys.seq = L->keys.seq + 1;
    } else if (op == HGA_SD_BRIGHTNESS && sector <= 4) {
        /* the screens' level: this one register, and nobody on the bus (as powerServe asks it) */
        done = sector;
        status = (*(vu8*)0x04004501 & 0x80) ? HGA_SD_BUSY_TIMEOUT : hgsPm(0x41, sector) & HGA_SD_BUSY_TIMEOUT;   /* (0 or -1: taken, or not) */
#endif
    } else if (op == HGA_SD_WRITE || op == HGA_SD_SYNC) {
		/* SYNC is not needed: a write's answer means that it is on the card (cardWrite). */
		status = HGA_SD_WRITES_OFF;
		P->sdRefused++;
	} else if (op != HGA_SD_READ || count == 0 || count > HGA_SD_MAX_SECTORS) {
		status = HGA_SD_BAD_REQUEST;
		P->sdRefused++;
	} else if (!sdBufferOk(L, buf, count << 9)) {
		status = HGA_SD_BAD_BUFFER;
		P->sdRefused++;
	} else if (cardUncertain()) {
        status = HGS_SD_UNCERTAIN;
    } else if (!my_sdio_ReadSectors(sector, count, (u8*)buf)) {
		status = HGA_SD_IO_ERROR;
		P->sdErrors++;
	} else {
		status = HGA_SD_OK;
		done = count;
		P->sdSectors += count;
	}
	P->sdServed++;
	sd->rep.status = status;
	sd->rep.sectors = done;
	sd->rep.served = P->sdServed;
	sd->rep.seq = seq; /* last: the guest reads the answer once it sees this */
}

/* The card cache's refill at a Home exit (home_supervisor.h HsvLinkRomReq,
 * sv_main.c cacheRefill): after the guest has returned (its lent memory
 * closed: lent.count 0) and while the supervisor says so (req.refill 1), one
 * card-cache slot's data read again from the ROM by ce7's own read, between
 * key samples. Refused unless sector-aligned, at most 32 KiB, into a 32-byte
 * aligned buffer in main RAM. */
extern u32 homeRomRead(u32 dst, u32 src, u32 len, bool overlays); /* cardengine.c */
static void romServe(volatile HsvLink* L) {
	volatile HsvLinkRomReq* q = &L->romReq;
	volatile HsvLinkRomAns* a = &L->romAns;
	const u32 seq = q->seq;
	if (seq == a->done || q->refill != 1 || L->lent.count != 0) {
		return;
	}
	const u32 dst = q->dst, src = q->src, lw = q->len, len = lw & 0x7FFFFFFF;
	u32 status;
#ifndef KPR_PART
	if (cardUncertain()) {
        status = HSV_ROM_IO_ERROR;
    } else
#endif
	if ((dst & 31) || ((src | len) & 511) || len == 0 || len > 0x8000 || dst < 0x02000000 || dst > 0x03000000 - len) {
		status = HSV_ROM_REFUSED;
	} else {
#ifdef KPR_PART
		status = HSV_ROM_REFUSED;      /* the card store is not Home's in such a program */
#else
		status = homeRomRead(dst, src, len, (lw >> 31) != 0);
#endif
	}
	a->status = status;
	a->served = a->served + 1;
	a->done = seq; /* last: the supervisor reads the answer once it sees this */
}

/* The status line (ABI 2.2 section 3b): the clock and the power chip, which
 * only the ARM7 can read, sampled for the guest when the session starts, then
 * the power chip every 8 frames and the clock every 60. Both reads are what
 * the in-game menu has always done from this same frozen moment, with two
 * guards it never had: the clock is left alone while the paused game has a
 * transaction open on it (its chip select is high: reading would break the
 * game's transaction), and its control register goes back to the value the
 * game left; the power chip is read only while its bus is idle. */
#define HGS_RTC_CR8      (*(vu8*)0x04000138)
#define HGS_RTC_CS       0x04               /* RTC_CR bit 2: chip select out */
#define HGS_RTC_READ_TIME_AND_DATE 0x65
#define HGS_RTC_READ_STATUS1       0x61
extern void rtcTransaction(u8* command, u32 commandLength, u8* result, u32 resultLength); /* clock.c: no state */

/* The power chip on the DSi's I2C bus, read with the same register sequence
 * as ce7's libnds/i2c.c, but without its static delay variable (that one is
 * ce7's data, which must stay as the game's session left it). On a console
 * with no I2C bus the control register reads 0: every attempt fails at once
 * and nothing is published. */
#define HGS_I2CDATA      (*(vu8*)0x04004500)
#define HGS_I2CCNT       (*(vu8*)0x04004501)
#define HGS_I2C_PM       0x4A
#ifdef KPR_PART
/* A byte under way, or a transaction of the program's between two of its bytes: every one ends with a stop (bit 0). */
#define HGS_I2C_IN_USE   ((HGS_I2CCNT & 0x80) || (HGS_I2CCNT && !(HGS_I2CCNT & 1)))
#else
#define HGS_I2C_IN_USE   (HGS_I2CCNT & 0x80)
#endif
#define HGS_PM_DELAY     0x180
static void hgsI2cWait(void) { while (HGS_I2CCNT & 0x80) {} }
static u8 hgsI2cResult(void) { hgsI2cWait(); return (HGS_I2CCNT >> 4) & 1; }
static void hgsI2cDelay(void) { hgsI2cWait(); swiDelay(HGS_PM_DELAY); }
static u8 hgsI2cSelectDevice(u8 d) { hgsI2cWait(); HGS_I2CDATA = d; HGS_I2CCNT = 0xC2; return hgsI2cResult(); }
static u8 hgsI2cSelectRegister(u8 r) { hgsI2cDelay(); HGS_I2CDATA = r; HGS_I2CCNT = 0xC0; return hgsI2cResult(); }
/* One register read (value < 0: what is in it) or written (0), -1 when the chip does not answer in eight tries. The two are one routine,
 * with the same steps on the bus as two would have: in the hold of a DSi-mode program (keeper7.ld) there is no room for both. */
static __attribute__((noinline)) int hgsPm(u8 reg, int value) {
	for (int i = 0; i < 8; i++) {
		if (hgsI2cSelectDevice(HGS_I2C_PM) && hgsI2cSelectRegister(reg)) {
			hgsI2cDelay();
			if (value >= 0) {
				HGS_I2CDATA = (u8)value;
				/* PM writes need a data transfer before the delayed stop. */
				HGS_I2CCNT = 0xC0;
				hgsI2cDelay();
				HGS_I2CCNT = 0xC5;
				if (hgsI2cResult()) return 0;
			} else if (hgsI2cSelectDevice(HGS_I2C_PM | 1)) {
				hgsI2cDelay();
				HGS_I2CCNT = (1 << 5) | 0xC0; /* stop, with the acknowledge the read needs */
				hgsI2cDelay();
				HGS_I2CCNT = 0xC5;
				hgsI2cWait();
				return HGS_I2CDATA;
			}
		}
		HGS_I2CCNT = 0xC5;
	}
	return -1;
}
static int hgsPmRead(u8 reg) { return hgsPm(reg, -1); }

/* Keep the game's PM mode in the Home arena and restore it before GO. The
 * direct-boot/game path can leave 0x12 in hardware-reset mode, where a tap
 * resets the whole console before the Home service can read its cause. */
static bool hgsPmWrite(u8 reg, u8 value) { return hgsPm(reg, value) == 0; }

/* While the game runs (a visit has its own use for the word): how long another tap still belongs to the one that ended the visit (pictures), and what it means (homeGuestAbi.h HGA_AGAIN_FRAMES) */
#define HOP_AGAIN  (HOME_HOP && !defined(KPR_PART))
#define AGAIN(L)   ((L)->a7x.powerFrame)
#define AGAIN_OPEN 0x40u           /* the tap is taken: Home is to open the choice */
#define AGAIN_DROP 0x80u           /* the choice was left by it: one more is nobody's */
/* Game-side Power entry. Both the IRQ and the VBlank polling variant feed
 * the same one-shot request. Only homeGuestArm7 may pause either CPU. */
/* In a game powerCooldown says how many more pictures the chip is asked without its interrupt: the button is down and its release
 * not seen yet, or a reading failed. The chip keeps a cause until it is read, but its interrupt comes once: such a tap was lost. */
#ifdef KPR_PART
#define ONE_ADDRESS(p) asm("" : "+r"(p))     /* its fields are reached from it, not by an address each: this part has no room for them */
#else
#define ONE_ADDRESS(p) (void)0
#endif
#if HOP_AGAIN
/* POWER held: the running game goes to its place on the card first, as when another one is started from Home (home_hop.h), in a visit that nobody sees:
 * the lights go out at once. Then the console switches itself off; if the game can not wait it does so all the same, as it always did.
 * The chip reports a hold after one second and cuts the power by itself after five.
 * P->powerOff: 1: the supervisor is to end what it is at; 2: it has. offLight: 0: nobody holds; else the lights and the amplifier as they were, or OFF_BUSY:
 * that bus was in use, they stay on. Both go to the card with the game and are over when it comes back (hopAsksOff). */
#define OFF_ENTER 90u              /* pictures: the game does not let Home in: no longer than this */
#define OFF_LAST  240u             /* the chip's own end */
#define OFF_BUSY  0x200u
extern u16 offLight;                /* my_sdmmc.c: a card that does not answer ends it too */
static u16 offPictures;
__attribute__((noreturn, noinline)) void offNow(void) { for (;;) { homeGuestPowerOff(); swiDelay(64); } }
static CALM void offBegins(volatile HsvA7Private* P) {
	if (offLight) return;                      /* (said twice) */
	P->powerOff = 1;
	offPictures = 0;
	offLight = OFF_BUSY;
	const u16 bus = REG_SPICNT;
	if (bus & 0x0880u) return;
	const u32 was = writePowerManagement(0x80, 0) & 0xFFu;
	offLight = (u16)(0x100u | was);
	writePowerManagement(0, was & ~0x3Du);
	REG_SPICNT = bus;
}
static CALM void offCounts(u32 most) { if (offLight && ++offPictures > most) offNow(); }      /* (in a game the button is heard only where this counts too: homeGuestPowerFrame) */
#endif
bool homeGuestPowerInterrupt(unsigned cause) {
	volatile HsvLink* L = (volatile HsvLink*)HSV_LINK_BASE;
	volatile HsvA7Private* P = &L->a7p;
#ifdef KPR_PART
	ONE_ADDRESS(P);
	const u32 power = *(vu32*)&P->powerArmed;       /* and powerPending, powerAllowed, powerCooldown: this part has no room for them one by one */
	if (L->a7.magic != HSV_LINK_MAGIC || !(u8)power) return false;
#else
	if (L->a7.magic != HSV_LINK_MAGIC || !P->powerArmed) return false;
#endif
#ifndef KPR_PART
	if (cause & 9u) P->powerCooldown = (cause & 3u) == 1u ? 0 : 60;      /* (0xFF is a failed reading) */
#endif
	if (cause == 0xFFu) return true; /* failed I2C read, not a hold */
	const unsigned action = hgaPowerAction(cause);
#if HOP_AGAIN
	if (offLight) return true;                 /* (what it says on the release is nobody's) */
#endif
	if (action == 2u) {
#ifdef KPR_PART
		extern bool homeGuestPowerLater(void);
		if (homeGuestPowerLater()) { P->powerPending = 1; return true; }    /* a visit first: a save is to go to the card (home_brewsave.h) */
#elif HOP_AGAIN
		if (P->powerAllowed) { offBegins(P); P->powerPending = 1; return true; }
		offNow();
#else
		for (;;) { homeGuestPowerOff(); swiDelay(64); }
#endif
	}
#ifndef KPR_PART
	if (action == 1u && P->powerAllowed) { /* also right after a visit: a press is a press */
#else
	if (action == 1u && (power & 1u << 16) && (!(power >> 24) || (power & HSV_POWER_AGAIN))) {
#endif
#if HOP_AGAIN
		/* one more right after the one that ended the visit (HGA_HW_REPORT_HOME): Home is to open the choice. After the choice it was one too many */
		const u32 again = AGAIN(L);
		if ((again & 63u) && (again & AGAIN_DROP)) { AGAIN(L) = 0; return true; }
		/* or right after one that Home has not come for yet (it may still be on its way from the card, or the game is in the way): the two are one double tap */
		AGAIN(L) = again & (63u | AGAIN_OPEN) ? AGAIN_OPEN : HGA_AGAIN_FRAMES;
#endif
#ifdef KPR_PART
		P->powerPending = power >> 24 ? HSV_POWER_AGAIN : 1;
#else
		P->powerPending = 1;
#endif
	}
#ifdef HOME_HUD
	((void (*)(int (*)(u8), unsigned))((const HsvImageHeader*)HSV_BASE)->hud7)(hgsPmRead, cause);   /* the volume button, or this one, for the game's sound (home_hud.h); a level that moves late */
#elif defined(KPR_PART)
	hsvSoundPress((volatile HsvHud*)(HSV_LINK_BASE + HSV_HUD_OFFSET), power >> 16 == 1, cause);
#endif
	return true;
}

void homeGuestPowerFrame(bool sessionOk, bool lidOpen, bool menuPossible) {
#ifndef B4DS
	volatile HsvLink* L = (volatile HsvLink*)HSV_LINK_BASE;
	volatile HsvA7Private* P = &L->a7p;
	ONE_ADDRESS(P);
	if (L->a7.magic != HSV_LINK_MAGIC) return;
#if HOP_AGAIN
	offCounts(OFF_ENTER);
#endif
	P->powerAllowed = sessionOk && lidOpen && menuPossible;
	if (!P->powerAllowed) P->powerPending = 0;
	{
		/* The same instructions in every frame, whether a session has just ended
		 * or not: a branch here made this hook 18 cycles longer for the twelve
		 * frames after a session, and whatever of the game's ran after the hook
		 * in those frames (an alarm waiting for this handler to end) ran late by
		 * as much (build/claude/PROGRESS.md, 12 Dec: the cycle trace). */
		u32 c = P->powerCooldown;
		c -= (c | (0u - c)) >> 31;
		P->powerCooldown = (u8)c;
#if HOP_AGAIN
		const u32 again = AGAIN(L);
		c = again & 63u;
		AGAIN(L) = again - ((c | (0u - c)) >> 31);
#endif
	}
	if (HGS_I2C_IN_USE) return;
	if (!sessionOk || !lidOpen) {
		if (P->powerArmed) {
			const int cause = hgsPmRead(0x10);
			if (cause >= 0) homeGuestPowerInterrupt((unsigned)cause);
			if (hgsPmWrite(0x12, (u8)P->powerGameMode) &&
			    hgsPmRead(0x12) == P->powerGameMode) {
				P->powerArmed = 0;
				P->powerGameMode = 0;       /* back in the chip. Left here it would be read below, once the lid is open again, as what was
				                             * pressed during the launch: the mode of a DSi-mode program is 1, and so is a tap */
			}
		}
		return;
	}
	if (!P->powerArmed) {
		if (P->powerArmFailures >= 3) return;
		const int mode = hgsPmRead(0x12);
		if (mode < 0 || mode == 0xFF ||
		    (!(mode & 1) && !hgsPmWrite(0x12, (u8)mode | 1u)) ||
		    hgsPmRead(0x12) != (mode | 1)) {
			++P->powerArmFailures;
			return;
		}
		/* The launch already runs in interrupt mode (the loader app sets it, so that a tap during the
		 * launch resets nothing): the mode this side gives back when it stands down is the chip's own. */
		/* A tap during the launch, taken by the bootloader (which said so here) or still latched in the
		 * chip. Read once here, in every launch, tap or not; it is sent like any other and waits until the
		 * game's ARM9 takes it (homeGuestSend). */
		const unsigned launch = P->powerGameMode;
#ifdef KPR_PART
		P->powerGameMode = (u16)mode;      /* a DSi-mode program has set the interrupt mode itself */
#else
		P->powerGameMode = (u16)(mode & ~1);
#endif
		P->powerArmed = 1;
		const int launchCause = hgsPmRead(0x10);
		*(volatile u32*)0x0400021C = 1u << 6;
		homeGuestPowerInterrupt((launchCause < 0 || launchCause == 0xFF ? 0 : (unsigned)launchCause) | launch);
		return;
	}
	/* IF2 latches even when this title polls power from VBlank. Reading only
	 * on a pending event avoids adding a full I2C transaction to every frame. */
	volatile u32* if2 = (volatile u32*)0x0400021C;
#ifdef HOME_HUD
	if ((*if2 & (1u << 6)) || P->powerCooldown || !(REG_KEYINPUT & 4)) {     /* SELECT is down: the brightness may move without a word of the chip's (home_hud.h hsvHudLight) */
#elif !defined(KPR_PART)
	if ((*if2 & (1u << 6)) || P->powerCooldown) {
#else
	if (*if2 & (1u << 6)) {
#endif
		const int cause = hgsPmRead(0x10);
		if (cause >= 0) {
			*if2 = 1u << 6;
			homeGuestPowerInterrupt((unsigned)cause);
		}
	}
#else
	(void)sessionOk; (void)lidOpen; (void)menuPossible;
#endif
}

static CALM void statusServe(volatile HsvLink* L, bool first) {
	volatile HsvA7Private* P = &L->a7p;
	volatile HomeGuestStatus* s = &L->status;
	const u16 v = REG_VCOUNT, was = P->statusLine;
	P->statusLine = v;
	if (first) {
		P->statusFrames = 0;
	} else {
		if (v >= was) {
			return;
		}
		P->statusFrames = P->statusFrames + 1; /* the line wrapped: a new frame */
#if HOP_AGAIN
		offCounts(OFF_LAST);
#endif
	}
	const u16 f = P->statusFrames;
	u32 second = f; /* f % 60, without the library's division: this has to fit into the hold (keeper7.ld) */
	while (second >= 960) { second -= 960; __asm__ volatile ("" : "+r"(second)); }
	while (second >= 60) { second -= 60; __asm__ volatile ("" : "+r"(second)); }
	const bool clock = !second; /* the first pass is frame 0: both */
	const bool pm = !(f & 7);
	/* A sample (up to about 1.5 ms, 25 lines) starts only early in a frame, so
	 * it has ended long before line 176, where the ARM9 tells this loop, in
	 * the resume frame, that the session is over (a frame whose first pass
	 * comes later, after a long SD read, skips its sample). */
	if ((!clock && !pm) || (!first && v >= 100u)) {
		return;
	}
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
#if !HOME_HOP      /* (its words carry the card driver then) */
	audioMetadata(L);
#endif
#endif
	u8 t[7], st1 = 0;
	bool clockRead = false, clockSkipped = false;
	if (clock) {
		const u8 cr = HGS_RTC_CR8;
		if (cr & HGS_RTC_CS) {
			clockSkipped = true;
		} else {
			u8 command = HGS_RTC_READ_TIME_AND_DATE;
			rtcTransaction(&command, 1, t, 7);
			command = HGS_RTC_READ_STATUS1;
			rtcTransaction(&command, 1, &st1, 1);
			HGS_RTC_CR8 = cr;
			clockRead = true;
		}
	}
	u8 bat = 0, vol = 0, bright = 0;
	bool pmRead = false;
#ifndef B4DS
	if (pm && !(HGS_I2CCNT & 0x80)) {
		const int b = hgsPmRead(0x20), v7 = b < 0 ? -1 : hgsPmRead(0x40), l = v7 < 0 ? -1 : hgsPmRead(0x41);
		if (b >= 0 && v7 >= 0 && l >= 0) {
			bat = (u8)b;
			vol = (u8)v7;
			bright = (u8)l;
			pmRead = true;
		}
	}
#endif
	if (!clockRead && !clockSkipped && !pmRead) {
		return;
	}
	s->seq = s->seq + 1; /* odd: being written */
	if (first) {
		s->samples = 0;
		s->valid = 0;
		s->rtcSamples = 0;
		s->rtcSkipped = 0;
	}
	if (clockRead) {
		for (int i = 0; i < 7; i++) {
			s->rtc[i] = t[i];
		}
		s->rtcStatus1 = st1;
		s->valid = s->valid | HGA_STATUS_RTC;
		s->rtcSamples = s->rtcSamples + 1;
	}
	if (clockSkipped) {
		s->rtcSkipped = s->rtcSkipped + 1;
	}
	if (pmRead) {
		s->battery = bat;
		s->volume = vol;
		s->brightness = bright;
		s->valid = s->valid | HGA_STATUS_PM;
	}
	s->samples = s->samples + 1;
	s->seq = s->seq + 1; /* even: stable */
}

/* Read-to-clear PM causes while game IRQs are frozen. Poll a pending PM
 * interrupt immediately (not on the eight-frame status cadence), with a
 * once-per-frame fallback. Never enter the I2C bus while it is occupied.
 * Reads/writes in sdServe/romServe are synchronous: this runs between them.
 * Lane C must retain this ordering before enabling writes. */
#if HOP_AGAIN
static u16 powerDown;              /* POWER is down: the frame of the press or the one before, never 0 and never ahead of the count; 0: it is not (HGA_KEY_POWER_DOWN) */
#endif
static CALM void powerServe(volatile HsvLink* L) {
#ifndef B4DS
	volatile HsvA7Private* P = &L->a7p;
	volatile u32* if2 = (volatile u32*)0x0400021C;
	const u32 f = P->statusFrames;
	if (!(*if2 & (1u << 6)) && P->powerPollFrame == f) return;
	if (HGS_I2CCNT & 0x80) return;
	P->powerPollFrame = f;
	const int cause = hgsPmRead(0x10); /* power chip acknowledges on read */
	if (cause < 0) return;
	L->status.volumePresses = L->status.volumePresses + ((unsigned)cause & 0x40u); /* the volume button */
	*if2 = 1u << 6;                  /* only the consumed PM interrupt */
	const unsigned action = hgaPowerAction((unsigned)cause);
#if HOP_AGAIN
	/* powerCooldown: should the visit end while it is down, its release is asked for in the game (homeGuestPowerInterrupt): the chip's interrupt has been. It
	 * was forgotten, and the second of two quick taps led back into the game */
	if ((unsigned)cause & 9u) {
		if (action) powerDown = P->powerCooldown = 0;
		else powerDown = (u16)(f - 1u) | 1u, P->powerCooldown = 60;
	}
#endif
	if (action == 2u) {
#if HOP_AGAIN
		offBegins(P);                              /* the supervisor ends Home for it (sv_main.c hsvHwForce); a hop asks (hopAsksOff); a game that comes back is paused once more (serve) */
		return;
#endif
		P->powerOff = 1;
		/* No further card request or game resume after a hold. */
		for (;;) { homeGuestPowerOff(); swiDelay(64); }
	}
	if (action == 1u) {
		L->keys.seq = L->keys.seq + 1;
		L->keys.powerTaps = L->keys.powerTaps + 1;
		L->a7x.powerFrame = f;
		L->keys.seq = L->keys.seq + 1;
	}
#else
	(void)L;
#endif
}

#if HOP_AGAIN && !defined(B4DS) && !defined(KPR_PART)
/* The hop asks: is POWER held? Then it is off here. come 0: the game that was left is whole on the card, or the card does not answer. 1: the other one's memory
 * is here, but it still waits in its place: the last moment at which nothing is lost. What its own hold left in it is over (this program's part lies in
 * the buffer yet). */
static CALM void hopAsksOff(u32 come) {
	volatile HsvLink* L = (volatile HsvLink*)HSV_LINK_BASE;
	volatile HsvA7Private* P = &L->a7p;
	if (come) {
		u16* its = (u16*)((u32)&offLight - HOP_A7_FROM + HOP_A7_AT);
		if (*its & 0x100u) ((HopRecord*)HOP_REC_AT)->power[0] = *its & 0xFFu;
		*its = 0;
		P->powerOff = 0;
	}
	P->powerPollFrame = 0xFFFFFFFFu;
	powerServe(L);
	if (offLight || (!P->powerArmed && (P->powerGameMode & HSV_LAUNCH_HELD))) offNow();
}
static CALM void hopAnew(void) { extern void rebootConsole(void); hopAsksOff(0); rebootConsole(); }      /* what it calls when it can not go on */
#endif

/* ARM9 waits for the Home exit key to be released before GO. Keep its
 * seqlock sample live during EXITING, after normal SD/ROM serving stops. */
static void waitGoWithKeys(volatile HsvLink* L, u32* samples) {
	u16 last = REG_VCOUNT;
	while (L->a9.phase != HSV_A9_GO) {
		const u16 v = REG_VCOUNT;
		if (v >= 192u && last < 192u) {
			L->keys.seq = L->keys.seq + 1;
			L->keys.held = keySample();
			L->keys.samples = ++*samples;
			L->keys.seq = L->keys.seq + 1;
		}
		last = v;
	}
}

// Called only while the guest has no SD window (before it is given one, or
// after the supervisor has withdrawn it).
// The address, slot and sector map are private. No guest write operation.
// begun: the record as it stands goes into the visit's slot and the slot is
// kept, so that the visit's final write lands on the same one ("visit begun":
// a visit that never comes back still leaves its record on the card).
// Returns whether the record is on the card, read back.
static CALM __attribute__((noinline)) bool traceSave(HgsRecordWork *w, bool begun) {
    HgtStore *t=(HgtStore *)HGT_STORE;
    if (!w->enabled || w->uncertain || !t->next || t->map.magic!=HGS_MAP_MAGIC ||
        t->map.crc!=hgsMapCrc(&t->map) || (homeGuestSaveTimer() & ~HSV_SAVE_LOST)) return false;
    const u32 slot=(t->next-1)&511, sector=t->map.sectors[slot];
    u32 *p=(u32*)HGT_REPORT;
    u32 *old=(u32*)w->check;
    if (!home_sdmmc_read_record(sector,w->check)) goto check;
    if (!hgtValid(old,slot)) { t->next+=!begun; return false; }
    p[0]=HGT_MAGIC; p[1]=slot; p[2]=t->next; t->next+=!begun;
    p[127]=hgtCheck(p);
    if (home_sdmmc_write_record(sector,(const u8*)p) &&
        home_sdmmc_read_record(sector,w->check) && hgsSame((u8*)p,w->check)) return true;
    if (begun) return false; // not read back equal: no answer; the visit's final write and the recorder go on
check:
    t->next=0; // no further recorder IO after an error
    if (!settingsReady(0)) w->uncertain=1;
    return false;
}

/* The DS sound unit remains stopped throughout. The DSP route belongs
 * to Home only after an exact readback. A failed borrow restores immediately. */
static u16 routeRestore(volatile u16 *reg, u16 old, u32 *retried) {
    *reg=old;
    u16 seen=*reg;
    if (seen!=old) {
        ++*retried;
        *reg=old;
        seen=*reg;
    }
    return seen;
}
/* Home's sound route, the second processor's half (dsi/sound/BUILD-BRIEF-home-sound-route.md).
 * The game's 16 channels stay held by the power bit all the while; nothing of the game's own
 * sound words is written. HOME_SOUND_TEST=1 only: two ways to move the DSi sound word from the
 * game's side to Home's side and back, alternating with the visit's number so that one card run
 * can compare them by ear:
 *   even visits (first, third, ...): one write, as before;
 *   odd visits: the mix part stepped 8 -> 0 over 20 ms (7 values between, 45 lines each), and
 *   0 -> 8 the same way on the way back. */
typedef struct HgsRoute { u16 original, stepped; u32 linesOut, linesBack; } HgsRoute;
#if defined(HOME_SOUND_TEST) && HOME_SOUND_TEST
static u32 hgsWaitLines(u32 n) {
    u16 last = REG_VCOUNT;
    for (u32 left = n; left;) { const u16 v = REG_VCOUNT; if (v != last) { last = v; --left; } }
    return n;
}
#define HGS_ROUTE_STEP_LINES 45u   /* 7 waits of 45 lines: 315 lines, 20.0 ms */
#endif
static bool routeOut(volatile u16 *reg, HgsRoute *r) {
#if defined(HOME_SOUND_TEST) && HOME_SOUND_TEST
    if (r->stepped)
        for (u16 m = 8; m-- > 1;) { *reg = (u16)(0x8000u | m); r->linesOut += hgsWaitLines(HGS_ROUTE_STEP_LINES); }
#endif
    *reg = 0x8000;
    return *reg == 0x8000;
}
static u16 routeBack(volatile u16 *reg, HgsRoute *r, u32 *retried) {
#if defined(HOME_SOUND_TEST) && HOME_SOUND_TEST
    if (r->stepped)
        for (u16 m = 1; m < 8; ++m) { *reg = (u16)(0x8000u | m); r->linesBack += hgsWaitLines(HGS_ROUTE_STEP_LINES); }
#endif
    return routeRestore(reg, r->original, retried);
}
static void serve(volatile HsvLink* L, bool storageLocked) {
    HgsRecordWork *work = (HgsRecordWork *)HSV_SETTINGS_WORK_ADDR;
    const HsvSettingsMap *map = (const HsvSettingsMap *)HSV_SETTINGS_MAP_ADDR;
    work->uncertain = 0;
    /* SERVING certifies the frozen CPU/storage ownership needed by capture.
     * Do not put a 2048-byte bitwise CRC on its eight-scanline rendezvous.
     * This internal eligibility flag grants no IO: settingsServe and commit
     * both validate the map before accessing a record. The supervisor checks
     * the CRC separately, after capture, before advertising the capability. */
    work->enabled = storageLocked && map->magic == HGS_MAP_MAGIC;
	volatile HsvA7Private* P = &L->a7p;
	hgs7OracleEnter();
	if (!P->soundFrozen) { /* a late commit: stop it now */
		P->soundcnt = HGS_HOLD_REG;
		HGS_HOLD_REG = HGS_HOLD_OFF(P->soundcnt);
		P->soundFrozen = 1; HOP_CUT();
	}
	const int oldIME = enterCriticalSection();
	u32 samples = 0;
	L->a7.loops = 0;
	P->sdServed = P->sdRefused = P->sdErrors = P->sdSectors = 0;
	for (unsigned i = 0; i < sizeof(struct mmcdevice) / 4; i++) {
		P->sdDevice[i] = ((const u32*)&handleSD)[i];
	}
#if HOME_HOP
	{ volatile HopDriver *d = (volatile HopDriver *)(HSV_LINK_BASE + HOP_DRIVER_AT); d->read = (void *)my_sdmmc_sdcard_readsectors; d->write = (void *)my_sdmmc_sdcard_writesectors; d->device = &handleSD; d->magic = HOP_DRIVER_MAGIC;
	  volatile HopFiles *f = (volatile HopFiles *)(HSV_LINK_BASE + HOP_FILES_AT); f->saveCluster = saveCluster; f->saveBytes = saveSize; f->romCluster = (valueBits & (BIT(26) | BIT(27))) ? 0 : fileCluster; /* BIT(27): its save lies on its own card in the slot, where nobody can say whether it is still the same. BIT(26): it runs from its own card in the slot, and that can be pulled: it never waits */ f->romBytes = *(vu32*)0x027FFE80;
#if HOP_AGAIN && !defined(B4DS) && !defined(KPR_PART)
	  f->anew = (u32)hopAnew; f->held = (u32)hopAsksOff;
#else
	  extern void rebootConsole(void); f->anew = (u32)rebootConsole;
#endif
	  extern u32 patchOffsetCacheFileCluster; f->own = (u32)&patchOffsetCacheFileCluster; f->header = valueBits & BIT(13) ? (u32)NDS_HEADER_SDK5 : (u32)NDS_HEADER; f->power = (u32)writePowerManagement;
	  extern u32 hopSdBudget; f->budget = (u32)&hopSdBudget;
	  extern u32 hopPlayed, hopSavedAt, hopKeys; f->since = hopPlayed - hopSavedAt; f->keys = hopKeys; }
#endif
	P->powerPollFrame = 0xFFFFFFFFu;
#if !HOP_AGAIN
	P->powerOff = 0;
#endif
	P->sdWrites = P->sdWriteSectors = P->sdProtected = P->sdSyncs = P->sdWroteAny = 0;
#if !defined(B4DS) && !defined(KPR_PART)
#if HOP_AGAIN
	const int light = !offLight && (P->pmMode & HSV_PM_ASKED) ? lights(-1) : -1;   /* (nobody is to see the hidden visit, nor the one of a hold) */
#else
	const int light = P->pmMode & HSV_PM_ASKED ? lights(-1) : -1;
#endif
#endif
	P->pmMode = 0;
#ifndef B4DS
	const int originalPmMode = hgsPmRead(0x12);
	if (originalPmMode >= 0) {
		const u8 homePmMode = (u8)originalPmMode | 1u;
		P->pmMode = 0x100u | (u8)originalPmMode;
		if (((u8)originalPmMode == homePmMode || hgsPmWrite(0x12, homePmMode)) &&
		    hgsPmRead(0x12) == homePmMode) P->pmMode |= 0x200u;
	}
#endif
#if HOP_AGAIN
	const u32 again = AGAIN(L);
#endif
#ifdef KPR_PART
	const u32 tapped = L->a7x.powerFrame & 1u;
#endif
	L->a7x.powerFrame = 0;
	L->keys.seq = L->keys.seq + 1;
	L->keys.held = keySample();
	L->keys.homeKeys = L->a7x.homeKeys;
#ifdef KPR_PART
	L->keys.powerTaps = tapped;
#else
	L->keys.powerTaps = 0;
#endif
#if HOP_AGAIN
	L->keys.reserved[0] = again >> 6 & 1u;   /* open the choice */
	powerDown = 0;
#endif
	L->keys.samples = 0;
	L->keys.seq = L->keys.seq + 1;
	L->romAns.served = 0;
	L->romAns.done = L->romReq.seq; /* nothing from before this session is served */
	/* The DS mixer stays held. Only borrow an enabled, idle DSP route
	 * with the expected 32 kHz rate. Never change mute or sample rate. */
	volatile u16 *route = (volatile u16 *)0x04004700;
	/* The access word is read for the record only. Inside a DS-mode game its block is locked and
	 * reads zero on the console (the old test of bit 21 refused every visit there), while the DSi
	 * sound word lies outside that block and stays readable and writable under the lock (console,
	 * Sound Probes 2 to 4). The loader set the access bits before its lock (0x93FFFB06). */
	const u32 access7 = *(volatile u32 *)0x04004008;
	const bool canMix = true;
	const u16 original = *route;
#if defined(HOME_SOUND_TEST) && HOME_SOUND_TEST
	HgsRoute rt = { original, (u16)(L->a9.sessions & 1u), 0, 0 };
#else
	HgsRoute rt = { original, 0, 0, 0 };
#endif
    bool routed = false;
    u16 during=original;
    u32 retries=0;
    const u16 heldWord=HGS_HOLD_REG;
    const bool held=HOME_SOUND_POWER_HOLD && P->soundFrozen && !(heldWord & 1u);
    const bool eligible=held && (original==0x8008 || original==0x800F);
    u32 reason=!canMix ? 1 : !held ? 2 : !eligible ? 3 : 4;
    L->romAns.pad[0]=eligible ? L->a7.seq : 0;
    L->romAns.pad[1]=L->romAns.pad[2]=L->romAns.pad[3]=L->romAns.pad[4]=0;
	L->a7.phase = HSV_A7_SERVING;
	/* after SERVING: the ARM9 may be waiting for it to borrow the ARM7's bank
	 * for the capture (a first sample takes about 1.5 ms) */
	statusServe(L, true);
	bool begunTried = false;
	while (L->a9.phase == HSV_A9_IN_SESSION) {
#ifdef KPR_PART
		keeperCard();
#endif
        /* "visit begun" (the hardware session, home_marks.h): asked for in a9.pad[3] while the
         * game's picture fades; tried once a session; the answer only when the record is on the card */
        if (!begunTried && L->a9.pad[3] && L->a9.pad[3]==L->a7.seq && !L->lent.count) {
            begunTried = true;
            if (traceSave(work, true)) L->romAns.pad[4]=L->a7.seq;
        }
        if (eligible && !L->romAns.pad[2] && L->a9.pad[0] && L->a9.pad[0]==L->a7.seq) {
            if (!(HGS_HOLD_REG & 1u) && *route==original) {
                routed=routeOut(route,&rt);
                during=*route;
                if (!routed) routeBack(route,&rt,&retries);
                reason=routed ? 5 : 6;
            } else reason=7;
            L->romAns.pad[3]=routed;
            L->romAns.pad[2]=L->a7.seq;
        }
        if (L->a9.pad[1]==L->a7.seq && !L->romAns.pad[1] && !L->lent.count) {
            u32 *out=(u32 *)HGT_REPORT;
            out[10]=original; out[11]=during;
            out[12]=routed ? routeBack(route,&rt,&retries) : *route;
            routed=false;
            /* three words no earlier record used: the way taken and its length, the game's
             * master word and the hold word as they stand after the route went back */
            out[124]=0x53520000u | rt.stepped;       /* 'SR', then 0 one write, 1 stepped */
            out[125]=(rt.linesOut & 0xFFFFu) | (rt.linesBack << 16);
            out[126]=(u32)HGS_SOUNDCNT | ((u32)HGS_HOLD_REG << 16);
            out[13]=held; out[14]=P->sdErrors | (u32)(handleSD.clk & 1) << 31; out[15]=P->sdSectors;  /* bit 31: a transfer broke off since the start, and
                                                                         * the card has had its slower clock from then on */
            out[78]=reason; out[79]=retries; out[105]=access7;
            out[112]=P->soundcnt; out[113]=heldWord;
            out[123]=REG_IF; /* the ARM7's own flags at the same point */
			traceSave(work, false);
			L->romAns.pad[1]=L->a7.seq;
		}
		/* a piece of the look at Home's image, lent by the supervisor during a tap (sv_look7.s) */
		{	/* read once: the supervisor takes it back (0) at any moment. pad[1] never changes, and a call just after the 0 does no harm */
			void (*const look)(u32) = (void (*)(u32))L->romReq.pad[0];
			if (look) look(L->romReq.pad[1]);
			void (*const pen)(u32) = (void (*)(u32))L->romReq.pad[2];       /* Home's own reader of the pen, while Home runs */
			if (pen) pen(0);
		}
		powerServe(L);
		sdServe(L);
		powerServe(L);
		romServe(L);
		statusServe(L, false);
		powerServe(L);
		if ((u16)(P->statusFrames - (u16)L->a7x.powerFrame) > 0x7FFFu) L->a7x.powerFrame = (u16)(P->statusFrames - 0x4000u); /* long ago stays long ago when the count goes round */
		u16 held = keySample() | (hgaPowerHeld(L->keys.powerTaps, P->statusFrames,
		                                    (u16)L->a7x.powerFrame) ? HGA_KEY_POWER : 0);
#if HOP_AGAIN
		if ((u16)(P->statusFrames - powerDown) >= HGA_POWER_DOWN_FRAMES) powerDown = 0;
		if (powerDown) held |= HGA_KEY_POWER_DOWN;
#endif
		L->keys.seq = L->keys.seq + 1; /* odd: being written */
		L->keys.held = held;
		L->keys.samples = ++samples;
		L->keys.seq = L->keys.seq + 1; /* even: stable */
		L->a7.loops = L->a7.loops + 1;
#if HOME_TIMER_PHASE
		htpTrack();
#endif
		/* while Home itself runs (it alone has memory lent) a longer rest: one turn reads and writes some fifty words of main memory, and the ARM9 waits
		 * for each of them (Home drew up to a sixth slower for it). A key or a request waits 0.12 ms at most. The tap and the way back keep the short one */
		swiDelay(L->lent.count ? 1024 : 64);
	}
#if HOP_AGAIN
	if (P->powerOff == 2u || (P->powerOff && L->a9.phase == HSV_A9_END)) offNow();      /* the game is in its place, or can not wait; or it is over */
#endif
	if (routed) routeBack(route,&rt,&retries);
	if (L->a9.phase == HSV_A9_END) {
#ifdef KPR_PART
		volatile HsvLinkEndAns *ans = (volatile HsvLinkEndAns *)(KPR_VISIT_LINK + HSV_END_ANS_OFFSET);
#else
		volatile HsvLinkEndAns *ans = (volatile HsvLinkEndAns *)(HSV_LINK_BASE + HSV_END_ANS_OFFSET);
#endif
		const volatile HsvLinkEnd *end = &L->end;
		const HomeGuestSd *sd = (const HomeGuestSd *)HSV_RES_SD;
		const bool barrier = end->seq == L->a9.seq &&
			(end->kind == HGA_EXIT_SWITCH || end->kind == HGA_EXIT_CLOSE) &&
			((const HomeGuestExit *)HSV_RES_EXIT)->code == end->kind &&
			end->record == HSV_RES_EXIT + __builtin_offsetof(HomeGuestExit, launch) &&
			end->holdTop == 0x7FFFu && end->holdBottom == 0x7FFFu && !end->backlightsOff &&
			(end->closed ||    /* closed a while ago, when all of this was so: there is no game to go back to */
			(!(homeGuestSaveTimer() & ~HSV_SAVE_LOST) && !L->lent.count && sd->req.seq == sd->rep.seq &&
			!L->romReq.refill && L->romReq.seq == L->romAns.done && !work->uncertain));
		ans->seq = end->seq;
		ans->barrierLines = REG_VCOUNT;
		ans->keysUpFrames = 0;
#ifdef HOME_SWITCH
		const HomeSwitchRequest *request = (const HomeSwitchRequest *)(HSV_RES_EXIT + __builtin_offsetof(HomeGuestExit, launch));
		const bool other = end->kind == HGA_EXIT_SWITCH && homeGuestSwitchValid(request);
		if (barrier && (end->kind == HGA_EXIT_CLOSE || end->closed || other)) {
			/* The game is released. Its queued IPC words would otherwise
			 * be delivered to the next boot's firmware handshake. Clear
			 * only after acceptance, never on cancel or a refused exit. */
			REG_IPC_FIFO_CR = IPC_FIFO_ENABLE | IPC_FIFO_SEND_CLEAR;
			REG_IPC_FIFO_CR = 0;
            REG_IPC_SYNC = 0;
            REG_IF = 7u << 16;
			ans->barrierStatus = 2u; /* accepted: ARM9 holds white while ARM7 resets */
			homeGuestSwitchTake(other ? request : NULL);
		}
#else
		(void)barrier;
#endif
		ans->barrierStatus = 1u; /* refused: restore the original game */
		while (L->a9.phase == HSV_A9_END) {
			L->keys.seq++;
			L->keys.held = keySample();
			L->keys.samples = ++samples;
			L->keys.seq++;
			powerServe(L);
			swiDelay(64);
		}
	}
	/* EXITING arrives during the ARM9's resume frame, before line 192; GO
	 * follows at the start of its VBlank once a bank of ours that Home
	 * borrowed is back (with none, GO comes with the signal itself). Leave on
	 * the line the request was sent on, in that frame (if it has passed, at
	 * once, never a frame later). */
	P->sdDevice[offsetof(struct mmcdevice, clk) / 4] = handleSD.clk;    /* (a card that wanted it slower keeps it) */
	for (unsigned i = 0; i < sizeof(struct mmcdevice) / 4; i++) {
		((u32*)&handleSD)[i] = P->sdDevice[i];
	}
#if !defined(B4DS) && !defined(KPR_PART)
#if HOP_AGAIN
	if (!P->powerOff)                          /* (else held on the way back into the game: below) */
#endif
	if (light >= 0) lights(light);
#endif
#ifndef B4DS
	if ((P->pmMode & 0x100u) && !(P->pmMode & 1u)) {
		/* Never restart the game with a different PM reset policy. */
		if (!hgsPmWrite(0x12, (u8)P->pmMode) ||
		    hgsPmRead(0x12) != (u8)P->pmMode) {
#if HOP_AGAIN
			offNow();
#else
			P->powerOff = 1;
			for (;;) { homeGuestPowerOff(); swiDelay(64); }
#endif
		}
	}
#endif
#ifdef KPR_PART
	/* the program is held on: its memory comes back first (homekeeper/source7/k7_main.c keeperServe) */
	(void)samples;
	leaveCriticalSection(oldIME);
	return;
#endif
#if HOME_TIMER_PHASE
	if (htpRec()->mode == HSV_TP_MODE_EXACT) {
		/* the timers and the sound unit on their own instants (they need no
		 * GO: nothing of the ARM9's runs on them); the CPU leaves on GO */
		htpResume(P);
		waitGoWithKeys(L, &samples);
	} else
#endif
	{
		waitGoWithKeys(L, &samples);
		/* on that very line, also if it has passed in this frame: a game fills its music's loop in step with the picture, and after a swap the sound went
		 * on up to a fifth of a frame ahead of it (The World Ends with You: every half loop began with an old piece, for good) */
		while (REG_VCOUNT != P->sendLine) {}
		timers7Restore(P, true); /* and the sound unit */
	}
	L->a7.phase = HSV_A7_LEFT;
	const u32 hidden = L->a9.pad[2] & 3u; /* a tap during the hidden visit is answered now that it is over (3: asked for) */
	P->powerPending = hidden && ((hidden & 1) || L->keys.powerTaps);
#if HOP_AGAIN
	if (P->powerOff) P->powerPending = 1;      /* POWER held on the way back into the game: paused once more, and nobody sees it */
	const u32 said = L->a9.pad[2];
	const u32 taps = (u16)L->keys.powerTaps, age = (u16)(P->statusFrames - (u16)L->a7x.powerFrame);   /* (of the tap that ended it) */
	const bool more = taps != said >> 16;
	u32 next = 0;
	if (said & HGA_HW_REPORT_CHOICE) {        /* (after the choice only 18: whoever presses later means it) */
		if (!more && age < 18u) next = (18u - age) | AGAIN_DROP;
	} else if (said & HGA_HW_REPORT_HOME) {
		if (more) next = AGAIN_OPEN, P->powerPending = 1;
		else if (age < HGA_AGAIN_FRAMES) next = HGA_AGAIN_FRAMES - age;
	} else if (taps && more && age < 20u) P->powerPending = 1;   /* left by a key or into the other game, and POWER came while Home was going: it was for this game */
	AGAIN(L) = next;
#endif
	*(vu16*)&P->pending = 0;        /* and hotkeyArmed: the next session needs a new press */
	leaveCriticalSection(oldIME);
	hgs7OracleLeave();
}

#if HOME_TIMER_PHASE
/* ---- One pause point for both CPUs (home_supervisor.h, HsvLinkA7x) ----------
 * The VBlank hook only sends the request and lets the game's ARM7 run on. The
 * ARM9 pauses when it takes the request (ce9, first thing in that interrupt)
 * and asks this side to pause at once; homeGuestIpc() pauses first thing in
 * that IPC interrupt. Before, the ARM7 paused at its request and the ARM9 ran
 * on until its own interrupts were back on (12-65 lines on Super Princess
 * Peach): everything it sent the ARM7 in those lines was waiting for the ARM7
 * the moment it resumed, 13,000+ cycles early. */
#define HGS_SEND_WAIT_FRAMES 120u  /* a request not taken for this long is counted once (and still waits) */
#define HGS_CLOSE_WAIT_FRAMES 300u /* a Power tap not taken for this long: the unmodified console's answer */
#define HGS_PM_POWER_REQUEST HSV_PM_POWER /* HsvA7Private.pmMode bit 16 */

/* The lead's ruling (12 Dec): a Power tap the game's ARM9 has not taken for five seconds, its interrupts
 * off all that time (a game halted on a fatal-error screen, a crashed game), is answered from this side as
 * the unmodified console answers a tap: back to the menu. True from then on; the VBlank hook acts on it as
 * soon as no save and no card read is in flight (cardengine.c). A program that does take interrupts says so at each one
 * (HsvLinkA9x.alive) and is never closed: the tap waits until Home can come. */
bool homeGuestCloseDue(void) {
	volatile HsvLink* L = (volatile HsvLink*)HSV_LINK_BASE;
	if (L->a7.magic != HSV_LINK_MAGIC) return false;
	volatile HsvA7Private* P = &L->a7p;
	return P->pending && (P->pmMode & HGS_PM_POWER_REQUEST) && L->a9.seq != L->a7.seq &&
	       L->a9.phase != HSV_A9_IN_SESSION && L->a7x.waitFrames >= HGS_CLOSE_WAIT_FRAMES
#if defined(HOME_HUD) || defined(KPR_PART)
	       && ((const volatile HsvHud*)(HSV_LINK_BASE + HSV_HUD_OFFSET))->pictures - L->a9x.alive >= HGS_CLOSE_WAIT_FRAMES
#endif
	       ;
}

#if HOME_HOP && defined(HOME_HUD)
#define HGS_AFTER (((const volatile HsvHud*)(HSV_LINK_BASE + HSV_HUD_OFFSET))->rise)   /* a visit is over: IDLE, but for a game that has just come from the card */
#else
#define HGS_AFTER HSV_A7_IDLE
#endif
static bool homeGuestSend(volatile HsvLink* L, volatile HsvA7Private* P, bool edge) {
	if (P->pending) {
		const u32 seq = L->a7.seq;
		if (L->a9.seq != seq) {
			/* not taken yet: the ARM9's interrupts are off, or a card read is
			 * in flight. The stub takes it at the next interrupt it may: a
			 * press is never dropped, however long that is (long waits are
			 * counted in timeouts). */
			const u32 w = L->a7x.waitFrames + 1;
			L->a7x.waitFrames = w;
			if (w == HGS_SEND_WAIT_FRAMES) {
				L->a7.timeouts = L->a7.timeouts + 1;
			}
			return true;
		}
		/* answered: deferred (a card read or a save was in flight) or not
		 * possible at that moment (refused). The press stays: asked again at
		 * the next VBlank, or a quarter of a second after a refusal. */
		if (L->a9.answer == HSV_ANS_REFUSED) {
			if (L->a7.phase == HSV_A7_REQUEST) {      /* read here for the first time (the busy answer did not wait) */
				L->a7.phase = HSV_A7_IDLE;
				P->powerPad = 15;
			}
			if (P->powerPad) {
				P->powerPad = P->powerPad - 1;
				return true;
			}
		}
		L->a7.retries = L->a7.retries + 1;
	} else {
		if (!edge) {
			return false;
		}
		P->pending = 1;
		L->a7.retries = 0;
	}
	/* send: only the link page changes. The ARM9's stub at the BIOS IRQ
	 * pointer (ce9, homeVector) sees REQUEST at the next interrupt the game
	 * takes; no interrupt is raised for it, so nothing depends on which
	 * interrupt sources the game has enabled and no interrupt exists that
	 * the uninterrupted game would not have had. */
	L->a7.quiet = 0;                          /* decided when the ARM7 pauses (a7x.quiet) */
	L->a7.sendLine = REG_VCOUNT;
	L->a7.keysAtSend = keySample();
	L->a7x.waitFrames = 0;
	L->a7.seq = L->a7.seq + 1;
	L->a7.phase = HSV_A7_REQUEST;
	return true;
}

/* First thing in the ARM7's IPC sync interrupt (card_engine_header.s,
 * fifoHandler), before the game's own handler and ce7's card-read check:
 * returns 1 when it was the ARM9 asking this side to pause for the pending
 * request (then neither of them runs: in the uninterrupted game this
 * interrupt does not exist), 0 otherwise. Runs the whole request from here:
 * the pause, the answer, the session, the resume. */
int homeGuestIpc(bool readBusy, int* saveMutex) {
	volatile HsvLink* L = (volatile HsvLink*)HSV_LINK_BASE;
	if (L->a7.magic != HSV_LINK_MAGIC) {
		return 0;
	}
	volatile HsvA7Private* P = &L->a7p;
	const u32 seq = L->a7.seq;
	if (!P->pending || L->a9x.pauseSeq != seq || L->a7x.pausedSeq == seq) {
		return 0;
	}
	/* A live System stack can be immediately below the IRQ stack. Never
	 * put the deep timer, SD and guest calls on top of that live frame. */
	extern int homeGuestIpcOnStack(bool, int*, u32);
	return homeGuestIpcOnStack(readBusy, saveMutex, seq);
}

/* The game is in the middle of a reading of the touch chip: Home's own reader of the pen (header.pen7) may not cut into it, and would find
 * it so for the whole visit. One picture later it is through. A game that never lets go of that bus waits no longer than four. (In a
 * program that owns all of memory this is known already: homekeeper/source7/k7_main.c, programBusy.) */
#ifdef KPR_PART
#define TOUCH_HELD(L) false
#else
#define TOUCH_HELD(L) ((*(vu16*)0x040001C0 & 0x0880) && (L)->a7.retries < 4)
#endif

int homeGuestIpcSession(bool readBusy, int* saveMutex, u32 seq) {
	volatile HsvLink* L = (volatile HsvLink*)HSV_LINK_BASE;
	volatile HsvA7Private* P = &L->a7p;
	const bool locked = !htpNotNow(L) && L->a7.phase == HSV_A7_REQUEST && !readBusy && !TOUCH_HELD(L) && tryLockMutex(saveMutex);
	if (!locked) {
		/* Busy on this side (a card read, a save or a reading of the pen in flight, or timer 0 about
		 * to overflow): the ARM9 defers on this answer, so nothing pauses and
		 * nobody waits. The game's ARM7 goes on at once, every timer untouched
		 * (the pause-and-wait this replaces cost its timers the ARM9's
		 * admission, about a millisecond: a game with an 8 kHz timer interrupt
		 * lost ticks to it). The phase stays REQUEST until the answer is read
		 * at the next VBlank (homeGuestSend), where the request goes out again. */
		L->a7x.quiet = 0;
		L->a7x.pauseLine = REG_VCOUNT;
		L->a7x.pausedSeq = seq;
		return 1;
	}
	pauseGameArm7(L, locked);                 /* the burst first */
	L->a7x.quiet = locked ? 1 : 0;
	L->a7x.pauseLine = P->sendLine;
	L->a7x.pausedSeq = seq;                   /* the supervisor waits for this before it answers */
	htpMeasure(P);
	const u32 ans = waitAnswer(L, seq);
#ifdef KPR_PART
	/* No answer: the ARM9 gave this side up (k9_main.c, A7_SILENT) and cannot take the pause it came to late. This side goes on,
	 * and the request stands: the ARM9 calls again at its next blank. (Taken back, nobody would ask again, and the tap for Home
	 * would end the program five seconds later: homeGuestCloseDue.) Before the timers: from here on a call is a new one. */
	if (ans == HSV_ANS_NONE) L->a7x.pausedSeq = 0;
#endif
	if (ans != HSV_ANS_COMMITTED) {
		timersBackNow(P);
	}
	switch (ans) {
		case HSV_ANS_COMMITTED:
#ifdef KPR_PART
			keeperServe(L, locked); /* homekeeper/source7/k7_main.c */
#else
			serve(L, locked); /* gives the timers back on its way out */
#endif
			break;
		case HSV_ANS_DEFERRED:
			/* pending stays: the next VBlank sends it again */
			break;
		case HSV_ANS_NONE:
			/* the press stays; a commit that comes later is served at a VBlank (the late commit) */
			L->a7.timeouts = L->a7.timeouts + 1;
			break;
		case HSV_ANS_REFUSED:
			/* not possible at this moment (the supervisor's record says why):
			 * the press stays and is asked again a quarter of a second later */
			P->powerPad = 15;
			break;
		default: /* CANCELLED */
			P->pending = 0;
			break;
	}
	if (locked) {
		unlockMutex(saveMutex);
	}
#ifdef KPR_PART
	if (ans == HSV_ANS_NONE) return 1;
#endif
	L->a7.phase = HGS_AFTER;
	return 1;
}
#endif

#if HOME_TIMER_PHASE
#define HTP_NOT_NOW(L) htpNotNow(L)
#else
#define HTP_NOT_NOW(L) false
#endif

/* Returns true when guest Home owns this VBlank's Home logic, so today's
 * in-game-menu gate must not run; false leaves that gate exactly as it was
 * (no supervisor installed, nothing to do, or the supervisor refused). */
#if HOME_HOP && !defined(KPR_PART) && !defined(TWLSDK)
#define HOME_LATE 1
#define LATE ((volatile HopLate*)HOP_LATE_AT)
HOP_ASSERT(HSG_ADDRESS + sizeof(HsvGuard) <= HOP_LATE_AT && HOP_LATE_AT + sizeof(HopLate) <= HSV_HW_VIDEO, "HopLate behind the guard");
/* The guard of one block (home_guard.h hsgSeal, without the CRC; its rows were 0). */
static __attribute__((target("arm"), noinline)) u32 lateSeal(const u32* image, u32* row, u32 fours, u32 sum) {
	__asm__ volatile(
		"1: ldmia %0!, {r4-r7}\n ldmia %1, {r8-r10, r12}\n eor r8, r8, r4\n eor r9, r9, r5\n eor r10, r10, r6\n eor r12, r12, r7\n stmia %1!, {r8-r10, r12}\n"
		"add %3, r4, %3, ror #31\n add %3, r5, %3, ror #31\n add %3, r6, %3, ror #31\n add %3, r7, %3, ror #31\n subs %2, %2, #1\n bne 1b\n"
		: "+r"(image), "+r"(row), "+r"(fours), "+r"(sum) : : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12", "cc", "memory");
	return sum;
}
/* Home after the game (home_hop.h HopLate): one piece more; once somebody waits for it, one after the other as long as the next will be there by line HOP_LATE_LINES of
 * the blank. One the card does not give is asked for again at the next picture. */
static __attribute__((noinline, optimize("Os"))) void homeLate(bool hurry, bool readBusy, int* saveMutex) {
	if (readBusy || !tryLockMutex(saveMutex)) return;
	HsvGuard* g = (HsvGuard*)HSG_ADDRESS;
	for (u32 at; (at = LATE->at) != LATE->end;) {
		const u32 from = hopLine();
		u32 to = at + HOP_LATE_PIECE;
		if (to > LATE->end) to = LATE->end;
		if (my_sdmmc_sdcard_readsectors(LATE->first[at / HOP_LATE_RUN] + at % HOP_LATE_RUN / 512, (to - at + 511) / 512, (u8*)HGA_GUEST_BASE + at)) break;
		for (; at < to; at += HSG_BLOCK_WORDS * 4) {
			const u32 b = at / (HSG_BLOCK_WORDS * 4);
			g->sum[b] = LATE->sum = lateSeal((const u32*)(HGA_GUEST_BASE + at), g->parity[b % HSG_ROWS], hsgWordsOf(LATE->end, b) / 4, LATE->sum);
		}
		LATE->at = to;
		if (!hurry || 2 * hopLine() - from > HOP_LATE_LINES) break;
	}
	const u32 at = LATE->pieceAt;	/* Home's pieces, once it is there itself; a cut file's sums will not do */
	extern u32 hopPlayed, hopReadAt;
	if (LATE->at == LATE->end && at != LATE->pieceEnd && (hopPlayed - hopReadAt >= HOP_LATE_QUIET || (hopPlayed >= HOP_LATE_LONG && !(hopPlayed & 15)))) {
		const u32 left = LATE->pieceEnd - at, bytes = left < HOP_LATE_SMALL ? left : HOP_LATE_SMALL;
		if (!my_sdmmc_sdcard_readsectors(LATE->piece[at / HOP_LATE_RUN] + at % HOP_LATE_RUN / 512, (bytes + 511) / 512, (u8*)HGA_PIECES_BASE + at)) LATE->pieceAt = at + bytes;
	}
	unlockMutex(saveMutex);
}
#endif

bool homeGuestArm7(bool hotkey, bool readBusy, int* saveMutex) {
	volatile HsvLink* L = (volatile HsvLink*)HSV_LINK_BASE;
	if (L->a7.magic != HSV_LINK_MAGIC) {
		return false;
	}
	volatile HsvA7Private* P = &L->a7p;
	ONE_ADDRESS(P);
#if defined(HOME_HUD) || defined(KPR_PART)
	/* the number of the picture, for the watch of the second engine's registers (sv_watch.c): in the blank only */
	volatile HsvHud* hud = (volatile HsvHud*)(HSV_LINK_BASE + HSV_HUD_OFFSET);
	hud->pictures += REG_VCOUNT >= 192;
	soundFrame((HsvHud*)hud);
#endif
#ifdef HOME_LATE
	if (LATE->at != LATE->end && L->a9.phase != HSV_A9_IN_SESSION && !P->pending) {
		if (hotkey && P->hotkeyArmed) P->powerPending = 1;      /* it is kept until Home is there */
		P->hotkeyArmed = !hotkey;
		const bool asked = P->powerPending;
		homeLate(asked, readBusy, saveMutex);
		if (LATE->at != LATE->end) return asked || hotkey;
	} else if (LATE->pieceAt != LATE->pieceEnd && L->a9.phase != HSV_A9_IN_SESSION && !P->pending) homeLate(false, readBusy, saveMutex);
#endif
	/* a press counts only after the hotkey was seen released (so one still
	 * held from before the game, or from the last session, never does) */
	const bool powerEdge = P->powerPending && P->powerAllowed;
#ifdef KPR_PART
	const u32 again = P->powerPending & HSV_POWER_AGAIN;    /* the second of two: the visit begins with it */
#endif
	P->powerPending = 0;
	const bool edge = (hotkey && P->hotkeyArmed) || powerEdge;
	P->hotkeyArmed = !hotkey;
	u32 pm = P->pmMode;
	if (edge) {
		/* the hidden visit's request may have waited long already: this one's wait begins now */
#ifdef KPR_PART
		/* one more while the first is on its way: the visit begins with it (two quick taps in a DSi game led Home) */
		L->a7x.powerFrame = pm >> 16 | again;
#endif
		if (!(pm >> 16)) L->a7x.waitFrames = 0;
		pm |= HSV_PM_ASKED | (u32)powerEdge * HGS_PM_POWER_REQUEST;
	} else if (!P->pending) pm = (u16)pm;
	P->pmMode = pm;

	if (L->a9.phase == HSV_A9_IN_SESSION) {
		/* The ARM9 committed after this side stopped waiting (the late
		 * commit). Serve only as the quiesce rule allows, the save lock taken
		 * and no chunked card read in flight: the session's SD reads (the
		 * guest's, the card cache's refill) must never cut into a card
		 * transfer this VBlank interrupted. Until then the game's ARM7 runs on
		 * to its next VBlank, as it has since the late commit, and the ARM9's
		 * Home waits for this side (keys and SD answers start when it serves). */
		if (readBusy || HTP_NOT_NOW(L) || !tryLockMutex(saveMutex)) {
			L->a7.retries = L->a7.retries + 1;
			return true;
		}
		pauseGameArm7(L, false);
#if HOME_TIMER_PHASE
		htpMeasure(P);
#endif
#ifdef KPR_PART
		keeperServe(L, true);
#else
		serve(L, true);
#endif
		unlockMutex(saveMutex);
		L->a7.phase = HGS_AFTER;
		return true;
	}
#if HOME_TIMER_PHASE
	return homeGuestSend(L, P, edge);
#else
	if (!P->pending) {
		if (!edge) {
			return false;
		}
		P->pending = 1;
		L->a7.retries = 0;
	}

	const bool cancel = L->a7.retries >= HSV_ARM7_MAX_RETRIES;
	const bool locked = !cancel && !readBusy && tryLockMutex(saveMutex);
	const u32 seq = L->a7.seq + 1;
	L->a7.quiet = locked ? 1 : 0;
	L->a7.phase = cancel ? HSV_A7_CANCEL : HSV_A7_REQUEST;
	L->a7.seq = seq;
	/* The game's ARM7 pauses here. The ARM9 is interrupted with the IPC sync
	 * IRQ and the sync value left exactly as it is (ce9 asks the supervisor
	 * first, which knows the request from the link page): no register the
	 * game can read changes. */
	pauseGameArm7(L, locked);
	REG_IPC_SYNC = (REG_IPC_SYNC & 0x4F00) | IPC_SYNC_IRQ_REQUEST;
	const u32 ans = waitAnswer(L, seq);

	bool fallback = false;
	if (ans != HSV_ANS_COMMITTED) {
		timersBackNow(P);
	}
	switch (ans) {
		case HSV_ANS_COMMITTED:
			serve(L, locked); /* gives the timers back on its way out */
			break;
		case HSV_ANS_DEFERRED:
			L->a7.retries = L->a7.retries + 1;
			break;
		case HSV_ANS_NONE:
			L->a7.timeouts = L->a7.timeouts + 1;
			L->a7.retries = L->a7.retries + 1;
			if (cancel) {
				P->pending = 0; /* the ARM9 undoes its feedback when it sees the cancel */
			}
			break;
		case HSV_ANS_CANCELLED:
			P->pending = 0;
			break;
		default: /* HSV_ANS_REFUSED: guest Home cannot run in this session */
			P->pending = 0;
			fallback = true;
			break;
	}
	if (locked) {
		unlockMutex(saveMutex);
	}
	L->a7.phase = HSV_A7_IDLE;
	return !fallback;
#endif
}
#endif
