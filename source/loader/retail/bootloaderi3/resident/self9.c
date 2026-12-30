/*
 * self9.c - the battery save of a game in an emulator goes to the card by itself, a moment after the game has stopped changing it. (save9.c compares and
 * writes it when Home opens; a player who switches off, or whose battery is empty, never came there.) First processor.
 *
 * brewSelfTick runs before the program's own handler when a vertical blank stands there (brew.s brewTick9), with interrupts off: so it only ever does a
 * small piece, and one in a picture. It looks at the save memory, 1 KB a picture. Once something is new there and nothing has changed for STILL pictures it copies all of it,
 * a KB a picture, and looks at all of it once more: what has not changed meanwhile was whole when it was copied. The copy goes to the card in the order
 * of home_brewsave.h, a few sectors a picture, written by the other processor (brew7.c); this one never waits for the card.
 *
 * A place that goes on changing (a clock, a game that computes in there) is left out of "nothing has changed", or nothing would ever be written. Then all
 * of the memory is copied in one picture, as a cartridge would have it if the power went then (a millisecond for 32 KB); the rest of the work is done on the
 * copy. That is also what happens after some forty seconds in a game that never leaves the memory alone. What changes all the time is written every half
 * minute, no more often (BUDGET), for the card's sake. What the card does not take is tried again: the copy is still there, and each step may be done twice.
 */
#include <stdbool.h>
#include <stdint.h>
#include "home_brewsave.h"

#define REG32(a) (*(volatile uint32_t *)(a))
#define KEEPER9  ((const volatile KprHeader *)KPR_A9_BASE)

#define SLICE    1024u
#define SLICES   (BSV_MAX / SLICE)
#define STILL    45u                    /* pictures without a change, longer than one round (SLICES / 2) */
#define LONG     600u                   /* it goes on changing: for so long, */
#define STANDS   180u                   /* without a pause like this: longer than STILL and three rounds, which a write needs */
#define TRIES    5u                     /* a step the card has refused, again after AGAIN pictures */
#define AGAIN    120u
#define BUDGET   8u                     /* so many writes at once, then one in BUDGET_BACK pictures */
#define BUDGET_BACK 1800u

extern BrewSave brewSave;                                                   /* save9.c */
extern uint32_t brewQuick(uint32_t at, uint32_t bytes, uint32_t sum);       /* brew.s */
extern uint32_t brewPlace(void);                                            /* save9.c */
extern uint32_t brewPart[128];

volatile BrewJob brewJob __attribute__((aligned(32)));
volatile BrewDone brewDone __attribute__((aligned(32)));

static uint32_t now[SLICES], there[SLICES];     /* the quick sum of each slice: as last seen, and as the card has it */
static uint32_t last[SLICES], begun[SLICES];    /* its last change, and the first of those without a pause between them */
enum { WATCH, COPY, LOOK, TURN, BESIDE, FORM, NOTE, WHOLE, GONE };        /* TURN: the copy is all there; from BESIDE on: what the other processor is writing (FORM: reading) */
static struct { uint32_t picture, step, at, slice, still, time, wrote, waits, budget, clock, sum, quick, first, other, tries, pause; bool doubt; } W;

#ifdef __arm__
__attribute__((target("arm"), noinline)) static void lines(uint32_t from, uint32_t bytes, bool written)     /* to memory; or forgotten here */
{
    for (uint32_t a = from; a < from + bytes; a += 32u)
        if (written) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" : : "r"(a) : "memory");
        else __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" : : "r"(a) : "memory");
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" : : "r"(0) : "memory");
}
__attribute__((target("arm"), noinline)) static void atOnce(uint32_t to, uint32_t from, uint32_t bytes)     /* whole lines */
{
    __asm__ volatile ("1: ldmia %1!, {r3-r10}\n stmia %0!, {r3-r10}\n subs %2, %2, #32\n bhi 1b" : "+r"(to), "+r"(from), "+r"(bytes) : : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "cc", "memory");
}
#else
static void atOnce(uint32_t to, uint32_t from, uint32_t bytes) { for (uint32_t i = 0; i < bytes; i += 4u) REG32(to + i) = REG32(from + i); }
static void lines(uint32_t from, uint32_t bytes, bool written) { (void)from; (void)bytes; (void)written; }
#endif

static void job(uint32_t op, uint32_t file, uint32_t at, uint32_t count, const void *address)
{
    brewJob.op = op;
    brewJob.file = file;
    brewJob.at = at;
    brewJob.count = count;
    brewJob.address = (uint32_t)address;
    lines((uint32_t)&brewJob, sizeof brewJob, true);
    brewJob.seq = brewJob.seq + 1u;
    lines((uint32_t)&brewJob, sizeof brewJob, true);
}

