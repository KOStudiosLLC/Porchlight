/*
 * home_supervisor.h - supervisor v2 ("guest Home"), loader-internal contract.
 *
 * Shared by the four parts of the loader that take part in a guest Home
 * session. Built only with HOME_GUEST=1; nothing here exists in a default
 * build, where today's resident Home (supervisor v1) runs unchanged.
 *   - the bootloader (bootloaderi ARM7) installs the supervisor and a guest
 *     image into the Home arena at game boot and captures the launcher values;
 *   - ce9 (cardenginei ARM9) counts card reads in flight and, on an IPC sync
 *     interrupt that carries a Home request (the link page says so; the sync
 *     value is left as it was), stops the game's four ARM9 timers first
 *     thing, calls the supervisor's entry and starts the timers last thing;
 *   - ce7 (cardenginei ARM7) requests Home from its VBlank hook (the game's
 *     ARM7 timers and, for a quiet request, the sound unit stop at that
 *     instant) and runs the key service while a session is open;
 *   - the supervisor image (retail/homesupervisor), resident at
 *     HGA_SUPERVISOR_BASE, does the quiesce check, the cache lending, the CPU
 *     and display handoff, and calls the guest (homeGuestAbi.h).
 *
 * All ARM7<->ARM9 fields live in main RAM. The ARM7 has no cache; the ARM9
 * reads ARM7-written lines after invalidating them and cleans its own lines
 * after writing, so each 32-byte line below has exactly one writer.
 */
#ifndef HOME_SUPERVISOR_H
#define HOME_SUPERVISOR_H

#include <stddef.h>
#include <stdint.h>
#include "homeGuestAbi.h"
#include "home_supervisor_asm.h"
#include "home_protection.h"
#include "home_guard.h"

/* ---- Supervisor image (HGA_SUPERVISOR_BASE, 192 KiB) ---------------------- */
#define HSV_BASE            HGA_SUPERVISOR_BASE                /* 0x02AD0000: image header, then code */
#define HSV_IMAGE_MAX       0x00018000u                        /* code + rodata + data <= 96 KiB */
#if defined(KPR_PART) || defined(HSV_KEPT)   /* compiled for the resident part itself, or for a visit inside its hold (homekeeper/) */
#include "home_keeper.h"
#endif
#ifdef KPR_PART
#define HSV_LINK_BASE       KPR_LINK                           /* it stays while the arena is the program's (home_keeper.h) */
#else
#define HSV_LINK_BASE       (HGA_SUPERVISOR_BASE + 0x18000u)   /* 0x02AE8000: link page (4 KiB) */
#endif
#define HSV_BSS_BASE        (HGA_SUPERVISOR_BASE + 0x19000u)   /* 0x02AE9000: supervisor BSS + stack */
#define HSV_BSS_END         HGA_ARENA_END                      /* 0x02B00000 */

#define HSV_IMAGE_MAGIC     0x32565348u /* 'HSV2' */
#define HSV_IMAGE_VERSION   1u

/* First bytes of the supervisor image (retail/homesupervisor, sv_start.s). */
typedef struct HsvImageHeader {
    uint32_t magic;          /* HSV_IMAGE_MAGIC */
    uint32_t version;        /* HSV_IMAGE_VERSION */
    uint32_t imageBytes;     /* loadable bytes from HSV_BASE */
    uint32_t enter;          /* uint32_t hsvEnter(const HsvCe9Link *) : ARM */
    uint32_t oracleEntry;    /* first instruction of hsvEnter (breakpoint for the state oracle) */
    uint32_t oracleExit;     /* hsvEnter's final return instruction (breakpoint) */
    uint32_t bssStart;       /* zeroed by the bootloader at install */
    uint32_t bssEnd;
    uint32_t wanted;         /* uint32_t hsvWanted(uint32_t back) : ARM. May a waiting request be taken at this interrupt (back: the
                                interrupted program's return address, the BIOS's lr)? Asked
                                by ce9 before it stops anything (the hidden visit waits for its moment) */
    uint32_t seal;           /* uint32_t hsvSeal(void) : ARM. At install, on the loader's own ARM9 program: the CRC-32
                                of the guest's image, and its guard (home_guard.h) */
    uint32_t hud;            /* void hsvHudEntry(void) : ARM. The level pill over the game (HOME_HUD, home_hud.h): called by ce9
                                at each interrupt while HsvLinkA7.phase is REQUEST */
    uint32_t hud7;           /* void hsvHud7(int (*pmRead)(uint8_t), unsigned cause) : Thumb (bx), for the ARM7. What the power chip said, with each reading of ce7's: a press of the volume button, the power button going down, or nothing */
    uint32_t watch;          /* void hsvWatch(uint32_t valueBits, uint32_t entry[2]) : ARM or Thumb (bx/blx). The note of the game's writes to the second engine's write-only
                                words (sv_watch.h): called by ce9 at each card read. 0: switched off (HOME_TOP_PICTURE=0) or not there */
    uint32_t watchAbort;     /* its handler (for the tools) */
    uint32_t top;            /* const HsvTop * (sv_watch.h) */
    uint32_t lines;          /* const HsvLines * (sv_lines.h): line effects the game makes itself, for the watch */
    uint32_t read;           /* void hsvRead(uint32_t valueBits, uint32_t entry[2]) : ARM. Called by ce9 at the card reads: a press that waits is let in before the read,
                                then .watch, if there is one */
} HsvImageHeader;
#define HSV_WATCH_DSI_BIOS 0x800u            /* cardengineArm9.valueBits, dsiBios: the exception pointer is at 0x02FFFD9C, else 0x027FFD9C */
#define HSV_WATCH_ANEW     0x80000000u       /* (no bit of valueBits) the first card read of a program the loader has just started or, on its own wish, started again */
#define HSV_WATCH_SDK5     0x20u             /* " isSdk5: that library looks at 0x02FFFD9C in any case and then writes both */

/* hsvEnter results, read by ce9's case-9 hook. */
#define HSV_RET_DECLINED    0u  /* not a guest-Home request: run today's in-game menu path */
#define HSV_RET_RESET       2u  /* reserved for lane A; not emitted until reset is verified */
#define HSV_RET_HANDLED     1u  /* the supervisor handled this IPC (session ran, deferred, refused or cancelled) */

