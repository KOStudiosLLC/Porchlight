// homeBoxArtPixels.h — one-shot RGBA8 -> RGB555 Home box-art field builder.
//
// Mirrors the boxArtColorDeband == false path of
// ThemeTextures::drawBoxArt() exactly (including the alphablend rounding and
// bit-15 handling from graphics/color.cpp). Home owns the decoded PNG bytes,
// the 256x192 background snapshot and the output buffer; this header only
// converts. No allocation, no aliasing, no state.
//
// Lifetime/alias contract (caller-guaranteed):
//  - rgba, background, out are separate, non-overlapping storage for the
//    duration of the call. out is never read; rgba/background are read-only.
//  - background uses the top-screen framebuffer stride of 256 u16 pixels per
//    row and must hold at least 256*192 pixels; the box art is composited
//    against it centered at x0=(256-width)/2, y0=(192-height)/2.
//  - colorTable is optional; when non-null it has 32768 entries.
//  - gameCaseFront() copies the output synchronously; otherwise the caller
//    copies out into its framebuffer before this scope ends.
#ifndef HOME_BOX_ART_PIXELS_H
#define HOME_BOX_ART_PIXELS_H

#include <stddef.h>
#include <stdint.h>

static inline uint16_t homeBoxArtAlphaBlend(uint16_t fg, uint16_t bg, uint8_t alpha) {
	// Verbatim graphics/color.cpp alphablend(): u16 lanes, (v+1+(v>>8))>>8
	// rounding clamped to 255, BIT(15) set.
	uint16_t out_r = (uint16_t)((fg & 31u) * alpha + (bg & 31u) * (255u - alpha));
	uint16_t out_g = (uint16_t)(((fg >> 5) & 31u) * alpha + ((bg >> 5) & 31u) * (255u - alpha));
	uint16_t out_b = (uint16_t)(((fg >> 10) & 31u) * alpha + ((bg >> 10) & 31u) * (255u - alpha));
	out_r = (out_r + 1 + (out_r >> 8)) >> 8; if (out_r > 255) out_r = 255;
	out_g = (out_g + 1 + (out_g >> 8)) >> 8; if (out_g > 255) out_g = 255;
	out_b = (out_b + 1 + (out_b >> 8)) >> 8; if (out_b > 255) out_b = 255;
	return (uint16_t)(0x8000u | (out_b << 10) | (out_g << 5) | out_r);
}

// Returns false (before touching out) on null required pointers, dimensions
// outside 1..256 x 1..192, or any short rgba/background/output extent.
// Never resizes or clips an unsupported image.
static inline bool homeBoxArtPixels(const uint8_t *rgba, size_t rgbaBytes,
                                   unsigned width, unsigned height,
                                   const uint16_t *background, size_t backgroundPixels,
                                   const uint16_t *colorTable,
                                   uint16_t *out, size_t outPixels) {
	if (rgba == NULL || background == NULL || out == NULL) return 0;
	if (width == 0u || width > 256u || height == 0u || height > 192u) return 0;
	const size_t pixels = (size_t)width * (size_t)height;
	if (rgbaBytes < pixels * 4u) return 0;
	if (outPixels < pixels) return 0;
	if (backgroundPixels < 256u * 192u) return 0;

	const unsigned x0 = (256u - width) / 2u;
	const unsigned y0 = (192u - height) / 2u;
	for (size_t i = 0; i < pixels; i++) {
		const uint8_t a = rgba[i * 4u + 3u];
		uint16_t color = (uint16_t)((rgba[i * 4u] >> 3) | ((rgba[i * 4u + 1u] >> 3) << 5) |
		                            ((rgba[i * 4u + 2u] >> 3) << 10) | 0x8000u);
		if (colorTable != NULL) color = (uint16_t)(colorTable[color % 0x8000u] | 0x8000u);
		if (a == 255u) {
			out[i] = color;
		} else {
			const unsigned row = (unsigned)(i / width);
			const unsigned col = (unsigned)(i % width);
			out[i] = homeBoxArtAlphaBlend(color, background[(y0 + row) * 256u + x0 + col], a);
		}
	}
	return 1;
}

#endif // HOME_BOX_ART_PIXELS_H
