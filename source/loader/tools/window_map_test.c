/* Host test: the guest's write window, its MPU map and the card cache at a
 * Home entry (ABI 2.2) - the enforcement of the lead's 2026-09-25 decision
 * (DECISIONS row 214): a guest bug can never write the paused game's card
 * cache outside what the supervisor lent, and the hottest card data inside
 * the window survives the session.
 *
 * Runs the supervisor's own code (retail/homesupervisor/source/sv_window.h,
 * sv_cache.h) against a model of the ARM946E-S protection unit (the highest
 * enabled region containing an address gives its permissions; none: no
 * access) and a model of ce9's 568-slot cache. tools/window_map_test.py builds
 * it and ten mutated copies of the two headers, each of which must fail.
 * Exit 0 = every check held.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "homeGuestAbi.h"
#include "sv_window.h"
#include "sv_cache.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; return; } } while (0)

/* ---- the protection unit ------------------------------------------------- */
static int regionOf(const uint32_t t[13], uint32_t a)
{
    for (int r = 7; r >= 0; --r) {
        const uint32_t w = t[r];
        if (!(w & 1u)) continue;
        const uint32_t size = 2u << ((w >> 1) & 31u);
        const uint32_t base = w & ~(size - 1u) & 0xFFFFF000u;
        if ((uint64_t)a >= base && (uint64_t)a < (uint64_t)base + size) return r;
    }
    return -1;
}

static bool writable(const uint32_t t[13], uint32_t a)
{
    const int r = regionOf(t, a);
    if (r < 0) return false;
    const uint32_t p = (t[11] >> (4 * r)) & 15u;
    return p == 1u || p == 3u;
}

static bool executable(const uint32_t t[13], uint32_t a)
{
    const int r = regionOf(t, a);
    if (r < 0) return false;
    const uint32_t p = (t[12] >> (4 * r)) & 15u;
    return p != 0u;
}

static bool aligned(const uint32_t t[13])
{
    for (int r = 0; r < 8; ++r) {
        const uint32_t w = t[r];
        if (!(w & 1u)) continue;
        const uint32_t size = 2u << ((w >> 1) & 31u);
        if ((w & 0xFFFFF000u) & (size - 1u)) return false;
    }
    return true;
}

/* ---- the card cache's slot ranges (the measured table: 568 slots) --------- */
static const SvRange kSlots[] = {
    { 0x023EC000u, 0x023FC000u }, { 0x02400000u, 0x027C0000u }, { 0x027C8000u, 0x027DC000u },
    { 0x02B00000u, 0x02FFC000u },
};
#define NSLOTS_RANGES (sizeof(kSlots) / sizeof(kSlots[0]))

static HomeGuestHeader header(uint32_t minor, uint32_t lentHi, uint32_t budget, uint32_t minHeap, uint32_t flags)
{
    HomeGuestHeader g;
    memset(&g, 0, sizeof(g));
    g.magic = HGA_GUEST_MAGIC;
    g.abiMajor = 2;
    g.abiMinor = (uint16_t)minor;
    g.headerBytes = 64;
    g.lentHiBytes = lentHi;
    g.heapBudgetBytes = budget;
    g.minHeapBytes = minHeap;
    g.flags = flags;
    return g;
}

static bool inWindow(const SvWindow *w, uint32_t a)
{
    for (uint32_t i = 0; i < w->winCount; ++i)
        if (a >= w->win[i].start && a < w->win[i].end) return true;
    return false;
}

/* Every 4 KiB of main RAM (and 32-byte steps around every edge that matters):
 * writable exactly inside the window and the BIOS exception page. */
