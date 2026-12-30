#pragma once
// The one colour a person would name for a theme: the strongest hue in its two wallpapers, neither black nor white. While the
// theme comes both screens are it (themeCircle.h). Pure: tools/host-tests/theme_circle_test.py.
#include <stdint.h>
#include <algorithm>
struct ThemeColour {
	static constexpr int Hues = 12;
	uint32_t weight[Hues] = {}, all = 0, dots = 0, mean[3] = {};
	uint64_t sum[Hues][3] = {};
	// Every eighth dot of every eighth row of a 256x192 picture; `key` is the hole for the photo.
	void add(const uint16_t *picture, uint16_t key)
	{
		for (int y = 4; y < 192; y += 8) for (int x = 4; x < 256; x += 8) {
			const uint16_t p = picture[y * 256 + x];
			if (!(p & 0x8000) || (p & 0x7FFF) == key) continue;
			const int c[3] = {p & 31, p >> 5 & 31, p >> 10 & 31};
			const int top = std::max({c[0], c[1], c[2]}), s = top - std::min({c[0], c[1], c[2]});
			++dots;
			for (int k = 0; k < 3; ++k) mean[k] += c[k];
			if (s < 4) continue;                              // a grey says nothing
			const int k = top == c[0] ? 0 : top == c[1] ? 1 : 2, lean = (c[(k + 1) % 3] - c[(k + 2) % 3]) * 2;
			const int hue = (k * 4 + (lean > s ? 1 : lean < -s ? Hues - 1 : 0)) % Hues;
			weight[hue] += s * s; all += s * s;
			for (int i = 0; i < 3; ++i) sum[hue][i] += c[i] * s * s;
		}
	}
	uint16_t colour() const                                  // 0: there was no picture
	{
		if (!dots) return 0;
		const int k = int(std::max_element(weight, weight + Hues) - weight);
		const bool hue = all >= dots * 6;                      // a few flames in the dark are not its colour
		int c[3];                                             // 1/256
		for (int i = 0; i < 3; ++i) c[i] = hue ? int(sum[k][i] * 256 / weight[k]) : int(mean[i] * 256 / dots);
		const int top = std::max({c[0], c[1], c[2]}), least = (hue ? 12 : 10) * 256;
		if (top < 16) c[0] = c[1] = c[2] = least;
		else if (top < least) for (int &v : c) v = v * least / top;
		const int light = (c[0] * 5 + c[1] * 9 + c[2] * 2) / 16, most = 23 * 256;
		if (light > most) for (int &v : c) v = v * most / light;
		uint16_t is = 0x8000;
		for (int i = 0; i < 3; ++i) is |= std::min(31, (c[i] + 128) / 256) << i * 5;
		return is;
	}
};
