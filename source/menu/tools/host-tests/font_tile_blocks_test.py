#!/usr/bin/env python3
"""A big font's glyph pictures read a block at a time (graphics/fontTileBlocks.h) are the bytes a whole read gives:
for every .nftr in the repository over the block limit, glyphs asked for in a scrambled order, each compared with the
file as it is asked for, and all of them at the end. Each block is read once. A card that gives nothing leaves the
glyph blank and is asked again. Three mutants must each be caught.
FontTilePieces, the menu's, the same: every letter in a scrambled order through a pool far too small for the font, held
letters without another read whatever is drawn in between, a letter's picture still standing after 126 others, a card that
gives nothing, memory that is refused. Its mutants must be caught too."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, shutil, struct, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[2]
HEADER = ROOT / 'romsel_dsimenutheme/arm9/source/graphics/fontTileBlocks.h'
HARNESS = r'''
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include "fontTileBlocks.h"
int main(int argc, char **argv) {
	const uint32_t at = atoi(argv[2]), size = atoi(argv[3]), tile = atoi(argv[4]), n = size / tile;
	const int fd = open(argv[1], O_RDONLY), whole = open(argv[1], O_RDONLY);
	std::vector<uint8_t> want(size), got(size, 0xA5);
	if (fd < 0 || pread(whole, want.data(), size, at) != (ssize_t)size) return 2;
	FontTileBlocks b;
	b.need(got.data(), 0, tile);                                  // whole font: nothing is asked of the card
	if (b.reads || got[0] != 0xA5) return 3;
	for (uint32_t k = 0; k < n; k++) {                            // the first letter asked for lies across two blocks, with ink in the second
		const uint32_t from = k * tile, cut = (from / FontTileBlocks::Block + 1) * FontTileBlocks::Block;
		uint32_t ink = cut; while (ink < from + tile && !want[ink]) ink++;
		if (ink >= from + tile) continue;
		std::vector<uint8_t> one(size, 0);
		FontTileBlocks s; s.begin(fd, at, size); s.need(one.data(), from, tile);
		if (memcmp(one.data() + from, want.data() + from, tile)) return 9;
		break;
	}
	b.begin(fd, at, size);
	uint32_t i = 7;
	for (uint32_t k = 0; k < n; k++) {
		i = (i + 7919) % n;                                       // every glyph once where n and 7919 share no factor
		b.need(got.data(), i * tile, tile);
		if (memcmp(got.data() + i * tile, want.data() + i * tile, tile)) return 4;
	}
	for (i = 0; i < n; i++) b.need(got.data(), i * tile, tile);
	if (memcmp(got.data(), want.data(), n * tile)) return 5;
	if (b.reads != b.here.size() && b.reads != (n * tile + FontTileBlocks::Block - 1) / FontTileBlocks::Block) return 6;
	b.need(got.data(), size, tile);                               // past the end: nothing
	std::vector<uint8_t> gone(size, 0xA5);
	FontTileBlocks c; c.begin(-1, at, size);
	uint32_t ink = 0; while (ink < size && !want[ink]) ink++;     // a glyph that is not blank itself
	ink = ink / tile * tile;
	c.need(gone.data(), ink, tile);
	for (i = 0; i < tile; i++) if (gone[ink + i]) return 7;       // no card: blank, not what the memory held
	c.fd = fd; c.need(gone.data(), ink, tile);
	if (memcmp(gone.data() + ink, want.data() + ink, tile)) return 8;   // and there again when the card is

	FontTilePieces p; p.begin(fd, at, tile, n);
	std::vector<uint8_t> pool(p.poolBytes(), 0xA5); p.pool = pool.data();
	if (!p.on() || p.poolBytes() > FontTilePieces::Pool * FontTilePieces::Piece) return 9;
	const auto same = [&](uint32_t k) { const uint8_t *g = p.get(k); return g && !memcmp(g, want.data() + k * tile, tile); };
	i = 7;
	for (uint32_t k = 0; k < n; k++) { i = (i + 7919) % n; if (!same(i)) return 10; }
	const uint32_t last = n / p.per * p.per < n ? n / p.per * p.per : n - 1;   // the font's last piece is a short one
	std::vector<uint32_t> held = {5, 5, 0, last, n / 2, n / 2 + p.per, n + 40, 0xFFFF};
	const uint32_t before = p.reads;
	p.hold(held);
	if (p.reads - before > 4) return 11;                          // side by side: one read
	if (!same(5) || !same(0) || !same(last) || !same(n / 2) || !same(n / 2 + p.per)) return 12;
	for (uint32_t k = 0; k < n; k += p.per) if (!same(k)) return 13;   // everything else through the pool
	const uint32_t after = p.reads;
	if (!same(5) || !same(last) || !same(n / 2 + p.per) || p.reads != after) return 14;   // held: no card
	std::vector<uint32_t> again = {5, 0}; p.hold(again);
	if (p.reads != after) return 15;
	if (n / p.per > 400) {                                        // a picture in use stands while 126 others are read
		const uint32_t a = 20 * p.per; const uint8_t *g = p.get(a);
		for (uint32_t k = 1; k < FontTilePieces::Pool - 1; k++) p.get(a + k * p.per);
		if (memcmp(g, want.data() + a * tile, tile)) return 16;
		for (uint32_t k = 0; k < 3 * FontTilePieces::Pool; k++) { p.get(a + (k + 200) % 390 * p.per); const uint32_t r = p.reads; if (!same(a) || (k && p.reads != r)) return 17; }   // drawn all the time: never read again
	}
	p.fd = -1;
	uint32_t blank = 0; for (uint32_t k = ink / tile; k < n; k += p.per) if (!p.where[k / p.per]) { blank = k; break; }
	if (blank) {
		const uint8_t *g = p.get(blank);
		if (!g) return 18;
		for (i = 0; i < tile; i++) if (g[i]) return 19;
		std::vector<uint32_t> no = {blank}; p.hold(no);           // held without a card: not taken for read
		p.fd = fd;
		if (!same(blank)) return 20;
	}
	if (p.get(n) || p.get(0xFFFF)) return 21;
	return 0;
}
'''
MUTANTS = [('slot[i].drawn < slot[oldest].drawn', 'slot[i].drawn > slot[oldest].drawn'), ('if (s.piece >= 0) where[s.piece] = nullptr;', ''), ('if (!fetch(to, letters[i], n)) continue;', 'fetch(to, letters[i], n);'), ('if (where[p]) slot[', 'if (0) slot['), ('if (got != size) memset(to + got, 0, size - got);', ''), ('if (!fetch(to, p, 1)) return', 'if (!fetch(to, p, 1) && 0) return'),
    ('last = (from + count - 1) / Block', 'last = from / Block'), ('if (here[b]) continue;', ''), ('if (got == size) here[b] = true;', 'here[b] = true; if (got == size) {}')]
def tiles(p):
    d = p.read_bytes(); off = d[0x14]; at = 0x14 + off   # as FontGraphic's constructor walks: the block's size, width, height, tile size
    chunk, = struct.unpack_from('<I', d, at); size, = struct.unpack_from('<H', d, at + 6)
    return off + 0x20, (chunk - 0x10) // size * size, size
def run(text, fonts, tmp, name):
    (tmp / name).mkdir(); (tmp / name / 'fontTileBlocks.h').write_text(text); (tmp / name / 'm.cpp').write_text(HARNESS)
    subprocess.run([shutil.which('clang++') or 'g++', '-std=c++17', '-O1', '-fsanitize=address,undefined', '-I', str(tmp / name), '-o', str(tmp / name / 'm'), str(tmp / name / 'm.cpp')], check=True)
    return [subprocess.run([str(tmp / name / 'm'), str(p), *map(str, tiles(p))], capture_output=True).returncode for p in fonts]
with tempfile.TemporaryDirectory() as t:
    tmp = pathlib.Path(t); text = HEADER.read_text()
    fonts = [p for p in sorted(ROOT.rglob('*.nftr')) if tiles(p)[1] > 65536]
    if len(fonts) < 2: sys.exit('FAIL: no big fonts found to test with')
    codes = run(text, fonts, tmp, 'real')
    if any(codes): sys.exit('FAIL: %s' % dict(zip([p.name for p in fonts], codes)))
    for k, (a, b) in enumerate(MUTANTS):
        if text.count(a) != 1: sys.exit('FAIL: mutant %d does not fit the header any more' % k)
        if not any(run(text.replace(a, b), fonts, tmp, 'mut%d' % k)): sys.exit('FAIL: mutant %d was not caught' % k)
    print('PASS: %d big fonts, every glyph the same as in a whole read; %d mutants caught' % (len(fonts), len(MUTANTS)))
