/* sv_paint.c - see sv_paint.h. The layers are laid down from the back to the front, four lines at a time, as the colours
 * they are seen in: a fade is in the palette already, and a dot that another one may blend with carries bit 15. Only a
 * layer that blends, or is not laid out in tiles, is made by itself first and then laid over what is there (over). What
 * is so rare that it needs both the dot as it is seen and as it was before its own effect has two lines side by side. */
#include "sv_paint.h"

#define THERE    0x8000u                                       /* a dot of a layer by itself; in the lines: the next one may blend with it */

#ifdef __arm__
#pragma GCC optimize("no-move-loop-invariants", "no-ssa-phiopt", "no-tree-loop-im")      /* smaller, and no slower */
#pragma GCC target("thumb")                                    /* half the size, and what counts are the loops: those of the other file, and QUICK */
#define SMALL __attribute__((noinline))
#define QUICK __attribute__((noinline, target("arm"), optimize("O2")))
#define ONCE  __attribute__((noinline, section(".text.windows")))      /* once a picture, or nearly: stays in the main memory (homehud.ld), calls nothing of the others */
#else
#define ONCE
#define SMALL
#define QUICK
#endif

/* ---- the inner loops: sv_paint_tiles.s ---------------------------------------------------------------------------- */
typedef struct SvPaintRun {                                    /* tiles side by side, up to four of their eight rows */
    uint16_t *to; const uint16_t *map; const uint8_t *tiles; const uint16_t *pal;      /* tiles: the row in it already */
    uint32_t count, rows;
    int32_t turn;                                              /* from there to the rows of a tile that stands on its head */
    uint32_t ext;                                              /* 0xF000: the entry chooses among sixteen palettes of 256 */
} SvPaintRun;
typedef struct SvPaintTurn {                                   /* a line of a turned layer of tiles */
    uint16_t *to, *end;                                        /* (up to one dot further) */
    int32_t X, Y, pa, pc;                                      /* what "to" shows, and the step, in 1/256 dots */
    uint32_t beyond, tilesMask, row;                           /* bits of X, Y outside the layer (0: it repeats); which tile of a row; how many of its bits those are */
    const volatile uint8_t *map; uint32_t wide;                /* entries of two bytes */
    const volatile uint8_t *tiles; const uint16_t *pal; uint32_t ext;       /* ext as above */
} SvPaintTurn;
typedef struct SvPaintShare { uint32_t above, below, add; } SvPaintShare;               /* sixteenths of two colours, and what is added to their sum (blend) */
#ifdef __arm__
void svpRun4(const SvPaintRun *r);
void svpRun8(const SvPaintRun *r);
void svpRow8(uint16_t *to, const void *from, const uint16_t *pal, uint32_t dots);
void svpRow16(uint16_t *to, const void *from, uint32_t dots);
void svpFill(uint16_t *to, uint32_t two, uint32_t lines);
void svpMap(uint16_t *to, const volatile void *from, uint32_t words);
void svpMix(uint16_t *to, uint16_t *over, uint32_t words, const SvPaintShare *s, uint32_t mark, uint32_t always);
void svpOut(uint16_t *out, const uint16_t *band, uint32_t lines);
void svpTurn(const SvPaintTurn *t);
void svpFade(uint16_t *line, uint32_t words, const SvPaintShare *s);
#else
static void svpFade(uint16_t *line, uint32_t words, const SvPaintShare *s);
static void svpTurn(const SvPaintTurn *t)
{
    int32_t X = t->X, Y = t->Y;
    for (uint16_t *l = t->to; l < t->end; ++l, X += t->pa, Y += t->pc) {
        if ((uint32_t)(X | Y) & t->beyond) continue;
        const uint32_t at = ((uint32_t)X >> 11 & t->tilesMask) | ((uint32_t)Y >> 11 & t->tilesMask) << t->row;
        const uint32_t v = t->wide ? ((const volatile uint16_t *)(const volatile void *)t->map)[at] : t->map[at];
        const uint32_t c = t->tiles[((v & 0x3FFu) << 6) + ((((uint32_t)(Y >> 5) & 56u) | ((uint32_t)(X >> 8) & 7u)) ^ (((v & 0x400u) ? 7u : 0u) | ((v & 0x800u) ? 56u : 0u)))];
        if (c) *l = t->pal[((v & t->ext) >> 4) + c];
    }
}
static void svpRun(const SvPaintRun *r, bool deep)
{
    for (uint32_t k = 0; k < r->count; ++k) {
        const uint32_t e = r->map[k];
        const uint8_t *t = r->tiles + ((e & 0x3FFu) << (deep ? 6 : 5)) + ((e & 0x800u) ? r->turn : 0);
        const uint16_t *pal = r->pal + (deep ? (e & r->ext) >> 4 : (e >> 12) << 4);
        for (uint32_t y = 0; y < r->rows; ++y) {
            const uint8_t *b = t + ((e & 0x800u) ? r->rows - 1u - y : y) * (deep ? 8u : 4u);
            for (uint32_t x = 0; x < 8u; ++x) {
                const uint32_t c = deep ? b[x] : (b[x >> 1] >> (4u * (x & 1u))) & 15u;
                if (c) r->to[y * SVP_ROW + k * 8u + ((e & 0x400u) ? 7u - x : x)] = pal[c];
            }
        }
    }
}
static void svpRun4(const SvPaintRun *r) { svpRun(r, false); }
static void svpRun8(const SvPaintRun *r) { svpRun(r, true); }
static void svpRow8(uint16_t *to, const void *from, const uint16_t *pal, uint32_t dots) { for (uint32_t x = 0; x < dots; ++x) { const uint32_t c = ((const uint8_t *)from)[x]; if (c) to[x] = pal[c]; } }
static void svpRow16(uint16_t *to, const void *from, uint32_t dots) { for (uint32_t x = 0; x < dots; ++x) { const uint16_t c = ((const uint16_t *)from)[x]; if (c & THERE) to[x] = c; } }
static void svpFill(uint16_t *to, uint32_t two, uint32_t lines) { for (; lines; --lines, to += SVP_ROW) for (uint32_t x = 0; x < 256u; ++x) to[x] = (uint16_t)two; }
static void svpMap(uint16_t *to, const volatile void *from, uint32_t words) { for (uint32_t i = 0; i < 2u * words; ++i) to[i] = ((const volatile uint16_t *)from)[i]; }
static void dots(uint16_t *to, uint16_t *from, uint32_t x0, uint32_t x1, const SvPaintShare *s, const SvPaintShare *t, uint32_t mark);
static const SvPaintShare whole;
static void svpMix(uint16_t *to, uint16_t *over, uint32_t words, const SvPaintShare *s, uint32_t mark, uint32_t always) { dots(to, over, 0, 2u * words, s, always ? s : &whole, mark); }
static void svpOut(uint16_t *out, const uint16_t *band, uint32_t lines) { for (; lines; --lines, out += 256, band += SVP_ROW) for (uint32_t x = 0; x < 256u; ++x) out[x] = (uint16_t)(band[x] | THERE); }
#endif

