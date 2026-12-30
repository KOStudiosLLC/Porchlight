/* lines9.c - the line effects of a program whose interrupt has no time for the notes (kept_lines.h): noted while the program already stands.
 *
 * A noted store costs some hundred steps: the watch meets every store into the first engine's page. An interrupt with a dozen of them at every line (an
 * emulator that scrolls each line by itself) then takes three lines instead of a third of one, and two lines of three are missing in the notes. Several
 * pictures of a running program can not be put together, things move from one to the next. But both processors stand at the start of a visit, and all of
 * the program's memory is still where it was: here its handler is called at every line's end, as the console calls it, and nothing else of it runs. The
 * same line has the same values in each picture then.
 *
 * LEARN: at a line that had no such call yet, and that the call before left in time for, both pages are closed; at all others they are open. Three or four
 * pictures give all lines. This only says which instructions store for the picture, and where to: a handler that asks for the line behind some
 * stores of the console's bookkeeping gets the next one by then.
 * FAST: each of those instructions is a jump now, to a piece of code that does the store and notes it (piece). No page is closed: every call takes hardly
 * longer than ever, and one picture gives all lines. Then the instructions are back.
 * SLOW: the values out of calls with closed pages, as in LEARN: for a store that no jump can stand for (short instructions, lists of registers).
 *
 * The last call is always the one for the line the program was stopped behind: what the handler leaves in memory is what stood there. The registers are
 * put back as the program left them.
 * Not for a program with a vector table of its own: the newest library may change to another thread at the end of an interrupt. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "home_supervisor.h"
#include "home_keeper.h"
#include "home_lines.h"
#include "k9_state.h"

#define REG8(a)  (*(volatile uint8_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))
#define R_DISPSTAT 0x04000004u
#define R_VCOUNT   0x04000006u
#define R_IME      0x04000208u
#define R_IE       0x04000210u
#define LINE_END   2u                        /* its interrupt; and the flag in DISPSTAT */
#define LINES      ((KprLines *)KPR_LINES)
#define KEEPER9    ((const volatile KprHeader *)KPR_A9_BASE)
#define PICTURES   12u                       /* then what the running program gave has to do */

/* The room of the lists, which are made afterwards: the stores of one line after the other (value | halfword << 16 | engine << 24, a byte: | BYTE, the
 * upper one: | ODD), then HEAD, the notes as they were, then where each line's begin (+ 1; 0: not noted yet) */
#define HEAD  offsetof(KprLines, event)
#define AT    ((uint16_t *)(KPR_LINES_END - 384u))
#define KEPT  ((uint32_t *)(KPR_LINES_END - 384u - HEAD))
#define STORE ((uint32_t *)KPR_LINES_ROWS)
#define STORES ((KPR_LINES_END - 384u - HEAD - KPR_LINES_ROWS) / 4u)
#define ONCE   128u                          /* so many of them one call may need */
#define ROOM   (STORES - ONCE)               /* the notes end here; behind it lies what a call writes that is not noted */
#define BYTE  (1u << 22)
#define ODD   (1u << 23)
#define DONE  0xFFFFFFFFu                    /* behind each line's */
_Static_assert(!(HEAD & 3u), "copied by words");

extern void brewLine9(uint32_t handler, uint32_t stack);        /* brew.s */
static uint32_t stores;

/* from the watch's handler, with the store done (sv_watch.c hsvWatchNote) */
static void stored(uint32_t a, uint32_t v, uint32_t size, const uint32_t *frame)
{
    (void)frame;
    const uint32_t e = a >> 12 & 1u, o = a & 0xFFFu;
    for (uint32_t i = 0; i < size; i += 2u, v >>= 16) {
        const uint32_t h = (o + i) >> 1;
        if (h >= HLN_HALVES || h == 2u || h == 3u) continue;    /* (the beam's own two) */
        if (stores < ROOM - 1u) STORE[stores++] = (v & (size == 1u ? 0xFFu : 0xFFFFu)) | h << 16 | e << 24 | (size == 1u ? BYTE | (o & 1u ? ODD : 0u) : 0u);
    }
}

/* The instructions that store for the picture: where they are, what stood there, and where they store to (address | size << 29) */
#define PLACES 24u
#define WORDS  416u                          /* for the pieces: 17 each, of a whole word's store 23 */
static uint32_t place[PLACES], was[PLACES], set[PLACES], to[PLACES], places, words, met;
static bool unfit;                           /* there is one that no jump can stand for */
static uint32_t code[WORDS] __attribute__((aligned(32)));
static uint32_t *volatile cursor;            /* where the next note goes */

