/*
 * The keeper's first-processor part (home_keeper.h): the visit from the pause
 * to the resume. It runs under the program's own memory map, on the keeper's
 * stack, with interrupts off, inside the interrupt that found the request.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "home_supervisor.h"
#include "home_keeper.h"
#include "home_title.h"
#include "home_trace.h"
#include "home_lines.h"
#include "sv_watch.h"
#include "k9_state.h"

#define REG8(a)  (*(volatile uint8_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))
#define R_DISPCNT_A   0x04000000u
#define R_DISPSTAT    0x04000004u
#define R_VCOUNT      0x04000006u
#define R_MBRIGHT_A   0x0400006Cu
#define R_MBRIGHT_B   0x0400106Cu
#define R_DISPCAPCNT  0x04000064u
#define R_POWCNT1     0x04000304u
#define R_DMA_CNT(n)  (0x040000B8u + 12u * (n))
#define R_TM_L(n)     (0x04000100u + 4u * (n))
#define R_TM_H(n)     (0x04000102u + 4u * (n))
#define R_IPC_SYNC    0x04000180u
#define R_ROMCTRL     0x040001A4u
#define R_IME         0x04000208u
#define R_IE          0x04000210u
#define R_IF          0x04000214u
#define R_SCFG_CLK    0x04004004u
#define R_NDMA_CNT(n) (0x0400411Cu + 0x1Cu * (n))
#define SIGNAL_LINE   176u          /* the second processor may leave from here on (sv_main.c EXIT_SIGNAL_LINE) */

extern void hsvCp15Read(uint32_t *out);
extern void hsvCp15RestoreGame(const uint32_t *saved);
extern void hsvCp15RestoreGameQuick(const uint32_t *saved);
extern void hsvWatchRegion(uint32_t region, uint32_t word);        /* (sv_watch_abort.s; 11: the rights of the data) */
extern void hsvDcFlushAll(void);
extern void hsvDcInvalidateLine(const volatile void *p);
extern void hsvDcCleanLine(const volatile void *p);
extern void hsvIcInvalidateAll(void);
extern void hsvCopyBlocks(volatile void *dst, const volatile void *src, uint32_t bytes);
extern uint32_t kprSame(const void *page);
extern void kprFill(void *page, uint32_t word);
extern uint32_t kprSum(const void *start, const void *end, uint32_t sum);
extern const HsvCe9Link *kprCe9;

static HsvState state;
extern uint32_t kprOther, kprBelow;   /* KprHeader.other, below */
static uint32_t other(uint32_t step) { return kprOther ? ((uint32_t (*)(uint32_t, HsvState *))kprOther)(step, &state) : 0u; }

static inline HsvLink *hsvLink(void) { return (HsvLink *)HSV_LINK_BASE; }
static void turnBack(HsvState *S) { if (S->turnA) REG32(R_DISPCNT_A) = S->turnA; S->turnA = 0; }
static void clockDown(HsvState *S) { (void)S; }    /* the program's own clock all the while */

/* Where the timing routines run (sv_phase9.h): the instruction memory's last KB, at an address the program's own map allows.
 * Games have all 16 MB of its mirrors; homebrew has 32 KB of them (bootloaderi3/resident/other9.c). */
static uint32_t itcmPlace;
#define H9_ITCM itcmPlace
/* What it holds of the program's meanwhile: where the table of the pages is, which has nothing in it yet when the clocks are read, and nothing any more
 * when they are set (visit: every page is back, and other() has said what it had to say). */
#define H9_ITCM_SAVE ((uint32_t *)KPR_PAGES)
uint32_t kprLend(void) { return other(OTHER_LEND); }                    /* (kprWanted has just read the map) */
uint32_t kprItcmPlace(void) { return itcmPlace; }

#define HW_SMALL __attribute__((noinline))
static void lastLine(uint32_t stopwatch, int32_t left);
#define H9_BEFORE_EDGES lastLine
#include "../../homesupervisor/source/sv_phase9.h"
static bool byLines(void) { return false; }        /* its line effects are noted before this, and in another way (kept_lines.h) */
static bool hsvLinesReady(bool now) { return now; }
#include "../../homesupervisor/source/sv_turn9.h"

/* ---- the record of the last visit (KprBox.record, tests) -------------------- */
enum {
    KR_VISITS, KR_REFUSED, KR_WHY, KR_FRAMES,
    KR_T_FIRST, KR_T_MOVED, KR_T_HELD, KR_T_BACK,       /* ticks of 33.5 MHz since the measure: the first step's pages out; all out; Home over; all back */
    KR_SAME, KR_RAM, KR_CARD, KR_WORDS,                 /* pages by where they went; different words */
    KR_CARD_ERRORS, KR_FREE,                            /* (always 0: the tests know another number there) */
    KR_SUM_BEFORE, KR_SUM_AFTER,
    KR_LINE_IN, KR_LINE_OUT,
    KR_T_LOADED, KR_T_LEFT,                             /* Home's image in memory and looked at; Home over */
    KR_HOME,                                            /* how it ended (HGA_EXIT_*), HSV_KEPT_REFUSED | why, or HOME_* below */
    KR_T_CALLED, KR_T_REST,                             /* Home's supervisor called; it waits for what is left of the second step */
    KR_LINES,                                           /* line effects: lists | why (HLN_*) << 8 | notes << 16 */
    KR_LOOK                                             /* ticks: the look at the card before the first write (cardSame) */
};
#define HOME_READ   0xFFFF0002u     /* its files could not be read */
#define HOME_IMAGE  0xFFFF0003u     /* what was read is no supervisor */
#define HOME_FULL   0xFFFF0004u     /* the card did not take the program's pages */
#define HOME_CARD   0xFFFF0005u     /* the hold's files are not where they were: nothing was written */
#define BOX ((volatile KprBox *)KPR_BOX)

static void answer(uint32_t seq, uint32_t ans)
{
    HsvLink *L = hsvLink();
    L->a9.answer = ans;
    hsvDcCleanLine(&L->a9);
    L->a9.seq = seq;
    hsvDcCleanLine(&L->a9);
}
static void setPhase9(uint32_t phase)
{
    HsvLink *L = hsvLink();
    L->a9.phase = phase;
    hsvDcCleanLine(&L->a9);
}