/* ---- what holds for a whole picture, as long as its words stay ------------------------------------------------------ */
static SvPaintWork *work;
#define altObj   work->band[5]
#define LINE(n)  (work->band[n] + 8)
#define raw      LINE(2)                                       /* (P.two) one line or two as they were before their own effects: two below those that are seen */
#define alone    LINE(4)                                       /* a layer or sprites by themselves, one line or two (P.apart); empty but while they are made */
#define FIELDS(v) ((v) * (1u | 1u << 10 | 1u << 21))
static const SvPaintShare whole = { 16, 0, FIELDS(4u) };
static struct {
    uint32_t words[7];                                         /* dispcnt, the blend's words: what all this was made of */
    uint32_t t1, t2, effect;                                   /* first and second targets that there are; the effect if it changes anything */
    SvPaintShare own, see, late;                               /* the effect; what a see-through sprite does; the fade of the finished line (isLate) */
    bool pairs;                                                /* the dot below matters somewhere */
    bool two;                                                  /* it has an effect of its own */
    bool isLate;                                               /* bit 15 says that the dot fades, when all layers are laid down */
    bool full;                                                 /* all there is fades, into one colour */
    bool all;                                                  /* (isLate) see-through sprites blend with whatever is below them, and do not fade */
    uint32_t marks;                                            /* whose dots carry bit 15 */
    bool apart;                                                /* sprites are made by themselves first; */
    bool objWin, objMosaic;                                    /* some of them are a window; some are coarse from side to side */
    uint32_t slow;                                             /* layers made by themselves first */
    uint32_t extMark;                                          /* which quarters of the extended palettes carry no bit 15 */
    uint32_t objMark, objDone; uint16_t extDone[4];            /* the sprites' the same; which of the sixteen palettes are ready */
    uint32_t want[2], made[2];                                 /* what work->alt and altObj are to be and are: 0 nothing, 1 without bit 15, or the fade */
    uint32_t has;                                              /* what sprites there are (WINDOW ...) */
    uint32_t back, backRaw;                                    /* the backdrop */
    const uint16_t *pal[4], *palObj;
    uint32_t first[5];                                         /* the ordered sprites of level 3, 2, 1, 0: from, to */
    uint8_t steps[9];                                          /* the layers from the back to the front, 4: the sprites of a level; 255: the end */
} P;
/* the pieces of a line between its windows' edges (work->cut): where each begins, and above bit 8 the layers let through there and the effect (bit 5) */
static bool twice;                                             /* (P.two) from here on the lines differ from "raw" */
static uint32_t cuts, winAny, winAll, winKey[3];               /* how many; what is let through anywhere, and everywhere; what they were made of */
static inline uint32_t cutAt(uint32_t i) { return i < cuts ? work->cut[i] & 255u : 256u; }
#define cutOf(i) ((uint32_t)work->cut[i] >> 8)

static inline uint32_t h(const SvPaint *in, uint32_t o) { return in->hidden[(o - 0x10u) / 2u]; }
static inline int32_t ref28(const SvPaint *in, uint32_t o)
{
    const uint32_t v = h(in, o) | h(in, o + 2u) << 16;
    return (int32_t)(v << 4) >> 4;
}
static inline uint32_t rd16(const volatile uint8_t *m, uint32_t a) { return *(const volatile uint16_t *)(const volatile void *)(m + (a & 0x1FFFEu)); }
static inline uint32_t rd32(const volatile uint8_t *m, uint32_t a) { return *(const volatile uint32_t *)(const volatile void *)(m + (a & 0x1FFFCu)); }
/* how far y is into its step of my + 1 lines (or dots) */
static uint32_t rest(uint32_t y, uint32_t my) { if (!my) return 0; for (uint32_t m = (my + 1u) << 7; m > my; m >>= 1) if (y >= m) y -= m; return y; }
/* 0 text, 1 rotation, 2 extended rotation */
static inline __attribute__((always_inline)) uint32_t kind(uint32_t dispcnt, uint32_t n)
{
    static const uint8_t three[6] = { 0, 1, 1, 2, 2, 2 }, two[6] = { 0, 0, 1, 0, 1, 2 };
    return n == 3u ? three[dispcnt & 7u] : n == 2u ? two[dispcnt & 7u] : 0u;
}

ONCE uint64_t svPaintNeeds(const SvPaint *in, uint32_t *why)
{
    const uint32_t d = in->dispcnt;
    uint64_t need = 0;
    *why = SVP_NOTHING;
    if (!((d >> 16) & 1u) || (d & 0x80u)) return 0;
    *why = SVP_MODE;
    if ((d & 7u) > 5u) return 0;
    *why = 0;
    bool mosaic = false;
    for (uint32_t n = 0; n < 4u; ++n) {
        if (!(d & (0x100u << n))) continue;
        if (in->bgcnt[n] & 0x40u) mosaic = true;
        if (!kind(d, n)) need |= SVP_BIT(0x10u + 4u * n) | SVP_BIT(0x12u + 4u * n);
        else for (uint32_t i = 0; i < 16u; i += 2u) need |= SVP_BIT(0x10u * n + i);
    }
    if (d & 0x1000u)
        for (uint32_t i = 0; i < 128u; ++i) {
            const uint32_t a = in->oam[4u * i];
            if ((a & 0x300u) == 0x200u) continue;
            if (a & 0x1000u) mosaic = true;
        }
    if (mosaic) need |= SVP_BIT(0x4Cu);
    if (d & 0x2000u) need |= SVP_BIT(0x40u) | SVP_BIT(0x44u);
    if (d & 0x4000u) need |= SVP_BIT(0x42u) | SVP_BIT(0x46u);
    if (((in->bldcnt >> 6) & 3u) >= 2u && (in->bldcnt & 0x3Fu)) need |= SVP_BIT(0x54u);
    return need;
}

/* two colours in shares of sixteen. Their three parts lie ten bits apart in one word (green in the upper half); the engine works them in
 * six bits and the picture keeps the upper five, which is what the added 4 stands for. A fade is a share of the one colour and more added */
static inline __attribute__((always_inline)) void svpClear(uint16_t *l) { uint32_t *w = (uint32_t *)(void *)l; for (uint32_t i = 0; i < SVP_ROW / 2u; ++i) w[i] = 0; }
static inline __attribute__((always_inline)) uint32_t wide(uint32_t c) { return (c | c << 16) & 0x03E07C1Fu; }
static inline __attribute__((always_inline)) uint32_t blend(uint32_t a, uint32_t b, const SvPaintShare *s)
{
    uint32_t m = wide(a) * s->above + wide(b) * s->below + s->add;
    const uint32_t over = m & (1u << 9 | 1u << 19 | 1u << 30);
    if (over) m |= over - (over >> 5);
    return ((m >> 4) & 0x7C1Fu) | ((m >> 20) & 0x3E0u);
}

/* the sprites that can be seen, from the last to be covered to the first (order), and which eight lines each touches */
static const uint8_t sw[16] = { 8, 16, 8, 8, 16, 32, 8, 8, 32, 32, 16, 8, 64, 64, 32, 8 };
static const uint8_t sh[16] = { 8, 8, 16, 8, 16, 8, 32, 8, 32, 16, 32, 8, 64, 32, 64, 8 };
enum { WINDOW = 1, COARSE = 2, SEMI = 4, BITMAP = 8, FAINT = 16, DEEP = 32 };      /* a window, coarse, see-through, a bitmap, one that is not solid, 256 colours */
ONCE static void spriteOrder(const SvPaint *in)
{
    uint32_t has = 0;
    uint32_t at[4];                                            /* how many of a level there are, then where the next one of it goes */
    uint16_t *e = work->cut;                                   /* (nothing in there yet) those that there are, with their level */
    for (uint32_t i = 0; i < 96u; ++i) work->mask[i >> 2][i & 3u] = 0;
    for (uint32_t i = 0; i < 4u; ++i) at[i] = 0;
    for (uint32_t i = 128; i-- > 0;) {
        const uint16_t *const o = in->oam + 4u * i;
        const uint32_t a0 = o[0], a1 = o[1];
        if ((a0 & 0x300u) == 0x200u || (int32_t)(a1 << 23) >> 23 <= -((int32_t)sw[(a0 >> 14) | ((a1 >> 14) << 2)] << ((a0 & 0x300u) == 0x300u))) continue;      /* (or left of the screen) */
        const uint32_t prio = (o[2] >> 10) & 3u, mode = (a0 >> 10) & 3u;
        if (mode == 2u) has |= WINDOW;
        else has |= ((a0 & 0x1000u) ? COARSE : 0u) | (mode == 1u ? SEMI : mode == 3u ? o[2] >> 12 != 15u ? BITMAP | FAINT : BITMAP : 0u) | ((a0 & 0x2000u) ? DEEP : 0u);
        *e++ = (uint16_t)(i | prio << 10); ++at[prio];
    }
    for (uint32_t prio = 4, n = 0; prio-- > 0;) { const uint32_t k = at[prio]; P.first[3u - prio] = at[prio] = n; n += k; P.first[4] = n; }
    for (const uint16_t *k = work->cut; k != e; ++k) {
        const uint32_t i = *k & 127u, a0 = in->oam[4u * i], a1 = in->oam[4u * i + 1u], n = at[*k >> 10]++, bit = 0x80000000u >> (n & 31u);
        const uint32_t top = a0 & 255u, last = top + ((uint32_t)sh[(a0 >> 14) | ((a1 >> 14) << 2)] << ((a0 & 0x300u) == 0x300u)) - 1u;
        for (uint32_t g = top >> 3; g <= last >> 3; ++g) if ((g & 31u) < 24u) work->mask[g & 31u][n >> 5] |= bit;
        work->order[n] = (uint8_t)i;
    }
    P.has = has;
}

