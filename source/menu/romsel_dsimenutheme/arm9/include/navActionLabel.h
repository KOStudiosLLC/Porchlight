#pragma once
#include <stdint.h>

// The dynamic action label ("Open" / "Back" / "Play") drawn on the selected
// tile's button, in place of the theme's pre-drawn START artwork.
//
// The font hands us four levels per pixel: 0 = clear, 1 and 2 = anti-aliasing,
// 3 = solid ink. Anti-aliasing is only anti-aliasing when levels 1 and 2 are
// real interpolations between the ink and the pixels BEHIND THAT ROW. The
// button is a vertical gradient, so a single interpolation pair for the whole
// word is a pale fringe at the top of the letters and invisible at the bottom -
// which is what eats the shoulder join of "n" and the bowl joins of "p" and
// "e". The sprite is 4bpp, so its palette holds 16 entries; spending them on
// one anti-alias pair per row band instead of one pair for the word costs
// nothing at run time and nothing in VRAM.
//
// Layout of the 16-entry palette:
//   0                    the sprite's transparent colour key (unchanged)
//   1                    ink            - font level 3
//   2 + 2*band           font level 1   - 1/3 of the way from that band's
//   3 + 2*band           font level 2   - 2/3 of the way   backdrop to the ink
//
// This header is the real mapping code: the ARM9 build and the host test both
// compile it, so an off-device render is the console's arithmetic, not a model
// of it.

#define NAV_LABEL_TILE_H      16   // rows per action tile in the 64x64 sprite
#define NAV_LABEL_BANDS       7    // 1 clear + 1 ink + 7*2 anti-alias = 16
#define NAV_LABEL_PALETTE_LEN (2 + NAV_LABEL_BANDS * 2)

// The luminance weighting used everywhere else in this codebase for RGB555.
static inline int nav_label_luma(uint16_t c) {
    return 3 * (c & 31) + 6 * ((c >> 5) & 31) + ((c >> 10) & 31);
}

// The label's ink: the colour the theme's own START artwork inks its letter
// cores with, i.e. its most numerous non-transparent palette entry. This is the
// one part of the old mapping that was already right on every theme tested -
// a pastel theme's white and Persona's black are both this entry - and the owner's
// complaint is about the anti-aliasing, not the ink. Kept verbatim from the
// code it replaces so the label's colour does not move.
static inline unsigned nav_label_ink_index(const uint8_t *bytes, unsigned texW,
                                           unsigned texH, unsigned paletteLength) {
    unsigned counts[16] = {0};
    for (unsigned i = 0; i < texW * texH / 2; ++i) {
        const unsigned p = bytes[i]; ++counts[p & 15]; ++counts[p >> 4];
    }
    unsigned primary = 1;
    for (unsigned i = 1; i < paletteLength && i < 16; ++i)
        if (counts[i] > counts[primary]) primary = i;
    return primary;
}

// The backdrop of last resort, for a theme whose start-border artwork does not
// cover the label's rows at all (Persona 5 - DSi draws its button into the
// bottom background instead, and ships a fully transparent start_border). The
// author's own palette still spans from the ink to the surface the word was
// drawn on, so its entry furthest from the ink in luminance IS that surface -
// measured exact on Persona, whose answer is the same (31,0,0) its background
// art carries under the button. Index 0 is the transparent key, never a
// candidate.
static inline uint16_t nav_label_farthest(const uint16_t *palette, unsigned length,
                                          uint16_t ink) {
    const int inkLuma = nav_label_luma(ink);
    uint16_t best = ink;
    int bestDist = -1;
    for (unsigned i = 1; i < length; ++i) {
        int d = nav_label_luma(palette[i]) - inkLuma;
        if (d < 0) d = -d;
        if (d > bestDist) { bestDist = d; best = palette[i]; }
    }
    return (uint16_t)(best & 0x7FFF);
}

// alphablend() from graphics/color.cpp, unchanged, so both builds round the
// same way.
static inline uint16_t nav_label_blend(uint16_t fg, uint16_t bg, uint8_t alpha) {
    const unsigned fg_r = fg & 31, fg_g = (fg >> 5) & 31, fg_b = (fg >> 10) & 31;
    const unsigned bg_r = bg & 31, bg_g = (bg >> 5) & 31, bg_b = (bg >> 10) & 31;
    unsigned out_r = fg_r * alpha + bg_r * (255 - alpha);
    unsigned out_g = fg_g * alpha + bg_g * (255 - alpha);
    unsigned out_b = fg_b * alpha + bg_b * (255 - alpha);
    out_r = (out_r + 1 + (out_r >> 8)) >> 8; if (out_r > 31) out_r = 31;
    out_g = (out_g + 1 + (out_g >> 8)) >> 8; if (out_g > 31) out_g = 31;
    out_b = (out_b + 1 + (out_b >> 8)) >> 8; if (out_b > 31) out_b = 31;
    return (uint16_t)(0x8000 | (out_b << 10) | (out_g << 5) | out_r);
}

