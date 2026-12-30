// The names of files, folders and games as they stand on the card, measured and drawn (graphics/FontGraphic.cpp): any bytes at all.
// sources: romsel_dsimenutheme/arm9/source/graphics/FontGraphic.cpp
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
#include "font_test.h"
const unsigned headerBytes = 8;
void seeds(const Add &add) {
	add("Pok\xC3\xA9mon - SoulSilver (USA)"); add("\xE3\x83\x9D\xE3\x82\xB1\xE3\x83\xA2\xE3\x83\xB3.nds"); add("\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D 12 (abc) 3.4 \xD7\x90\n\xD7\x91.");
	add("\xD8\xA8\xD9\x84\xD8\xA7\xD9\x91 [2024] <x> \xD8\xB1\xD9\x8D"); add("\xF0\x9F\x98\x80 smile"); add("a\nb\n\nc"); add("...\xD7\x90..."); add(std::string(300, 'W'));
	add("\xEF\xBF\xBD\xC3"); add("12 \xD7\x90"); add("\xE3\x83");
}
void one(const uint8_t *data, size_t size) {
	static FontGraphic *f[2];
	if (!f[0]) { Card::put("sd:/good.nftr", nftr()); f[0] = new FontGraphic("sd:/good.nftr", false); f[1] = new FontGraphic("sd:/good.nftr", true); Card::must(f[0]->whole() && f[1]->whole(), "the good font is one"); }
	if (size > 600) size = 600;
	// its own block of just this size: a letter's bytes behind the end of the name show
	std::vector<char> own(data, data + size);
	for (auto *one : f) ask(*one, std::string_view(own.data(), own.size()));
}
