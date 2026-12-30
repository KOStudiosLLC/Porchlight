/*
 * say9.c - a few words to the player while a homebrew program is held. First processor, in a visit: interrupts are off and the whole program stands.
 * The words, and where they stand: tools/brewwords.py.
 *
 * The second unit shows them on the lower screen, dark on white as Home does: nothing but 32 sprites in four lines, whose dots lie in bank I, and
 * its background colour. The third and the fourth line have the same dots as the first and the second, the upper two bits of each: another palette
 * shows them. So the old contents to be kept are no more than two lines'. All that is changed for it can be read, and is put back as it was; what could not be read (scrolling, windows, mosaic, the
 * strength of a fade) has no say in such a picture and is left alone. The old contents wait where the page table comes later in the visit.
 */
#include <stdbool.h>
#include <stdint.h>
#include "home_brew.h"
#include "home_keeper.h"
#include "say9Words.h"

#define REG8(a)  (*(volatile uint8_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))
#define R_DISPCNT  0x04001000u
#define R_BLDCNT   0x04001050u
#define R_MBRIGHT  0x0400106Cu
#define R_VCOUNT   0x04000006u
#define R_KEYS     0x04000130u
#define R_VRAM_D   0x04000243u
#define R_VRAM_I   0x04000249u
#define R_POWCNT1  0x04000304u
#define PAPER      0x05000400u
#define INKS       0x05000600u          /* the first two sprite palettes: 1 to 15 */
#define OAM        0x07000400u
#define DOTS       0x068A0000u          /* bank I, to be written; the sprites see it from their first tile on */
#define LINE       16u                  /* rows of a line, and its sprites are 32 columns wide: eight of them */
#define SPRITES    32u
#define DOT_BYTES  (SPRITES / 2u * 256u)
#define STEPS      6u                   /* pictures in which the words come and go */
#define STAYS(rows) ((rows) >> 16 ? 480u : 300u)       /* and so many they stay without a key, more than two lines longer; one that is down then is waited for, but not for ever */

typedef struct Kept {
    uint32_t dots[DOT_BYTES / 4u];
    uint16_t first[128], second[SPRITES], third[SPRITES];       /* of the sprites */
    uint16_t paper, ink[2][15], bldcnt, bright, power;
    uint32_t dispcnt;
} Kept;
_Static_assert(sizeof(Kept) <= 2u * KPR_MAX_PAGES, "it lies in the page table's place");
#define K ((Kept *)KPR_PAGES)

static void poll(void) { ((void (*)(void))((const volatile KprHeader *)KPR_A9_BASE)->poll)(); }
static void blank(void)                 /* the next one's start */
{
    while (REG16(R_VCOUNT) >= 192u) poll();
    while (REG16(R_VCOUNT) < 192u) poll();
}
static void ink(uint32_t step)
{
    for (uint32_t i = 1; i <= 15u; ++i) for (uint32_t p = 0; p < 2u; ++p)          /* (the other line's dots: as the paper) */
        REG16(INKS + 32u * p + 2u * i) = (uint16_t)((31u - 25u * (i >> 2u * p & 3u) * step / (3u * STEPS)) * 0x0421u);
}
/* The lines' dots, each sprite's in eight tiles. Returns in which rows the lines stand, a byte each */
static uint32_t words(const uint8_t *w)
{
    uint32_t rows = 0;
    for (uint32_t line = 0; *w != 255u; ++line, ++w) {
        uint32_t x = *w++;
        rows |= (uint32_t)*w++ << 8u * line;
        for (; *w != 255u; ++w) {
            const uint32_t g = sayGlyph[*w], wide = g >> 12 & 15u, high = g >> 16 & 15u;
            const uint8_t *const dots = sayDots + (g & 4095u);
            for (uint32_t r = 0, i = 0; r < high; ++r) {
                const uint32_t y = (g >> 20 & 15u) + r;
                poll();
                for (uint32_t c = 0; c < wide; ++c, ++i) {
                    const uint32_t px = x + (g >> 24 & 15u) + c;
                    const uint32_t at = DOTS + ((line & 1u) * 8u + (px >> 5)) * 256u + ((y >> 3) * 4u + (px >> 3 & 3u)) * 32u + (y & 7u) * 4u + (px >> 2 & 1u) * 2u;
                    REG16(at) |= (uint16_t)((dots[i >> 2] >> (i & 3u) * 2u & 3u) << ((px & 3u) * 4u + (line & 2u)));
                }
            }
            x += g >> 28;
        }
    }
    return rows;
}