/* The other processor's half of the rule (sv_main.c arm7Paused): it stands, no save and no card read under way there.
 * It is called again when it does not answer: a program's own handler may have cleared the call together with others.
 * SILENT: it may be in an interrupt of its own that waits for this side (seen: an emulator's, at every display line), so this
 * side must not wait long. The request stands and is taken as soon as the other side has stopped (homeGuestIpcPre9). */
#define ASK_LINES 64u
/* Between two looks: this side is first at the main memory, and the other one's code is there (homeGuestHook.c memoryTake). */
static inline void letItRun(void) { for (unsigned n = 0; n < 64u; ++n) __asm__ volatile (""); }
enum { A7_SILENT, A7_BUSY, A7_QUIET };
static unsigned arm7Paused(uint32_t seq)
{
    HsvLink *L = hsvLink();
    uint16_t last = REG16(R_VCOUNT);
    for (uint32_t lines = 0; lines < ASK_LINES;) {
        hsvDcInvalidateLine(&L->a7x);
        if (L->a7x.pausedSeq == seq) return L->a7x.quiet ? A7_QUIET : A7_BUSY;
        letItRun();
        const uint16_t v = REG16(R_VCOUNT);
        if (v != last) { last = v; if (!(++lines & 15u)) REG16(R_IPC_SYNC) = (uint16_t)((REG16(R_IPC_SYNC) & 0x4F00u) | 0x2000u); }
    }
    return A7_SILENT;
}
static bool arm7Serving(void)
{
    HsvLink *L = hsvLink();
    uint16_t last = REG16(R_VCOUNT);
    for (uint32_t lines = 0; lines < 4u * 263u;) {
        hsvDcInvalidateLine(&L->a7);
        if (L->a7.phase == HSV_A7_SERVING) return true;
        letItRun();
        const uint16_t v = REG16(R_VCOUNT);
        if (v != last) { last = v; ++lines; }
    }
    return false;
}

/* What the card engine hands over in a title that reads no game card: nothing of its is ever at work. */
static volatile int32_t noRead;
static volatile uint8_t noDma;
const HsvCe9Link kprNoCard = { .version = HSV_CE9_LINK_VERSION, .cardReadBusy = &noRead, .isDma = &noDma,
    .sharedAddr = (volatile uint32_t *)0x02FFFA0Cu, .ndsHeader = (const volatile uint8_t *)0x02FFFE00u };

/* ---- the moment --------------------------------------------------------------- */
uint32_t kprWanted(uint32_t back)
{
    state.turnA = 0;
    hsvCp15Read(state.cp15Game);
    if (!hsvWatchState.both) itcmPlace = kprOther ? other(OTHER_PLACE) : 0x01FFFC00u;      /* (while line effects are noted the map is not the program's own: wider) */
    if (!kprCe9) return 0u;
    state.turnTaken = BOX->turnTaken;
    const unsigned o = other(OTHER_MOMENT);
    return o == TURN_NONE ? pauseMoment(&state, back) : o == TURN_TAKE;
}

/* Home shows itself on both screens with both 2D units: a program that has one of them off is about to change that, and
 * is asked again (homeGuestSend). What a unit without power was told can not be read, so it is not switched on here. */
static bool screensOn(void) { return (REG16(R_POWCNT1) & 3u) == 3u; }

/* ---- the display line ---------------------------------------------------------
 * A program that has timers 2 and 3 for itself leaves no stopwatch for its pause (htp9Start). It goes on at the same point of
 * the same display line, so that its clocks and its picture stay in step. All its timers stand meanwhile: timer 0 says how
 * much was left of the line. */
#define LINE_TICKS 2130u
#define LINE_EARLY 1590u                                        /* from the pause to the measure, and from the wait's end to the clocks (measured; emulator only) */
static uint32_t lineLeft;                                       /* 0: the stopwatch knows */
static bool stayed;                                             /* the frame more that the other side takes is over already */
static void ticks(void) { REG16(R_TM_H(0)) = 0; REG16(R_TM_L(0)) = 0; REG16(R_TM_H(0)) = 0x0080; }
static void lineMeasure(HsvState *S)
{
    lineLeft = 0;
    if (htp9Rec()->state == HSV_TP9_PAUSED) return;
    ticks();
    while (REG16(R_VCOUNT) == S->entryLine) {}
    REG16(R_TM_H(0)) = 0;
    lineLeft = (REG16(R_TM_L(0)) % LINE_TICKS) | 1u;
}
/* Called in line 192, with what the program needs back; ticks since line 191 began. Counted from the line before the one it is
 * about, because the way out takes most of a line. */
static void onLine(HsvState *S)
{
    HsvLink *L = hsvLink();
    hsvDcInvalidateLine(&L->a7);
    hsvDcInvalidateLine(&L->a7x);
    /* the other side stood in this blank too and has chosen the next one (homeGuestService.c htpResume) */
    const bool later = !stayed && S->entryLine >= 192u && L->a7.sendLine >= 192u && L->a7x.exitSeq == S->lastSeq && L->a7x.frames && L->a7x.resumeFrame;
    if (later) {
        while (REG16(R_VCOUNT) >= 192u) linesKeep();
        while (REG16(R_VCOUNT) < 191u) linesKeep();
        ticks();
    }
    uint32_t end = 2u * LINE_TICKS - LINE_EARLY - lineLeft;
    if (S->entryLine == 193u) end += LINE_TICKS;
    const bool near = S->entryLine == 192u || S->entryLine == 193u;
    lastLine(R_TM_L(0), (int32_t)(near ? end - H9_LAST_STEPS - REG16(R_TM_L(0)) : 2u * LINE_TICKS));
    if (!near) {
        const uint32_t before = S->entryLine ? S->entryLine - 1u : 262u;
        while (REG16(R_VCOUNT) != before) {}
        ticks();
    }
    while (REG16(R_TM_L(0)) < end) {}
    REG16(R_TM_H(0)) = 0;
}

/* ---- transfers ---------------------------------------------------------------
 * The repeating ones (a display line's or a blank's) are stopped for the visit: they would read memory that is Home's by
 * then. One that is under way and does not repeat ends by itself; the visit waits for it.
 * A real card's is at work while a block is. Between two blocks (the program's interrupt at the end of one starts the next,
 * and can not come now) it stays as it is, all through the visit: it goes on behind the last word it brought, and nobody can
 * ask it where that was. Home and its supervisor take only channels that are off. (Waited for, it never ended: a tap while a
 * game loaded was put off again and again, two pictures without sound each time.) */