/* everything that follows from the display and blend words and from which sprites there are */
ONCE static void prepare(const SvPaint *in, bool begin)
{
    const uint32_t d = in->dispcnt, bld = in->bldcnt, there = ((d >> 8) & 0x1Fu) | 0x20u, has = (d & 0x1000u) ? P.has : 0u;
    uint32_t effect = (bld >> 6) & 3u, eva = in->bldalpha & 31u, evb = (in->bldalpha >> 8) & 31u, evy = h(in, 0x54u) & 31u;
    if (eva > 16u) eva = 16u;
    if (evb > 16u) evb = 16u;
    if (evy > 16u) evy = 16u;
    P.t1 = bld & there; P.t2 = (bld >> 8) & there;
    if (!P.t1 || (effect == 1u && (!P.t2 || (eva == 16u && !evb))) || (effect >= 2u && !evy)) effect = 0;
    P.effect = effect;
    P.see = (SvPaintShare){ eva, evb, FIELDS(4u) };
    P.own = effect == 1u ? P.see : effect ? (SvPaintShare){ 16u - evy, 0, effect == 2u ? FIELDS((63u * evy + 8u) >> 1) : FIELDS(4u) } : whole;
    /* sprites that show what is below them, or are not simply laid down */
    const uint32_t mos = h(in, 0x4Cu) >> 8;
    const bool first4 = effect && (P.t1 & 0x10u), coarseOnes = (has & COARSE) && mos;
    P.objWin = (has & WINDOW) && (d & 0x8000u);
    P.objMosaic = coarseOnes && (mos & 15u);
    const bool blends = (first4 && effect == 1u) || (P.t2 && (((has & SEMI) && (eva != 16u || evb)) || (has & FAINT) || ((has & (SEMI | BITMAP)) && first4 && effect >= 2u)));
    P.pairs = effect == 1u || blends;
    const uint32_t over = (effect == 1u ? P.t1 & 0x1Fu : 0u) | (blends ? 0x10u : 0u);      /* those that blend with what is below, */
    const uint32_t own = (over | (effect == 1u ? P.t1 & 0x20u : 0u)) & P.t2;               /* and those looking otherwise than what another one blends with */
    P.all = effect >= 2u && blends && !(there & 0x2Fu & ~P.t2);
    P.two = !P.all && P.pairs && (effect >= 2u || (own && (own != over || (over & (over - 1u)))));
    P.slow = P.objWin ? 15u : P.two && effect >= 2u ? P.t1 & 15u : 0u;
    /* the palettes: bit 15 says that the dot can be blended with, or (isLate) that it fades; else nothing. A fade is in the palette, but
     * where there is no palette of its own for it (the extended ones are not touched but for bit 15): then the finished lines fade */
    bool fade = effect >= 2u && !P.two;
    P.full = fade && !blends && evy == 16u && P.t1 == there;
    uint32_t exts = (has & DEEP) && (d & 0x80000000u) ? 0x10u : 0u, direct = (has & BITMAP) ? 0x10u : 0u;      /* whose colours are from an extended palette, or lie there as such */
    for (uint32_t n = 0; n < 4u; ++n) {
        const uint32_t how = kind(d, n), cnt = in->bgcnt[n], one = 1u << n;
        if (how == 2u && (cnt & 0x84u) == 0x84u) direct |= one;
        else if ((d & 0x40000000u) && ((how == 2u && !(cnt & 0x80u)) || (!how && (cnt & 0x80u)))) exts |= one;
    }
    P.isLate = P.all || (fade && (P.t1 & (exts | direct)));
    P.late = P.own;
    if (P.isLate) { fade = false; P.effect = 0; P.own = whole; }
    P.marks = P.isLate ? P.t1 : P.pairs ? P.t2 : 0x3Fu;
    const bool marked = P.isLate || P.pairs;
    bool other = false;
    const uint32_t marks = P.extMark;
    uint32_t slots = 0;
    P.extMark = 0;
    for (uint32_t n = 0; n < 4u; ++n) {
        const uint32_t cnt = in->bgcnt[n], one = 1u << n;
        P.pal[n] = in->pal;
        if (!(d & (0x100u << n))) continue;
        const bool first = P.t1 & one, bare = marked && !(P.marks & one);
        if (((cnt & 0x40u) && (h(in, 0x4Cu) & 255u)) || (first && effect == 1u) || (bare && (direct & one))) P.slow |= one;
        if (exts & one) {
            const uint32_t slot = 1u << ((n < 2u && (cnt & 0x2000u)) ? 2u + n : n), mark = bare && !(P.slow & one) ? slot : 0u;
            if ((slots & slot) && (P.extMark & slot) != mark) { P.extMark = 0; P.slow = 15u; }      /* (two of them want it differently: rare) */
            P.extMark |= P.slow & one ? 0u : mark;
            slots |= slot;
        } else if (!(P.slow & one) && ((first && fade) || bare)) { P.pal[n] = work->alt; other = true; }
    }
    const bool objLit = fade && (P.t1 & 0x10u), objBare = marked && !(P.marks & 0x10u);
    P.apart = coarseOnes || blends || P.two || (objBare && (has & BITMAP));      /* (colours that do not come out of a palette) */
    P.palObj = !P.apart && (objLit || objBare) ? altObj : in->pal + 256;
    const uint32_t how = fade ? effect << 8 | evy : 1u, bareObj = !P.apart && objBare;
    P.want[0] = other ? how : 0u;
    P.want[1] = P.palObj == altObj ? how : 0u;
    if (begin) for (uint32_t i = 0, *two = (uint32_t *)(void *)in->pal; i < 256u; ++i) two[i] |= THERE << 16 | THERE;
    if (begin) P.made[0] = P.made[1] = 0;
    if (begin || P.objMark != bareObj) { P.objMark = bareObj; P.objDone = 0; }
    for (uint32_t n = 0; n < 4u; ++n) if (begin || ((marks ^ P.extMark) >> n & 1u)) P.extDone[n] = 0;
    if (begin) svpClear(alone - 8);
    if (begin || (P.apart && P.made[1])) { svpClear(LINE(5) - 8); P.made[1] = 0; }
    P.backRaw = (in->pal[0] & 0x7FFFu) | ((P.marks & 0x20u) ? THERE : 0u);
    P.back = P.backRaw;
    if ((P.t1 & 0x20u) && P.effect && (effect >= 2u || (P.t2 & 0x20u))) P.back = (P.backRaw & THERE) | blend(P.backRaw, P.backRaw, &P.own);
    uint8_t *step = P.steps;
    for (uint32_t prio = 4; prio-- > 0;) {
        for (uint32_t n = 4; n-- > 0;) if ((d & (0x100u << n)) && (in->bgcnt[n] & 3u) == prio) *step++ = (uint8_t)n;
        if ((d & 0x1000u) && P.first[4u - prio] != P.first[3u - prio]) *step++ = (uint8_t)(4u + prio);
    }
    *step = 255u;
}

/* the pieces of a line: with a window of sprites from those in "alone" */
ONCE static void windows(const SvPaint *in, uint32_t on)
{
    uint32_t was = ~0u, n = 0, any = 0, all = ~0u;
    for (uint32_t x = 0, next; x < 256u; x = next) {
        uint32_t m = in->winout;
        next = 256u;
        const bool inside = P.objWin && alone[x];
        if (inside) m >>= 8;
        for (uint32_t w = 2; w-- > 0;) {
            if (!(on >> w & 1u)) continue;
            const uint32_t hh = h(in, 0x40u + 2u * w), x1 = hh >> 8, x2 = hh & 255u;
            if (x1 <= x2 ? x >= x1 && x < x2 : x >= x1 || x < x2) m = in->winin >> (8u * w);
            if (x1 > x && x1 < next) next = x1;
            if (x2 > x && x2 < next) next = x2;
        }
        if (P.objWin) for (uint32_t k = x; k < next; ++k) { if (!alone[k] == inside) next = k; else alone[k] = 0; }      /* (as far as it stays inside, or outside) */
        m &= 0x3Fu;
        if (m != was) { was = m; any |= m; all &= m; work->cut[n++] = (uint16_t)(x | m << 8); }
    }
    cuts = n; winAny = any; winAll = all;
}
/* which of the two windows are open in line y: the edge lines switch them on and off (off first) */
static uint32_t windowsOn(const SvPaint *in, uint32_t y)
{
    uint32_t on = 0;
    for (uint32_t w = 0; w < 2u; ++w) {
        if (!(in->dispcnt & (0x2000u << w))) continue;
        const uint32_t vv = h(in, 0x44u + 2u * w), y1 = vv >> 8, y2 = vv & 255u;
        if (y1 < y2 ? y >= y1 && y < y2 : y1 != y2 && (y >= y1 || y < y2)) on |= 1u << w;
    }
    return on;
}