static void learnt(uint32_t a, uint32_t v, uint32_t size, const uint32_t *frame)
{
    (void)v;
    const uint32_t o = a & 0xFFFu, w = a | size << 29;
    if (o >= 2u * HLN_HALVES || (o >= 4u && o < 8u)) return;    /* not the picture's */
    if (++met > ONCE / 2u || !frame || frame[1] & 0x20u) { unfit = true; return; }   /* (more of them than there is room for; short instructions) */
    const uint32_t pc = (frame[3] & ~3u) - 8u;
    uint32_t i = 0;
    while (i < places && place[i] != pc) ++i;
    if (i == places) {
        if (places == PLACES) { unfit = true; return; }
        place[places] = pc;
        was[places] = *(const uint32_t *)pc;
        to[places++] = w;
    } else if (to[i] != w) unfit = true;                        /* (a loop over several registers) */
}

/* what was written as data is what runs */
__attribute__((target("arm"), noinline)) static void ready(const uint32_t *p, uint32_t n)
{
    for (uint32_t a = (uint32_t)p & ~31u; a < (uint32_t)(p + n); a += 32u) {
        __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" : : "r"(a) : "memory");
        __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" : : "r"(0) : "memory");
        __asm__ volatile ("mcr p15, 0, %0, c7, c5, 1" : : "r"(a) : "memory");
    }
}
static uint32_t jump(uint32_t from, uint32_t goal, uint32_t when)       /* the instruction; 0: too far */
{
    const int32_t d = (int32_t)(goal - (from + 8u));
    return d < -0x02000000 || d > 0x01FFFFFC ? 0u : (when & 0xF0000000u) | 0x0A000000u | ((uint32_t)d >> 2 & 0x00FFFFFFu);
}
/* The store itself, then a note at the cursor; every register and the flags stay. 0: not for this one. Else its first word, and `code` has it */
static uint32_t *piece(uint32_t i)
{
    const uint32_t x = was[i], size = to[i] >> 29, o = to[i] & 0xFFFu, d = x >> 12 & 15u, n = x >> 16 & 15u;
    uint32_t used = 1u << d | 1u << n, mine;
    if (x >> 28 == 15u) return 0;
    if ((x & 0x0E1000F0u) == 0x000000B0u) { mine = 2u; if (!(x & 0x00400000u)) used |= 1u << (x & 15u); }
    else if ((x & 0x0C100000u) == 0x04000000u && (x & 0x02000010u) != 0x02000010u) { mine = x & 0x00400000u ? 1u : 4u; if (x & 0x02000000u) used |= 1u << (x & 15u); }
    else return 0;
    if (mine != size || used >> 15 || d == n || words + 23u > WORDS) return 0;
    uint32_t a = 0, b;                       /* two registers that it does not use */
    while (used >> a & 1u) ++a;
    b = a + 1u;
    while (used >> b & 1u) ++b;
    uint32_t *const c = &code[words], *p = c;
    const uint32_t body = size == 4u ? 18u : 12u;               /* behind it: the two registers, the cursor's address, the note's upper halves */
    uint32_t *const kept = c + body;
#define NEAR(load, r, w) (*p = (load ? 0xE59F0000u : 0xE58F0000u) | (r) << 12 | (uint32_t)((uint8_t *)(kept + (w)) - (uint8_t *)p - 8), ++p)
    *p++ = 0xE0000000u | (x & 0x0FFFFFFFu);
    NEAR(0, a, 0u);
    NEAR(0, b, 1u);
    for (uint32_t half = 0; half < (size + 1u) / 2u; ++half) {
        if (half) *p++ = 0xE1A00820u | a << 12 | d;             /* mov a, d, lsr #16 */
        else { NEAR(1, a, 2u); *p++ = 0xE5900000u | a << 16 | b << 12; }        /* ldr b, [a] */
        *p++ = 0xE0C000B4u | b << 16 | (half ? a : d) << 12;    /* strh .., [b], #4 */
        if (half) NEAR(1, a, 2u);
        *p++ = 0xE5800000u | a << 16 | b << 12;                 /* str b, [a] */
        NEAR(1, a, 3u + half);
        *p++ = 0xE14000B2u | b << 16 | a << 12;                 /* strh a, [b, #-2] */
        kept[3u + half] = ((o >> 1) + half) | (to[i] >> 12 & 1u) << 8 | (size == 1u ? (BYTE | (o & 1u ? ODD : 0u)) >> 16 : 0u);
    }
    NEAR(1, a, 0u);
    NEAR(1, b, 1u);
#undef NEAR
    kept[2] = (uint32_t)&cursor;
    if (!(*p = jump((uint32_t)p, place[i] + 4u, 0xE0000000u))) return 0;
    words += body + (size == 4u ? 5u : 4u);
    return c;
}
static bool jumps(void)                      /* each place becomes one, or none */
{
    uint32_t *p[PLACES];
    words = 0;
    for (uint32_t i = 0; i < places; ++i) if (!(p[i] = piece(i))) return false;
    ready(code, words);
    for (uint32_t i = 0; i < places; ++i) if (!(set[i] = jump(place[i], (uint32_t)p[i], was[i]))) return false;
    for (uint32_t i = 0; i < places; ++i) { *(uint32_t *)place[i] = set[i]; ready((uint32_t *)place[i], 1u); }
    return true;
}
static void back(void)                       /* (one that the program has written over meanwhile is the program's) */
{
    for (uint32_t i = 0; i < places; ++i) if (*(uint32_t *)place[i] == set[i]) { *(uint32_t *)place[i] = was[i]; ready((uint32_t *)place[i], 1u); }
}