static bool cardsOld(uint32_t c) { return ((c >> 27) & 7u) == 5u; }
static bool cardsNew(uint32_t d) { return ((d >> 24) & 31u) == 4u; }
/* One that waits for what never comes (some programs leave a channel armed for good) does not end by itself either: the pause was put off for ever, and the
 * program lost one picture in three to the waiting. After some waits for it in vain it is taken for a repeating one: stopped, and armed again behind the visit.
 * Only those waits count: a press is put off for the other side's reasons, too (a7.retries), and what is really under way then has its whole time. */
#define ARMED_TRIES 4u
static uint32_t armedWaits;
static bool transfersEnd(void)
{
    uint16_t last = REG16(R_VCOUNT);
    for (uint32_t lines = 0; lines < 2u * 263u - 32u;) {         /* (the other side waits two pictures for the answer; clocksStood takes some lines) */
        const bool block = (REG32(R_ROMCTRL) & 0x80800000u) != 0u;     /* under way, or a word of it to be fetched */
        bool busy = false;
        for (unsigned n = 0; n < 4; ++n) {
            const uint32_t c = REG32(R_DMA_CNT(n)), when = (c >> 27) & 7u;
            if ((c & 0x80000000u) && (cardsOld(c) ? block : !((c & (1u << 25)) && when >= 1u && when <= 3u))) busy = true;
            const uint32_t d = REG32(R_NDMA_CNT(n));
            if ((d & 0x80000000u) && (cardsNew(d) ? block : !(d & (1u << 29)))) busy = true;
        }
        if (!busy) return true;
        const uint16_t v = REG16(R_VCOUNT);
        if (v != last) { last = v; ++lines; }
    }
    return false;
}
static void transfersStop(HsvState *S)
{
    for (unsigned n = 0; n < 4; ++n) {
        const uint32_t c = REG32(R_DMA_CNT(n));
        S->dma[n] = (c & 0x80000000u) && !cardsOld(c) ? c : 0u;
        if (S->dma[n]) REG16(R_DMA_CNT(n) + 2u) = (uint16_t)((c >> 16) & 0x7FFFu);
        const uint32_t d = REG32(R_NDMA_CNT(n));
        S->ndma[n] = (d & 0x80000000u) && !cardsNew(d) ? d : 0u;
        if (S->ndma[n]) REG32(R_NDMA_CNT(n)) = d & 0x7FFFFFFFu;
    }
}
static void transfersStart(HsvState *S)
{
    for (unsigned n = 0; n < 4; ++n) {
        if (S->dma[n]) REG16(R_DMA_CNT(n) + 2u) = (uint16_t)(S->dma[n] >> 16);
        if (S->ndma[n]) REG32(R_NDMA_CNT(n)) = S->ndma[n];
    }
}
/* The last steps on the screens, just before the program's clocks go on (sv_phase9.h). A program that was stopped right at the start of a blank goes on
 * a picture after the one in which the second processor hears that it may (a7x.resumeFrame): that picture is drawn without it, too. So its line
 * effects are ours, and its own transfers stand, up to the end of the last line; but no longer than the cycles that are left. */
static HsvState *leaving;
static void lastLine(uint32_t stopwatch, int32_t left)
{
    HsvState *S = leaving;
    if (!S) return;
    leaving = 0;
    const uint16_t from = left > 0 ? REG16(stopwatch) : 0u;
    for (uint32_t v; left > 0 && ((v = REG16(R_VCOUNT)) < 191u || (v == 191u && !(REG16(0x04000004u) & 2u)));)
        if ((uint16_t)(REG16(stopwatch) - from) >= left) break;
    linesFree();
    transfersStart(S);
}
/* The same where the stopwatch had no free pair of timers: the second processor's word alone says which picture it is (sv_main.c stayForArm7Frame). */
static void lastFrame(HsvState *S)
{
    HsvLink *L = hsvLink();
    uint16_t last = REG16(R_VCOUNT);
    for (uint32_t lines = 0; lines < 2u;) {
        hsvDcInvalidateLine(&L->a7x);
        if (L->a7x.exitSeq == S->lastSeq) break;
        const uint16_t v = REG16(R_VCOUNT);
        if (v != last) { last = v; ++lines; }
    }
    if (!stayed && L->a7x.exitSeq == S->lastSeq && L->a7x.frames && L->a7x.resumeFrame == 1u) {
        while (REG16(R_VCOUNT) >= 192u) {}
        while (REG16(R_VCOUNT) < 191u || !(REG16(0x04000004u) & 2u)) {}
    }
    lastLine(0, 0);
    while (REG16(R_VCOUNT) < 192u) {}
}

/* What moves on the screens meanwhile (KprRest). */
void (*kprWaits)(void *);           /* KprHeader.waits */
#define pollNow kprWaits
static void *pollWith;
static inline void poll(void) { if (pollNow) pollNow(pollWith); else linesKeep(); }

/* ---- the card, through the second processor ---------------------------------- */
#define CARD_TRIES 4u
static uint32_t cardSeq;
static uint32_t answered(void);
static void ask(uint32_t op, uint32_t sector, uint32_t count, uint32_t address)
{
    volatile KprBox *B = BOX;
    answered();                     /* one at a time: Home's heap can ask out of an interrupt while a piece of its page is written */
    hsvDcFlushAll();                /* what is written is in memory; no cached line hides what is read */
    B->req.op = op;
    B->req.sector = sector;
    B->req.count = count;
    B->req.address = address;
    hsvDcCleanLine(&B->req);
    B->req.seq = ++cardSeq;
    hsvDcCleanLine(&B->req);
}
static uint32_t answered(void)
{
    volatile KprBox *B = BOX;
    for (;;) {
        hsvDcInvalidateLine(&B->ans);
        if (B->ans.done == cardSeq) return B->ans.status;
        letItRun();
        poll();
    }
}
/* Where place `at` of file f (KPR_F_*) lies on the card, and how many of `count` sectors lie there in a row, for one request. */
static uint32_t piece(uint32_t f, uint32_t at, uint32_t count, uint32_t *sector)
{
    const volatile KprBox *B = BOX;
    if (f == KPR_F_CARD) { *sector = at; return count > KPR_CARD_MAX ? KPR_CARD_MAX : count; }
    for (uint32_t x = B->file[f].first, n = B->file[f].pieces; n; --n, ++x) {
        const uint32_t have = B->extent[x].count;
        if (at >= have) { at -= have; continue; }
        *sector = B->extent[x].sector + at;
        if (count > have - at) count = have - at;
        return count > KPR_CARD_MAX ? KPR_CARD_MAX : count;
    }
    return 0;
}
/* Before anything is written. The start noted the sectors of the hold's files, and the hold goes by them alone: are they still these files'
 * (home_keeper.h KprEntry)? Each one's entry must say what it said then, and the card's list must have the same clusters behind each other.
 * The table of the pages has nothing in it yet: what is read goes there. */
