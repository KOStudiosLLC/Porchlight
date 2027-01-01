/*
 * Guest Home (supervisor v2, HOME_GUEST=1): ce9's two contributions.
 *  - homeGuestCardReadBusy counts card reads that are using the card cache,
 *    so the supervisor can defer lending the cache (the quiesce rule).
 *  - On an IPC sync interrupt that carries a Home request (homeGuestRequested:
 *    the link page, not the sync value, which ce7 leaves as it was), ce9 stops
 *    the game's four timers as its first act and starts them again as its
 *    last (homeGuestTimersFreeze/Restore), and homeGuestHook() hands the
 *    request to the supervisor resident in the Home arena. With no request,
 *    ce9 handles the interrupt exactly as before (today's in-game menu on
 *    value 9).
 * Contract: retail/common/include/home_supervisor.h.
 */
#if defined(HOME_GUEST) && !defined(TWLSDK) && !defined(DLDI)
#include <nds/ndstypes.h>
#include "home_supervisor.h"
#include "home_hud.h"
#include <nds/memory.h>
#ifdef KPR_PART
/* the resident part of a program that owns all of the memory (homekeeper/source9/k9_hook.c):
 * the card engine's words as it handed them over */
extern const HsvCe9Link* kprCe9;
extern u32 kprWanted(u32 back);
extern u32 kprEnter(void);
extern u32 kprItcmPlace(void);
extern void kprStarting(void);
#define homeGuestCardReadBusy (*kprCe9->cardReadBusy)
#define isDma                 (*kprCe9->isDma)
#define sharedAddr            (kprCe9->sharedAddr)
#else
#include <nds/interrupts.h>
#include "cardengine_header_arm9.h"
#include "cardengine.h"

extern cardengineArm9* volatile ce9;
extern bool isDma;
extern u32* cacheDescriptor;
extern int* cacheCounter;
extern u32* cacheAddressTable;
extern vu32* volatile sharedAddr;
extern tNDSHeader* ndsHeader;

#ifdef HOME_PLAY_COUNTS
extern volatile u32 homeGuestPlayCounts[2];   /* cardengine.c */
#endif
#endif

#define HG_TM_L(n) (*(vu16*)(0x04000100 + 4 * (n)))
#define HG_TM_H(n) (*(vu16*)(0x04000102 + 4 * (n)))

/* A Home request is waiting: ce7 set REQUEST (or CANCEL) with a sequence
 * number the supervisor has not answered yet. The ARM7's line of the link page
 * may be stale in the data cache, so it is dropped first (the ARM9 never
 * writes that line). */
__attribute__((target("arm"), noinline)) bool homeGuestRequested(void) {
	volatile HsvLink* L = (volatile HsvLink*)HSV_LINK_BASE;
	__asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" :: "r"((u32)&L->a7 & ~31u) : "memory");
	if (L->a7.magic != HSV_LINK_MAGIC || L->a7.seq == L->a9.seq) {
		return false;
	}
	return L->a7.phase == HSV_A7_REQUEST || L->a7.phase == HSV_A7_CANCEL;
}

/* GBATEK: reading TMxCNT_L gives the counter; the reload is copied into the
 * counter when the start bit goes 0->1, so a restart at F/1024 reads the
 * reload back. The sub-prescaler phase of a running timer cannot be kept. */
void homeGuestTimersFreeze(void) {
	volatile HsvTimers9* T = (volatile HsvTimers9*)(HSV_LINK_BASE + HSV_TIMERS9_OFFSET);
	for (int t = 0; t < 4; t++) {
		const u16 ctl = HG_TM_H(t);
		HG_TM_H(t) = ctl & ~0x0080;
		const u16 cnt = HG_TM_L(t);
		HG_TM_H(t) = 0x0083;
		const u16 rel = HG_TM_L(t);
		HG_TM_H(t) = 0x0003;
		T->counter[t] = cnt;
		T->reload[t] = rel;
		T->control[t] = ctl;
	}
	T->frozen = 1;
}

/* Cascade targets before their sources; each counter goes back through the
 * same 0->1 edge, then its control (running or not), then its reload. */