static void checkMap(const char *name, const SvWindow *w, const HomeGuestHeader *g, uint32_t dtcm)
{
    uint32_t t[13];
    svGuestMpu(t, w, g);
    CHECK(aligned(t), "%s: a region's base is not aligned to its size", name);
    for (uint32_t a = 0x02000000u; a < 0x03000000u; a += 0x1000u) {
        const bool want = inWindow(w, a) || (a >= SV_BIOS_PAGE && a < SV_BIOS_PAGE + 0x1000u);
        CHECK(writable(t, a) == want, "%s: %08x is %swritable, the window says %s", name, a, writable(t, a) ? "" : "not ",
              want ? "yes" : "no");
    }
    static const uint32_t never[][2] = {
        { 0x02000000u, 0x02400000u },     /* the paused game's RAM */
        { 0x027C0000u, 0x027FF000u },     /* nds-bootstrap's tables and ce9 (below the BIOS page) */
        { 0x02800000u, 0x02B00000u },     /* the arena: the guest image, the supervisor */
        { 0x02FFC000u, 0x03000000u },     /* the top 16 KiB: FAT cluster maps, the top words */
    };
    for (unsigned k = 0; k < sizeof(never) / sizeof(never[0]); ++k)
        for (uint32_t a = never[k][0]; a < never[k][1]; a += 32u)
            CHECK(!writable(t, a), "%s: %08x (forbidden) is writable", name, a);
    for (uint32_t a = dtcm; a < dtcm + 0x4000u; a += 32u)
        CHECK(!writable(t, a), "%s: the game's DTCM %08x is writable", name, a);
    for (uint32_t a = 0x027FFD80u; a < 0x027FFDA0u; a += 4u)
        CHECK(writable(t, a), "%s: the BIOS exception frame %08x is not writable (the fault catcher would recurse)", name, a);
    for (uint32_t a = HGA_SV_RESERVE_BASE; a < HGA_SV_RESERVE_BASE + 0x10000u; a += 32u)
        CHECK(writable(t, a), "%s: the guest area %08x is not writable", name, a);
    CHECK(executable(t, 0x02800000u) && executable(t, HGA_LENT_HI_BASE + 0x9240u), "%s: code in the arena or the cold pages cannot run", name);
    CHECK(!executable(t, 0x04000000u), "%s: I/O is executable", name);
    /* 2.1 guests keep the uncached mirror for their key sample */
    if (!svKeysCached(g)) CHECK(regionOf(t, 0x0CAE8100u) >= 0 && !writable(t, 0x0CAE8100u), "%s: 2.1 key mirror", name);
}

static void checkPlan(const char *name, const SvWindow *w, const HomeGuestHeader *g)
{
    const uint32_t spanEnd = (HGA_LENT_HI_BASE + g->lentHiBytes + 31u) & ~31u;
    CHECK(w->lentCount >= 1 && w->lent[0].start == HGA_LENT_HI_BASE && w->lent[0].end >= spanEnd,
          "%s: lent[0] does not start at the span or is shorter than it", name);
    for (uint32_t i = 0; i < w->lentCount; ++i) {
        CHECK(inWindow(w, w->lent[i].start) && inWindow(w, w->lent[i].end - 1u), "%s: lent[%u] outside the window", name, i);
        CHECK(w->lent[i].end <= HGA_SV_RESERVE_BASE || w->lent[i].start >= HGA_SV_RESERVE_BASE + HGA_SV_RESERVE_BYTES,
              "%s: lent[%u] overlaps the supervisor's reserve", name, i);
    }
    if (g->heapBudgetBytes) CHECK(w->heapBytes >= g->heapBudgetBytes, "%s: heap %u under the budget %u", name, w->heapBytes, g->heapBudgetBytes);
}

typedef struct { const char *name; uint32_t minor, lentHi, budget, minHeap, flags, dtcm, why; } Case;

