// The cheats database (cheat.cpp): finding a game in it, the editor's list, the chosen codes of a start, and the choice written
// back into the owner's own file: only the marks may change. The file: which game, two bytes of choice, one for nothing, usrcheat.dat.
// bits: 32
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
// cut: romsel_dsimenutheme/arm9/source/cheat.cpp CheatCodelist::searchCheatData CheatCodelist::Search::next CheatCodelist::Search::more CheatCodelist::Search::found CheatCodelist::parseInternal CheatCodelist::parseFound CheatCodelist::deselectFolder CheatCodelist::getCheats insideFolder updateDB CheatCodelist::onGenerate
#include "card.h"
#include <algorithm>
#include <nds.h>
#define private public
#include "cheat.h"
#undef private
#include "common/cheatRecord.h"
#include "cheatListRoom.h"
static struct Machine { bool isRunFromSD() { return true; } } machine;
#define sys() machine
#define COLD_PAGE_CODE(page)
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
		folders = Record("Another", 7).folder("Pick one", 2, true).cheat("Easy", 2, true).cheat("Hard", 2).folder("Notes", 1).cheat("Read me", 0).folder("Empty", 0).cheat("Last", 6),
		only = Record("Notes only", 2).folder("Notes", 1).cheat("Read me", 0);
	for (int game = 0; game < 3; ++game) add(std::string{char(game), 5, 3, 0} + file({plain, folders, only}));
	add(std::string{0, 1, 1, 0} + file({Record("", 0)}));
}
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	const std::string before((const char *)data + 4, size - 4);
	Card::put(File, before);
	const uint32_t game = 0x41414141 + data[0] % 3;
	for (const bool chosenOnly : {true, false}) {
		CheatCodelist list;
		FILE *const db = fopen(File, "rb");
		const bool found = list.parseInternal(db, game, 7, chosenOnly);
		fclose(db);
		if (!found) { Card::must(list._data.empty(), "a list of a game that is not there"); continue; }
		for (auto &c : list._data) { Card::touch(c._title.data(), c._title.size()); Card::touch(c._cheat.data(), c._cheat.size() * 4); }
		list.getCheats();
		if (chosenOnly) continue;
		std::vector<size_t> marks;
		for (size_t i = 0; i < list._data.size(); ++i) {
			auto &c = list._data[i];
			if (c._flags & cCheatDatItem::EFolder) {
				for (const cCheatDatItem *in : insideFolder(list._data, i)) Card::must(in > &c && in < list._data.data() + list._data.size(), "a cheat outside the list");
				continue;
			}
			marks.push_back(c._offset);
			if (c._flags & cCheatDatItem::EOne) list.deselectFolder(i);
			if ((data[1] >> (i % 8)) & 1) c._flags ^= cCheatDatItem::ESelected;
		}
		list.onGenerate();
		const std::string after = Card::slurp(File);
		Card::must(after.size() == before.size(), "the cheats file has another length");
		std::sort(marks.begin(), marks.end());
		for (size_t i = 0; i < after.size(); ++i) if (after[i] != before[i]) Card::must(std::binary_search(marks.begin(), marks.end(), i), "something else than a mark was written into the cheats file");
	}
	unlink(File);
}
