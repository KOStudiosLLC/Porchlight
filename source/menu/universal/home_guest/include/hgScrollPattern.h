/* The pattern a hardware Home visit reads the paused game's layer scroll from
 * (interface 2.5, section 6c). No hardware in this file: the same code runs on
 * the console and in tools/host-tests/home_scroll_pattern_test.c.
 *
 * A layer's scroll words cannot be read back. A tiled layer of 512 x 512 dots
 * shows, at the screen's dot (sx, sy), its own dot ((x + sx) & 511,
 * (y + sy) & 511), where (x, y) is what those words hold. So a layer whose
 * every dot says where it is, captured once, gives the two words exactly.
 *
 * The layer is 64 x 64 tiles of 8 x 8 dots. A tile's first dot is a corner
 * mark; its other 63 dots all carry one value, a << 3 | b, with a = S[tile
 * column] and b = S[tile row]. S is a ring of 64 numbers 0..7 in which every
 * neighbouring pair is found once, so two tiles side by side name the column
 * and two tiles one above the other name the row: 64 tile shapes do for 4,096
 * tiles. The corner mark's place inside the screen's first 8 x 8 dots gives
 * the scroll's low three bits.
 *
 * Two layers are read from one capture: layer 1 is added onto layer 2 (blend
 * control and blend alpha, both readable words), and the two keep to their own
 * bits of the colour: layer 1 red and the low two bits of green, layer 2 blue
 * and the next two bits of green. No sum carries.
 *
 * Nothing is taken on trust: after the place is read from three tiles, a grid
 * of dots across the whole capture must show exactly what that place predicts,
 * or the reading fails. */
#pragma once
#include <stdint.h>

#define HG_SP_CORNER 64u        /* a corner dot's value; data values are 0..63 */
#define HG_SP_TILES  64u        /* tile shapes a layer needs */

/* The ring: 0, 01, 02, .. 07, 1, 12, .. 17, 2, .. 7 (64 numbers). */
static inline void hgSpRing(uint8_t ring[64])
{
	unsigned n = 0;
	for (unsigned i = 0; i < 8; i++) {
		ring[n++] = (uint8_t)i;
		for (unsigned j = i + 1; j < 8; j++) {
			ring[n++] = (uint8_t)i;
			ring[n++] = (uint8_t)j;
		}
	}
}

/* The value of the layer's dot (x, y), each 0..511. */
static inline unsigned hgSpValue(const uint8_t ring[64], unsigned x, unsigned y)
{
	if (!(x & 7u) && !(y & 7u))
		return HG_SP_CORNER;
	return ((unsigned)ring[(x >> 3) & 63u] << 3) | ring[(y >> 3) & 63u];
}

/* The colour that carries value v (0..64) on layer 0 (the front one) or 1. */
static inline uint16_t hgSpColour(unsigned layer, unsigned v)
{
	return layer ? (uint16_t)(((v & 31u) << 10) | (((v >> 5) & 3u) << 7))
	             : (uint16_t)((v & 31u) | (((v >> 5) & 3u) << 5));
}

/* A captured dot back to the value of one layer; 255 when the dot is not a sum of two pattern colours. */
static inline unsigned hgSpRead(uint16_t dot, unsigned layer)
{
	unsigned r = dot & 31u, g = (dot >> 5) & 31u, b = (dot >> 10) & 31u;
	if (g > 15u)
		return 255u;
	unsigned v = layer ? (b | (((g >> 2) & 3u) << 5)) : (r | ((g & 3u) << 5));
	return v > HG_SP_CORNER ? 255u : v;
}

/* One layer's scroll words from a capture of 256 x 192 dots (cap[sy * 256 + sx]).
 * 1 and the two values, or 0 when the capture is not this pattern at any place. */
static inline int hgSpDecodeRows(const uint16_t *cap, const uint8_t ring[64], unsigned layer, unsigned *xOut, unsigned *yOut, unsigned rows)
{
	unsigned cx = 8, cy = 8, corners = 0;
	for (unsigned sy = 0; sy < 8; sy++)
		for (unsigned sx = 0; sx < 8; sx++)
			if (hgSpRead(cap[sy * 256 + sx], layer) == HG_SP_CORNER) {
				cx = sx;
				cy = sy;
				corners++;
			}
	if (corners != 1)
		return 0;
	const unsigned here = hgSpRead(cap[(cy + 1) * 256 + cx + 1], layer);
	const unsigned right = hgSpRead(cap[(cy + 1) * 256 + cx + 9], layer);
	const unsigned below = hgSpRead(cap[(cy + 9) * 256 + cx + 1], layer);
	if (here > 63u || right > 63u || below > 63u)
		return 0;
	unsigned tx = 64, ty = 64;
	for (unsigned i = 0; i < 64; i++) {
		if (ring[i] == (here >> 3) && ring[(i + 1) & 63u] == (right >> 3))
			tx = i;
		if (ring[i] == (here & 7u) && ring[(i + 1) & 63u] == (below & 7u))
			ty = i;
	}
	if (tx > 63u || ty > 63u)
		return 0;
	const unsigned x = (tx * 8u - cx) & 511u, y = (ty * 8u - cy) & 511u;
	for (unsigned sy = 0; sy < rows; sy += 7)
		for (unsigned sx = 0; sx < 256; sx += 5)
			if (hgSpRead(cap[sy * 256 + sx], layer) != hgSpValue(ring, (x + sx) & 511u, (y + sy) & 511u))
				return 0;
	*xOut = x;
	*yOut = y;
	return 1;
}
/* The same from a whole screen's capture. */
static inline int hgSpDecode(const uint16_t *cap, const uint8_t ring[64], unsigned layer, unsigned *xOut, unsigned *yOut)
{
	return hgSpDecodeRows(cap, ring, layer, xOut, yOut, 192u);
}
