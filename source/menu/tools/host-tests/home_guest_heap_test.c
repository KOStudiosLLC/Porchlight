// The guest Home heap core (universal/home_guest/runtime/hgHeap.c) on the host.
// Built by home_guest_heap_test.py with -DHG_HEAP_HOST_TEST, ASan and UBSan.
// Exit 0 = every case held; otherwise the first broken rule is printed.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "homeGuestAbi.h"
#include "homeGuestRuntime.h"
#include "hgInternal.h"

#define SLACK (4096u + 64u)   // hgHeap.c's HG_HEAP_JUMP_SLACK

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; return; } } while (0)

static HgHeapStats stats(void) { HgHeapStats s; hgHeapGetStats(&s); return s; }

static int sbrk_(intptr_t incr, uint32_t *old) { return hgHeapSbrkCore(incr, old); }

// lent[0] = lent_hi (its head is the image's own span), then the lent_lo ranges.
static const HomeGuestRange kTwo[2] = {
	{HGA_LENT_HI_BASE, HGA_LENT_HI_BASE + 0x100000}, // 1 MiB of lent_hi
	{0x02480000, 0x02580000},                         // 1 MiB of lent_lo
};
#define IMAGE_END (HGA_LENT_HI_BASE + 0x10000)       // the image's span in lent_hi: 64 KiB

// Regions are used lowest first: lent_lo, then the lent_hi tail.
static void t_order(void)
{
	CHECK(hgHeapInit(kTwo, 2, IMAGE_END, 0) == 2, "two regions");
	HgHeapStats s = stats();
	CHECK(s.total == 0x100000 + (0x100000 - 0x10000), "total %u", s.total);
	uint32_t old;
	CHECK(sbrk_(0, &old) && old == 0x02480000, "sbrk(0) is the lowest region's base, got %08x", old);
	CHECK(sbrk_(0x1000, &old) && old == 0x02480000, "first block at lent_lo");
	CHECK(sbrk_(0x2000, &old) && old == 0x02481000, "contiguous growth");
}

// A request that only fits the next region starts it, only if it also holds
// dlmalloc's correction; the correction is then contiguous.
static void t_jump(void)
{
	hgHeapInit(kTwo, 2, IMAGE_END, 0);
	uint32_t old;
	// starting a region needs room for the request and the correction
	CHECK(sbrk_(0x100000 - SLACK - 0x800, &old) && old == 0x02480000, "fill lent_lo but the slack and 2 KiB");
	CHECK(sbrk_(SLACK, &old), "then the slack, contiguous");
	CHECK(sbrk_(0x1000, &old) && old == (uint32_t)(IMAGE_END), "4 KiB jumps to lent_hi's tail, got %08x", old);
	CHECK(sbrk_(SLACK, &old) && old == (uint32_t)IMAGE_END + 0x1000, "dlmalloc's correction is contiguous");
	HgHeapStats s = stats();
	CHECK(s.regionsTouched == 2, "both regions touched");
	// The region the break left is never used again (dlmalloc refuses lower blocks).
	CHECK(sbrk_(0x400, &old) && old > 0x02580000, "no step back to lent_lo");
}

// Too big for any region: refused whole, counted, nothing moves.
static void t_refuse(void)
{
	hgHeapInit(kTwo, 2, IMAGE_END, 0);
	uint32_t before, old;
	sbrk_(0, &before);
	HgHeapStats s0 = stats();
	CHECK(!sbrk_(0x100001, &old), "a request bigger than every region is refused");
	CHECK(!sbrk_((intptr_t)s0.total + 1, &old), "a request bigger than the heap is refused");
	HgHeapStats s1 = stats();
	CHECK(s1.failures == s0.failures + 2 && s1.largestFailed == s0.total + 1, "refusals counted");
	CHECK(s1.used == s0.used, "nothing handed out by a refusal");
	uint32_t after;
	sbrk_(0, &after);
	CHECK(after == before, "the break did not move");
	CHECK(sbrk_(0x1000, &old) && old == before, "the heap still serves after a refusal");
}

// Never straddles: a request that fits neither the rest of the current region
// nor a whole next region (with slack) is refused, even if the sum would fit.
static void t_no_straddle(void)
{
	hgHeapInit(kTwo, 2, IMAGE_END, 0);
	uint32_t old;
	CHECK(sbrk_(0x80000, &old), "half of lent_lo");
	uint32_t hiTail = 0x100000 - 0x10000;
	CHECK(!sbrk_((intptr_t)(hiTail - SLACK + 1), &old), "no room for the correction: refused");
	CHECK(sbrk_((intptr_t)(hiTail - SLACK), &old) && old == IMAGE_END, "exactly the tail minus slack: served");
}

