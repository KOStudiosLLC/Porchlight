/* motion_model.h - the shared motion model for the menu and Home.
 *
 * One header, plain C99, so the resident Home payload (C, gnu11) and the menu
 * (C++) compile the same file. Integer and deterministic: the same numbers on
 * the host oracle, in the emulator and on the console.
 *
 *   mo_stroke_step  follow() in Q12 progress, with a share and a minimum whole
 *                   step as parameters (and an optional aim past where it stops)
 *   mo_riding       a channel that rides a stroke down to 0
 * Home quick suspend and quick resume, D1 SNAP (chosen 2026-09-22):
 *   mo_snap_toward  one frame of the stroke, either way; interruption-continuous
 *   MO_HOME_SNAP    the stroke from full screen to the resting card, as data
 * Design, clips and tests: ds/suspend-home-20260915/transition-pacing-20260922/;
 * host test: tools/motion_model_test.c (C and C++).
 */
#ifndef MOTION_MODEL_H
#define MOTION_MODEL_H
#include <stdint.h>

#if defined(__GNUC__)
#define MO_UNUSED __attribute__((unused))
#else
#define MO_UNUSED
#endif

#define MO_Q 4096   /* Q12: 0 = where a stroke starts, 4096 = where it ends */

/* One frame of a stroke: move num/den of what is left to `aim` (rounded up),
 * never less than `min_step`, never past `stop`. aim == stop is follow() in Q12. */
static inline int mo_stroke_step(int p, int num, int den, int min_step, int aim, int stop) {
    int step = ((aim - p) * num + den - 1) / den;
    if (step < min_step) step = min_step;
    p += step;
    return p > stop ? stop : p;
}

/* v at p = 0, 0 at p = MO_Q, rounded to nearest: a channel riding a stroke. */
static inline int mo_riding(int v, int p) { return (v * (MO_Q - p) + MO_Q / 2) >> 12; }

/* ---- Home quick suspend / quick resume: D1 SNAP --------------------------------
 * One stroke, both screens on it, dead stop. Each frame the card covers 45% of
 * what is left (rounded up), never less than 1 px of card edge (64 in Q12 over
 * 64 px of edge travel), and stops exactly on its target. The same law runs the
 * other way on resume, from wherever the card is: B during the shrink turns it
 * round on the next frame, position continuous.
 * Card pose from progress p (0 full screen, MO_Q the resting card):
 *   scale_q16 = 65536 - 8 * p    exactly 1.0 .. exactly 0.5
 *   y_q16     = -128 * p         0 .. 8 px up (resting centre (128, 88))
 *   x = 0, no rotation (the whole-pixel card layout, cmGrid, has none).
 * Written as (8 << 16) * p >> 12, y overflows int32 at p = MO_Q. */
#define MO_HOME_SNAP_NUM   9
#define MO_HOME_SNAP_DEN   20
#define MO_HOME_SNAP_MIN   64
#define MO_HOME_SNAP_LOWER 8      /* px: Home's lower picture rides up from here, mo_riding */

static inline int32_t mo_home_scale_q16(int p) { return 65536 - 8 * p; }

/* One D1 frame from p toward target (0 or MO_Q). */
static inline int mo_snap_toward(int p, int target) {
    if (target >= p)
        return mo_stroke_step(p, MO_HOME_SNAP_NUM, MO_HOME_SNAP_DEN, MO_HOME_SNAP_MIN, target, target);
    return target + (MO_Q - mo_stroke_step(MO_Q - (p - target), MO_HOME_SNAP_NUM, MO_HOME_SNAP_DEN,
                                          MO_HOME_SNAP_MIN, MO_Q, MO_Q));
}

/* The stroke from full screen to rest; the resume is MO_Q minus it. The card
 * edge moves 28.8, 15.8, 8.7, 4.8, 2.6, 1.5, 1.0, 0.8 px. */
static const uint16_t MO_HOME_SNAP[8] MO_UNUSED = {1844, 2858, 3416, 3722, 3891, 3984, 4048, 4096};

#endif
