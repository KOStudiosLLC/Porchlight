// The colours of a page of words, palettes 7, 8 and 9 (title, text, quiet): on the theme's paper, whatever it is (graphics/navPageInk.h).
// The old Details sets them while it is open (gameOverview.cpp); the manual does it itself where a page of wide tiles leads to it, which has
// colours of its own (gameCover.cpp).
#pragma once
#include "graphics/ThemeTextures.h"
#include "graphics/fontHandler.h"
#include "graphics/navPageInk.h"
static inline void pageInksOf(u16 *inks) {
    const NavPageInk page = nav_page_ink(BG_PALETTE[15], navSheetPaper());   // and from its paper
    for (int p = 0; p < 3; ++p) {
        inks[p * 4] = 0;
        for (int c = 0; c < 3; ++c) inks[p * 4 + 1 + c] = page.step[p][c];
    }
    // Titles in letters with an outline of their own: the letter is the ink, and the line round it lies on the other side of the paper.
    if (int in, out; themeLettersClosed(in, out)) {
        const u16 ink = page.step[0][2], line = nav_ink_toward(navSheetPaper(), nav_ink_light(ink) > nav_ink_light(navSheetPaper()) ? 0 : 31, 9);
        inks[6 - in - out] = nav_page_mix(line, ink, 1, 2); inks[in] = ink; inks[out] = line;
    }
}
