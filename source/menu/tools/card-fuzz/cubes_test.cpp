// The 3DS theme's moving picture (graphics/cubesRead.h): video/3dsRotatingCubes.rvid.
// include: romsel_dsimenutheme/arm9/source
#include "card.h"
#include <vector>
#include "graphics/cubesRead.h"
const unsigned headerBytes = 0x18;
static std::string film(unsigned version, unsigned mode, unsigned height, unsigned frames) {
	Card::Bytes b;
	b.text("RVID").u32(version).u32(frames).u8(0x80 | 25).u8(height).u8(0).u8(0).u8(0).u8(0).u8(0).u8(mode);
	b.u32(version < 3 ? 0x200 : 0); b.resize(0x200);
	const unsigned size = mode ? 0x200 * height : 0x200 + 0x100 * height, table = version < 3 ? 0 : 4 * frames;
	for (unsigned i = 0; i < frames && table; ++i) b.u32(0x200 + table + i * size);
	b.pattern(frames * size);
	return b;
}
void seeds(const Add &add) { for (unsigned v = 2; v <= 5; ++v) for (unsigned mode : {0, 1, 2}) add(film(v, mode, 2 + v, 3)); }
void one(const uint8_t *data, size_t size) {
	Card::put("sd:/f.rvid", data, size);
	constexpr unsigned Room = 0x20000;
	static const std::vector<uint16_t> table(0x8000, 0x1234);
	for (const uint16_t *t : {(const uint16_t *)nullptr, table.data()}) {
		std::vector<uint8_t> to(Room);
		FILE *f = Card::open("sd:/f.rvid", "rb");
		CubesFilm got{7, 25, 56};
		if (cubesRead(f, to.data(), Room, t, got))
			Card::must(got.frames > 0 && got.fps && got.height && got.height <= 144 && got.frames * got.height * 0x200u <= Room, "a film the screen can not take");
		else
			Card::must(got.frames == 7 && got.fps == 25 && got.height == 56, "no film, but its numbers are taken");
		fclose(f);
	}
}
