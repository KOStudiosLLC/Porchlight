//#include <string.h> // memcmp
#include <stddef.h> // NULL
#include <nds/ndstypes.h>
//#include <limits.h>
#include "find.h"

// (memcmp is slower)
//#define memcmp __builtin_memcmp

//#define TABLE_SIZE (UCHAR_MAX + 1) // 256

extern inline u32* findOffset(const u32* start, u32 dataLen, const u32* find, u32 findLen);
extern inline u32* findOffsetBackwards(const u32* start, u32 dataLen, const u32* find, u32 findLen);
extern inline u16* findOffsetThumb(const u16* start, u32 dataLen, const u16* find, u32 findLen);
extern inline u16* findOffsetBackwardsThumb(const u16* start, u32 dataLen, const u16* find, u32 findLen);

/*
*   Goes over blocks of eight words up to the first that has @word in it; returns that block, or the end.
*   A game's whole main program is searched dozens of times at a first start. Read one by one, each word costs a new
*   access to main RAM; eight at once are one access.
*/
__attribute__((naked, noinline, target("arm"))) static const u32* skipWithout(const u32* at, u32 blocks, u32 word) {
	asm volatile(
		"push	{r4-r10}\n"
		"1:	subs	r1, r1, #1\n"
		"bmi	2f\n"
		"ldmia	r0!, {r3-r10}\n"
		"cmp	r3, r2\n"
		"cmpne	r4, r2\n"
		"cmpne	r5, r2\n"
		"cmpne	r6, r2\n"
		"cmpne	r7, r2\n"
		"cmpne	r8, r2\n"
		"cmpne	r9, r2\n"
		"cmpne	r10, r2\n"
		"bne	1b\n"
		"sub	r0, r0, #32\n"
		"2:	pop	{r4-r10}\n"
		"bx	lr\n"
	);
}