/* ---- What ce9 hands the supervisor on every call ------------------------- */
#define HSV_CE9_LINK_VERSION 4u
typedef struct HsvCe9Link {
    uint32_t version;                    /* HSV_CE9_LINK_VERSION */
    volatile int32_t *cardReadBusy;      /* > 0 while cardRead is inside cardReadNormal (slots in use) */
    volatile uint8_t *isDma;             /* ce9 'isDma': an asynchronous card read is in flight */
    uint32_t *cacheDescriptor;           /* ce9's current tables (the laterSdk choice is already made) */
    int32_t *cacheCounter;
    uint32_t *cacheAddressTable;
    uint32_t cacheSlots;
    uint32_t cacheBlockSize;
    volatile uint32_t *sharedAddr;       /* ce9's card-engine shared words (read only here) */
    const volatile uint8_t *ndsHeader;   /* the game's NDS header copy (0x027FFE00, or 0x02FFFE00 for SDK5) */
    uint32_t overlaysStart;              /* ce9 fills its cache from the overlays file for the sectors in [start, */
    uint32_t overlaysSize;               /* start + size) (size 0: none): the card cache's refill reads the same */
    volatile uint16_t *cacheSlotsLive;   /* 3: ce9's own count of slots (cacheSlots above is its value at this request):
                                            the supervisor lowers it when a kept guest's memory leaves the store */
    volatile uint32_t *playCounts;       /* 4: two words ce9 counts in play (HOME_PLAY_COUNTS=1; else 0): the card reads
                                            that were not in the store, and the longest of them in screen lines. The
                                            supervisor reads them into the visit's record and sets them to 0 */
    uint32_t stands;                     /* never ce9's: HSV_STANDS when the wait's scene calls, before the game (waitscene/source/
                                            stands.h); the supervisor clears it. HSV_STANDS_NO: the scene will not */
} HsvCe9Link;
#define HSV_STANDS    0x4E415453u        /* "STAN" */
#define HSV_STANDS_NO 0x4F4E5453u

/* ---- The link page (HSV_LINK_BASE) ---------------------------------------- */
#define HSV_LINK_MAGIC      0x4B4E4C48u /* 'HLNK', written by the bootloader at install */

/* ARM7 -> ARM9 (written by ce7 only). */
typedef struct HsvLinkA7 {
    uint32_t magic;          /* HSV_LINK_MAGIC: the supervisor is installed */
    uint32_t seq;            /* request number: +1 for every IPC sync 9 the service sends */
    uint32_t quiet;          /* 1 = no ARM7 card read in flight and the save mutex is held, for request 'seq' */
    uint32_t phase;          /* HSV_A7_* */
    uint32_t loops;          /* key-service loop passes in the current session */
    uint32_t retries;        /* deferred attempts in the current request chain */
    uint32_t timeouts;       /* requests the ARM9 did not answer within the wait */
    uint16_t sendLine;       /* VCOUNT when the last request was sent: the game's ARM7 resumes on it */
    uint16_t keysAtSend;     /* the keys held then (HomeGuestKeys.held bits): the game may see only these at the resume */
} HsvLinkA7;

/* ARM9 -> ARM7 (written by the supervisor only). */
typedef struct HsvLinkA9 {
    uint32_t seq;            /* the request this answer is for */
    uint32_t answer;         /* HSV_ANS_* */
    uint32_t phase;          /* HSV_A9_* */
    uint32_t sessions;       /* completed sessions (resumes) this game session */
    uint32_t pad[4];
} HsvLinkA9;

/* ce7's own state for the key service. It lives here, in the Home arena, and
 * not in ce7's data: the paused game's side (ce7 included) must be exactly as
 * it was when Home opened, which the Stage 1 oracle checks byte for byte.
 * The ARM7 only (no cache); zeroed at install. */
typedef struct HsvA7Private {
    uint32_t ifAtSend;       /* ARM7 IF when the request was sent */
    uint16_t sendLine;       /* VCOUNT then */
    uint8_t  pending;        /* a press is waiting for a quiet moment */
    uint8_t  hotkeyArmed;    /* the hotkey was seen released: a press counts */
    uint16_t timers[4][3];   /* the game's ARM7 timers: counter, reload, control */
    uint16_t soundcnt;       /* SOUNDCNT while the sound unit is stopped */
    uint16_t soundFrozen;    /* 1: stopped at the request (a quiet request is about to be committed) */
    /* 2.2: the SD service, this session */
    uint32_t sdServed;       /* requests answered */
    uint32_t sdRefused;      /* answered HGA_SD_BAD_REQUEST or HGA_SD_BAD_BUFFER */
    uint32_t sdErrors;       /* answered HGA_SD_IO_ERROR */
    uint32_t sdSectors;      /* sectors read */
    uint32_t sdDevice[18];   /* ce7's SD driver state (struct mmcdevice handleSD, 72 bytes) as the game left it: the
                                service's reads change it, and it goes back before the game runs again */
    /* 2.2: the status line's cadence, this session */
    uint16_t statusLine;     /* VCOUNT at the last pass (a smaller one next pass = a new frame) */
    uint16_t statusFrames;   /* frames seen since the session started */
    /* 2.4: ce7 only; no paused-game data is used for session counters. */
    uint32_t powerPollFrame, powerOff;
    uint32_t sdWrites, sdWriteSectors, sdProtected, sdSyncs, sdWroteAny;
    uint32_t pmMode;         /* bit 8: original PM 0x12 valid; bit 9: Home IRQ mode verified; low byte: original;
                                bit 16 (between sessions; a session start clears the word): the pending request came
                                from a Power tap, which the five-second close is for (homeGuestCloseDue);
                                bit 17 (likewise): somebody asked for the pending request, by a tap or the hotkey.
                                Clear with a request pending: the hidden visit's (HOME_PREPARE), which the bootloader
                                leaves pending for the game's start and nobody asked for */
    /* ARM7-private Power entry state, taken from the link page's spare tail.
     * Existing ABI offsets and the 512-byte link page remain unchanged. */
    uint8_t powerArmed, powerPending, powerAllowed, powerCooldown;
    uint16_t powerGameMode;  /* the chip's mode before this side's. Until powerArmed for the first time: what was pressed
                                during the launch (HSV_LAUNCH_*, from the bootloader); 0 while given back (lid) */
    uint8_t powerArmFailures, powerPad;
} HsvA7Private;

/* ARM9 -> ARM7 (2.2): the open session's boot->lent[], which the SD service
 * checks every buffer against (the guest's write window minus the supervisor's
 * guest area). count is written last and set to 0 again before the guest's
 * session ends: the ARM7 serves the SD mailbox only while count > 0. */
