/*
 * sv_window.h - the guest's write window and its MPU map (ABI 2.2), as plain
 * arithmetic: no register, no memory access, so tools/window_map_test.c runs
 * exactly this code on the host (with negative controls).
 *
 * The window is all the guest may write in main RAM, as the ARM946E-S MPU can
 * say it: power-of-two blocks aligned to their size.
 *   lo   HGA_SV_RESERVE_BASE: 64 KiB, the supervisor's guest area (the boot
 *        block, the default stacks, present()'s state, the SD mailbox); or 1 or
 *        2 MiB, the guest area plus a lent_lo heap from 0x02480000;
 *   hi   HGA_LENT_HI_BASE: 1 MiB (0x02B00000 is aligned to 1 MiB, no more);
 *   hi2  0x02C00000: 1, 2 or 4 MiB, when the span and the heap need it. 4 MiB
 *        reaches 0x03000000: the top of main RAM is carved out read-only by a
 *        region above it: 16 KiB (nds-bootstrap's FAT cluster maps, the
 *        top-of-RAM words), or a larger power-of-two block when the card
 *        cache's slots end lower (32 KiB cache blocks stop at 0x02FF8000) or
 *        the game's DTCM lies up there (0x02FE0000: it stays outside the
 *        window, and the window ends below it instead of being refused),
 *        which only a 2.2 guest's map has room for (its key sample is read
 *        through the cached alias, so the uncached mirror needs no region).
 * The heap goes to lent_hi first, next to the span; lent_lo only when the
 * budget needs more than lent_hi can give. lent[] = the window minus the guest
 * area: lent[0] = [HGA_LENT_HI_BASE, hi end), lent[1] = the lent_lo heap.
 */
#ifndef SV_WINDOW_H
#define SV_WINDOW_H

#include <stdbool.h>
#include <stdint.h>
#include "homeGuestAbi.h"

typedef struct SvRange { uint32_t start, end; } SvRange;

typedef struct SvWindow {
    uint32_t winCount;
    SvRange win[2];                     /* [0] lo, [1] hi (hi + hi2 as one range) */
    uint32_t loLog2, hi2Log2;           /* MPU block sizes: lo 16/20/21; hi2 0 (none)/20/21/22 */
    uint32_t topLog2;                   /* the read-only block that ends main RAM: 14 (16 KiB) to 21 */
    uint32_t lentCount;
    SvRange lent[HGA_LENT_MAX];
    uint32_t heapBytes;                 /* lent minus the span */
    uint32_t heapBudget;                /* header.heapBudgetBytes (0 = not said) */
} SvWindow;

/* Refusal reasons shared with sv_main.c's list (the same numbers). */
#define SV_WHY_OK       0u
#define SV_WHY_DTCM     5u
#define SV_WHY_SLOTS    6u
#define SV_WHY_RESERVE  7u
#define SV_WHY_LENT_HI  8u
#define SV_WHY_HEAP     9u

#define SV_WIN_HI2_BASE  0x02C00000u
#define SV_WIN_TOP       0x02FFC000u                                  /* HGA_LENT_HI_END: the carve-out starts here */
#define SV_WIN_LO_HEAP   (HGA_SV_RESERVE_BASE + HGA_SV_RESERVE_BYTES)  /* 0x02480000 */
#ifdef HSV_KEPT
#define SV_BIOS_PAGE     0x02FFF000u                                  /* the DSi's BIOS does it here */
#else
#define SV_BIOS_PAGE     0x027FF000u                                  /* the NDS BIOS pushes its exception frame here */
#endif

static inline bool svOverlaps(uint32_t a0, uint32_t a1, uint32_t b0, uint32_t b1) { return a0 < b1 && b0 < a1; }

static inline bool svRangeCovers(const SvRange *r, uint32_t n, uint32_t lo, uint32_t hi)
{
    for (uint32_t i = 0; i < n; ++i)
        if (lo >= r[i].start && hi <= r[i].end) return true;
    return false;
}