/* the picture's own words from the lines' stores, as if one picture had given all */
static void together(KprLines *l)
{
    uint16_t now[2][HLN_HALVES];
    for (uint32_t e = 0; e < 2u; ++e) for (uint32_t h = 0; h < HLN_HALVES; ++h) {
        now[e][h] = l->flags[e][h] & HLN_FIRST ? l->first[e][h] : l->now[e][h];
        l->flags[e][h] &= HLN_KNOWN | HLN_HALF;
    }
    l->count = 0;
    for (uint32_t y = 0; y < 192u; ++y) for (const uint32_t *s = &STORE[AT[y] - 1u]; *s != DONE; ++s) {
        const uint32_t h = *s >> 16 & 63u, e = *s >> 24;
        const uint16_t x = (uint16_t)(!(*s & BYTE) ? *s : *s & ODD ? (now[e][h] & 0xFFu) | (*s & 0xFFu) << 8 : (now[e][h] & 0xFF00u) | (*s & 0xFFu));
        uint8_t *const f = &l->flags[e][h];
        if (!(*f & HLN_KNOWN)) {             /* its first value counts from the top on; one byte is none before the other has come, too */
            now[e][h] = l->now[e][h] = x;
            if (*s & BYTE) { *f |= *s & ODD ? HLN_HIGH : HLN_LOW; if (~*f & HLN_HALF) continue; }
            *f |= HLN_KNOWN;
        }
        if (!HLN_START(h)) {
            if (now[e][h] == x) continue;
            if (!y) { now[e][h] = x; if (x != l->now[e][h]) { *f |= HLN_FIRST; l->first[e][h] = x; } continue; }        /* from the top on */
        }
        if (!(*f & HLN_CHANGED)) { *f |= HLN_CHANGED | HLN_FIRST; l->first[e][h] = now[e][h]; }
        if (l->count < HLN_EVENTS) l->event[l->count++] = x | y << 16 | h << 24 | e << 30;
        else l->why = HLN_FULL;
        now[e][h] = x;
    }
    /* one value from top to bottom, and another one stands in the blank */
    for (uint32_t e = 0; e < 2u; ++e) for (uint32_t h = 0; h < HLN_HALVES; ++h)
        if ((l->flags[e][h] & (HLN_KNOWN | HLN_CHANGED)) == HLN_KNOWN && now[e][h] != l->now[e][h]) { l->flags[e][h] |= HLN_FIRST; l->first[e][h] = now[e][h]; }
}

/* where a line comes in the picture that begins behind the one the program was stopped at: 0 to 262 */
static uint32_t since(const HsvState *S, uint32_t line) { return line > S->entryLine ? line - S->entryLine - 1u : line + 262u - S->entryLine; }

/* The handler at each line's end until every line has been noted, and on to the line the program was stopped behind. False: not in PICTURES.
 * A handler that takes longer than two lines steps over some, and over the same ones in each picture, as the blank brings it into step again: the line
 * it was stopped behind may be one of them. When a whole picture has gone by without that line, only this one is still called. */
