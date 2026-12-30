/* k9_lines.c - the program's line effects go on while it is held (home_lines.h): lists of halfwords, one row a line, sent by a channel at each line's
 * end for the line after it; the last row for the first line of the next picture. In every blank each list begins anew. The rows stand there more than
 * once where there is room: a blank that is missed (somebody is busy) then changes nothing. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "home_supervisor.h"
#include "home_keeper.h"
#include "home_lines.h"
#include "sv_watch.h"

#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))
#define R_DMA(n) (0x040000B0u + 12u * (n))
#define LINES ((KprLines *)KPR_LINES)
#define ROWS_END (((const KprBox *)KPR_BOX)->starts ? KPR_START : KPR_LINES_END)
#define AT_LINE_END 0x92600000u              /* a channel's control: on, at each line's end, again and again, halfwords, to the same place each time */
#define PLAYED 0x2Bu                         /* the halfwords 0x00-0x54: behind them stands the brightness, which is the visit's */
#define GAP 2u                               /* words between two that change: sent too, rather than one more channel */
#define TIMES 4u

extern void hsvDcCleanLine(const volatile void *p);
extern void hsvWatchRegion(uint32_t region, uint32_t word);
static bool playing, still;
static uint16_t last;

/* The end is a list of stores, made ahead (it takes the notes' place, which nobody reads any more): it has to go by between the end of the last line
 * and the program's first instruction. First halfwords (address << 16 | value), then the channels' own registers (address, value). */
static uint32_t ends, wide;
static void end(uint32_t a, uint32_t v)
{
    LINES->event[ends++] = a << 16 | (v & 0xFFFFu);
    if ((a & 0x1FFFu) - 0x1000u < 0x56u) {   /* the watch does not see them: its notes here */
        for (uint32_t i = 0, o = a & 0xFFFu; i < 2u; ++i) { hsvWatchState.value[o + i] = (uint8_t)(v >> (8u * i)); hsvWatchState.known[o + i] = 1; }
    }
}

/* Words the picture had from top to bottom and that got another value behind its last line: the picture's for the visit, the other one again at the end.
 * The watch's notes go with them: out of these the visit paints. */
static void steady(bool the)
{
    KprLines *l = LINES;
    for (uint32_t e = 0; e < 2u; ++e) for (uint32_t h = 0; h < PLAYED; ++h) {
        if ((l->flags[e][h] & (HLN_FIRST | HLN_CHANGED)) != HLN_FIRST) continue;
        const uint16_t v = the ? l->first[e][h] : l->now[e][h];
        if (!the) { end(0x04000000u + (e << 12) + 2u * h, v); continue; }
        REG16(0x04000000u + (e << 12) + 2u * h) = v;
        if (e) { hsvWatchState.value[2u * h] = (uint8_t)v; hsvWatchState.value[2u * h + 1u] = (uint8_t)(v >> 8); }
    }
}

/* does the word change from line to line in a way a list can give back? */
static bool moves(uint32_t e, uint32_t h)
{
    const KprLines *l = LINES;
    if (h >= PLAYED || !(l->flags[e][h] & HLN_CHANGED)) return false;
    if (!HLN_START(h)) return true;
    uint32_t n = 0;                          /* a turned layer's starting point counts on by itself: only if every line had its own */
    for (uint32_t i = 0; i < l->count; ++i) n += l->event[i] >> 30 == e && (l->event[i] >> 24 & 63u) == h;
    return n >= 191u;
}
/* the words from h on that go into one list; 0: none */
static uint32_t together(uint32_t e, uint32_t h)
{
    if (!moves(e, h)) return 0;
    uint32_t many = 1;
    for (uint32_t gap = 0; gap <= GAP && h + many + gap < PLAYED;) {
        const uint32_t i = h + many + gap;
        if (moves(e, i)) { many += gap + 1u; gap = 0; }
        else if ((LINES->flags[e][i] & (HLN_KNOWN | HLN_CHANGED)) == HLN_KNOWN && !HLN_START(i)) ++gap;
        else break;
    }
    return many;
}
/* a transfer of the program's own: can it be played from a copy? The bytes of its row */
static uint32_t ownRow(uint32_t n, uint32_t c)
{
    const uint32_t when = c >> 27 & 7u, to = c >> 21 & 3u, units = c & 0x1FFFFFu, bytes = units << (c >> 26 & 1u ? 2 : 1);
    if (!(c & 1u << 25) || (when != 2u && when != 3u) || (c >> 23 & 3u) || (to != 3u && (to != 2u || units != 1u))) return 0;
    return (REG32(R_DMA(n)) >> 24) == 2u && bytes <= (ROWS_END - KPR_LINES_ROWS) / 192u ? bytes : 0u;
}

