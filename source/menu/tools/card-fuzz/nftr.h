// A font file made here (NFTR as the menu and the other programs read it).
#pragma once
#include "card.h"
inline std::string nftr(unsigned w = 8, unsigned h = 12) {
	Card::Bytes b;
	const unsigned size = (w * h * 2 + 7) / 8;
	std::vector<uint16_t> letters;
	for (unsigned c = 0x20; c < 0x7F; ++c) letters.push_back(c);
	const unsigned latin = letters.size();
	for (unsigned c : {0x5D0, 0x5D1, 0x5D2}) letters.push_back(c);
	for (unsigned c : {0x622, 0x627, 0x628, 0x631, 0x644, 0x651, 0xFEFB, 0xFFFD}) letters.push_back(c);
	const unsigned n = letters.size();
	const unsigned glyphs = 0x2C, chunk = 0x10 + n * size, widths = glyphs + chunk, map0 = widths + 0x10 + n * 3 + 3 & ~3u, map1 = map0 + 0x18, map2 = map1 + 0x1C;
	b.text("RTFN").u16(0xFEFF).u16(0x100).u32(0).u16(0x10).u16(3);
	b.text("FNIF").u8(0x1C).u8(0).u16(0);      // 0x14: where the letters' chunk is counted from
	b.u32(0).u32(0).u32(0);                     // 0x18
	b.u32(widths + 8);                          // 0x24
	b.u32(map0 + 8);                            // 0x28
	b.resize(glyphs);
	Card::Bytes g; g.text("PLGC").u32(chunk).u8(w).u8(h).u16(size).u8(1).u8(w).u8(2).u8(0).pattern(n * size);
	b.append(g); b.resize(widths);
	Card::Bytes d; d.text("HDWC").u32(0x10 + n * 3).u16(0).u16(n - 1).u32(0);
	for (unsigned i = 0; i < n; ++i) d.u8(1).u8(w - 2).u8(w);
	b.append(d); b.resize(map0);
	Card::Bytes m; m.text("PAMC").u32(0x18).u16(0x20).u16(0x7E).u32(0).u32(map1 + 8).u16(0).u16(0);
	b.append(m); b.resize(map1);
	Card::Bytes k; k.text("PAMC").u32(0x1C).u16(0x5D0).u16(0x5D2).u32(1).u32(map2 + 8).u16(latin).u16(latin + 1).u16(latin + 2);
	b.append(k); b.resize(map2);
	Card::Bytes l; l.text("PAMC").u32(0).u16(0).u16(0xFFFF).u32(2).u32(0).u16(n - latin - 3);
	for (unsigned i = latin + 3; i < n; ++i) l.u16(letters[i]).u16(i);
	b.append(l);
	return b;
}
