#pragma once
#include <cstdint>
#include <cstring>
extern "C" {
#include "svpaint/sv_paint.h"
}
// THE LOWER SCREEN OF A GAME THAT WAITS, painted out of the memory it was left with (its place on the card, home_hop.h). For a game whose main engine is on the upper
// screen: then the lower one is the second engine's, which nothing can capture, but the loader's painter (sv_paint.c, the pill's and Home's) paints it out of its
// picture memory, dot for dot, and all of that lies in the place. In small steps, for a menu that rests (homeWaits.cpp). No menu parts in here: tests/low.cpp runs it
// on the Mac. A line effect of the game is not in it (the words are those of its first line), nor a fade it was in the middle of.
// A waiting game's memory by the addresses it had there (home_hop.h HOP_PARTS); `card`: so many bytes from there on in the place's file.
struct LowerMemory {
	uint32_t table[512];                    // HOP_AT_TABLE: pieces that hold one word over and over are only noted there
	bool (*card)(void *of, uint32_t at, void *to, uint32_t bytes);
	void *of;
	static bool read(void *self, uint32_t address, void *to, uint32_t bytes) {
		const LowerMemory &m = *(const LowerMemory *)self;
		static const uint32_t parts[][2] = {{0x02000000, 0x410000}, {0x02A13000, 0xBD000}, {0x02AE0000, 0x20000}};
		uint32_t before = 0, piece = 0;
		for (const auto &q : parts) {
			if (address >= q[0] && address - q[0] < q[1]) {
				for (uint32_t off = address - q[0]; bytes;) {
					if (off >= q[1]) return false;
					uint32_t n = 0x4000 - off % 0x4000;
					const uint32_t k = piece + off / 0x4000;
					if (n > bytes) n = bytes;
					if (n > q[1] - off) n = q[1] - off;
					if (m.table[k / 32] >> k % 32 & 1) for (uint32_t i = 0; i < n; ++i) ((uint8_t *)to)[i] = uint8_t(m.table[16 + k] >> (off + i & 3) * 8);
					else if (!m.card(m.of, 8 * 512 + before + off, to, n)) return false;
					to = (uint8_t *)to + n; off += n; bytes -= n;
				}
				return true;
			}
			before += q[1]; piece += (q[1] + 0x3FFF) / 0x4000;
		}
		return false;
	}
};
struct LowerPicture {
	using Read = bool (*)(void *of, uint32_t address, void *to, uint32_t bytes);
	enum { Piece = 0x4000, Aside = 0x02A13000, Oam = 0x02AB7400, Palette = 0x02AB7C00, Words = 0x02AB8000, Notes = 0x02AFE000, NotesBytes = 0x2000 };
	uint8_t bg[0x20000], obj[0x20000], bgExt[0x8000], objExt[0x2000];
	alignas(4) uint8_t notes[NotesBytes];
	alignas(4) uint16_t oam[512], pal[512], picture[256 * 192];
	alignas(4) uint8_t words[0x48];         // the first of the kept words (home_hw_words.h)
	SvPaintWork work;
	SvPaint in;
	int at, line;

	void begin() { at = line = 0; }
	uint8_t bank(int b) const { return words[0x38 + b]; }
	// 1: there is more to do; 0: the picture is there; -1: this game has none to be painted.
	int step(Read read, void *of) {
		if (at == 0) return look(read, of) ? (at = 1) : -1;
		if (at <= Pieces) {
			const Part p = part(at++ - 1);
			return !p.bytes || read(of, p.from, p.to, p.bytes) ? 1 : -1;
		}
		svPaintLines(&in, picture + 256 * line, line, line + 4);
		return (line += 4) < 192;
	}
private:
	struct Part { uint32_t from; void *to; uint32_t bytes; };
	enum { Pieces = 8 + 8 + 2 + 1 + 2 + 1 + 1 };
	// The blocks C, D, H and I lie in Aside one behind the other with the rest; here each comes to where the engine sees it.
	Part part(int k) {
		constexpr uint32_t C = Aside + 0x40000, D = Aside + 0x60000, H = Aside + 0x98000, I = Aside + 0xA0000;
		if (k < 8) return {C + k * uint32_t(Piece), bg + k * Piece, (bank(2) & 0x87) == 0x84 ? uint32_t(Piece) : 0};
		if ((k -= 8) < 8) return {D + k * uint32_t(Piece), obj + k * Piece, (bank(3) & 0x87) == 0x84 ? uint32_t(Piece) : 0};
		if ((k -= 8) < 2) return {H + k * uint32_t(Piece), bg + k * Piece, (bank(7) & 0x83) == 0x81 ? uint32_t(Piece) : 0};
		if ((k -= 2) < 1) return {I, bg + 0x8000, (bank(8) & 0x83) == 0x81 ? uint32_t(Piece) : 0};
		if ((k -= 1) < 2) return {H + k * uint32_t(Piece), bgExt + k * Piece, (bank(7) & 0x83) == 0x82 ? uint32_t(Piece) : 0};
		if ((k -= 2) < 1) return {I, obj, (bank(8) & 0x83) == 0x82 ? uint32_t(Piece) : 0};
		return {I, objExt, (bank(8) & 0x83) == 0x83 ? uint32_t(sizeof objExt) : 0};
	}
	template <class T> T word(int offset) const { T v; memcpy(&v, words + offset, sizeof v); return v; }
	bool look(Read read, void *of) {
		memset(this, 0, sizeof *this);
		if (!read(of, Words, words, sizeof words) || !read(of, Notes, notes, sizeof notes) || !read(of, Oam, oam, sizeof oam) || !read(of, Palette, pal, sizeof pal)) return false;
		if (!(word<uint16_t>(0x34) & 0x8000)) return false;      // its main engine is below
		in.dispcnt = word<uint32_t>(0x0C);
		for (int n = 0; n < 4; ++n) in.bgcnt[n] = word<uint16_t>(0x18 + 2 * n);
		in.winin = word<uint16_t>(0x22); in.winout = word<uint16_t>(0x26); in.bldcnt = word<uint16_t>(0x2A); in.bldalpha = word<uint16_t>(0x2E);
		// what it last wrote to the words that cannot be read (sv_watch.h HsvWatch: 80 known, a byte each, and behind them the values)
		const uint8_t *w = nullptr;
		for (int i = 0; i + 80 + 0xB0 <= NotesBytes; i += 4) if (!memcmp(notes + i, "WTCH", 4)) { w = notes + i; break; }
		if (!w) return false;
		uint32_t why = 0;
		in.oam = oam;
		const uint64_t need = svPaintNeeds(&in, &why);
		if (why) return false;
		for (uint32_t n = 0; n < SVP_WORDS; ++n) {
			const uint32_t o = 0x10 + 2 * n;
			in.hidden[n] = uint16_t(w[80 + 0x58 + o] | w[80 + 0x58 + o + 1] << 8);
			if ((need >> n & 1) && !(w[80 + o] && w[80 + o + 1])) return false;
		}
		in.bg = bg; in.obj = obj; in.bgExt = (uint16_t *)(void *)bgExt; in.objExt = (uint16_t *)(void *)objExt; in.pal = pal; in.work = &work;
		return true;
	}
};