#define LOOK 9u
static uint32_t lookAt, looked;     /* the first of the sectors that are there, how many */
static bool dumb;                   /* the card did not answer, so nothing is known of its files */
static const volatile uint32_t *look(uint32_t sector, uint32_t count)
{
    if (sector - lookAt >= looked) {
        looked = 0;
        for (uint32_t n = 0; ; ++n) {
            if (n == CARD_TRIES) { dumb = true; return 0; }
            ask(KPR_CARD_READ, sector, count, KPR_PAGES);
            if (!answered()) break;
        }
        lookAt = sector;
        looked = count;
    }
    return (const volatile uint32_t *)KPR_PAGES + (sector - lookAt) * 128u;
}
static bool cardSame(void)
{
    const volatile KprBox *B = BOX;
    looked = 0;                     /* (what is there may be another card's by now) */
    dumb = false;
    for (uint32_t f = 0; f < KPR_FILES; ++f) {
        uint32_t left = B->file[f].pieces;
        if (!left) continue;
        if (f != KPR_F_GUEST) {
            const uint32_t is = B->entry[f].is;
            const volatile uint32_t *const s = look(B->entry[f].sector, 1u);
            if (!s || kprEntry(s, is & 15u) != is) return false;
        }
        for (const volatile KprExtent *x = &B->extent[B->file[f].first]; left; --left, ++x) {
            uint32_t c = ((x->sector - B->data) >> B->perShift) + 2u;
            for (uint32_t n = x->count >> B->perShift; n; --n, ++c) {
                const uint32_t at = c << B->wideShift;
                const volatile uint32_t *const s = look(B->list + at / 512u, LOOK);
                if (!s) return false;
                const uint32_t next = B->wideShift == 2u ? s[at % 512u / 4u] & 0x0FFFFFFFu : ((const volatile uint16_t *)s)[at % 512u / 2u];
                if (n == 1u && left == 1u) { if (next < 2u) return false; }     /* (the file may go on: only not free) */
                else if (next != (n > 1u ? c + 1u : ((x[1].sector - B->data) >> B->perShift) + 2u)) return false;
            }
            poll();
        }
    }
    return true;
}
/* All of it at once. 0: done. */
#define file kprFile
uint32_t kprFile(uint32_t f, uint32_t op, uint32_t at, uint32_t count, uint32_t address);
void kprPoll(void);
void kprPoll(void) { poll(); }
uint32_t kprFile(uint32_t f, uint32_t op, uint32_t at, uint32_t count, uint32_t address)
{
    while (count) {
        uint32_t sector, n = piece(f, at, count, &sector), tries = 0;
        if (!n) return 1;
        do {
            if (tries++ == CARD_TRIES) return 1;
            ask(op, sector, n, address);
        } while (answered());
        at += n; count -= n; address += n * 512u;
    }
    return 0;
}

/* ---- the program's memory out of Home's place, and back -----------------------
 * A page's entry: 0 in the top bit: the page that holds it (bits 0-11) and the word that page had (12-14, of the first
 * eight); 2 in the top two bits: a word repeated (its number); 3: its place in the card's file, in pages; E_FILE (home_keeper.h):
 * it is on the card already, in a file of the program's; E_STAY: it is where it was. */
#define PAGES   ((uint16_t *)KPR_PAGES)
#define E_WORD  0x8000u
#define E_CARD  0xC000u
#define E_MOVE  0xFFFFu             /* (no page elsewhere is left: hostNext) */
#define WORDS   64u
static uint32_t word[WORDS], words;

typedef struct Span { uint32_t start, end; } Span;
static const Span place[2] = { { KPR_LO_START, KPR_LO_END }, { KPR_HI_START, KPR_HI_END } };
#define EACH_PAGE(i, p) \
    for (uint32_t i = 0, s_ = 0, p = place[0].start; s_ < 2u; ++i, p += KPR_PAGE, \
         (p == place[s_].end ? (++s_ < 2u ? (void)(p = place[s_].start) : (void)0) : (void)0))
static uint16_t *entry(uint32_t p)
{
    return PAGES + (p < KPR_LO_END ? p - KPR_LO_START : p - KPR_HI_START + (KPR_LO_END - KPR_LO_START)) / KPR_PAGE;
}

static uint32_t wordNumber(uint32_t w, uint32_t most)
{
    for (uint32_t k = 0; k < words; ++k) if (word[k] == w) return k < most ? k : WORDS;
    if (words >= most) return WORDS;
    word[words] = w;
    return words++;
}
/* p, or the first page behind it that Home does not need */
_Static_assert(offsetof(KprBox, late) == offsetof(KprBox, early) + sizeof(KprRange) * KPR_EARLY, "one list");
static uint32_t notHomes(uint32_t p)
{
    const volatile KprRange *r = BOX->early;
    for (unsigned n = 0; n < KPR_EARLY + KPR_LATE;)
        if (p - r[n].start < r[n].end - r[n].start) { p = r[n].end; n = 0; }
        else ++n;
    return p;
}
static uint32_t hostAt;
/* the next page elsewhere that is one word repeated: its entry, or E_MOVE when there is none left. Not where the program's
 * data memory (DTCM) lies over the main memory during the visit: what is written there is not what is read afterwards. */
