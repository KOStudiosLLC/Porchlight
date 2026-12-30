/* homeCard.h - the paused game's picture in Home: D1 SNAP's poses and pixels.
 *
 * One header, plain C99 and C++, no platform calls: the Home guest's runtime
 * (C, the entry's first frames), homeGuest/homeTransitions.cpp (the menu, as
 * Home) and the host tools (tests, the design clips) compile the same code,
 * so a clip made on the desk is the pixels the console will show.
 *
 * The motion is the shared motion model's (motion_model.h): progress p in Q12,
 * 0 = the paused game's picture at full screen (the game's own pixels),
 * MO_Q = at rest in Home. Every screen is a function of p alone, so the two
 * screens move as one and a reversal from anywhere is continuous.
 *
 * Frames are 256x192 BGR555 (bit 15 kept as the source's, or set with
 * HC_BIT15 for the other screen's presenter). Rows are 512 bytes.
 * Design and clips: ds/lanes-20260926/home-motion/. Host test:
 * tools/host-tests/home_card_test.c.
 */
#ifndef HOME_CARD_H
#define HOME_CARD_H
#include <stdint.h>
#include "motion_model.h"

#define HC_W 256
#define HC_H 192

typedef struct HcRect { int x0, y0, x1, y1; } HcRect;  /* [x0, x1) x [y0, y1) */

/* ---- pixels: BGR555 channels spread into one word (R 0-4, B 10-14, G 21-25),
 * so a weight 0..16 multiplies all three at once without their fields meeting. */
#define HC_SPREAD_MASK 0x03E07C1Fu
#define HC_ROUND16     0x01002008u   /* 8 in each field: round, not truncate, when dividing by 16 */
static inline uint32_t hc_spread(uint32_t c) { return (c | (c << 16)) & HC_SPREAD_MASK; }
static inline uint16_t hc_unspread(uint32_t s) { return (uint16_t)((s | (s >> 16)) & 0x7FFFu); }
/* a + (b - a) * w / 16, w in 0..16, on spread words */
static inline uint32_t hc_lerp_s(uint32_t a, uint32_t b, uint32_t w) {
    return ((a * (16u - w) + b * w + HC_ROUND16) >> 4) & HC_SPREAD_MASK;
}
static inline uint16_t hc_lerp(uint16_t a, uint16_t b, uint32_t w) {
    return hc_unspread(hc_lerp_s(hc_spread(a), hc_spread(b), w));
}
/* c * (16 - k) / 16: darker by k sixteenths (brightness, as BLDY does) */
static inline uint16_t hc_darken(uint16_t c, uint32_t k) {
    return hc_unspread(((hc_spread(c) * (16u - k) + HC_ROUND16) >> 4) & HC_SPREAD_MASK);
}

/* ---- the card's rectangle and its sampling --------------------------------
 * Scale s = 1 - p/8192 (mo_home_scale_q16), centre (128, 96 - 8p/4096): the
 * exact edges are x0 = p/64, x1 = 256 - p/64, y0 = 5p/512, y1 = 192 - 7p/512;
 * rounded to whole pixels, so the card is the full screen at 0 and exactly
 * (64, 40)-(192, 136) at rest. */
static inline HcRect hc_card_rect(int p) {
    HcRect r;
    r.x0 = (p + 32) >> 6;
    r.x1 = HC_W - r.x0;
    r.y0 = (5 * p + 256) >> 9;
    r.y1 = HC_H - ((7 * p + 256) >> 9);
    return r;
}

/* Where the destination pixel centre x + 0.5 samples the source, bilinear, in
 * pixel-centre terms: the source's own pixels at 1.0 (p = 0: a copy), the
 * average of each 2x2 block at 0.5 (at rest: a box filter). idx = the left or
 * upper source pixel, w = the weight of the next one, 0..16. */