static void t_windows(void)
{
    static const Case cases[] = {
        { "hello 2.2, 1 MiB",            2, 45664u,   0x100000u, 0x100000u, 1, 0x0B000000u, SV_WHY_OK },
        { "menu 2.2, 3 MiB",             2, 2428416u, 0x300000u, 0x300000u, 1, 0x0B000000u, SV_WHY_OK },
        { "menu 2.2, 4 MiB",             2, 2428416u, 0x400000u, 0x400000u, 1, 0x0B000000u, SV_WHY_OK },
        { "menu 2.2, 5 MiB: too much",   2, 2428416u, 0x500000u, 0x500000u, 1, 0x0B000000u, SV_WHY_HEAP },
        { "menu 2.2, not said",          2, 2428416u, 0,         0x100000u, 1, 0x0B000000u, SV_WHY_OK },
        { "menu 2.2, DTCM in lent_hi",   2, 2428416u, 0x100000u, 0x100000u, 1, 0x02F00000u, SV_WHY_OK },
        { "menu 2.2, DTCM at 027E0000",  2, 2428416u, 0x300000u, 0x300000u, 1, 0x027E0000u, SV_WHY_OK },
        { "hello 2.1 (mirror keys)",     1, 45664u,   0,         0x100000u, 1, 0x0B000000u, SV_WHY_OK },
        { "span too long for lent_hi",   2, 0x500000u, 0x100000u, 0x100000u, 1, 0x0B000000u, SV_WHY_LENT_HI },
        { "hello 2.2, DTCM in the first hi block", 2, 45664u, 0x100000u, 0x100000u, 1, 0x02B80000u, SV_WHY_DTCM },
    };
    for (unsigned k = 0; k < sizeof(cases) / sizeof(cases[0]); ++k) {
        const Case *c = &cases[k];
        const HomeGuestHeader g = header(c->minor, c->lentHi, c->budget, c->minHeap, c->flags);
        SvWindow w;
        memset(&w, 0, sizeof(w));
        const uint32_t why = svWindowPlan(&w, kSlots, NSLOTS_RANGES, &g, c->dtcm);
        CHECK(why == c->why, "%s: plan says %u, expected %u", c->name, why, c->why);
        if (why != SV_WHY_OK) continue;
        checkPlan(c->name, &w, &g);
        checkMap(c->name, &w, &g, c->dtcm);
        if (fails) return;
    }
}

/* The top of the largest window (12 Dec): the three refusals of the first library run. The guest is the
 * menu as shipped (span 0x29DC80, 2 MiB heap), which only the largest window holds. */
static void t_tops(void)
{
    static const SvRange slots32[] = {   /* 32 KiB cache blocks: the last slot ends at 0x02FF8000 */
        { 0x02400000u, 0x027C0000u }, { 0x027C8000u, 0x027D8000u }, { 0x027E8000u, 0x027F8000u }, { 0x02B00000u, 0x02FF8000u },
    };
    static const struct { const char *name; const SvRange *slots; uint32_t n, dtcm, why, end; } cases[] = {
        { "menu as shipped, DTCM at 027C0000",          kSlots, NSLOTS_RANGES, 0x027C0000u, SV_WHY_OK, 0x02FFC000u },
        { "menu as shipped, DTCM at 02FE0000",          kSlots, NSLOTS_RANGES, 0x02FE0000u, SV_WHY_OK, 0x02FE0000u },
        { "menu as shipped, DTCM at 023C0000",          kSlots, NSLOTS_RANGES, 0x023C0000u, SV_WHY_OK, 0x02FFC000u },
        { "menu as shipped, 32 KiB cache blocks",       slots32, 4u,           0x027E0000u, SV_WHY_OK, 0x02FF8000u },
        { "menu as shipped, DTCM at 02E40000: no room", kSlots, NSLOTS_RANGES, 0x02E40000u, SV_WHY_HEAP, 0u },
    };
    for (unsigned k = 0; k < sizeof(cases) / sizeof(cases[0]); ++k) {
        const HomeGuestHeader g = header(4, 0x29DC80u, 0x200000u, 0x200000u, 1);
        SvWindow w;
        memset(&w, 0, sizeof(w));
        const uint32_t why = svWindowPlan(&w, cases[k].slots, cases[k].n, &g, cases[k].dtcm);
        CHECK(why == cases[k].why, "%s: plan says %u, expected %u", cases[k].name, why, cases[k].why);
        if (why != SV_WHY_OK) continue;
        CHECK(w.win[1].end == cases[k].end, "%s: the window ends at %08x, expected %08x", cases[k].name, w.win[1].end, cases[k].end);
        CHECK(svRangeCovers(cases[k].slots, cases[k].n, w.lent[0].start, w.lent[0].end), "%s: lent[0] outside the card cache", cases[k].name);
        checkPlan(cases[k].name, &w, &g);
        checkMap(cases[k].name, &w, &g, cases[k].dtcm);
        if (fails) return;
    }
}

