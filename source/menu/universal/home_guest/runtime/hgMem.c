// memcpy, memmove and memset for a hardware guest: eight words at a time. The C library's own (thumb, one word at a
// time) make a separate trip to main memory for every word they write; a console's memory takes a burst of eight in
// about a third of that. Home copies and clears several megabytes while it starts. The same results for every
// alignment and overlap; what a caller could rely on in video memory (whole words in order, bytes at the odd ends)
// is as before. Host test: tools/host-tests/home_guest_mem_test.py
#include <stddef.h>
#include <stdint.h>

typedef uint32_t __attribute__((may_alias)) word;
#if defined(HG_MEM_TEST)
#define NAME(f) hgTest_##f
void hgTestCopy(void *dst, const void *src, size_t size);
void hgTestFill(void *dst, uint32_t value, size_t size);
#define BLOCKS_COPY hgTestCopy
#define BLOCKS_FILL hgTestFill
#define ARM
#elif defined(HOME_GUEST_HW)
#define NAME(f) f
extern void armCopyMem32(void *dst, const void *src, size_t size);          // calico: ldm and stm of eight, the rest word by word
extern void armFillMem32(void *dst, uint32_t value, size_t size);
#define BLOCKS_COPY armCopyMem32
#define BLOCKS_FILL armFillMem32
#define ARM __attribute__((target("arm"), optimize("O2", "no-tree-loop-distribute-patterns")))
#endif

#ifdef NAME
#define LOW(p) ((uintptr_t)(p) & 3u)

ARM void *NAME(memcpy)(void *restrict dst, const void *restrict src, size_t n)
{
	uint8_t *d = dst;
	const uint8_t *s = src;
	if (n >= 16u && LOW(d) == LOW(s)) {
		for (; LOW(d); --n) *d++ = *s++;
		const size_t words = n & ~(size_t)3u;
		BLOCKS_COPY(d, s, words);                       // (forwards: right for a target below its source, too)
		d += words, s += words, n &= 3u;
	}
	while (n--) *d++ = *s++;
	return dst;
}

ARM void *NAME(memmove)(void *dst, const void *src, size_t n)
{
	if ((uintptr_t)dst - (uintptr_t)src >= n) return NAME(memcpy)(dst, src, n);     // below the source, or clear of it
	uint8_t *d = (uint8_t *)dst + n;
	const uint8_t *s = (const uint8_t *)src + n;
	if (n >= 16u && LOW(d) == LOW(s)) {
		for (; LOW(d); --n) *--d = *--s;
		for (; n >= 4u; n -= 4u) { d -= 4, s -= 4; *(word *)d = *(const word *)s; }
	}
	while (n--) *--d = *--s;
	return dst;
}

ARM void *NAME(memset)(void *dst, int value, size_t n)
{
	uint8_t *d = dst;
	const uint8_t v = (uint8_t)value;
	if (n >= 16u) {
		for (; LOW(d); --n) *d++ = v;
		const size_t words = n & ~(size_t)3u;
		BLOCKS_FILL(d, v * 0x01010101u, words);
		d += words, n &= 3u;
	}
	while (n--) *d++ = v;
	return dst;
}
#endif
