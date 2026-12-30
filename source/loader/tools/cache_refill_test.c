/* cache_refill_test.py's harness: sv_cache.h's svCacheRefill after the real
 * svCacheMove and svCacheEmpty and a guest that wrote every slot of its
 * window, with reads that may fail or stop the refill part way. Slot bytes
 * are modelled by the block id each slot holds (what a read or a copy puts
 * there; a read that fails leaves garbage). Checked every session:
 *   - no descriptor ever names data its slot does not hold, and a slot that
 *     holds its entry data has its entry counter; one that lost it is empty
 *     with counter 0; one empty at entry is empty with its entry counter;
 *   - the reads go hottest first (entry counter descending, ties by slot) and
 *     none follows a stop; every slot that needed its data is read, failed or
 *     left empty by the stop, exactly once;
 *   - with every read made: the tables exactly as at entry, and no more reads
 *     than the blocks no slot kept (the copies were used);
 *   - ce9's never-filled slots (descriptor 0, counter 0; their bytes are not
 *     card data) around the refill (svCacheUnfilledOut/Back, as cacheRefill
 *     does): never read, never a copy source, descriptor 0 and their counter
 *     back after it; the lowest descriptor-0 slot (the one a lookup of ROM
 *     offset 0 finds) is refilled as any other and holds offset 0's block or
 *     its entry bytes, never anything else. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sv_cache.h"

#define MAXN 700
#define BLOCK 0x4000u
#define GARBAGE 0xDEAD0000u
#define UNFILLED 0xBAD00000u        /* a never-filled slot's bytes */

static uint32_t content[MAXN];
static uint32_t addr[MAXN];
static uint32_t n, winLo, winHi;
static int fails;
static int pFail, pStop;            /* per read, in 1/1000 */
static bool stopped, readAfterStop;
static uint32_t order[MAXN], orders;
static const int32_t *cnt0p;
static uint32_t unfilledBits[(MAXN + 31) / 32];
static bool isUnfilled(uint32_t i) { return (unfilledBits[i >> 5] >> (i & 31u)) & 1u; }
static int copyFromUnfilled;

static uint32_t slotOf(uint32_t a) { return (a - addr[0]) / BLOCK; }
static bool writable(const void *ctx, uint32_t a, uint32_t block) { (void)ctx; (void)block; const uint32_t i = slotOf(a + 0x0A000000u); return i >= winLo && i < winHi; }
static bool movable(const void *ctx, uint32_t a, uint32_t block) { return writable(ctx, a, block); }
static bool inTime(void) { return true; }
static void copyFn(uint32_t dst, uint32_t src, uint32_t bytes) { (void)bytes; if (content[slotOf(src)] == UNFILLED) copyFromUnfilled++; content[slotOf(dst)] = content[slotOf(src)]; }
static uint32_t readFn(uint32_t slot, uint32_t sector)
{
    if (stopped) readAfterStop = true;
    order[orders++] = slot;
    const int x = rand() % 1000;
    if (x < pStop) { stopped = true; content[slot] = GARBAGE + 2; return SV_READ_STOP; }
    if (x < pStop + pFail) { content[slot] = GARBAGE + 3; return SV_READ_FAILED; }
    content[slot] = sector;
    return SV_READ_OK;
}

