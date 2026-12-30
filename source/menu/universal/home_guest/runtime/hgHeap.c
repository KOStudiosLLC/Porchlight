// Guest Home heap: newlib's malloc over the lent memory the supervisor hands
// out for one Home session (STUDY-A section 5, "two-region heap").
//
// The regions are the boot block's lent ranges: the tail of lent_hi after the
// image's own span (data run copy, BSS, stacks) and the lent_lo ranges (the
// low card cache minus the supervisor's 512 KiB). The ABI allows up to 8
// ranges (a carved-out DTCM window splits one), so the heap takes a list.
//
// newlib's malloc (dlmalloc 2.6) grows through _sbrk_r. Its rules decide the
// policy here:
//  - It accepts a new sbrk block at a HIGHER address than its current top as a
//    non-contiguous extension (it fences the gap off), but treats a LOWER one
//    as "a foreign sbrk killed our space" and gives up. So regions are used in
//    ascending address order: lent_lo first, then lent_hi. Never backwards.
//  - After a non-contiguous block it asks for a correction of up to one page
//    plus alignment, and assumes that correction is contiguous. So a block that
//    starts a region is only handed out when the region also holds
//    HG_HEAP_JUMP_SLACK more bytes; the correction then always fits.
//
// Fail-soft, no silent partial allocation: a request is served whole from one
// region or refused whole (ENOMEM, malloc returns NULL, counted). A block never
// straddles two regions and never leaves memory the boot block lent.
//
// ABI 2.2: the heap also keeps to the guest's own budget (header.heapBudgetBytes,
// HG_HEAP_BUDGET_BYTES): the regions are cut, in the order the heap uses them,
// to that many bytes in all, so a guest that wants more gets NULL (counted)
// rather than a byte past what it declared. The supervisor's write window is
// the hardware's version of the same bound.
//
// The core below is plain arithmetic on 32-bit addresses (it never touches the
// memory), so tools/host-tests/home_guest_heap_test.c runs it on the host.
#include <stdint.h>
#include <stddef.h>
#include "homeGuestAbi.h"
#include "homeGuestRuntime.h"

#define HG_HEAP_ALIGN       8u
#define HG_HEAP_JUMP_SLACK  (4096u + 64u) // dlmalloc's page correction plus alignment, rounded up

typedef struct HgHeapRegion {
	uint32_t base, end, brk;
} HgHeapRegion;

static HgHeapRegion s_reg[HGA_LENT_MAX];
static uint32_t s_whole;      // the end the last piece had before hgHeapEndsAt, 0: it has it
static uint32_t s_count;      // regions in s_reg, ascending by address
static uint32_t s_cur;        // the region sbrk extends
static uint32_t s_curStarted; // s_cur has handed out bytes (a request there is contiguous)
static uint32_t s_total, s_used, s_high, s_fail, s_largestFail;
static uint32_t s_top;        // the highest break any region reached: nothing above it was handed out

static uint32_t hgAlignUp(uint32_t v, uint32_t a) { return (v + a - 1) & ~(a - 1); }