static uint32_t hostNext(void)
{
    const uint32_t over = hsvDtcmVisit(state.cp15Game[14]) & 0xFFFFF000u;
    while ((hostAt = notHomes(hostAt)) < (kprBelow ? kprBelow : KPR_BASE)) {
        const uint32_t p = hostAt;
        hostAt = p + KPR_PAGE;
        if (p - over < HSV_DTCM_BYTES) continue;
        if (!kprSame((const void *)p)) continue;
        const uint32_t k = wordNumber(REG32(p), 8u);
        if (k < 8u) return ((p - 0x02000000u) / KPR_PAGE) | (k << 12);
    }
    return E_MOVE;
}
static uint32_t same, ram, onCard;
extern uint32_t kprFiled;           /* KprHeader.filed */
/* The pages that find no room in memory go to the card, those in a row together; they stay where they were if it fails. */
static struct { uint32_t start, run, bad; } out;
static void outWrite(void)
{
    if (!out.run) return;
    if (file(KPR_F_SWAP, KPR_CARD_WRITE, (*entry(out.start) & 0x3FFFu) * 8u, out.run * 8u, out.start)) {
        out.bad = 1;
        onCard -= out.run;          /* (the last places given: they are free again) */
        for (uint32_t n = 0; n < out.run; ++n) *entry(out.start + n * KPR_PAGE) = E_STAY;
    }
    out.run = 0;
}
/* One page out. False: it needs the card, which is not to be waited for now. */
static bool pageOut(uint32_t p, bool wait)
{
    uint16_t *e = entry(p);
    if (*e != E_STAY) return true;
    const uint32_t k = kprSame((const void *)p) ? wordNumber(REG32(p), WORDS) : WORDS;
    if (k < WORDS) { *e = (uint16_t)(E_WORD | k); ++same; return true; }
    const uint32_t h = hostNext();
    if (h != E_MOVE) {
        hsvCopyBlocks((volatile void *)(0x02000000u + (h & 0xFFFu) * KPR_PAGE), (const volatile void *)p, KPR_PAGE);
        *e = (uint16_t)h;
        ++ram;
        return true;
    }
    if (kprFiled && ((uint32_t (*)(uint32_t))kprFiled)(p)) { *e = E_FILE; return true; }     /* (behind the room in memory: what Home uses of these has to come from the card again) */
    if (!wait) return false;
    if (out.run && (out.start + out.run * KPR_PAGE != p || out.run == KPR_CARD_MAX / 8u)) outWrite();
    if (!out.run) out.start = p;
    ++out.run;
    *e = (uint16_t)(E_CARD | onCard++);
    return true;
}
/* The first step: what the supervisor needs. */
static void firstOut(void)
{
    words = same = ram = onCard = 0;
    hostAt = 0x02000000u;
    out.run = out.bad = 0;
    EACH_PAGE(i, p) PAGES[i] = E_STAY;
    for (unsigned n = 0; n < KPR_EARLY; ++n)
        for (uint32_t q = BOX->early[n].start; q < BOX->early[n].end; q += KPR_PAGE) { pageOut(q, true); poll(); }
    outWrite();
}
/* What is back has no entry any more (E_STAY). A page the card did not give needs another round, and by then the place where another
 * one waited is the program's own again: nothing may be fetched there twice. */
static uint32_t cardBack(uint32_t first, uint32_t at, uint32_t run)
{
    if (file(KPR_F_SWAP, KPR_CARD_READ, at * 8u, run * 8u, first)) return 1;
    for (; run; --run, first += KPR_PAGE) *entry(first) = E_STAY;
    return 0;
}
static uint32_t moveBack(void)
{
    uint32_t bad = 0, first = 0, at = 0, run = 0;
    EACH_PAGE(i, p) {
        const uint32_t e = PAGES[i];
        poll();
        if (e >= E_FILE) continue;
        if (e >= E_CARD) {
            const uint32_t n = e & 0x3FFFu;
            if (run && (first + run * KPR_PAGE != p || at + run != n || run == KPR_CARD_MAX / 8u)) {
                bad |= cardBack(first, at, run);
                run = 0;
            }
            if (!run) { first = p; at = n; }
            ++run;
            continue;
        }
        if (e >= E_WORD) {
            kprFill((void *)p, word[e & 0x3FFFu]);
        } else {
            void *h = (void *)(0x02000000u + (e & 0xFFFu) * KPR_PAGE);
            hsvCopyBlocks((volatile void *)p, h, KPR_PAGE);
            kprFill(h, word[e >> 12]);
        }
        PAGES[i] = E_STAY;
    }
    if (run) bad |= cardBack(first, at, run);
    return bad | other(OTHER_FILED);
}

static void waitFrames9(uint32_t n)
{
    for (; n; --n) {
        while (REG16(R_VCOUNT) >= 192u) {}
        while (REG16(R_VCOUNT) < 192u) {}
    }
}
#if KPR_CHECK
static uint32_t sumAll(void)
{
    uint32_t sum = 0;
    for (uint32_t p = 0x02000000u; p < KPR_BASE; p += KPR_PAGE) { sum = kprSum((const void *)p, (const void *)(p + KPR_PAGE), sum); poll(); }
    return sum;
}
#endif

/* ---- Home ---------------------------------------------------------------------
 * Its files into the place that is empty now, its supervisor called as a DS-mode game's card engine calls it, the second
 * processor serving it meanwhile. The supervisor is the DS mode's, built for a visit inside this hold (HSV_KEPT): it puts
 * the program's picture aside, runs Home, and gives the picture back; the clocks and the memory are this part's. */
#define INSTALL ((const HsvInstall *)(HSV_LINK_BASE + HSV_INSTALL_OFFSET))
static void zero(uint32_t start, uint32_t end)
{
    for (; start < end; start += 4u) {
        *(uint32_t *)start = 0;
        if (!(start & 0xFFCu)) poll();
    }
}
/* ---- the second step (KprStep, KprRest) ----------------------------------------
 * The rest of Home's place is emptied page by page, Home's image comes from the card behind that, as soon as there is room
 * for a piece, and is summed: quickly, where its header says that sum, too; otherwise with the CRC-32 it names at the first visit. */
