/* home_diag.h -- EMULATOR-ONLY entry-timing diagnostic. Inert unless
 * HOME_DIAG_ENTRY_TIMING is defined; a shipping build compiles none of it.
 *
 * One wrap-safe clock shared by the game-side card engine, the in-game menu,
 * the display owner and the resident payload. It is wrap-safe only because
 * every long loop ticks it far more often than once per frame. A clock sampled
 * only at stage boundaries loses whole frames, which is the mistake this
 * replaces.
 *
 * Completeness is reported in two parts, because the capture protocol saves a
 * state during the Home hold, long before hd_leave runs:
 *   - entry stages are complete once the display is owned (state ENTRY_DONE);
 *   - the leave stage is complete only after hd_leave is checked (LEAVE_OK).
 * A state below ENTRY_DONE means the entry figures are partial. Flags record a
 * fallback or a denial separately from progress, so both are visible at once. */
#ifndef HOME_DIAG_H
#define HOME_DIAG_H
/* Shared base. Both blocks sit inside [HOME_DISPLAY_FRAMES_BASE,
 * HOME_DISPLAY_OWNED_END) = [0x02A80000, 0x02AF1000), which the guard scan
 * skips, so neither can be mistaken for arena damage. */
#define HDIAG_BASE     0x02AF0C00u

#ifdef HOME_DIAG_ENTRY_TIMING
#include <stdint.h>

#define HDIAG_MAGIC    0x44494147u   /* 'DIAG' */
#define HDIAG_VERSION  7u   /* 7: entry checks run after the reveal (slot 26); HDIAG_D_HOLD counts THIS hold */
#define HDIAG_WORDS    27u

enum {
    HDIAG_W_MAGIC = 0, HDIAG_W_VERSION, HDIAG_W_SEQUENCE, HDIAG_W_STATE,
    HDIAG_W_CLOCK_LAST, HDIAG_W_CLOCK_LINES, HDIAG_W_FLAGS,
    HDIAG_W_MEASURED,               /*  7 bit per duration slot: 0 is a real duration, absent is not */
    HDIAG_W_PRE_IGML_FRAMES,        /*  8 frames the ARM9 waited for IGML to appear */
    HDIAG_W_IGML_HELD_FRAMES,       /*  9 frames the ARM7 held IGML: page-file write + read */
    /* Every slot below is an INDEPENDENTLY SCOPED DURATION, bracketed at its own
     * site. None is derived by subtracting one stage's mark from another's, so
     * work outside a stage, a prelude before the probe or a long user hold,
     * cannot change any of these numbers. */
    HDIAG_D_RESIDENT,               /* 10 homeResidentProbe, whole call */
    HDIAG_D_REDY_FRAMES,            /* 11 REDY wait, in frames */
    HDIAG_D_GUARDS,                 /* 12 hdpGuardsIntact */
    HDIAG_D_REENTRY_HASH,           /* 13 the re-entry frame hash */
    HDIAG_D_PRECHECK,               /* 14 hdpPrecheck */
    HDIAG_D_THEMED_BEGIN,           /* 15 themed begin, including the first paint */
    HDIAG_D_POSTBEGIN_HASH,         /* 16 the post-begin frame hash */
    HDIAG_D_ENTER_BACKUP,           /* 17 inside hd_enter: saving the game's VRAM and OAM */
    HDIAG_D_ENTER_TOTAL,            /* 18 hd_enter, whole call */
    HDIAG_D_FIRST_PUBLISH,          /* 19 the first publication call in the hold */
    HDIAG_D_HOLD,                   /* 20 the whole hold in FRAMES: USER TIME, not a cost */
    HDIAG_D_LEAVE,                  /* 21 hd_leave, whole call */
    HDIAG_W_BEGIN_PAYLOAD_LINES,    /* 22 themed begin by the payload's own clock */
    HDIAG_D_ENTRY_TOTAL,            /* 23 probe entry to display owned ONLY; NOT the whole entry */
    /* The dark window is exactly hd_enter and hd_leave, and both are dominated
     * by the VRAM transfers. Each transfer is two different kinds of work: the
     * MOVE that makes VRAM briefly undefined and therefore needs the screen
     * dark, and the CHECK that hashes and reads the result back, which only
     * reads settled bytes. These two accumulate every such span so the split
     * can be measured instead of guessed. Both are wrap-safe: the moves are
     * chunked with a tick between chunks and the check loops already tick. */
    HDIAG_W_IO_MOVE_LINES,          /* 24 lines inside the raw transfers */
    HDIAG_W_IO_CHECK_LINES,         /* 25 lines inside hashing and read-back verification */
    HDIAG_D_ENTER_DEFERRED,         /* 26 entry checks run AFTER the reveal: screen showing Home, evidence only */
};
#define HDIAG_FIRST_DURATION HDIAG_D_RESIDENT
#define HDIAG_LAST_DURATION  HDIAG_D_LEAVE