/* ---- the game's own bytes inside its card cache ------------------------------
 * A loader may keep a few bytes of the game's memory out of the card cache
 * where a span the supervisor needs begins (the cache then starts a little
 * late), or between two slots. A piece of at most SV_HOLE_MAX_BYTES is
 * bridged: the slot ranges are joined over it, so the plan below sees one run,
 * and it is returned in holes[] for the caller to save before the session
 * writes there and to put back after the guest (the game is stopped in
 * between, so it never sees other bytes there). anchors: where the needed
 * spans begin. A longer piece, or one more than SV_MAX_HOLES, stays a gap and
 * the plan refuses as before. slots: sorted ascending and merged; it stays so.
 * Returns the number of holes. No game is named: this reads the table only. */
#define SV_MAX_HOLES       4u
#define SV_HOLE_MAX_BYTES  64u
static inline uint32_t svBridgeHoles(SvRange *slots, uint32_t *slotCount, const uint32_t *anchors, uint32_t nAnchors,
                                     SvRange *holes)
{
    uint32_t n = 0, m = 0;
    for (uint32_t i = 0; i < *slotCount; ++i) {
        SvRange r = slots[i];
        if (m && r.start > slots[m - 1].end && r.start - slots[m - 1].end <= SV_HOLE_MAX_BYTES && n < SV_MAX_HOLES) {
            holes[n].start = slots[m - 1].end;          /* between two slots */
            holes[n++].end = r.start;
            slots[m - 1].end = r.end;
            continue;
        }
        for (uint32_t k = 0; k < nAnchors; ++k) {
            const uint32_t a = anchors[k];
            if (r.start > a && r.start - a <= SV_HOLE_MAX_BYTES && n < SV_MAX_HOLES && !(m && slots[m - 1].end > a)) {
                holes[n].start = a;                     /* where a needed span begins */
                holes[n++].end = r.start;
                r.start = a;
                break;
            }
        }
        if (m && r.start <= slots[m - 1].end) {         /* it touches the range before now */
            if (r.end > slots[m - 1].end) slots[m - 1].end = r.end;
            continue;
        }
        slots[m++] = r;
    }
    *slotCount = m;
    return n;
}

/* A 2.2 guest reads its key sample through the cached alias. */
static inline bool svKeysCached(const HomeGuestHeader *g) { return g->abiMinor >= 2u; }

/* The smallest window that holds the guest's span and its heap budget (the
 * largest when the header says 0) and keeps the game's DTCM (16 KiB at dtcm)
 * out; slots are the card cache's slot ranges (merged, 0x02 alias). */