void brewSay(uint32_t what)
{
    /* the empty picture first, so that nobody sees the rest */
    blank();
    K->power = REG16(R_POWCNT1);
    REG16(R_POWCNT1) = K->power | 0x8200u;          /* (first: the words are the second unit's. The program may have it off, and then it takes nothing) */
    K->dispcnt = REG32(R_DISPCNT);
    K->bldcnt = REG16(R_BLDCNT);
    K->bright = REG16(R_MBRIGHT);
    K->paper = REG16(PAPER);
    REG32(R_DISPCNT) = 0x00010000u;
    REG16(PAPER) = 0x7FFFu;
    REG16(R_BLDCNT) = 0;
    REG16(R_MBRIGHT) = 0;

    /* bank D would lie over the same tiles if it is for these sprites; anybody else's it stays */
    const uint32_t d = REG8(R_VRAM_D), bankI = REG8(R_VRAM_I);
    const bool over = (d & 0x87u) == 0x84u;
    if (over) REG8(R_VRAM_D) = 0;
    REG8(R_VRAM_I) = 0x80u;
    for (uint32_t i = 0; i < DOT_BYTES / 4u; ++i) {
        K->dots[i] = REG32(DOTS + 4u * i);
        REG32(DOTS + 4u * i) = 0;
        if (!(i & 63u)) poll();
    }
    const uint32_t rows = words(what == BREW_SAY_CARD ? say1 : what == BREW_SAY_SAVE ? say2 : what == BREW_SAY_AGAIN ? say3 : say4);
    REG8(R_VRAM_I) = 0x82u;
    for (uint32_t i = 0; i < 15u; ++i) for (uint32_t p = 0; p < 2u; ++p) K->ink[p][i] = REG16(INKS + 32u * p + 2u + 2u * i);
    for (uint32_t i = 0; i < 128u; ++i) {
        if (!(i & 31u)) poll();
        K->first[i] = REG16(OAM + 8u * i);
        if (i < SPRITES) {
            K->second[i] = REG16(OAM + 8u * i + 2u);
            K->third[i] = REG16(OAM + 8u * i + 4u);
            REG16(OAM + 8u * i + 2u) = (uint16_t)(0x8000u | (i & 7u) * 32u);
            REG16(OAM + 8u * i + 4u) = (uint16_t)((i >> 4) << 12 | (i & 15u) * 8u);
        }
        REG16(OAM + 8u * i) = (uint16_t)(i < SPRITES && (rows >> (i & 24u)) & 255u ? 0x4000u | ((rows >> (i & 24u)) & 255u) : 0x0200u);
    }

    ink(0);
    blank();
    REG32(R_DISPCNT) = 0x00011010u;
    for (uint32_t s = 1; s <= STEPS; ++s) { blank(); ink(s); }
    /* keys that are down already do not count before they were let go */
    uint32_t old = ~0u, fresh = 0;
    for (uint32_t n = 0; n < (fresh ? 2u * STAYS(rows) : STAYS(rows)); ++n) {
        blank();
        const uint32_t held = ~(uint32_t)REG16(R_KEYS) & 0x3FFu;
        if (fresh && !(held & fresh)) break;
        old &= held;
        if (!fresh) fresh = held & ~old;
    }
    for (uint32_t s = STEPS; s--;) { blank(); ink(s); }

    blank();
    REG32(R_DISPCNT) = 0x00010000u;
    REG8(R_VRAM_I) = 0x80u;
    for (uint32_t i = 0; i < DOT_BYTES / 4u; ++i) {
        REG32(DOTS + 4u * i) = K->dots[i];
        if (!(i & 63u)) poll();
    }
    REG8(R_VRAM_I) = (uint8_t)bankI;
    if (over) REG8(R_VRAM_D) = (uint8_t)d;
    for (uint32_t i = 0; i < 128u; ++i) {
        if (!(i & 31u)) poll();
        REG16(OAM + 8u * i) = K->first[i];
        if (i < SPRITES) {
            REG16(OAM + 8u * i + 2u) = K->second[i];
            REG16(OAM + 8u * i + 4u) = K->third[i];
        }
    }
    for (uint32_t i = 0; i < 15u; ++i) for (uint32_t p = 0; p < 2u; ++p) REG16(INKS + 32u * p + 2u + 2u * i) = K->ink[p][i];
    blank();
    REG16(PAPER) = K->paper;
    REG16(R_BLDCNT) = K->bldcnt;
    REG16(R_MBRIGHT) = K->bright;
    REG32(R_DISPCNT) = K->dispcnt;
    REG16(R_POWCNT1) = K->power;                    /* (last, as above) */
}