typedef struct HcTap { uint8_t idx, w; } HcTap;
static inline void hc_taps(HcTap *t, int n0, int n1, int srcLen, int32_t edgeQ16, int32_t invQ16) {
    /* u(n) = (n + 0.5 - edge) / s, sample at u - 0.5 */
    int64_t u = ((int64_t)n0 * 65536 + 32768 - edgeQ16) * invQ16 / 65536 - 32768;
    for (int n = n0; n < n1; ++n, u += invQ16) {
        int64_t v = u < 0 ? 0 : u;
        int i = (int)(v >> 16);
        int w = (int)((v >> 12) & 15) + (int)((v >> 11) & 1);   /* 1/16 steps, rounded */
        if (w == 16) { ++i; w = 0; }
        if (i >= srcLen - 1) { i = srcLen - 2; w = 16; }
        t[n].idx = (uint8_t)i;
        t[n].w = (uint8_t)w;
    }
}

/* Both axes' taps for the card at p (indexed by destination x and y; only the
 * card's rectangle is filled). */
static inline void hc_card_taps(int p, HcTap *tx, HcTap *ty) {
    const HcRect r = hc_card_rect(p);
    const int32_t s = mo_home_scale_q16(p);
    const int32_t inv = (int32_t)(((int64_t)1 << 32) / s);          /* 1/s in Q16 */
    hc_taps(tx, r.x0, r.x1, HC_W, 1024 * p, inv);                   /* exact left edge p/64, in Q16 */
    hc_taps(ty, r.y0, r.y1, HC_H, 640 * p, inv);                    /* exact top edge 5p/512 */
}
/* One destination row of the card (y inside the rectangle): reads source rows
 * ty.idx and ty.idx + 1, so it can follow a picture still arriving row by row. */
static inline void hc_card_row(uint16_t *outRow, const uint16_t *src, const HcTap *tx, HcTap ty, int x0, int x1) {
    const uint16_t *a = src + ty.idx * HC_W, *b = a + HC_W;
    const uint32_t wy = ty.w;
    if (!wy) {
        for (int x = x0; x < x1; ++x) {
            const int i = tx[x].idx;
            outRow[x] = hc_unspread(hc_lerp_s(hc_spread(a[i]), hc_spread(a[i + 1]), tx[x].w));
        }
        return;
    }
    for (int x = x0; x < x1; ++x) {
        const int i = tx[x].idx;
        const uint32_t wx = tx[x].w;
        const uint32_t top = hc_lerp_s(hc_spread(a[i]), hc_spread(a[i + 1]), wx);
        const uint32_t bot = hc_lerp_s(hc_spread(b[i]), hc_spread(b[i + 1]), wx);
        outRow[x] = hc_unspread(hc_lerp_s(top, bot, wy));
    }
}
/* The card at progress p, into out (the rectangle only), from the paused
 * picture src (256x192). At p = 0 it is the picture itself (a copy). */
static inline void hc_card_pixels(uint16_t *out, const uint16_t *src, int p) {
    if (p == 0) {
        for (int i = 0; i < HC_W * HC_H; ++i) out[i] = src[i];
        return;
    }
    const HcRect r = hc_card_rect(p);
    HcTap tx[HC_W], ty[HC_H];
    hc_card_taps(p, tx, ty);
    for (int y = r.y0; y < r.y1; ++y) hc_card_row(out + y * HC_W, src, tx, ty[y], r.x0, r.x1);
}

/* ---- treatment HC_CARD: the resident Home's resting card -------------------
 * The white edge and the block shadow come in with p (none at full screen);
 * the pause badge is shown by the caller at rest (hc_badge). */
#define HC_CARD_SHADOW_X 3
#define HC_CARD_SHADOW_Y 3
#define HC_CARD_SHADOW_K 5            /* sixteenths darker */
#define HC_CARD_EDGE     0x7FFFu      /* white */