/* from this moment on: in a blank from the first row, else from the row of the line that is being drawn */
static void start(const HlnList *c)
{
    uint32_t y = REG16(0x04000006u);
    if (y < 192u) y += REG16(0x04000004u) >> 1 & 1u;
    if (y >= 192u) {                         /* the first line's words, which the last row sends otherwise */
        const volatile uint16_t *row = (const volatile uint16_t *)(c->from + 191u * c->bytes);
        for (uint32_t i = 0; i < c->bytes / 2u; ++i) REG16(c->to + 2u * i) = row[i];
        y = 0;
    }
    REG16(c->control) = (uint16_t)(c->how & 0x7FFFu);
    REG32(c->control - 10u) = c->from + y * c->bytes;
    REG32(c->control - 6u) = c->to;
    REG16(c->control - 2u) = c->units;
    REG16(c->control) = c->how;
    REG32(c->control - 10u) = c->from;       /* (the channel has taken the other; whoever starts it anew in a blank finds this) */
}
static void startAll(void) { for (uint32_t i = 0; i < LINES->lists; ++i) start(&LINES->list[i]); }

static void add(uint32_t from, uint32_t to, uint32_t n, uint32_t bytes, uint32_t control, const uint16_t *left)
{
    HlnList *c = &LINES->list[LINES->lists++];
    c->from = from;
    c->to = to;
    c->control = R_DMA(n) + 10u;
    c->bytes = (uint16_t)bytes;
    c->units = (uint16_t)control;
    c->how = (uint16_t)(control >> 16);
    c->left = left;
}

