#ifndef HWSTANDIN_MEASURE_H
#define HWSTANDIN_MEASURE_H
/* The hardware stand-in's measurement of a layer's two scroll values: the
 * pattern's rule and the reading of a captured picture. Apart from the
 * program so that tools/hwstandin_measure_test.c can run the same lines on
 * the Mac over every pair of values. */
#include <stdint.h>

/* why a layer's measurement failed (0 = measured) */
enum { M_OK = 0, M_NO_CAPTURE = 1, M_NO_EDGE_X = 2, M_NO_EDGE_Y = 3, M_BAD_COLOUR = 4, M_BAD_KIND = 5, M_THIRD_DIFFERS = 6 };

/* The pattern: the map's 64x64 cells of 8x8 dots, each one flat colour. A cell
 * whose column + row is even carries its column (colours 1 to 64), an odd one
 * its row (65 to 128); palette entry n is the colour n, so a captured dot reads
 * as its cell's number. Side by side lie always one of each kind. */
static inline uint32_t hwMeasureCell(uint32_t cx, uint32_t cy) { return ((cx + cy) & 1u) ? 65u + cy : 1u + cx; }

/* `captured`: 128 dots a row from the screen's top left corner, at least nine
 * rows, as the capture stores them (bit 15 set, the colour below it). */
static inline uint32_t hwMeasureRead(const volatile uint16_t *captured, uint16_t *hofs, uint16_t *vofs, uint32_t *detail)
{
    const uint32_t a = captured[0] & 0x7FFFu;
    uint32_t x0 = 1, y0 = 1;
    while (x0 <= 8u && (captured[x0] & 0x7FFFu) == a) ++x0;
    while (y0 <= 8u && (captured[y0 * 128u] & 0x7FFFu) == a) ++y0;
    const uint32_t right = captured[x0] & 0x7FFFu, below = captured[y0 * 128u] & 0x7FFFu;
    *detail = a | right << 8 | below << 16 | x0 << 24 | y0 << 28;
    if (x0 > 8u) return M_NO_EDGE_X;
    if (y0 > 8u) return M_NO_EDGE_Y;
    if (a < 1u || a > 128u || right < 1u || right > 128u || below < 1u || below > 128u) return M_BAD_COLOUR;
    uint32_t cx, cy;
    if (a <= 64u) {                     /* this cell says its column; the one to the right its row (the same row) */
        if (right <= 64u || below <= 64u) return M_BAD_KIND;
        cx = a - 1u;
        cy = right - 65u;
        if (below - 65u != ((cy + 1u) & 63u)) return M_THIRD_DIFFERS;
    } else {                            /* this cell says its row; the one to the right the next column */
        if (right > 64u || below > 64u) return M_BAD_KIND;
        cy = a - 65u;
        cx = (right - 2u) & 63u;
        if (below - 1u != cx) return M_THIRD_DIFFERS;
    }
    *hofs = (uint16_t)((cx * 8u + ((8u - x0) & 7u)) & 511u);
    *vofs = (uint16_t)((cy * 8u + ((8u - y0) & 7u)) & 511u);
    return M_OK;
}
#endif
