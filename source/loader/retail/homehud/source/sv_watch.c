/* sv_watch.c - see sv_watch.h. The game's own memory map and interrupts: nothing here may take long. */
#include <stddef.h>
#include "home_supervisor.h"
#include "home_hud.h"
#include "sv_watch.h"
#include "sv_lines.h"
#ifdef HSV_KEPT
#include "home_keeper.h"
#include "home_lines.h"
#endif

#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))
#define PAGE_WORD 0x04001017u                /* 0x04001000, 4 KiB, on */
#define RIGHTS_READ 6u                       /* both levels may read, neither may write */

/* In a DSi-mode program these are two (homekeeper/Makefile): the watch lies in the part that stays, and the painting, in the visit's supervisor,
 * reads the notes there: their addresses come out of that part's link. */
#ifdef HSV_KEPT
#define NOTES extern
#else
#define NOTES
#endif
NOTES HsvWatch hsvWatchState;
_Static_assert(offsetof(HsvWatch, known) == 80, "the tools");
_Static_assert(offsetof(HsvWatch, on) == 4 && offsetof(HsvWatch, region) == 8 && offsetof(HsvWatch, word) == 12 && offsetof(HsvWatch, before) == 36 && offsetof(HsvWatch, both) == 494, "sv_watch_abort.s");
uint32_t hsvWatchSave[HSV_WATCH_SAVE / 4u];                   /* sv_watch_abort.s: the game's registers during a store; at 16 the short ways (sv_again.s), at 17 the way back from there */
extern void hsvWatchLong(void);
#ifdef KPR_PART
#define STACK 256u                           /* (kept_lines.h goes deeper) */
#else
#define STACK HSV_WATCH_STACK
#endif
uint32_t hsvWatchStack[STACK / 4u] __attribute__((aligned(8)));     /* (sv_watch_abort.s STACK. Each visit's record says how much of it was used: sv_lines.c hsvLinesStacks) */
extern void hsvWatchAbort(void);
extern void hsvWatchRegion(uint32_t region, uint32_t word);
extern uint32_t hsvWatchRegionRead(uint32_t region);

#define SMALL __attribute__((noinline, optimize("Os")))
#define ONCE  __attribute__((noinline, optimize("Os"), target("thumb")))      /* all but the way of a store and of a transfer: room counts there, not time */
/* beside the eight regions (sv_watch_abort.s hsvWatchRegion) */
#define CACHED 8u
#define CODE   9u
#define BUFFER 10u
#define RIGHTS 11u
#define GET hsvWatchRegionRead
#define PUT hsvWatchRegion

static const uint8_t scaleAt[4] = { 0x20, 0x26, 0x30, 0x36 };   /* the two rotations' scales */
#ifndef KPR_PART
#define LINES ((const HsvLines *)((const volatile HsvImageHeader *)HSV_BASE)->lines)
#else                                        /* (the resident part has its own way for them, kept_lines.h) */
static bool noneSeen(HsvWatch *w, const uint32_t *frame) { (void)w; (void)frame; return false; }
static void noneNoted(uint32_t o, uint32_t size) { (void)o; (void)size; }
static void noneOff(void) {}
static void noneAgain(HsvWatch *w, const uint32_t *frame, uint32_t a, uint32_t *save) { (void)w; (void)frame; (void)a; (void)save; }
static const HsvLines noLines = { noneSeen, noneNoted, noneOff, NULL, noneOff, noneAgain, NULL };
#define LINES (&noLines)
#endif
ONCE static void forget(HsvWatch *w)
{
#ifndef HSV_KEPT                             /* (there the handler is the resident part's, and has no short way) */
    hsvWatchSave[16] = (uint32_t)LINES->first;
    hsvWatchSave[17] = (uint32_t)hsvWatchLong;
#endif
    for (unsigned i = 0; i < sizeof(w->known) / 4u; ++i) ((uint32_t *)(void *)w->known)[i] = 0;
    w->reset = w->dealt = 0;
}
/* A game made for the DSi too has all eight regions in use: 0 the hardware (64 MB from 0x04000000), 1 the main memory (32 MB), 2 the last
 * page of it that both processors share (uncached), 3 the cartridge (128 MB, where ce9 has its card data). 1 and 3 have the same rights and
 * are both cached, so one region of 256 MB from 0 has them both, below the others in rank: 0 = that, 1 = the hardware, 3 = the shared page,
 * and 2 is free. Every address keeps the rights, cache and buffer it had (only 0 to 0x01000000, which had none, has them now). On the way
 * the main memory is covered with the same rights throughout, and nothing touches hardware or shared page. */
