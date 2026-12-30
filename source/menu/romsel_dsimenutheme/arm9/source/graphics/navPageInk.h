// The inks of a page of words (Details, the contents of a case) on the paper that is really there. The page has three of them, the
// title's, the text's and a quiet one, each with the two softer steps of a letter's edge. They were made for white paper and, turned
// round, for black; a theme's paper may be blue, grey or anything. Where they read well they stay exactly as they were. Pure: a host
// test compiles it (tools/host-tests/page_ink_test.py).
#pragma once
#include "navStatusInk.h"
struct NavPageInk {
    uint16_t step[3][3];     // title, text, quiet: soft, half, whole
    uint16_t paper, line;    // what a word fades into; the edge of a field that is not chosen
    bool own;                // worked out for this paper
};
static inline uint16_t nav_page_mix(uint16_t paper, uint16_t ink, int part, int of) {
    uint16_t out = 0;
    for (int s = 0; s <= 10; s += 5) { const int a = paper >> s & 31, b = ink >> s & 31; out |= uint16_t((a * (of - part) + b * part + of / 2) / of << s); }
    return out;
}
static inline NavPageInk nav_page_ink(uint16_t themeInk, uint16_t paper) {
    static const uint8_t tones[3][3] = {{20, 10, 2}, {23, 14, 5}, {26, 20, 13}}, soft[3] = {97, 79, 71}, half[3] = {185, 167, 156};   // the steps' way from white paper to the ink, of 256
    static const uint8_t keep[3] = {55, 50, 36};                                                                                    // least contrast, in tenths
    const bool darkInk = (themeInk & 31) + (themeInk >> 5 & 31) + (themeInk >> 10 & 31) < 48;
    const auto grey = [](int v) { return uint16_t(v | v << 5 | v << 10); };
    NavPageInk k = {};
    paper &= 0x7FFF;
    const unsigned light = nav_ink_light(paper);
    for (int p = 0; p < 3; ++p) {
        for (int c = 0; c < 3; ++c) k.step[p][c] = grey(darkInk ? tones[p][c] : 31 - tones[p][c]);
        const unsigned a = nav_ink_light(k.step[p][0]), b = nav_ink_light(k.step[p][2]);
        // An edge on the far side of the paper is a light rim round a dark letter: speckles.
        if ((darkInk ? a > light : a < light) || nav_ink_contrast(b, light) < keep[p]) k.own = true;
    }
    k.paper = grey(darkInk ? 31 : 0); k.line = grey(darkInk ? 26 : 8);
    if (!k.own) return k;
    for (int p = 0; p < 3; ++p) {
        const uint16_t was = k.step[p][2]; uint16_t ink = was;
        if (nav_ink_contrast(nav_ink_light(was), light) < keep[p])
            for (unsigned n = 1; n <= 16 && nav_ink_contrast(nav_ink_light(ink), light) < NAV_STATUS_CONTRAST; ++n) ink = nav_ink_toward(was, darkInk ? 0 : 31, n);
        k.step[p][0] = nav_page_mix(paper, ink, soft[p], 256); k.step[p][1] = nav_page_mix(paper, ink, half[p], 256); k.step[p][2] = ink;
    }
    k.paper = paper; k.line = nav_page_mix(paper, k.step[0][2], 5, 16);
    return k;
}