/* ---- the card cache at entry --------------------------------------------- */
#define N 568u
#define BLOCK 0x4000u
static uint32_t gAddr[N], gDesc[N];
static int32_t gCnt[N];
static uint32_t *gMem;                                /* the slots' memory: 16 KiB each, indexed by slot */
static const SvWindow *gWin;
static unsigned gCopies;

static uint32_t slotIndex(uint32_t addr0c)
{
    for (uint32_t i = 0; i < N; ++i) if (gAddr[i] == addr0c) return i;
    abort();
}
static unsigned gBadCopies;
static bool predWritable(const void *ctx, uint32_t a, uint32_t block);
static bool predMovable(const void *ctx, uint32_t a, uint32_t block);
static void copyModel(uint32_t dst, uint32_t src, uint32_t bytes)
{
    /* K5: a move takes a slot the session writes to one it does not */
    if (predWritable(gWin, dst - 0x0A000000u, BLOCK) || !predMovable(gWin, src - 0x0A000000u, BLOCK)) gBadCopies++;
    memcpy(gMem + slotIndex(dst) * (BLOCK / 4), gMem + slotIndex(src) * (BLOCK / 4), bytes);
    gCopies++;
}
static bool always(void) { return true; }
static uint32_t budgetLeft;
static bool someTime(void) { return budgetLeft-- > 0; }

static bool guestArea(uint32_t a, uint32_t block) { return svOverlaps(a, a + block, HGA_SV_RESERVE_BASE, HGA_SV_RESERVE_BASE + 0x10000u); }
static bool predWritable(const void *ctx, uint32_t a, uint32_t block)
{
    const SvWindow *w = (const SvWindow *)ctx;
    for (uint32_t i = 0; i < w->winCount; ++i) if (svOverlaps(a, a + block, w->win[i].start, w->win[i].end)) return true;
    return guestArea(a, block);
}
static bool predMovable(const void *ctx, uint32_t a, uint32_t block) { return predWritable(ctx, a, block) && !guestArea(a, block); }

static uint32_t pattern(uint32_t sector, uint32_t word) { return sector * 2654435761u ^ word * 40503u ^ 0x5A5A0000u; }

static uint32_t rng = 1;
static uint32_t rnd(void) { rng = rng * 1103515245u + 12345u; return rng >> 8; }

static void fillCache(int emptyShare)
{
    uint32_t n = 0;
    for (unsigned r = 0; r < NSLOTS_RANGES && n < N; ++r)
        for (uint32_t a = kSlots[r].start; a + BLOCK <= kSlots[r].end && n < N; a += BLOCK) gAddr[n++] = a + 0x0A000000u;
    for (uint32_t i = 0; i < N; ++i) {
        if ((int)(rnd() % 100) < emptyShare) { gDesc[i] = SV_SLOT_EMPTY; gCnt[i] = 0; continue; }
        gDesc[i] = i * BLOCK;                          /* a distinct sector per slot */
        gCnt[i] = (int32_t)(rnd() % 100000);
        for (uint32_t w = 0; w < BLOCK / 4; ++w) gMem[i * (BLOCK / 4) + w] = pattern(gDesc[i], w);
    }
}

