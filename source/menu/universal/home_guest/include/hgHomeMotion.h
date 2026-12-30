// One published progress value for the established D1 SNAP card and lower
// menu. No time step is committed until both physical screens accept it.
#pragma once
#include "common/homeCard.h"
#include <string.h>

typedef struct HgHomeMotion {
    int progress, prepared;
    unsigned published;
    int returning, active;
} HgHomeMotion;

static inline void hgHomeMotionBegin(HgHomeMotion *m) {
    *m = (HgHomeMotion){0, 0, 0, 0, 1};
}
static inline void hgHomeMotionReturn(HgHomeMotion *m) {
    m->returning = 1;
    m->active = 1; // even progress 0 must publish the exact return endpoint
}
static inline int hgHomeMotionPrepare(HgHomeMotion *m) {
    m->prepared = mo_snap_toward(m->progress, m->returning ? 0 : MO_Q);
    m->published = 0;
    return m->prepared;
}
static inline int hgHomeMotionShown(HgHomeMotion *m, unsigned screen) {
    m->published |= 1u << screen;
    if (m->published != 3u) return 0;
    m->progress = m->prepared;
    m->active = m->progress != (m->returning ? 0 : MO_Q);
    return 1;
}

// Save the last eight complete rows once. The lower frame can then ride
// either direction in place without losing the rows cropped at the bottom.
// This is pixel-identical to hc_lower_compose, with a 4KiB tail instead of a
// second 96KiB lower-screen copy. oldDy tracks the currently composed pose.
static inline void hgHomeLowerMove(uint16_t *frame, const uint16_t *tail,
                                  int *oldDy, int p, uint16_t fill) {
    const int dy = mo_riding(MO_HOME_SNAP_LOWER, p);
    if (dy > *oldDy) {
        memmove(frame + dy * HC_W, frame + *oldDy * HC_W,
                (HC_H - dy) * HC_W * sizeof(uint16_t));
    } else if (dy < *oldDy) {
        memmove(frame + dy * HC_W, frame + *oldDy * HC_W,
                (HC_H - *oldDy) * HC_W * sizeof(uint16_t));
        for (int y = HC_H - *oldDy + dy; y < HC_H; ++y)
            memcpy(frame + y * HC_W, tail + (y - dy - (HC_H - MO_HOME_SNAP_LOWER)) * HC_W,
                   HC_W * sizeof(uint16_t));
    }
    for (int y = 0; y < dy; ++y)
        for (int x = 0; x < HC_W; ++x) frame[y * HC_W + x] = fill;
    *oldDy = dy;
}
