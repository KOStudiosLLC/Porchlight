/* Host test of the hardware stand-in's measurement (retail/homeguest/hwstandin/source/hwstandin_measure.h):
 * for EVERY pair of scroll values (512 x 512) the picture a text layer of 512x512 dots shows at the screen's
 * top left corner is made from the pattern's rule, and the reading must give that pair back. Then planted
 * faults: a wrong colour, a flat picture, a pattern off by one cell in one place must each be refused.
 *   cc -O2 -Wall -Wextra -Werror -o /tmp/t tools/hwstandin_measure_test.c && /tmp/t                          */
#include <stdio.h>
#include <string.h>
#include "../retail/homeguest/hwstandin/source/hwstandin_measure.h"

static uint16_t shot[128 * 16];
static void show(unsigned hofs, unsigned vofs)
{
    for (unsigned y = 0; y < 16; ++y)
        for (unsigned x = 0; x < 128; ++x)
            shot[y * 128 + x] = (uint16_t)(0x8000u | hwMeasureCell(((x + hofs) & 511u) >> 3, ((y + vofs) & 511u) >> 3));
}

int main(void)
{
    unsigned long wrong = 0, refused = 0;
    for (unsigned v = 0; v < 512; ++v)
        for (unsigned h = 0; h < 512; ++h) {
            uint16_t gh = 0xFFFF, gv = 0xFFFF; uint32_t d = 0;
            show(h, v);
            const uint32_t why = hwMeasureRead(shot, &gh, &gv, &d);
            if (why) ++refused; else if (gh != h || gv != v) ++wrong;
        }
    printf("all 262,144 pairs: %lu read wrongly, %lu refused\n", wrong, refused);
    unsigned caught = 0, planted = 0;
    uint16_t gh, gv; uint32_t d;
    /* 1: a flat picture (the layer not shown) */
    for (unsigned i = 0; i < 128 * 16; ++i) shot[i] = 0x8000; ++planted; caught += hwMeasureRead(shot, &gh, &gv, &d) != M_OK;
    /* 2: a colour outside the pattern in the corner cell */
    show(37, 400); for (unsigned y = 0; y < 8; ++y) for (unsigned x = 0; x < 3; ++x) shot[y * 128 + x] = 0x8000 | 200; ++planted; caught += hwMeasureRead(shot, &gh, &gv, &d) != M_OK;
    /* 3: the cell to the right of the same kind as the corner cell */
    show(0, 0); for (unsigned y = 0; y < 8; ++y) for (unsigned x = 8; x < 16; ++x) shot[y * 128 + x] = 0x8000 | 3; ++planted; caught += hwMeasureRead(shot, &gh, &gv, &d) != M_OK;
    /* 4: the cell below says another row than the cell to the right implies */
    show(0, 0); for (unsigned y = 8; y < 16; ++y) for (unsigned x = 0; x < 8; ++x) shot[y * 128 + x] = 0x8000 | (65 + 5); ++planted; caught += hwMeasureRead(shot, &gh, &gv, &d) != M_OK;
    /* 5: no edge within eight dots along the row */
    show(0, 0); for (unsigned x = 0; x < 128; ++x) shot[x] = shot[0]; ++planted; caught += hwMeasureRead(shot, &gh, &gv, &d) != M_OK;
    printf("planted faults refused: %u of %u\n", caught, planted);
    const int ok = !wrong && !refused && caught == planted;
    printf("hwstandin_measure_test: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