static void t_cache_once(const char *name, int emptyShare, uint32_t max, bool (*inTime)(void))
{
    uint32_t desc0[N];
    int32_t cnt0[N];
    fillCache(emptyShare);
    memcpy(desc0, gDesc, sizeof(desc0));
    memcpy(cnt0, gCnt, sizeof(cnt0));
    uint32_t stop;
    gCopies = 0;
    gBadCopies = 0;
    const uint32_t moved = svCacheMove(gDesc, gCnt, gAddr, N, BLOCK, predMovable, predWritable, gWin, max, inTime, copyModel, &stop);
    svCacheEmpty(gDesc, gCnt, gAddr, N, BLOCK, predWritable, gWin);
    CHECK(moved <= max && gCopies == moved, "%s: %u moves, %u copies, max %u", name, moved, gCopies, max);
    CHECK(gBadCopies == 0, "%s: %u moves went into a slot the session writes (or came from outside)", name, gBadCopies);
    /* K1: nothing the session writes still claims card data */
    for (uint32_t i = 0; i < N; ++i)
        CHECK(!(predWritable(gWin, gAddr[i] - 0x0A000000u, BLOCK) && gDesc[i] != SV_SLOT_EMPTY),
              "%s: slot %u inside the window still holds sector %08x", name, i, gDesc[i]);
    /* K2: every slot that claims a sector holds exactly that sector's bytes */
    for (uint32_t i = 0; i < N; ++i) {
        if (gDesc[i] == SV_SLOT_EMPTY) continue;
        for (uint32_t w = 0; w < BLOCK / 4; w += 97)
            CHECK(gMem[i * (BLOCK / 4) + w] == pattern(gDesc[i], w), "%s: slot %u claims sector %08x with other bytes", name, i, gDesc[i]);
    }
    /* K3: no sector is lost that was hotter than one kept outside, unless the moves stopped for the count or the
     * time. (The guest area's 4 slots are sacrificed by design: the supervisor writes them first thing.) */
    int32_t hottestLost = -1, coldestKeptOutside = 0x7FFFFFFF;
    for (uint32_t i = 0; i < N; ++i) {
        if (desc0[i] == SV_SLOT_EMPTY || guestArea(gAddr[i] - 0x0A000000u, BLOCK)) continue;
        bool still = false;
        for (uint32_t j = 0; j < N && !still; ++j) still = gDesc[j] == desc0[i];
        if (!still && cnt0[i] > hottestLost) hottestLost = cnt0[i];
    }
    for (uint32_t i = 0; i < N; ++i)
        if (gDesc[i] != SV_SLOT_EMPTY && gCnt[i] < coldestKeptOutside) coldestKeptOutside = gCnt[i];
    if (stop == SV_EVAC_DONE || stop == SV_EVAC_NOTHING_COLDER)
        CHECK(hottestLost <= coldestKeptOutside, "%s: a sector used at %d was lost while one used at %d stayed", name,
              hottestLost, coldestKeptOutside);
    /* K4: counters travel with their sectors */
    for (uint32_t i = 0; i < N; ++i) {
        if (gDesc[i] == SV_SLOT_EMPTY) continue;
        for (uint32_t j = 0; j < N; ++j)
            if (desc0[j] == gDesc[i]) CHECK(cnt0[j] == gCnt[i], "%s: sector %08x's counter changed", name, gDesc[i]);
    }
}

static void t_cache(void)
{
    gMem = (uint32_t *)malloc(N * BLOCK);
    CHECK(gMem != NULL, "no memory");
    const HomeGuestHeader g = header(2, 2428416u, 0x300000u, 0x300000u, 1);
    SvWindow w;
    memset(&w, 0, sizeof(w));
    CHECK(svWindowPlan(&w, kSlots, NSLOTS_RANGES, &g, 0x0B000000u) == SV_WHY_OK, "plan");
    gWin = &w;
    t_cache_once("full cache, 32 moves", 0, 32, always);
    t_cache_once("half empty, no limit", 50, 1000, always);
    budgetLeft = 5;
    t_cache_once("time runs out after 5", 10, 32, someTime);
    t_cache_once("full cache, no limit", 0, 1000, always);
    free(gMem);
}

/* ---- the game's own bytes where the cache starts late ----------------------
 * The measured table of a file whose loader starts the cache 32 bytes late at
 * 0x02400020 (and ends that run at 0x027C4020): without the bridge the plan
 * refuses (the reserve is not all card cache); with it the plan is the usual
 * one and the 32 bytes come back as one hole. A 16 KiB gap and a 68-byte one
 * stay gaps. */