/* progress, in order; anything below ENTRY_DONE means partial entry figures */
#define HDIAG_S_RESET       0u
#define HDIAG_S_PRE_IGML    1u
#define HDIAG_S_MENU        2u
#define HDIAG_S_ENTRY_DONE  3u
#define HDIAG_S_LEAVE_OK    4u
#define HDIAG_S_LEAVE_FAIL  5u

/* independent of progress, so a fallback or denial is visible with its stage */
#define HDIAG_F_FALLBACK        1u
#define HDIAG_F_DENIED_GUARD    2u
#define HDIAG_F_DENIED_ADMIT    4u
#define HDIAG_F_DENIED_ENTER    8u
#define HDIAG_F_DEFERRED_MEASURED 16u   /* slot 26 was written by this entry */

/* Address seam: the device uses the raw address, the host oracles map it through
 * their own translator so the production path can be exercised off-target. */
#ifdef HDIAG_HOST
/* Host oracles map every device address through their own translator. Declared
 * here so each translation unit that includes this header gets the prototype. */
uintptr_t homeDisplayHostAddress(uintptr_t a);
#define HDIAG_ADDR(a) homeDisplayHostAddress((uintptr_t)(a))
#endif
#ifndef HDIAG_ADDR
#define HDIAG_ADDR(a) ((uintptr_t)(a))
#endif
#define HDIAG    ((volatile unsigned *)HDIAG_ADDR(HDIAG_BASE))
#define HDIAG_VCOUNT (*(volatile unsigned short *)HDIAG_ADDR(0x04000006u))

static inline int hdiagLive(void) { return HDIAG[HDIAG_W_MAGIC] == HDIAG_MAGIC; }

/* Called once at the earliest point an entry can reach. The sequence survives
 * the clear and increments, so a stale block from a previous entry is obvious. */
static inline void hdiagReset(void) {
    const unsigned seq = hdiagLive() ? HDIAG[HDIAG_W_SEQUENCE] : 0u;
    HDIAG[HDIAG_W_MAGIC] = 0u;                      /* invalid while being rewritten */
    for (unsigned i = 1; i < HDIAG_WORDS; ++i) HDIAG[i] = 0u;
    HDIAG[HDIAG_W_VERSION] = HDIAG_VERSION;
    HDIAG[HDIAG_W_SEQUENCE] = seq + 1u;
    HDIAG[HDIAG_W_STATE] = HDIAG_S_RESET;
    HDIAG[HDIAG_W_CLOCK_LAST] = HDIAG_VCOUNT;
    HDIAG[HDIAG_W_MAGIC] = HDIAG_MAGIC;             /* magic last: a torn block is not valid */
}
static inline void hdiagState(unsigned s) { if (hdiagLive()) HDIAG[HDIAG_W_STATE] = s; }
static inline void hdiagFlag(unsigned f) { if (hdiagLive()) HDIAG[HDIAG_W_FLAGS] |= f; }
/* Tick often: two samples must never be a frame apart or a wrap is lost. */
static inline void hdiagTick(void) {
    if (!hdiagLive()) return;
    const unsigned v = HDIAG_VCOUNT;
    HDIAG[HDIAG_W_CLOCK_LINES] += (v + 263u - HDIAG[HDIAG_W_CLOCK_LAST]) % 263u;
    HDIAG[HDIAG_W_CLOCK_LAST] = v;
}
/* Read the wrap-safe clock. Pair it with hdiagDur to bracket exactly one stage. */
static inline unsigned hdiagNow(void) {
    hdiagTick();
    return hdiagLive() ? HDIAG[HDIAG_W_CLOCK_LINES] : 0u;
}
/* Store one stage's own elapsed lines and record that it was measured, so a
 * genuine zero is distinguishable from a stage that never ran. */
