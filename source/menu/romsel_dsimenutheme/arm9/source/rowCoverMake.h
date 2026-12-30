#pragma once
#include <stdint.h>
#include <algorithm>
/*
 * A cover's front and spine in few colours (rowCovers.h), in small steps while the menu waits. All its dots are one box of colours to
 * begin with; the box with most to lose is cut in two at the mean of its widest side, until there are as many as there may be. Each
 * becomes its dots' mean colour. The dots stay where they are: `order` is their numbers, sorted box by box.
 */
namespace RowCovers {
template <int Colours> class Make {
	struct Box { uint16_t from, dots; uint8_t mean[3], side; uint32_t loss; };
	Box box[Colours]; int boxes = 0, laid = 0, unweighed[2] = {-1, -1};   // boxes that are new
	const uint16_t *front = nullptr, *spine = nullptr; int Dots = 0, Front = 0;
	uint16_t *order = nullptr;
	uint16_t dot(int i) const { return i < Front ? front[i] : spine[i - Front]; }
	void weigh(Box &b) const {
		uint32_t sum[3] = {}, square[3] = {};
		for (int i = b.from, end = b.from + b.dots; i < end; ++i) {
			const uint32_t c = dot(order[i]), r = c & 31, g = c >> 5 & 31, l = c >> 10 & 31;
			sum[0] += r; sum[1] += g; sum[2] += l; square[0] += r * r; square[1] += g * g; square[2] += l * l;
		}
		b.loss = 0; b.side = 0; uint32_t widest = 0;
		for (int k = 0; k < 3; ++k) {
			b.mean[k] = uint8_t((sum[k] + b.dots / 2) / b.dots);
			const uint32_t spread = square[k] - uint32_t(uint64_t(sum[k]) * sum[k] / b.dots);   // the sum of the squares of what each dot is off
			b.loss += spread; if (spread > widest) { widest = spread; b.side = uint8_t(k); }
		}
	}
public:
	// `room`: a place for each dot's number. `spines`: nullptr if there is none.
	void begin(const uint16_t *fronts, int frontDots, const uint16_t *spines, int spineDots, uint16_t *room) {
		front = fronts; spine = spines; Front = frontDots; Dots = frontDots + (spines ? spineDots : 0); order = room; laid = 0;
		for (int i = 0; i < Dots; ++i) order[i] = uint16_t(i);
		box[0].from = 0; box[0].dots = uint16_t(Dots); boxes = 1; unweighed[0] = 0; unweighed[1] = -1;
	}
	// One cut, one new box looked at, or one written down: about one walk along all the dots at the most. False: all is done.
	bool step(uint16_t *colour, uint8_t *dots) {
		for (int &n : unweighed) if (n >= 0) { weigh(box[n]); n = -1; return true; }
		if (!laid && boxes < Colours) {
			Box *worst = &box[0];
			for (int i = 1; i < boxes; ++i) if (box[i].loss > worst->loss) worst = &box[i];
			if (worst->loss) {
				const int shift = worst->side * 5, at = worst->mean[worst->side];
				const auto cut = [&](int highest) {                        // how many come to lie below
					uint16_t *a = order + worst->from, *const first = a, *b = a + worst->dots;
					while (a < b) { if ((dot(*a) >> shift & 31) <= highest) ++a; else std::swap(*a, *--b); }
					return int(a - first);
				};
				int below = cut(at - 1); if (!below) below = cut(at);      // (they are not all alike, or there were nothing to lose)
				Box &other = box[boxes++];
				other.from = uint16_t(worst->from + below); other.dots = uint16_t(worst->dots - below); worst->dots = uint16_t(below);
				unweighed[0] = int(worst - box); unweighed[1] = boxes - 1; return true;
			}
		}
		if (laid == boxes) return false;
		const Box &b = box[laid]; colour[laid] = uint16_t(0x8000 | b.mean[0] | b.mean[1] << 5 | b.mean[2] << 10);
		for (int i = b.from, end = b.from + b.dots; i < end; ++i) dots[order[i]] = uint8_t(laid);
		if (++laid < boxes) return true;
		for (int i = boxes; i < Colours; ++i) colour[i] = 0x8000;
		return false;
	}
};
}