#define HSV_LINK_LENT_MAX 3u
#define HSV_LAUNCH_TAP  1u
#define HSV_LAUNCH_HELD 2u
#define HSV_PM_POWER 0x10000u
#define HSV_PM_ASKED 0x20000u
#define HSV_POWER_AGAIN 2u       /* homebrew and DSi titles, in powerArmed: while powerCooldown runs, a tap is the second of two (else it is nobody's); powerPending: it is */
typedef struct HsvLinkLent {
    uint32_t count;
    HomeGuestRange r[HSV_LINK_LENT_MAX];
    uint32_t pad;
} HsvLinkLent;

/* One pause point for both CPUs (HOME_TIMER_PHASE). ce7 sends the request
 * from its VBlank hook and lets the game's ARM7 run on; the ARM9 pauses when
 * it takes the request (ce9, first thing in that IPC interrupt) and asks the
 * ARM7 to pause at once (IPC sync to the ARM7, a9x.pauseSeq = the request);
 * ce7 pauses first thing in that interrupt and answers in a7x. So both CPUs
 * stop within the ARM7's interrupt latency of each other, instead of the ARM9
 * running on (12-65 lines on Super Princess Peach) while the ARM7 is already
 * stopped. */
typedef struct HsvLinkA7x {      /* ARM7 -> ARM9, ce7 only */
    uint32_t quiet;          /* for pausedSeq: 1 = no ARM7 card read in flight and the save mutex is held */
    uint16_t pauseLine;      /* VCOUNT at the ARM7's pause */
    uint16_t resumeFrame;    /* at EXITING: 0 = the ARM7 resumes in the frame EXITING came in, 1 = the next */
    uint32_t frames;         /* at EXITING: the ARM7 resumes this many frames after its pause */
    uint32_t pausedSeq;      /* the request the ARM7 paused for (written after quiet and pauseLine) */
    uint32_t exitSeq;        /* the request frames/resumeFrame are for (written after them) */
    uint32_t waitFrames;     /* VBlanks the request has waited for the ARM9 to take it */
    uint32_t powerFrame;     /* 2.4, ce7's own: the service's frame count at the last POWER tap */
    uint16_t saveTimerAtPause; /* 0: >=60 frames; 1..59: ce7 saveTimer at pause; HSV_SAVE_LOST: a save is not whole on the card */
    uint16_t homeKeys;         /* configured igmHotkey, service key layout */
} HsvLinkA7x;

#define HSV_SAVE_LOST 0x8000u    /* in saveTimerAtPause */

typedef struct HsvLinkA9x {      /* ARM9 -> ARM7, ce9 */
    uint32_t pauseSeq;       /* the ARM9 paused for this request and asks the ARM7 to pause */
    uint32_t alive;          /* HsvHud.pictures (home_hud.h) when the ARM9 last came by with a request waiting: the program takes interrupts */
    uint32_t pad[6];
} HsvLinkA9x;

/* The card cache's refill at a Home exit (sv_main.c cacheRefill): a slot's
 * card data read again by ce7's own ROM read, between its key samples, after
 * the guest has returned (ce7 serves a request only while refill is 1 and the
 * guest's lent memory is closed, lent.count 0). One writer per cache line: the
 * supervisor writes the request (through the uncached alias), ce7 the answer. */
typedef struct HsvLinkRomReq {   /* supervisor -> ce7 */
    uint32_t seq;            /* request number (written last) */
    uint32_t dst;            /* the slot (0x02 alias), 32-byte aligned */
    uint32_t src;            /* the ROM offset: ce9's descriptor, sector-aligned */
    uint32_t len;            /* bytes, sector-aligned, at most 32 KiB; bit 31: the overlays file (ce9's rule) */
    uint32_t refill;         /* 1 while the supervisor refills; anything else: ce7 serves nothing */
    uint32_t pad[3];         /* [0] not 0: a routine ce7 calls once a pass with [1] (sv_look7.s: the look at the image; the hop's: sv_hop.c).
                              * [2] not 0: Home's own reader of the pen, called once a pass while Home runs (HomeGuestHeader.pen7) */
} HsvLinkRomReq;
typedef struct HsvLinkRomAns {   /* ce7 -> supervisor */
    uint32_t done;           /* the request served last (ce7 adopts req.seq when a session starts) */
    uint32_t status;         /* HSV_ROM_* */
    uint32_t served;         /* requests served this session */
    uint32_t pad[5];         /* [0]-[3] the sound route and the record's write; [4] "visit begun" written (the request
                                number from a9.pad[3]), only when it is on the card */
} HsvLinkRomAns;
#define HSV_ROM_OK       0u
#define HSV_ROM_REFUSED  1u  /* a bad request, or a file ce7 cannot read this way (no cached cluster map) */
#define HSV_ROM_IO_ERROR 2u

/* Reserved dispatch contract for lane A. No END/RESET phase is published
 * until the card barrier, teardown and reset implementation is accepted. */
typedef struct HsvLinkEnd {
    uint32_t seq, kind;
    uint16_t holdTop, holdBottom;
    uint32_t record;              /* arena-owned HomeSwitchRequest copy */
    uint32_t backlightsOff;       /* must stay 0 until hardware acceptance */
    uint32_t closed;              /* the game was closed a while ago (HGA_BOOT_STAYS): nothing is left to refuse for */
    uint32_t pad[2];
} HsvLinkEnd;
typedef struct HsvLinkEndAns {
    uint32_t seq, barrierLines, barrierStatus, keysUpFrames, pad[4];
} HsvLinkEndAns;
#define HSV_END_ANS_OFFSET 0x340u
#define HSV_END_SWITCH_OFFSET 0x360u

typedef struct HsvLink {
    HsvLinkA7 a7;                        /* +0x00, one cache line */
    HsvLinkA9 a9;                        /* +0x20, one cache line */
    HsvLinkLent lent;                    /* +0x40, one cache line (ARM9-written) */
    HomeGuestStatus status;              /* +0x60, one cache line, written by ce7 (2.2: boot->statusAddress) */
    HsvLinkA7x a7x;                      /* +0x80, one cache line, ce7 (HOME_TIMER_PHASE) */
    HsvLinkA9x a9x;                      /* +0xA0, one cache line, ce9 (HOME_TIMER_PHASE) */
    HsvLinkRomReq romReq;                /* +0xC0, one cache line, the supervisor (the card cache's refill) */
    HsvLinkRomAns romAns;                /* +0xE0, one cache line, ce7 */
    HomeGuestKeys keys;                  /* +0x100, written by ce7 (the guest reads it uncached) */
    HsvLinkEnd end;                      /* +0x120, supervisor only */
    HsvA7Private a7p;                    /* +0x140, ce7 only */
    uint8_t   pad2[0x200 - 0x140 - sizeof(HsvA7Private)];
} HsvLink;

