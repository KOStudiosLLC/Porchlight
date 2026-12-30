#pragma once
// What lies in the opened case of a drawn box, out of the program's icon alone: the label on its game card. Never a manual: where there is none, its
// place under the clips of the lid is empty. The same beads as on the front (navBeadFront.h). The model is tools/beads/front_model.py: sticker(),
// and card() in box_model.py; the same icon must give the same bytes (tools/host-tests/nav_beads_test.py).
#include "navBeadFront.h"

namespace NavBeads {
// The card's label: the icon and nothing else. One as wide as the label is laid a little smaller, so that the board shows all round.
struct Sticker {
	static constexpr int W = 104, H = 106, X = 12, Y = 6;   // on the card's face
	const Laid laid;
	Sticker(const Picture &tables, const uint16_t *icon, Rgb own) : laid(tables, icon, own, place(icon)) {}
	static Place place(const uint16_t *icon) {
		const Reach has(icon); const BeadSize &size = BeadSizes[has.c1 - has.c0 > 28 ? 5 : 4];
		return {size, ((W - has.columns() * size.n / size.d) >> 1) - has.c0 * size.n / size.d, ((H - has.rows() * size.m / size.e) >> 1) - has.r0 * size.m / size.e};
	}
	// One row of the card's face, 128 x 128: grey plastic, the label let into it, its lower left corner cut.
	static bool shown(int y) { return y >= Y - 1 && y <= Y + H; }
	void row(int y, uint16_t *out) const {
		uint8_t label[W][3];
		if (shown(y)) laid.row(within(y - Y, 0, H - 1), W, [&](int x, Color c) { label[x][0] = c.r; label[x][1] = c.g; label[x][2] = c.b; });
		face(y, label, out);
	}
	// The same with a label the program brings, W x H texels: those pass as they are, only its rim is mixed with the plastic.
	static void brought(int y, const uint16_t *texels, uint16_t *out) {
		uint8_t label[W][3];
		const uint16_t *const from = texels + within(y - Y, 0, H - 1) * W;
		for (int x = 0; x < W; ++x) for (int k = 0; k < 3; ++k) { const int c = from[x] >> 5 * k & 31; label[x][k] = c << 3 | c >> 2; }
		face(y, label, out, from);
	}
	static void face(int y, const uint8_t (*label)[3], uint16_t *out, const uint16_t *whole = nullptr) {
		const int v = y * 256 + 128, lv = v - Y * 256; const bool here = shown(y);
		for (int x = 0; x < 128; ++x) {
			const int u = x * 256 + 128, lu = u - X * 256;
			Color c = y < 2 ? Color{96, 106, 108} : x < 3 && y >= 108 ? Color{30, 34, 36} : y >= 125 ? Color{44, 50, 52} : x < 3 ? Color{84, 93, 95} : x >= 125 ? Color{48, 54, 56} : Color{66, 74, 76};
			if (y >= 116 && y < 122) c = mix(c, {44, 50, 52}, within((122 * 256 - v) * 7 / 6 - abs(u - 64 * 256) + 128, 0, 256));
			c = mix(c, {46, 52, 54}, cover(away(u - 2714, v - 1178, 27341, 27853, 1536)));
			if (const int on = here ? cover(std::max(away(lu, lv, W * 256, H * 256, 1280), (lv - lu - 95 * 256) * 181 >> 8)) : 0) {
				if (whole && on == 256) { out[x] = whole[within(x - X, 0, W - 1)]; continue; }
				const uint8_t *l = label[within(x - X, 0, W - 1)]; c = mix(c, {l[0], l[1], l[2]}, on);
			}
			out[x] = pixel(c, x, y);
		}
	}
};
}