uint32_t hgHeapInit(const HomeGuestRange *lent, uint32_t count, uint32_t imageLentEnd, uint32_t budget)
{
	s_count = s_cur = s_curStarted = s_whole = 0;
	s_total = s_used = s_high = s_fail = s_largestFail = 0;
	s_top = 0;
	if (count > HGA_LENT_MAX)
		count = HGA_LENT_MAX;

	for (uint32_t i = 0; i < count; i++) {
		uint32_t base = lent[i].start, end = lent[i].end;
		if (i == 0) {
			// lent[0] begins with the image's own span; the heap gets the rest.
			uint32_t tail = hgAlignUp(imageLentEnd, 32);
			if (tail > base)
				base = tail;
		}
		if (base >= end)
			continue;
		// insert, keeping ascending order
		uint32_t j = s_count++;
		while (j > 0 && s_reg[j - 1].base > base) {
			s_reg[j] = s_reg[j - 1];
			j--;
		}
		s_reg[j] = (HgHeapRegion){ base, end, base };
		s_total += end - base;
	}

	// Overlapping ranges are a broken boot block: no heap at all rather than a
	// heap that hands out the same bytes twice. (The start-up rejects such a
	// boot block before it gets here; this keeps the heap safe on its own.)
	for (uint32_t i = 1; i < s_count; i++) {
		if (s_reg[i].base < s_reg[i - 1].end) {
			s_count = 0;
			s_total = 0;
			break;
		}
	}

	// The budget (0 = none): the regions, lowest first, cut to `budget` bytes.
	if (budget && s_total > budget) {
		uint32_t left = budget & ~(HG_HEAP_ALIGN - 1), kept = 0;
		for (uint32_t i = 0; i < s_count; i++) {
			uint32_t size = s_reg[i].end - s_reg[i].base;
			if (size > left)
				size = left;
			left -= size;
			if (size) {
				s_reg[kept] = (HgHeapRegion){ s_reg[i].base, s_reg[i].base + size, s_reg[i].base };
				kept++;
			}
		}
		s_count = kept;
		s_total = budget & ~(HG_HEAP_ALIGN - 1);
	}
	return s_count;
}

uint32_t hgHeapInitReserved(const HomeGuestRange *lent, uint32_t count, uint32_t imageLentEnd,
                           uint32_t budget, uint32_t reserve)
{
	if (!reserve)
		return hgHeapInit(lent, count, imageLentEnd, budget);
	const uint32_t base = hgAlignUp(imageLentEnd, 32);
	if (!count || !lent || base < imageLentEnd || base < lent[0].start || base > lent[0].end ||
	    (reserve & 31u) || reserve > lent[0].end - base || (budget && reserve >= budget))
		return hgHeapInit(NULL, 0, 0, 0);
	const uint32_t regions = hgHeapInit(lent, count, base + reserve, budget ? budget - reserve : 0);
	if (!regions)
		return 0;
	s_total += reserve;
	s_used = s_high = reserve;
	s_top = base + reserve;
	return regions;
}

// Returns 1 and the old break in *old, or 0 (ENOMEM) with nothing changed.
int hgHeapSbrkCore(intptr_t incr, uint32_t *old)
{
	if (!s_count) {
		if (incr > 0)
			goto refuse;
		return 0;
	}
	HgHeapRegion *r = &s_reg[s_cur];

	if (incr == 0) {
		*old = r->brk;
		return 1;
	}

	if (incr < 0) {
		// dlmalloc's trim: give bytes back at the top of the current region
		uint32_t dec = (uint32_t)(-incr);
		if (r->brk - r->base < dec)
			return 0; // not an allocation failure: nothing counted
		*old = r->brk;
		r->brk -= dec;
		s_used -= dec;
		return 1;
	}

	uint32_t need = (uint32_t)incr;
	if (need > s_total)
		goto refuse;

	// Contiguous growth of the region already in use.
	if (s_curStarted && r->end - r->brk >= need) {
		*old = r->brk;
		r->brk += need;
		goto served;
	}

	// Start a region: the current one if nothing was taken from it yet, else the
	// next higher one that holds the request plus dlmalloc's correction.
	for (uint32_t i = s_curStarted ? s_cur + 1 : s_cur; i < s_count; i++) {
		HgHeapRegion *n = &s_reg[i];
		if (n->end - n->brk >= need + HG_HEAP_JUMP_SLACK) {
			s_cur = i;
			s_curStarted = 1;
			*old = n->brk;
			n->brk += need;
			goto served;
		}
	}

refuse:
	s_fail++;
	if ((uint32_t)incr > s_largestFail)
		s_largestFail = (uint32_t)incr;
	return 0;

served:
	s_used += need;
	if (s_used > s_high)
		s_high = s_used;
	if (s_reg[s_cur].brk > s_top)
		s_top = s_reg[s_cur].brk;
	return 1;
}