static struct {
    bool on;
    uint32_t range, page;           /* the next page to go (KprBox.late); 0: all are out */
    uint32_t got, asked, tries;     /* the image is here up to there; sectors on their way; how often in vain */
    uint32_t at, sum;               /* summed up to there */
    uint32_t bad;
} R;
static uint32_t crc, imageSum;      /* the quicker sum; 0: not known yet */
static uint32_t ready[KPR_LATE];    /* each of the later ranges is Home's up to there (KprBox.first) */
#define IMAGE_END (HGA_GUEST_BASE + ((INSTALL->guestBytes + 511u) & ~511u))
#define CRC_TABLE ((uint32_t *)(BOX->late[0].end - KPR_PAGE))   /* the page behind the image */
static void crcTable(void)
{
    for (uint32_t i = 0; i < 256u; ++i) {
        uint32_t c = i;
        for (unsigned k = 0; k < 8u; ++k) c = c & 1u ? c >> 1 ^ 0xEDB88320u : c >> 1;
        CRC_TABLE[i] = c;
    }
}
static uint32_t crcOf(uint32_t p, uint32_t end, uint32_t c)
{
    const uint32_t *const T = CRC_TABLE, word = HGA_GUEST_BASE + offsetof(HomeGuestHeader, imageCrc32);
    for (; p < end; p += 4u) {
        c ^= p == word ? 0u : *(const uint32_t *)p;     /* (its own place counts as 0) */
        c = T[c & 255u] ^ c >> 8; c = T[c & 255u] ^ c >> 8; c = T[c & 255u] ^ c >> 8; c = T[c & 255u] ^ c >> 8;
    }
    return c;
}
/* The piece on its way: is it here? */
static void arrived(void)
{
    hsvDcInvalidateLine(&BOX->ans);
    if (BOX->ans.done != cardSeq) return;
    const uint32_t failed = BOX->ans.status;
    if (BOX->pageLeft) {            /* Home's page (without it the visit is as it was before there was one) */
        if (failed) BOX->page = BOX->pageLeft = 0;
        else BOX->pageLeft -= R.asked;
    }
    else if (!failed) { R.got += R.asked * 512u; R.tries = 0; }
    else if (++R.tries == CARD_TRIES) R.bad = 1;
    R.asked = 0;
}
static bool step(bool wait)         /* false: nothing is left to do */
{
    if (R.asked) arrived();
    if (R.bad) {
        if (!R.asked) BOX->pageLeft = BOX->page = 0;            /* (nobody waits for it any more) */
        return R.asked != 0;
    }
    const uint32_t end = IMAGE_END;
    if (!R.asked && R.got < end) {
        uint32_t f = KPR_F_GUEST, to = R.got, at = (to - HGA_GUEST_BASE) / 512u, left = (end - to) / 512u;
        uint32_t room = R.page && !R.range ? R.page : end;
        if (out.run && out.start - HGA_GUEST_BASE < room - HGA_GUEST_BASE) room = out.start;
        if (BOX->pageLeft) {        /* Home's page first: its place is empty, the image's is not yet */
            f = KPR_F_SWAP;
            left = BOX->pageLeft;
            at = KPR_PAGE_AT + KPR_PAGE_SECTORS - left;
            room = KPR_PAGE_TO + KPR_PAGE_SECTORS * 512u;
            to = room - left * 512u;
        }
        uint32_t sector, n = piece(f, at, left, &sector);
        if (!n) R.bad = 1;
        else if (to + n * 512u <= room) {
            ask(KPR_CARD_READ, sector, n, to);
            R.asked = n;
        }
    }
    if (R.page) {
        const uint32_t p = R.page;
        if (!pageOut(p, false)) {   /* it goes to the card: one request at a time */
            if (!wait) return true;
            while (R.asked) { arrived(); poll(); }
            pageOut(p, true);
        }
        R.page = p + KPR_PAGE;
        while (R.page >= ready[R.range]) {
            if (++R.range == KPR_LATE) { R.page = 0; break; }
            R.page = BOX->late[R.range].start;
        }
        if (!R.page) {
            if (out.run) {
                while (R.asked) { arrived(); poll(); }
                outWrite();
            }
            if (!imageSum) crcTable();
        }
        if (out.bad) R.bad = 1;
        return true;
    }
    if (R.at < R.got) {
        const uint32_t to = R.got - R.at > 0x1000u ? R.at + 0x1000u : R.got;
        if (!imageSum) {
            const uint32_t last = HGA_GUEST_BASE + INSTALL->guestBytes;
            crc = crcOf(R.at, to < last ? to : last, crc);
        }
        R.sum = kprSum((const void *)(R.at == HGA_GUEST_BASE ? R.at + sizeof(HomeGuestHeader) : R.at), (const void *)to, R.sum);
        R.at = to;
        return true;
    }
    return R.asked != 0 || R.got < end;
}
static void stepWait(void) { if (R.on) step(false); }
static void counted(uint32_t *rec)
{
    rec[KR_SAME] = same;
    rec[KR_RAM] = ram;
    rec[KR_CARD] = onCard;
    rec[KR_WORDS] = words;
}
/* Later: the guest's heap grows (homeGuestAbi.h section 3c). Not page by page, or it would ask for each. */
static uint32_t lend(uint32_t end)
{
    const unsigned n = end <= KPR_LO_END ? 2u : 1u;
    const uint32_t most = BOX->late[n].end;
    if (end > most) return 0;
    if (end > ready[n]) {
        end = (end + 0xFFFFu) & ~0xFFFFu;
        if (end > most) end = most;
        out.bad = 0;
        for (uint32_t p = ready[n]; p < end; p += KPR_PAGE) { pageOut(p, true); poll(); }
        outWrite();
        if (out.bad) return 0;
        ready[n] = end;
    }
    return ready[n];
}
static uint32_t stepRest(void (*with)(void *), void *what)
{
    uint32_t *rec = (uint32_t *)BOX->record;
    pollNow = with;
    pollWith = what;
    if (!R.on) {
        const uint32_t there = lend((uint32_t)what);
        pollNow = 0;
        return there;
    }
    rec[KR_T_REST] = h9Read32(R_TM_L(0));
    while (step(true)) {
        if (!R.page && !rec[KR_T_MOVED]) rec[KR_T_MOVED] = h9Read32(R_TM_L(0));
        poll();
    }
    R.on = false;
    pollNow = 0;
    if (!R.bad && !imageSum && ~crc == INSTALL->guestCrc32) imageSum = R.sum | 1u;
    hsvDcFlushAll();
    hsvIcInvalidateAll();           /* the program may have run code at these addresses */
    rec[KR_T_LOADED] = h9Read32(R_TM_L(0));
    counted(rec);
    rec[KR_CARD_ERRORS] += R.bad;
    if (imageSum != (R.sum | 1u)) R.bad = 1;
    return !R.bad;
}

