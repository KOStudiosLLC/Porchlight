// The files inside a game (rom:/..., nitrofs.c): every number in its tables is the stranger's. Behind them: a packed one (lzx.c), first byte "Z".
// sources: retail/arm9/source/nitrofs.c retail/arm9/source/lzx.c tests/card-fuzz/cardio.cpp
// include: tests/card-fuzz/shim/console retail/arm9/include retail/common/include $LIBNDS
// flags: -DWHOLE_NDS -Wno-pointer-arith -Wno-pointer-to-int-cast
// link: $CARDIO
#include "cardio.h"
#include <nds.h>
#include <nds/arm9/dldi.h>
#include "nitrofs.h"
extern "C" {
static const DLDI_INTERFACE g_dldi = {}; const DLDI_INTERFACE *io_dldi_data = &g_dldi;
int AddDevice(const devoptab_t *) { return 0; }
bool __dsimode = true;
bool LZX_DecodeFromFile(unsigned char *raw, FILE *file, unsigned int raw_len);
}
const unsigned headerBytes = 0x90;
static Card::Bytes game() {
	Card::Bytes b; b.fill(0x40).u32(0x60).u32(0x40).u32(0xA0).u32(0x18); b.fill(0x10);
	Card::Bytes t; t.u32(0x18).u16(0).u16(3).u32(0x28).u16(1).u16(0xF000).u32(0x36).u16(2).u16(0xF001);   // the root, data, data/sound
	t.u8(5).text("child").u8(0x84).text("data").u16(0xF001).u8(0); t.fill(0x28 - t.size());
	t.u8(1).text("x").u8(0x85).text("sound").u16(0xF002).u8(0); t.fill(0x36 - t.size());
	t.u8(6).text("a.sdat").u8(0); t.fill(0x40 - t.size());
	b += t; b.u32(0xC0).u32(0xD0).u32(0xD0).u32(0xD4).u32(0xE0).u32(0x120); b.fill(0xC0 - b.size()).pattern(0x80);
	return b;
}
static Card::Bytes endless() { Card::Bytes g = game(); const u32 far = 0x7FFFFFFF, at = 0x140 - 0x60; memcpy(&g[0x44], &far, 4); g += std::string(0x100000, 1); memcpy(&g[0x60], &at, 4); return g; }
void seeds(const Add &add) {
	Card::fields = 1;
	add(game());
	Card::Bytes g = game(); memset(&g[0x78], 1, 0x20); add(g);                             // names that never end
	add("N");
	for (int p : {0x40, 0x44, 0x48, 0x60, 0x68, 0xA0, 0xA4, 0xB0, 0xB4}) for (u32 v : {0u, 0xC8u, 0x7FFFFFFFu, 0xFFFFFFF0u}) { g = game(); memcpy(&g[p], &v, 4); add(g); }
	add(Card::Bytes().text("Z").u8(0x11).u8(9).u8(0).u8(0).u8(0x10).text("abc").u8(0x20).u8(2));
	add(Card::Bytes().text("Z").u8(0x11).u8(9).u8(0).u8(0).u8(0x80).u8(0x2F).u8(0xFF));   // from before the start
	add(Card::Bytes().text("Z").u8(0x40).u8(9).u8(0).u8(0).u8(0x80).u8(0xF2).u8(0xFF));
	add("Z");
}
static struct _reent R;
void one(const uint8_t *data, size_t size) {
	if (size && data[0] == 'Z') {
		Card::put("sd:/packed", data + 1, size - 1);
		CardIo::start();
		FILE *f = fopen("sd:/packed", "rb");
		std::vector<unsigned char> to(size > 2 ? data[2] * 4 + 1 : 9);
		LZX_DecodeFromFile(to.data(), f, to.size()); fclose(f); CardIo::on = false; return;
	}
	Card::Bytes names; if (size == 1 && data[0] == 'N') { names = endless(); data = (const uint8_t *)names.data(); size = names.size(); }
	Card::put("sd:/g.nds", data, size);
	CardIo::start();
	if (!romFSInit("sd:/g.nds")) Card::fault("the game does not open");
	for (const char *path : {"rom:/child", "rom:/data/sound/a.sdat", "rom:/data/../data/x", "rom:/nothing", "rom:/data", "rom:/", "a"}) {
		CardIo::reads = 0;
		struct stat st = {}; bootFSstat(&R, path, &st);
		nitroFSStruct f = {};
		const bool there = bootFSOpen(&R, &f, path, 0, 0) == 0;
		Card::must(CardIo::reads < 600000, "minutes go by before the game starts");
		if (!there) continue;
		Card::must(f.start <= f.end && f.end <= (off_t)size, "a file that is not in the game is opened");
		static char room[0x800]; long all = 0; ssize_t n;
		while ((n = bootFSRead(&R, &f, room, sizeof room)) > 0) all += n;
		Card::must(n == 0 && all == f.end - f.start, "a file of the game is not read as long as it is");
		bootFSSeek(&R, &f, 4, SEEK_SET); bootFSSeek(&R, &f, -2, SEEK_END); bootFSRead(&R, &f, room, 8);
	}
	if (size == 0x140 && !memcmp(data, game().data(), size)) { nitroFSStruct f = {}; Card::must(!bootFSOpen(&R, &f, "rom:/data/sound/a.sdat", 0, 0) && f.start == 0xE0 && offsetOfOpenedNitroFile == 0xE0, "a good game's file is not found"); }
	CardIo::on = false;
}