int main(void)
{
    srand(20260926);
    long sessions = 0, totalReads = 0, totalCopies = 0, totalFailed = 0, totalSkipped = 0, complete = 0;
    static uint32_t desc[MAXN], desc0[MAXN], descMoved[MAXN], d0r[MAXN], contentAtEntry[MAXN];
    static int32_t cnt[MAXN], cnt0[MAXN];
    long unfilledTotal = 0;
    for (int round = 0; round < 20000; ++round) {
        n = 16 + (uint32_t)(rand() % 600);
        const int unfilledPct = round % 2 ? rand() % 70 : 0;     /* ce9's never-filled slots (descriptor 0) */
        bool zeroReal = rand() % 3 == 0;                         /* the lowest descriptor-0 slot really holds offset 0 */
        for (uint32_t i = 0; i < n; ++i) {
            addr[i] = 0x0C400000u + i * BLOCK;
            if (rand() % 100 < unfilledPct) { desc[i] = 0; cnt[i] = 0; content[i] = zeroReal ? 0 : UNFILLED; zeroReal = false; }
            else if (rand() % 4 == 0) { desc[i] = SV_SLOT_EMPTY; cnt[i] = rand() % 3 ? 0 : rand() % 50; content[i] = GARBAGE + 1; }
            else { desc[i] = (i + 1) * BLOCK + (uint32_t)round * 0x100000u; cnt[i] = rand() % (round % 3 ? 100000 : 40); content[i] = desc[i]; }
        }
        memcpy(contentAtEntry, content, n * 4);
        winLo = (uint32_t)(rand() % n);
        winHi = winLo + (uint32_t)(rand() % (n - winLo + 1));
        memcpy(desc0, desc, n * 4);
        memcpy(cnt0, cnt, n * 4);
        uint32_t stop;
        svCacheMove(desc, cnt, addr, n, BLOCK, movable, writable, NULL, (uint32_t)(rand() % 40), inTime, copyFn, &stop);
        svCacheEmpty(desc, cnt, addr, n, BLOCK, writable, NULL);
        for (uint32_t i = winLo; i < winHi; ++i) content[i] = GARBAGE;
        memcpy(descMoved, desc, n * 4);
        /* the supervisor's own slots (cacheRefill): kept empty, reused first */
        if (rand() % 2 && winHi > winLo)
            for (uint32_t i = winLo; i < winLo + 4 && i < winHi; ++i) if (desc0[i] != SV_SLOT_EMPTY) { desc0[i] = SV_SLOT_EMPTY; cnt0[i] = 0; }
        memcpy(d0r, desc0, n * 4);          /* the snapshot as cacheRefill hands it over */
        const uint32_t lowest0 = ({ uint32_t l = n; for (uint32_t i = 0; i < n; ++i) if (desc0[i] == 0) { l = i; break; } l; });
        const uint32_t unfilled = svCacheUnfilledOut(desc, d0r, n, unfilledBits);
        unfilledTotal += unfilled;
        copyFromUnfilled = 0;
        /* the blocks no slot kept: the fewest reads a complete refill can make */
        uint32_t expected = 0, needed = 0;
        for (uint32_t i = 0; i < n; ++i) {
            if (d0r[i] == SV_SLOT_EMPTY) continue;
            if (descMoved[i] != d0r[i]) needed++;
            bool kept = false;
            for (uint32_t j = 0; j < n && !kept; ++j) kept = descMoved[j] == d0r[i] && (j == i || d0r[i] != 0);   /* offset 0: never copied */
            if (!kept) expected++;
        }
        const int mode = rand() % 4;          /* 0, 1: every read made; 2: some fail; 3: some fail, one may stop */
        pFail = mode >= 2 ? rand() % 300 : 0;
        pStop = mode == 3 ? rand() % 40 : 0;
        stopped = readAfterStop = false;
        orders = 0;
        cnt0p = cnt0;
        uint32_t copies = 0, failed = 0, skipped = 0;
        const uint32_t r = svCacheRefill(desc, cnt, addr, n, BLOCK, d0r, cnt0, copyFn, readFn, &copies, &failed, &skipped);
        svCacheUnfilledBack(desc, d0r, n, unfilledBits);
        sessions++;
        if (memcmp(d0r, desc0, n * 4) && fails++ < 10) printf("FAIL round %d: the snapshot not whole again after the refill\n", round);
        if (copyFromUnfilled && fails++ < 10) printf("FAIL round %d: %d copies of never-filled bytes\n", round, copyFromUnfilled);
        for (uint32_t k = 0; k < orders; ++k)
            if (isUnfilled(order[k]) && fails++ < 10) printf("FAIL round %d: a never-filled slot (%u) read\n", round, order[k]);
        if (lowest0 < n && desc[lowest0] == 0 && content[lowest0] != 0 && content[lowest0] != contentAtEntry[lowest0] && fails++ < 10)
            printf("FAIL round %d: the lowest descriptor-0 slot %u holds %08x (entry %08x)\n", round, lowest0, content[lowest0], contentAtEntry[lowest0]);
        totalReads += r; totalCopies += copies; totalFailed += failed; totalSkipped += skipped;
        for (uint32_t i = 0; i < n; ++i) {
            if (isUnfilled(i)) {
                if ((desc[i] != 0 || cnt[i] != cnt0[i]) && fails++ < 10)
                    printf("FAIL round %d slot %u: never filled, now %08x/%d (entry counter %d)\n", round, i, desc[i], cnt[i], cnt0[i]);
                continue;
            }
            if (i == lowest0 && desc[i] == 0) {
                if (cnt[i] != cnt0[i] && fails++ < 10) printf("FAIL round %d slot %u: lowest descriptor-0 slot counter %d, entry %d\n", round, i, cnt[i], cnt0[i]);
                continue;
            }
            if (desc0[i] == SV_SLOT_EMPTY) {
                if ((desc[i] != SV_SLOT_EMPTY || cnt[i] != cnt0[i]) && fails++ < 10)
                    printf("FAIL round %d slot %u: empty at entry, now %08x/%d (entry counter %d)\n", round, i, desc[i], cnt[i], cnt0[i]);
            } else if (desc[i] == SV_SLOT_EMPTY) {
                if (cnt[i] != 0 && fails++ < 10) printf("FAIL round %d slot %u: left empty with counter %d\n", round, i, cnt[i]);
            } else if (desc[i] != desc0[i] || content[i] != desc0[i] || cnt[i] != cnt0[i]) {
                if (fails++ < 10) printf("FAIL round %d slot %u: table %08x/%d holds %08x, entry %08x/%d\n", round, i, desc[i], cnt[i], content[i], desc0[i], cnt0[i]);
            }
        }
        if (readAfterStop && fails++ < 10) printf("FAIL round %d: a read after the stop\n", round);
        for (uint32_t k = 1; k < orders; ++k) {
            const uint32_t a = order[k - 1], b = order[k];
            if ((cnt0[b] > cnt0[a] || (cnt0[b] == cnt0[a] && b < a)) && fails++ < 10) {
                printf("FAIL round %d: read %u (slot %u, counter %d) after slot %u (counter %d): not hottest first\n", round, k, b, cnt0[b], a, cnt0[a]);
                break;
            }
        }
        for (uint32_t k = 0; k < orders; ++k)
            for (uint32_t m = k + 1; m < orders; ++m)
                if (order[k] == order[m] && fails++ < 10) printf("FAIL round %d: slot %u read twice\n", round, order[k]);
        uint32_t restored = 0;
        for (uint32_t i = 0; i < n; ++i) if (d0r[i] != SV_SLOT_EMPTY && !isUnfilled(i) && descMoved[i] != d0r[i] && desc[i] == d0r[i]) restored++;
        if (restored + failed + skipped != needed && fails++ < 10)
            printf("FAIL round %d: %u restored + %u failed + %u left by the stop != %u that needed their data\n", round, restored, failed, skipped, needed);
        if (r != orders - failed - (stopped ? 1u : 0u) && fails++ < 10)
            printf("FAIL round %d: returned %u reads, %u made (%u failed)\n", round, r, orders, failed);
        if (!failed && !skipped) {
            complete++;
            if (memcmp(desc, desc0, n * 4) || memcmp(cnt, cnt0, n * 4)) { if (fails++ < 10) printf("FAIL round %d: complete refill, tables not as at entry\n", round); }
            if (r != expected && fails++ < 10) printf("FAIL round %d: %u reads for %u blocks no slot kept\n", round, r, expected);
        }
    }
    printf("cache refill: %ld sessions (%ld complete), %ld reads, %ld copies, %ld failed, %ld left by a stop, "
           "%ld never-filled slots kept out, %d failures\n",
           sessions, complete, totalReads, totalCopies, totalFailed, totalSkipped, unfilledTotal, fails);
    return fails ? 1 : 0;
}
