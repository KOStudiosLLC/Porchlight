#ifndef PAUSE_HBLANK_DMA_H
#define PAUSE_HBLANK_DMA_H
#include <stdint.h>

/* ARM9 DMAxCNT_H, six halfwords apart. Only stop enabled HBlank channels:
 * their raster table normally gets re-armed by the game's frame handler,
 * which does not run in IGM. Never rewrite source, destination, or count-low.
 * Use halfword accesses so write-only address/count state stays intact. */
static inline unsigned pauseHblankDma(volatile uint16_t *control, uint16_t saved[4]) {
    unsigned mask = 0;
    for (unsigned i=0; i<4; ++i) {
        saved[i] = control[i*6];
        if ((saved[i] & 0xB800u) == 0x9000u) {
            mask |= 1u << i;
            control[i*6] = saved[i] & ~0x8000u;
        }
    }
    return mask;
}
static inline void restoreHblankDma(volatile uint16_t *control, const uint16_t saved[4], unsigned mask) {
    for (unsigned i=0; i<4; ++i) if (mask & (1u << i)) control[i*6] = saved[i];
}
#endif
