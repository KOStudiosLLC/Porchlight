/* hud_look.h: how the pill looks at a moment, for both who draw it: hud.c over a running game, beadsound/pill9.c over the beads. */
#pragma once
static uint16_t mix(uint32_t fg, uint32_t bg, uint32_t alpha)     /* hudPillArt.h blend(), without the opaque bit */
{
    uint32_t out = 0;
    for (unsigned s = 0; s < 15u; s += 5u) {
        uint32_t v = ((fg >> s) & 31u) * alpha + ((bg >> s) & 31u) * (255u - alpha);
        v = (v + 1u + (v >> 8)) >> 8;
        out |= (v < 255u ? v : 255u) << s;
    }
    return (uint16_t)(out & 0x7FFFu);
}
/* So many rows of the track are full, and the one above them so far (0 to 254). fill: on the volume's scale. */
static inline uint32_t hudRows(int32_t fill, int *full)
{
    uint32_t part = (uint32_t)fill * HA_TRACK_H;                                /* / 31, in 256ths of a row */
    int rows = 0;
    while (part >= 31u * 256u) { part -= 31u * 256u; ++rows; }
    *full = rows;
    return part * 135301u >> 22;                                                /* / 31, exact below 31 x 256 */
}
static inline const uint32_t *hudRow(int y, int rows, uint32_t alpha)          /* the track's row y, from the top */
{
    const int up = HA_TRACK_H - 1 - y;
    return up < rows ? haFull[y] : up == rows && alpha ? haPart[y] : haEmpty[y];
}
#define COL(i) colour[(i) - 1]
static inline void hudColours(uint16_t *colour, const HudLook *is, uint32_t alpha, int stepAge, int dir)      /* colours 1 to 15 */
{
    const int ripple = stepAge <= 10 ? stepAge + 2 : 0;                         /* a wave every 4 frames, outward or inward */
    const int lit = !ripple ? 0 : dir >= 0 ? 1 + ((ripple - 1) >> 2) : 3 - ((ripple - 1) >> 2);
    COL(HA_BODY) = is->body; COL(HA_RIM) = is->rim; COL(HA_TROUGH) = is->trough; COL(HA_INK) = is->ink;
    COL(HA_FILL) = is->fill; COL(HA_FILLHI) = is->high;
    COL(HA_PART) = mix(is->fill, is->trough, alpha); COL(HA_PARTHI) = mix(is->high, is->trough, alpha);
    for (int w = 1; w <= 3; ++w) COL(HA_WAVE1 - 1 + w) = w == lit ? mix(is->fill, is->body, 255u - (uint32_t)(ripple - 1) * 16u) : is->body;
}
#undef COL