static inline int nav_label_band(int row) {
    if (row < 0) row = 0;
    if (row >= NAV_LABEL_TILE_H) row = NAV_LABEL_TILE_H - 1;
    return row * NAV_LABEL_BANDS / NAV_LABEL_TILE_H;
}

// Palette index for a font level on a given row of the tile.
static inline unsigned nav_label_index(unsigned level, int row) {
    if (!level) return 0;
    if (level >= 3) return 1;
    return 2 + nav_label_band(row) * 2 + (level - 1);
}

// 4bpp reader, same nibble order as the rest of the sprite code.
static inline unsigned nav_label_pixel4(const uint8_t *p, int stride, int x, int y) {
    const unsigned value = p[y * stride + x / 2];
    return (x & 1) ? (value >> 4) : (value & 15);
}

// The colour of the button behind each row of the label tile.
//
// The start-border sprite is what occupies those rows on screen: it is drawn at
// (96, StartBorderRenderY) and mirrored at (96 + w), and the label tile sits at
// (96, StartTextRenderY), so tile row r lands on border row
// StartTextRenderY + r - StartBorderRenderY of frame 0. The word is centred, so
// the inner half of the sprite - the half that meets the mirror seam at the
// button's middle - is the half under it. Rows the artwork leaves empty inherit
// their nearest resolved neighbour, and a border that covers nothing at all
// falls back to `fallback`.
static inline void nav_label_row_backdrop(uint16_t *rowBg,
                                          const uint8_t *idx4, const uint16_t *pal,
                                          int texW, int texH,
                                          int borderRenderY, int textRenderY,
                                          uint16_t fallback) {
    int resolved[NAV_LABEL_TILE_H];
    for (int r = 0; r < NAV_LABEL_TILE_H; ++r) {
        rowBg[r] = fallback;
        resolved[r] = 0;
        if (!idx4 || !pal || texW <= 0 || texH <= 0) continue;
        const int ty = textRenderY + r - borderRenderY;
        if (ty < 0 || ty >= texH) continue;
        const int stride = texW / 2;
        for (int pass = 0; pass < 2 && !resolved[r]; ++pass) {
            const int x0 = pass == 0 ? texW / 2 : 0;
            unsigned sr = 0, sg = 0, sb = 0, n = 0;
            for (int x = x0; x < texW; ++x) {
                const unsigned idx = nav_label_pixel4(idx4, stride, x, ty);
                if (!idx) continue;               // the sprite's transparent key
                const uint16_t c = pal[idx];
                sr += c & 31; sg += (c >> 5) & 31; sb += (c >> 10) & 31; ++n;
            }
            if (!n) continue;
            rowBg[r] = (uint16_t)(((sb / n) << 10) | ((sg / n) << 5) | (sr / n));
            resolved[r] = 1;
        }
    }
    // Rows the artwork did not cover take the nearest one it did.
    for (int r = 1; r < NAV_LABEL_TILE_H; ++r)
        if (!resolved[r] && resolved[r - 1]) { rowBg[r] = rowBg[r - 1]; resolved[r] = 1; }
    for (int r = NAV_LABEL_TILE_H - 2; r >= 0; --r)
        if (!resolved[r] && resolved[r + 1]) { rowBg[r] = rowBg[r + 1]; resolved[r] = 1; }
}

// Letters a theme made with a line of their own all round (nav_ink_closed: `inner` closed in by `outer`) have no soft edge: their
// inside is the word and takes the ink, the line has one colour on every row. As levels of nav_label_index:
static inline unsigned nav_label_closed(unsigned level, int inner, int outer) {
    return !level ? 0 : (int)level == inner ? 3 : (int)level == outer ? 1 : 2;
}
static inline void nav_label_line(uint16_t *palette, uint16_t line) {
    for (int b = 0; b < NAV_LABEL_BANDS; ++b) palette[2 + b * 2] = (uint16_t)(line | 0x8000);
}

// Build the sprite's palette. `clear` keeps the theme's own entry 0 (the colour
// key), `ink` is the label's solid colour, `rowBg[r]` the button behind row r.
static inline void nav_label_palette(uint16_t *out, uint16_t clear, uint16_t ink,
                                     const uint16_t *rowBg) {
    out[0] = clear;
    out[1] = (uint16_t)(ink | 0x8000);
    for (int b = 0; b < NAV_LABEL_BANDS; ++b) {
        unsigned sr = 0, sg = 0, sb = 0, n = 0;
        for (int r = 0; r < NAV_LABEL_TILE_H; ++r) {
            if (nav_label_band(r) != b) continue;
            sr += rowBg[r] & 31; sg += (rowBg[r] >> 5) & 31; sb += (rowBg[r] >> 10) & 31; ++n;
        }
        const uint16_t bg = n ? (uint16_t)(((sb / n) << 10) | ((sg / n) << 5) | (sr / n)) : 0;
        out[2 + b * 2 + 0] = nav_label_blend(ink, bg, 85);    // level 1 - one third
        out[2 + b * 2 + 1] = nav_label_blend(ink, bg, 170);   // level 2 - two thirds
    }
}