/* ---- the layers ----------------------------------------------------------------------------------------------------- */
/* a palette of 256 out of the extended ones, its bit 15 as this picture wants it */
static void extReady(uint16_t *p, uint32_t set, uint32_t bare)
{
    uint32_t *w = (uint32_t *)(void *)(p + set * 256u);
    for (uint32_t *e = w + 128; w != e; ++w) *w = bare ? *w & 0x7FFF7FFFu : *w | 0x80008000u;
}
static SMALL void bgExtReady(const SvPaint *in, uint32_t slot, uint32_t seen)
{
    seen &= ~(uint32_t)P.extDone[slot];
    P.extDone[slot] |= (uint16_t)seen;
    for (uint32_t s = 0; seen; ++s, seen >>= 1) if (seen & 1u) extReady(in->bgExt + slot * 0x1000u, s, P.extMark >> slot & 1u);
}
/* which palettes a row of a map asks for */
static QUICK uint32_t seenIn(const uint16_t *map, uint32_t count)
{
    uint32_t seen = 0, last = ~0u;
    for (; count; --count) { const uint32_t v = *map++; if ((v ^ last) >> 12) { last = v; seen |= 1u << (v >> 12); } }
    return seen;
}

/* what lies beside the dots x0 .. x1 - 1 of some lines, as far as the loops may go beyond: kept, and put back */
typedef uint16_t Beside[4][24];
static SMALL void beside(uint16_t *line, Beside keep, int32_t x0, int32_t x1, uint32_t rows, bool back)
{
    if (!x0 && x1 >= 256) return;
    for (; rows; --rows, line += SVP_ROW, ++keep) for (int32_t i = 0; i < 24; ++i) {
        uint16_t *const l = line + (i < 8 ? x0 + i : x1 + i) - 8, *const k = *keep + i;
        if (i < 8 ? !x0 : x1 >= 256) continue;
        if (back) *l = *k; else *k = *l;
    }
}
/* a run of tiles of which only the dots x0 .. x1 - 1 are wanted (line: dot 0) */
static SMALL void runCut(const SvPaintRun *r, uint16_t *line, int32_t x0, int32_t x1, bool deep)
{
    Beside keep;
    const bool out = r->to < line + x0 || r->to + 8u * r->count > line + x1;
    if (out) beside(line, keep, x0, x1, r->rows, false);
    if (deep) svpRun8(r); else svpRun4(r);
    if (out) beside(line, keep, x0, x1, r->rows, true);
}
static inline void run(const SvPaintRun *r, uint16_t *line, int32_t x0, int32_t x1, bool deep)
{
    if (x0 || x1 < 256) runCut(r, line, x0, x1, deep); else if (deep) svpRun8(r); else svpRun4(r);
}
/* a layer of tiles that lies there unturned, its dot xs, ys at dot 0 of "to": the dots x0 .. x1 - 1 of some lines */
static SMALL void tiles(const SvPaint *in, uint32_t n, uint16_t *to, int32_t xs, int32_t ys, uint32_t rows, int32_t x0, int32_t x1, const uint16_t *pal)
{
    const uint32_t cnt = in->bgcnt[n], how = kind(in->dispcnt, n), deep = how ? 1u : cnt >> 7 & 1u, slot = (n < 2u && (cnt & 0x2000u)) ? 2u + n : n, size = cnt >> 14;
    const uint32_t across = how ? (16u << size) - 1u : 31u;    /* the tiles of a map's row, less one */
    if (how && !(cnt & 0x2000u)) {                             /* nothing beyond its edges */
        const int32_t w = 128 << size;
        if (x0 < -xs) x0 = -xs;
        if (x1 > w - xs) x1 = w - xs;
        if (ys < 0) { if ((uint32_t)-ys >= rows) return; to += (uint32_t)-ys * SVP_ROW; rows -= (uint32_t)-ys; ys = 0; }
        if (ys >= w) return;
        if (rows > (uint32_t)(w - ys)) rows = (uint32_t)(w - ys);
        if (x0 >= x1) return;
    }
    const uint32_t off = (uint32_t)(xs + x0) & 7u;
    SvPaintRun r;
    r.map = work->map + ((uint32_t)(xs + x0) >> 3 & 1u);       /* so that whole words of the map go to whole words */
    r.count = ((uint32_t)(x1 - x0) + off + 7u) >> 3;
    r.ext = deep && how != 1u && (in->dispcnt & 0x40000000u) ? 0xF000u : 0u;
    r.pal = r.ext ? in->bgExt + slot * 0x1000u : pal;
    for (r.to = to + x0 - off; rows;) {
        const uint32_t yy = (uint32_t)ys, row = yy & 7u;
        uint32_t map = (cnt & 0x1F00u) << 3, col = (uint32_t)(xs + x0) >> 3;
        r.rows = 8u - row;
        if (r.rows > rows) r.rows = rows;
        if (how) map += ((yy >> 3) & across) * (across + 1u) << (how == 2u);
        else map += ((yy & 0xF8u) << 3) + ((cnt & 0x8000u) && (yy & 0x100u) ? ((cnt & 0x4000u) ? 0x1000u : 0x800u) : 0u);
        uint16_t *m = work->map + (col & 1u);
        for (uint32_t i = r.count; i;) {                       /* the row of the map: words, as long as they last */
            const uint32_t c = col & across;
            uint32_t k = across + 1u - c;
            if (k > i) k = i;
            i -= k;
            if (how == 1u) for (; k; --k, ++col) *m++ = (rd16(in->bg, map + (col & across)) >> (8u * (col & 1u))) & 255u;
            else {
                const volatile uint16_t *a = (const volatile uint16_t *)(const volatile void *)(in->bg + map + (!how && (cnt & 0x4000u) && (col & 32u) ? 0x800u : 0u) + 2u * c);
                col += k;
                if (c & 1u) { *m++ = *a++; --k; }
                svpMap(m, a, k >> 1);
                m += k; a += k;
                if (k & 1u) m[-1] = a[-1];
            }
        }
        if (r.ext) { const uint32_t seen = P.extDone[slot] == 0xFFFFu ? 0u : seenIn(r.map, r.count) & ~(uint32_t)P.extDone[slot]; if (seen) bgExtReady(in, slot, seen); }
        r.turn = (int32_t)(8u - 2u * row - r.rows) * (deep ? 8 : 4);
        r.tiles = (const uint8_t *)(uintptr_t)in->bg + ((cnt & 0x3Cu) << 12 & 0x1FFFFu) + (row << (2u + deep));
        run(&r, r.to + off - x0, x0, x1, deep);
        r.to += r.rows * SVP_ROW; ys += (int32_t)r.rows; rows -= r.rows;
    }
}