/*
*   Look for @find and return the position of it.
*   Brute Force algorithm
*/
u32* memsearch32(const u32* start, u32 dataSize, const u32* find, u32 findSize, bool forward) {
	u32 dataLen = dataSize/sizeof(u32);
	u32 findLen = findSize/sizeof(u32);

	const u32* end = forward ? (start + dataLen) : (start - dataLen);
	const bool blocks = forward && findLen && !((u32)start & 3);
	for (u32* addr = (u32*)start; addr != end; forward ? ++addr : --addr) {
		if (blocks && !((addr - start) & 7)) {
			addr = (u32*)skipWithout(addr, (end - addr) >> 3, find[0]);
			if (addr == end) break;
		}
		bool found = true;
		for (u32 j = 0; j < findLen; ++j) {
			if (addr[j] != find[j]) {
				found = false;
				break;
			}
		}
		if (found) {
			return (u32*)addr;
		}
	}
	return NULL;
}
u32* memsearch32_2(const u32* start, u32 dataSize, const u32* find, const u32* find2, u32 findSize, bool forward) {
	u32 dataLen = dataSize/sizeof(u32);
	u32 findLen = findSize/sizeof(u32);

	const u32* end = forward ? (start + dataLen) : (start - dataLen);
	for (u32* addr = (u32*)start; addr != end; forward ? ++addr : --addr) {
		bool found = true;
		for (u32 j = 0; j < findLen; ++j) {
			if (addr[j] != find[j] && addr[j] != find2[j]) {
				found = false;
				break;
			}
		}
		if (found) {
			return (u32*)addr;
		}
	}
	return NULL;
}
u32* memsearch32_3(const u32* start, u32 dataSize, const u32* find, const u32* find2, const u32* find3, u32 findSize, bool forward) {
	u32 dataLen = dataSize/sizeof(u32);
	u32 findLen = findSize/sizeof(u32);

	const u32* end = forward ? (start + dataLen) : (start - dataLen);
	for (u32* addr = (u32*)start; addr != end; forward ? ++addr : --addr) {
		bool found = true;
		for (u32 j = 0; j < findLen; ++j) {
			if (addr[j] != find[j] && addr[j] != find2[j] && addr[j] != find3[j]) {
				found = false;
				break;
			}
		}
		if (found) {
			return (u32*)addr;
		}
	}
	return NULL;
}
/* The same for halfwords, sixteen of them in a block of eight words. */
__attribute__((naked, noinline, target("arm"))) static const u16* skipWithout16(const u16* at, u32 blocks, u32 twice) {
	asm volatile(
		".syntax unified\n"
		"push	{r4-r10}\n"
		"1:	subs	r1, r1, #1\n"
		"bmi	2f\n"
		"ldmia	r0!, {r3-r10}\n"
		"eor	r3, r3, r2\n"
		"eor	r4, r4, r2\n"
		"eor	r5, r5, r2\n"
		"eor	r6, r6, r2\n"
		"eor	r7, r7, r2\n"
		"eor	r8, r8, r2\n"
		"eor	r9, r9, r2\n"
		"eor	r10, r10, r2\n"
		"lsls	r12, r3, #16\n"
		"lsrsne	r12, r3, #16\n"
		"lslsne	r12, r4, #16\n"
		"lsrsne	r12, r4, #16\n"
		"lslsne	r12, r5, #16\n"
		"lsrsne	r12, r5, #16\n"
		"lslsne	r12, r6, #16\n"
		"lsrsne	r12, r6, #16\n"
		"lslsne	r12, r7, #16\n"
		"lsrsne	r12, r7, #16\n"
		"lslsne	r12, r8, #16\n"
		"lsrsne	r12, r8, #16\n"
		"lslsne	r12, r9, #16\n"
		"lsrsne	r12, r9, #16\n"
		"lslsne	r12, r10, #16\n"
		"lsrsne	r12, r10, #16\n"
		"bne	1b\n"
		"sub	r0, r0, #32\n"
		"2:	pop	{r4-r10}\n"
		"bx	lr\n"
	);
}
u16* memsearch16(const u16* start, u32 dataSize, const u16* find, u32 findSize, bool forward) {
	u32 dataLen = dataSize/sizeof(u16);
	u32 findLen = findSize/sizeof(u16);

	const u16* end = forward ? (start + dataLen) : (start - dataLen);
	const bool blocks = forward && findLen;
	for (u16* addr = (u16*)start; addr != end; forward ? ++addr : --addr) {
		if (blocks && !((u32)addr & 31)) {
			addr = (u16*)skipWithout16(addr, (end - addr) >> 4, find[0]*0x10001);
			if (addr == end) break;
		}
		bool found = true;
		for (u32 j = 0; j < findLen; ++j) {
			if (addr[j] != find[j]) {
				found = false;
				break;
			}
		}
		if (found) {
			return (u16*)addr;
		}
	}
	return NULL;
}
u16* memsearch16_4(const u16* start, u32 dataSize, const u16* find, const u16* find2, const u16* find3, const u16* find4, u32 findSize, bool forward) {
	u32 dataLen = dataSize/sizeof(u16);
	u32 findLen = findSize/sizeof(u16);

	const u16* end = forward ? (start + dataLen) : (start - dataLen);
	for (u16* addr = (u16*)start; addr != end; forward ? ++addr : --addr) {
		bool found = true;
		for (u32 j = 0; j < findLen; ++j) {
			if (addr[j] != find[j] && addr[j] != find2[j] && addr[j] != find3[j] && addr[j] != find4[j]) {
				found = false;
				break;
			}
		}
		if (found) {
			return (u16*)addr;
		}
	}
	return NULL;
}

/*
*   Boyer-Moore Horspool algorithm
*/
/*u8* memsearch(const u8* start, u32 dataSize, const u8* find, u32 findSize) {
	u32 dataLen = dataSize/sizeof(u8);
	u32 findLen = findSize/sizeof(u8);

	u32 table[TABLE_SIZE];

	// Preprocessing
	for (u32 i = 0; i < TABLE_SIZE; ++i) {
		table[i] = findLen;
	}
	for (u32 i = 0; i < findLen - 1; ++i) {
		table[find[i]] = findLen - i - 1;
	}

	// Searching
	u32 j = 0;
	while (j <= dataLen - findLen) {
		u8 c = start[j + findLen - 1];
		if (find[findLen - 1] == c && memcmp(find, start + j, findLen - 1) == 0) {
			return (u8*)start + j;
		}
		j += table[c];
	}

	return NULL;
}*/

/*
*   Quick Search algorithm
*/
/*u8* memsearch(const u8* start, u32 dataSize, const u8* find, u32 findSize) {
	u32 dataLen = dataSize/sizeof(u8);
	u32 findLen = findSize/sizeof(u8);

	u32 table[TABLE_SIZE];

	// Preprocessing
	for (u32 i = 0; i < TABLE_SIZE; ++i) {
		table[i] = findLen + 1;
	}
	for (u32 i = 0; i < findLen; ++i) {
		table[find[i]] = findLen - i;
	}

	// Searching
	u32 j = 0;
	while (j <= dataLen - findLen) {
		if (memcmp(find, start + j, findLen) == 0) {
			return (u8*)start + j;
		}
		j += table[start[j + findLen]];
	}

	return NULL;
}*/