static inline void hdiagDur(unsigned slot, unsigned start) {
    const unsigned now = hdiagNow();
    if (!hdiagLive() || slot >= HDIAG_WORDS) return;
    HDIAG[slot] = now - start;
    if (slot >= HDIAG_FIRST_DURATION && slot <= HDIAG_LAST_DURATION)
        HDIAG[HDIAG_W_MEASURED] |= 1u << (slot - HDIAG_FIRST_DURATION);
}
/* Accumulate one measured span into a running total. Ticks first, so the span
 * it closes cannot have lost a wrap at its own end. */
static inline void hdiagAdd(unsigned slot, unsigned start) {
    const unsigned now = hdiagNow();
    if (!hdiagLive() || slot >= HDIAG_WORDS) return;
    HDIAG[slot] += now - start;
}
static inline void hdiagValue(unsigned slot, unsigned v) {
    if (!hdiagLive() || slot >= HDIAG_WORDS) return;
    HDIAG[slot] = v;
    if (slot >= HDIAG_FIRST_DURATION && slot <= HDIAG_LAST_DURATION)
        HDIAG[HDIAG_W_MEASURED] |= 1u << (slot - HDIAG_FIRST_DURATION);
}
static inline void hdiagCount(unsigned slot, unsigned value) {
    if (hdiagLive() && slot < HDIAG_WORDS) HDIAG[slot] = value;
}
/* Tick every 1024 BYTES of a byte-addressed scan, which is every 256 words. */
#define HDIAG_SCAN_TICK(a) do { if (!((a) & 0x3FFu)) hdiagTick(); } while (0)

#else
/* Fully inert: the arguments name slots that only exist in the diagnostic
 * build, so they must not be referenced here. */
#define hdiagLive()         0
#define hdiagReset()        ((void)0)
#define hdiagState(s)       ((void)0)
#define hdiagFlag(f)        ((void)0)
#define hdiagTick()         ((void)0)
#define hdiagNow()          0u
#define hdiagDur(slot, t)   ((void)(t))   /* references t only: slot names do not exist here */
#define hdiagValue(slot, v) ((void)(v))
#define hdiagAdd(slot, t)   ((void)(t))
#define hdiagCount(s, v)    ((void)0)
#define HDIAG_SCAN_TICK(a)  ((void)0)
#endif
#ifdef HOME_DIAG_ARM7_GATE
/* ---- ARM7 entry-gate block, independent of the ARM9 diagnostic above -------
 * It exists because the ARM9 clock cannot start until the ARM9 is already
 * inside inGameMenu, so every frame the ARM7 entry gate REFUSED is invisible to
 * it, and that prefix has only ever been inferred by subtraction.
 *
 * Every slot is a count of whole frames, bumped at most once per VBlank IRQ
 * from myIrqHandlerVBlank. It is not a sampled clock, so there is no wrap to
 * lose: the event counted and the interval measured are the same event. This is
 * the same correction applied to the hold above.
 *
 * Separately flagged (HOME_DIAG7=1) so this can be built WITHOUT re-enabling the
 * ARM9 stage marks, and hdiagReset() must never reach it: the ARM7 counts spans
 * the ARM9 has not entered yet. */
#define HDIAG7_BASE    (HDIAG_BASE + 0x80u)
#define HDIAG7_MAGIC   0x37414944u   /* 'DIA7' */
#define HDIAG7_VERSION 1u
#define HDIAG7_WORDS   16u