/* one line of a rotated layer, or of a bitmap: X, Y what it shows at dot 0 */
static SMALL void turned(const SvPaint *in, uint32_t n, uint16_t *to, int32_t X, int32_t Y, int32_t pa, int32_t pc, int32_t x0, int32_t x1, const uint16_t *pal)
{
    const uint32_t cnt = in->bgcnt[n], how = kind(in->dispcnt, n), size = cnt >> 14;
    const bool wrap = (cnt & 0x2000u) != 0, bitmap = how == 2u && (cnt & 0x80u), direct = bitmap && (cnt & 4u), ext = how == 2u && !bitmap && (in->dispcnt & 0x40000000u);
    const uint32_t shift = bitmap && size == 3u ? 9u : 7u + size, w = 1u << shift, hgt = !bitmap ? w : size == 0 ? 128u : size == 3u ? 512u : 256u;
    const uint32_t mapAt = bitmap ? (cnt & 0x1F00u) << 6 : (cnt & 0x1F00u) << 3;
    const volatile uint8_t *const bg = n == in->fedBy ? in->fed : in->bg;
    Beside keep;
    X += x0 * pa; Y += x0 * pc;
    if (bitmap && pa == 0x100 && !pc) {                        /* as it lies there */
        int32_t px = X >> 8;
        uint32_t py = (uint32_t)(Y >> 8);
        if (wrap) { px &= (int32_t)w - 1; py &= hgt - 1u; }
        else {
            if (px < 0) { x0 -= px; px = 0; }
            if (py >= hgt || px >= (int32_t)w) return;
            if (x1 - x0 > (int32_t)w - px) x1 = x0 + (int32_t)w - px;
        }
        for (int32_t k; x0 < x1; x0 += k, px = 0) {            /* until its right edge, or that of what is wanted; they read whole words and go on to eight or sixteen dots */
            k = (int32_t)w - px;
            if (k > x1 - x0) k = x1 - x0;
            const uint32_t a = mapAt + (((py << shift) + (uint32_t)px) << direct), off = direct ? (a & 3u) >> 1 : a & 3u;
            const void *from = (const void *)(uintptr_t)(bg + ((a & ~3u) & 0x1FFFFu));
            beside(to, keep, x0, x0 + k, 1, false);
            if (direct) svpRow16(to + x0 - off, from, ((uint32_t)k + off + 7u) & ~7u);
            else svpRow8(to + x0 - off, from, pal, (uint32_t)k + off);
            beside(to, keep, x0, x0 + k, 1, true);
        }
        return;
    }
    if (!bitmap) {
        const SvPaintTurn t = { to + x0, to + x1, X, Y, pa, pc, wrap ? 0u : ~((w << 8) - 1u), (w >> 3) - 1u, shift - 3u, bg + mapAt, how == 2u, bg + ((cnt & 0x3Cu) << 12 & 0x1FFFFu), ext ? in->bgExt + n * 0x1000u : pal, ext ? 0xF000u : 0u };
        if (ext) bgExtReady(in, n, 0xFFFFu);
        beside(to, keep, 0, x1, 1, false);
        svpTurn(&t);
        beside(to, keep, 0, x1, 1, true);
        return;
    }
    const uint32_t outside = wrap ? 0u : ~0u, wm = w - 1u, hm = hgt - 1u;
    uint16_t *l = to + x0, *const e = to + x1;
    uint32_t wordAt = ~0u, word = 0;
    for (; l != e; ++l, X += pa, Y += pc) {
        const uint32_t px = (uint32_t)(X >> 8), py = (uint32_t)(Y >> 8);
        if (((px & ~wm) | (py & ~hm)) & outside) continue;
        const uint32_t a = mapAt + ((((py & hm) << shift) + (px & wm)) << direct);
        if ((a & ~3u) != wordAt) { wordAt = a & ~3u; word = rd32(bg, a); }
        if (direct) { const uint32_t c = word >> (8u * (a & 2u)); if (c & THERE) *l = (uint16_t)c; }
        else { const uint32_t c = (word >> (8u * (a & 3u))) & 255u; if (c) *l = pal[c]; }
    }
}
/* lines y .. y + rows - 1 of a layer, dots x0 .. x1 - 1 */
static SMALL void draw(const SvPaint *in, uint32_t n, uint16_t *to, uint32_t y, uint32_t rows, uint32_t x0, uint32_t x1, const uint16_t *pal)
{
    const uint32_t how = kind(in->dispcnt, n), at = 0x10u * n;
    if (!how) { tiles(in, n, to, (int32_t)h(in, 0x10u + 4u * n), (int32_t)(h(in, 0x12u + 4u * n) + y), rows, (int32_t)x0, (int32_t)x1, pal); return; }
    const int32_t pa = (int16_t)h(in, at), pb = (int16_t)h(in, at + 2u), pc = (int16_t)h(in, at + 4u), pd = (int16_t)h(in, at + 6u);
    const bool flat = pa == 0x100 && !pc && (how == 1u || !(in->bgcnt[n] & 0x80u));
    for (uint32_t k; rows; rows -= k, y += k, to += k * SVP_ROW) {
        const int32_t X = ref28(in, at + 8u) + (int32_t)y * pb, Y = ref28(in, at + 12u) + (int32_t)y * pd;
        k = flat && !pb && pd == 0x100 ? rows : 1u;
        if (flat) tiles(in, n, to, X >> 8, Y >> 8, k, (int32_t)x0, (int32_t)x1, pal);
        else turned(in, n, to, X, Y, pa, pc, (int32_t)x0, (int32_t)x1, pal);
    }
}

/* the dots x0 .. x1 - 1 of "from" over the line that is there, and "from" empty: in shares s where the dot below can be blended with, else in shares t */
static QUICK void dots(uint16_t *to, uint16_t *from, uint32_t x0, uint32_t x1, const SvPaintShare *s, const SvPaintShare *t, uint32_t mark)
{
    const uint32_t at = P.two ? 2u * SVP_ROW : 0u, parts = 0x03E07C1Fu;
    const uint16_t *const end = from + x1;
    from += x0; to += x0;
    for (; from < end; ++from, ++to) {
        uint32_t c = *from;
        if (!c) continue;
        *from = 0;
        const uint32_t b = to[at];
        to[at] = (uint16_t)((c & 0x7FFFu) | mark);
        const SvPaintShare *const u = (b & THERE) ? s : t;
        if (u != &whole) {
            const uint32_t f = ((c | c << 16) & parts) * u->above + u->add + ((b | b << 16) & parts) * u->below, over = f & 0x40080200u;
            c = ((over ? f | (over - (over >> 5)) : f) >> 4) & parts;
            c |= c >> 16;
        }
        *to = (uint16_t)((c & 0x7FFFu) | mark);
    }
}
static SMALL void over(uint16_t *to, uint16_t *from, uint32_t left, uint32_t right, uint32_t bit, const SvPaintShare *see)
{
    const uint32_t mark = (P.marks & bit) && !(see && P.all) ? THERE : 0u;
    for (uint32_t i = 0; i < cuts; ++i) {
        const uint32_t m = cutOf(i);
        uint32_t x0 = cutAt(i), x1 = cutAt(i + 1u);
        if (x0 < left) x0 = left;
        if (x1 > right) x1 = right;
        if (x0 >= x1) continue;
        if (!(m & bit)) { do from[x0] = 0; while (++x0 < x1); continue; }
        const bool own = (P.t1 & bit) && (m & 0x20u);
        const SvPaintShare *const t = see && P.all ? see : own && P.effect != 1u ? &P.own : &whole, *const s = see ? see : own ? &P.own : &whole;
        if (!P.two) {
            if (x0 & 1u) { dots(to, from, x0, x0 + 1u, s, t, mark); ++x0; }
            if (x1 > x0 && (x1 & 1u)) { --x1; dots(to, from, x1, x1 + 1u, s, t, mark); }
            if (x1 > x0) svpMix(to + x0, from + x0, (x1 - x0) >> 1, s, mark, s == t ? THERE : 0u);
        } else dots(to, from, x0, x1, s, t, mark);
    }
}
/* coarse from side to side: every dot more times over the next ones */
static QUICK void spread(uint16_t *a, uint32_t more)
{
    uint16_t *const end = a + 256;
    while (a < end) { const uint16_t v = *a++; for (uint32_t j = more; j && a < end; --j) *a++ = v; }
}
static SMALL void layer(const SvPaint *in, uint32_t n, uint32_t y, uint32_t rows)
{
    const uint32_t bit = 1u << n;
    if (!(winAny & bit)) return;
    if (!(P.slow & bit)) {                                     /* laid down as it is, but for what the windows cut away */
        const uint32_t lit = (P.t1 & bit) && P.effect ? 0x20u : 0u;
        for (uint32_t i = 0; i < cuts;) {
            const uint32_t m = cutOf(i), x0 = cutAt(i);
            ++i;
            if (!(m & bit)) continue;
            while (i < cuts && (cutOf(i) & bit) && !((cutOf(i) ^ m) & lit)) ++i;
            if (!P.two || twice) draw(in, n, LINE(0), y, rows, x0, cutAt(i), (lit & ~m) ? in->pal : P.pal[n]);
            if (P.two) draw(in, n, raw, y, rows, x0, cutAt(i), P.pal[n]);
        }
        return;
    }
    const uint32_t mos = (in->bgcnt[n] & 0x40u) ? h(in, 0x4Cu) & 255u : 0u, both = !mos && P.palObj != altObj && P.apart ? 2u : 1u;
    for (uint32_t i = 0, k; i < rows; i += k, y += k) {
        k = rows - i < both ? rows - i : both;
        draw(in, n, alone, y - rest(y, mos >> 4), k, 0, 256, in->pal);
        if (mos & 15u) spread(alone, mos & 15u);
        for (uint32_t j = 0; j < k; ++j) over(LINE(i + j), LINE(4u + j), 0, 256, bit, 0);
    }
}