// Trim gives bytes back only inside the current region, and never counts as failure.
static void t_trim(void)
{
	hgHeapInit(kTwo, 2, IMAGE_END, 0);
	uint32_t old, now;
	sbrk_(0x3000, &old);
	HgHeapStats s0 = stats();
	CHECK(sbrk_(-0x1000, &old) && old == 0x02483000, "trim returns the old break");
	sbrk_(0, &now);
	CHECK(now == 0x02482000, "break moved down");
	CHECK(!sbrk_(-0x3000, &old), "no trim below the region's base");
	CHECK(stats().failures == s0.failures, "a refused trim is not an allocation failure");
	CHECK(stats().highWater == 0x3000, "high water kept");
}

// writtenTop (ABI 2.1): nothing the heap handed out lies at or above it, a trim
// never lowers it, and it follows the break into a higher region.
static void t_written_top(void)
{
	hgHeapInit(kTwo, 2, IMAGE_END, 0);
	uint32_t old;
	CHECK(hgHeapWrittenTop() == 0x02480000, "nothing handed out: the lowest region's base, got %08x", hgHeapWrittenTop());
	CHECK(sbrk_(0x3000, &old), "3 pages");
	CHECK(hgHeapWrittenTop() == 0x02483000, "top of the break, got %08x", hgHeapWrittenTop());
	CHECK(sbrk_(-0x2000, &old), "trim");
	CHECK(hgHeapWrittenTop() == 0x02483000, "a trim does not lower it (the bytes were written), got %08x", hgHeapWrittenTop());
	CHECK(sbrk_(0xFE000, &old) && old == 0x02481000, "fill lent_lo but 4 KiB");
	CHECK(hgHeapWrittenTop() == 0x0257F000, "top of the filled region, got %08x", hgHeapWrittenTop());
	CHECK(sbrk_(0x40000, &old) && old == (uint32_t)IMAGE_END, "a jump to lent_hi's tail");
	CHECK(hgHeapWrittenTop() == (uint32_t)IMAGE_END + 0x40000, "it follows the break up, got %08x", hgHeapWrittenTop());
	HomeGuestRange bad[2] = {{HGA_LENT_HI_BASE, HGA_LENT_HI_BASE + 0x100000}, {HGA_LENT_HI_BASE + 0x80000, HGA_LENT_HI_BASE + 0x90000}};
	hgHeapInit(bad, 2, IMAGE_END, 0);
	CHECK(hgHeapWrittenTop() == 0, "no heap: 0 (not said)");
}

// Broken boot blocks give no heap rather than a heap that hands out bytes twice.
static void t_overlap(void)
{
	HomeGuestRange bad[2] = {{HGA_LENT_HI_BASE, HGA_LENT_HI_BASE + 0x100000}, {HGA_LENT_HI_BASE + 0x80000, HGA_LENT_HI_BASE + 0x90000}};
	CHECK(hgHeapInit(bad, 2, IMAGE_END, 0) == 0, "overlapping ranges: no heap");
	uint32_t old;
	CHECK(!sbrk_(16, &old), "no heap serves nothing");
	HomeGuestRange small[1] = {{HGA_LENT_HI_BASE, HGA_LENT_HI_BASE + 0x8000}};
	CHECK(hgHeapInit(small, 1, IMAGE_END, 0) == 0, "lent[0] no bigger than the image span: no region");
}

// The budget (ABI 2.2, header.heapBudgetBytes): the regions are cut, lowest
// first, to that many bytes; past it every request is refused (counted), and
// no block reaches beyond the budget's end.
static void t_budget(void)
{
	// 1 MiB of lent_lo + 960 KiB of lent_hi tail, budget 1.25 MiB: all of lent_lo, 256 KiB of the tail
	CHECK(hgHeapInit(kTwo, 2, IMAGE_END, 0x140000) == 2, "two regions under the budget");
	HgHeapStats s = stats();
	CHECK(s.total == 0x140000, "total is the budget, got %x", s.total);
	uint32_t old;
	CHECK(sbrk_(0x100000 - SLACK, &old) && old == 0x02480000, "lent_lo whole but the slack");
	CHECK(sbrk_(SLACK, &old), "the slack");
	CHECK(!sbrk_(0x40001, &old), "one byte more than the budget's rest in the tail: refused");
	CHECK(sbrk_(0x40000 - SLACK, &old) && old == (uint32_t)IMAGE_END, "the rest but the slack: served in the tail");
	CHECK(hgHeapWrittenTop() <= (uint32_t)IMAGE_END + 0x40000, "nothing past the budget's end, top %08x",
	      hgHeapWrittenTop());
	CHECK(!sbrk_(SLACK + 1, &old), "past the budget: refused");
	CHECK(stats().failures == 2, "both refusals counted");
	// a budget inside the first region: one region, cut
	CHECK(hgHeapInit(kTwo, 2, IMAGE_END, 0x8000) == 1, "one region");
	CHECK(stats().total == 0x8000, "total 32 KiB");
	CHECK(!sbrk_(0x8001, &old), "33 KiB refused");
	// no budget: everything
	CHECK(hgHeapInit(kTwo, 2, IMAGE_END, 0) == 2 && stats().total == 0x100000 + (0x100000 - 0x10000), "no budget");
}

