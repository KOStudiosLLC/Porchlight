// A theme's or a language's font (graphics/FontGraphic.cpp, fontMapRead.h, fontTileBlocks.h).
// sources: romsel_dsimenutheme/arm9/source/graphics/FontGraphic.cpp
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
#include "font_test.h"
const unsigned headerBytes = 0x40;
void seeds(const Add &add) { add(nftr()); add(nftr(19, 19)); add(nftr(4, 5)); }
void one(const uint8_t *data, size_t size) {
	Card::put("sd:/font.nftr", data, size);
	const auto at = [&](size_t i) { uint32_t v = 0; if (i + 4 <= size) memcpy(&v, data + i, 4); return i + 4 <= size ? v : 0; };
	uint32_t map = at(0x28), before = 0;
	while (map > before && uint64_t(map) + 12 <= size) { before = map; map = at(map + 8); }
	const bool back = before && map && map <= before;     // its letter maps lead back: damaged, the menu's own font is taken
	for (bool cache : {false, true}) {
		FontGraphic f("sd:/font.nftr", cache);
		Card::must(!back || !f.whole(), "a font whose letter maps lead back is taken");
		ask(f, "Hello (1) \xD7\x90\xD7\x91 \xD8\xA8\xD9\x84\xD8\xA7\n\xE2\x98\x83?");
	}
}
