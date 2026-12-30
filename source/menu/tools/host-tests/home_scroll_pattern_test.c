/* The scroll pattern (universal/home_guest/include/hgScrollPattern.h) on the host:
 * a model of what the screen hardware does with it (two tiled layers of 512 x 512
 * dots at their scroll, the front one added onto the other, each colour channel
 * stopping at 31, a capture of 256 x 192 dots), then the reading.
 *   - the ring holds every neighbouring pair once
 *   - every one of the 262,144 places of one layer is read back exactly, the other
 *     layer at a random place each time
 *   - 20,000 random places of both layers at once
 *   - a capture that is not the pattern is refused: a blank one, the layers not
 *     added (the front one alone), one dot of the grid wrong, the wrong layer order
 * Exit 0 and "PASS" only when all hold. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hgScrollPattern.h"

static uint8_t ring[64];
static uint16_t cap[256 * 192];
static uint32_t seed = 0x1b0c0de5u;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }

static uint16_t add(uint16_t p, uint16_t q)
{
	unsigned r = (p & 31u) + (q & 31u), g = ((p >> 5) & 31u) + ((q >> 5) & 31u), b = ((p >> 10) & 31u) + ((q >> 10) & 31u);
	if (r > 31u) r = 31u;
	if (g > 31u) g = 31u;
	if (b > 31u) b = 31u;
	return (uint16_t)(0x8000u | r | (g << 5) | (b << 10));   /* a capture sets the top bit */
}

static void capture(unsigned x1, unsigned y1, unsigned x2, unsigned y2, int blend)
{
	for (unsigned sy = 0; sy < 192; sy++)
		for (unsigned sx = 0; sx < 256; sx++) {
			const uint16_t front = hgSpColour(0, hgSpValue(ring, (x1 + sx) & 511u, (y1 + sy) & 511u));
			const uint16_t back = hgSpColour(1, hgSpValue(ring, (x2 + sx) & 511u, (y2 + sy) & 511u));
			cap[sy * 256 + sx] = blend ? add(front, back) : (uint16_t)(0x8000u | front);
		}
}

static int both(unsigned x1, unsigned y1, unsigned x2, unsigned y2)
{
	unsigned a = 999, b = 999, c = 999, d = 999;
	capture(x1, y1, x2, y2, 1);
	if (!hgSpDecode(cap, ring, 0, &a, &b) || !hgSpDecode(cap, ring, 1, &c, &d) || a != x1 || b != y1 || c != x2 || d != y2) {
		printf("FAIL: planted %u %u %u %u, read %u %u %u %u\n", x1, y1, x2, y2, a, b, c, d);
		return 0;
	}
	return 1;
}

int main(void)
{
	hgSpRing(ring);
	unsigned char seen[64] = {0};
	for (unsigned i = 0; i < 64; i++) {
		const unsigned pair = ring[i] * 8u + ring[(i + 1) & 63u];
		if (ring[i] > 7 || seen[pair]) { printf("FAIL: the ring repeats a pair at %u\n", i); return 1; }
		seen[pair] = 1;
	}
	for (unsigned v = 0; v <= HG_SP_CORNER; v++)
		for (unsigned w = 0; w <= HG_SP_CORNER; w++) {
			const uint16_t dot = add(hgSpColour(0, v), hgSpColour(1, w));
			if (hgSpRead(dot, 0) != v || hgSpRead(dot, 1) != w) { printf("FAIL: colours %u + %u do not come apart\n", v, w); return 1; }
		}
	unsigned long tried = 0;
	for (unsigned y = 0; y < 512; y++)
		for (unsigned x = 0; x < 512; x++, tried++)
			if (!both(x, y, rnd() & 511u, rnd() & 511u)) return 1;
	for (unsigned y = 0; y < 512; y += 3)
		for (unsigned x = 0; x < 512; x += 3, tried++)
			if (!both(rnd() & 511u, rnd() & 511u, x, y)) return 1;
	for (unsigned i = 0; i < 20000; i++, tried++)
		if (!both(rnd() & 511u, rnd() & 511u, rnd() & 511u, rnd() & 511u)) return 1;

	unsigned a, b, refused = 0;
	memset(cap, 0, sizeof cap);
	refused += !hgSpDecode(cap, ring, 0, &a, &b) && !hgSpDecode(cap, ring, 1, &a, &b);
	capture(100, 200, 300, 400, 0);                       /* not added: the back layer is not in the capture */
	refused += !hgSpDecode(cap, ring, 1, &a, &b);
	capture(100, 200, 300, 400, 1);
	cap[7 * 6 * 256 + 5 * 9] ^= 1u;                       /* one dot of the checked grid */
	refused += !hgSpDecode(cap, ring, 0, &a, &b);
	capture(17, 33, 250, 77, 1);
	for (unsigned i = 0; i < 256 * 192; i++)              /* the two layers' colours swapped */
		cap[i] = (uint16_t)(((cap[i] & 31u) << 10) | ((cap[i] >> 10) & 31u) | (((cap[i] >> 5) & 3u) << 7) | (((cap[i] >> 7) & 3u) << 5));
	refused += !(hgSpDecode(cap, ring, 0, &a, &b) && a == 17 && b == 33);
	if (refused != 4) { printf("FAIL: %u of 4 wrong captures refused\n", refused); return 1; }
	printf("PASS home_scroll_pattern_test: %lu places read back exactly, 4 of 4 wrong captures refused\n", tried);
	return 0;
}