static void t_holes(void)
{
    static const uint32_t anchors[3] = { HGA_SV_RESERVE_BASE, SV_WIN_LO_HEAP, HGA_LENT_HI_BASE };
    const SvRange late[] = {
        { 0x023EC000u, 0x023FC000u }, { 0x02400020u, 0x027C4020u }, { 0x027C8000u, 0x027DC000u },
        { 0x02B00000u, 0x02FFC000u },
    };
    const HomeGuestHeader g = header(2, 2428416u, 0x300000u, 0x300000u, 1);
    SvWindow w, usual;
    SvRange r[8], holes[SV_MAX_HOLES];
    uint32_t n = 4;
    memset(&w, 0, sizeof(w));
    memset(&usual, 0, sizeof(usual));
    memcpy(r, late, sizeof(late));
    CHECK(svWindowPlan(&w, r, n, &g, 0x0B000000u) == SV_WHY_RESERVE, "the late table must be refused without the bridge");
    CHECK(svBridgeHoles(r, &n, anchors, 3, holes) == 1u, "one hole");
    CHECK(holes[0].start == 0x02400000u && holes[0].end == 0x02400020u, "the hole is %08X-%08X", holes[0].start, holes[0].end);
    CHECK(n == 4 && r[1].start == 0x02400000u && r[1].end == 0x027C4020u && r[0].end == 0x023FC000u, "the ranges after the bridge");
    CHECK(svWindowPlan(&w, r, n, &g, 0x0B000000u) == SV_WHY_OK, "the bridged table must plan");
    CHECK(svWindowPlan(&usual, kSlots, NSLOTS_RANGES, &g, 0x0B000000u) == SV_WHY_OK, "the usual table");
    CHECK(w.winCount == usual.winCount && w.loLog2 == usual.loLog2 && w.hi2Log2 == usual.hi2Log2 && w.heapBytes == usual.heapBytes &&
          w.win[0].start == usual.win[0].start && w.win[0].end == usual.win[0].end, "the same window as the usual table");
    /* the usual table has no hole and is not changed */
    memcpy(r, kSlots, sizeof(kSlots));
    n = NSLOTS_RANGES;
    CHECK(svBridgeHoles(r, &n, anchors, 3, holes) == 0u && n == NSLOTS_RANGES && !memcmp(r, kSlots, sizeof(kSlots)), "the usual table: no hole");
    /* too long for a hole: 68 bytes late, and a 16 KiB gap between two slots */
    const SvRange far[] = { { 0x02400044u, 0x027C4044u }, { 0x027C8044u, 0x027DC000u }, { 0x02B00000u, 0x02FFC000u } };
    memcpy(r, far, sizeof(far));
    n = 3;
    CHECK(svBridgeHoles(r, &n, anchors, 3, holes) == 0u && n == 3 && r[0].start == 0x02400044u, "68 bytes is not a hole");
    CHECK(svWindowPlan(&w, r, n, &g, 0x0B000000u) != SV_WHY_OK, "68 bytes late must be refused");
    /* a hole between two slots, and a slot that already covers an anchor is left alone */
    const SvRange mid[] = { { 0x023FC000u, 0x02440000u }, { 0x02440020u, 0x027C0000u }, { 0x02B00000u, 0x02FFC000u } };
    memcpy(r, mid, sizeof(mid));
    n = 3;
    CHECK(svBridgeHoles(r, &n, anchors, 3, holes) == 1u && n == 2 && holes[0].start == 0x02440000u && holes[0].end == 0x02440020u &&
          r[0].start == 0x023FC000u && r[0].end == 0x027C0000u, "a hole between two slots");
}

int main(void)
{
    t_windows();
    if (!fails) t_tops();
    if (!fails) t_cache();
    if (!fails) t_holes();
    if (fails) return 1;
    printf("window and map: 15 plans, every 4 KiB of main RAM writable exactly in the window and the BIOS page, the\n"
           "game's RAM, nds-bootstrap's block, the arena, the top 16 KiB and the DTCM never; card cache: moves only into\n"
           "colder slots outside, every claimed sector holds its bytes, the window emptied, the LRU order kept\n");
    return 0;
}