enum {
    HDIAG7_W_MAGIC = 0, HDIAG7_W_VERSION,
    HDIAG7_W_RUN_HOTKEY,    /* 2  frames the hotkey was held at the gate, since the last entry */
    HDIAG7_W_RUN_ACCESS,    /* 3  of those, refused because igmAccessible was clear */
    HDIAG7_W_RUN_WIFI,      /* 4  of those, refused because wifiIrq was set */
    HDIAG7_W_RUN_MUTEX,     /* 5  gate passed but the save mutex was held */
    HDIAG7_W_ENTRIES,       /* 6  entries taken since boot */
    HDIAG7_W_LAST_HOTKEY,   /* 7  the RUN_ slots as they stood at the latest entry */
    HDIAG7_W_LAST_ACCESS,   /* 8 */
    HDIAG7_W_LAST_WIFI,     /* 9 */
    HDIAG7_W_LAST_MUTEX,    /* 10 */
    HDIAG7_W_WIFI_EVER,     /* 11 set once wifiIrq is ever seen true at the gate */
    HDIAG7_W_GATE_FRAMES,   /* 12 VBlank handler passes since init: the denominator */
};

#define HDIAG7 ((volatile unsigned *)HDIAG7_BASE)

/* Lazily initialised: the ARM7 engine has no Home-specific entry point that runs
 * before the gate. Magic is written last, so a torn block is never valid. */
static inline void hdiag7Init(void) {
    if (HDIAG7[HDIAG7_W_MAGIC] == HDIAG7_MAGIC) return;
    for (unsigned i = 0; i < HDIAG7_WORDS; ++i) HDIAG7[i] = 0;
    HDIAG7[HDIAG7_W_VERSION] = HDIAG7_VERSION;
    HDIAG7[HDIAG7_W_MAGIC] = HDIAG7_MAGIC;
}
static inline void hdiag7Bump(unsigned slot) {
    if (HDIAG7[HDIAG7_W_MAGIC] == HDIAG7_MAGIC && slot < HDIAG7_WORDS) HDIAG7[slot] += 1u;
}
static inline void hdiag7Set(unsigned slot, unsigned value) {
    if (HDIAG7[HDIAG7_W_MAGIC] == HDIAG7_MAGIC && slot < HDIAG7_WORDS) HDIAG7[slot] = value;
}
/* Called once, at the instant the gate has passed AND the mutex is held, so the
 * running counts describe exactly the refusal prefix of the entry about to
 * happen. LAST_ slots are meaningless until ENTRIES has advanced. */
static inline void hdiag7Entered(void) {
    if (HDIAG7[HDIAG7_W_MAGIC] != HDIAG7_MAGIC) return;
    HDIAG7[HDIAG7_W_LAST_HOTKEY] = HDIAG7[HDIAG7_W_RUN_HOTKEY];
    HDIAG7[HDIAG7_W_LAST_ACCESS] = HDIAG7[HDIAG7_W_RUN_ACCESS];
    HDIAG7[HDIAG7_W_LAST_WIFI]   = HDIAG7[HDIAG7_W_RUN_WIFI];
    HDIAG7[HDIAG7_W_LAST_MUTEX]  = HDIAG7[HDIAG7_W_RUN_MUTEX];
    HDIAG7[HDIAG7_W_RUN_HOTKEY] = HDIAG7[HDIAG7_W_RUN_ACCESS] = 0u;
    HDIAG7[HDIAG7_W_RUN_WIFI] = HDIAG7[HDIAG7_W_RUN_MUTEX] = 0u;
    HDIAG7[HDIAG7_W_ENTRIES] += 1u;
}
#else
/* Inert: the slot names only exist in the diagnostic build. */
#define hdiag7Init()        ((void)0)
#define hdiag7Bump(slot)    ((void)0)
#define hdiag7Set(s, v)     ((void)0)
#define hdiag7Entered()     ((void)0)
#endif

#endif