#define HSV_A7_IDLE         0u
#define HSV_A7_REQUEST      1u  /* ce7 asks for a session (hotkey) */
#define HSV_A7_CANCEL       2u  /* ce7 gave up waiting for a quiet moment: drop the feedback, do nothing */
#define HSV_A7_SERVING      3u  /* ce7 is in its key-service loop (IRQs off, the game's ARM7 frozen) */
#define HSV_A7_LEFT         4u  /* ce7 left the loop */

#define HSV_ANS_NONE        0u
#define HSV_ANS_DEFERRED    1u  /* feedback given; a card read is in flight: ask again next VBlank */
#define HSV_ANS_COMMITTED   2u  /* the session is starting: enter the key service now */
#define HSV_ANS_REFUSED     3u  /* guest Home cannot run this session: fall back to today's path */
#define HSV_ANS_CANCELLED   4u  /* the cancel was done */

#define HSV_A9_END          4u  /* reserved: lane A teardown */
#define HSV_A9_RESET        5u  /* reserved: lane A reset */
#define HSV_A9_KEPT         6u  /* a visit inside the resident part's hold (home_keeper.h) is over: the program is still held */
#define HSV_A9_IDLE         0u
#define HSV_A9_IN_SESSION   1u  /* the supervisor committed; the guest may be running */
#define HSV_A9_EXITING      2u  /* the guest returned: ce7 stops its key loop (set during the resume
                                   frame, before line 192) and waits for GO */
#define HSV_A9_GO           3u  /* everything the ARM7 can see is back (a bank of the ARM7's that Home
                                   borrowed): ce7 leaves on its sendLine of this frame, or at once if it
                                   has passed. With no such bank it comes with the signal (line 176) */

#define HSV_ARM7_MAX_RETRIES 30u  /* deferred attempts (VBlanks) before ce7 cancels a request */

/* ---- ce9's link for each call, in the link page (Home arena) -------------- */
/* ce9 fills it before every call to the supervisor: in the arena, so neither
 * ce9's data nor the game's stack changes when Home opens. */
#define HSV_CE9_LINK_OFFSET 0x800u

/* The paused game's four ARM9 timers, saved by ce9 at the first instructions of
 * the IPC interrupt that carries a Home request (the timers stop there) and put
 * back at its last (they start again there): the game loses only the BIOS's
 * and its own dispatcher's share of that interrupt. The supervisor reads them
 * (hsvState.timers) and never starts a game timer itself. ARM9 only. */
typedef struct HsvTimers9 {
    uint16_t counter[4];     /* as read when stopped */
    uint16_t reload[4];
    uint16_t control[4];     /* as the game had them (start bit included) */
    uint32_t frozen;         /* 1 while ce9 holds them stopped */
} HsvTimers9;
#define HSV_TIMERS9_OFFSET  0x880u

/* ---- The ARM7 timers' exact phase (HOME_TIMER_PHASE), in the link page ------
 * ce7 only (ARM7, no cache). The game's ARM7 timers are frozen for exactly the
 * display's shift: each timer stops counting at one instant and counts again at
 * that instant plus a whole number of frames (560190 cycles each), to the
 * cycle (homeGuestService.c, "Exact timer phase"). This is what ce7 measured at
 * the request and did at the resume; hsvinfo and the lane's tools read it. The
 * raw samples of TM0's ticks go to HSV_TIMER_PHASE_SAMPLES (3 halfwords each). */
#define HSV_TIMER_PHASE_OFFSET   0x900u
#define HSV_TIMER_PHASE_SAMPLES  0xA00u
#define HSV_TIMER_PHASE_MAXTICKS 32u
#define HSV_TIMER_PHASE_MAGIC    0x32505448u /* 'HTP2' */

#define HSV_TP_MODE_NONE    0u  /* no request yet */
#define HSV_TP_MODE_EXACT   1u  /* measured at the request: the resume puts every timer back on its phase */
#define HSV_TP_MODE_LEGACY  2u  /* not measurable this request (why): the old stop/start */

#define HSV_TP_WHY_NO_FREE      1u  /* no two neighbouring timers the game had stopped (the stopwatch) and a third (the marker) */
#define HSV_TP_WHY_TM0_OVERFLOW 3u  /* TM0 was about to overflow: its ticks cannot be sampled safely */
#define HSV_TP_WHY_VERNIER      4u  /* (exact mode kept) TM0's ticks were not seen as expected: TM0 within 32 cycles */
#define HSV_TP_WHY_LATE         6u  /* (at the resume) EXITING came after the request's line: everything back at once */
#define HSV_TP_WHY_TM0_RATE     7u  /* TM0 runs, but not at F/64 (the OS tick's rate): its phase is measured in 64-cycle ticks only */

typedef struct HsvTimerPhase {
    uint32_t magic;          /* HSV_TIMER_PHASE_MAGIC */
    uint32_t mode;           /* HSV_TP_MODE_* for the last request */
    uint32_t why;            /* HSV_TP_WHY_* */
    uint16_t ctl[4];         /* the game's controls at the request */
    uint16_t paused[4];      /* 1: paused with the count-up bit in the burst (TM1-3 running) */
    uint16_t cntAtPause[4];  /* the counters right after the burst */
    uint8_t  w, m, tm0, hiRun; /* stopwatch low timer (w+1 is its high half), marker, 1 = TM0 was running,
                                1 = the high half is a timer the game runs at F/1 (stopped and started by its burst slot) */
    uint16_t gameCnt[3], gameRel[3], gameCtl[3]; /* the game's state of w, w+1 and a borrowed marker */
    uint16_t c0, r0;         /* TM0 at its freeze instant: count, and its reload */
    uint16_t phi0;           /* TM0's cycles since its last tick at its freeze instant */
    uint16_t tau;            /* TM0's tick phase in stopwatch cycles (0-63) */
    uint16_t width;          /* 1 = TM0's phase exact; more = the sampled window */
    uint16_t sld;            /* measured LDRH spacing (cycles) */
    int32_t  k;              /* calibrated cycles from the exact sample to the timed write */
    uint32_t calib;          /* the calibration write's result (v | r << 16) */
    uint32_t swHigh;         /* wraps of the stopwatch's high half seen during the session */
    uint16_t swLastHi;       /* the high half's last value seen */
    uint16_t soundcnt;       /* SOUNDCNT at the request */
    uint16_t soundInBurst;   /* 1: the burst stopped the sound unit */
    uint16_t lineX;          /* VCOUNT when the resume read the stopwatch */
    uint32_t tExitLo, tExitHi; /* the stopwatch then (48 bits): cycles since the request's burst */
    uint32_t frames;         /* N: the resume is N x 560190 cycles after the request's burst */
    uint32_t s3;             /* the final stopwatch's start, in cycles since the request's burst (low 32 bits) */
    uint32_t exitBurst;      /* htpTimedWrites' result for the resume burst (bit 31: not exact) */
    uint32_t exitTm0;        /* ... for TM0's restart */
    uint32_t requests, exact, legacy, lateExits;
    uint32_t notNow;         /* asks answered "busy" because TM0 was about to overflow (or forced by the build) */
} HsvTimerPhase;

