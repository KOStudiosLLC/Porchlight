// Pixel-identical D1 compositor for the guest's fixed, distinct frame buffers.
// homeCard.h remains the portable reference and defines every pose and tap.
#pragma once
#include "common/homeCard.h"
#include <string.h>

// Match the guest renderer's established ARM hot-loop convention. The sealed
// Thumb sampler spills inner-loop temporaries; ARM keeps more registers live.
#if defined(ARM9) && !defined(HG_HOST_TEST)
#define HG_HOME_ARM __attribute__((target("arm")))
#else
#define HG_HOME_ARM
#endif

// Unsigned arithmetic makes this exactly a*(16-w)+b*w, including b<a.
// Spread fields and round-to-nearest are unchanged; use one multiply per lerp.
HG_HOME_ARM
static inline uint32_t hgHomeLerp(uint32_t a, uint32_t b, uint32_t w) {
    return (((a << 4) + (b - a) * w + HC_ROUND16) >> 4) & HC_SPREAD_MASK;
}
HG_HOME_ARM
static inline void hgHomeHorizontal(uint32_t *out, const uint16_t *src,
                                    const HcTap *tx, int x0, int x1) {
    for (int x = x0; x < x1; ++x) {
        const int i = tx[x].idx;
        out[x] = hgHomeLerp(hc_spread(src[i]), hc_spread(src[i + 1]), tx[x].w);
    }
}
// Produce the second horizontal row and its final vertical blend together.
// Keep the rounded row for reuse by the next output line, but do not reload
// that just-written value or walk the whole row in a second blending loop.
// A row-sized call also keeps the caller's pose/tap setup out of the hot loop's
// live register set. All four buffers are distinct in the guest compositor.
HG_HOME_ARM
static __attribute__((noinline)) void hgHomeBlendRow(uint16_t *out,
        const uint32_t *top, uint32_t *bot, const uint16_t *src,
        const HcTap *tx, int count, uint32_t wy) {
    for (int x = 0; x < count; ++x) {
        const int i = tx[x].idx;
        const uint32_t b = hgHomeLerp(hc_spread(src[i]), hc_spread(src[i + 1]), tx[x].w);
        bot[x] = b;
        out[x] = hc_unspread(hgHomeLerp(top[x], b, wy));
    }
}
HG_HOME_ARM
static inline void hgHomeCardRow(uint16_t *out, const uint16_t *src,
                                 const HcTap *tx, HcTap ty, int x0, int x1) {
    const uint16_t *a = src + ty.idx * HC_W;
    const uint32_t wy = ty.w;
    if (wy == 0 || wy == 16) {
        if (wy) a += HC_W;
        for (int x = x0; x < x1; ++x) {
            const int i = tx[x].idx;
            out[x] = hc_unspread(hgHomeLerp(hc_spread(a[i]), hc_spread(a[i + 1]), tx[x].w));
        }
        return;
    }
    const uint16_t *b = a + HC_W;
    for (int x = x0; x < x1; ++x) {
        const int i = tx[x].idx;
        const uint32_t wx = tx[x].w;
        const uint32_t top = hgHomeLerp(hc_spread(a[i]), hc_spread(a[i + 1]), wx);
        const uint32_t bot = hgHomeLerp(hc_spread(b[i]), hc_spread(b[i + 1]), wx);
        out[x] = hc_unspread(hgHomeLerp(top, bot, wy));
    }
}

