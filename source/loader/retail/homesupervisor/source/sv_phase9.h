/*
 * sv_phase9.h - the ARM9's exact timer phase: measure at the pause, resume N
 * frames later on the same phase. One text for the two programs that hold a
 * game: the supervisor of a DS-mode game (sv_main.c) and the resident part of
 * a program that owns all of the memory (homekeeper/source9/k9_main.c). The includer
 * has HsvState with the fields used here, hsvLink(), turnBack() and clockDown().
 */
#if HOME_TIMER_PHASE
/* ---- The ARM9's exact timer phase (home_supervisor.h, HsvTimerPhase9) --------
 * The ARM7's timers are frozen for exactly the frame shift by ce7; these are
 * the ARM9's. ce9 started a stopwatch at the pause (TM2 at F/1 + TM3 counting
 * its overflows) and let the game's running timers run on. Here, before the
 * guest runs, each of them is measured against the stopwatch (its ticks,
 * sampled in pairs with the stopwatch: its count and the phase of its tick at
 * the pause instant, to the cycle), then stopped; TM0 + TM1 carry the stopwatch
 * through the session, the guest may have TM2/TM3. At the resume, N frames
 * after the pause (N from the ARM7, which counted the session on its own
 * stopwatch), each running timer gets a start edge placed its phase before
 * the pause instant + N x 560190 cycles, with its count then: it counts again
 * exactly as if it had stopped at the pause and started N frames later.
 * The two timing routines run from an ITCM copy (sv_phase.s). The one
 * data-dependent step of the timed write (its NOP sled) is calibrated at the
 * resume, at the game's clock, with the same code (a marker timer started by
 * it); the load spacing is measured: no instruction timing is assumed. */
typedef struct H9Timed { uint32_t sw, lim, target, k, result, shift; uint32_t slot[10]; } H9Timed;
extern const uint32_t hsvPhaseBlock[], hsvPhaseBlockEnd[];
extern uint32_t h9PairRead(uint32_t a, uint32_t b);
extern uint32_t h9Timed(H9Timed *t, uint32_t n, uint32_t mode);

