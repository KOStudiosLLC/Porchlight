#pragma once
#include <cstdint>
#include <cstring>
// A picture of 256 x 192 dots of 15 bits (the top bit is not looked at) in 256 colours, for an engine that can show no more from the memory that is left to it
// (launchStill.cpp). Up to 256 different ones stay exactly as they are; of more, the group with the greatest error is cut in two at its mean until there are 256.
// No menu parts in here: tests/few.cpp runs it on the Mac.
struct FewColoursGroup { int from, to; uint32_t error; uint8_t shift, mean; uint16_t colour; };
struct FewColoursRoom { uint16_t many[32768], list[32768]; FewColoursGroup groups[256]; };      // 132 KB, for the time of the call
struct FewColours {
	static constexpr int Dots = 256 * 192;
	using Group = FewColoursGroup;
	static void look(Group &g, const FewColoursRoom &r) {
		uint32_t n = 0, sum[3] = {}, square[3] = {};
		for (int i = g.from; i < g.to; ++i) {
			const uint32_t c = r.list[i], k = r.many[c];
			n += k;
			for (int a = 0; a < 3; ++a) { const uint32_t v = c >> a * 5 & 31; sum[a] += v * k; square[a] += v * v * k; }
		}
		g.error = 0; g.shift = g.mean = 0; g.colour = 0;
		for (int a = 0; a < 3; ++a) {
			const uint32_t e = square[a] - uint32_t(uint64_t(sum[a]) * sum[a] / n);
			g.colour |= (sum[a] + n / 2) / n << a * 5;
			if (e > g.error) { g.error = e; g.shift = uint8_t(a * 5); g.mean = uint8_t(sum[a] / n); }
		}
	}
	// In small steps, for a menu that rests: begin(), then step() until it is no longer true. `to`: a byte a dot; `colours`: 256.
	int at, kinds, groups;
	void begin() { at = 0; }
	__attribute__((optimize("O2"))) bool step(const uint16_t *from, uint8_t *to, uint16_t *colours, FewColoursRoom &r) {
		constexpr int Some = Dots / 8, Splits = 256;            // a step looks at so many dots, or cuts groups in two until so many colours were gone over
		Group *const g = r.groups;
		if (at == 0) { memset(r.many, 0, sizeof r.many); kinds = 0; ++at; return true; }
		if (at <= 8) {
			for (int i = (at - 1) * Some; i < at * Some; ++i) { const uint16_t c = from[i] & 0x7FFF; if (!r.many[c]++) r.list[kinds++] = c; }
			if (at++ < 8) return true;
			if (kinds <= 256) for (groups = 0; groups < kinds; ++groups) g[groups] = {groups, groups + 1, 0, 0, 0, r.list[groups]};
			else { groups = 1; g[0] = {0, kinds, 0, 0, 0, 0}; look(g[0], r); }
			return true;
		}
		if (at == 9) {
			for (int gone = 0; kinds > 256 && groups < 256;) {
				int worst = 0;
				for (int i = 1; i < groups; ++i) if (g[i].error > g[worst].error) worst = i;
				Group &a = g[worst], &b = g[groups];
				if (!a.error) break;
				int low = a.from, high = a.to;                  // those up to the mean to the front; there is at least one on either side, for there is an error
				gone += high - low + Splits;
				while (low < high) {
					const uint16_t c = r.list[low];
					if ((c >> a.shift & 31) <= a.mean) ++low; else { r.list[low] = r.list[--high]; r.list[high] = c; }
				}
				b = {low, a.to, 0, 0, 0, 0}; a.to = low; ++groups;
				look(a, r); look(b, r);
				if (gone >= 8192) return true;
			}
			for (int k = 0; k < groups; ++k) { colours[k] = g[k].colour; for (int i = g[k].from; i < g[k].to; ++i) r.many[r.list[i]] = uint16_t(k); }
			for (int k = groups; k < 256; ++k) colours[k] = 0;
			++at; return true;
		}
		for (int i = (at - 10) * Some; i < (at - 9) * Some; ++i) to[i] = uint8_t(r.many[from[i] & 0x7FFF]);
		return at++ < 17;
	}
	// All at once. Returns how many of the 256 are used.
	static int make(const uint16_t *from, uint8_t *to, uint16_t *colours, FewColoursRoom &r) {
		FewColours f; f.begin();
		while (f.step(from, to, colours, r)) { }
		return f.groups;
	}
};