// The captured game is immutable within one Home session. Prepare only its
// interior rows, never the surrounding menu, shadow, edge or lower screen.
// Every row is usable independently. Unprepared rows and arbitrary reversals
// continue through the original exact sampler. Only the presenter touches it.
enum { HG_BANDS = 6, HG_BAND_PIXELS = 120972 };
static const uint8_t hgBandLimit[HG_BANDS] = {71,88,67,100,75,97};
static struct {
    const uint16_t *src;
    unsigned next;
    uint16_t count[HG_BANDS];
    uint16_t pixels[HG_BAND_PIXELS];
} hgBands;
static inline int hgBandP(unsigned k) { return MO_Q - MO_HOME_SNAP[k+1]; }
static inline void hgBandReset(const uint16_t *src) {
    hgBands.src = src;
    hgBands.next = 0;
    memset(hgBands.count,0,sizeof(hgBands.count));
}
static inline unsigned hgBandOffset(unsigned k) {
    unsigned offset = 0;
    for (unsigned i=0;i<k;i++) {
        const HcRect r = hc_card_rect(hgBandP(i));
        offset += (unsigned)(r.x1-r.x0)*hgBandLimit[i]+2u;
    }
    return offset;
}
HG_HOME_ARM
static __attribute__((noinline)) void hgBandPrepare(const uint16_t *src) {
    if (!src || src != hgBands.src || hgBands.next >= HG_BANDS) return;
    const unsigned k=hgBands.next;
    const int p=hgBandP(k);
    const HcRect r=hc_card_rect(p);
    const unsigned w=r.x1-r.x0, offset=hgBandOffset(k);
    if (offset+1+w*hgBandLimit[k]>HG_BAND_PIXELS || hgBandLimit[k]>r.y1-r.y0) return;
    HcTap tx[HC_W],ty[HC_H];
    hc_card_taps(p,tx,ty);
    for (unsigned j=0;j<10 && hgBands.count[k]<hgBandLimit[k];++j) {
        const unsigned row=hgBands.count[k];
        hgHomeCardRow(hgBands.pixels+offset+(r.x0 & 1)+w*row,src,tx+r.x0,ty[r.y0+row],0,(int)w);
        ++hgBands.count[k];
    }
    if (hgBands.count[k]==hgBandLimit[k]) ++hgBands.next;
}
static inline int hgBandCopy(uint16_t *out,const uint16_t *src,int p,HcRect r) {
    if (src == hgBands.src) for(unsigned k=0;k<HG_BANDS;++k) {
        if (hgBandP(k)!=p || !hgBands.count[k]) continue;
        const unsigned w=r.x1-r.x0;
        const uint16_t *from=hgBands.pixels+hgBandOffset(k)+(r.x0 & 1);
        // The ARM library's unaligned memcpy uses a byte loop. Peel
        // the two edge pixels on odd insets, keeping each row word aligned.
        const unsigned odd = r.x0 & 1;
        for (unsigned y=0;y<hgBands.count[k];++y) {
            uint16_t *dst=out+(r.y0+y)*HC_W+r.x0;
            const uint16_t *row=from+y*w;
            if (odd) { dst[0]=row[0]; dst[w-1]=row[w-1]; }
            memcpy(dst+odd,row+odd,(w-2*odd)*sizeof(uint16_t));
        }
        return hgBands.count[k];
    }
    return 0;
}

// The resting card is contained in every other card pose. Its central
// rectangle never exposes Home, including on reversal, so retain only the
// surrounding frozen backdrop. This is still owned for the entire session:
// Resume from a modal never needs to acquire a frame while that modal is live.
enum {
    HG_HOME_BASE_X = (MO_Q + 32) >> 6,
    HG_HOME_BASE_TOP = (5 * MO_Q + 256) >> 9,
    HG_HOME_BASE_BOTTOM = HC_H - ((7 * MO_Q + 256) >> 9),
    HG_HOME_BASE_CUT_WIDTH = HC_W - 2 * HG_HOME_BASE_X,
    HG_HOME_BASE_CUT_PIXELS = HG_HOME_BASE_CUT_WIDTH * (HG_HOME_BASE_BOTTOM - HG_HOME_BASE_TOP),
    HG_HOME_BASE_PIXELS = HC_W * HC_H - HG_HOME_BASE_CUT_PIXELS,
    HG_HOME_BASE_BYTES = HG_HOME_BASE_PIXELS * sizeof(uint16_t)
};

static inline void hgHomeBackdropCapture(uint16_t *packed, const uint16_t *frame) {
    memcpy(packed, frame, HG_HOME_BASE_TOP * HC_W * sizeof(uint16_t));
    packed += HG_HOME_BASE_TOP * HC_W;
    for (int y = HG_HOME_BASE_TOP; y < HG_HOME_BASE_BOTTOM; ++y) {
        memcpy(packed, frame + y * HC_W, HG_HOME_BASE_X * sizeof(uint16_t));
        packed += HG_HOME_BASE_X;
        memcpy(packed, frame + y * HC_W + HC_W - HG_HOME_BASE_X,
               HG_HOME_BASE_X * sizeof(uint16_t));
        packed += HG_HOME_BASE_X;
    }
    memcpy(packed, frame + HG_HOME_BASE_BOTTOM * HC_W,
           (HC_H - HG_HOME_BASE_BOTTOM) * HC_W * sizeof(uint16_t));
}