/* ---- The ARM9 timers' exact phase (HOME_TIMER_PHASE), in the link page ------
 * ce9 and the supervisor (ARM9 only). At the pause ce9 only starts a stopwatch
 * (TM2 at F/1 + TM3 counting its overflows, two timers the game has stopped):
 * the game's running timers run on, and their state at that instant (their
 * freeze instant) is measured later by the supervisor, before it calls the
 * guest (sv_main.c, htp9Measure), from their ticks against the stopwatch; then
 * they stop, and TM0 + TM1 carry the stopwatch through the session (the
 * guest may use TM2/TM3). At the resume each one starts again with its count
 * at the freeze instant, its start edge placed N frames later (N from the
 * ARM7, HsvLinkA7x.frames) minus its phase then. */
#define HSV_TIMER_PHASE9_OFFSET  0xB00u
#define HSV_TIMER_PHASE9_SAMPLES 0xC00u
#define HSV_TIMER_PHASE9_MAGIC   0x39505448u /* 'HTP9' */

#define HSV_TP9_NONE      0u
#define HSV_TP9_PAUSED    1u  /* ce9 started the stopwatch; the game's running timers run on */
#define HSV_TP9_MEASURED  2u  /* measured at the freeze instant and stopped; TM0+TM1 carry the stopwatch */
#define HSV_TP9_RESUMED   3u  /* started again N frames after the freeze instant */

#define HSV_TP_WHY_CASCADE      8u  /* a running timer counts its neighbour's overflows (or TM0 has the count-up bit) */
#define HSV_TP_WHY_FRAMES       9u  /* (at the resume) no frame count from the ARM7 for this request */
#define HSV_TP_WHY_STATE       10u  /* (at the resume) the pause was not measured (no session) */

typedef struct HsvTimerPhase9 {
    uint32_t magic;          /* HSV_TIMER_PHASE9_MAGIC */
    uint32_t mode;           /* HSV_TP_MODE_* for the last request */
    uint32_t why;            /* HSV_TP_WHY_* */
    uint32_t state;          /* HSV_TP9_* */
    uint16_t ctl[4];         /* the game's controls at the pause */
    uint16_t cntAtBurst[4];  /* the counters just after the ARM7 was told (a record only) */
    uint16_t gameCnt[4], gameRel[4], gameCtl[4]; /* the game's own state of each timer the supervisor borrows */
    uint16_t running;        /* bit t: timer t was running at the pause (frozen at the stopwatch's start) */
    uint16_t sld;            /* measured LDRH spacing (cycles), at 133 MHz */
    uint32_t ifAtBurst;      /* IF right after the stopwatch started */
    uint16_t cV[4];          /* each running timer at its freeze instant: its count */
    uint16_t phi[4];         /* ... cycles since its last tick then */
    uint16_t rel[4];         /* ... its reload */
    uint16_t width[4];       /* ... its phase window (1 = exact) */
    int32_t  tau[4];         /* ... one of its tick instants (stopwatch cycles) */
    uint32_t o;              /* the stopwatch's count minus the session stopwatch's (TM0+TM1) */
    int32_t  k;              /* calibrated at the resume (67 MHz): cycles from the exact sample to the write */
    uint32_t calib;          /* the calibration write's result */
    uint32_t frames;         /* N */
    uint16_t lineMeasure;    /* VCOUNT at the measure */
    uint16_t lineResume;     /* VCOUNT when the resume computed its targets */
    uint32_t exitRes[4];     /* h9Timed's result for each start edge (bit 31: not exact) */
    uint32_t requests, exact, legacy, late;
} HsvTimerPhase9;

/* ---- Install record (bootloader -> supervisor), in the link page ---------- */
#define HSV_INSTALL_OFFSET  0x200u
#define HSV_INSTALL_MAGIC   0x4C545349u /* 'ISTL' */

#define HSV_GUEST_NONE      0u
#define HSV_GUEST_SD_FILE   1u  /* sd:/_nds/nds-bootstrap/home/guest.hgi */
#define HSV_GUEST_STANDIN   2u  /* the loader's built-in stand-in guest */

/* HsvInstall.warmStatus (ABI 2.3 section 2a) */
#define HSV_WARM_NONE           0u  /* no warm.bin on the card */
#define HSV_WARM_LOADED         1u  /* copied after the guest image */
#define HSV_WARM_TOO_BIG        2u  /* it does not fit between the image and HGA_WARM_LIMIT */
#define HSV_WARM_NO_GUEST       3u  /* no guest file was installed (the stand-in has no warm set) */

#define HSV_INST_OK             0u
#define HSV_INST_NO_SUPERVISOR  1u
#define HSV_INST_BAD_SUPERVISOR 2u
#define HSV_INST_NO_GUEST       3u
#define HSV_INST_BAD_GUEST      4u

typedef struct HsvInstall {
    uint32_t magic;              /* HSV_INSTALL_MAGIC, written last */
    uint32_t status;             /* HSV_INST_* */
    uint16_t guestSource;        /* HSV_GUEST_* */
    uint16_t plain;              /* 0x8000 | the plain colour under Home's strokes in the user's theme (HOME_PLAIN_KEY), 0: not known */
    uint32_t guestBytes;
    uint32_t guestCrc32;
    uint32_t guestFileStatus;    /* why an SD guest file was not used (0 = none present) */
    uint32_t supervisorBytes;
    uint32_t fixedValid;         /* HGA_FIXED_* for the captures below */
    uint32_t backlightLevel;     /* word at 0x02003000 when the bootloader started */
    uint32_t mbkWord;            /* word at 0x02FFE1A0 when the bootloader started */
    uint32_t warmAddress;        /* ABI 2.3: the warm set in the arena (0 = none; warmStatus says why) */
    uint32_t warmBytes;
    uint32_t warmStatus;         /* HSV_WARM_* */
    uint32_t protectAddress;   /* 2.4: HsvProtect at HSV_PROTECT_ADDR, 0 invalid */
    uint32_t gameInfo;         /* 2.4: HomeGuestGameInfo at HSV_GAME_INFO_ADDR, 0 invalid */
    uint32_t homePages;        /* HGA_BOOT_PAGES where the console's restart opens the menu itself, 0: not (HOME_PLAIN_PAGES) */
    uint8_t  dsiSettings[0x100]; /* 0x02000400..0x020004FF when the bootloader started */
} HsvInstall;