static inline uint32_t svWindowPlan(SvWindow *w, const SvRange *slots, uint32_t slotCount,
                                    const HomeGuestHeader *g, uint32_t dtcm)
{
    const uint32_t spanEnd = (HGA_LENT_HI_BASE + g->lentHiBytes + 31u) & ~31u;
    const bool big = svKeysCached(g);                           /* the 4 MiB hi2 (top carve-out) is available */
    /* Where the largest window ends: main RAM's last block, a power of two in
     * size, stays read-only (region 7 of the map). The smallest block from
     * 16 KiB up that leaves the window inside the card cache's slots and the
     * game's DTCM outside the window. */
    uint32_t topLog2 = 14u;
    {
        uint32_t slotEnd = 0;
        for (uint32_t i = 0; i < slotCount; ++i)
            if (HGA_LENT_HI_BASE >= slots[i].start && HGA_LENT_HI_BASE < slots[i].end) slotEnd = slots[i].end;
        while (topLog2 < 21u) {
            const uint32_t top = 0x03000000u - (1u << topLog2);
            if (top <= slotEnd && !svOverlaps(dtcm, dtcm + 0x4000u, HGA_LENT_HI_BASE, top)) break;
            ++topLog2;
        }
    }
    const uint32_t ends[4] = { SV_WIN_HI2_BASE, 0x02D00000u, 0x02E00000u, 0x03000000u - (1u << topLog2) };
    static const uint32_t hi2Log2[4] = { 0u, 20u, 21u, 22u };
    static const uint32_t loLog2s[3] = { 16u, 20u, 21u };
    static const uint32_t loHeap[3] = { 0u, 0x080000u, 0x180000u };
    const uint32_t nEnds = big ? 4u : 3u;
    const uint32_t want = g->headerBytes >= 64u && g->abiMinor >= 2u ? g->heapBudgetBytes : 0u;
    if (spanEnd > ends[nEnds - 1u]) return SV_WHY_LENT_HI;
    /* Candidates, smallest first: every hi end with no lent_lo heap, then with
     * a 512 KiB and a 1.5 MiB one; the first that holds the heap and keeps the
     * game's DTCM out wins. With the budget 0 (not said): the largest. */
    uint32_t why = SV_WHY_HEAP;
    for (uint32_t l = 0; l < 3u; ++l) {
        for (uint32_t h = 0; h < nEnds; ++h) {
            const uint32_t hiEnd = want ? ends[h] : ends[nEnds - 1u];
            const uint32_t loLog2 = want ? loLog2s[l] : 21u;
            if (hiEnd < spanEnd) continue;
            const uint32_t heap = (hiEnd - spanEnd) + (want ? loHeap[l] : 0x180000u);
            if (want && heap < want) continue;
            if (svOverlaps(dtcm, dtcm + 0x4000u, HGA_SV_RESERVE_BASE, HGA_SV_RESERVE_BASE + (1u << loLog2)) ||
                svOverlaps(dtcm, dtcm + 0x4000u, HGA_LENT_HI_BASE, hiEnd)) { why = SV_WHY_DTCM; continue; }
            w->heapBudget = want;
            w->loLog2 = loLog2;
            w->hi2Log2 = want ? hi2Log2[h] : hi2Log2[nEnds - 1u];
            w->topLog2 = topLog2;
            w->winCount = 2;
            w->win[0].start = HGA_SV_RESERVE_BASE;
            w->win[0].end = HGA_SV_RESERVE_BASE + (1u << loLog2);
            w->win[1].start = HGA_LENT_HI_BASE;
            w->win[1].end = hiEnd;
            w->lentCount = 0;
            w->lent[w->lentCount].start = HGA_LENT_HI_BASE;
            w->lent[w->lentCount++].end = hiEnd;
            if (loLog2 >= 20u) {
                w->lent[w->lentCount].start = SV_WIN_LO_HEAP;
                w->lent[w->lentCount++].end = w->win[0].end;
            }
            uint32_t total = 0;
            for (uint32_t i = 0; i < w->lentCount; ++i) {
                if (!svRangeCovers(slots, slotCount, w->lent[i].start, w->lent[i].end)) return SV_WHY_SLOTS;
                total += w->lent[i].end - w->lent[i].start;
            }
            if (!svRangeCovers(slots, slotCount, w->win[0].start, w->win[0].end)) return SV_WHY_RESERVE;
            w->heapBytes = total - g->lentHiBytes;
            if (w->heapBytes < g->minHeapBytes) return SV_WHY_HEAP;
            return SV_WHY_OK;
        }
        if (!want) break;
    }
    return why;
}

/* ARM946E-S protection region word: base | (log2(size) - 1) << 1 | enable. */
#define SV_RGN(base, log2size) ((uint32_t)(base) | ((uint32_t)((log2size) - 1u) << 1) | 1u)

/* The guest's MPU map, in hsvMpuLoadTable's word order: regions 0-7, D-cache
 * bits, I-cache bits, write-buffer bits, data permissions, instruction
 * permissions (nibbles: 0 none, 1 privileged RW, 5 privileged RO). Main RAM is
 * read-only (read-write only with HGA_GUEST_F_ARENA_RW, bring-up); the window
 * and the BIOS exception page read-write; higher regions win. The DTCM, when
 * outside main RAM, is in no region: no access. */