// The report's writtenTop (ABI 2.1, section 3): no byte the heap handed out
// lies at or above it. Regions are used in ascending address order and a
// trim never lowers it, so every heap byte ever written is below. With
// nothing handed out it is the lowest region's base; with no heap, 0 ("not
// said": the supervisor then empties every lent slot).
uint32_t hgHeapWrittenTop(void)
{
	if (!s_count)
		return 0;
	return s_top ? s_top : s_reg[0].base;
}

// What `fake_heap_end - sbrk(0)` should say: every byte the heap can still hand out.
uint32_t hgHeapRemaining(void)
{
	if (!s_count)
		return 0;
	uint32_t left = s_reg[s_cur].end - s_reg[s_cur].brk;
	for (uint32_t i = s_cur + 1; i < s_count; i++)
		left += s_reg[i].end - s_reg[i].base;
	return left;
}

// The last piece ends at `to` for now, 0: where it did. What is lent from there on nobody hands out. 0 is returned when some of that is in use.
int hgHeapEndsAt(uint32_t to)
{
	HgHeapRegion *const r = s_count ? &s_reg[s_count - 1] : 0;
	if (!r || (to && to < r->brk))
		return 0;
	if (s_whole)
		r->end = s_whole;
	s_whole = 0;
	if (to && to < r->end) {
		s_whole = r->end;
		r->end = to;
	}
	return 1;
}

// Would these requests, made in this order from now, all be served? The same
// arithmetic as hgHeapSbrkCore on a copy of the pieces, changing nothing: a
// request is served whole from the piece in use or starts the next higher piece
// that holds it (the rest of the piece left behind is lost to the heap), so
// "the total still obtainable" does not answer this over more than one piece.
// Each size is rounded up as malloc asks the heap for it (a page, plus the
// correction of a jump). leftAfter: the bytes still obtainable afterwards.
// Says nothing of free blocks inside malloc's own lists: it can only be too strict.
int hgHeapPlanFits(const uint32_t *sizes, uint32_t n, uint32_t *leftAfter)
{
	if (!s_count)
		return 0;
	uint32_t cur = s_cur, started = s_curStarted, brk = s_reg[s_cur].brk;
	for (uint32_t k = 0; k < n; k++) {
		const uint32_t need = hgAlignUp(sizes[k] + 16u, 4096u);
		if (need < sizes[k])
			return 0;
		if (started && s_reg[cur].end - brk >= need) {
			brk += need;
			continue;
		}
		uint32_t i = started ? cur + 1 : cur;
		for (; i < s_count; i++) {
			const uint32_t at = i == cur ? brk : s_reg[i].brk;
			if (s_reg[i].end - at >= need + HG_HEAP_JUMP_SLACK) {
				cur = i;
				started = 1;
				brk = at + need;
				break;
			}
		}
		if (i >= s_count)
			return 0;
	}
	if (leftAfter) {
		uint32_t left = s_reg[cur].end - brk;
		for (uint32_t i = cur + 1; i < s_count; i++)
			left += s_reg[i].end - s_reg[i].base;
		*leftAfter = left;
	}
	return 1;
}

void hgHeapGetStats(HgHeapStats *out)
{
	out->total = s_total;
	out->used = s_used;
	out->highWater = s_high;
	out->failures = s_fail;
	out->largestFailed = s_largestFail;
	out->regions = s_count;
	uint32_t touched = 0;
	for (uint32_t i = 0; i < s_count; i++)
		touched += s_reg[i].brk != s_reg[i].base;
	out->regionsTouched = touched;
}

#ifndef HG_HEAP_HOST_TEST
// ---------------------------------------------------------------------------
// newlib glue (ARM only)
// ---------------------------------------------------------------------------
#include <errno.h>
#include <reent.h>

