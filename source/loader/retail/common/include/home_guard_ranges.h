/* home_guard_ranges.h -- the address ranges the resident guard scan must cover.
 *
 * Split out so it can be tested directly against the original per-word skip
 * algorithm. The scan is the arena integrity check: it must cover exactly the
 * same words as before, no more and no fewer. Only the cost of deciding which
 * words those are has changed. */
#ifndef HOME_GUARD_RANGES_H
#define HOME_GUARD_RANGES_H
#include <stdint.h>

/* At most five gaps can exist: pack, BSS, frames, stack and the tail. The
 * caller sizes its array to this, and the host oracle asserts the count. */
#define HOME_GUARD_MAX_RANGES 6u

/* packSkipEnd is HOME_PACK_BASE when no pack is loaded, else the end of the
 * loaded pack bytes. Returns the number of [start, end) ranges written.
 * The skipped regions are known and already in ascending address order, so the
 * gaps are emitted straight through: no skip table and no search. */
__attribute__((noinline)) static unsigned homeGuardRanges(uint32_t packSkipEnd, uint32_t (*range)[2]) {
    unsigned n = 0;
    uint32_t at = HOME_RESIDENT_GUARDS;
#define HOME_GUARD_EMIT(stop, resume) do { \
        if ((stop) > at && n < HOME_GUARD_MAX_RANGES) { range[n][0] = at; range[n][1] = (stop); ++n; } \
        if ((resume) > at) at = (resume); \
    } while (0)
#ifdef HOME_THEMED
    if (packSkipEnd > HOME_PACK_BASE) HOME_GUARD_EMIT(HOME_PACK_BASE, packSkipEnd);
    HOME_GUARD_EMIT(HOME_RESIDENT_BSS_BASE, HOME_RESIDENT_BSS_BASE + HOME_RESIDENT_BSS_BYTES);
#else
    (void)packSkipEnd;
#endif
#ifdef HOME_DISPLAY_PROOF
    HOME_GUARD_EMIT(HOME_DISPLAY_FRAMES_BASE, HOME_DISPLAY_OWNED_END);
#endif
    HOME_GUARD_EMIT(HOME_RESIDENT_STACK_BOTTOM, HOME_RESIDENT_STACK_TOP);
    HOME_GUARD_EMIT(HOME_RESIDENT_BASE + HOME_RESIDENT_SIZE, HOME_RESIDENT_BASE + HOME_RESIDENT_SIZE);
#undef HOME_GUARD_EMIT
    return n;
}
#endif
