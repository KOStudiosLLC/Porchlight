// The fonts of settings, manual and title (their own graphics/FontGraphic.cpp): the first file broken, the second good, as after each
// other in fontHandler.cpp; then a text of any bytes. The first byte says which of the two the rest is.
#include "nftr.h"
#define private public
#include "graphics/FontGraphic.h"
#undef private
const unsigned headerBytes = 0x40;
void seeds(const Add &add) {
	add("\1" + nftr()); add("\1" + nftr(19, 19)); add("\1" + nftr(4, 5));
	for (const char *t : {"Pok\xC3\xA9mon - SoulSilver (USA)", "\xE3\x83\x9D\xE3\x82\xB1", "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D 12 (abc) 3.4 \xD7\x90\n\xD7\x91.", "\xD8\xA8\xD9\x84\xD8\xA7\xD9\x91 [2024] <x> \xD8\xB1\xD9\x8D",
		"a\nb\n\nc", "...\xD7\x90...", "\xEF\xBF\xBD\xC3", "12 \xD7\x90", "\xE3\x83", "\xD7\x90 12", "\xD7\x90 (", " \xD7\x90\n"}) add(std::string("\2") + t);
}
static void draw(FontGraphic &f, std::string_view text) {
	const std::u16string t = FontGraphic::utf8to16(text);
	const std::vector<char16_t> own(t.begin(), t.end());          // its own block of just this size
	const std::u16string_view w(own.data(), own.size());
	f.calcWidth(w); f.height();
	int row = 0;
	for (Alignment to : {Alignment::left, Alignment::center, Alignment::right}) for (bool rtl : {false, true})
		f.print(to == Alignment::right ? 250 : 3, row += 13, row & 1, w, to PALETTE, rtl);
}
void one(const uint8_t *data, size_t size) {
	static bool there;
	if (!there) { Card::put("sd:/good.nftr", nftr()); there = true; }
	const bool text = size && data[0] == 2;
	if (size) { ++data; --size; }
	const std::vector<char> own(data, data + (text ? std::min<size_t>(size, 600) : 0));
	if (!text) Card::put("sd:/font.nftr", data, size);
	for (bool cache : {false, true}) {
		FontGraphic f(text ? std::vector<std::string>{"sd:/good.nftr"} : std::vector<std::string>{"sd:/none.nftr", "sd:/font.nftr", "sd:/good.nftr"}, cache);
		Card::must(f.fontMap && f.tileAmount > 0 && f.height() > 0, "a broken font leaves no letters at all: the good one is not taken");
		draw(f, text ? std::string_view(own.data(), own.size()) : "Hello (1) \xD7\x90\xD7\x91 \xD8\xA8\xD9\x84\xD8\xA7\n\xE2\x98\x83?");
	}
	FontGraphic none({"sd:/none.nftr"}, false);
	draw(none, "none");
}