static uint32_t home(HsvState *S, uint32_t *rec)
{
    static HsvCe9Link link;
    volatile KprBox *B = BOX;
    if (file(KPR_F_SWAP, KPR_CARD_READ, KPR_STAND_AT, KPR_STAND_SECTORS, KPR_STAND_START) ||
        file(KPR_F_SWAP, KPR_CARD_READ, KPR_SV_AT, (INSTALL->supervisorBytes + 511u) / 512u, HSV_BASE)) return HOME_READ;
    for (unsigned n = 0; n < 2u; ++n) {                 /* what the supervisor goes by in the guest's image */
        const uint32_t from = B->early[n].start, bytes = B->early[n].end - from;
        if (bytes && file(KPR_F_GUEST, KPR_CARD_READ, (from - HGA_GUEST_BASE) / 512u, bytes / 512u, from)) return HOME_READ;
    }
    const HsvImageHeader *h = (const HsvImageHeader *)HSV_BASE;
    if (h->magic != HSV_IMAGE_MAGIC || h->version != HSV_IMAGE_VERSION || h->bssStart != HSV_BSS_BASE || h->bssEnd > B->early[5].end ||
        h->enter - HSV_BASE >= h->imageBytes) return HOME_IMAGE;
    for (uint32_t o = 0; o < 0x1000u; o += 4u) *(uint32_t *)(KPR_VISIT_LINK + o) = *(const uint32_t *)(KPR_LINK + o);
    zero(HSV_BSS_BASE, h->bssEnd);
    zero(HSV_HW_WORDS, HSV_HW_END);
    HgtStore *t = (HgtStore *)HGT_STORE;
    if (B->traceNext) t->next = B->traceNext == KPR_TRACE_OFF ? 0u : B->traceNext;
    B->turnA = S->turnA;
    B->step = stepWait;
    B->rest = stepRest;
    R.on = true;
    R.range = 0;
    R.page = B->late[0].start;
    R.got = R.at = HGA_GUEST_BASE;
    R.asked = R.tries = R.sum = R.bad = 0;
    const HomeGuestHeader *g = (const HomeGuestHeader *)HGA_GUEST_BASE;
    B->pageLeft = g->flags & HGA_GUEST_F_PAGE ? B->page : 0u;   /* (a Home that knows nothing of it: nobody waits before that place is used) */
    crc = 0xFFFFFFFFu;
    if (!imageSum && g->imageSum && g->imageCrc32 == INSTALL->guestCrc32) imageSum = g->imageSum | 1u;
    for (unsigned n = 0; n < KPR_LATE; ++n) {
        const uint32_t start = B->late[n].start, most = B->late[n].end - start, first = n ? B->first[n - 1u] * KPR_PAGE : most;
        ready[n] = start + (first < most ? first : most);
    }
    for (unsigned i = 0; i < sizeof link / 4u; ++i)     /* the card engine as it is, but for its card store: Home gets none of that */
        ((volatile uint32_t *)&link)[i] = ((const uint32_t *)kprCe9)[i];
    link.cacheSlots = 0;
    link.stands = 0;
    rec[KR_T_CALLED] = h9Read32(R_TM_L(0));
    ask(KPR_HOME, 0, 0, 0);         /* (writes back all the above) */
    hsvIcInvalidateAll();           /* the program may have run code at these addresses */
    const uint32_t mine = cardSeq;      /* (R.asked is 0: the numbers that follow are the second step's) */
    do { hsvDcInvalidateLine(&B->ans); poll(); } while (B->ans.home != mine);
    linesPause(true);
    const uint32_t code = ((uint32_t (*)(const HsvCe9Link *))h->enter)(&link);
    linesPause(false);
    R.on = false;
    pollNow = 0;                    /* (Home may have been stopped while it waited for more memory) */
    hsvDcFlushAll();
    do { hsvDcInvalidateLine(&B->ans); poll(); } while (B->ans.over != mine);   /* the second processor is through with it: its memory may go */
    answered();                     /* the second step broke off (the card): nothing of the image may come in later, */
    if (out.run) outWrite();        /* and pages that were still to be written are written now, or stay where they are */
    counted(rec);
    hsvIcInvalidateAll();
    B->traceNext = t->next ? t->next : KPR_TRACE_OFF;
    htp9AfterGuest();
    rec[KR_T_LEFT] = h9Read32(R_TM_L(0));
    return code;
}

static void visit(HsvState *S)
{
    uint32_t *rec = (uint32_t *)BOX->record;
    rec[KR_VISITS]++;
    rec[KR_CARD_ERRORS] = 0;
    rec[KR_LINE_IN] = S->entryLine;
    S->ime = REG32(R_IME);
    REG32(R_IME) = 0;
    S->ie = REG32(R_IE);
    S->ifEntry = REG32(R_IF);
    S->mbA = REG16(R_MBRIGHT_A);
    S->mbB = REG16(R_MBRIGHT_B);
    transfersStop(S);
    REG32(R_IE) = 0;
    htp9Measure(S);
    other(OTHER_OUT);
    const uint32_t before = h9Read32(R_TM_L(0));
    const bool ours = cardSame();
    rec[KR_LOOK] = h9Read32(R_TM_L(0)) - before;
    if (ours) other(OTHER_STILL);
    other(ours ? OTHER_SAVE : dumb ? OTHER_DUMB : OTHER_SAY);
    linesHold(S->dma, S->lastSeq);  /* (from here on something moves at every line's end: a measure is taken between two) */
#if KPR_CHECK
    rec[KR_SUM_BEFORE] = sumAll();
#endif
    rec[KR_T_MOVED] = 0;
    rec[KR_LINES] = linesNumbers();
    if (ours) { firstOut(); rec[KR_CARD_ERRORS] += out.bad; }
    else EACH_PAGE(i, p) PAGES[i] = E_STAY;
    rec[KR_T_FIRST] = h9Read32(R_TM_L(0));
    R.bad = 0;
    rec[KR_HOME] = !ours ? HOME_CARD : out.bad ? HOME_FULL : home(S, rec);     /* the program's picture stands until Home puts it aside */
    rec[KR_T_HELD] = h9Read32(R_TM_L(0));
    /* A page the card does not give back: the program can not go on without it. */
    for (unsigned n = 0; moveBack(); ++n) {
        rec[KR_CARD_ERRORS]++;
        if (n == 4u) { ask(KPR_LEAVE, 0, 0, 0); answered(); }
        waitFrames9(60);
    }
    hsvIcInvalidateAll();           /* what ran at these addresses meanwhile was not the program's */
    if (R.bad || (rec[KR_HOME] >= HOME_READ && rec[KR_HOME] <= HOME_FULL)) {        /* (R.bad: the second step broke off, Home gave back at once) */
        linesOff();                 /* (the words have the lower screen for themselves) */
        other(OTHER_DEAD);
        linesPause(false);
    }
    rec[KR_T_BACK] = h9Read32(R_TM_L(0));
#if KPR_CHECK
    rec[KR_SUM_AFTER] = sumAll();
#endif

    /* the way back (sv_main.c handBackNoTakeover and session's end): R is this frame if its signal line is still ahead */
    htp9Prepare(S);
    linesEnding();
    const bool o = other(OTHER_HIDDEN);
    if (o || REG16(R_VCOUNT) >= SIGNAL_LINE) {
        while (REG16(R_VCOUNT) < 192u) linesKeep();
        while (REG16(R_VCOUNT) >= 192u) linesKeep();
    }
    setPhase9(HSV_A9_GO);
    stayed = o && other(OTHER_LATER);
    if (stayed) {
        while (REG16(R_VCOUNT) < 192u) linesKeep();
        while (REG16(R_VCOUNT) >= 192u) linesKeep();
    }
    if (o) other(OTHER_SHOWN);
    while (REG16(R_VCOUNT) < 191u) linesKeep();
    if (lineLeft) ticks();
    if (o) other(OTHER_LAST);
    while (REG16(R_VCOUNT) < 192u) linesKeep();
    if (o) other(OTHER_BACK);
    linesKeep();                    /* (there may be one more picture: lastLine) */
    leaving = S;
    REG16(R_MBRIGHT_A) = (uint16_t)S->mbA;
    REG16(R_MBRIGHT_B) = (uint16_t)S->mbB;
    S->sessions++;
    HsvLink *L = hsvLink();
    L->a9.sessions = S->sessions;
    hsvDcCleanLine(&L->a9);
    if (htp9Rec()->state == HSV_TP9_MEASURED) {
        htp9Resume(S);
        lastLine(0, 0);             /* (it had no time to wait) */
        rec[KR_FRAMES] = htp9Rec()->frames;
        rec[KR_LINE_OUT] = REG16(R_VCOUNT);
        return;
    }
    if (lineLeft) onLine(S);
    hsvCp15RestoreGame(S->cp15Game);
    if (!lineLeft) lastFrame(S);
    turnBack(S);
    const uint32_t clear = REG32(R_IF) & ~S->ifEntry & 7u;
    if (clear) REG32(R_IF) = clear;
    rec[KR_LINE_OUT] = REG16(R_VCOUNT);
    REG32(R_IE) = S->ie;
    REG32(R_IME) = S->ime;
}