static bool calm(uint32_t i) { return last[i] - begun[i] < LONG || W.time - last[i] > STANDS; }
static uint32_t slices(void) { return (brewSave.bytes + SLICE - 1u) / SLICE; }
static uint32_t length(uint32_t i) { const uint32_t left = brewSave.bytes - i * SLICE; return left < SLICE ? left : SLICE; }

/* The card has what lies at `at` now: from the load, or a visit has seen to it (then something of the picture may want its turn). */
void brewSelfSeen(uint32_t at, bool visit)
{
    for (uint32_t i = 0; i < slices(); ++i) {
        now[i] = there[i] = brewQuick(at + i * SLICE, length(i), 0);
        if (visit) ((void (*)(void))KEEPER9->poll)();
        else last[i] = begun[i] = W.time;
    }
    if (!visit) W.budget = BUDGET;
}

/* A visit begins, and writes by itself what is new. The other processor's last command is over (k7_main.c programBusy), and no other comes.
 * ours: the card is the one the files are on; else nothing goes to it before a visit has found the right one there again. */
void brewSelfStop(bool ours)
{
    if (W.step >= BESIDE) job(0, 0, 0, 0, 0);
    /* The file is half the new one, and the note beside it says so: both have to stay until the file is whole. In the step before that the note may be there
     * or not, only the card knows: if it is, the save it speaks of counts already, and must not be spoilt. In the step behind it the file is whole. */
    if (W.step == NOTE) W.doubt = true;
    if (W.step == WHOLE) brewSave.noted = brewSave.failed = 1;
    W.step = WATCH;
    W.slice = W.still = W.pause = 0;
    if (!ours) {
        brewSave.failed = 1;
        return;
    }
    if (W.doubt) {
        const BsvNote *const note = (const BsvNote *)brewPart;
        if (!((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))KEEPER9->card)(KPR_F_BESIDE, KPR_CARD_READ, BSV_NOTE, 1, (uint32_t)brewPart)
            && note->magic == BSV_MAGIC && note->sum == W.sum) brewSave.noted = brewSave.failed = 1;
    }
    W.doubt = false;
}

static void failed(void)
{
    if (++W.tries < TRIES) {
        W.pause = AGAIN;
        return;
    }
    brewSave.errors++;
    W.doubt = W.step == NOTE;
    if (W.step == WHOLE) brewSave.noted = 1;    /* (behind it the file is whole: the next one goes beside it first) */
    brewSave.failed = 1;                        /* the next visit writes it, or says that it can not; this here rests until then */
    W.step = WATCH;
}
/* the other processor is through with the last piece */
static void next(void)
{
    BsvNote *const note = (BsvNote *)brewPart;
    const uint32_t rows = (brewSave.bytes + 511u) / 512u;
    if (brewDone.status) { failed(); return; }
    if (W.step == BESIDE) {
        lines((uint32_t)brewPart, 512u, false);
        job(KPR_CARD_READ, KPR_F_BESIDE, BSV_FORM, 1, brewPart);
    } else if (W.step == FORM) {
        lines((uint32_t)brewPart, 512u, false);
        if (note->magic || note->bytes != brewSave.bytes) { failed(); return; }
        note->magic = BSV_MAGIC;
        note->sum = W.sum;
        note->check = 0;
        note->check = bsvSum(brewPart, 512u, BSV_SEED, 0);
        lines((uint32_t)brewPart, 512u, true);
        job(KPR_CARD_WRITE, KPR_F_BESIDE, BSV_NOTE, 1, brewPart);
    } else if (W.step == NOTE) {
        job(KPR_CARD_WRITE, KPR_F_SAVE, 0, rows, (const void *)brewSave.copy);
    } else if (W.step == WHOLE) {
        for (uint32_t i = 0; i < 128u; ++i) brewPart[i] = 0;
        lines((uint32_t)brewPart, 512u, true);
        job(KPR_CARD_WRITE, KPR_F_BESIDE, BSV_NOTE, 1, brewPart);
    } else {
        for (uint32_t i = 0; i < slices(); ++i) there[i] = now[i];
        W.waits = W.time;
        brewSave.quick = W.quick;
        brewSave.writes++;
        W.step = WATCH;
        W.slice = W.still = 0;
        return;
    }
    ++W.step;
    W.tries = 0;
}