enum { LEARN, FAST, SLOW };
static bool lines(const HsvState *S, KprLines *l, uint32_t stack, uint32_t way)
{
    /* The program's own. Where a save is looked after, that word has brewTick9 (brew.s), which works on the stack this visit stands on. */
    extern const uint32_t brewTickGame;
    const uint32_t handler = brewTickGame ? brewTickGame : *(const uint32_t *)KEEPER9->handler;
    const KprLines *const as = (const KprLines *)KEPT;          /* (as the program's own picture left them) */
    void (*const page)(uint32_t) = (void (*)(uint32_t))KEEPER9->page;
    page(HLN_OPEN_WORD);
    uint32_t last = REG16(R_VCOUNT), left = 192u, v, before = 0, pictures = 0, over = 0;       /* over: the picture in which all was done, + 1 */
    l->store = (uint32_t)(way == LEARN ? learnt : stored);
    for (uint32_t y = 0; y < 192u; ++y) AT[y] = 0;
    stores = 0;
    for (;;) {
        bool fresh = false;
        while ((v = REG16(R_VCOUNT)) == last || !(REG16(R_DISPSTAT) & LINE_END)) if (v != last) fresh = true;
        last = v++;
        if (v == 263u) v = 0;
        const uint32_t at = since(S, v);
        if (at <= before) {                  /* another picture: from the top as the program's began */
            ++pictures;
            for (uint32_t e = 0; e < 2u; ++e) for (uint32_t h = 0; h < HLN_HALVES; ++h)
                if (as->flags[e][h] & HLN_FIRST) REG16(0x04000000u + 0x1000u * e + 2u * h) = as->first[e][h];
        }
        before = at;
        if (over && pictures > over && v != S->entryLine) continue;
        const bool note = !over && fresh && v < 192u && !AT[v] && stores < ROOM - ONCE;
        cursor = &STORE[note ? stores : ROOM];
        met = 0;
        if (note) { AT[v] = (uint16_t)(stores + 1u); --left; }
        REG32(R_IE) = LINE_END;
        REG32(R_IME) = 1;
        if (note && way != FAST) page(HLN_BOTH_WORD);
        brewLine9(handler, stack);
        if (note && way != FAST) page(HLN_OPEN_WORD);
        REG32(R_IME) = 0;
        if (note) {
            if (way == FAST) stores = (uint32_t)(cursor - STORE);
            STORE[stores++] = DONE;
        }
        if (!over && (!left || pictures > PICTURES || (way == LEARN && unfit) || stores >= ROOM - ONCE)) over = pictures + 1u;
        if (over && v == S->entryLine) return !left && stores < ROOM;
    }
}

void brewStill9(const HsvState *S)
{
    KprLines *l = LINES;
    const uint32_t *const top = (const uint32_t *)KEEPER9->bssEnd - 2u;        /* k9_start.s homeVector: the program's interrupt stack, and the console's code it came from */
    if (!KEEPER9->vector || l->state != HLN_THERE || l->seq != S->lastSeq || !l->late || !(l->may & LINE_END) || top[1] >> 16 != 0xFFFFu) return;
    uint32_t *const stack = (uint32_t *)top[0], under[5];       /* (five words of homeVector's lie on it: the handler finds it as ever) */
    for (uint32_t i = 0; i < 5u; ++i) under[i] = stack[i];
    for (uint32_t i = 0; i < HEAD / 4u; ++i) KEPT[i] = ((const uint32_t *)l)[i];
    while (REG16(R_VCOUNT) < 192u) {}
    REG32(R_IE) = S->ie;
    bool good = !((bool (*)(uint32_t))KEEPER9->lines)(l->seq);
    if (good) {
        l->pass = 3;
        places = 0;
        unfit = false;
        const uint32_t s = (uint32_t)(stack + 5);
        good = lines(S, l, s, LEARN);
        if (good && !unfit && jumps()) { good = lines(S, l, s, FAST); back(); }
        else if (good || unfit) good = lines(S, l, s, SLOW);
        good = good && l->why == HLN_OK;
        l->drawn = 1;
        /* the registers as the program left them: it may not have come to all of the blank's lines that were called here */
        const KprLines *const as = (const KprLines *)KEPT;
        for (uint32_t e = 0; e < 2u; ++e) for (uint32_t h = 0; h < HLN_HALVES; ++h) {
            const uint32_t a = 0x04000000u + 0x1000u * e + 2u * h, f = as->flags[e][h], x = as->now[e][h];
            if (f & HLN_KNOWN) REG16(a) = (uint16_t)x;
            else if (f & HLN_LOW) REG8(a) = (uint8_t)x;         /* (the other byte is the program's still: nobody here knows it) */
            else if (f & HLN_HIGH) REG8(a + 1u) = (uint8_t)(x >> 8);
        }
        ((bool (*)(uint32_t))KEEPER9->lines)(l->seq);           /* the region is the program's again */
    }
    REG32(R_IE) = 0;
    for (uint32_t i = 0; i < HEAD / 4u; ++i) ((uint32_t *)l)[i] = KEPT[i];
    for (uint32_t i = 0; i < 5u; ++i) stack[i] = under[i];
    if (good) together(l);
}
