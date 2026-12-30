#pragma once
// The one colour a theme's background stands for: what both screens show while the menu or one of its pages is not there yet.
// The menu takes it from the picture it has loaded (ThemeTextures::ground), the Settings from the files of a theme that has
// just been chosen (themeGround.cpp): the same rule, or the colour would jump.
#include <stdint.h>
// The mean of 192 dots of a 256x192 picture without its photo window, which is the key colour in a packed picture and holes
// (0) in any other; 0: nothing else in it.
static inline uint16_t pictureGround(const uint16_t *picture, uint16_t key) {
	uint32_t sum[3] = {0, 0, 0}, n = 0;
	for (int at = 256 * 8 + 8; at < 256 * 192; at += at % 256 == 248 ? 256 * 15 + 16 : 16) {
		if (!(picture[at] & 0x8000) || (picture[at] & 0x7FFF) == key) continue;
		++n;
		for (int k = 0; k < 3; ++k) sum[k] += picture[at] >> k * 5 & 31;
	}
	if (!n) return 0;
	uint16_t mean = 0x8000;
	for (int k = 0; k < 3; ++k) mean |= (sum[k] + n / 2) / n << k * 5;
	return mean;
}