// Random layouts and requests: every served block lies inside one region, is
// disjoint from every other live byte, and the break only moves up across regions.
static uint32_t rng = 12345;
static uint32_t rnd(void) { rng = rng * 1103515245u + 12345u; return rng >> 8; }

static void t_random(void)
{
	for (int round = 0; round < 2000; round++) {
		HomeGuestRange r[HGA_LENT_MAX];
		int n = 1 + (int)(rnd() % HGA_LENT_MAX);
		uint32_t hiEnd = HGA_LENT_HI_BASE + 0x20000 + (rnd() % 64) * 0x8000;
		r[0] = (HomeGuestRange){HGA_LENT_HI_BASE, hiEnd};
		uint32_t at = HGA_LENT_LO_BASE + 0x80000;
		for (int i = 1; i < n; i++) {
			at += (rnd() % 8) * 0x1000;
			uint32_t len = 0x1000 + (rnd() % 32) * 0x2000;
			if (at + len > HGA_LENT_LO_END) { n = i; break; }
			r[i] = (HomeGuestRange){at, at + len};
			at += len;
		}
		uint32_t imageEnd = HGA_LENT_HI_BASE + 0x40 + (rnd() % 0x4000) * 4;
		uint32_t regions = hgHeapInit(r, (uint32_t)n, imageEnd, 0);
		if (!regions)
			continue;
		uint32_t lastOld = 0, lastEnd = 0;
		for (int k = 0; k < 40; k++) {
			uint32_t old;
			uint32_t want = (rnd() % 4) ? (rnd() % 0x6000) + 1 : (rnd() % 0x40000) + 1;
			if (!sbrk_((intptr_t)want, &old))
				continue;
			int inside = 0;
			for (int i = 0; i < n; i++) {
				uint32_t lo = i == 0 ? ((imageEnd + 31) & ~31u) : r[i].start;
				if (old >= lo && old + want <= r[i].end)
					inside = 1;
			}
			CHECK(inside, "round %d: block %08x+%x lies inside one region", round, old, want);
			CHECK(old >= lastEnd || lastOld == 0, "round %d: block %08x overlaps or goes back (last end %08x)", round, old, lastEnd);
			CHECK(old + want <= hgHeapWrittenTop(), "round %d: block %08x+%x ends above writtenTop %08x", round, old, want,
			      hgHeapWrittenTop());
			lastOld = old;
			lastEnd = old + want;
		}
		HgHeapStats s = stats();
		CHECK(s.used <= s.total && s.highWater >= s.used, "round %d: counters consistent", round);
	}
}

static void t_capture_reserve(void)
{
	const uint32_t reserve = HGA_FRAME_BYTES, budget = 0x180000;
	CHECK(hgHeapInitReserved(kTwo, 2, IMAGE_END, budget, reserve) == 2, "capture plus two heap regions");
	HgHeapStats s = stats();
	CHECK(s.total == budget && s.used == reserve && s.highWater == reserve, "capture charged inside budget");
	CHECK(hgHeapRemaining() == budget - reserve, "capture removed from available memory");
	CHECK(hgHeapWrittenTop() == IMAGE_END + reserve, "capture covered before malloc");
	uint32_t old;
	CHECK(sbrk_(0x100000 - SLACK, &old) && old == kTwo[1].start, "lower heap still first");
	CHECK(sbrk_(SLACK, &old), "fill lower heap");
	CHECK(sbrk_(0x1000, &old) && old == IMAGE_END + reserve, "upper heap begins after capture");
	CHECK(stats().used <= budget && stats().highWater <= budget, "combined usage bounded");
	CHECK(!hgHeapInitReserved(kTwo, 2, IMAGE_END, reserve, reserve), "no spare heap refused");
	CHECK(stats().total == 0, "failed reserve leaves no allocator");
	CHECK(!hgHeapInitReserved(kTwo, 2, kTwo[0].end - 32, budget, reserve), "reservation outside lent range refused");
	CHECK(!hgHeapInitReserved(kTwo, 2, 0xfffffff0, budget, reserve), "alignment wrap refused");
	CHECK(!hgHeapInitReserved(kTwo, 2, IMAGE_END, budget, reserve - 1), "unaligned reservation refused");
	CHECK(hgHeapInitReserved(kTwo, 2, IMAGE_END, budget, 0) == 2, "no capture preserves ordinary heap");
	CHECK(stats().used == 0 && hgHeapRemaining() == budget, "fresh session drops old reservation");
}

