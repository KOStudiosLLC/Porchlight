// Good pictures of every kind a theme has, made here.
#pragma once
#include "card.h"
#include "common/lodepng.h"
namespace Pictures {
inline std::string bmp16(unsigned w, unsigned h, bool sized = true) {      // as GIMP writes it; not every tool fills in the size
	Card::Bytes b;
	const unsigned dots = w * h * 2;
	b.text("BM").u32(54 + dots).u32(0).u32(54).u32(40).u32(w).u32(h).u16(1).u16(16).u32(0).u32(sized ? dots : 0).u32(2835).u32(2835).u32(0).u32(0);
	return b.pattern(dots);
}
inline std::string bmp4(unsigned w, unsigned h) {
	Card::Bytes b;
	const unsigned dots = (w / 2 + 3 & ~3u) * h;
	b.text("BM").u32(118 + dots).u32(0).u32(118).u32(40).u32(w).u32(h).u16(1).u16(4).u32(0).u32(dots).u32(0).u32(0).u32(16).u32(0);
	return b.pattern(64).pattern(dots);
}
inline std::string png(unsigned w, unsigned h) {
	std::vector<unsigned char> dots(w * h * 4), out;
	for (size_t i = 0; i < dots.size(); ++i) dots[i] = i % 4 == 3 ? 255 : i * 7;
	lodepng::encode(out, dots, w, h);
	return std::string(out.begin(), out.end());
}
// BIOS packing without a single repeat.
inline std::string packed(const std::string &plain) {
	Card::Bytes b;
	b.u32(0x10 | uint32_t(plain.size()) << 8);
	for (size_t i = 0; i < plain.size(); i += 8) { b.u8(0); b.append(plain, i, 8); }
	while (b.size() & 3) b.u8(0);
	return b;
}
inline std::string grf(unsigned w, unsigned h, bool lz, unsigned colours = 16) {
	Card::Bytes b;
	std::string dots = Card::Bytes().pattern(lz ? w * h * 2 : w * h / 2);
	const std::string gfx = lz ? packed(dots) : Card::Bytes().u32(uint32_t(dots.size()) << 8) + dots;
	b.text("RIFF").u32(0).text("GRF ").text("HDR ").u32(16).u8(4).u8(0).u8(0).u8(16).u8(8).u8(8).u8(1).u8(1).u32(w).u32(h);
	b.text("GFX ").u32(gfx.size()).append(gfx);
	if (!lz) b.text("PAL ").u32(4 + colours * 2).u32(colours * 2 << 8).pattern(colours * 2);
	return b;
}
} // namespace Pictures