/* ---- the sprites ---------------------------------------------------------------------------------------------------- */
enum { DOTS = 0, HOLES = 1, INSIDE = 2 };                      /* its colours; 0 where it has a dot; 1 where it has none but could have one, too */
static uint16_t nothing[256];
/* the dots l .. e - 1 of a turned or mirrored one: X, Y what the first shows, wf, hf where it ends */
static QUICK void spin(const volatile uint8_t *obj, uint16_t *l, uint16_t *e, int32_t X, int32_t Y, int32_t pa, int32_t pc, uint32_t wf, uint32_t hf, uint32_t base, uint32_t step, uint32_t deep, const uint16_t *pal, uint32_t what)
{
    uint32_t cellAt = ~0u, cell = 0;                           /* the word last read: eight or four dots, or two */
    for (; l < e; ++l, X += pa, Y += pc) {
        if ((uint32_t)X >= wf || (uint32_t)Y >= hf) continue;
        const uint32_t tx = (uint32_t)X >> 8, ty = (uint32_t)Y >> 8;
        uint32_t a, c;
        if (deep == 2u) {
            a = base + ty * step + tx * 2u;
            if (a >> 2 != cellAt) { cellAt = a >> 2; cell = rd32(obj, a); }
            c = (cell >> (8u * (a & 2u))) & 0xFFFFu;
            if (c & THERE) { *l = (uint16_t)(what == HOLES ? 0u : c); continue; }
        } else {
            a = tx | ty << 8;
            if (a >> (3u - deep) != cellAt) { cellAt = a >> (3u - deep); cell = rd32(obj, base + (ty >> 3) * step + ((((ty & 7u) << 3) + (tx >> 3) * 64u + (tx & 7u)) >> (1u - deep))); }
            c = deep ? (cell >> (8u * (tx & 3u))) & 255u : (cell >> (4u * (tx & 7u))) & 15u;
            if (c) { *l = pal[c]; continue; }
        }
        if (what == INSIDE) *l = 1;
    }
}
/* its rows r .. r + rows - 1, the first at "to" (dot 0 of the line), dots x0 .. x1 - 1 of the line */
static SMALL void sprite(const SvPaint *in, const uint16_t *o, uint16_t *to, uint32_t r, uint32_t rows, uint32_t what, int32_t x0, int32_t x1, const uint16_t *pal)
{
    const uint32_t d = in->dispcnt, a0 = o[0], a1 = o[1], a2 = o[2], s = (a0 >> 14) | ((a1 >> 14) << 2);
    const uint32_t w = sw[s], hh = sh[s], twice = (a0 & 0x300u) == 0x300u, set = a2 >> 12;
    const uint16_t *matrix = 0;
    int32_t xpos = (int32_t)(a1 << 23) >> 23;
    uint32_t base = a2 & 0x3FFu, step, deep = (a0 >> 13) & 1u, flip = a1 & 0x3000u;
    bool rot = a0 & 0x100u;
    if ((a0 & 0xC00u) == 0xC00u) {
        if (!set) return;
        deep = 2u;
        if (d & 0x40u) { if (d & 0x20u) return; base <<= 7u + ((d >> 22) & 1u); step = w * 2u; }
        else { const uint32_t across = d & 0x20u ? 0x1Fu : 0x0Fu; step = 16u * across + 16u; base = ((base & across) << 4) + ((base & ~across) << 7); }
    } else if (d & 0x10u) { base <<= 5u + ((d >> 20) & 3u); step = (w >> 3 << deep) << 5; }
    else { base <<= 5; step = 0x400u; }
    const bool sets = deep == 1u && (d & 0x80000000u);
    if (sets) {
        pal = in->objExt;
        if (!(P.objDone >> set & 1u)) { P.objDone |= 1u << set; extReady(in->objExt, set, P.objMark); }
    }
    if (what == HOLES) pal = nothing;
    if (rot) matrix = in->oam + ((a1 >> 9) & 31u) * 16u + 3u;
    if (rot && what != INSIDE && !matrix[4] && !matrix[8] && ((matrix[0] + 256u) & 0xFDFFu) == 0 && ((matrix[12] + 256u) & 0xFDFFu) == 0) {
        /* not turned after all, or only mirrored: then one dot further, and what leaves its box is not seen */
        const int32_t end = xpos + (int32_t)(w << twice);
        if (x1 > end) x1 = end;
        if (twice) { xpos += (int32_t)(w >> 1); r -= hh >> 1; }
        rot = false; flip = 0;
        if (matrix[0] != 256u) { flip = 0x1000u; ++xpos; }
        if (matrix[12] != 256u) { flip |= 0x2000u; --r; }
        if ((int32_t)r < 0) { const uint32_t k = 0u - r; if (k >= rows) return; to += k * SVP_ROW; rows -= k; r = 0; }
        if (r >= hh) return;
        if (rows > hh - r) rows = hh - r;
    }
    if (!rot && (deep < 2u || (!(flip & 0x1000u) && what == DOTS))) {       /* the usual ones */
        const int32_t from = xpos < x0 ? (x0 - xpos) >> 3 : 0, end = x1 - xpos >= (int32_t)w ? (int32_t)w >> 3 : (x1 - xpos + 7) >> 3;      /* the eights that are wanted */
        if (from >= end) return;
        if (deep == 2u) {
            uint32_t a = base + ((flip & 0x2000u) ? hh - 1u - r : r) * step;
            const uint8_t *const obj = (const uint8_t *)(uintptr_t)in->obj + (from << 4);
            const int32_t count = (end - from) << 3;
            uint16_t *l = to + xpos + (from << 3);
            if (flip & 0x2000u) step = 0u - step;
            for (; rows; --rows, l += SVP_ROW, a += step) {
                Beside keep;
                if (x0 || x1 < 256) beside(l - xpos - (from << 3), keep, x0, x1, 1, false);
                svpRow16(l, obj + (a & 0x1FFFFu), (uint32_t)count);
                if (x0 || x1 < 256) beside(l - xpos - (from << 3), keep, x0, x1, 1, true);
            }
            return;
        }
        uint16_t map[8];
        SvPaintRun q;
        q.count = (uint32_t)(end - from);
        q.to = to + xpos + (from << 3);
        q.pal = pal; q.map = map; q.ext = sets ? 0xF000u : 0u;
        const int32_t next = (flip & 0x1000u) ? -1 : 1;
        uint32_t e = (flip >> 2 | (what == HOLES ? 0u : a2 & 0xF000u)) + ((flip & 0x1000u) ? (w >> 3) - 1u - (uint32_t)from : (uint32_t)from);
        for (uint32_t k = 0; k < q.count; ++k, e += (uint32_t)next) map[k] = (uint16_t)e;
        while (rows) {
            const uint32_t row = r & 7u;
            q.rows = 8u - row;
            if (q.rows > rows) q.rows = rows;
            q.turn = (int32_t)(8u - 2u * row - q.rows) * (int32_t)(4u << deep);
            q.tiles = (const uint8_t *)(uintptr_t)in->obj + ((base + ((flip & 0x2000u) ? (hh >> 3) - 1u - (r >> 3) : r >> 3) * step) & 0x1FFFFu) + (row << (2u + deep));
            run(&q, to, x0, x1, deep);
            q.to += q.rows * SVP_ROW; to += q.rows * SVP_ROW; r += q.rows; rows -= q.rows;
        }
        return;
    }
    const int32_t bw = (int32_t)(rot ? w << twice : w), bh = (int32_t)(hh << twice);
    x0 = xpos < x0 ? x0 - xpos : 0;
    x1 = xpos + bw > x1 ? x1 - xpos : bw;
    int32_t pa = 256, pb = 0, pc = 0, pd = 256, X = 128, Y = 128;       /* (halves: rounded down again) */
    if (rot) {
        pa = (int16_t)matrix[0]; pb = (int16_t)matrix[4]; pc = (int16_t)matrix[8]; pd = (int16_t)matrix[12];
        X = (int32_t)(w << 7) - bw / 2 * pa - bh / 2 * pb; Y = (int32_t)(hh << 7) - bw / 2 * pc - bh / 2 * pd;
    } else {
        if (flip & 0x1000u) { pa = -256; X += (int32_t)(w - 1u) << 8; }
        if (flip & 0x2000u) { pd = -256; Y += (int32_t)(hh - 1u) << 8; }
    }
    if (what == HOLES) ; else if (sets) pal += set * 256u; else if (!deep) pal += set * 16u;
    for (; rows; --rows, ++r, to += SVP_ROW) spin(in->obj, to + xpos + x0, to + xpos + x1, X + (int32_t)r * pb + x0 * pa, Y + (int32_t)r * pd + x0 * pc, pa, pc, rot ? w << 8 : ~0u, rot ? hh << 8 : ~0u, base, step, deep, pal, what);
}
/* which of its rows the lines y .. y + rows - 1 show: r the first, *rows how many, the line of the first one */
static inline uint32_t rowsOf(const uint16_t *o, uint32_t y, uint32_t *rows, uint32_t *r)
{
    const uint32_t a0 = o[0], tall = (uint32_t)sh[(a0 >> 14) | ((o[1] >> 14) << 2)] << ((a0 & 0x300u) == 0x300u);
    uint32_t down = 0;
    *r = (y - a0) & 255u;
    if (*r >= tall) {
        down = (a0 - y) & 255u;
        if (down >= *rows) { *rows = 0; return 0; }
        *rows -= down; *r = 0;
    }
    if (*rows > tall - *r) *rows = tall - *r;
    return down;
}
/* the row a coarse one shows in line y instead of r: that of the first line of its step, even if that lies above it (what the engine reads there, too) */
static inline uint32_t coarseRow(const SvPaint *in, uint32_t y, uint32_t r) { return (r - rest(y, h(in, 0x4Cu) >> 12)) & 255u; }
/* the next of the ordered sprites from k on that touches these eight lines, 128 when there is none */
static QUICK uint32_t nextOf(const uint32_t *mask, uint32_t k)
{
    while (k < 128u) {
        const uint32_t bits = mask[k >> 5] << (k & 31u);
        if (bits) return k + (uint32_t)__builtin_clz(bits);
        k = (k | 31u) + 1u;
    }
    return 128u;
}
/* what it is laid over with: 0 as a layer, 1 see-through, 2 .. a bitmap of that strength */
static inline uint32_t sort(const uint16_t *o)
{
    const uint32_t mode = (o[0] >> 10) & 3u;
    return !P.pairs || !(mode & 1u) ? 0u : mode == 1u ? 1u : 1u + (o[2] >> 12);
}
/* the coarse ones: where each dot of the line comes from, in the line itself */
static uint8_t coarse[256];
SMALL static void coarseLine(const SvPaint *in, uint32_t y, uint32_t mx)
{
    for (uint32_t i = 0; i < 256u; ++i) coarse[i] = 0;
    for (uint32_t k = 0; (k = nextOf(work->mask[y >> 3], k)) < 128u; ++k) {
        const uint16_t *o = in->oam + 4u * work->order[k];
        const uint32_t a0 = o[0], mark = a0 & 0x1000u ? 3u : 1u;
        uint32_t rows = 1, r;
        if (((a0 >> 10) & 3u) == 2u || (((a0 >> 10) & 3u) == 3u && (!(o[2] >> 12) || (in->dispcnt & 0x60u) == 0x60u))) continue;
        (void)rowsOf(o, y, &rows, &r);
        if (!rows) continue;
        if (a0 & 0x1000u) r = coarseRow(in, y, r);
        sprite(in, o, alone, r, 1, INSIDE, 0, 256, in->pal + 256);
        int32_t x = (int32_t)((uint32_t)o[1] << 23) >> 23, e = x + ((int32_t)sw[(a0 >> 14) | ((o[1] >> 14) << 2)] << ((a0 & 0x300u) == 0x300u));
        if (x < -8) x = -8;
        if (e > 264) e = 264;
        for (; x < e; ++x) {
            const uint32_t c = alone[x];
            alone[x] = 0;
            if (x < 0 || x > 255) continue;
            if (c > 1u || ((c || !(a0 & 0x100u)) && !coarse[x])) coarse[x] = (uint8_t)mark;
        }
    }
    uint32_t last = 0, was = coarse[0];
    coarse[0] = 0;
    for (uint32_t i = 1, j = mx; i < 256u; ++i, --j) {         /* (j: 0 where a step begins) */
        const uint32_t v = coarse[i];
        if (!(was & v & 2u) || !j) { last = i; was = v; }
        if (!j) j = mx + 1u;
        coarse[i] = (uint8_t)last;
    }
}
/* the sprites k .. end - 1 by themselves and then over the lines that are there, sort by sort: a dot belongs to the last one laid down there, whatever its level */
static SMALL void spritesApart(const SvPaint *in, uint32_t y, uint32_t rows, uint32_t k, uint32_t end)
{
    const uint32_t *const mask = work->mask[y >> 3], mos = h(in, 0x4Cu) >> 8;
    uint32_t sorts = 0;
    for (uint32_t i = k; (i = nextOf(mask, i)) < end; ++i) { const uint16_t *o = in->oam + 4u * work->order[i]; if ((o[0] & 0xC00u) != 0x800u) sorts |= 1u << sort(o); }
    for (uint32_t one = 0; sorts; ++one, sorts >>= 1) {
        if (!(sorts & 1u)) continue;
        const SvPaintShare bitmap = { one, 16u - one, FIELDS(4u) }, *const see = !one ? 0 : one == 1u ? &P.see : &bitmap;
        for (uint32_t line = 0; line < rows; line += 2u) {
            const uint32_t two = rows - line < 2u ? 1u : 2u;
            int32_t left = 256, right = 0;
            for (uint32_t i = k; (i = nextOf(mask, i)) < 128u; ++i) {
                const uint16_t *o = in->oam + 4u * work->order[i];
                uint32_t n = two, r;
                if ((o[0] & 0xC00u) == 0x800u) continue;
                const uint32_t down = rowsOf(o, y + line, &n, &r);
                if (!n) continue;
                const bool mine = i < end && sort(o) == one;
                const int32_t xpos = (int32_t)((uint32_t)o[1] << 23) >> 23, e = xpos + ((int32_t)sw[(o[0] >> 14) | ((o[1] >> 14) << 2)] << ((o[0] & 0x300u) == 0x300u));
                if (mine) { if (xpos < left) left = xpos; if (e > right) right = e; }
                else if (right <= left) continue;              /* nothing there yet to cover */
                const bool steps = (o[0] & 0x1000u) && mos;
                for (uint32_t j = 0; j < n; j += steps ? 1u : n)
                    sprite(in, o, LINE(4) + (down + j) * SVP_ROW, steps ? coarseRow(in, y + line + down + j, r + j) : r, steps ? 1u : n, mine ? DOTS : HOLES, 0, 256, in->pal + 256);
            }
            if (right <= left) continue;
            for (uint32_t j = 0; j < two; ++j) {
                uint16_t *const l = LINE(4u + j);
                if (P.objMosaic) { for (uint32_t x = 256; x-- > 0;) l[x] = l[coarse[x]]; left = 0; right = 256; }
                over(LINE(line + j), l, left < 0 ? 0u : (uint32_t)left, right > 256 ? 256u : (uint32_t)right, 0x10u, see);
                for (int32_t x = 0; x < 8; ++x) l[x - 8] = l[256 + x] = 0;
            }
        }
    }
}
/* the same as they are, one after the other */
static SMALL void sprites(const SvPaint *in, uint32_t y, uint32_t rows, uint32_t first, uint32_t end)
{
    const uint32_t *const mask = work->mask[y >> 3], lit = (P.t1 & 0x10u) && P.effect ? 0x20u : 0u;
    for (uint32_t i = 0; i < cuts;) {
        const uint32_t m = cutOf(i), x0 = cutAt(i);
        ++i;
        if (!(m & 0x10u)) continue;
        while (i < cuts && (cutOf(i) & 0x10u) && !((cutOf(i) ^ m) & lit)) ++i;
        const uint32_t x1 = cutAt(i);
        const uint16_t *const pal = (lit & ~m) ? in->pal + 256 : P.palObj;
        for (uint32_t k = first; (k = nextOf(mask, k)) < end; ++k) {
            const uint16_t *o = in->oam + 4u * work->order[k];
            uint32_t n = rows, r;
            if ((o[0] & 0xC00u) == 0x800u) continue;
            const uint32_t down = rowsOf(o, y, &n, &r);
            if (n) sprite(in, o, LINE(down), r, n, DOTS, (int32_t)x0, (int32_t)x1, pal);
        }
    }
}

