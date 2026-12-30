/*
 * sv_cache.h - the card cache at a Home entry (ABI 2.2), as plain arithmetic
 * over ce9's tables and a copy callback, so tools/window_map_test.c runs this
 * code on the host (with negative controls).
 *
 * ce9's cache: slot i holds ROM sector desc[i] (0xFFFFFFFF: none) at address
 * addr[i] (the 0x0C alias ce9 reads through), last used at cnt[i] (ce9's
 * access counter; the LRU picks the lowest, 0 first). Before the guest can
 * write the slots of its window, the hottest card data among them moves into
 * the coldest slots outside every slot the session writes (empty ones first),
 * the data with it, so the game keeps what it read last; then every slot the
 * session writes is emptied. A move never makes the cache worse: it happens
 * only when the destination is empty or colder than what moves in.
 */
#ifndef SV_CACHE_H
#define SV_CACHE_H

#include <stdbool.h>
#include <stdint.h>

/* EVAC stop reasons (HsvState.evacStop) */
#define SV_EVAC_DONE            0u
#define SV_EVAC_NOTHING_COLDER  1u
#define SV_EVAC_COUNT           2u
#define SV_EVAC_TIME            3u

#define SV_SLOT_EMPTY 0xFFFFFFFFu
#define SV_ALIAS_02(a) ((a) - 0x0A000000u)       /* 0x0C mirror -> 0x02 alias */

typedef bool (*SvSlotPred)(const void *ctx, uint32_t addr, uint32_t block);   /* addr: 0x02 alias */
typedef bool (*SvInTime)(void);
typedef void (*SvCopy)(uint32_t dst, uint32_t src, uint32_t bytes);           /* 0x0C alias addresses */

/* Move up to `max` of the hottest valid slots `movable` says into the coldest
 * slots `writable` does not cover, while `inTime` holds. */
static inline uint32_t svCacheMove(uint32_t *desc, int32_t *cnt, const uint32_t *addr, uint32_t n, uint32_t block,
                                   SvSlotPred movable, SvSlotPred writable, const void *ctx, uint32_t max,
                                   SvInTime inTime, SvCopy copy, uint32_t *stop)
{
    uint32_t moved = 0;
    *stop = SV_EVAC_DONE;
    for (;;) {
        if (moved == max) { *stop = SV_EVAC_COUNT; break; }
        if (!inTime()) { *stop = SV_EVAC_TIME; break; }
        int hot = -1, cold = -1;
        for (uint32_t i = 0; i < n; ++i) {
            if (desc[i] == SV_SLOT_EMPTY) continue;
            if (!movable(ctx, SV_ALIAS_02(addr[i]), block)) continue;
            if (hot < 0 || cnt[i] > cnt[hot]) hot = (int)i;
        }
        if (hot < 0) break;                                     /* nothing left to move */
        for (uint32_t i = 0; i < n; ++i) {
            if (writable(ctx, SV_ALIAS_02(addr[i]), block)) continue;
            if (desc[i] == SV_SLOT_EMPTY) { cold = (int)i; break; }   /* an empty slot: the best */
            if (cold < 0 || cnt[i] < cnt[cold]) cold = (int)i;
        }
        if (cold < 0 || (desc[cold] != SV_SLOT_EMPTY && cnt[cold] >= cnt[hot])) { *stop = SV_EVAC_NOTHING_COLDER; break; }
        copy(addr[cold], addr[hot], block);
        desc[cold] = desc[hot];
        cnt[cold] = cnt[hot];
        desc[hot] = SV_SLOT_EMPTY;
        cnt[hot] = 0;
        moved++;
    }
    return moved;
}

/* Empty every slot `writable` covers; returns how many held card data. */
static inline uint32_t svCacheEmpty(uint32_t *desc, int32_t *cnt, const uint32_t *addr, uint32_t n, uint32_t block,
                                    SvSlotPred writable, const void *ctx)
{
    uint32_t emptied = 0;
    for (uint32_t i = 0; i < n; ++i) {
        if (!writable(ctx, SV_ALIAS_02(addr[i]), block)) continue;
        if (desc[i] != SV_SLOT_EMPTY) emptied++;
        desc[i] = SV_SLOT_EMPTY;
        cnt[i] = 0;
    }
    return emptied;
}