/* ---- Supervisor reservation in lent_lo (valid only inside a session) ------ */
/* 2.2 layout. The guest area, the first 64 KiB, is everything the guest's own
 * context writes (the guest, present(), the tail dispatcher, the fault
 * catcher): it is one block of the session's write window (MPU region 5) and
 * the only card-cache memory the supervisor itself writes. The two banks the
 * supervisor saves (the present() bank at the takeover, the capture bank's
 * rows) are in the arena instead, in the top 256 KiB of the warm-set area
 * (the warm set is not loaded yet): read-only to the guest, and not card
 * cache, so no slot is lost to them. They are written with the supervisor's
 * map only (present()'s takeover switches to it for the save). */
#define HSV_RES_GUEST_BYTES 0x00010000u                        /* the guest area: 64 KiB */
#define HSV_RES_BOOT        (HGA_SV_RESERVE_BASE + 0x00000u)  /* HomeGuestBoot */
#define HSV_RES_PRESENT     ((uint32_t)HSV_ASM_RES_PRESENT)   /* HsvPresentState: present() and the tail dispatcher */
#define HSV_RES_FAULT       ((uint32_t)HSV_ASM_RES_FAULT)     /* HsvFaultRecord: written by the fault catcher */
#define HSV_RES_SD          (HGA_SV_RESERVE_BASE + 0x00700u)  /* HomeGuestSd: the SD service mailbox (2.2) */
#define HSV_RES_EXIT        (HGA_SV_RESERVE_BASE + 0x00800u) /* HomeGuestExit, 320 bytes */
#define HSV_RES_STACK_SYS   ((uint32_t)HSV_ASM_RES_STACK_SYS)   /* top of the guest's default SYS stack (16 KiB) */
#define HSV_RES_STACK_IRQ   ((uint32_t)HSV_ASM_RES_STACK_IRQ)   /* top of the default IRQ stack (4 KiB) */
#define HSV_RES_STACK_SVC   ((uint32_t)HSV_ASM_RES_STACK_SVC)   /* top of the default SVC stack (4 KiB) */
#define HSV_RES_STACK_FAULT ((uint32_t)HSV_ASM_RES_STACK_FAULT) /* top of the ABT/UND/FIQ stack (4 KiB) */
#define HSV_RES_END         (HGA_SV_RESERVE_BASE + HSV_RES_GUEST_BYTES)  /* nothing of the reserve above is written */
#define HSV_RES_VRAM        (HGA_WARM_BASE + 0x60000u)        /* 0x02A60000, 128 KiB: the present() bank's contents */
#define HSV_RES_GFSAVE      (HGA_WARM_BASE + 0x80000u)        /* 0x02A80000, 128 KiB: the gameFrame bank's rows */
#define HSV_RES_DSAVE       (HGA_SCRATCH_BASE + 0x00000u)     /* 0x02AA0000, 96 KiB: bank D's rows 0-191 (present2) */
#define HSV_RES_OAMBSAVE    (HGA_SCRATCH_BASE + 0x18000u)     /* 0x02AB8000, 1 KiB: engine B's OAM (present2) */
#define HSV_RES_CACHESNAP   (HGA_SCRATCH_BASE + 0x18400u)     /* 0x02AB8400, 8 KiB: ce9's cache tables at entry */
/* A hardware session (homeGuestAbi.h 6c, ABI 2.5) uses none of the first four saves above: their room, from
 * HGA_HW_ASIDE_BASE to the cache tables' snapshot, holds what is put aside. The snapshot and the standing
 * records above it (protection, game info, settings, the visit ring) stay where they are. */
#define HSV_HW_VIDEO        HGA_HW_ASIDE_BASE                   /* 0x02A13000, 656 KiB: blocks A-I in that order */
#define HSV_HW_OAM          (HSV_HW_VIDEO + HGA_HW_VIDEO_BYTES) /* 0x02AB7000, 2 x 1 KiB: main, second */
#define HSV_HW_PALETTE      (HSV_HW_OAM + 0x800u)               /* 0x02AB7800, 2 x 1 KiB: main, second */
#define HSV_HW_WORDS        (HSV_HW_PALETTE + 0x800u)           /* 0x02AB8000, 1 KiB: the kept words (HsvHwWords, sv_main.c) */
#define HSV_HW_END          (HSV_HW_WORDS + 0x400u)
#define HSV_CACHESNAP_SLOTS 1024u                              /* (descriptors, then counters) */

/* The BIOS debug vector of the NDS BIOS and the stack it uses below it. */
#ifdef HSV_KEPT                              /* a DSi-mode program runs on the DSi's BIOS */
#define HSV_BIOS_DEBUG_VECTOR 0x02FFFD9Cu
#define HSV_BIOS_DEBUG_SAVE   0x02FFFD80u
#else
#define HSV_BIOS_DEBUG_VECTOR 0x027FFD9Cu
#define HSV_BIOS_DEBUG_SAVE   0x027FFD80u   /* 32 bytes saved and restored around the guest */
#endif

/* Written by hsvFaultCatch (sv_start.s) at fixed offsets. */
typedef struct HsvFaultRecord {
    uint32_t r[13];          /* +0:  the guest's r0-r12 at the exception */
    uint32_t excLr;          /* +52: the exception mode's LR (fault address + 8 for a data abort, + 4 otherwise) */
    uint32_t spsr;           /* +56: the guest's CPSR at the exception */
    uint32_t excCpsr;        /* +60: CPSR in the handler (bits 0-4: 0x17 abort, 0x1B undefined, 0x11 FIQ) */
    uint32_t sp;             /* +64: the faulting mode's SP */
    uint32_t lr;             /* +68: the faulting mode's LR */
    uint32_t count;          /* +72: faults caught (this session) */
    uint32_t pad;
} HsvFaultRecord;

/* State shared by present() and the tail dispatcher. Both run while the guest
 * runs, under the guest's MPU map, where the arena is read-only: so this lives
 * in the supervisor's lent reservation. The dispatcher (sv_start.s) reads it
 * at fixed offsets. */