static inline void hc_shade(uint16_t *out, int x0, int y0, int x1, int y1, uint32_t k) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > HC_W) x1 = HC_W;
    if (y1 > HC_H) y1 = HC_H;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) out[y * HC_W + x] = hc_darken(out[y * HC_W + x], k);
}

/* The block shadow (offset right and down, riding p), darkening what is
 * already in out: the backdrop, so draw it after the backdrop and before the
 * card's edge. */
static inline void hc_card_shadow(uint16_t *out, int p) {
    const HcRect r = hc_card_rect(p);
    const int sx = (HC_CARD_SHADOW_X * p + MO_Q / 2) / MO_Q, sy = (HC_CARD_SHADOW_Y * p + MO_Q / 2) / MO_Q;
    const uint32_t k = (uint32_t)((HC_CARD_SHADOW_K * p + MO_Q / 2) / MO_Q);
    if (k && (sx || sy)) {
        hc_shade(out, r.x1 + 1, r.y0 + sy, r.x1 + 1 + sx, r.y1 + 1 + sy, k);   /* right side, past the edge */
        hc_shade(out, r.x0 + sx, r.y1 + 1, r.x1 + 1, r.y1 + 1 + sy, k);         /* bottom, past the edge */
    }
}
/* The white edge: one pixel around the card, once it has left the screen's
 * edges (at full screen the picture is the game's alone); the picture keeps
 * every pixel. */
static inline void hc_card_edge(uint16_t *out, int p) {
    const HcRect r = hc_card_rect(p);
    if (r.x0 <= 0 || r.y0 <= 0) return;
    for (int x = r.x0 - 1; x <= r.x1 && x < HC_W; ++x) {
        out[(r.y0 - 1) * HC_W + x] = HC_CARD_EDGE;
        if (r.y1 < HC_H) out[r.y1 * HC_W + x] = HC_CARD_EDGE;
    }
    for (int y = r.y0; y < r.y1; ++y) {
        out[y * HC_W + r.x0 - 1] = HC_CARD_EDGE;
        if (r.x1 < HC_W) out[y * HC_W + r.x1] = HC_CARD_EDGE;
    }
}
/* Everything the card covers or darkens at p: its rectangle, the edge around
 * it and the shadow's reach (for putting the backdrop back before a smaller
 * pose; every larger pose covers a smaller pose's whole footprint). */
static inline HcRect hc_card_footprint(int p) {
    HcRect r = hc_card_rect(p);
    if (r.x0 > 0 && r.y0 > 0) { r.x0 -= 1; r.y0 -= 1; }
    r.x1 += 1 + HC_CARD_SHADOW_X;
    r.y1 += 1 + HC_CARD_SHADOW_Y;
    if (r.x0 < 0) r.x0 = 0;
    if (r.y0 < 0) r.y0 = 0;
    if (r.x1 > HC_W) r.x1 = HC_W;
    if (r.y1 > HC_H) r.y1 = HC_H;
    return r;
}
/* out = Home's top screen with the card at p over it. home and out may be the
 * same buffer only when home is not needed again. */
static inline void hc_card_compose(uint16_t *out, const uint16_t *home, const uint16_t *paused, int p) {
    if (out != home)
        for (int i = 0; i < HC_W * HC_H; ++i) out[i] = home[i];
    hc_card_shadow(out, p);
    hc_card_pixels(out, paused, p);
    hc_card_edge(out, p);
}

/* The pause badge (10x10, the resident Home's): pink with two white bars, at the
 * card's top-left corner, 2 px in. step 1..HC_BADGE_STEPS: its arrival, drawn at
 * each size from its shape (never a scaled bitmap), popping a pixel past its
 * size and settling; event-timed, never a loop. */
