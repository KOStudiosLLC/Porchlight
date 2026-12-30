/* Host regression for no-read Home exits. An invalid descriptor must not
 * become a hit. It also must not cut short the next free-slot search. */
#include <assert.h>
#include <stdio.h>
#include "../retail/homesupervisor/source/sv_cache.h"

enum { N = 568, USED = 260, BLOCK = 16384 };
static uint32_t stop(uint32_t slot, uint32_t sector) {
    (void)slot; (void)sector;
    return SV_READ_STOP;
}
static void no_copy(uint32_t to, uint32_t from, uint32_t bytes) {
    (void)to; (void)from; (void)bytes;
    assert(0);
}
/* Same scan and tie rule as ce9 allocateCacheSlot. */
static unsigned pick(const int32_t *ages) {
    unsigned slot = 0;
    for (unsigned i = 0; i < N; i++) {
        if (ages[i] > ages[slot]) continue;
        slot = i;
        if (!ages[i]) break;
    }
    return slot;
}
int main(void) {
    uint32_t addr[N], desc[N], snapshot[N], copies, failed, skipped;
    int32_t age[N], before[N];
    for (unsigned i = 0; i < N; i++) {
        addr[i] = 0x0c400000u + i * BLOCK;
        before[i] = age[i] = i < USED ? (int32_t)(i + 1) : 0;
        snapshot[i] = desc[i] = i < USED ? (i + 1) * BLOCK : SV_SLOT_EMPTY;
        /* First four slots are supervisor scratch; eleven more lost to Home. */
        if (i < 4) snapshot[i] = SV_SLOT_EMPTY;
        if (i < 4 || (i >= USED - 11 && i < USED)) {
            desc[i] = SV_SLOT_EMPTY;
            age[i] = 0;
        }
    }
    assert(!svCacheRefill(desc, age, addr, N, BLOCK, snapshot, before,
                          no_copy, stop, &copies, &failed, &skipped));
    assert(!copies && !failed && skipped == 11);
    assert(pick(age) == USED - 11); /* negative control: prematurely reuses a hole */
    svCacheKeepOrder(age, before, N);
    for (unsigned i = 0; i < N; i++) {
        if (i < 4 || i >= USED - 11) assert(desc[i] == SV_SLOT_EMPTY);
        else assert(desc[i] == snapshot[i]);
    }
    for (int32_t t = USED + 1; t <= USED + 2 * N; t++) {
        unsigned slot = pick(before);
        assert(pick(age) == slot);
        assert(t > N || slot == (unsigned)(t - 1));
        age[slot] = before[slot] = t;
    }
    puts("15 holes invalid, 1136 allocations in order, negative control caught");
}
