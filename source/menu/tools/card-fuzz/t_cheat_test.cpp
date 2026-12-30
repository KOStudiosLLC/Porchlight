// The start program's own copy of the cheats reader (title/arm9/source/cheat.cpp): the chosen codes of the last game. The file: which
// game, three bytes for nothing, usrcheat.dat.
// bits: 32
// include: title/arm9/source universal/include
// cut: title/arm9/source/cheat.cpp CheatCodelist::searchCheatData CheatCodelist::parseInternal CheatCodelist::generateList CheatCodelist::getCheats CheatCodelist::getCheatsAlt CheatCodelist::writeCheatsToFile
#include "card.h"
#include <algorithm>
#include <nds.h>
#include "cheat.h"
#include "common/cheatRecord.h"
typedef unsigned int uint;
static void *tonccpy(void *d, const void *s, u32 n) { return memcpy(d, s, n); }
CheatCodelist::~CheatCodelist() {}
#include "cut/searchCheatData.inc"

using Card::Bytes;
const unsigned headerBytes = 4 + 0x140;
const char *const File = "sd:/_nds/TWiLightMenu/extras/usrcheat.dat";
struct Record : Bytes {
	Record(const char *title, uint32_t count) { text(title).u8(0); even(); u32(count); fill(32); }
	void even() { while (size() & 3) u8(0); }
	Record &folder(const char *name, int holds, bool onlyOne = false) { u32((onlyOne ? 0x11000000 : 0x10000000) | holds); text(name).u8(0).text("a note").u8(0); even(); return *this; }
	Record &cheat(const char *name, int words, bool on = false) {
		Bytes b; b.text(name).u8(0).text("").u8(0); while (b.size() & 3) b.u8(0);
		b.u32(words); for (int i = 0; i < words; ++i) b.u32(0x02000000 + i);
		u32((on ? 0x01000000 : 0) | (b.size() / 4)); append(b); return *this;
	}
};
static std::string file(const std::vector<std::string> &records) {
	Bytes b; b.text("R4 CheatCode"); b.fill(0x100 - b.size());
	uint32_t at = 0x100 + 16 * (records.size() + 1);
	for (size_t i = 0; i < records.size(); ++i) { b.u32(0x41414141 + i).u32(7).u32(at).u32(0); at += records[i].size(); }
	b.fill(16);
	for (const auto &r : records) b += r;
	return b;
}
void seeds(const Add &add) {
	const std::string plain = Record("A game", 2).cheat("Lives", 4, true).cheat("Coins", 2),
		folders = Record("Another", 7).folder("Pick one", 2, true).cheat("Easy", 2, true).cheat("Hard", 2).folder("Notes", 1).cheat("Read me", 0).folder("Empty", 0).cheat("Last", 6, true),
		last = Record("Folder at the end", 2).folder("Open", 1).cheat("One", 2, true);
	for (int game = 0; game < 3; ++game) add(std::string{char(game), 0, 0, 0} + file({plain, folders, last}));
	add(std::string{0, 0, 0, 0} + file({Record("", 0)}));
}
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	Card::put(File, data + 4, size - 4);
	CheatCodelist list;
	FILE *const db = fopen(File, "rb");
	list.parseInternal(db, 0x41414141 + data[0] % 3, 7);
	fclose(db);
	size_t words = 0;
	for (const auto &c : list.getCheatsAlt()) { Card::touch(c._title.data(), c._title.size()); words += c._cheat.size(); }
	Card::must(words == list.getCheats().size(), "the two lists of codes differ");
	list.writeCheatsToFile("sd:/cheatData.bin");
	Card::must(Card::slurp("sd:/cheatData.bin").size() == words * 4 + 4, "the loader's file has another length");
}
