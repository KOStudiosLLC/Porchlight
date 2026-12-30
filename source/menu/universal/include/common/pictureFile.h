#pragma once
// A theme's 256x192 background from its file in memory, as the menu's Texture makes it (graphics/Texture.cpp): .grf packed or
// with 16 colours, .png, .bmp with 16 bits or 16 colours. For whoever needs its colours and not the menu's textures. No card,
// no screen: also runs on a desk (tests/theme_ground.cpp).
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <vector>
#include "common/lodepng.h"

namespace PictureFile {
constexpr uint32_t Dots = 256 * 192;
inline uint32_t word(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }
inline uint16_t mapped(uint16_t v, const uint16_t *table) { return table ? table[v & 0x7FFF] | (v & 0x8000) : v; }
// a bitmap's dot, blue below; the key colour is a hole
inline uint16_t dot(uint16_t v, const uint16_t *table) {
	if ((v & 0x7FFF) == 0x7C1F) return 0;
	return mapped((v >> 10 & 31) | (v & 31 << 5) | (v & 31) << 10 | 0x8000, table);
}
// The console's own packing: a flag byte for eight pieces, each a byte or a copy from before.
inline bool unpack(const uint8_t *in, const uint8_t *end, uint8_t *out, uint32_t room) {
	uint32_t at = 0;
	while (at < room) {
		if (in >= end) return false;
		for (int flags = *in++, k = 0; k < 8 && at < room; ++k, flags <<= 1) {
			if (!(flags & 0x80)) {
				if (in >= end) return false;
				out[at++] = *in++;
				continue;
			}
			if (end - in < 2) return false;
			const uint32_t back = ((in[0] & 15) << 8 | in[1]) + 1;
			uint32_t left = (in[0] >> 4) + 3;
			in += 2;
			if (back > at) return false;
			for (; left && at < room; --left, ++at) out[at] = out[at - back];
		}
	}
	return true;
}
inline void sixteen(const uint8_t *dots, const uint16_t *colours, bool highFirst, uint16_t *out) {
	for (uint32_t i = 0; i < Dots; i += 2) {
		const uint8_t two = dots[i / 2];
		out[i] = colours[highFirst ? two >> 4 : two & 15];
		out[i + 1] = colours[highFirst ? two & 15 : two >> 4];
	}
}
// out: 256x192 dots. false: not one of these, or cut short.
inline bool read(const uint8_t *in, uint32_t bytes, uint16_t *out, const uint16_t *table) {
	uint16_t colours[16] = {0};
	if (bytes < 64) return false;
	if (!memcmp(in, "\x89PNG", 4)) {
		if (memcmp(in + 16, "\0\0\1\0\0\0\0\xC0", 8)) return false;   // 256 and 192, before it is unpacked: another size may not fit in memory
		std::vector<unsigned char> image;
		unsigned w = 0, h = 0;
		if (lodepng::decode(image, w, h, in, bytes) || w != 256 || h != 192) return false;
		for (uint32_t i = 0; i < Dots; ++i) {
			const unsigned char *c = &image[i * 4];
			out[i] = c[3] == 0xFF ? dot((c[0] >> 3) << 10 | (c[1] >> 3) << 5 | c[2] >> 3, table) : 0;
		}
		return true;
	}
	if (in[0] == 'B' && in[1] == 'M') {
		const uint32_t from = word(in + 10), head = word(in + 14), depth = in[28] | in[29] << 8, row = 256 * depth / 8;
		if (word(in + 18) != 256 || word(in + 22) != 192 || (depth != 16 && depth != 4) || from > bytes || bytes - from < row * 192) return false;
		if (depth == 4) {
			const uint32_t used = word(in + 46), n = used && used < 16 ? used : 16;
			if (14 + head + n * 4 > bytes || head > bytes) return false;
			for (uint32_t i = 0; i < n; ++i) {
				const uint32_t c = word(in + 14 + head + i * 4);
				const auto five = [](uint32_t v) { return uint16_t(lroundf((v & 0xFF) * 31 / 255.0f) & 31); };
				colours[i] = mapped(0x8000 | five(c) << 10 | five(c >> 8) << 5 | five(c >> 16), table);
			}
		}
		for (uint32_t y = 0; y < 192; ++y) {
			const uint8_t *p = in + from + (191 - y) * row;
			for (uint32_t x = 0; x < 256; ++x)
				out[y * 256 + x] = depth == 16 ? dot(p[x * 2] | p[x * 2 + 1] << 8, table) : colours[x & 1 ? p[x / 2] & 15 : p[x / 2] >> 4];
		}
		return true;
	}
	if (memcmp(in, "RIFF", 4) || memcmp(in + 8, "GRF HDR ", 8) || memcmp(in + 36, "GFX ", 4)) return false;
	if (word(in + 28) != 256 || word(in + 32) != 192) return false;
	const uint32_t size = word(in + 40), kind = in[44] & 0xF0, plain = word(in + 44) >> 8;
	if (size > bytes - 44 || size < 4) return false;
	if (kind == 0x10) {
		if (plain != Dots * 2 || !unpack(in + 48, in + 44 + size, (uint8_t *)out, Dots * 2)) return false;
		for (uint32_t i = 0; table && i < Dots; ++i) out[i] = mapped(out[i], table);
		return true;
	}
	const uint32_t after = 44 + ((size + 3) & ~3u);              // "PAL ", its size, its length, the colours
	if (kind || plain < Dots / 2 || size < 4 + Dots / 2 || bytes < after + 12 || bytes - after - 12 < 32) return false;
	for (int i = 0; i < 16; ++i) colours[i] = mapped(in[after + 12 + i * 2] | in[after + 13 + i * 2] << 8, table);
	sixteen(in + 48, colours, false, out);
	return true;
}
}   // namespace PictureFile