#define R0 0x04000033u
#define R1 0x02000031u
#define R3 0x08000035u
#define WIDE 0x00000037u
SMALL static void drain(void) { __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory"); }
ONCE static void bits(uint32_t off, uint32_t on)      /* of regions 0 to 3: data and code cached, data buffered */
{
    for (uint32_t n = CACHED; n <= BUFFER; ++n) PUT(n, (GET(n) & ~off) | on);
}
ONCE static bool widen(HsvWatch *w)
{
    for (uint32_t n = CACHED; n <= BUFFER; ++n) if ((GET(n) & 15u) != 10u) return false;
    if (GET(0) != R0 || GET(1) != R1 || GET(3) != R3 || (GET(RIGHTS) & 0xFFFFu) != 0x1111u) return false;
    drain();
    PUT(0, WIDE);
    bits(0, 1u);
    PUT(3, GET(2));
    PUT(1, R0);
    bits(10u, 0);
    w->wide = 1;
    return true;
}
/* Or 2 has a part of the main memory or the shared page (games 138 and 271) and the cartridge is uncached like the hardware, with the same
 * rights: then 0 has them both, below all others in rank, and 3 is free. No address becomes of another kind, on the way neither. */
ONCE static bool join(HsvWatch *w)
{
    for (uint32_t n = CACHED; n <= BUFFER; ++n) if (GET(n) & 9u) return false;
    if (GET(0) != R0 || GET(3) != R3 || (GET(RIGHTS) & 0xF00Fu) != 0x1001u) return false;
    PUT(0, WIDE);
    w->wide = 2;
    return true;
}
#ifdef KPR_PART
SMALL static void written(uint32_t at);
/* A program without a card engine has a map of its own, and for one picture or two one region of it (which one: k9_state.h OTHER_LEND). */
extern uint32_t kprLend(void);
ONCE static uint32_t lend(HsvWatch *w)
{
    const uint32_t k = kprLend();
    if (k & LEND_WIDE) { PUT(0, WIDE); w->wide = 2; }
    return k & 7u;
}
#endif
ONCE static void narrow(HsvWatch *w)                  /* and back, if all of it is still ours */
{
    const uint32_t how = w->wide;
    w->wide = 0;
    if (how == 2u && GET(0) == WIDE) PUT(0, R0);       /* (3 is the cartridge's again by now) */
    if (how != 1u) return;
    if (GET(0) != WIDE || GET(1) != R0 || GET(3) != w->was[0]) return;
    drain();
    bits(0, 10u);
    PUT(1, R1);
    PUT(3, R3);
    PUT(0, R0);
    bits(1u, 0);
}
ONCE static void down(HsvWatch *w, uint32_t why)  /* the region off: the page is the game's as if there had never been a watch */
{
    if (w->on) {
        const uint32_t k = w->region, v = GET(RIGHTS);
        const bool ours = GET(k) == w->word;
        if (ours) PUT(k, w->was[0]);
        else why = HWT_TAKEN;                /* the game has put its own there: only what the watch left beside it goes */
        if (((v >> (4u * k)) & 15u) == RIGHTS_READ && (ours || w->was[1])) PUT(RIGHTS, (v & ~(15u << (4u * k))) | w->was[1] << (4u * k));
        PUT(CACHED, GET(CACHED) | w->was[2] << k);
        PUT(BUFFER, GET(BUFFER) | w->was[3] << k);
        narrow(w);
#ifdef KPR_PART
        if (w->lent && REG32(w->vector) == w->entry) { REG32(w->vector) = w->before; written(w->vector); }
#endif
    }
    if (w->hot) LINES->off();
    w->hot = 0;
    w->on = 0;
    w->why = why;
    forget(w);
}

/* Does channel n (still) point into the page? 0: no, 1: with a plain clear, 2: with anything else */
ONCE static uint32_t points(uint32_t n)
{
    const uint32_t to = REG32(0x040000B4u + 12u * n), from = REG32(0x040000B0u + 12u * n);
    if ((to & 0x0FFFFF80u) != 0x04001000u) return 0;
    /* (each channel has its word to clear with: in the hardware, or in the shared page with some libraries, game 418) */
    return ((from & 0x0FFFFFF0u) == 0x040000E0u || (from & 0x0FFFFFF0u) == 0x027FFDF0u) && !REG32(from & 0x0FFFFFFCu) ? 1u : 2u;
}

/* the picture's number: the ARM7 counts in the blank, so while one is drawn it has one number, and the next a higher one (or, if the
 * ARM7 came too late to count, the same: then more is taken for a line effect, never less) */
SMALL static uint32_t pictures(void)
{
    const uint32_t at = HSV_LINK_BASE + HSV_HUD_OFFSET;
    __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" :: "r"(at) : "memory");
    return ((const volatile HsvHud *)at)->pictures;
}

#ifdef KPR_PART
SMALL static void up(HsvWatch *w, uint32_t vector);
#include "kept_lines.h"
#endif

/* From the handler, with the store done: its address, value and size. In the console's exception mode, on a small stack. */
typedef uint32_t __attribute__((may_alias)) Word;
typedef uint16_t __attribute__((may_alias)) Half;
_Static_assert(!(offsetof(HsvWatch, known) & 3u) && !(offsetof(HsvWatch, value) & 3u), "looked at as words");
/* Noted already with this value? Most of what a game stores in every picture is; asked in one go, not byte by byte. (a byte alone: no) */
static inline bool same(const HsvWatch *w, uint32_t o, uint32_t v, uint32_t size)
{
    if (size == 4u) return !(o & 3u) && *(const Word *)&w->known[o] == 0x01010101u && *(const Word *)&w->value[o] == v;
    return size == 2u && !(o & 1u) && *(const Half *)&w->known[o] == 0x0101u && *(const Half *)&w->value[o] == (uint16_t)v;
}
ONCE static void wasReset(HsvWatch *w)      /* (hsvWatchNote: the library's own) */
{
    for (uint32_t i = 0x10; i < 0x56u; ++i) if (w->value[i]) w->known[i] = 0;
    for (uint32_t i = 0; i < 4u; ++i) w->known[scaleAt[i]] = w->known[scaleAt[i] + 1u] = 1;
    w->reset = 0;
    for (uint32_t k = 0; k < 4u; ++k) if (points(k) == 1u) w->dealt |= (uint8_t)(1u << k);
}
/* The most of hsvWatchNote, for a store that is looked at in full: a value that is new, or one of many that are not. Few in each picture, so it is
 * small code. how: the size, and OLD. Comes back with why the watch goes, or 0: it goes from there, for down() from here is too deep for the small stack. */
#define OLD 8u
ONCE static uint32_t changed(uint32_t a, uint32_t v, uint32_t how, const uint32_t *frame)
{
    HsvWatch *w = &hsvWatchState;
    const bool old = how & OLD;
    const uint32_t o = a & 0xFFFu, size = how & 7u, weight = old && v != 0x100u ? 16u : 1u;
    const uint32_t v0 = REG16(0x04000006u), power = REG16(0x04000304u);
    const bool one = size == 2u && v == 0x100u;
    const bool drawing = v0 < 192u && o != 0x6Cu;      /* (the brightness word is read back: a fade on its way is no line effect) */
    uint32_t n = 0;
    if (drawing || w->recent) {
        n = pictures();
        if (drawing) {
            if (n != w->drawn) { w->drawn = n; w->in = 0; }
            if (w->in <= HWT_LINES && w->in + weight > HWT_LINES && !(frame && LINES->seen(w, frame))) { w->effects++; w->topRun -= w->topRun < HWT_LINES ? w->topRun : HWT_LINES; }
            w->in += weight;
            w->recent = 1;
        } else if (n - w->drawn >= 2u) w->recent = 0;
    }
    if (o < 0x56u) {
        if (!old) for (uint32_t i = o; i < o + size; ++i, v >>= 8) {
            if (w->known[i] == 1u && w->value[i] == (uint8_t)v) continue;
            w->value[i] = (uint8_t)v;
            w->known[i] = power >> 9 & 1u;             /* (the engine switched off takes none of them) */
            if (!w->recent) continue;
            const uint32_t ago = (uint16_t)(n - w->mid[i]);
            if (ago < (drawing ? 1u : 2u) && w->split != n - ago) { w->splitBefore = (uint16_t)w->split; w->split = n - ago; }   /* (in a blank the ARM7 may have counted already, or not yet) */
            if (drawing) w->mid[i] = (uint16_t)n;
        }
        /* The library's own reset clears all of these words with a transfer and then writes these four: what was not 0
         * before it is 0 now or was never cleared, and which of the two is not known. */
        if (one && w->reset < 4u && o == scaleAt[w->reset]) {
            if (++w->reset == 4u) wasReset(w);
        } else w->reset = one && o == 0x20u;
    }
    if (!(power & 0x8000u)) w->topRun = 0;
    else if (w->in <= HWT_LINES && (w->topRun += weight) >= HWT_TOP_RUN) {     /* (a picture with a line effect counts there, not here) */
        n = pictures();
        const bool many = n - w->runFrom < HWT_TOP_RUN / HWT_FEW;
        w->topRun = 0;                       /* few in each picture: it may stay, and the count begins anew */
        w->runFrom = n;
        if (many) return HWT_TOP;
    }
    if (w->in > HWT_MANY || (w->in > HWT_LINES && w->effects > HWT_EFFECTS)) { w->tries++; return HWT_LINE_EFFECTS; }
    /* one of many on the way down this picture. If a word has had two values in it, as is noted by now, then all such a store can still do is change
     * its own again; if not, only one that changes nothing goes that way */
    if (drawing && frame && o < 0x56u && (w->split == n || w->in > 8u) && !one && size > 1u && (power & 0x200u)) {
        LINES->again(w, frame, a | size << 29, hsvWatchSave);      /* (four words: a fifth would lie on the small stack) */
    }
    return 0;
}
/* frame: of the abort (sv_watch_abort.s); 0: a transfer */
void hsvWatchNote(uint32_t a, uint32_t v, uint32_t size, const uint32_t *frame);
SMALL void hsvWatchNote(uint32_t a, uint32_t v, uint32_t size, const uint32_t *frame)
{
    HsvWatch *w = &hsvWatchState;
    const uint32_t o = a & 0xFFFu;
#ifdef KPR_PART
    if (w->both && NOTED->pass == 3u) { ((void (*)(uint32_t, uint32_t, uint32_t, const uint32_t *))NOTED->store)(a, v, size, frame); return; }
    if (w->both) { linesNote(a, v, size, frame ? (frame[3] & ~1u) | (frame[1] >> 7 & 1u) : 0u); return; }     /* the store's place in the program; bit 0: with interrupts off */
#endif
    if (!w->on || (a >> 12) != 0x04001u) return;       /* it went at an earlier word of this list; a word past the page's end */
    w->count++;
    if (w->hot) LINES->noted(o, size);
    /* What stands there already changes nothing: of those only each sixteenth goes on from here, for all sixteen.
     * (1.0 always does: it may be of the library's reset, below) */
    const bool old = o < 0x56u && same(w, o, v, size);
    if (old && v != 0x100u) { w->reset = 0; if (++w->quiet & 15u) return; }
    const uint32_t why = changed(a, v, old ? size | OLD : size, frame);
    if (why) down(w, why);
}
/* A store the handler does not decode: it runs again with the page open, and no note is good any more. */
void hsvWatchUndone(void);
void hsvWatchUndone(void)
{
#ifdef KPR_PART
    if (hsvWatchState.both) { linesStop(HLN_UNDECODED); return; }      /* (the watch itself stays: it has its own page again) */
#endif
    hsvWatchState.undone++;
    down(&hsvWatchState, HWT_UNDECODED);
}

/* Transfers go past the protection unit. A game that sends its shadow of these words in every blank does it with its library's own
 * routine, which lies in the instruction memory and ends in "store the destination, store the control word". From the game's first card
 * read on that second store is a branch to us: a transfer that is of no interest goes on at once (sv_hook.c); for the others four words of
 * ours, the store is done there with interrupts off (hsvWatchHook) and what was sent into the page is noted (hsvWatchSent). Not only once such a transfer has shown itself: game 058 sends all words once and then
 * writes those that can be read back by hand, so that nothing shows, and four notes were wrong for 800 pictures.
 * (386 game files: 344 have the routine as ARM code, at most seven places, 42 as Thumb code, at most eight.)
 * As Thumb code: no branch of that reaches us, but one of ARM code does, and "bx pc" is the way from the one to the other. That takes eight bytes from
 * a word's boundary on: what stood there is done on our side, then the same questions as for ARM code are asked, and the store is done (thumbWay).
 * Where that cannot be, the store becomes an instruction that is undefined on every ARM9, with the store's two registers in it, and the handler of
 * exceptions does the rest (sv_watch_abort.s undefined). The console's own code calls it for those too. That costs the game some 840 cycles
 * each time, and one that starts 380 transfers for the 3D engine in a picture lost a quarter of it (Black 2 and White 2). */
#define HOOKS 8u
#if !defined(KPR_PART) && !defined(HSV_KEPT)
#define THUMB_WAYS 4u                         /* (the part that stays with a DSi-mode program has no room for them: there each Thumb place is marked) */
#endif
#define THUMB_MARK 0xDEC0u                    /* and the registers of "str r0-7, [r0-7, #8]", which is 0x6080 */
#if defined(KPR_PART) || defined(HSV_KEPT)
#define hookCode hsvWatchHookCode
#else
#undef  NOTES
#define NOTES static
#endif
NOTES uint32_t hookCode[HOOKS][4];           /* the last word of each: where its routine goes on, for a Thumb place with bit 0 set */
#define AT(k) (hookCode[k][3] - 4u + 2u * (hookCode[k][3] & 1u))      /* the store (a Thumb place: with bit 0 set) */
extern void hsvWatchHook(void);
__attribute__((noinline)) static uint32_t stop(void);
SMALL static void go(uint32_t p);
#define PLACE(r) ((r) >> 2 & 3u)              /* of a channel's registers in sent[]: 0, 3, 2, 1 */
#define TO(from, to) ((((uint32_t)(to) - (uint32_t)(from) - 8u) >> 2) & 0xFFFFFFu)
SMALL static void written(uint32_t at) { __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1\n\tmcr p15, 0, %1, c7, c10, 4\n\tmcr p15, 0, %0, c7, c5, 1" :: "r"(at), "r"(0) : "memory"); }
/* Is this the library's transfer routine? The code before it makes the channels' address: 0x04000000 and 0xB0, or the ready number out of
 * its own list. Matrix arithmetic, which stores words side by side too, does not. */
ONCE static bool channels(const volatile uint32_t *itcm, uint32_t i)
{
    uint32_t parts = 0;
    for (uint32_t k = i > 24u ? i - 24u : 0u; k < i; ++k) {
        const uint32_t x = itcm[k], n = k + 2u + ((x & 0xFFFu) >> 2);
        if ((x & 0x0FF00FFFu) == 0x02800301u) parts |= 1u;                                                                       /* add r, r, #0x04000000 */
        if ((x & 0x0FF00FFFu) == 0x028000B0u || (x & 0x0F700FFFu) == 0x050000B0u) parts |= 2u;    /* add r, r, #0xB0; str r, [r, #0xB0] */
        if ((x & 0x0FFF0000u) == 0x059F0000u && n < 0x2000u && itcm[n] == 0x040000B0u) parts = 3u;                                /* ldr r, =0x040000B0 */
    }
    return parts == 3u;
}
/* Where the game runs its instruction memory: it is there every 32 KiB from 0x01000000 to 0x02000000, most games are linked to 0x01FF8000,
 * others to 0x01000000 (201, 454). A branch in it counts from where it is run, so this has to be known. The game's own interrupt handler, which
 * ce9 keeps behind its stub (home_hud.h), is linked to the same place. 0: it lies elsewhere, and the routine is left alone. */
SMALL static uint32_t itcmRuns(void)
{
    uint32_t tcm;
    __asm__ volatile ("mrc p15, 0, %0, c9, c1, 0" : "=r"(tcm));
    const uint32_t stub = REG32((tcm & 0xFFFFF000u) + 0x3FFCu);
    if ((stub >> 24) != 2u || (stub & 3u) || REG32(stub + HSV_STUB_BYTES + 4u) != HSV_LINK_BASE) return 0;   /* (homeVectorLink: it is ce9's) */
    const uint32_t game = REG32(stub + HSV_STUB_BYTES);      /* homeVectorGame */
    return (game >> 24) == 1u ? game & ~0x7FFFu : 0u;
}
/* What "ldr r, =" at place i of Thumb code loads (behind the memory's end there is its beginning again) */
#define LITERAL(code, i) REG32((uint32_t)(code) + ((((i) * 2u + 4u) & ~3u) + 4u * ((code)[i] & 0xFFu)) % 0x8000u)
/* The same as Thumb code: "str v, [b, #8]" at i, and shortly before it the stores to #4 and #0 of the same b and the ready number loaded */
ONCE static bool thumbPlace(const volatile uint16_t *itcm, uint32_t i)
{
    const uint32_t b = itcm[i] & 0x38u;
    uint32_t parts = 0;
    if ((itcm[i] & 0xFFC0u) != 0x6080u) return false;
#ifdef THUMB_WAYS
    /* the library's own clear of channel 0, one half word from 0 to 0: nothing in it for the watch */
    if (itcm[i - 1u] >> 11 == 9u && itcm[i - 2u] - itcm[i - 3u] == 0x40 && LITERAL(itcm, i - 1u) == 0x81400001u) return false;
#endif
    for (uint32_t k = 1; k <= 32u && k <= i; ++k) {
        const uint32_t x = itcm[i - k];
        if (k <= 4u && (x & 0xFFF8u) == (0x6040u | b)) parts |= 1u;
        if (k <= 5u && (x & 0xFFF8u) == (0x6000u | b)) parts |= 2u;
        if (x >> 11 == 9u && LITERAL(itcm, i - k) == 0x040000B0u) parts |= 4u;
    }
    return parts == 7u;
}
#define FROM(at) (((at) - 7u) & ~3u)                 /* the word's boundary three or four instructions before the store at Thumb place `at` */
#define BX_PC 0x4778u
#ifdef THUMB_WAYS
/* A Thumb place's own words: what stood at the eight bytes that count, the way, the long way (as sv_hook.c hsvPlace has it). They lie where the ways
 * of ARM code do, from the end on: a game has at most one of those besides (hook), and at most four of these in 386 game files. */
#define WAY 24u
_Static_assert(WAY * THUMB_WAYS + 16u <= HSL_WAYS * 16u, "room for the ways");
/* The two words at a place, with nobody in between: an interrupt's handler may send too */
ONCE static void two(uint32_t at, uint32_t a, uint32_t b) { const uint32_t p = stop(); REG32(at) = a; REG32(at + 4u) = b; go(p); }
/* Place k, the t-th as Thumb code. The three or four instructions before the store are in 386 game files "adds b, r, r" or "ldr r, =; adds b, r, r",
 * "str r, [b]", "str r, [b, #4]"; or those two, "ldr r, [sp, #]", "adds r, r, #0". No branch leads in between them, what follows does not ask for the
 * flags, and interrupts are off all through it (the routine's own doing, or for the short ones that of whoever calls them), so nobody has been stopped
 * there. They do the same anywhere, but for the first kind of load. If there is any other: false, and the store is marked. */
ONCE static bool thumbWay(uint32_t k, uint32_t t)
{
    static const uint32_t way[18] = {
        0xE51FF004u,                         /*  2 ldr   pc, =4 as Thumb code */
        0, 0, 0,                             /*  4 those instructions; behind three of them nothing */
        0x46C04778u,                         /*  6 bx    pc: ARM code from 7 on */
        0xE52DC004u,                         /*  7 str   r12, [sp, #-4]! */
        0xE200C43Au,                         /*  8 and   r12, v, #0x3A000000    (as hsvWatchHook asks, and sv_hook.c) */
        0xE35C0412u,                         /*  9 cmp   r12, #0x12000000       one for each line, wherever it goes */
        0x1590C004u,                         /* 10 ldrne r12, [b, #4] */
        0x11A0C62Cu,                         /* 11 movne r12, r12, lsr #12 */
        0x122CC001u,                         /* 12 eorne r12, r12, #1 */
        0x135C0901u,                         /* 13 cmpne r12, #0x4000           or into 0x04001000 */
        0xE49DC004u,                         /* 14 ldr   r12, [sp], #4 */
        0x0A000002u,                         /* 15 beq   19 */
        0xE5800008u,                         /* 16 str   v, [b, #8] */
        0xE51FF004u,                         /* 17 ldr   pc, = where the routine goes on */
        0,
        0xE92DDFFFu,                         /* 19 stmfd sp!, {r0-r12, lr, pc}; bl hsvWatchHook; the store; where the routine goes on;
                                              * 23: what the first instruction loads */
    };
    uint32_t *const q = (uint32_t *)(uint32_t)LINES->ways[HSL_WAYS] - WAY * (t + 1u);
    const uint32_t back = hookCode[k][3], at = AT(k), from = FROM(at), x = REG16(at - 1u), v = x & 7u, b = x >> 3 & 7u;
    if (t >= THUMB_WAYS) return false;
    for (uint32_t i = 0; i < 18u; ++i) q[2u + i] = way[i];
    for (uint32_t i = 0; i < 4u; ++i) {
        uint32_t y = REG16(from + 2u * i);
        if (from + 2u * i == at - 1u) y = 0x46C0u;
        else if (!i && y >> 11 == 9u) { q[23] = LITERAL((const volatile uint16_t *)from, 0u); y = (y & 0xFF00u) | (23u - 5u); }
        else if (!(0x81008u >> (y >> 11) & 1u)) return false;      /* str r, [r, #]; adds or subs r, r, r or # ; ldr r, [sp, #] */
        ((Half *)&q[4])[i] = (Half)y;
    }
    q[0] = REG32(from);
    q[1] = REG32(from + 4u);
    q[3] = (uint32_t)&q[4] + 1u;
    q[8] |= v << 16;
    q[10] |= b << 16;
    q[21] = q[16] |= b << 16 | v << 12;
    q[22] = q[18] = back;
    q[20] = 0xEB000000u | TO(&q[20], hsvWatchHook);
    for (uint32_t i = 0; i < WAY; i += 4u) written((uint32_t)&q[i]);
    two(from, (q[0] & 0xFFFF0000u) | BX_PC, 0xEA000000u | TO(from + 4u, q + 2));
    return true;
}
#else
#define thumbWay(k, t) false
#endif
ONCE static bool hookStands(uint32_t k)
{
    const uint32_t at = AT(k);
#ifdef THUMB_WAYS
    if ((at & 1u) && REG16(FROM(at)) == BX_PC) return true;
#endif
    if (at & 1u) return (*(volatile uint16_t *)(at - 1u) & 0xFFC0u) == THUMB_MARK;
    return *(volatile uint32_t *)at == (0xEA000000u | TO(at, LINES->ways[k]));
}
/* Every place that is still ours is the game's again as it was. For when the exception pointer is no longer ours, without which a Thumb
 * place is nothing, and when the game has put some of its code there anew: a later look must find all of them. */
ONCE static void unhook(HsvWatch *w)
{
    for (uint32_t k = 0; k < w->hooked; ++k) {
        const uint32_t at = AT(k);
        if (!hookStands(k)) continue;
#ifdef THUMB_WAYS
        if ((at & 1u) && REG16(FROM(at)) == BX_PC) {      /* (before its way lies what stood there) */
            const uint32_t *const was = (const uint32_t *)(FROM(at) + 4u + (REG32(FROM(at) + 4u) << 8 >> 6));
            two(FROM(at), was[0], was[1]);
        } else
#endif
        if (at & 1u) *(volatile uint16_t *)(at - 1u) = 0x6080u | (*(volatile uint16_t *)(at - 1u) & 0x3Fu);
        else *(volatile uint32_t *)at = hookCode[k][2];
    }
    w->hooked = 0;
    for (uint32_t n = 0; n < 4u; ++n) w->sent[n][0] = w->sent[n][1] = 0;
}
ONCE static void hook(HsvWatch *w)
{
    volatile uint32_t *const itcm = (volatile uint32_t *)itcmRuns();
    uint32_t n = 0;
    w->hookTries++;
    w->look = 0;
    if (!itcm) return;
    for (uint32_t i = 2; i < 0x2000u; ++i) {
        const uint32_t x = itcm[i], b = x & 0x000F0000u;
        if ((x & 0xFFF00FFFu) != 0xE5800008u || (b | 0x00020000u) == 0x000F0000u || ((x >> 12 & 15u) | 2u) == 15u) continue;    /* (r13, r15) */
        if ((itcm[i - 1u] & 0xFFFF0FFFu) != (0xE5800004u | b) && (itcm[i - 2u] & 0xFFFF0FFFu) != (0xE5800004u | b)) continue;
        if (!channels(itcm, i)) continue;
        if (n == HSL_WAYS) return;           /* more than there is room for: none, and it stays as it was */
        hookCode[n++][3] = (uint32_t)&itcm[i] + 4u;
    }
    const uint32_t arm = n;
    if (arm < 2u) for (uint32_t i = 6; i < 0x4000u; ++i) {
        if (!thumbPlace((volatile uint16_t *)itcm, i)) continue;
        if (n == HOOKS) return;
        hookCode[n++][3] = (uint32_t)itcm + 2u * i + 1u + 2u;
    }
    for (uint32_t k = arm; k < n; ++k) {
        if (thumbWay(k, k - arm)) continue;
        volatile uint16_t *const at = (volatile uint16_t *)(AT(k) - 1u);
        *at = THUMB_MARK | (*at & 0x3Fu);
    }
    for (uint32_t k = 0; k < arm; ++k) {
        const uint32_t *const q = LINES->ways[k];
        LINES->place(k, hookCode[k], (uint32_t)hsvWatchHook);     /* (sv_hook.c) */
        written((uint32_t)q);
        written((uint32_t)&q[8]);
        written((uint32_t)hookCode[k]);
        written((uint32_t)&hookCode[k][3]);
        *(volatile uint32_t *)AT(k) = 0xEA000000u | TO(AT(k), q);
    }
    w->hooked = (uint8_t)n;
}
/* A transfer whose values are not known, as they come later or from elsewhere. One for each line's end, begun in a blank: the top line shows
 * what stands there now, a game puts it there by hand. A word's is in the notes (2: from now on for that line alone). What can be read, the
 * colour behind all layers or a bitmap of the second engine, has to be the entry before the list: then that is there when Home comes.
 * All this for one picture: a list runs on where it stopped if it is not started anew (begun). */
ONCE static void unseen(HsvWatch *w, uint32_t n, uint32_t from, uint32_t to, uint32_t bytes, uint32_t ctl)
{
    const bool top = (ctl & 0x38000000u) == 0x10000000u && REG16(0x04000006u) >= 192u;
    if (top) w->begun[n] = (uint8_t)pictures();
    if ((to >> 12) == 0x04001u) {
        if (w->hot) LINES->noted(to & 0xFFFu, bytes);
        for (uint32_t o = to & 0xFFFu; bytes && o < 0x56u; ++o, --bytes) w->known[o] = top && w->known[o] == 1u ? 2u : 0u;
        return;
    }
    if (!top || (from >> 24) != 2u || (to != 0x05000400u && (to >> 17) != 0x06200000u >> 17) || bytes > 512u) return;
    for (uint32_t i = 0; i < bytes; i += 2u) if (REG16(to + i) != REG16(from - bytes + i)) return;
    w->topped |= (uint8_t)(1u << n);
}
/* Not done at once, upwards, out of the main memory or one of the fill words: its values are not known */
static inline bool unlisted(uint32_t from, uint32_t ctl)
{
    const uint32_t down = ctl >> 21 & 3u;
    return (ctl & 0x38000000u) || (down && down != 3u) || (ctl >> 23 & 1u) || ((from >> 24) != 2u && (from & 0x0FFFFFF0u) != 0x040000E0u);
}
/* From hsvWatchHook, interrupts off: the channel whose registers are r was just given this control word */
void hsvWatchSent(volatile uint32_t *r, uint32_t ctl);
ONCE void hsvWatchSent(volatile uint32_t *r, uint32_t ctl)
{
    HsvWatch *w = &hsvWatchState;
    const uint32_t n = PLACE((uint32_t)r), size = ctl & 0x04000000u ? 4u : 2u, how = ctl >> 23 & 3u;
    uint32_t from = r[0], to = r[1], count = ctl & 0x1FFFFFu;
    if (!(ctl >> 31) || (uint32_t)r - 0x040000B0u > 0x24u) return;    /* (another list of words that only looks like a channel) */
    w->sent[n][0] = from;
    w->sent[n][1] = to;
    w->topped &= (uint8_t)~(1u << n);
#ifdef KPR_PART
    if (w->both) { linesSent(from, to, count, size, how, !unlisted(from, ctl)); return; }
#endif
    if (!w->on) return;
    if (unlisted(from, ctl)) { unseen(w, n, from, to, count * size, ctl); return; }
    bool counted = false;                    /* the first is noted in any case: the note counts how long the main engine has been on top */
    for (; count && (to & 0xFFFu) < 0x56u; --count, to += size) {
        /* a game sends all of them in every blank, and most are what they were: no more than a look */
        const uint32_t o = to & 0xFFFu, v = size == 4u ? REG32(from) : REG16(from);
        if (!counted || (w->hot && (LINES->hot[o / 2u] | LINES->hot[(o + size - 1u) / 2u])) || !same(w, o, v, size)) hsvWatchNote(to, v, size, 0);
        counted = true;
        if (!how) from += size;
    }
}

/* The words that can be read back: are they what the notes say? If not, somebody wrote them unseen. seed: note them as they are */
#if !defined(KPR_PART) && !defined(HSV_KEPT)
#define HUD_GAME 1
extern uint32_t hudGame(uint32_t at, uint32_t v);                 /* hud.c */
#endif
ONCE static bool differs(HsvWatch *w, bool seed)
{
    if (!(REG16(0x04000304u) & 0x200u)) return false;            /* switched off: reads as 0 */
    static const struct { uint16_t o, mask; } back[8] = { {0x08, 0xFFFF}, {0x0A, 0xFFFF}, {0x0C, 0xFFFF}, {0x0E, 0xFFFF}, {0x48, 0x3F3F}, {0x4A, 0x3F3F}, {0x50, 0x3FFF}, {0x52, 0x1F1F} };
    for (uint32_t k = 0; k < 8u; ++k) {
        const uint32_t o = back[k].o, mask = back[k].mask;
#ifdef HUD_GAME
        const uint32_t v = hudGame(0x04001000u + o, REG16(0x04001000u + o));      /* (the level pill may have its own there) */
#else
        const uint32_t v = REG16(0x04001000u + o);
#endif
        if (w->hot && LINES->hot[o / 2u]) continue;              /* written at each line's end past the notes (sv_lines.h) */
        if (seed) { w->value[o] = (uint8_t)v; w->value[o + 1u] = (uint8_t)(v >> 8); w->known[o] = w->known[o + 1u] = 1; }
        else if ((w->known[o] & w->known[o + 1u] & 1u) && (((uint32_t)(w->value[o] | w->value[o + 1u] << 8) ^ v) & mask)) return true;
    }
    return false;
}

/* Has anything been sent into the page that is not in the notes? A plain clear leaves the words that were 0; anything else, all is lost.
 * all: compare the words that can be read back too (at the press; at the card reads once in eight pictures, for the game's time) */
ONCE static bool transfers(HsvWatch *w, bool all)
{
    bool lost = false;
    for (unsigned n = 0; n < 4u; ++n) {
        const uint32_t p = points(n), at = 0x040000B0u + 12u * n;
        if (!p) w->dealt &= (uint8_t)~(1u << n);
        else if (w->hooked && w->sent[PLACE(at)][0] == REG32(at) && w->sent[PLACE(at)][1] == REG32(at + 4u)) continue;
        else if (p == 2u) lost = true;
        else if (!(w->dealt >> n & 1u)) for (uint32_t i = 0x10; i < 0x56u; ++i) if (w->value[i]) w->known[i] = 0;
    }
#if defined(KPR_PART) || defined(HSV_KEPT)       /* the DSi's own four channels: nobody stands at their start */
    for (uint32_t n = 0; n < 4u; ++n) if ((REG32(0x04004108u + 28u * n) & 0x0FFFFF80u) == 0x04001000u) lost = true;
#endif
    for (uint32_t k = 0; k < w->hooked; ++k)     /* the game has put its code there anew */
        if (!hookStands(k)) { unhook(w); lost = true; }
    if (lost || (all && differs(w, false))) { forget(w); w->look = 1; return true; }
    return false;
}

SMALL static uint32_t control(void) { uint32_t v; __asm__ volatile ("mrc p15, 0, %0, c1, c0, 0" : "=r"(v)); return v; }
ONCE static void up(HsvWatch *w, uint32_t vector)
{
    uint32_t k = 2;                          /* this one: a game's own library leaves it free (or see widen) and its start code clears it, ce9 minds it in debugRamMpuFix */
    w->why = HWT_NO_UNIT;
#ifdef KPR_PART
    const uint32_t need = w->lent ? 1u : 0x2001u;   /* (homebrew's own exception code goes by the same word: hbPatch.c fault9) */
#else
    const uint32_t need = 0x2001u;
#endif
    if ((control() & need) != need) return;  /* the protection unit on, the console's exception code in use */
    w->region = k;
    w->word = PAGE_WORD;
    w->vector = vector;
#ifdef KPR_PART
    if (w->lent) {
        w->why = HWT_NO_REGION;
        if (!(w->region = k = lend(w))) return;
        w->before = REG32(vector);
        REG32(vector) = w->entry;            /* (the console's code reads it with the caches off) */
        written(vector);
    } else
#endif
    REG32(vector) = w->entry;                /* (it stays there when the watch goes) */
    if (REG32(vector) != w->entry) return;
    /* the region is free, or can be made so, and no higher one covers the page (a higher one's rights win) */
    w->why = HWT_NO_REGION;
    for (uint32_t n = k + 1u; n < 8u; ++n) {
        const uint32_t r = GET(n), size = ((r >> 1) & 31u) + 1u;
        if ((r & 1u) && (size >= 32u || ((0x04001000u ^ (r & 0xFFFFF000u)) >> size) == 0u)) return;
    }
#ifdef KPR_PART                              /* a part of the memory the program has closed to itself (the console's own menu, the second processor's): as good as free */
    if (!w->lent && (GET(k) & 1u) && (GET(RIGHTS) >> (4u * k) & 15u) && !widen(w)) {
#else
    if ((GET(k) & 1u) && !widen(w)) {
#endif
        if (!join(w)) return;
        w->region = k = 3;
    }
    const uint32_t rights = GET(RIGHTS), cached = GET(CACHED), buffered = GET(BUFFER);
    w->was[0] = GET(k);
    w->was[1] = (rights >> (4u * k)) & 15u;
    w->was[2] = (cached >> k) & 1u;
    w->was[3] = (buffered >> k) & 1u;
    PUT(RIGHTS, (rights & ~(15u << (4u * k))) | RIGHTS_READ << (4u * k));
    PUT(CACHED, cached & ~(1u << k));
    PUT(BUFFER, buffered & ~(1u << k));
    w->in = 0;
    w->topRun = 0;
    w->runFrom = pictures();
    w->stands++;
    w->why = HWT_OK;
    w->on = 1;
    PUT(k, PAGE_WORD);
}

__attribute__((noinline)) static uint32_t stop(void)
{
    uint32_t p;
    __asm__ volatile ("mrs %0, cpsr\n\torr r12, %0, #0xC0\n\tmsr cpsr_c, r12" : "=r"(p) :: "r12", "memory");
    return p;
}
SMALL static void go(uint32_t p) { __asm__ volatile ("msr cpsr_c, %0" :: "r"(p) : "memory"); }

#ifdef KPR_PART
/* Homebrew: there is no card read to look after the watch at, and nothing is known of the time before it. */
ONCE void hsvWatchLend(uint32_t vector, uint32_t *entry)
{
    HsvWatch *w = &hsvWatchState;
    for (uint32_t i = 0; i < offsetof(KprLines, now) / 4u; ++i) ((uint32_t *)KPR_LINES)[i] = 0;
    w->magic = 0x48435457u;
    w->why = HWT_NOT_YET;
    w->vector = vector;
    w->lent = 1;
    entry[1] = (uint32_t)hsvWatchAbort;
    w->entry = (uint32_t)entry;
}
#endif
/* What a library's start leaves in the words that cannot be read back: 0, and 1.0 for the two rotations' scales. set 0: a bit for each word that is
 * noted and has just that; otherwise the words with a bit there get it, if nothing is known of them. */
ONCE static uint64_t asReset(HsvWatch *w, uint64_t set)
{
    uint64_t same = 0, bit = 1;
    for (uint32_t i = 0x10; i < 0x56u; i += 2u, bit += bit) {
        if ((i & ~3u) == 0x48u) continue;
        uint32_t high = 0;
        for (uint32_t k = 0; k < 4u; ++k) if (scaleAt[k] == i) high = 1;
        if (!set) { if (w->known[i] == 1u && w->known[i + 1u] == 1u && !w->value[i] && w->value[i + 1u] == high) same |= bit; }
        else if ((set & bit) && !w->known[i]) { w->value[i] = 0; w->value[i + 1u] = (uint8_t)high; w->known[i] = w->known[i + 1u] = 1; }
    }
    return same;
}
SMALL static void cacheOut(void)
{
    for (uint32_t n = 0; n < 0x400u; n += 32u)
        for (uint32_t way = 0; way < 4u; ++way) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 2" :: "r"(way << 30 | n) : "memory");
    drain();
}

ONCE static void look(uint32_t valueBits, uint32_t *entry)
{
    HsvWatch *w = &hsvWatchState;
    const uint32_t vector = valueBits & HSV_WATCH_DSI_BIOS ? 0x02FFFD9Cu : 0x027FFD9Cu, p = stop();
    const bool first = w->magic != 0x48435457u;   /* (this memory is cleared when a game is put in place) */
    bool again = false;
    uint64_t reset = first ? ~0ull : 0;
    if (first) {
        w->magic = 0x48435457u;
        w->why = HWT_NOT_YET;
#ifdef KPR_PART
        for (uint32_t i = 0; i < offsetof(KprLines, now) / 4u; ++i) ((uint32_t *)KPR_LINES)[i] = 0;
#endif
        /* the exception pointer leads through ce9's two words from the start on: a library that starts after this read leaves that
         * address alone (it would put its own handler over any higher one, game 146), or calls it from its own handler (game 360) */
        w->before = REG32(vector) == (uint32_t)entry ? entry[1] : REG32(vector);
        if (w->before == (uint32_t)hsvWatchAbort) w->before = 0;
        entry[1] = (uint32_t)hsvWatchAbort;
        written((uint32_t)entry);
        w->entry = (uint32_t)entry;
        cacheOut();                          /* and the library's note of it, which its handler reads with the caches off, goes into the memory */
    }
    /* An older library that has started again since the last read has its own handler there. Each store still came through ours, or the
     * game would not be here: the notes stay good. */
    if (w->on) REG32(w->vector) = w->entry;
    if (valueBits & HSV_WATCH_SDK5) REG32(0x02FFFD9Cu) = w->entry;   /* the newer library looks there whatever the console's exception code does, and writes both */
    if (w->hooked && REG32(vector) != w->entry) unhook(w);
    if (w->on && (GET(w->region) != w->word || ((GET(RIGHTS) >> (4u * w->region)) & 15u) != RIGHTS_READ ||
                  ((GET(CACHED) >> w->region) & 1u))) {
        /* The game has started itself again (253, once its save is made): its library has cleared the page, or it will. What was as that leaves it is
         * so either way, and as before a game's first read nothing has been drawn since. The hooks went with the old code: anew below. */
        if (valueBits & HSV_WATCH_ANEW) { reset = asReset(w, 0); unhook(w); }
        w->lost++;
        down(w, HWT_TAKEN);
        again = true;
    }
    /* (again: a game that shows its engines in turn would wait for a read in the right picture, and there may be none: 253) */
    if (!w->on && (first || again || !(REG16(0x04000304u) & 0x8000u)) && w->tries < HWT_TRIES && w->undone < HWT_TRIES && w->lost < 64u) {
        forget(w);
        up(w, vector);
        if (w->on) { (void)differs(w, true); w->look = 1; }
        if (reset && w->on) {
            /* Before its first card read a game has drawn nothing: these words are as the loader (bootloaderi clearScreens)
             * or the library's own reset left them, which is the same. */
            (void)asReset(w, reset);
            for (uint32_t k = 0; k < 4u; ++k) if (points(k) == 1u) w->dealt |= (uint8_t)(1u << k);
        }
    }
    if (w->on) {
        const uint8_t n = (uint8_t)pictures();
        const bool all = !w->hooked || (uint8_t)(n - w->compared) >= 8u;     /* (nobody stands at the routine: at each) */
        if (all) w->compared = n;
        if (transfers(w, all)) w->why = HWT_TRANSFER;
    }
    go(p);
    if (w->on && w->look && !w->hooked && w->hookTries < HWT_TRIES) hook(w);     /* (interrupts on: some ten lines of the screen, once) */
    /* for so many pictures the short look will do (128: with its two questions). Not while the hooks are still looked for, nor while a channel
     * points to the library's clear; without hooks for this one picture; and long when it is off for good */
    if (w->on) w->next = w->hooked && !w->dealt ? 128u + 8u : w->dealt || (w->look && w->hookTries < HWT_TRIES) ? 0u : 128u + 1u;
    else {
        w->next = w->hooked ? 0u : w->tries >= HWT_TRIES || w->undone >= HWT_TRIES || w->lost >= 64u ? 127u : 1u;
        w->compared = (uint8_t)pictures();
    }
}
/* From ce9 at each card read. Nearly always nothing has happened since the last one, and some games read a few bytes at a time, a hundred thousand
 * times in a minute (452); most of a look's time went into fetching its code from the memory. So first what fits into a few lines of it: is the
 * exception pointer still ours, has a channel sent anything into the page that did not come through the hooks. All else waits for the full look,
 * which says for how many pictures (HsvWatch.next). The press looks for all of it by itself. (Interrupts on: one in between can only make a difference
 * seen that is none, and the full look finds that out.) */
SMALL void hsvWatch(uint32_t valueBits, uint32_t *entry)
{
    HsvWatch *w = &hsvWatchState;
    const uint32_t next = w->next, at = HSV_LINK_BASE + HSV_HUD_OFFSET, mine = w->entry;
    __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" :: "r"(at) : "memory");       /* (as pictures() does) */
    if (((((const volatile HsvHud *)at)->pictures - w->compared) & 0xFFu) >= (next & 127u) || (valueBits & HSV_WATCH_ANEW)) goto full;
    if (next & 128u) {
        if (valueBits & HSV_WATCH_SDK5) REG32(0x02FFFD9Cu) = mine;
        if (REG32(valueBits & HSV_WATCH_DSI_BIOS ? 0x02FFFD9Cu : 0x027FFD9Cu) != mine) goto full;
        for (uint32_t r = 0x040000B0u; r != 0x040000E0u; r += 12u) {
            const uint32_t to = REG32(r + 4u);
            if (((to ^ 0x04001000u) & 0x0FFFFF80u) == 0 && (w->sent[PLACE(r)][1] != to || w->sent[PLACE(r)][0] != REG32(r))) goto full;
        }
    }
    return;
full:
    look(valueBits, entry);
}

#if HOME_HOP
/* The power button went down (hud.c step): Home may be next, and in it another game, which writes the second engine's words over. While the main
 * engine was on top the watch had stepped aside. Until the button is up again the game goes on for some pictures, and one that writes its words in
 * each of them tells them all to a watch that stands only from here on: before its own handler in this same blank. If it is no press for Home, the
 * watch goes by the same rule as ever. Nothing else brings it back here: what else sent it away still holds. */
void hsvWatchPress(void);
ONCE void hsvWatchPress(void)
{
    HsvWatch *w = &hsvWatchState;
    if (w->magic != 0x48435457u || w->on || w->why != HWT_TOP) return;
    forget(w);
    up(w, w->vector);
    if (w->on) (void)differs(w, true);
}
#endif

static uint32_t linedCount;                   /* line effects from the game's own lists (hsvWatchLined): the entry for line 1, how many halfwords each has, */
static struct { const volatile uint16_t *from; uint32_t at, many; } lined[4];     /* and where they go: a word's place in SvPaint.hidden, or */
#define COLOUR 64u                            /* the colour behind all layers, or */
#define ROW    0x80000000u                    /* a bitmap's row, and the row's place in the engine's memory */
/* The layer that shows this row in every line, and nothing else of its bitmap: 2 or 3, or 0 if none does. (What else the engine showed of
 * these bytes would be another line's dots each time: no game means that.) */
ONCE static uint32_t rowOf(const SvPaint *in, uint32_t at, uint32_t many)
{
    for (uint32_t n = 2; n < 4u; ++n) {
        const uint16_t *const m = in->hidden + 8u * (n - 2u) + 8u;             /* the four of its matrix, where it starts across and down */
        const int32_t y = (int32_t)((m[6] | (uint32_t)m[7] << 16) << 4) >> 4, last = y + 191 * (int16_t)m[3];
        const uint32_t mode = in->dispcnt & 7u, cnt = in->bgcnt[n], bytes = 256u << (cnt >> 2 & 1u);
        if (!(in->dispcnt >> (8u + n) & 1u) || !(mode == 5u || (n == 3u && (mode == 3u || mode == 4u)))) continue;
        if ((cnt & 0xC0C0u) != 0x4080u || 2u * many != bytes || m[0] != 0x100u || m[1] || m[2]) continue;      /* 256 x 256 dots of 8 or 16 bits, not coarse */
        if (y >> 8 == last >> 8 && ((cnt & 0x1F00u) << 6) + ((uint32_t)(y >> 8) & 255u) * bytes == at && (uint32_t)y < 0x10000u) return n;
    }
    return 0;
}
ONCE bool hsvWatchWords(SvPaint *in, uint64_t need, uint64_t *unknown)
{
    HsvWatch *w = &hsvWatchState;
    uint64_t no = 0, bit = 1;
    (void)transfers(w, true);
    for (uint32_t n = 0; n < SVP_WORDS; ++n, bit += bit) {
        const uint32_t o = 0x10u + 2u * n;
        in->hidden[n] = (uint16_t)(w->value[o] | w->value[o + 1u] << 8);
        uint32_t known = w->known[o] & w->known[o + 1u];
        if (known == 2u) for (uint32_t k = known = 0; k < linedCount; ++k) known |= n - lined[k].at < lined[k].many;     /* (only while its list runs) */
        if (!known) no |= bit;
    }
    in->fedBy = 0;
    for (uint32_t k = 0; k < linedCount; ++k) if ((lined[k].at & ROW) && !(in->fedBy = rowOf(in, lined[k].at & ~ROW, lined[k].many))) no |= need;
    *unknown = need & no;
    return !*unknown;
}
/* A transfer the game repeats by itself (the supervisor lets it run on during the hold): does the painting know what it does? One at each
 * blank changes nothing on the way down the picture. One at each line's end has a list with an entry for every line but the first: into the
 * write-only words, where the first has what was noted (not the turned layers' starting points, which count on by themselves from line to
 * line, nor the words the supervisor reads itself); the colour behind all layers (game 269); the one row of a bitmap (game 220). For
 * these two the entry before the list is the first line's (hsvWatchSent has looked).
 * Beside line effects the game makes itself (sv_lines.h) none: which of the two came last at a line's end nobody has seen. */
ONCE static bool hsvWatchLined(uint32_t cntHigh)
{
    const uint32_t from = REG32(cntHigh - 10u), to = REG32(cntHigh - 6u), ctl = REG32(cntHigh - 2u), when = ctl >> 27 & 7u, down = ctl >> 21 & 3u;
    const uint32_t count = ctl & 0x1FFFFFu, many = ctl & 0x04000000u ? 2u * count : count;
    uint32_t at = ((to & 0xFFFu) - 0x10u) / 2u;
    const HsvWatch *w = &hsvWatchState;
    const uint32_t n = PLACE(cntHigh - 10u);
#ifdef HSV_KEPT
    const bool fresh = true; (void)n;        /* (they are started anew for each picture) */
#else
    const bool fresh = (uint8_t)(pictures() - w->begun[n]) < 4u;       /* started for this picture: the ARM7 counts one or two more after the game's last (game 220: two) */
#endif
    if (when == 1u) return true;
    if (when != 2u || w->hot || (from >> 24) != 2u || (ctl >> 23 & 3u) || (down != 3u && (down != 2u || count != 1u)) || !many || linedCount == 4u) return false;
    if ((to >> 12) != 0x04001u) {
        if (!fresh || !(w->topped >> n & 1u)) return false;
        at = COLOUR;
        if (to != 0x05000400u) at = ROW | (to & 0x1FFFFu);
        if (at == COLOUR && many != 1u) return false;
    } else {
        if ((to & 1u) || at >= SVP_WORDS || many > SVP_WORDS - at) return false;
        for (uint32_t i = at; i < at + many; ++i) if (!((i - 12u) & ~11u) || i == 28u || i == 29u || i == 32u || i == 33u || (!fresh && w->known[0x10u + 2u * i] == 2u)) return false;
    }
    lined[linedCount].from = (const volatile uint16_t *)from;
    lined[linedCount].at = at;
    lined[linedCount++].many = many;
    return true;
}
static void (*const volatile painter)(const SvPaint *, uint16_t *, uint32_t, uint32_t) = svPaintLines;
#ifdef HSV_KEPT
#define LISTED 1                             /* inside the hold the lists are the resident part's: their last row is the first line's (home_lines.h) */
#else
#define LISTED 0
#endif
ONCE static void paintLines(SvPaint *in, uint16_t *out, uint32_t from, uint32_t to)
{
    if (!linedCount) { painter(in, out, from, to); return; }
    for (uint32_t y = from, n; y < to; y += n, out += 256u * n) {
        n = y ? 4u : 1u;                     /* lines alike go together: four at once are the quickest */
        if (n > to - y) n = to - y;
        for (uint32_t k = 0; k < linedCount; ++k) {
            const uint32_t many = lined[k].many, at = lined[k].at;
            const volatile uint16_t *l = lined[k].from + (LISTED && !y ? 191 : (int32_t)(y - 1u)) * (int32_t)many;
            if (at & ROW) { in->fed = (const volatile uint8_t *)l - (at & ~ROW); n = 1; continue; }
            uint16_t *const is = at == COLOUR ? in->pal : in->hidden + at;
            for (uint32_t i = 0; i < many; ++i) {
                if (y || LISTED || at == COLOUR) is[i] = l[i];
                for (uint32_t m = 1; m < n; ++m) if (l[i + m * many] != l[i]) n = m;
            }
        }
        painter(in, out, y, y + n);
    }
}
ONCE uint32_t hsvWatchStands(const uint32_t *cp15)
{
    HsvWatch *w = &hsvWatchState;
    linedCount = 0;
    if (w->magic != 0x48435457u) return HWT_NOT_YET;
    w->moved = pictures() - w->split < 2u && (uint16_t)(w->split - w->splitBefore) <= 2u;   /* (2: one picture's number may be missed) */
#ifdef HSV_KEPT
    { const KprLines *l = (const KprLines *)KPR_LINES; if (l->state == HLN_THERE && l->why == HLN_OK && !l->left) w->moved = 0; }   /* all of it is in lists */
#endif
    if (!w->on) return w->why;
    if (!(cp15[0] & 1u) || cp15[1u + w->region] != w->word || ((cp15[12] >> (4u * w->region)) & 15u) != RIGHTS_READ ||
        REG32(w->vector) != w->entry) return HWT_TAKEN;
    return HWT_OK;
}

/* The painter's code in the instruction memory, the palette and the line being made in the data memory: what the game has
 * there is kept and put back. Interrupts are off, nothing else runs between the two. */
typedef struct Fast { uint16_t pal[512]; SvPaintWork work; } Fast;
extern uint32_t __fast_at[], __fast_end[], __fast_from[];
#define FAST 0x3400u                         /* homehud.ld itcm */
_Static_assert(sizeof(Fast) + FAST <= HSV_PAINT_KEEP && !(sizeof(Fast) & 3u), "the painter's memory");
SMALL static void words(volatile uint32_t *to, const volatile uint32_t *from, uint32_t bytes) { for (uint32_t i = 0; i < bytes / 4u; ++i) to[i] = from[i]; }
ONCE static void paintBegin(SvPaint *in, uint32_t dtcm, uint32_t *keep)
{
    Fast *f = (Fast *)dtcm;
    const uint32_t n = (uint32_t)__fast_end - (uint32_t)__fast_at;
    words(keep, (uint32_t *)dtcm, sizeof(Fast));
    words(keep + sizeof(Fast) / 4u, __fast_at, n);
    words(__fast_at, __fast_from, n);
    words((uint32_t *)(void *)f->pal, (const volatile uint32_t *)0x05000400u, sizeof f->pal);
    in->pal = f->pal;
    in->work = &f->work;
}
ONCE static void paintEnd(uint32_t dtcm, const uint32_t *keep)
{
    words(__fast_at, keep + sizeof(Fast) / 4u, (uint32_t)__fast_end - (uint32_t)__fast_at);
    words((uint32_t *)dtcm, keep, sizeof(Fast));
}

#if !defined HSV_KEPT && !defined KPR_PART
#include "home_hw_words.h"
#include "homeGuestAbi.h"
_Static_assert(0xA000u + sizeof(Fast) <= HSV_PAINT_ROOM, "sv_watch.h");
/* HsvTop.aside. The blocks lie one behind the other as in the picture memory (home_supervisor.h HSV_HW_VIDEO), so C, D, H and I behind it are read where they are.
 * `room`: the extended palettes, and behind them the painter's fast data from one stretch of rows to the next. */
ONCE static bool paintAside(SvPaint *in, uint32_t to, uint32_t from, uint32_t dtcm, uint32_t *keep, uint8_t *room)
{
    const HsvHwWords *W = (const HsvHwWords *)HSV_HW_WORDS;
    const HsvWatch *w = &hsvWatchState;
    const uint32_t C = HSV_HW_VIDEO + 0x40000u, D = HSV_HW_VIDEO + 0x60000u, H = HSV_HW_VIDEO + 0x98000u, I = HSV_HW_VIDEO + 0xA0000u;
    uint32_t *const fast = (uint32_t *)(void *)(room + 0xA000u);
    if (!from) {
        uint32_t why = 0;
        if ((W->powcnt1 & 0x8203u) != 0x8203u || w->magic != 0x48435457u || w->hot) return false;      /* its main engine is below, or the picture's words change on the way down */
        in->dispcnt = W->dispcnt[1];
        for (uint32_t n = 0; n < 4u; ++n) in->bgcnt[n] = W->bgcnt[1][n];
        in->winin = W->winin[1]; in->winout = W->winout[1]; in->bldcnt = W->bldcnt[1]; in->bldalpha = W->bldalpha[1];
        const uint64_t need = svPaintNeeds(in, &why);
        if (why) return false;
        uint64_t bit = 1;
        for (uint32_t n = 0; n < SVP_WORDS; ++n, bit += bit) {
            const uint32_t o = 0x10u + 2u * n;
            if ((need & bit) && !(w->known[o] & w->known[o + 1u] & 1u)) return false;
            in->hidden[n] = (uint16_t)(w->value[o] | w->value[o + 1u] << 8);
        }
        in->bg = (const volatile uint8_t *)((W->vramcnt[2] & 0x87u) == 0x84u ? C : H);
        in->obj = (const volatile uint8_t *)((W->vramcnt[3] & 0x87u) == 0x84u ? D : I);
        in->bgExt = (uint16_t *)(void *)room;
        in->objExt = (uint16_t *)(void *)(room + 0x8000u);
        in->oam = (const uint16_t *)(HSV_HW_OAM + 0x400u);
        in->fedBy = 0;
        words((uint32_t *)(void *)room, (const volatile uint32_t *)H, 0x8000u);
        words((uint32_t *)(void *)(room + 0x8000u), (const volatile uint32_t *)I, 0x2000u);
    }
    paintBegin(in, dtcm, keep);
    words((uint32_t *)dtcm, from ? fast : (const uint32_t *)(HSV_HW_PALETTE + 0x400u), from ? sizeof(Fast) : 0x400u);
    painter(in, (uint16_t *)(to + 512u * from), from, from + HGA_LOWER_ROWS);
    words(fast, (const uint32_t *)dtcm, sizeof(Fast));
    paintEnd(dtcm, keep);
    return true;
}
const HsvTop hsvTop = { &hsvWatchState, hsvWatchWords, hsvWatchStands, svPaintNeeds, paintLines, paintBegin, paintEnd, hsvWatchLined, paintAside };
#else
const HsvTop hsvTop = { &hsvWatchState, hsvWatchWords, hsvWatchStands, svPaintNeeds, paintLines, paintBegin, paintEnd, hsvWatchLined, 0 };
#endif