#define HC_BADGE_SIZE  10
#define HC_BADGE_STEPS 4
#define HC_BADGE_FILL  0x5E1Fu     /* BGR555 (31, 16, 23): the resident Home's pink */
static inline void hc_badge_at(uint16_t *out, int cx, int cy, int n) {
    if (n < 4) return;
    const int x0 = cx - n / 2, y0 = cy - n / 2;
    const int bw = (n + 2) / 5, bh = (6 * n + 5) / 10;                  /* bars: 2 x 6 at 10 */
    const int gap = bw, bx0 = x0 + (n - 2 * bw - gap) / 2, by0 = y0 + (n - bh) / 2;
    for (int y = y0; y < y0 + n; ++y)
        for (int x = x0; x < x0 + n; ++x) {
            if (x < 0 || y < 0 || x >= HC_W || y >= HC_H) continue;
            const int corner = n >= 8 && (x == x0 || x == x0 + n - 1) && (y == y0 || y == y0 + n - 1);
            if (corner) continue;                                         /* one-pixel rounded corners */
            const int inBar = y >= by0 && y < by0 + bh &&
                ((x >= bx0 && x < bx0 + bw) || (x >= bx0 + bw + gap && x < bx0 + 2 * bw + gap));
            out[y * HC_W + x] = inBar ? 0x7FFFu : HC_BADGE_FILL;
        }
}
static inline void hc_badge(uint16_t *out, int p, int step) {
    static const uint8_t size[HC_BADGE_STEPS + 1] = {0, 6, 11, 11, 10};  /* px: pop past, settle */
    if (step <= 0) return;
    const HcRect r = hc_card_rect(p);
    hc_badge_at(out, r.x0 + 2 + HC_BADGE_SIZE / 2, r.y0 + 2 + HC_BADGE_SIZE / 2,
                size[step > HC_BADGE_STEPS ? HC_BADGE_STEPS : step]);
}

/* The landing's light: one soft diagonal band of light crossing the resting card
 * from its top-left to its bottom-right, once, as it lands (a light sweep over
 * the picture: the art itself is never moved or warped). step 1..HC_GLINT_STEPS. */
#define HC_GLINT_STEPS 14
#define HC_GLINT_HALF  9       /* px: half the band's width along the diagonal */
#define HC_GLINT_PEAK  5       /* sixteenths toward white at the band's middle */
static inline void hc_glint(uint16_t *out, int step) {
    if (step <= 0 || step > HC_GLINT_STEPS) return;
    const HcRect r = hc_card_rect(MO_Q);
    const int span = (r.x1 - r.x0) + (r.y1 - r.y0);
    const int c = -HC_GLINT_HALF + (span + 2 * HC_GLINT_HALF) * step / (HC_GLINT_STEPS + 1);
    for (int y = r.y0; y < r.y1; ++y)
        for (int x = r.x0; x < r.x1; ++x) {
            int d = (x - r.x0) + (y - r.y0) - c;
            if (d < 0) d = -d;
            if (d >= HC_GLINT_HALF) continue;
            const uint32_t k = (uint32_t)(HC_GLINT_PEAK * (HC_GLINT_HALF - d) + HC_GLINT_HALF / 2) / HC_GLINT_HALF;
            if (k) out[y * HC_W + x] = hc_lerp(out[y * HC_W + x], 0x7FFFu, k);
        }
}

/* ---- the other screen: Home's lower picture rides the stroke ---------------
 * dy = mo_riding(MO_HOME_SNAP_LOWER, p): 8 px low at full screen, in place at
 * rest; the rows it has not reached show fill (the colour it rises over).
 * set15: every pixel gets bit 15 (present2 shows a clear bit as the backdrop). */
static inline void hc_lower_compose(uint16_t *out, const uint16_t *home, int p, uint16_t fill, int set15) {
    const int dy = mo_riding(MO_HOME_SNAP_LOWER, p);
    const uint16_t b15 = set15 ? 0x8000u : 0;
    for (int y = 0; y < HC_H; ++y)
        for (int x = 0; x < HC_W; ++x)
            out[y * HC_W + x] = (uint16_t)((y < dy ? fill : home[(y - dy) * HC_W + x]) | b15);
}

#endif