/* A program may have closed a part of the memory to itself, the second processor's say (the console's own menu does). The visit looks at all of it and
 * puts pages everywhere: what may not be written is opened, until the program's map comes back at the end (hsvCp15RestoreGame). Not among the hardware's
 * registers: one closed page there is the watch's, and Home's supervisor looks whether it still is. */
static void openMemory(const uint32_t *cp15)
{
    uint32_t rights = cp15[12];
    for (uint32_t n = 0; n < 8u; ++n)
        if ((cp15[1u + n] & 1u) && cp15[1u + n] >> 24 != 4u && (rights >> (4u * n) & 15u) - 1u >= 3u)
            rights = (rights & ~(15u << (4u * n))) | 1u << (4u * n);
    hsvWatchRegion(11u, rights);
}

/* A program with vectors of its own has them low: the BIOS's are used for the visit, its own come back with cp15Game. */
__attribute__((target("arm"), noinline)) static void control9(uint32_t c1) { __asm__ volatile ("mcr p15, 0, %0, c1, c0, 0" : : "r"(c1)); }

/* The console's own menu is about to start a program (k7_main.c, startWatch): it goes no further. Both screens go to white, and the second
 * processor restarts the console. */
void kprStarting(void)
{
    const uint32_t header = BOX->starts;
    if (!header || !homeTitleThere(header)) return;
    REG32(0x04000208u) = 0u;
    for (uint32_t a = 0; a < 0x1000u; a += 32u) hsvDcCleanLine((const volatile void *)(header + a));   /* the other side reads the title there */
    const uint32_t now = REG16(0x0400006Cu);
    for (uint32_t level = now >> 14 == 1u ? now & 31u : 0u; level <= 16u; ++level) {
        while (REG16(R_VCOUNT) == 192u) {}
        while (REG16(R_VCOUNT) != 192u) {}
        REG16(0x0400006Cu) = REG16(0x0400106Cu) = (uint16_t)(0x4000u | level);
    }
    for (;;) {}
}

/* It is not to be now, and the other side's clocks and the sound stood while that was found out: so did these. (They ran on, by two pictures
 * each time a transfer took too long, and stayed that much ahead of the sound.) */
static void clocksStood(HsvState *S)
{
    volatile HsvTimerPhase9 *H = htp9Rec();
    htp9Measure(S);
    if (H->state != HSV_TP9_MEASURED) return;       /* (they really stood: homeGuestTimersFreeze) */
    htp9IfFix(H);
    htp9RestartNow(H);
    H->state = HSV_TP9_RESUMED;
}

/* From homeGuestIpcPre9 (homeGuestHook.c): the clocks of this side stand, the other side was asked to stand too. */
uint32_t kprEnter(void)
{
    HsvState *S = &state;
    S->entryLine = REG16(R_VCOUNT);
    HsvLink *L = hsvLink();
    hsvDcInvalidateLine(&L->a7);
    const uint32_t seq = L->a7.seq;
    if (L->a7.magic != HSV_LINK_MAGIC || L->a7.phase != HSV_A7_REQUEST || seq == S->lastSeq) return HSV_RET_DECLINED;
    lineMeasure(S);
    const unsigned seven = arm7Paused(seq);
    if (seven == A7_SILENT) return HSV_RET_DECLINED;
    S->lastSeq = seq;
    if (!L->a7.retries) armedWaits = 0;
    if (seven == A7_BUSY || !screensOn() || (!transfersEnd() && ++armedWaits <= ARMED_TRIES)) {
        if (seven != A7_BUSY) clocksStood(S);
        answer(seq, HSV_ANS_DEFERRED);
        return HSV_RET_HANDLED;
    }
    armedWaits = 0;
    hsvCp15Read(S->cp15Game);
    openMemory(S->cp15Game);
    if (!(S->cp15Game[0] & (1u << 13))) control9(S->cp15Game[0] | (1u << 13));
    setPhase9(HSV_A9_IN_SESSION);
    answer(seq, HSV_ANS_COMMITTED);
    while (!arm7Serving()) {}           /* (it may have to end a read of the card first, homeGuestArm7: until then it is not held) */
    visit(S);
    return HSV_RET_HANDLED;
}