void homeGuestTimersRestore(void) {
	volatile HsvTimers9* T = (volatile HsvTimers9*)(HSV_LINK_BASE + HSV_TIMERS9_OFFSET);
	if (!T->frozen) {
		return;
	}
	for (int t = 3; t >= 0; t--) {
		HG_TM_H(t) = 0;
		HG_TM_L(t) = T->counter[t];
		HG_TM_H(t) = 0x0083;
		HG_TM_H(t) = T->control[t];
		HG_TM_L(t) = T->reload[t];
	}
	T->frozen = 0;
}

bool homeGuestHook(void);

#if HOME_TIMER_PHASE
/* One pause point for both CPUs (home_supervisor.h, HsvLinkA9x). Called first
 * thing in the IPC sync interrupt (card_engine_header.s, ipcSyncHandler),
 * before the game's own handler: returns 1 when it was a guest-Home request
 * this side took whole (then neither the game's handler nor ce9's own IPC
 * work runs: in the uninterrupted game this interrupt does not exist), 0 to
 * let the interrupt go the usual way (not a request; a cancel; or a card read
 * in flight, which the supervisor defers from there as before). */
#ifndef KPR_PART
extern vu32* volatile sharedAddr;
#endif
#define HG_NDMA_CNT(n) (*(vu32*)(0x0400411C + 0x1C * (n)))
#define HG_IPC_SYNC    (*(vu16*)0x04000180)

static bool homeGuestQuiet9(void) {
	if (homeGuestCardReadBusy != 0 || isDma) {
		return false;
	}
	if ((HG_NDMA_CNT(0) & 0x80000000) || (HG_NDMA_CNT(1) & 0x80000000)) {
		return false;
	}
	return sharedAddr[4] != 0x39414D44; /* 'DMA9': the ARM7's card DMA answer is for the usual path */
}

__attribute__((target("arm"), noinline)) static void homeGuestLineDrop(const volatile void* p) {
	__asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" :: "r"((u32)p & ~31u) : "memory");
}

__attribute__((target("arm"), noinline)) static void homeGuestLineWriteBack(volatile void* p) {
	__asm__ volatile ("mcr p15, 0, %0, c7, c10, 1\n\tmcr p15, 0, %1, c7, c10, 4" :: "r"((u32)p & ~31u), "r"(0) : "memory");
}

/* ---- The ARM9 timers' exact phase (home_supervisor.h, HsvTimerPhase9) ------
 * At the pause only a stopwatch starts (TM2 at F/1 + TM3 counting its
 * overflows, two timers the game has stopped): that write is the ARM9's pause
 * instant. The game's running timers run on; the supervisor measures their
 * state at that instant before the guest runs, stops them, and starts each
 * one again N frames later on the same phase (sv_main.c). The measure and the
 * timed start edges run from an ITCM copy, so ITCM must be at 0 (as the game
 * set it up). Anything else: the old stop/start (homeGuestTimersFreeze). */
#define HG_IF (*(vu32*)0x04000214)

static volatile HsvTimerPhase9* htp9Rec(void) {
	return (volatile HsvTimerPhase9*)(HSV_LINK_BASE + HSV_TIMER_PHASE9_OFFSET);
}

__attribute__((target("arm"), noinline)) static u32 htp9ItcmAtZero(void) {
	u32 c1, itcm;
	__asm__ volatile ("mrc p15, 0, %0, c1, c0, 0\n\tmrc p15, 0, %1, c9, c1, 1" : "=r"(c1), "=r"(itcm));
	/* enabled, base 0, mirrored up to 32 MiB (size field 512 << n, n >= 16):
	 * the supervisor runs its timed code at 0x01FFFC00, inside the game's own
	 * ITCM region (sv_main.c, H9_ITCM) */
	return (c1 & (1u << 18)) && (itcm & 0xFFFFF000u) == 0 && ((itcm >> 1) & 0x1F) >= 16;
}