#define HSV_REARM_MAX 4u
typedef struct HsvRearm {
    uint32_t cntHigh;        /* address of DMAxCNT_H; 0 ends the list */
    uint32_t value;          /* the game's DMAxCNT_H (enable set) */
    uint32_t engineB;        /* 1: feeds the other screen, re-armed all session; 0: until the takeover */
} HsvRearm;
typedef struct HsvPresentState {
    uint32_t switched;       /* +0:  0 until the first present() took the screen */
    uint32_t presented;      /* +4:  frames presented */
    uint32_t guestIrq;       /* +8:  header.irqEntry (the dispatcher's tail call) */
    uint32_t bank;           /* +12: 0..3 = VRAM bank A..D */
    uint32_t vramcnt;        /* +16: the bank's VRAMCNT before the takeover */
    uint32_t dispcntA;       /* +20: DISPCNT A before the takeover */
    uint32_t dispcap;        /* +24: DISPCAPCNT at the takeover */
    uint32_t mbA;            /* +28: MASTER_BRIGHT A at the takeover */
    HsvRearm rearm[HSV_REARM_MAX + 1];   /* +32: repeating raster DMAs; the last entry is always 0 */
    uint32_t pausedA;        /* +92: channels paused at the takeover (re-armed at the hand-back) */
    uint32_t vblanks;        /* +96: VBlanks seen by the dispatcher */
    uint32_t tailCalls;      /* +100 */
    uint32_t rearmPasses;    /* +104 */
    /* 2.1 (C only) */
    uint32_t gfBank;         /* +108: the capture bank (0..3), 0xFFFFFFFF = none */
    uint32_t gfPending;      /* +112: 1 while the capture may still be running */
    uint32_t dispcapSaved;   /* +116: 1 = dispcap already holds the game's DISPCAPCNT (saved before the capture) */
    uint32_t gfVramcnt;      /* +120: the capture bank's VRAMCNT before the borrow */
    uint32_t presentRearms;  /* +124: raster re-arm passes done by present() */
    uint32_t badFrames;      /* +128: present() calls refused for the frame pointer */
    uint32_t copyLinesFirst; /* +132: VCOUNT lines the takeover copy took */
    uint32_t copyLinesMax;   /* +136: the most lines a later copy took */
    uint32_t startLine;      /* +140: VCOUNT where the last copy started */
    uint32_t gfWaits;        /* +144: VBlanks the takeover waited for the capture */
    uint32_t firstCallLine;  /* +148: VCOUNT when the guest first called present(), bit 31 set once recorded */
    /* 2.3: present2() on the other screen: engine B's OBJ layer as twelve 64x64
     * bitmap sprites over a 256x256 2D bitmap in bank D (mapped sub OBJ) */
    uint32_t switchedB;      /* +152: 0 until the first present2() took the other screen (the tail dispatcher reads it) */
    uint32_t presentedB;     /* +156: frames presented on the other screen */
    uint32_t vramcntD;       /* +160: VRAMCNT_D before the takeover */
    uint32_t vramcntI;       /* +164: VRAMCNT_I before the takeover (bank I leaves sub OBJ while D is there) */
    uint32_t dispcntB;       /* +168: DISPCNT B before the takeover */
    uint32_t bldB;           /* +172: BLDCNT B | BLDALPHA B << 16 before the takeover */
    uint32_t dSource;        /* +176: where bank D's rows 0-191 come back from: 1 HSV_RES_DSAVE, 2 the gameFrame save */
    uint32_t pausedB;        /* +180: engine B raster DMAs stopped at the takeover (re-armed at the hand-back) */
    uint32_t copyLinesFirstB;/* +184: VCOUNT lines the takeover copy took */
    uint32_t copyLinesMaxB;  /* +188 */
    uint32_t badFramesB;     /* +192: present2() calls refused for the frame pointer */
    uint32_t refusedB;       /* +196: present2() calls refused: bank D is present()'s, engine B is off */
    uint32_t dRow;           /* +200: rows of bank D given back so far at the hand-back */
    /* 2.5, a hardware session: the forced return (sv_main.c hsvHwForce, called by the tail dispatcher) */
    uint32_t hwForce;        /* +204: 1 while the guest of a hardware session runs (the tail dispatcher reads it) */
    uint32_t hwTaps0;        /* +208: keys.powerTaps when the guest was called */
    uint32_t hwAsked;        /* +212: 0, or why a return is due: 1 a POWER tap, 2 the lid */
    uint32_t hwAskFrames;    /* +216: vertical-blank interrupts the guest took since then (a guest may take two in a blank) */
    uint32_t hwForced;       /* +220: hwAsked of the return the supervisor forced (0: none) */
    uint32_t hwAskAt;        /* +224: the second processor's frame count (a7p.statusFrames) when the return became due */
    uint32_t hwClosed;       /* +228: the guest has closed the game and stays (HGA_BOOT_STAYS): set by hsvHwForce */
} HsvPresentState;

#if defined(__cplusplus)
#define HSV_STATIC_ASSERT(c, m) static_assert(c, m)
#else
#define HSV_STATIC_ASSERT(c, m) _Static_assert(c, m)
#endif
HSV_STATIC_ASSERT(sizeof(HsvLinkA7) == 32 && sizeof(HsvLinkA9) == 32 && sizeof(HsvLinkA7x) == 32 &&
                  sizeof(HsvLinkA9x) == 32, "one writer per cache line");
HSV_STATIC_ASSERT(sizeof(HsvLink) == 0x200 && offsetof(HsvLink, a7p) == 0x140 && sizeof(HsvA7Private) == 168 &&
                  offsetof(HsvLink, lent) == 0x40 && sizeof(HsvLinkLent) == 32 && offsetof(HsvLink, status) == 0x60 &&
                  offsetof(HsvLink, romReq) == 0xC0 && sizeof(HsvLinkRomReq) == 32 &&
                  offsetof(HsvLink, romAns) == 0xE0 && sizeof(HsvLinkRomAns) == 32 && offsetof(HsvLink, keys) == 0x100,
                  "link page layout");
HSV_STATIC_ASSERT(sizeof(HsvLinkEnd) == 32 && sizeof(HsvLinkEndAns) == 32 &&
                  offsetof(HsvLink, end) == 0x120 && sizeof(HsvInstall) == 320 &&
                  offsetof(HsvInstall, protectAddress) == 52 && offsetof(HsvInstall, gameInfo) == 56 &&
                  offsetof(HsvInstall, homePages) == 60, "ABI 2.4 loader/link offsets");
HSV_STATIC_ASSERT(HSV_INSTALL_OFFSET + sizeof(HsvInstall) <= HSV_END_ANS_OFFSET &&
                  HSV_END_ANS_OFFSET + sizeof(HsvLinkEndAns) <= HSV_END_SWITCH_OFFSET &&
                  HSV_END_SWITCH_OFFSET + 256u <= HSV_CE9_LINK_OFFSET, "end records fit link page");
