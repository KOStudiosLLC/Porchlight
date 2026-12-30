// A big font's glyph pictures, read from the card as they are drawn, 8 KB at a
// time, and kept (a menu draws a few dozen of the 20,000). Reading both default
// fonts whole, 2.5 MB, was two thirds of a second of white at every start.
// Pure (no libnds): FontGraphic.cpp and tools/host-tests/font_tile_blocks_test.py run this.
#pragma once
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <algorithm>
#include <new>
#include <vector>

struct FontTileBlocks {
	static constexpr uint32_t Block = 8192, Smallest = 65536;   // a smaller font is read whole (the prepared theme keeps those)

	int fd = -1;
	uint32_t at = 0, bytes = 0;      // the pictures' place in the file and their size
	std::vector<bool> here;          // empty: the font is whole
	uint32_t reads = 0;

	void begin(int file, uint32_t offset, uint32_t size) {
		fd = file; at = offset; bytes = size; reads = 0;
		here.assign((size + Block - 1) / Block, false);
	}
	// The bytes from..from+count of tiles are there afterwards. A block the card does not give is left blank, and
	// asked for again the next time. Never in an interrupt.
	void need(uint8_t *tiles, uint32_t from, uint32_t count) {
		if (here.empty() || !count || from >= bytes) return;
		uint32_t last = (from + count - 1) / Block;
		if (last >= here.size()) last = here.size() - 1;
		for (uint32_t b = from / Block; b <= last; b++) {
			if (here[b]) continue;
			const uint32_t start = b * Block, size = bytes - start < Block ? bytes - start : Block;
			uint32_t got = 0;
			if (lseek(fd, (off_t)(at + start), SEEK_SET) == (off_t)(at + start))
				while (got < size) {
					const int n = read(fd, tiles + start + got, size - got);
					if (n <= 0) break;
					got += n;
				}
			reads++;
			if (got == size) here[b] = true;
			else memset(tiles + start + got, 0, size - got);
		}
	}
};

// The same for the menu, which keeps its fonts beside everything else: only what is read has memory. Room for all the letters of
// the two default fonts is 2.1 MB in two pieces, and English asks for 50 KB of it (Chinese 0.8 MB); a theme with letters of its own
// found no 1.8 MB in one piece any more after a few changes of the theme. A piece is up to 2 KB of whole letters. The words that are
// held stand in one block of their own for good; what else is drawn takes turns in a pool, the piece not drawn for longest first.
struct FontTilePieces {
	static constexpr uint32_t Piece = 2048, Pool = 128;

	int fd = -1;
	uint32_t at = 0, tile = 0, tiles = 0, per = 0, stride = 0, reads = 0;
	uint8_t *pool = nullptr;                 // the caller's: poolBytes() of it
	std::vector<uint8_t *> where;            // each piece's place, null: not read; empty: not such a font

	~FontTilePieces() { for (uint8_t *b : held) delete[] b; }
	bool on() const { return !where.empty(); }
	uint32_t poolBytes() const { return slots * stride; }
	void begin(int file, uint32_t offset, uint32_t tileBytes, uint32_t count) {
		fd = file; at = offset; tile = tileBytes; tiles = count; reads = 0;
		per = tile < Piece ? Piece / tile : 1; stride = per * tile;
		where.assign((tiles + per - 1) / per, nullptr);
		slots = std::min<uint32_t>(where.size(), Pool);
		slot.assign(slots, Slot());
	}
	// One letter's picture; it stands until 127 other pieces have been read. What the card does not give is blank, and asked for
	// again the next time. Never in an interrupt.
	const uint8_t *get(uint32_t index) {
		if (index >= tiles || !pool) return nullptr;
		const uint32_t p = index / per;
		if (!where[p]) {
			uint32_t oldest = 0;
			for (uint32_t i = 1; i < slots; i++) if (slot[i].drawn < slot[oldest].drawn) oldest = i;
			Slot &s = slot[oldest];
			uint8_t *const to = pool + oldest * stride;
			if (s.piece >= 0) where[s.piece] = nullptr;
			s = Slot();
			if (!fetch(to, p, 1)) return to + index % per * tile;
			s.piece = p; where[p] = to;
		}
		if (pooled(p)) slot[(where[p] - pool) / stride].drawn = ++clock;
		return where[p] + index % per * tile;
	}
	// These letters stay from now on. Without memory for them, or a card, they are read as they are drawn.
	void hold(std::vector<uint32_t> &letters) {
		for (uint32_t &i : letters) i /= per;
		std::sort(letters.begin(), letters.end());
		letters.erase(std::unique(letters.begin(), letters.end()), letters.end());
		letters.erase(std::remove_if(letters.begin(), letters.end(), [&](uint32_t p) { return p >= where.size() || (where[p] && !pooled(p)); }), letters.end());
		if (letters.empty()) return;
		uint8_t *to = new (std::nothrow) uint8_t[letters.size() * stride];
		if (!to) return;
		held.push_back(to);
		for (size_t i = 0, n; i < letters.size(); i += n, to += n * stride) {
			for (n = 1; i + n < letters.size() && letters[i + n] == letters[i] + n; n++) {}
			if (!fetch(to, letters[i], n)) continue;
			for (size_t k = 0; k < n; k++) {
				const uint32_t p = letters[i] + k;
				if (where[p]) slot[(where[p] - pool) / stride] = Slot();
				where[p] = to + k * stride;
			}
		}
	}

private:
	struct Slot { int piece = -1; uint32_t drawn = 0; };
	std::vector<Slot> slot;                  // the pool's places
	uint32_t slots = 0, clock = 0;
	std::vector<uint8_t *> held;
	bool pooled(uint32_t p) const { return where[p] >= pool && where[p] < pool + poolBytes(); }
	bool fetch(uint8_t *to, uint32_t piece, uint32_t count) {
		const uint32_t start = piece * stride, end = std::min((piece + count) * stride, tiles * tile), size = end - start;
		uint32_t got = 0;
		if (lseek(fd, (off_t)(at + start), SEEK_SET) == (off_t)(at + start))
			while (got < size) {
				const int n = read(fd, to + got, size - got);
				if (n <= 0) break;
				got += n;
			}
		reads++;
		if (got != size) memset(to + got, 0, size - got);
		return got == size;
	}
};
