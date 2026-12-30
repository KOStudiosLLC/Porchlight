// The 3DS theme's moving picture (video/*.rvid, versions 2 to 5) into memory, every frame as dots of a whole width.
// Pure (no libnds): ThemeTextures.cpp and tools/card-fuzz/cubes_test.cpp run this.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <memory>
#include <new>

struct CubesFilm { int frames = 0; uint8_t fps = 0, height = 0; };

// false: no such film, one too large, or not one whole frame of it is there; `film` is as it was. A film that is cut off ends sooner.
// table: the colours of the screen filter, 0x8000 of them, or null. Every dot is counted in u16, as video memory wants them.
inline bool cubesRead(FILE *file, uint8_t *to, uint32_t room, const uint16_t *table, CubesFilm &film) {
	uint8_t head[0x18];
	if (fseek(file, 0, SEEK_SET) || fread(head, 1, sizeof head, file) != sizeof head) return false;
	const auto word = [&head](int at) { return (uint32_t)(head[at] | head[at + 1] << 8 | head[at + 2] << 16 | (uint32_t)head[at + 3] << 24); };
	const uint32_t version = word(4), said = word(8);
	const bool latest = version >= 3 && version <= 5;
	const uint8_t fps = head[12] & 0x7F, height = head[13], mode = latest ? head[0x13] : 1;
	const uint32_t dots = 0x100u * height;
	if (!height || height > 144 || !said || said > room / (dots * 2) || (latest && head[0xF])) return false;   // 0xF: for both screens

	uint16_t *const out = (uint16_t *)to;
	std::unique_ptr<uint16_t[]> colours;
	std::unique_ptr<uint8_t[]> packed;
	if (latest && mode == 0) {
		colours.reset(new (std::nothrow) uint16_t[256]);
		packed.reset(new (std::nothrow) uint8_t[dots]);
		if (!colours || !packed) return false;
	}
	uint32_t frames = 0, at = word(0x14);
	for (; frames < said; ++frames) {
		uint16_t *const frame = out + dots * frames;
		if (latest) {
			if (fseek(file, 0x200 + frames * 4, SEEK_SET) || fread(&at, 4, 1, file) != 1) break;
		}
		if ((latest || !frames) && (at > 0x7FFFFFFF || fseek(file, at, SEEK_SET))) break;
		if (packed) {
			if (fread(colours.get(), 2, 256, file) != 256 || fread(packed.get(), 1, dots, file) != dots) break;
			for (int c = 0; c < 256; ++c) colours[c] = (table ? table[colours[c] & 0x7FFF] : colours[c]) | 0x8000;
			for (uint32_t p = 0; p < dots; ++p) frame[p] = colours[packed[p]];
		} else {
			if (fread(frame, 2, dots, file) != dots) break;
			if (table) for (uint32_t p = 0; p < dots; ++p) frame[p] = table[frame[p] & 0x7FFF] | 0x8000;
			else if (mode == 2) for (uint32_t p = 0; p < dots; ++p) frame[p] |= 0x8000;
		}
	}
	if (!frames) return false;
	film.frames = frames; film.fps = fps ? fps : 60; film.height = height;
	return true;
}
