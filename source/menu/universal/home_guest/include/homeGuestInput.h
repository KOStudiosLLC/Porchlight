/* Home resume signals. B ownership remains in the menu's existing arbiter. */
#ifndef HOME_GUEST_INPUT_H
#define HOME_GUEST_INPUT_H
#include "homeGuestAbi.h"
typedef struct HomeGuestInput { uint32_t powerTaps; uint16_t homeArmed; } HomeGuestInput;
static inline unsigned hgaPowerAction(unsigned cause) {
    /* A simultaneous hold and tap must power off, never resume first. */
    return (cause & 2u) ? 2u : ((cause & 1u) ? 1u : 0u);
}
static inline unsigned hgaPowerHeld(uint32_t taps, uint16_t frame, uint16_t tapFrame) {
    return taps && (uint16_t)(frame - tapFrame) < 3u;
}
static inline unsigned hgaHomeResume(HomeGuestInput *state, const HomeGuestKeys *keys) {
    const unsigned power = keys->powerTaps != state->powerTaps;
    state->powerTaps = keys->powerTaps;
    const uint16_t mask = keys->homeKeys & 0x0FFFu; /* real pad keys only */
    unsigned home = 0;
    if (mask && !(keys->held & mask)) state->homeArmed = 1;
    else if (mask && (keys->held & mask) == mask && state->homeArmed) {
        home = 1; state->homeArmed = 0;
    }
    return power || home;
}
/* How many volume-button presses were at an end (modulo 16, the menu's own count). Ask it at every vertical blank, new
 * sample or not, and set begun to 0 when a visit begins (never the count: a jump of it is a press).
 * As the menu's ARM7 does it: a press that moved neither level since the press before; the levels of the last PRESS
 * count, not of the last sample. A press is told the moment it happens, the levels only every 8 frames: a sample counts
 * for a press only HGA_LEVEL_WAIT looks after it (else the sample may be older than it, or than the level: the chip may
 * tell the press before it has moved it), and not if the clock is in it (such a one may have no new levels): the press
 * then waits for the next. A visit's first two samples only set the start: the chip may still hold a press from the game. */
#define HGA_LEVEL_WAIT 6u
typedef struct HomeGuestVolume { uint32_t seq, clocks, seen, presses; uint8_t begun, volume, brightness, ends, looks; } HomeGuestVolume;
static inline unsigned hgaVolumeEnds(HomeGuestVolume *v, const HomeGuestStatus *st) {
    const uint32_t clocks = st->rtcSamples + st->rtcSkipped;
    const unsigned fresh = st->seq != v->seq, clock = clocks != v->clocks;
    if (st->volumePresses != v->seen) v->looks = 0; else if (v->looks < HGA_LEVEL_WAIT) v->looks++;
    const unsigned known = v->looks >= HGA_LEVEL_WAIT;
    v->seq = st->seq; v->clocks = clocks; v->seen = st->volumePresses;
    if (v->begun < 2u || (fresh && !clock && known && st->volumePresses != v->presses)) {
        if (v->begun < 2u) v->begun = (uint8_t)(v->begun + fresh);
        else if (st->volume == v->volume && st->brightness == v->brightness) v->ends = (uint8_t)((v->ends + 1u) & 15u);
        v->volume = st->volume; v->brightness = st->brightness; v->presses = st->volumePresses;
    }
    return v->ends;
}
#endif
