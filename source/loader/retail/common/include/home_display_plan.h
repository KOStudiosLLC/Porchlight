/* home_display_plan.h */
#ifndef HOME_DISPLAY_PLAN_H
#define HOME_DISPLAY_PLAN_H
#include <stdint.h>
#include <stdbool.h>

typedef struct { uint8_t bank[9]; uint32_t dma[4]; uint32_t capture; uint16_t power; } hdp_snapshot;
typedef struct { int mainBank; uint16_t oam[128][4]; } hdp_plan_t;

static inline bool hdp_d_valid(const hdp_snapshot *s) {
    uint8_t b = s->bank[3];
    if (b & 0x80) {
        if ((b & 0x07) != 0 && (b & 0x07) != 1 && (b & 0x07) != 4) return false;
    }
    return true;
}

static inline bool hdp_plan(const hdp_snapshot *s, hdp_plan_t *p) {
    if (!s || !p) return false;
    for (int i = 0; i < 4; i++) if (s->dma[i] & 0x80000000u) return false;
    if (s->capture & 0x80000000u) return false;
    if (((s->power >> 1) & 1) == 0 || ((s->power >> 9) & 1) == 0) return false;
    if (!hdp_d_valid(s)) return false;
    int mainBank = -1;
    for (int i = 0; i < 3; i++) {
        uint8_t b = s->bank[i];
        if (!(b & 0x80)) { mainBank = i; break; }
        uint8_t m = b & 0x07;
        if (i < 2 ? (m <= 2) : (m == 0 || m == 1 || m == 4)) { mainBank = i; break; }
    }
    if (mainBank < 0) return false;
    p->mainBank = mainBank;
    for (int e = 0; e < 128; e++) for (int w = 0; w < 4; w++) p->oam[e][w] = 0;
    for (int i = 0; i < 128; i++) p->oam[i][0] = 0x0200;
    for (int row = 0; row < 3; row++) for (int col = 0; col < 4; col++) {
        int i = row * 4 + col, x = col * 64, y = row * 64;
        p->oam[i][0] = (uint16_t)(y | 0x0c00);
        p->oam[i][1] = (uint16_t)(x | 0xc000);
        p->oam[i][2] = (uint16_t)(0xf000 | ((y / 8) * 32 + (x / 8)));
        p->oam[i][3] = 0;
    }
    return true;
}
#endif