/* After the guest (the card cache given back as it was at entry): every slot
 * back to the card data it held when the session began, ce9's tables exactly
 * as snapshotted then (desc0/cnt0, before svCacheMove). A block that moved is
 * copied back from where it went; one that is nowhere in the cache any more is
 * read again from the card (read(slot, sector): the caller fills that slot's
 * bytes, or a temporary for a slot it still uses and copies later). Empty
 * slots stay empty. Returns the reads; *copies counts the copies. Order: every
 * copy first (it only takes data that is still where it moved to), then the
 * reads (they overwrite slots whose data has been copied out), then the
 * tables. */
typedef void (*SvRead)(uint32_t slot, uint32_t sector);

static inline uint32_t svCacheRestore(uint32_t *desc, int32_t *cnt, const uint32_t *addr, uint32_t n, uint32_t block,
                                      const uint32_t *desc0, const int32_t *cnt0, SvCopy copy, SvRead read,
                                      uint32_t *copies)
{
    uint32_t c = 0, r = 0;
    for (uint32_t i = 0; i < n; ++i) {
        if (desc0[i] == SV_SLOT_EMPTY || desc[i] == desc0[i]) continue;
        for (uint32_t j = 0; j < n; ++j) {
            if (j == i || desc[j] != desc0[i]) continue;
            copy(addr[i], addr[j], block);
            desc[i] = desc0[i];
            c++;
            break;
        }
    }
    for (uint32_t i = 0; i < n; ++i) {
        if (desc0[i] == SV_SLOT_EMPTY || desc[i] == desc0[i]) continue;
        read(i, desc0[i]);
        desc[i] = desc0[i];
        r++;
    }
    for (uint32_t i = 0; i < n; ++i) {
        desc[i] = desc0[i];
        cnt[i] = cnt0[i];
    }
    if (copies) *copies = c;
    return r;
}

/* The refill after the guest (sv_main.c cacheRefill): svCacheRestore's result,
 * built so that it can stop part way and never leaves a descriptor naming data
 * its slot does not hold.
 *   1. copies: data that moved out of the window at entry goes back to its own
 *      slot from wherever it still is (before any read overwrites it there);
 *   2. reads, the hottest first (cnt0 descending, equal counters by slot): each
 *      may fail (SV_READ_FAILED: that slot stays empty) or stop the refill
 *      (SV_READ_STOP: that slot and every one not read yet stay empty);
 *   3. the tables: every slot that holds its entry data again gets its entry
 *      descriptor and counter back; every other slot that held card data at
 *      entry is empty (0xFFFFFFFF, counter 0: reused first); a slot empty at
 *      entry is empty with its entry counter.
 * With every read made, the result is svCacheRestore's: the tables exactly as
 * at entry, every slot's bytes its block. Returns the reads made; *copies,
 * *failed and *skipped (left empty by a stop, the stopping read included). */
#define SV_READ_OK      0u
#define SV_READ_FAILED  1u
#define SV_READ_STOP    2u
#define SV_SLOT_TRIED   0xFFFFFFFEu     /* during step 2 only: never a sector (sectors are block multiples) */
typedef uint32_t (*SvReadTry)(uint32_t slot, uint32_t sector);

