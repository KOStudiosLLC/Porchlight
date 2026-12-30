/* sv_paint.h - the second engine's picture, painted by the first processor (interface 2.7, section 6e: that
 * engine's picture cannot be captured). Plain arithmetic on what it is given: no register, no address of its own,
 * so tools/paint_test runs exactly this code beside the emulator's own picture. */
#ifndef SV_PAINT_H
#define SV_PAINT_H
#include <stdint.h>
#include <stdbool.h>

/* The words that can only be written, by their halfword's offset in the engine's page (0x04001010-0x04001055):
 * word o is bit (o - 0x10) / 2 of a mask of 35 bits. */
#define SVP_BIT(o) (1ull << (((o) - 0x10u) / 2u))
#define SVP_WORDS  35u
#define SVP_ROW    272u                     /* a line being made: 256 dots and eight of margin on both sides */
typedef struct SvPaintWork {
    uint32_t stack[288];
    uint16_t band[6][SVP_ROW];              /* four lines (the fourth, when there is only one: that line below what is seen); two for a layer or sprites by themselves */
    uint16_t alt[256];                      /* the layers' palette as an effect or a mark wants it (the sprites': in the last line, which is free then) */
    uint32_t mask[24][4];                   /* which of the ordered sprites touch each eight lines */
    uint8_t order[128];
    uint16_t cut[258], map[36];             /* the pieces of a line between its windows' edges; a row of a map */
} SvPaintWork;
typedef struct SvPaint {
    uint32_t dispcnt;                       /* the words that can be read */
    uint16_t bgcnt[4], winin, winout, bldcnt, bldalpha;
    uint16_t hidden[SVP_WORDS];             /* the halfwords 0x10-0x54 as last written */
    const volatile uint8_t *bg, *obj;       /* 128 KiB each, as the engine sees them */
    uint16_t *bgExt, *objExt;               /* copies of the extended palettes: 32 KiB, 8 KiB (used only with their bit set) */
    uint16_t *pal;                          /* a copy of the 512 colours (layers, sprites). In all these copies the painter uses bit 15 */
    const uint16_t *oam;                    /* 128 entries */
    SvPaintWork *work;                      /* the line being made; its first word on an even address */
    const volatile uint8_t *fed;            /* the memory as layer fedBy sees it in these lines: a bitmap whose one row is sent anew for each line */
    uint32_t fedBy;                         /* 2 or 3; 0: none */
} SvPaint;

#define SVP_NOTHING 1u                      /* the screen is off or blank: nothing is painted */
#define SVP_MODE    2u                      /* a mode this engine does not have */
/* which of the words above the picture depends on; *why: 0 or SVP_* (then nothing is to be painted) */
uint64_t svPaintNeeds(const SvPaint *in, uint32_t *why);
/* lines [from, to) of the picture, 256 dots each with bit 15 set, without the engine's master brightness. A picture begins with line 0
 * and goes on from there without a gap; four lines a call are the quickest. The words may differ from call to call (a list for every line). */
void svPaintLines(const SvPaint *in, uint16_t *out, uint32_t from, uint32_t to);
#endif