// libsysbase's malloc_vars.o: the menu reads fake_heap_end - sbrk(0) as "free
// heap" (navCatalogue.cpp, navTrace.cpp, gameCover.cpp). Kept honest: it is
// always the current break plus every byte the heap can still hand out.
extern char *fake_heap_start, *fake_heap_end;

void hgHeapPublishEnd(void)
{
	uint32_t brk = s_count ? s_reg[s_cur].brk : 0;
	fake_heap_start = (char *)(uintptr_t)(s_count ? s_reg[0].base : 0);
	fake_heap_end = (char *)(uintptr_t)(brk + hgHeapRemaining());
}

// ABI 2.8, section 3c: the memory of a program that owns all of it is moved out only as far as the heap reaches.
static bool there(void)
{
	static uint32_t region = ~0u, end; // the region in use is there up to end
	const HomeGuestBoot *b = hgBoot();
	if (!b || b->bytes < offsetof(HomeGuestBoot, lend) + sizeof(b->lend) || !b->lend)
		return true;
	if (region != s_cur) {
		region = s_cur;
		end = 0;
	}
	if (s_reg[s_cur].brk > end)
		end = ((HomeGuestLend)(uintptr_t)b->lend)(s_reg[s_cur].brk);
	return end != 0;
}

// Replaces libsysbase's weak _sbrk_r (sbrk.o), which would hand out
// [__end__, fake_heap_end): one linker-defined range, wrong for a guest.
void *_sbrk_r(struct _reent *ptr, ptrdiff_t incr)
{
	uint32_t old;
	bool ok = hgHeapSbrkCore((intptr_t)incr, &old);
	if (ok && incr > 0 && !there()) {
		uint32_t unused;
		hgHeapSbrkCore(-(intptr_t)incr, &unused);
		s_fail++;
		ok = false;
	}
	if (!ok) {
		ptr->_errno = ENOMEM;
		return (void *)-1;
	}
	hgHeapPublishEnd();
	return (void *)(uintptr_t)old;
}

// The two largest free blocks in malloc's lists. A visit that has once needed much never gives that back to the regions: what is free then lies in
// these, and one who looks at the regions alone believes that there is nothing. The top block is not among them.
extern void *__malloc_av_[]; // dlmalloc's bins: a chunk's size is at 4, its next one at 8
void __malloc_lock(struct _reent *), __malloc_unlock(struct _reent *);
static void holes(uint32_t *first, uint32_t *second)
{
	uint32_t a = 0, b = 0;
	__malloc_lock(_REENT);
	for (uint32_t i = 1; i < 128; i = i < 64 ? 64 : i + 1) { // from 512 bytes on; and 1, where the rest of the hole lies that was cut last, however large
		const uintptr_t bin = (uintptr_t)__malloc_av_ + i * 8;
		for (uintptr_t c = *(const uint32_t *)(bin + 8); c && c != bin; c = *(const uint32_t *)(c + 8)) {
			const uint32_t size = *(const uint32_t *)(c + 4) & ~3u;
			if (size > a) {
				b = a;
				a = size;
			} else if (size > b)
				b = size;
		}
	}
	__malloc_unlock(_REENT);
	*first = a;
	*second = b;
}

int hgHeapSpare(uint32_t bytes, uint32_t *left)
{
	uint32_t a, b, untouched = 0;
	holes(&a, &b);
	if (bytes && a >= bytes + 16u) {
		const uint32_t rest = a - bytes - 16u;
		hgHeapPlanFits(0, 0, &untouched);
		*left = rest > b ? rest : b;
		if (untouched > *left)
			*left = untouched;
		return HG_SPARE_HOLE;
	}
	if (!hgHeapPlanFits(&bytes, bytes ? 1 : 0, &untouched))
		return HG_SPARE_NONE;
	*left = untouched > a ? untouched : a;
	return HG_SPARE_NEW;
}
#endif