// "Would these requests be served": the answer must be what doing them gives,
// over one piece and over two, and it must change nothing.
static void t_plan(void)
{
	uint32_t old, left = 0;
	// two pieces of 1 MiB and 960 KiB: 1.2 MiB in one block is over either piece, though 1.9 MiB is obtainable
	hgHeapInit(kTwo, 2, IMAGE_END, 0);
	const uint32_t one[1] = {0x133000};
	CHECK(hgHeapRemaining() > 0x133000 && !hgHeapPlanFits(one, 1, &left), "a block over every piece is refused by the plan");
	CHECK(!sbrk_(0x134000, &old), "and by the heap");
	// two blocks of 768 KiB: the second starts the upper piece, and the 256 KiB left below are lost
	hgHeapInit(kTwo, 2, IMAGE_END, 0);
	const uint32_t two[2] = {0xC0000 - 16, 0xC0000 - 16};
	const uint32_t before = hgHeapRemaining();
	CHECK(hgHeapPlanFits(two, 2, &left), "two blocks of 768 KiB fit two pieces");
	CHECK(hgHeapRemaining() == before && stats().used == 0, "asking changes nothing");
	CHECK(left == 0xF0000 - 0xC0000, "left afterwards is the upper piece's rest, got %x", left);
	CHECK(sbrk_(0xC0000, &old) && sbrk_(0xC0000, &old) && hgHeapRemaining() == left, "doing it leaves what the plan said");
	// random layouts: the plan's answer is the heap's answer
	for (int round = 0; round < 2000; round++) {
		HomeGuestRange r[3];
		uint32_t at = HGA_LENT_HI_BASE;
		const uint32_t n = 1 + rnd() % 3;
		r[0].start = at; r[0].end = at + 0x20000 + (rnd() % 64) * 0x8000;
		uint32_t lo = 0x02480000;
		for (uint32_t i = 1; i < n; i++) {
			r[i].start = lo; r[i].end = lo + 0x8000 + (rnd() % 64) * 0x8000;
			lo = r[i].end + 0x10000;
		}
		if (!hgHeapInit(r, n, at + 0x10000, 0))
			continue;
		for (uint32_t k = rnd() % 3; k; k--)
			sbrk_(4096 * (1 + rnd() % 64), &old); // some heap in use already
		uint32_t sizes[5], count = 1 + rnd() % 5;
		for (uint32_t i = 0; i < count; i++)
			sizes[i] = 1 + rnd() % 0x90000;
		const uint32_t rem = hgHeapRemaining(), used = stats().used;
		const int says = hgHeapPlanFits(sizes, count, &left);
		CHECK(hgHeapRemaining() == rem && stats().used == used, "round %d: asking changed the heap", round);
		int did = 1;
		for (uint32_t i = 0; i < count && did; i++)
			did = sbrk_((intptr_t)((sizes[i] + 16u + 4095u) & ~4095u), &old);
		CHECK(says == did, "round %d: the plan said %d, the heap did %d", round, says, did);
		if (says)
			CHECK(hgHeapRemaining() == left, "round %d: left %x, the plan said %x", round, hgHeapRemaining(), left);
	}
}

int main(void)
{
	t_plan();
	t_order();
	t_jump();
	t_refuse();
	t_no_straddle();
	t_trim();
	t_written_top();
	t_overlap();
	t_budget();
	t_capture_reserve();
	t_random();
	if (fails)
		return 1;
	printf("heap core: order, jump with dlmalloc's correction, whole refusal, no straddle, trim, writtenTop, overlap, budget, 2000 random layouts, the plan question\n");
	return 0;
}