static void htp9Borrow(volatile HsvTimerPhase9* H, u32 t) {
	H->gameCtl[t] = HG_TM_H(t);
	H->gameCnt[t] = HG_TM_L(t);
	HG_TM_H(t) = 0x0083;
	H->gameRel[t] = HG_TM_L(t);
	HG_TM_H(t) = 0;
	HG_TM_L(t) = 0;
}

static void htp9GiveBack(volatile HsvTimerPhase9* H, u32 t) {
	HG_TM_H(t) = 0;
	HG_TM_L(t) = H->gameCnt[t];
	HG_TM_H(t) = 0x0083;
	HG_TM_H(t) = H->gameCtl[t];
	HG_TM_L(t) = H->gameRel[t];
}

/* The pause instant: TM2 started at F/1 from 0 as the first thing a request
 * does (only the request check before it), IF read at once. Its game state
 * (control, counter, reload) goes to the record after the ARM7 has been
 * told, and so does everything else: the game's IRQ path is part of the
 * pause's cost (sv_main.c resumes the timers on their phase, but the CPU
 * only after this path and its way back). false: the old stop/start. */
typedef struct { u16 ctl2, ctl3, cnt2, rel2; u32 ifb; } Htp9Start;

static bool htp9Start(Htp9Start* st) {
	const u16 c2 = HG_TM_H(2), c3 = HG_TM_H(3);
#ifdef KPR_PART                         /* a map of the program's that allows the timed code nowhere: as without that memory */
	if (((c2 | c3) & 0x80) || !htp9ItcmAtZero() || !kprItcmPlace()) {
#else
	if (((c2 | c3) & 0x80) || !htp9ItcmAtZero()) {
#endif
		return false;                              /* TM2/TM3 carry the stopwatch until the measure */
	}
	st->ctl2 = c2;
	st->ctl3 = c3;
	st->cnt2 = HG_TM_L(2);
	HG_TM_H(2) = 0x0083;
	st->rel2 = HG_TM_L(2);
	HG_TM_H(2) = 0;
	HG_TM_L(2) = 0;
	HG_TM_H(2) = 0x0080;                           /* the pause instant */
	st->ifb = HG_IF;
	return true;
}

/* A request that cannot be exact after all (htp9Pause): TM2 back. */
static void htp9Undo(const Htp9Start* st) {
	HG_TM_H(2) = 0;
	HG_TM_L(2) = st->cnt2;
	HG_TM_H(2) = 0x0083;
	HG_TM_H(2) = st->ctl2;
	HG_TM_L(2) = st->rel2;
}

/* After the ARM7 has been told: the high half, the records. false (TM2 given
 * back) when a running count-up timer rules the exact resume out. */
static bool htp9Pause(const Htp9Start* st) {
	volatile HsvTimerPhase9* H = htp9Rec();
	u16 cnt[4];
	for (int t = 0; t < 4; t++) {
		cnt[t] = HG_TM_L(t);
	}
	u16 ctl[4];
	ctl[0] = HG_TM_H(0);
	ctl[1] = HG_TM_H(1);
	ctl[2] = st->ctl2;
	ctl[3] = st->ctl3;
	H->magic = HSV_TIMER_PHASE9_MAGIC;
	H->requests = H->requests + 1;
	if ((ctl[0] & 0x84) == 0x84 || (ctl[1] & 0x84) == 0x84) {
		htp9Undo(st);
		H->mode = HSV_TP_MODE_LEGACY;
		H->why = HSV_TP_WHY_CASCADE;
		H->state = HSV_TP9_NONE;
		H->legacy = H->legacy + 1;
		return false;
	}
	htp9Borrow(H, 3);
	HG_TM_H(3) = 0x0084;                            /* the high half: counts TM2's overflows */
	H->gameCtl[2] = st->ctl2;
	H->gameCnt[2] = st->cnt2;
	H->gameRel[2] = st->rel2;
	H->ifAtBurst = st->ifb;
	for (int t = 0; t < 4; t++) {
		H->ctl[t] = ctl[t];
		H->cntAtBurst[t] = cnt[t];
	}
	H->running = ((ctl[0] >> 7) & 1) | (((ctl[1] >> 7) & 1) << 1);
	H->mode = HSV_TP_MODE_EXACT;
	H->why = 0;
	H->state = HSV_TP9_PAUSED;
	return true;
}

static void htp9Legacy(u32 why) {
	volatile HsvTimerPhase9* H = htp9Rec();
	H->magic = HSV_TIMER_PHASE9_MAGIC;
	H->requests = H->requests + 1;
	H->mode = HSV_TP_MODE_LEGACY;
	H->why = why;
	H->state = HSV_TP9_NONE;
	H->legacy = H->legacy + 1;
}

/* After the supervisor: a request that did not become a session left the
 * running timers running; only the stopwatch goes back. A session resumed
 * them itself. */
static void htp9After(void) {
	volatile HsvTimerPhase9* H = htp9Rec();
	if (H->state == HSV_TP9_PAUSED) {
		htp9GiveBack(H, 2);
		htp9GiveBack(H, 3);
		H->state = HSV_TP9_NONE;
	}
}

/* ---- The universal entry (card_engine_header.s, homeVector) -----------------
 * The BIOS leaves every ARM9 interrupt through the pointer at the top of DTCM
 * (base from CP15, always + 0x3FFC). Called on every card read, which every
 * game makes after it has set its own handler: the pointer becomes the stub
 * and the game's handler is kept for it to chain to. If the game sets its
 * handler again, the next card read takes the pointer back. Nothing here
 * depends on which library the game was built with. */
extern u32 homeVectorGame;
extern void homeVector(void);

__attribute__((noinline)) static void homeVectorInstall(volatile u32* vec, u32 ours) {
	const u32 now = *vec;
	if (now < 0x01000000u || now >= 0x03000000u) {
		return;                                        /* no handler of the game's yet */
	}
	if (((volatile HsvLink*)HSV_LINK_BASE)->a7.magic != HSV_LINK_MAGIC) {
		return;                                        /* a game without Home: the link page is the game's own data */
	}
	homeVectorGame = now;
	*vec = ours;
}

/* The same at another moment than a read of the card: a program that never reads one, a game on a real card, the resident part. */
__attribute__((target("arm"), noinline)) void homeVectorTake(void) {
	u32 c1, dt;
	__asm__ volatile ("mrc p15, 0, %0, c1, c0, 0\n\tmrc p15, 0, %1, c9, c1, 0" : "=r"(c1), "=r"(dt));
	const u32 need = (1u << 16) | (1u << 13);          /* DTCM on, the BIOS's vectors in use */
	volatile u32* vec = (volatile u32*)((dt >> 12 << 12) + 0x3FFCu);
	if ((c1 & need) == need && *vec != (u32)homeVector) homeVectorInstall(vec, (u32)homeVector);
}

#ifndef KPR_PART
/* The write watch (home_supervisor.h, HsvImageHeader.watch), looked after at the card reads: once in 32 lines of the screen, two
 * milliseconds, or at each 16th (a game may read once a picture, always at the same line). Some games read a few bytes at a time, hundreds of times in a picture (452), and a look at each made them load slower. */
__attribute__((noinline)) void homeWatchLook(bool anew) {
	extern u32 homeWatchEntry[2];                      /* exceptionHandler.s */
	const HsvImageHeader* h = (const HsvImageHeader*)HSV_BASE;
	if (((volatile HsvLink*)HSV_LINK_BASE)->a7.magic == HSV_LINK_MAGIC && h->read) ((void (*)(u32, u32*))h->read)(ce9->valueBits | (anew ? HSV_WATCH_ANEW : 0), homeWatchEntry);
}

/* What is done before each read of the card, in one piece and without constants of its own (they are in S, cardengine.h): as five
 * functions it took nine lines of the data cache. In 311, which reads 356 pieces in a picture, five lines then fought for the four
 * places of one set, and its unpacking no longer fitted the picture. */
extern void initialize(void);
extern void setExceptionHandler2(void);
__attribute__((target("arm"), noinline, aligned(32))) void homeReadStart(ReadState* S, u32 bits) {
	#ifndef GSDD
	if (!USUAL(S->ready)) initialize();
	#endif
	u32 c1, dt;                                        /* the BIOS's interrupt pointer (homeVectorInstall) */
	__asm__ volatile ("mrc p15, 0, %0, c1, c0, 0\n\tmrc p15, 0, %1, c9, c1, 0" : "=r"(c1), "=r"(dt));
	const u32 need = (1u << 16) | (1u << 13);          /* DTCM on, the BIOS's vectors in use */
	if (USUAL((c1 & need) == need)) {
		volatile u32* vec = (volatile u32*)((dt >> 12 << 12) + 0x3FFCu);
		if (!USUAL(*vec == S->vector)) homeVectorInstall(vec, S->vector);
	}
	#ifndef GSDD
	if (!(bits & BIT(5))) {                            /* isSdk5. Required for proper access to the extra DSi RAM (mpuConfig.arm.c, debugRamMpuFix); */
		u32 now, all = S->rights;                      /* region 2 or 3 stays readable only while the write watch has it */
		__asm__ volatile ("mrc p15, 0, %0, c5, c0, 2" : "=r"(now));
		if ((now & 0xF00) == 0x600) all ^= 0x700;
		if ((now & 0xF000) == 0x6000) all ^= 0x7000;
		__asm__ volatile ("mcr p15, 0, %0, c5, c0, 2" :: "r"(all));
	}
	#endif
	const bool anew = !S->set;
	if (!USUAL(!anew)) {
		if (bits & BIT(4)) setExceptionHandler2();     /* enableExceptionHandler */
		S->set = true;
	}
	const u32 line = *(vu16*)0x04000006 >> 5, since = S->looked + 16;      /* looked: at which 32 lines; and in the upper half how many reads ago */
	if (USUAL((since & 15) == line && since < 256 && !anew)) {
		S->looked = since;
	} else {
		S->looked = line;
		homeWatchLook(anew);
	}
	#ifndef GSDD
	if (S->hooked && !USUAL(REG_IE & IRQ_IPC_SYNC)) {
		REG_IE |= IRQ_IPC_SYNC;
	}
	#endif
}
#endif

#ifdef KPR_PART
/* The first processor comes first at the main memory (04000204 bit 15 off), from the call to the other side until the program goes on. The loader and most
 * programs give it to the second, whose part of Home runs in that memory here and asks there again and again whether this side has answered (in a DS-mode
 * game that code lies in its own memory). This side then got nothing any more from the first line on that its cache did not have: every program stood still
 * for good at the first tap (seen on a console; no emulator knows of it). Called again while the request stands: the program may have written the word. */
#define HG_EXMEMCNT    (*(vu16*)0x04000204)
#define HG_ARM7_FIRST  0x8000
static bool memoryTaken;
static void memoryTake(void) {
	const u16 now = HG_EXMEMCNT;
	if (!(now & HG_ARM7_FIRST)) return;
	HG_EXMEMCNT = now & ~HG_ARM7_FIRST;
	memoryTaken = true;
}
static void memoryBack(void) {
	if (memoryTaken) HG_EXMEMCNT |= HG_ARM7_FIRST;
	memoryTaken = false;
}
#else
#define memoryTake() ((void)0)
#define memoryBack() ((void)0)
#endif

#define HG_VCOUNT (*(vu16*)0x04000006)
#define HG_ANY_LINE_FRAMES 8u   /* a request that found no interrupt in a VBlank for this long is taken on any line */

/* Called by the stub for an interrupt that finds a request waiting. Nothing
 * is refused or dropped here: whatever is not possible at this interrupt (a
 * card read in flight, a display line) leaves the request waiting for the
 * next one. bios: what the BIOS put on the stack (r0-r3, r12, and lr, which
 * says where the game was). Returns 1 when the supervisor answered it. */
int homeGuestIpcPre9(const u32* bios) {
#ifdef KPR_PART
	kprStarting();                                         /* (does not come back when the console's own menu starts a program) */
	if (kprLinesSeen()) {
		return 0;                                      /* line effects are being noted (home_lines.h): the program's interrupt is to come in time */
	}
#endif
#ifdef HOME_HUD
	/* Asked first: a request that comes while the pill is being put in waits for the next interrupt, or Home would open with it still in the game. */
	const bool requested = homeGuestRequested(), shown = HG_VCOUNT < 192;      /* (it takes a few lines: one that begins on the last of the picture ends in the blank) */
	((void (*)(void))((const HsvImageHeader*)HSV_BASE)->hud)();   /* the level pill over the game (home_hud.h) */
	if (!requested) {
#else
	if (!homeGuestRequested()) {
#endif
		return 0;
	}
	volatile HsvLink* L = (volatile HsvLink*)HSV_LINK_BASE;
	if (L->a7.phase != HSV_A7_REQUEST) {
		return 0;
	}
#if defined(HOME_HUD) || defined(KPR_PART)
	/* The program takes interrupts, so it lives: no tap closes it, however long Home has to wait (homeGuestCloseDue). */
	const volatile HsvHud* const count = (const volatile HsvHud*)(HSV_LINK_BASE + HSV_HUD_OFFSET);
	homeGuestLineDrop(count);
	L->a9x.alive = count->pictures;
	homeGuestLineWriteBack(&L->a9x);
#endif
#ifdef KPR_PART
	/* The other side was asked for this request already and could not stop at once (kprEnter): its own interrupt may have been
	 * waiting for something of the program's here, so the program goes on until that side stands. Then it is taken anywhere. */
	const bool asked = L->a9x.pauseSeq == L->a7.seq;
	if (asked) {
		homeGuestLineDrop(&L->a7x);
		if (L->a7x.pausedSeq != L->a7.seq) {
			/* called again only when it could be taken now: that side stands for two pictures each time, and a card read would wait with it */
			if (HG_VCOUNT >= 192 && homeGuestQuiet9()) {
				memoryTake();
				HG_IPC_SYNC = (HG_IPC_SYNC & 0x4F00) | 0x2000;
			}
			return 0;
		}
	} else
#endif
#ifdef HOME_HUD
	if (shown || HG_VCOUNT < 192) {
#else
	if (HG_VCOUNT < 192) {
#endif
		/* the pause point the supervisor knows best is a VBlank; a game that
		 * takes no interrupt there still gets its Home */
		homeGuestLineDrop(&L->a7x);                    /* ARM7-written */
		if (L->a7x.waitFrames < HG_ANY_LINE_FRAMES) {
			return 0;
		}
	}
	if (!homeGuestQuiet9()) {
		return 0;                                      /* a card read in flight: the next interrupt */
	}
#ifdef KPR_PART
	const bool wanted = kprWanted(bios[5]);
	/* (line effects: one more picture is played and noted, home_lines.h; not where the other side stands already) */
	if (!asked && (!wanted || !kprLinesReady(L->a7.seq))) {
		return 0;
	}
#elif defined(HOME_PREPARE)
	if (!((u32 (*)(u32))((const HsvImageHeader*)HSV_BASE)->wanted)(bios[5])) {
		return 0;                                      /* the hidden visit waits for its moment: nothing is stopped */
	}
#endif
	Htp9Start st;
	bool exact = htp9Start(&st);
	if (!exact) {
		homeGuestTimersFreeze();
	}
	/* the ARM7 pauses at once (homeGuestService.c, homeGuestIpc) */
	const u32 seq = L->a7.seq;
	L->a9x.pauseSeq = seq;
	homeGuestLineWriteBack(&L->a9x);
	memoryTake();
	HG_IPC_SYNC = (HG_IPC_SYNC & 0x4F00) | 0x2000;
	if (exact) {
		exact = htp9Pause(&st);
		if (!exact) {
			homeGuestTimersFreeze();
		}
	} else {
		htp9Legacy(HSV_TP_WHY_NO_FREE);
	}
	const bool handled = homeGuestHook();
	if (handled) memoryBack();                         /* (declined: the request stands, and the other side may be about to wait for this one) */
	if (exact) {
		htp9After();
	}
	homeGuestTimersRestore();                          /* the frozen ones; and after a change of games every game's (sv_main.c, H->mode) */
	return handled ? 1 : 0; /* declined: the usual path (today's in-game menu) as before */
}
#endif

#ifdef KPR_PART
bool homeGuestHook(void) {
	return kprEnter() != HSV_RET_DECLINED;                 /* on the keeper's stack already (homeVector) */
}
#else
bool homeGuestHook(void) {
	const HsvImageHeader* h = (const HsvImageHeader*)HSV_BASE;
	if (h->magic != HSV_IMAGE_MAGIC || h->version != HSV_IMAGE_VERSION) {
		return false;
	}
	/* in the link page (Home arena): ce9's own data and the game's stack must
	 * be exactly as they were when Home opened (the Stage 1 oracle checks
	 * them); the supervisor reads it only until it returns */
	HsvCe9Link* link = (HsvCe9Link*)(HSV_LINK_BASE + HSV_CE9_LINK_OFFSET);
	link->version = HSV_CE9_LINK_VERSION;
	link->cardReadBusy = &homeGuestCardReadBusy;
	link->isDma = (volatile uint8_t*)&isDma;
	link->cacheDescriptor = cacheDescriptor;
	link->cacheCounter = (int32_t*)cacheCounter;
	link->cacheAddressTable = cacheAddressTable;
	link->cacheSlots = ce9->cacheSlots;
	link->cacheSlotsLive = (volatile uint16_t*)&ce9->cacheSlots;
#ifdef HOME_PLAY_COUNTS
	link->playCounts = homeGuestPlayCounts;
#else
	link->playCounts = 0;
#endif
	link->cacheBlockSize = ce9->cacheBlockSize;
	link->sharedAddr = sharedAddr;
	link->ndsHeader = (const volatile uint8_t*)ndsHeader;
	/* ce9 fills its cache from the overlays file for the sectors in this
	 * range (cardReadDmaNormal's rule; both ends are cache-block multiples):
	 * the card cache's refill at a Home exit reads the same */
	const bool overlaysCached = (ce9->valueBits & BIT(6)) != 0;
	link->overlaysStart = overlaysCached ? ce9->overlaysSrcAlign : 0;
	link->overlaysSize = overlaysCached ? ce9->overlaysSizeAlign : 0;
	u32 (*enter)(const HsvCe9Link*) = (u32 (*)(const HsvCe9Link*))h->enter;
	return enter(link) != HSV_RET_DECLINED;
}
#endif

#elif defined(HOME_KEEPER) && defined(TWLSDK) && !defined(DLDI)
/* The card engine of a DSi-mode game and the keeper (home_keeper.h): at each card read the keeper is told where this
 * engine's words are, and takes the BIOS's interrupt pointer (homeVectorInstall above says why at a card read). */
#include <nds/ndstypes.h>
#include <nds/memory.h>
#include "home_supervisor.h"
#include "home_keeper.h"
#include "cardengine_header_arm9.h"
#include "cardengine.h"

extern cardengineArm9* volatile ce9;
extern bool isDma;
extern vu32* volatile sharedAddr;
extern tNDSHeader* ndsHeader;

/* irq: what the program switches on at this moment (at a card read it has long started) */
void homeVectorInstall(u32 irq) {
	const volatile KprHeader* k = (const volatile KprHeader*)KPR_A9_BASE;
	if (k->magic != KPR_MAGIC9) {
		return;
	}
	static HsvCe9Link link;
	if (!link.version) {
		link.cardReadBusy = &homeGuestCardReadBusy;
		link.isDma = (volatile uint8_t*)&isDma;
		link.cacheSlots = ce9->cacheSlots;
		link.cacheSlotsLive = (volatile uint16_t*)&ce9->cacheSlots;
		link.cacheBlockSize = ce9->cacheBlockSize;
		link.sharedAddr = sharedAddr;
		link.ndsHeader = (const volatile uint8_t*)ndsHeader;
		link.version = HSV_CE9_LINK_VERSION;
	}
	((void (*)(const HsvCe9Link*, u32))k->install)(&link, irq);
}
#endif