#define H9_FRAME        560190u
#ifndef H9_ITCM                       /* (the keeper has a place of its own choice: k9_main.c) */
#define H9_ITCM         0x01FFFC00u   /* the routines' copy: ITCM offset 0x7C00, seen through the game's
                                         ITCM region (0x01000000, where its own IRQ handler runs; the
                                         supervisor's map covers it too): the start edges now run after
                                         the game's MPU map is back, which does not cover 0x7C00 */
#endif
#define H9_ITCM_WORDS   112u
#define H9_POLL_EARLY(shift) ((shift) == 1u ? 12u : 8u)   /* the timed path's poll stops this many cycles before its
                                                           sample (4 to 7 were seen at 133 MHz: with 6 one edge in four was a
                                                           cycle late): inside the sled's reach (15 or 7 cycles) */
#define H9_APPROACH     40000u        /* the final stopwatch starts at most this many cycles before the first edge */
#define H9_MIN_AHEAD    3000u         /* a resume that is less than this before its first edge is late */
#define H9_EDGE_GAP     160           /* two start edges at least this far apart (one timed write each) */
#define H9_LAST_STEPS   700u          /* H9_BEFORE_EDGES(stopwatch, cycles left), in the hold: what it does right before the first edge takes less */

#ifndef H9_ITCM_SAVE                  /* (32-byte aligned; from h9ItcmIn to h9ItcmOut it is ours) */
static uint32_t h9ItcmSave[H9_ITCM_WORDS] __attribute__((aligned(32)));
#define H9_ITCM_SAVE    h9ItcmSave
#endif
static uint32_t h9ItcmWords;
static bool h9Prepared;
static uint32_t (*h9Pair)(uint32_t, uint32_t);
static uint32_t (*h9T)(H9Timed *, uint32_t, uint32_t);

static volatile HsvTimerPhase9 *htp9Rec(void)
{
    return (volatile HsvTimerPhase9 *)(HSV_LINK_BASE + HSV_TIMER_PHASE9_OFFSET);
}

static uint32_t h9Shift(void) { return (REG16(R_SCFG_CLK) & 1u) ? 2u : 1u; }

/* The routines into ITCM (the game's words kept), and back. ITCM is not
 * cached: a copy is executable at once. */
static bool h9ItcmIn(void)
{
    /* whole 32-byte blocks (the copy back after the start edges is part of
     * the resume's cost: LDM/STM of eight words) */
    const uint32_t words = ((uint32_t)(hsvPhaseBlockEnd - hsvPhaseBlock) + 7u) & ~7u;
    if (words > H9_ITCM_WORDS) return false;
    volatile uint32_t *itcm = (volatile uint32_t *)H9_ITCM;
    hsvCopyBlocks(H9_ITCM_SAVE, itcm, words * 4u);
    hsvCopyBlocks(itcm, hsvPhaseBlock, words * 4u);
    h9ItcmWords = words;
    h9Pair = (uint32_t (*)(uint32_t, uint32_t))(H9_ITCM + ((uint32_t)h9PairRead - (uint32_t)hsvPhaseBlock));
    h9T = (uint32_t (*)(H9Timed *, uint32_t, uint32_t))(H9_ITCM + ((uint32_t)h9Timed - (uint32_t)hsvPhaseBlock));
    return true;
}

static void h9ItcmOut(void)
{
    if (h9ItcmWords) hsvCopyBlocks((volatile uint32_t *)H9_ITCM, H9_ITCM_SAVE, h9ItcmWords * 4u);
    h9ItcmWords = 0;
}

/* A timer the game has stopped, lent to us: counter, reload (read through a
 * start at F/1024, stopped at once) and control noted; left stopped, reload 0.
 * h9GiveBack puts all three back. */
static void h9Borrow(volatile HsvTimerPhase9 *H, uint32_t t)
{
    H->gameCtl[t] = REG16(R_TM_H(t));
    H->gameCnt[t] = REG16(R_TM_L(t));
    REG16(R_TM_H(t)) = 0x0083;
    H->gameRel[t] = REG16(R_TM_L(t));
    REG16(R_TM_H(t)) = 0;
    REG16(R_TM_L(t)) = 0;
}

static void h9GiveBack(volatile HsvTimerPhase9 *H, uint32_t t)
{
    REG16(R_TM_H(t)) = 0;
    REG16(R_TM_L(t)) = H->gameCnt[t];
    REG16(R_TM_H(t)) = 0x0083;
    REG16(R_TM_H(t)) = H->gameCtl[t];
    REG16(R_TM_L(t)) = H->gameRel[t];
}

/* A stopwatch's 32 bits (lo: TMxCNT_L of its low half, the high half next). */
static uint32_t h9Read32(uint32_t lo)
{
    uint16_t hi = REG16(lo + 4u);
    uint16_t l = REG16(lo);
    const uint16_t hi2 = REG16(lo + 4u);
    if (hi2 != hi) { hi = hi2; l = REG16(lo); }
    return ((uint32_t)hi << 16) | l;
}

/* Timer tm's ticks (every P cycles) against the stopwatch TM2 (its 0 is the
 * pause instant): *tau = the instant of a tick, *c1 = the count it made.
 * First three ticks seen coarsely (pairs read in a loop), then single pairs
 * steered by the timed path into what is left of the window; every pair is
 * timed exactly by the stopwatch read beside it. Returns the window's width
 * (1 = exact), or 0 if the timer overflowed during the measure (retry). */
static uint32_t h9Phase(uint32_t tm, uint32_t P, int32_t sld, uint32_t shift, int32_t *tauOut, uint16_t *c1Out)
{
    const uint32_t sw = R_TM_L(2), ta = R_TM_L(tm);
    while (REG16(sw) >= 0x6000u) {}          /* no wrap of the low half while this runs */
    const uint32_t base = h9Read32(sw) & 0xFFFF0000u;
    uint32_t pr = h9Pair(ta, sw);
    uint16_t aPrev = (uint16_t)pr;
    int32_t bPrev = (int32_t)(pr >> 16);
    uint16_t c1 = 0;
    int32_t lo = -0x7FFFFFFF, hi = 0x7FFFFFFF;
    for (uint32_t n = 0; n < 3;) {
        pr = h9Pair(ta, sw);
        const uint16_t a = (uint16_t)pr;
        const int32_t b = (int32_t)(pr >> 16);
        if (b >= 0xC000) return 0x7FFFFFFFu;                  /* begun below 6000, three ticks are 4,100 cycles: a timer that stands (reload FFFF) */
        if (a != aPrev) {
            if ((uint16_t)(a - aPrev) != 1u) return 0;      /* an overflow (reload) or a missed tick */
            if (n == 0) c1 = a;
            const int32_t m = (int32_t)(uint16_t)(a - c1);
            const int32_t l = bPrev - sld + 1 - (int32_t)P * m, h = b - sld - (int32_t)P * m;
            if (l > lo) lo = l;
            if (h < hi) hi = h;
            ++n;
            for (volatile uint32_t d = 0; d < n * 3u; ++d) {}   /* keep the samples off P's grid */
        }
        aPrev = a;
        bPrev = b;
    }
    H9Timed t;
    t.sw = sw;
    t.k = 0;
    t.result = 0;
    t.shift = shift;
    t.slot[0] = ta;
    t.slot[1] = 0;
    t.slot[2] = sw;
    for (uint32_t i = 3; i < 10; ++i) t.slot[i] = 0;
    int32_t delta = 0;
    bool learned = false;
    for (uint32_t k = 0; k < 20 && hi > lo; ++k) {
        const int32_t p = lo + (hi - lo - 1) / 2;         /* is the tick at or before p? */
        const int32_t now = (int32_t)REG16(sw);
        const int32_t m = (int32_t)(((uint32_t)(now + 400 - p) + P - 1u) / P);     /* (p lies behind now) */
        const int32_t want = p + (int32_t)P * m;
        t.target = (uint32_t)(want - delta);
        t.lim = t.target - H9_POLL_EARLY(shift);
        if (t.lim > 0xFFFFu) return 0;                        /* never a wait for what 16 bits do not reach */
        pr = h9T(&t, 1, 1);
        const int32_t ts = (int32_t)(pr >> 16) - sld;       /* the timer's sample instant */
        const int32_t q = (int32_t)(uint16_t)((uint16_t)pr - c1);
        if (q > 0x4000) return 0;                             /* it overflowed since the first tick */
        if (!learned) { delta = ts - (int32_t)t.target; learned = true; }
        const int32_t l = ts - (int32_t)P * q - ((int32_t)P - 1), h = ts - (int32_t)P * q;
        if (l > lo) lo = l;
        if (h < hi) hi = h;
    }
    if (hi < lo) return 0x7FFFFFFFu;                          /* inconsistent: not exact */
    *tauOut = (int32_t)(base + (uint32_t)lo) ;
    *c1Out = c1;
    return (uint32_t)(hi - lo + 1);
}

/* Before the guest runs (the stopwatch still on TM2/TM3): every running game
 * timer measured and stopped at its state at the pause instant, TM0 + TM1 made
 * the session's stopwatch, TM2/TM3 given back. */
static void htp9Measure(HsvState *S)
{
    volatile HsvTimerPhase9 *H = htp9Rec();
    (void)S;
    if (H->magic != HSV_TIMER_PHASE9_MAGIC || H->mode != HSV_TP_MODE_EXACT || H->state != HSV_TP9_PAUSED) return;
    H->lineMeasure = REG16(R_VCOUNT);
    const bool itcm = h9ItcmIn();
    const uint32_t shift = h9Shift();
    uint32_t pr = itcm ? h9Pair(R_TM_L(2), R_TM_L(2)) : 0u;
    const int32_t sld = (int32_t)(uint16_t)((pr >> 16) - pr);  /* (16 bits: the stopwatch may go over between the two reads) */
    H->sld = (uint16_t)sld;
    static const uint16_t periods[4] = { 1u, 64u, 256u, 1024u };
    for (uint32_t t = 0; t < 2; ++t) {
        if (!(H->running & (1u << t))) continue;
        const uint16_t ctl = H->ctl[t];
        const uint32_t P = periods[ctl & 3u];
        int32_t tau = 0;
        uint16_t c1 = 0;
        uint32_t width = 0;
        for (uint32_t tries = 0; itcm && tries < 4 && width == 0; ++tries) width = h9Phase(t, P, sld, shift, &tau, &c1);
        /* stop it; its reload through a start at F/1024 */
        REG16(R_TM_H(t)) = (uint16_t)(ctl & ~0x0080u);
        if (width == 0 || width == 0x7FFFFFFFu) {
            /* not measured: frozen where it stopped (its freeze instant is late,
             * by the time since the pause; never left running) */
            const uint32_t now = h9Read32(R_TM_L(2));
            c1 = REG16(R_TM_L(t));
            tau = (int32_t)now;
            width = 0xFFFFu;
        }
        REG16(R_TM_H(t)) = 0x0083;
        const uint16_t rel = REG16(R_TM_L(t));
        REG16(R_TM_H(t)) = 0;
        if (width != 1u) H->why = HSV_TP_WHY_VERNIER;
        /* its count and phase at the pause instant (the stopwatch's 0): the
         * ticks at tau, tau - P, ...; n of them after 0 */
        const uint32_t n = tau > 0 ? ((uint32_t)tau + P - 1u) / P : 0u;
        const uint32_t W = 0x10000u - rel;
        const uint32_t c1r = (uint32_t)(uint16_t)(c1 - rel);
        const uint32_t cr = (c1r + W - (n % W)) % W;
        H->cV[t] = (uint16_t)(rel + cr);
        H->phi[t] = (uint16_t)(P * n - (uint32_t)tau);
        H->rel[t] = rel;
        H->width[t] = (uint16_t)(width > 0xFFFFu ? 0xFFFFu : width);
        H->tau[t] = tau;
        if (c1r >= W) H->why = HSV_TP_WHY_TM0_OVERFLOW;     /* a count under its reload: not a state we can rebuild */
    }
    /* the session's stopwatch: TM0 at F/1 + TM1 counting its overflows (a
     * timer the game had stopped is lent; a running one was stopped above) */
    for (uint32_t t = 0; t < 2; ++t) if (!(H->running & (1u << t))) h9Borrow(H, t);
    REG16(R_TM_H(1)) = 0;
    REG16(R_TM_L(1)) = 0;
    REG16(R_TM_H(1)) = 0x0084;
    REG16(R_TM_H(0)) = 0;
    REG16(R_TM_L(0)) = 0;
    REG16(R_TM_H(0)) = 0x0080;
    const uint32_t s9 = h9Read32(R_TM_L(2));
    pr = h9Pair(R_TM_L(0), R_TM_L(2));
    uint32_t b = (s9 & 0xFFFF0000u) | (pr >> 16);
    if ((pr >> 16) < (s9 & 0xFFFFu)) b += 0x10000u;           /* the low half wrapped between the reads */
    H->o = b - (uint32_t)sld - (pr & 0xFFFFu);                /* S9 = S9b + o */
    /* TM2/TM3 back to the game (the guest may have them now) */
    h9GiveBack(H, 2);
    h9GiveBack(H, 3);
    if (itcm) h9ItcmOut();
    /* the rig's timer rule reads ce9's record: each running timer as frozen */
    volatile HsvTimers9 *T = (volatile HsvTimers9 *)(HSV_LINK_BASE + HSV_TIMERS9_OFFSET);
    for (uint32_t t = 0; t < 4; ++t) {
        const bool run = (H->running & (1u << t)) != 0;
        T->counter[t] = run ? H->cV[t] : H->gameCnt[t];
        T->reload[t] = run ? H->rel[t] : H->gameRel[t];
        T->control[t] = H->ctl[t];
    }
    H->state = HSV_TP9_MEASURED;
}

/* After the guest: TM2/TM3 are the game's again (the guest may have left
 * them running). */
static void htp9AfterGuest(void)
{
    volatile HsvTimerPhase9 *H = htp9Rec();
    if (H->state != HSV_TP9_MEASURED) return;
    h9GiveBack(H, 2);
    h9GiveBack(H, 3);
}

/* Every running timer counting again at once, with its count at the pause
 * (the resume is not where it should be: not exact). */
static void htp9RestartNow(volatile HsvTimerPhase9 *H)
{
    if (h9ItcmWords) h9ItcmOut();
    h9Prepared = false;
    REG16(R_TM_H(0)) = 0;
    REG16(R_TM_H(1)) = 0;
    for (uint32_t t = 0; t < 2; ++t) {
        if (H->running & (1u << t)) {
            REG16(R_TM_L(t)) = H->cV[t];
            REG16(R_TM_H(t)) = H->ctl[t];
            REG16(R_TM_L(t)) = H->rel[t];
        } else {
            h9GiveBack(H, t);
        }
    }
}

/* IF as at the pause: display flags raised since then acknowledged; timer
 * flags equal to theirs then (an overflow after the freeze instant happens
 * again after the resume). Runs on stopped timers only. */
static void htp9IfFix(volatile HsvTimerPhase9 *H)
{
    const uint32_t want = H->ifAtBurst & 0x7Fu;
    const uint32_t now = REG32(R_IF) & 0x7Fu;
    const uint32_t clear = now & ~want;
    if (clear) REG32(R_IF) = clear;
    for (uint32_t t = 0; t < 2; ++t) {
        const uint32_t bit = 8u << t;
        if (!(H->running & (1u << t))) continue;
        if ((want & bit) && !(REG32(R_IF) & bit)) {          /* lost: raised again by a one-cycle overflow */
            const uint16_t l = REG16(R_TM_L(t));
            REG16(R_TM_H(t)) = 0;
            REG16(R_TM_L(t)) = 0xFFFF;
            REG16(R_TM_H(t)) = 0x00C0;
            for (unsigned i = 0; i < 256 && !(REG32(R_IF) & bit); ++i) {}
            REG16(R_TM_H(t)) = 0;
            REG16(R_TM_L(t)) = l;
        }
    }
}

/* The slow part of the resume, a frame ahead of it (the VBlank before the
 * resume frame, or the start of the resume frame): the game's clock (every
 * timed step below runs at it), the D-cache written back (the slow part of
 * handing the CP15 back; after it only the supervisor's own memory is
 * touched), the routines into ITCM, and the timed write calibrated with
 * itself at this clock (TM3, lent, started by it at F/1; TM2, lent, the
 * stopwatch). Then the resume itself, right after GO, is short: the MKDS ARM9
 * pauses within line 192 of the press frame, so it resumes within line 192
 * of the resume frame, a few hundred cycles after the display is the game's. */
static void clockDown(HsvState *S);
static void htp9Prepare(HsvState *S)
{
    volatile HsvTimerPhase9 *H = htp9Rec();
    if (H->state != HSV_TP9_MEASURED || h9Prepared) return;
    clockDown(S);
    S->clockFlags &= ~HGA_BOOT_CLOCK_133;               /* down once: the exit's clockDown does nothing now */
    hsvDcFlushAll();
    if (!h9ItcmIn()) return;
#ifdef H9_BEFORE_EDGES                                  /* something moves at every line's end there, and would be in the measure: between two */
    for (const uint32_t line = REG16(R_VCOUNT); REG16(R_VCOUNT) == line;) {}
#endif
    const uint32_t shift = h9Shift();
    h9Borrow(H, 2);
    REG16(R_TM_H(2)) = 0x0080;
    uint32_t pr = h9Pair(R_TM_L(2), R_TM_L(2));
    const int32_t sld = (int32_t)(pr >> 16) - (int32_t)(pr & 0xFFFFu);
    h9Borrow(H, 3);
    H9Timed t;
    t.sw = R_TM_L(2);
    t.k = 0;
    t.shift = shift;
    t.result = 0;
    t.target = (uint32_t)REG16(R_TM_L(2)) + 300u;
    t.lim = t.target - H9_POLL_EARLY(shift);
    t.slot[0] = R_TM_H(3);
    t.slot[1] = 0x0080;
    for (uint32_t i = 1; i < 5; ++i) { t.slot[2 * i] = R_TM_L(2); t.slot[2 * i + 1] = 0; }
    h9T(&t, 1, 0);
    pr = h9Pair(R_TM_L(3), R_TM_L(2));
    const int32_t start = (int32_t)(pr >> 16) - (int32_t)(pr & 0xFFFFu) - sld;   /* marker start - TM2's start */
    H->calib = t.result;
    H->k = start - (int32_t)(t.result & 0xFFFFu) - (int32_t)(((t.result >> 16) & 0x7FFFu) >> shift);
    h9GiveBack(H, 3);
    REG16(R_TM_H(2)) = 0;
    h9GiveBack(H, 2);
    h9Prepared = true;
}

/* The resume (after GO, at the game's clock): the start edges. The game's
 * CP15 (MPU map, caches; the D-cache was written back in htp9Prepare), IE
 * and IME go back first: after the last start edge only the ITCM copy's
 * restore and the return are left, so the game's code runs that much sooner
 * after its timers do. */
static void htp9Resume(HsvState *S)
{
    volatile HsvTimerPhase9 *H = htp9Rec();
    HsvLink *L = hsvLink();
    const uint32_t seq = S->lastSeq;
    hsvCp15RestoreGameQuick(S->cp15Game);
    REG32(R_IE) = S->ie;
    REG32(R_IME) = S->ime;                               /* CPSR I is still set: nothing is taken before the return */
    hsvDcInvalidateLine(&L->a7x);
    uint32_t N = L->a7x.exitSeq == seq ? L->a7x.frames : 0u;
#ifdef KPR_PART
    /* the other side has no stopwatch and goes on at the display line it stood at: the next whole number of frames here,
     * unless that moment has just gone by (the pause's own line) */
    if (!N) {
        const uint32_t to = h9Read32(R_TM_L(0)) + H->o + 2u * H9_MIN_AHEAD;
        if (to % H9_FRAME >= 8u * 2130u + 2u * H9_MIN_AHEAD) N = to / H9_FRAME + 1u;
    }
#endif
    if (!N) {
        H->why = HSV_TP_WHY_FRAMES;
        turnBack(S);
        htp9IfFix(H);
        htp9RestartNow(H);
        H->late = H->late + 1;
        H->state = HSV_TP9_RESUMED;
        return;
    }
    H->frames = N;
    /* each running timer's edge, in the session stopwatch's counts (S9 = S9b + o) */
    uint32_t e[2], c[2];
    uint32_t order[2], k = 0;
    for (uint32_t t = 0; t < 2; ++t) {
        if (!(H->running & (1u << t))) continue;
        e[t] = N * H9_FRAME - H->phi[t] - H->o;
        c[t] = H->cV[t];
        order[k++] = t;
    }
    if (k == 2 && (int32_t)(e[order[1]] - e[order[0]]) < 0) { const uint32_t x = order[0]; order[0] = order[1]; order[1] = x; }
    if (k == 2 && (int32_t)(e[order[1]] - e[order[0]]) < H9_EDGE_GAP) {
        /* too close for two timed writes: the later one starts some ticks later
         * with a count that many ticks on (the same timer from then on) */
        static const uint16_t periods[4] = { 1u, 64u, 256u, 1024u };
        const uint32_t j = order[1], P = periods[H->ctl[j] & 3u];
        const uint32_t m = (uint32_t)(H9_EDGE_GAP - (int32_t)(e[j] - e[order[0]]) + (int32_t)P - 1) / P;
        if (c[j] + m <= 0xFFFFu) { e[j] += m * P; c[j] += m; }
        else H->why = HSV_TP_WHY_TM0_OVERFLOW;
    }
    uint32_t now = h9Read32(R_TM_L(0));
    const uint32_t first = k ? e[order[0]] : now + H9_MIN_AHEAD;
    H->lineResume = REG16(R_VCOUNT);
    if (k == 0) {
        /* No timer of the game's to start. The processor still leaves N frames
         * after its own pause, not at once: whenever the ARM7's line had passed
         * (its resume is then in the frame after R: a7x.resumeFrame 1) this side
         * left a whole frame before it, and the game's picture came back one
         * frame ahead of its ARM7 (library-u5: 8 rows the twin comparison never
         * matched; pictures identical at hold - 1 frames). */
        const uint32_t due = N * H9_FRAME - H->o;
#ifdef H9_BEFORE_EDGES
        while ((int32_t)(due - h9Read32(R_TM_L(0))) > 30000 && (int32_t)(due - h9Read32(R_TM_L(0))) <= (int32_t)(2u * H9_FRAME)) {}
        H9_BEFORE_EDGES(R_TM_L(0), (int32_t)(due - 400u - H9_LAST_STEPS - h9Read32(R_TM_L(0))));
#endif
        if (S->turnA) {
            while ((int32_t)(due - h9Read32(R_TM_L(0))) > 400 && (int32_t)(due - h9Read32(R_TM_L(0))) <= (int32_t)(2u * H9_FRAME)) {}
            turnBack(S);
        }
        if ((int32_t)(due - now) > 0 && (int32_t)(due - now) <= (int32_t)(2u * H9_FRAME)) {
            while ((int32_t)(due - h9Read32(R_TM_L(0))) > 0) {}
        } else {
            H->why = HSV_TP_WHY_LATE;
            H->late = H->late + 1;
        }
        htp9IfFix(H);
        htp9RestartNow(H);
        H->state = HSV_TP9_RESUMED;
        return;
    }
    if ((int32_t)(first - now) < (int32_t)H9_MIN_AHEAD || (int32_t)(first - now) > (int32_t)(2u * H9_FRAME)) {
        H->why = HSV_TP_WHY_LATE;
        turnBack(S);
        htp9IfFix(H);
        htp9RestartNow(H);
        H->late = H->late + 1;
        H->state = HSV_TP9_RESUMED;
        return;
    }
    if (!h9Prepared) {
        H->why = HSV_TP_WHY_STATE;
        turnBack(S);
        htp9IfFix(H);
        htp9RestartNow(H);
        H->state = HSV_TP9_RESUMED;
        return;
    }
    while ((int32_t)(first - now) > (int32_t)H9_APPROACH) now = h9Read32(R_TM_L(0));
    const uint32_t shift = h9Shift();
    /* the final stopwatch: TM2 (the game's again: lent once more) at F/1 from
     * 0, placed on the session stopwatch by a pair read */
    h9Borrow(H, 2);
    REG16(R_TM_H(2)) = 0x0080;
    uint32_t pr = h9Pair(R_TM_L(2), R_TM_L(2));
    const int32_t sld = (int32_t)(pr >> 16) - (int32_t)(pr & 0xFFFFu);
    now = h9Read32(R_TM_L(0));
    pr = h9Pair(R_TM_L(2), R_TM_L(0));
    uint32_t b = (now & 0xFFFF0000u) | (pr >> 16);
    if ((pr >> 16) < (now & 0xFFFFu)) b += 0x10000u;
    const uint32_t tm2base = b - (uint32_t)sld - (pr & 0xFFFFu);  /* S9b = TM2 + tm2base */
    H9Timed tw[2];
    /* the session stopwatch stops; each timer gets its count at the pause in
     * its reload register (loaded at its start edge) */
    REG16(R_TM_H(0)) = 0;
    REG16(R_TM_H(1)) = 0;
    for (uint32_t t = 0; t < 2; ++t) if (!(H->running & (1u << t))) h9GiveBack(H, t);
    htp9IfFix(H);
    for (uint32_t i = 0; i < k; ++i) {
        const uint32_t t = order[i];
        REG16(R_TM_L(t)) = (uint16_t)c[t];
        tw[i].sw = R_TM_L(2);
        tw[i].k = (uint32_t)H->k;
        tw[i].shift = shift;
        tw[i].result = 0;
        tw[i].target = e[t] - tm2base;
        tw[i].lim = tw[i].target - (uint32_t)H->k - H9_POLL_EARLY(shift);
        tw[i].slot[0] = R_TM_H(t);
        tw[i].slot[1] = H->ctl[t];
        tw[i].slot[2] = R_TM_L(t);
        tw[i].slot[3] = H->rel[t];
        for (uint32_t s = 2; s < 5; ++s) { tw[i].slot[2 * s] = R_TM_L(2); tw[i].slot[2 * s + 1] = 0; }
    }
    /* the display flags raised since the pause (a VBlank, H-blank or VCOUNT
     * match that came while the ARM9 waited for its edges: MKDS resumes
     * inside line 192, a frame after GO) cleared right after the last edge,
     * not at the fix above, which may run lines earlier: IF is
     * write-1-to-clear, and only the flags that were clear at the pause */
    if (k) {
        tw[k - 1].slot[4] = R_IF;
        tw[k - 1].slot[5] = ~H->ifAtBurst & 0x7u;
        if (S->turnA) {                                       /* turnBack's word in the two spare writes: not a cycle more */
            tw[k - 1].slot[6] = R_DISPCNT_A;
            tw[k - 1].slot[7] = S->turnA & 0xFFFFu;
            tw[k - 1].slot[8] = R_DISPCNT_A + 2u;
            tw[k - 1].slot[9] = S->turnA >> 16;
            S->turnA = 0;
        }
    }
#ifdef H9_BEFORE_EDGES
    H9_BEFORE_EDGES(R_TM_L(2), (int32_t)(tw[0].lim - H9_LAST_STEPS - REG16(R_TM_L(2))));
#endif
    h9T(tw, k, 0);                                            /* the start edges, in order */
    REG16(R_TM_H(2)) = 0;
    h9GiveBack(H, 2);
    h9ItcmOut();
    h9Prepared = false;
    H->exitRes[order[0]] = tw[0].result;
    if (k == 2) H->exitRes[order[1]] = tw[1].result;
    H->exact = H->exact + 1;
    H->state = HSV_TP9_RESUMED;
}
#endif
