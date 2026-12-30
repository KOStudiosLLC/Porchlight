// widescreen.pck (common/widescreenPack.h): the game's patch, all of it in the file, or none.
// include: universal/include
#include "card.h"
#include "common/widescreenPack.h"
const unsigned headerBytes = 112;
static std::string pack() {
	Card::Bytes b; b.text(".PCK").u32(6).fill(8);
	const char *tid[] = {"AAAE", "AMCE", "AMCE", "AMCE", "YZXP", "YZYP"}; const unsigned crc[] = {0xFFFF, 0x1234, 0x9000, 0xFFFF, 0x0001, 0x0002};
	for (int i = 0; i < 6; ++i) b.text(tid[i]).u16(crc[i]).u32(112 + i * 40).u32(i < 5 ? 40 : 0).u8(1).u8(0);   // as resources/pack.py; the last needs no codes
	b.pattern(200); return b;
}
void seeds(const Add &add) { add(pack()); }
void one(const uint8_t *data, size_t size) {
	Card::put("sd:/widescreen.pck", data, size);
	const bool good = size == pack().size() && !memcmp(data, pack().data(), size);
	const struct { const char *tid; unsigned crc; int which; } ask[] = {{"AMCE", 0x1234, 1}, {"AMCE", 0x9000, 2}, {"AMCE", 0x5555, 3}, {"AAAE", 7, 0}, {"YZXP", 1, 4}, {"YZXP", 2, -1}, {"YZYP", 2, 5}, {"NONE", 2, -1}};
	for (const auto &a : ask) {
		FILE *f = fopen("sd:/widescreen.pck", "rb"); uint32_t offset = 0, bytes = 0;
		const bool found = WidescreenPack::find(f, a.tid, a.crc, offset, bytes);
		if (found) { Card::must(bytes <= WidescreenPack::Most && offset + bytes <= size, "a patch that is not in the file"); }
		if (good) Card::must(found == (a.which >= 0) && (!found || (offset == 112u + a.which * 40 && bytes == (a.which < 5 ? 40u : 0u))), "another patch than the game's");
		fclose(f);
	}
	unlink("sd:/widescreen.pck");
}