#ifndef __arm__
static void svpFade(uint16_t *line, uint32_t words, const SvPaintShare *s) { for (uint32_t x = 0; x < 2u * words; ++x) if (line[x] & THERE) line[x] = (uint16_t)blend(line[x], 0, s); }
#endif
/* 256 colours as "how" says (P.want) */
static SMALL void otherColours(uint16_t *to, const uint16_t *from, uint32_t how)
{
    const uint32_t *f = (const uint32_t *)(const void *)from;
    uint32_t *const t = (uint32_t *)(void *)(how == 1u ? to : alone);
    for (uint32_t i = 0; i < 128u; ++i) t[i] = how == 1u ? f[i] & 0x7FFF7FFFu : f[i];
    if (how != 1u) svpMix(to, alone, 128, &P.own, THERE, THERE);
}

/* (P.two) what is seen is still what lies in "raw" */
static SMALL void both(uint32_t rows)
{
    uint32_t *to = (uint32_t *)(void *)LINE(0);
    for (uint32_t i = 0; i < rows * SVP_ROW / 2u; ++i) to[i] = to[i + SVP_ROW];
}

/* ---- the lines ------------------------------------------------------------------------------------------------------ */
#ifdef __arm__
static __attribute__((used)) void paintLines(const SvPaint *in, uint16_t *out, uint32_t from, uint32_t to);
/* its stack in the fast memory too (SvPaintWork.stack; no interrupt comes in between) */
__attribute__((naked, target("arm"))) void svPaintLines(const SvPaint *in, uint16_t *out, uint32_t from, uint32_t to)
{
    (void)in; (void)out; (void)from; (void)to;
    __asm__ volatile("push {r4, lr}\n\tmov r4, sp\n\tldr sp, [r0, %0]\n\tadd sp, sp, %1\n\tbl paintLines\n\tmov sp, r4\n\tpop {r4, pc}"
        :: "I" (__builtin_offsetof(SvPaint, work)), "I" (sizeof ((SvPaintWork *)0)->stack));
}
static void paintLines(const SvPaint *in, uint16_t *out, uint32_t from, uint32_t to)
#else
void svPaintLines(const SvPaint *in, uint16_t *out, uint32_t from, uint32_t to)
#endif
{
    const uint32_t d = in->dispcnt;
    const bool win = (d & 0xE000u) != 0;
    const uint32_t w[7] = { d, in->bldcnt | (uint32_t)in->bldalpha << 16, h(in, 0x54u), in->bgcnt[0] | (uint32_t)in->bgcnt[1] << 16, in->bgcnt[2] | (uint32_t)in->bgcnt[3] << 16, h(in, 0x4Cu), 0x10000u | (in->pal[0] & 0x7FFFu) };
    const bool begin = !from;
    bool new = begin;
    work = in->work;
    if (new) spriteOrder(in);
    for (uint32_t i = 0; i < 7u; ++i) if (P.words[i] != w[i]) { P.words[i] = w[i]; new = true; }
    if (new) {
        prepare(in, begin);
        for (uint32_t i = 0; i < 2u; ++i) if (P.want[i] && P.want[i] != P.made[i]) { P.made[i] = P.want[i]; otherColours(i ? altObj : work->alt, in->pal + 256u * i, P.want[i]); }
        cuts = 1; winAny = winAll = 0x3Fu; work->cut[0] = 0x3F00u; winKey[0] = ~0u;
    }
    for (uint32_t y = from; y < to;) {
        uint32_t rows = to - y;
        if (rows > 4u) rows = 4u;
        if (rows > 8u - (y & 7u)) rows = 8u - (y & 7u);        /* (the sprites' masks) */
        const uint32_t *const mask = work->mask[y >> 3];
        const bool any = (d & 0x1000u) && nextOf(mask, 0) < 128u;
        if (P.two && rows > 2u) rows = 2;
        if (P.objWin || (any && P.objMosaic)) rows = 1;
        if (win) {
            const uint32_t key[3] = { windowsOn(in, y), in->winin | (uint32_t)in->winout << 16, h(in, 0x40u) | h(in, 0x42u) << 16 };
            uint32_t k = 1;
            while (k < rows && windowsOn(in, y + k) == key[0]) ++k;
            rows = k;
            if (P.objWin) {
                winKey[0] = ~0u;
                for (uint32_t i = any ? 0u : 128u; (i = nextOf(mask, i)) < 128u; ++i) {
                    const uint16_t *o = in->oam + 4u * work->order[i];
                    uint32_t n = 1, r;
                    if ((o[0] & 0xC00u) == 0x800u && ((void)rowsOf(o, y, &n, &r), n)) sprite(in, o, alone, r, 1, DOTS, 0, 256, in->pal + 256);
                }
                for (int32_t x = 0; x < 8; ++x) alone[x - 8] = alone[256 + x] = 0;
            }
            if (key[0] != winKey[0] || key[1] != winKey[1] || key[2] != winKey[2]) { for (uint32_t i = 0; i < 3u; ++i) winKey[i] = key[i]; windows(in, key[0]); }
        }
        if (any && P.objMosaic) coarseLine(in, y, h(in, 0x4Cu) >> 8 & 15u);
        if (P.two) svpFill(raw, P.backRaw << 16 | P.backRaw, rows);
        twice = P.back != P.backRaw;
        svpFill(LINE(0), P.back << 16 | P.back, rows);
        if (win && P.back != P.backRaw)
            for (uint32_t i = 0, x = 0; i < cuts; ++i) {
                const uint32_t end = cutAt(i + 1u);
                if (cutOf(i) & 0x20u) x = end;
                for (; x < end; ++x) for (uint32_t k = 0; k < 4u * SVP_ROW; k += SVP_ROW) LINE(0)[k + x] = (uint16_t)P.backRaw;
            }
        if (!P.full || !(winAll & 0x20u)) for (const uint8_t *s = P.steps; *s != 255u; ++s) {
            if (P.two && !twice && (*s < 4u ? P.slow >> *s & 1u : any)) { twice = true; both(rows); }
            if (*s < 4u) { layer(in, *s, y, rows); continue; }
            const uint32_t k = P.first[7u - *s], end = P.first[8u - *s];
            if (!any || !(winAny & 0x10u)) continue;
            if (P.apart) spritesApart(in, y, rows, k, end); else sprites(in, y, rows, k, end);
        }
        if (P.two && !twice) both(rows);
        if (P.isLate) for (uint32_t i = 0; i < cuts;) {        /* (all pieces that fade and lie side by side at once) */
            uint32_t x0 = cutAt(i), x1;
            if (!(cutOf(i++) & 0x20u)) continue;
            while (i < cuts && (cutOf(i) & 0x20u)) ++i;
            x1 = cutAt(i);
            for (uint32_t k = 0; k < rows; ++k) {
                uint16_t *const l = LINE(k), keep0 = l[x0 & ~1u], keep1 = l[x1];
                svpFade(l + (x0 & ~1u), ((x1 + 1u) >> 1) - (x0 >> 1), &P.late);
                if (x0 & 1u) l[x0 - 1u] = keep0;
                if (x1 & 1u) l[x1] = keep1;
            }
        }
        svpOut(out, LINE(0), rows);
        y += rows; out += 256u * rows;
    }
}