static inline void svGuestMpu(uint32_t t[13], const SvWindow *w, const HomeGuestHeader *g)
{
    const uint32_t main = (g->flags & HGA_GUEST_F_ARENA_RW) ? 1u : 5u;
#ifdef HSV_KEPT
    /* the same map with the BIOS page last: it lies inside the block that ends main RAM */
    t[0] = SV_RGN(0x04000000u, 26);
    t[1] = SV_RGN(0x02000000u, 24);
    t[2] = SV_RGN(0xFFFF0000u, 15);
    t[3] = SV_RGN(w->win[0].start, w->loLog2);
    t[4] = SV_RGN(HGA_LENT_HI_BASE, 20);
    t[5] = w->hi2Log2 ? SV_RGN(SV_WIN_HI2_BASE, w->hi2Log2) : 0u;
    t[6] = SV_RGN(0x03000000u - (1u << w->topLog2), w->topLog2);
    t[7] = SV_RGN(SV_BIOS_PAGE, 12);
    t[8] = 0x3A;
    t[9] = 0x12;
    t[10] = 0x3A;
    t[11] = (1u << 28) | (5u << 24) | (1u << 20) | (1u << 16) | (1u << 12) | (5u << 8) | (main << 4) | 1u;
    t[12] = (1u << 16) | (5u << 8) | (1u << 4);
    return;
#endif
    if (svKeysCached(g)) {
        t[0] = SV_RGN(0x04000000u, 26);                        /* I/O, VRAM, OAM, palettes */
        t[1] = SV_RGN(0x02000000u, 24);                        /* main RAM: read-only */
        t[2] = SV_RGN(0xFFFF0000u, 15);                        /* BIOS */
        t[3] = SV_RGN(SV_BIOS_PAGE, 12);                       /* the BIOS exception page: read-write, uncached */
        t[4] = SV_RGN(w->win[0].start, w->loLog2);             /* the guest area (+ the lent_lo heap) */
        t[5] = SV_RGN(HGA_LENT_HI_BASE, 20);                   /* the span and the lent_hi heap: 1 MiB */
        t[6] = w->hi2Log2 ? SV_RGN(SV_WIN_HI2_BASE, w->hi2Log2) : 0u;   /* more of them, 1, 2 or 4 MiB */
        t[7] = SV_RGN(0x03000000u - (1u << w->topLog2), w->topLog2);   /* the top block (16 KiB or more): read-only, above hi2 */
        t[8] = 0x72;                                           /* D-cache: main, lo, hi, hi2 */
        t[9] = 0x22;                                           /* I-cache: main, hi (the cold pages) */
        t[10] = 0x72;                                          /* write buffer: the same */
        t[11] = (5u << 28) | (1u << 24) | (1u << 20) | (1u << 16) | (1u << 12) | (5u << 8) | (main << 4) | 1u;
        t[12] = (1u << 20) | (5u << 8) | (1u << 4);            /* instructions: main, BIOS, hi */
    } else {
        t[0] = SV_RGN(0x04000000u, 26);                        /* I/O, VRAM, OAM, palettes */
        t[1] = SV_RGN(0x02000000u, 24);                        /* main RAM: read-only */
        t[2] = SV_RGN(0x0C000000u, 24);                        /* uncached mirror: read-only (the key mailbox) */
        t[3] = SV_RGN(0xFFFF0000u, 15);                        /* BIOS */
        t[4] = SV_RGN(SV_BIOS_PAGE, 12);                       /* the BIOS exception page: read-write, uncached */
        t[5] = SV_RGN(w->win[0].start, w->loLog2);             /* the guest area (+ the lent_lo heap) */
        t[6] = SV_RGN(HGA_LENT_HI_BASE, 20);                   /* the span and the lent_hi heap: 1 MiB */
        t[7] = w->hi2Log2 ? SV_RGN(SV_WIN_HI2_BASE, w->hi2Log2) : 0u;   /* more of them, 1 or 2 MiB */
        t[8] = 0xE2;                                           /* D-cache: main, lo, hi, hi2 */
        t[9] = 0x42;                                           /* I-cache: main, hi (the cold pages) */
        t[10] = 0xE2;                                          /* write buffer: the same */
        t[11] = (1u << 28) | (1u << 24) | (1u << 20) | (1u << 16) | (5u << 12) | (5u << 8) | (main << 4) | 1u;
        t[12] = (1u << 24) | (5u << 12) | (1u << 4);           /* instructions: main, BIOS, hi */
    }
}

#endif /* SV_WINDOW_H */
