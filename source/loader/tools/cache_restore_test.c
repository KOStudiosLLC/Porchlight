/* cache_restore_test.py's harness: sv_cache.h's svCacheRestore gives the card
 * cache back exactly as it was at entry, after the real svCacheMove and
 * svCacheEmpty and a guest that wrote every slot of its window. Slot bytes are
 * modelled by the block id each slot holds (what a read or a copy puts there). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sv_cache.h"

#define MAXN 700
#define BLOCK 0x4000u
#define GARBAGE 0xDEAD0000u

static uint32_t content[MAXN];     /* the card block each slot's bytes hold (GARBAGE: the guest's) */
static uint32_t addr[MAXN];
static uint32_t n, winLo, winHi, reads, readsWrong;
static int fails;

static uint32_t slotOf(uint32_t a) { return (a - addr[0]) / BLOCK; }
static bool writable(const void *ctx, uint32_t a, uint32_t block) { (void)ctx; (void)block; const uint32_t i = slotOf(a + 0x0A000000u); return i >= winLo && i < winHi; }
static bool movable(const void *ctx, uint32_t a, uint32_t block) { return writable(ctx, a, block); }
static bool inTime(void) { return true; }
static void copyFn(uint32_t dst, uint32_t src, uint32_t bytes) { (void)bytes; content[slotOf(dst)] = content[slotOf(src)]; }
static void readFn(uint32_t slot, uint32_t sector) { content[slot] = sector; reads++; }

int main(void)
{
    srand(20260926);
    long rounds = 0, restored = 0, totalReads = 0, totalCopies = 0;
    static uint32_t desc[MAXN], desc0[MAXN];
    static int32_t cnt[MAXN], cnt0[MAXN];
    for (int round = 0; round < 20000; ++round) {
        n = 16 + (uint32_t)(rand() % 600);
        for (uint32_t i = 0; i < n; ++i) {
            addr[i] = 0x0C400000u + i * BLOCK;
            if (rand() % 4 == 0) { desc[i] = SV_SLOT_EMPTY; cnt[i] = 0; content[i] = GARBAGE + 1; }
            else { desc[i] = i * BLOCK + (uint32_t)round * 0x100000u; cnt[i] = rand() % 100000; content[i] = desc[i]; }   /* distinct sectors, as ce9 keeps them */
        }
        winLo = (uint32_t)(rand() % n);
        winHi = winLo + (uint32_t)(rand() % (n - winLo + 1));
        memcpy(desc0, desc, n * 4);
        memcpy(cnt0, cnt, n * 4);
        uint32_t stop;
        const uint32_t max = (uint32_t)(rand() % 40);
        svCacheMove(desc, cnt, addr, n, BLOCK, movable, writable, NULL, max, inTime, copyFn, &stop);
        svCacheEmpty(desc, cnt, addr, n, BLOCK, writable, NULL);
        for (uint32_t i = winLo; i < winHi; ++i) content[i] = GARBAGE;   /* the guest wrote its whole window */
        /* the fewest reads possible: the blocks that are in no slot any more */
        uint32_t expected = 0;
        for (uint32_t i = 0; i < n; ++i) {
            if (desc0[i] == SV_SLOT_EMPTY) continue;
            bool kept = false;
            for (uint32_t j = 0; j < n && !kept; ++j) kept = desc[j] == desc0[i];
            if (!kept) expected++;
        }
        reads = 0;
        uint32_t copies = 0;
        const uint32_t r = svCacheRestore(desc, cnt, addr, n, BLOCK, desc0, cnt0, copyFn, readFn, &copies);
        rounds++;
        totalReads += r;
        totalCopies += copies;
        if (r != reads && fails++ < 10) printf("FAIL round %d: returned %u reads, made %u\n", round, r, reads);
        for (uint32_t i = 0; i < n; ++i) {
            if (desc[i] != desc0[i] || cnt[i] != cnt0[i]) {
                if (fails++ < 10) printf("FAIL round %d slot %u: table %08x/%d, was %08x/%d\n", round, i, desc[i], cnt[i], desc0[i], cnt0[i]);
                break;
            }
            if (desc0[i] != SV_SLOT_EMPTY && content[i] != desc0[i]) {
                if (fails++ < 10) printf("FAIL round %d slot %u: holds %08x, must hold %08x\n", round, i, content[i], desc0[i]);
                break;
            }
        }
        /* the reads are exactly the blocks no slot kept: none more */
        if (r != expected && fails++ < 10)
            printf("FAIL round %d: %u reads for %u blocks no slot kept\n", round, r, expected);
        restored++;
    }
    printf("cache restore: %ld sessions, %ld reads, %ld copies, %d failures\n", rounds, totalReads, totalCopies, fails);
    return fails ? 1 : 0;
}