static inline int hgHomeBackdropRow(int y) {
    const int removedRows = y < HG_HOME_BASE_TOP ? 0 :
        (y < HG_HOME_BASE_BOTTOM ? y : HG_HOME_BASE_BOTTOM) - HG_HOME_BASE_TOP;
    return y * HC_W - removedRows * HG_HOME_BASE_CUT_WIDTH;
}

// out and paused are separate full frames; home is the compact frozen
// backdrop above. The ordinary path needs no old output pixels, so an
// unpublished pose can still be discarded on reversal. Return reuse is only
// requested after a paired pose was published. The paused picture stays exact.
HG_HOME_ARM
static void hgHomeCardComposeFromPose(uint16_t *out, const uint16_t *home,
                                     const uint16_t *paused, int oldP, int p) {
    if (!p) {
        memcpy(out, paused, HC_W * HC_H * sizeof(uint16_t));
        return;
    }
    const HcRect r = hc_card_rect(p);
    // On a published return pose, the new card sometimes covers every pixel
    // touched by the previous card, edge and shadow. The exposed pixels are
    // already the same frozen Home backdrop, so leave them in place. The
    // first return pose always uses the full copy: its buffer may still hold
    // a pending entry or ordinary menu composition.
    HcRect old = {0, 0, HC_W, HC_H};
    if (oldP > p) old = hc_card_footprint(oldP);
    if (r.x0 > old.x0 || r.y0 > old.y0 || r.x1 < old.x1 || r.y1 < old.y1) {
        memcpy(out, home, r.y0 * HC_W * sizeof(uint16_t));
        for (int y = r.y0; y < r.y1; ++y) {
            const uint16_t *row = home + hgHomeBackdropRow(y);
            const int cut = y >= HG_HOME_BASE_TOP && y < HG_HOME_BASE_BOTTOM ? HG_HOME_BASE_CUT_WIDTH : 0;
            memcpy(out + y * HC_W, row, r.x0 * sizeof(uint16_t));
            memcpy(out + y * HC_W + r.x1, row + r.x1 - cut,
                   (HC_W - r.x1) * sizeof(uint16_t));
        }
        memcpy(out + r.y1 * HC_W, home + hgHomeBackdropRow(r.y1),
               (HC_H - r.y1) * HC_W * sizeof(uint16_t));
    }
    hc_card_shadow(out, p);
    HcTap tx[HC_W], ty[HC_H];
    hc_card_taps(p, tx, ty);
    // Near full size, adjacent output rows usually share one sampled source
    // row. Cache the already rounded horizontal result, preserving the exact
    // horizontal-then-vertical rounding order. Two rows cost 2KiB of stack.
    if (p <= MO_Q / 2) {
        uint32_t rows[2][HC_W];
        uint32_t *top = rows[0], *bot = rows[1];
        int previous = -2;
        const int cached = hgBandCopy(out, paused, p, r);
        for (int y = r.y0 + cached; y < r.y1; ++y) {
            const int i = ty[y].idx;
            if (ty[y].w == 0 || ty[y].w == 16) {
                hgHomeCardRow(out + y * HC_W, paused, tx, ty[y], r.x0, r.x1);
                previous = -2;
                continue;
            }
            if (i == previous + 1) {
                uint32_t *swap = top; top = bot; bot = swap;
            } else {
                hgHomeHorizontal(top, paused + i * HC_W, tx, r.x0, r.x1);
            }
            hgHomeBlendRow(out + y * HC_W + r.x0, top + r.x0, bot + r.x0,
                           paused + (i + 1) * HC_W, tx + r.x0,
                           r.x1 - r.x0, ty[y].w);
            previous = i;
        }
    } else {
        for (int y = r.y0; y < r.y1; ++y)
            hgHomeCardRow(out + y * HC_W, paused, tx, ty[y], r.x0, r.x1);
    }
    hc_card_edge(out, p);
}

static inline void hgHomeCardCompose(uint16_t *out, const uint16_t *home,
                                     const uint16_t *paused, int p) {
    hgHomeCardComposeFromPose(out, home, paused, -1, p);
}

#undef HG_HOME_ARM