HSV_STATIC_ASSERT(HSV_RES_SD + sizeof(HomeGuestSd) <= HSV_RES_EXIT &&
                  HSV_RES_EXIT + sizeof(HomeGuestExit) <= 0x02401000u, "exit record below stacks");
HSV_STATIC_ASSERT(HSV_INSTALL_OFFSET + sizeof(HsvInstall) <= HSV_CE9_LINK_OFFSET &&
                  HSV_CE9_LINK_OFFSET + sizeof(HsvCe9Link) <= HSV_TIMERS9_OFFSET &&
                  HSV_TIMERS9_OFFSET + sizeof(HsvTimers9) <= 0x1000, "install record, ce9 link and timers fit the link page");
HSV_STATIC_ASSERT(HSV_TIMERS9_OFFSET + sizeof(HsvTimers9) <= HSV_TIMER_PHASE_OFFSET &&
                  HSV_TIMER_PHASE_OFFSET + sizeof(HsvTimerPhase) <= HSV_TIMER_PHASE_SAMPLES &&
                  HSV_TIMER_PHASE_SAMPLES + 6u * HSV_TIMER_PHASE_MAXTICKS <= HSV_TIMER_PHASE9_OFFSET &&
                  HSV_TIMER_PHASE9_OFFSET + sizeof(HsvTimerPhase9) <= HSV_TIMER_PHASE9_SAMPLES &&
                  HSV_TIMER_PHASE9_SAMPLES + 6u * HSV_TIMER_PHASE_MAXTICKS <= 0x1000, "the timer-phase records fit the link page");
HSV_STATIC_ASSERT(HSV_ASM_RES_BASE == HGA_SV_RESERVE_BASE, "home_supervisor_asm.h: the reserve");
HSV_STATIC_ASSERT(HSV_RES_BOOT + sizeof(HomeGuestBoot) <= HSV_RES_PRESENT, "boot block below the present state");
HSV_STATIC_ASSERT(offsetof(HsvPresentState, switchedB) == 152, "sv_start.s reads switchedB at +152");
HSV_STATIC_ASSERT(HSV_RES_OAMBSAVE + 1024u <= HSV_RES_CACHESNAP &&
                  HSV_RES_CACHESNAP + 8u * HSV_CACHESNAP_SLOTS <= HGA_SCRATCH_BASE + HGA_SCRATCH_BYTES,
                  "the card cache snapshot in the scratch");
HSV_STATIC_ASSERT(HSV_RES_OAMBSAVE + 1024u <= HGA_SCRATCH_BASE + HGA_SCRATCH_BYTES && HSV_RES_DSAVE + 192u * 512u <= HSV_RES_OAMBSAVE,
                  "present2's saves in the arena scratch");
HSV_STATIC_ASSERT(sizeof(HsvPresentState) <= HSV_RES_FAULT - HSV_RES_PRESENT, "present state below the fault record");
HSV_STATIC_ASSERT(offsetof(HsvPresentState, hwForce) == 204, "the tail dispatcher reads hwForce at +204");
HSV_STATIC_ASSERT(HSV_RES_FAULT + sizeof(HsvFaultRecord) <= HSV_RES_SD && HSV_RES_SD + sizeof(HomeGuestSd) <= 0x02401000u &&
                  0x02401000u <= HSV_RES_STACK_SYS - 0x4000u, "fault record and SD mailbox below the stacks");
HSV_STATIC_ASSERT(HSV_RES_STACK_FAULT <= HGA_SV_RESERVE_BASE + HSV_RES_GUEST_BYTES && HSV_RES_GUEST_BYTES == 0x10000u,
                  "the guest area is the first 64 KiB (one MPU block)");
HSV_STATIC_ASSERT(HSV_HW_VIDEO == 0x02A13000u && HSV_HW_END == HGA_HW_ASIDE_END && HSV_HW_END <= HSV_RES_CACHESNAP &&
                  HGA_GUEST_BASE + HGA_HW_GUEST_MAX_BYTES <= HSV_HW_VIDEO, "hardware session: what is put aside lies between the image and the cache tables' snapshot");
HSV_STATIC_ASSERT(HSV_RES_VRAM >= HGA_WARM_BASE && HSV_RES_VRAM + 0x20000u <= HSV_RES_GFSAVE &&
                  HSV_RES_GFSAVE + 0x20000u <= HGA_WARM_BASE + HGA_WARM_BYTES && HGA_WARM_BASE + HGA_WARM_BYTES <= HGA_SCRATCH_BASE,
                  "the saved banks lie in the top of the warm-set area, in the arena");
HSV_STATIC_ASSERT(offsetof(HsvFaultRecord, excLr) == 52 && offsetof(HsvFaultRecord, sp) == 64 &&
                  offsetof(HsvFaultRecord, count) == 72, "offsets used by hsvFaultCatch");
HSV_STATIC_ASSERT(offsetof(HsvPresentState, guestIrq) == 8 && offsetof(HsvPresentState, rearm) == 32 &&
                  offsetof(HsvPresentState, vblanks) == 96 && offsetof(HsvPresentState, tailCalls) == 100 &&
                  offsetof(HsvPresentState, rearmPasses) == 104, "offsets used by sv_start.s");

/* The guest's map covers main memory only, and at every interrupt the BIOS reads its way out of the program's data memory
 * (DTCM). A program that has it elsewhere (PictoChat and DS Download Play: 0x03000000) has it over its own 4 MiB for the
 * visit, where nobody reads or writes meanwhile and where early games have it anyway. r: the region register's word. */
#define HSV_DTCM_VISIT 0x023C0000u
#define HSV_DTCM_BYTES 0x4000u
static inline uint32_t hsvDtcmVisit(uint32_t r) { return r >= 0x02000000u && r < 0x03000000u ? r : HSV_DTCM_VISIT | (r & 0xFFFu); }

/* The image's guard (home_guard.h): the arena's last 68 KiB below what a hardware session puts aside. No image is long
 * enough to reach it, and a hardware guest's warm set must end below it. */
#define HSG_ADDRESS 0x02A02000u
HSV_STATIC_ASSERT(HGA_GUEST_BASE + HGA_GUEST_MAX_BYTES <= HSG_ADDRESS && HSG_ADDRESS == HGA_GUEST_BASE + HSG_MAX_BLOCKS * HSG_BLOCK_WORDS * 4u &&
                  HSG_ADDRESS + sizeof(HsvGuard) <= HGA_HW_ASIDE_BASE, "the image's guard lies between the image and what is put aside");

#endif /* HOME_SUPERVISOR_H */