void linesHold(const uint32_t *stopped, uint32_t seq)
{
    KprLines *l = LINES;
    playing = still = false;
    ends = wide = 0;
    if (!hsvWatchState.magic) return;        /* no watch in this program: this memory is not ours either */
    l->lists = l->left = 0;
    for (uint32_t n = 0; n < 4u; ++n) for (uint32_t i = 0; i < 3u; ++i) l->channel[n][i] = REG32(R_DMA(n) + 4u * i);
    still = l->state == HLN_THERE && l->seq == seq;
    const bool notes = still && l->count;
    if (still) steady(true);
    uint32_t all = 0, at = KPR_LINES_ROWS, busy = 0;
    for (uint32_t n = 0; n < 4u; ++n) {
        if (stopped[n]) { busy |= 1u << n; all += (ownRow(n, stopped[n]) + 3u) & ~3u; }
        else if (l->channel[n][2] >> 31) busy |= 1u << n;       /* on still: a real card's, which goes on behind the visit (k9_main.c transfersStop) */
    }
    if (notes) for (uint32_t e = 0; e < 2u; ++e) for (uint32_t h = 0, m; h < PLAYED; h += m + 1u) {
        m = together(e, h);
        all += (2u * m + 3u) & ~3u;
        if (e && !m && (l->flags[e][h] & HLN_CHANGED)) ++l->left;
    }
    if (!all) return;
    l->times = (ROWS_END - KPR_LINES_ROWS) / (192u * all);
    if (l->times > TIMES) l->times = TIMES;
    if (!l->times) l->times = 1;             /* not all of them fit: the first do */
    #define ROOM(bytes) (at + 192u * l->times * (bytes) <= ROWS_END)

    for (uint32_t n = 0; n < 4u; ++n) {
        const uint32_t bytes = stopped[n] ? ownRow(n, stopped[n]) : 0u;
        if (!bytes || !ROOM(bytes)) continue;
        const uint16_t *from = (const uint16_t *)REG32(R_DMA(n));
        uint16_t *row = (uint16_t *)at;
        for (uint32_t t = 0; t < l->times; ++t) for (uint32_t i = 0; i < 96u * bytes; ++i) *row++ = from[i];
        add(at, REG32(R_DMA(n) + 4u), n, bytes, stopped[n] & ~0x40000000u, (const uint16_t *)(at + 191u * bytes));
        at = (uint32_t)row;
    }
    if (notes) for (uint32_t e = 0; e < 2u; ++e) for (uint32_t h = 0, many; h < PLAYED; h += many + 1u) {
        many = together(e, h);
        if (!many) continue;
        uint32_t n = 0;
        while (n < 4u && (busy >> n & 1u)) ++n;
        if (n == 4u || !ROOM(2u * many)) { l->left += e; continue; }
        busy |= 1u << n;
        uint16_t now[PLAYED];
        for (uint32_t i = 0; i < many; ++i) now[i] = l->flags[e][h + i] & HLN_FIRST ? l->first[e][h + i] : l->now[e][h + i];
        for (uint32_t y = 0, j = 0; y < 192u; ++y) {
            for (; j < l->count && (l->event[j] >> 16 & 255u) <= y; ++j) {
                const uint32_t x = l->event[j], i = (x >> 24 & 63u) - h;
                if (x >> 30 == e && i < many) now[i] = (uint16_t)x;
            }
            for (uint32_t t = 0; t < l->times; ++t) {
                uint16_t *row = (uint16_t *)at + (192u * t + (y ? y - 1u : 191u)) * many;
                for (uint32_t i = 0; i < many; ++i) row[i] = now[i];
            }
        }
        add(at, 0x04000000u + (e << 12) + 2u * h, n, 2u * many, AT_LINE_END | many, &l->now[e][h]);
        at += 384u * l->times * many;
    }
    for (uint32_t a = KPR_LINES_ROWS; a < at; a += 32u) hsvDcCleanLine((const volatile void *)a);
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
    playing = l->lists != 0;
    last = REG16(0x04000006u);
    startAll();
}
void linesKeep(void)
{
    if (!playing) return;
    const uint16_t v = REG16(0x04000006u);
    if (last < 192u && (v >= 192u || v < last)) startAll();    /* (or that blank went by unseen) */
    last = v;
}
uint32_t linesNumbers(void) { return hsvWatchState.magic ? LINES->lists | LINES->why << 8 | LINES->count << 16 : 0u; }
void linesPause(bool on)
{
    playing = !on && hsvWatchState.magic && LINES->lists;
    last = 0;
}
/* nobody keeps them: a channel left alone reads on behind its rows after `times` pictures */
void linesOff(void)
{
    linesPause(true);
    if (hsvWatchState.magic) for (uint32_t k = 0; k < LINES->lists; ++k) REG16(LINES->list[k].control) = (uint16_t)(LINES->list[k].how & 0x7FFFu);
}
void linesEnding(void)
{
    KprLines *l = LINES;
    ends = wide = 0;
    if (!hsvWatchState.magic) return;
    for (uint32_t k = 0; k < l->lists; ++k) end(l->list[k].control, l->list[k].how & 0x7FFFu);
    for (uint32_t k = 0; k < l->lists; ++k) for (uint32_t i = 0; i < l->list[k].bytes / 2u; ++i) end(l->list[k].to + 2u * i, l->list[k].left[i]);
    if (still) steady(false);
    for (uint32_t k = 0; k < l->lists; ++k) {
        const uint32_t n = (l->list[k].control - R_DMA(0)) / 12u;
        for (uint32_t i = 0; i < 3u; ++i, ++wide) { l->event[ends + 2u * wide] = R_DMA(n) + 4u * i; l->event[ends + 2u * wide + 1u] = l->channel[n][i]; }
    }
}
void linesFree(void)
{
    const HsvWatch *w = &hsvWatchState;
    playing = still = false;
    if (!ends) return;
    if (w->on) hsvWatchRegion(w->region, w->word & ~1u);       /* the program's protection stands already: the second engine's page is the watch's */
    const uint32_t *x = LINES->event;
    for (const uint32_t *const e = x + ends; x < e; ++x) REG16(0x04000000u + (*x >> 16)) = (uint16_t)*x;
    for (const uint32_t *const e = x + 2u * wide; x < e; x += 2) REG32(x[0]) = x[1];
    if (w->on) hsvWatchRegion(w->region, w->word);
    LINES->lists = ends = wide = 0;
}