/* One slice to the copy (or there already), as the file has it (home_brewsave.h, turned), and the sums of all of it on the way */
static void copy(uint32_t i, uint32_t from, uint32_t bytes)
{
    const bool turned = brewSave.kind == BSV_MD;
    const uint32_t to = brewSave.copy + i * SLICE;
    if (!i) { W.sum = BSV_SEED; W.quick = W.other = 0; W.first = REG32(from); }
    W.quick = brewQuick(from, bytes, W.quick);
    for (uint32_t k = 0; k < bytes; k += 4u) {
        const uint32_t w = REG32(from + k);
        W.other |= w ^ W.first;
        REG32(to + k) = turned ? (w & 0x00FF00FFu) << 8 | (w >> 8 & 0x00FF00FFu) : w;
    }
    for (uint32_t k = bytes; k & 511u; k += 4u) REG32(to + k) = 0;      /* (the rest of the last sector) */
    lines(to, SLICE, true);
    W.sum = bsvSum((const uint32_t *)to, bytes, W.sum, 0);
}

/* Is there something the card has not, and may it go there now? How: COPY, slice by slice; TURN, all at once first; WATCH: not now */
static uint32_t due(void)
{
    const bool rarely = W.time - W.wrote >= BUDGET_BACK;
    bool any = false, go = false, moves = false;
    for (uint32_t i = 0; i < slices(); ++i) {
        const bool c = calm(i);
        if (!c) moves = true;
        if (now[i] == there[i]) continue;
        any = true;
        if (rarely || (W.budget && c)) go = true;
    }
    if (!any) W.waits = W.time;
    if (!go) return WATCH;
    if (W.still >= STILL) return moves ? TURN : COPY;
    return W.time - W.waits >= BUDGET_BACK + LONG ? TURN : WATCH;
}
/* The copy is whole: to the card with it. One word all over, an emptied memory: never over a save that is there (save9.c empty) */
static void begin(void)
{
    if (!W.other) {
        for (uint32_t i = 0; i < slices(); ++i) there[i] = now[i];
        W.step = WATCH;
        return;
    }
    if (W.budget) --W.budget;
    W.wrote = W.time;
    W.step = BESIDE;
    W.tries = 0;
    job(KPR_CARD_WRITE, KPR_F_BESIDE, BSV_DATA, (brewSave.bytes + 511u) / 512u, (const void *)brewSave.copy);
}

void brewSelfTick(void)
{
    const BrewSave *const B = &brewSave;
    if (!B->loaded || !B->copy) return;
    lines((uint32_t)&brewDone, sizeof brewDone, false);
    if (brewDone.pictures == W.picture) return;
    W.picture = brewDone.pictures;
    ++W.time;
    if (++W.clock >= BUDGET_BACK) {
        W.clock = 0;
        if (W.budget < BUDGET) ++W.budget;
    }
    if (W.step >= BESIDE) {
        if (W.pause) {
            if (!--W.pause) job(brewJob.op, brewJob.file, brewJob.at, brewJob.count, (const void *)brewJob.address);
            return;
        }
        if (brewDone.seq == brewJob.seq) next();
        return;
    }
    const uint32_t all = slices();
    if (W.step == TURN) {
        const uint32_t i = W.slice, from = B->copy + i * SLICE;
        now[i] = brewQuick(from, length(i), 0);
        copy(i, from, length(i));
        if (++W.slice < all) return;
        W.slice = 0;
        begin();
        return;
    }
    const uint32_t at = B->busy || B->failed || B->noted ? 0u : brewPlace();
    if (!at || at != W.at) {
        W.at = at;
        W.step = WATCH;
        W.slice = W.still = 0;
        if (!at) return;
    }
    ++W.still;
    for (uint32_t n = all > SLICES / 2u ? 2u : 1u; n; --n) {
        const uint32_t i = W.slice, from = at + i * SLICE, bytes = length(i), s = brewQuick(from, bytes, 0);
        if (s != now[i]) {
            if (W.time - last[i] > STANDS) begun[i] = W.time;
            last[i] = W.time;
            now[i] = s;
            W.step = WATCH;
            if (calm(i)) W.still = 0;
        }
        if (W.step == COPY) copy(i, from, bytes);
        if (++W.slice < all) continue;
        W.slice = 0;
        if (W.step == WATCH) {
            W.step = due();
            if (W.step == TURN) atOnce(B->copy, at, B->bytes);
        } else if (W.step == COPY) W.step = LOOK;
        else begin();
        return;
    }
}