static inline uint32_t svCacheRefill(uint32_t *desc, int32_t *cnt, const uint32_t *addr, uint32_t n, uint32_t block,
                                     const uint32_t *desc0, const int32_t *cnt0, SvCopy copy, SvReadTry read,
                                     uint32_t *copies, uint32_t *failed, uint32_t *skipped)
{
    uint32_t c = 0, r = 0, f = 0, s = 0;
    /* From the sources: a slot that holds card data other than its own entry data took it in at entry (a
     * handful at most), and only for those is the table searched for the slot the data belongs to. Searching
     * from every slot that lacks its data instead cost a full pass for each of the window's 300 slots: 156
     * lines before the resume with a full cache. */
    for (uint32_t j = 0; j < n; ++j) {
        if (desc[j] == SV_SLOT_EMPTY || desc[j] == desc0[j]) continue;
        for (uint32_t i = 0; i < n; ++i) {
            if (i == j || desc0[i] != desc[j] || desc[i] == desc0[i]) continue;
            copy(addr[i], addr[j], block);
            desc[i] = desc0[i];
            c++;
            break;
        }
    }
    for (;;) {
        int hot = -1;
        for (uint32_t i = 0; i < n; ++i) {
            if (desc0[i] == SV_SLOT_EMPTY || desc[i] == desc0[i] || desc[i] == SV_SLOT_TRIED) continue;
            if (hot < 0 || cnt0[i] > cnt0[hot]) hot = (int)i;
        }
        if (hot < 0) break;
        desc[hot] = SV_SLOT_EMPTY;                   /* its bytes are about to change */
        const uint32_t why = read((uint32_t)hot, desc0[hot]);
        if (why == SV_READ_OK) {
            desc[hot] = desc0[hot];
            r++;
            continue;
        }
        desc[hot] = SV_SLOT_TRIED;
        if (why == SV_READ_STOP) {
            /* that slot and every one not read yet stay empty: one pass over the rest, not one search for
             * each (with no reads allowed at all that was 300 searches of the table before the resume) */
            s++;
            for (uint32_t i = 0; i < n; ++i) {
                if (desc0[i] == SV_SLOT_EMPTY || desc[i] == desc0[i] || desc[i] == SV_SLOT_TRIED) continue;
                desc[i] = SV_SLOT_TRIED;
                s++;
            }
            break;
        }
        f++;
    }
    for (uint32_t i = 0; i < n; ++i) {
        if (desc0[i] == SV_SLOT_EMPTY) {
            desc[i] = SV_SLOT_EMPTY;
            cnt[i] = cnt0[i];
        } else if (desc[i] == desc0[i]) {
            cnt[i] = cnt0[i];
        } else {
            desc[i] = SV_SLOT_EMPTY;
            cnt[i] = 0;
        }
    }
    if (copies) *copies = c;
    if (failed) *failed = f;
    if (skipped) *skipped = s;
    return r;
}

/* ce9's never-filled slots: the loader clears ce9's tables, so a slot ce9
 * has never filled holds descriptor 0 (which reads as ROM offset 0) and
 * counter 0. A lookup finds only the lowest slot holding a descriptor, so
 * only the lowest descriptor-0 slot can ever be read by the game; the other
 * descriptor-0 slots' bytes were never card data (Peach at a Home entry: 286
 * of the 319 window slots; MKDS: all 319). svCacheUnfilledOut takes those
 * others out of the refill (empty in the snapshot copy, so svCacheRefill
 * never reads them) and marks them in bits (n bits); svCacheUnfilledBack gives
 * them descriptor 0 again afterwards (svCacheRefill has given them their entry
 * counters, as slots empty at entry). The lowest descriptor-0 slot is refilled
 * as any other, but never by a copy: every other slot that holds descriptor 0
 * now (a never-filled one, or one the entry moved a descriptor-0 slot into) is
 * no copy source for it, so it is either untouched or read again. Returns how
 * many were taken out. */
static inline uint32_t svCacheUnfilledOut(uint32_t *desc, uint32_t *desc0, uint32_t n, uint32_t *bits)
{
    uint32_t out = 0, lowest = n;
    for (uint32_t i = 0; i < (n + 31u) / 32u; ++i) bits[i] = 0;
    for (uint32_t i = 0; i < n; ++i)
        if (desc0[i] == 0u) { lowest = i; break; }
    for (uint32_t i = 0; i < n; ++i) {
        if (i == lowest) continue;
        if (desc[i] == 0u) desc[i] = SV_SLOT_EMPTY;      /* not the lowest's own bytes: never a copy source */
        if (desc0[i] != 0u) continue;
        bits[i >> 5] |= 1u << (i & 31u);
        desc0[i] = SV_SLOT_EMPTY;
        out++;
    }
    return out;
}

static inline void svCacheUnfilledBack(uint32_t *desc, uint32_t *desc0, uint32_t n, const uint32_t *bits)
{
    for (uint32_t i = 0; i < n; ++i) {
        if (!(bits[i >> 5] & (1u << (i & 31u)))) continue;
        desc[i] = 0u;
        desc0[i] = 0u;
    }
}

/* A deliberate no-read exit leaves holes. Empty descriptors MUST stay
 * empty, but they need not jump to the front of the replacement queue.
 * ce9 stops the allocation scan at the first counter of zero; moving that
 * point from slot 260 to slot 0 saves thousands of cycles per miss, and
 * subsequent hits also find their data earlier. Keep the entry order so
 * the same sequence of misses picks the same slots. A genuine read error
 * uses the normal empty-slot policy instead. No data is made valid here. */
static inline void svCacheKeepOrder(int32_t *cnt, const int32_t *cnt0, uint32_t n)
{
    for (uint32_t i = 0; i < n; ++i) cnt[i] = cnt0[i];
}

#endif /* SV_CACHE_H */
