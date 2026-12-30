// The game's own file: every number of its header is the stranger's. The file under test says what is changed in a good one:
// 1 byte: which console it is for (0 DS, 1 both, 2 DSi); then 2 bytes where in the header and 4 bytes what is put there, as often as wanted;
// place 0xFFFF: the game's file is cut off there; 0xFFFE: it is so long. "F", kind, number of a field: every awkward value in that field. "H" and kind instead of the first byte:
// the same file as a homebrew program, which the boot code of its own loads (HOMEBREW = 1). "D" and 0 (DS) or 1 (DSi): a good game that borrows the second
// program of another one (its donor), and what is changed in that one; 0xFFFF: that one is so long.
// sources: tests/card-fuzz/whole.cpp tests/card-fuzz/cardio.cpp retail/arm9/source/conf_sd.cpp retail/arm9/source/pck_load.cpp retail/arm9/source/homeLaunch.cpp retail/arm9/source/homeAssets.cpp
// sources: retail/arm9/source/homeGuestLocate.cpp retail/arm9/source/homebrew.cpp retail/arm9/source/brewSave.cpp retail/arm9/source/lzx.c retail/arm9/source/lzss.c retail/arm9/source/blz.c retail/arm9/source/u128_math.c
// sources: retail/arm9/libeasysave/source/ini/refresh.cpp retail/arm9/libeasysave/source/ini/fetch.cpp retail/arm9/libeasysave/source/ini/set.cpp retail/arm9/libeasysave/source/ini/flush.cpp
// include: tests/card-fuzz/shim/console retail/arm9/source retail/arm9/include retail/arm9/include/flashcard retail/arm9/include/polarssl retail/arm9/include/twltool retail/arm9/include/gm9i
// include: retail/arm9/include/nand retail/arm9/libeasysave/include retail/common/include $LIBNDS
// flags: -DWHOLE_NDS -DHOME_CATALOGUE_IO=1 -DHOME_THEMED -DHOME_GUEST -DHOME_HUD=1 -DHOME_KEEPER=1 -DNO_CARDID -DDEFAULT_CARD_READ_DMA -Diprintf=printf -Dsniprintf=snprintf -fno-sanitize=nonnull-attribute
// link: $CARDIO
#include "whole.h"
const unsigned headerBytes = 0;
static const u16 Field[] = {0x12 - 2, 0x20, 0x24, 0x28, 0x2C, 0x30, 0x34, 0x38, 0x3C, 0x40, 0x44, 0x48, 0x4C, 0x50, 0x54, 0x58, 0x5C, 0x68, 0x80, 0x84,
	0x1A0, 0x1B4, 0x1BC, 0x1C0, 0x1C8, 0x1CC, 0x1D0, 0x1D8, 0x1DC, 0x20C, 0x210, 0x220, 0x224, 0x228, 0x22C, 0x238, 0x23C, 0xFFFF};
enum { Fields = sizeof Field / sizeof Field[0] };
static const u8 Unit[] = {0, 2, 3};
static const char *const Codes[] = {"ZZZE", "ADAE", "CLFE", "B3RE", "BDBE", "ASCE", "AYIE", "KCXE", "KNKE", "HNAE", "/../", " *?"};
void seeds(const Add &add) {
	for (int unit = 0; unit < 3; ++unit) {
		add(Card::Bytes().u8(unit));
		for (const char *code : Codes) { u32 v; memcpy(&v, code, 4); add(Card::Bytes().u8(unit).u16(0x0C).u32(v)); }
		for (int f = 0; f < Fields; ++f) add(Card::Bytes().u8('F').u8(unit).u8(f));
		for (int f = 0; f < Fields; ++f) add(Card::Bytes().u8('H').u8(unit).u8(f));
		add(Card::Bytes().u8('H').u8(unit));
	}
	for (int kind : {0, 1}) {
		add(Card::Bytes().u8('D').u8(kind));
		for (int f = 0; f < Fields; ++f) add(Card::Bytes().u8('D').u8(kind).u8(f));
		for (u32 bytes : {0x28E54u, 0x30000u, 0x30001u}) add(Card::Bytes().u8('D').u8(kind).u16(0xFFFF).u32(0x40000).u16(0x3C).u32(bytes));
		add(Card::Bytes().u8('D').u8(kind).u16(0xFFFF).u32(0x40000).u16(0x1DC).u32(0x30000));
	}
	add(Card::Bytes().u8(2).u16(0x1B4).u32(0x10));                    // a program of the DSi's own shop
	add(Card::Bytes().u8(2).u16(0x1B4).u32(0x10).u16(0x0C).u32(0x455A5A4B));
}
static bool within(u32 from, u32 bytes, u32 size) { return from <= size && bytes <= size - from; }
static void start(const std::string &game, bool twl, bool brew) {
	wholeCard();
	Card::put("sd:/roms/nds/Game.nds", game);
	if (twl) Card::put("sd:/_nds/nds-bootstrap.ini", std::string("[NDS-BOOTSTRAP]\nDSI_MODE = 1\nNDS_PATH = sd:/roms/nds/Game.nds\nSAV_PATH = sd:/roms/nds/saves/Game.sav\n"));
	if (brew) Card::put("sd:/_nds/nds-bootstrap.ini", std::string("[NDS-BOOTSTRAP]\nHOMEBREW = 1\nNDS_PATH = sd:/roms/nds/Game.nds\nSAV_PATH = \n"));
	remember();
	CardIo::start(); CardIo::on = false;
	const End how = wholeStart();
	Card::must(sameCard(), "a file of the player's is not as it was");
	Card::must(how == STARTED || how == MENU, "a dead end: the console has to be switched off");
	if (how == MENU && wholeAnswer) Card::must(CardIo::said.size() > 21 && CardIo::said.substr(CardIo::said.size() - 21) == "\nA  Back to the menu\n", "the page does not say how to go back");
	Card::must(game.size() >= 0x200 || how == MENU, "a file without a whole header is started as a game");
	const u32 *const h = (const u32 *)game.data();
	if (brew && game.size() >= 0x200) {   // whole, and all of it to where there is memory: it starts, as large as it is
		const auto good = [&](int at) { const u32 to = h[at / 4 + 2], bytes = h[at / 4 + 3]; return within(h[at / 4], bytes, game.size()) && ((to >= 0x02000000 && to <= 0x02FF0000 && bytes <= 0x02FF0000 - to) || (at != 0x20 && to >= 0x03000000 && to <= 0x03810000 && bytes <= 0x03810000 - to)); };
		const bool half = h[0x10 / 4] >> 17 & 1;
		if (h[0x2C / 4] && h[0x3C / 4] && good(0x20) && good(0x30) && (!half || ((!h[0x1CC / 4] || good(0x1C0)) && (!h[0x1DC / 4] || good(0x1D0))))) Card::must(how == STARTED, "a good homebrew program does not start");
	}
	if (twl && !brew && game.size() >= 0x230 && !(h[0x1C / 4] & 2)) {   // nothing in it is locked: what the header says of that means nothing
		std::string as = game; const std::string good = goodGame(u8(game[0x12]));
		for (int at : {0x1C, 0x220, 0x224, 0x228, 0x22C}) memcpy(&as[at], &good[at], 4);
		if (as == good) Card::must(how == STARTED && whole.conf.dsiMode, "a game without a lock does not start as a DSi game");
	}
	if (how != STARTED) return;
	const u32 memory = brew ? 0x02FF0000 : 0x02800000;
	Card::must(h[0x2C / 4] && within(h[0x20 / 4], h[0x2C / 4], game.size()) && h[0x3C / 4] && within(h[0x30 / 4], h[0x3C / 4], game.size()), "a program that is not in the file is started");
	Card::must(h[0x28 / 4] >= 0x02000000 && h[0x28 / 4] < memory && h[0x2C / 4] <= memory - h[0x28 / 4], "the game's program would be loaded where no memory is, or over the loader");
	Card::must((h[0x38 / 4] >= 0x02000000 && h[0x38 / 4] < 0x03810000) && h[0x3C / 4] <= 0x03810000 - h[0x38 / 4], "the second program would be loaded where no memory is");
	if (brew) {
		Card::must(whole.conf.loaderType == 3, "a homebrew program is started as a game");
		for (int at = 0x1C0; h[0x10 / 4] >> 17 & 1 && at <= 0x1D0; at += 0x10) if (h[at / 4 + 3]) {
			const u32 to = h[at / 4 + 2], bytes = h[at / 4 + 3];
			Card::must(within(h[at / 4], bytes, game.size()), "a DSi half that is not in the file is started");
			Card::must(to >= 0x02000000 && to < 0x03810000 && bytes <= 0x03810000 - to && !(to < 0x03000000 && bytes > 0x02FF0000 - to), "a DSi half would be loaded where no memory is");
		}
		return;
	}
	const auto &c = whole.conf;
	for (int i = 0; i < 4; ++i) if (c.dataToPreloadSize[i]) Card::must(within(c.dataToPreloadAddr[i], c.dataToPreloadSize[i], game.size()), "what is loaded ahead is not in the file");
}
static void change(std::string &file, const uint8_t *data, size_t size) {
	for (size_t i = 0; i + 6 <= size; i += 6) {
		u16 at; u32 v; memcpy(&at, data + i, 2); memcpy(&v, data + i + 2, 4);
		if (at == 0xFFFF) file.resize(v % 0x60000);
		else if ((at %= 0x400) + 4u <= file.size()) memcpy(&file[at], &v, 4);
	}
}
static void borrow(int kind, const std::string &donor) {
	wholeCard();
	std::string game = goodGame(kind ? 2 : 0);
	if (!kind) {   // the one DS game that does
		const u32 bytes = 0x25F70; memcpy(&game[0x0C], "AYIE", 4); memcpy(&game[0x3C], &bytes, 4); game.resize(0x40000);
	}
	Card::put("sd:/roms/nds/Game.nds", game);
	Card::put("sd:/roms/nds/Donor.nds", donor);
	Card::put("sd:/_nds/nds-bootstrap.ini", std::string("[NDS-BOOTSTRAP]\nSAVE_RELOCATION = 0\nDSI_MODE = ") + (kind ? "1" : "0") + "\nNDS_PATH = sd:/roms/nds/Game.nds\nSAV_PATH = sd:/roms/nds/saves/Game.sav\n"
		"DONOR20_NDS_PATH = sd:/roms/nds/Donor.nds\nDONORTWL_NDS_PATH = sd:/roms/nds/Donor.nds\nDONORTWLONLY_NDS_PATH = sd:/roms/nds/Donor.nds\nDONORTWL0_NDS_PATH = sd:/roms/nds/Donor.nds\nDONORTWLONLY0_NDS_PATH = sd:/roms/nds/Donor.nds\n");
	remember();
	CardIo::start(); CardIo::on = false;
	wholeLocked = kind;
	const End how = wholeStart();
	wholeLocked = false;
	Card::must(sameCard(), "a file of the player's is not as it was");
	Card::must(how == STARTED, "a game does not start because of the one it borrows from");
	const u32 arm7 = *(u32 *)0x026B0000, arm7i = *(u32 *)0x026B0004, *const h = (const u32 *)donor.data();
	const bool locked = kind && (h[0x1C / 4] & 2) && h[0x22C / 4] > ((h[0x1DC / 4] + 0xF) & ~0xFu);   // more of its DSi half is locked than there is: not whole
	if (locked) Card::must(!arm7, "more would be unlocked than was borrowed");
	const bool there = within(h[0x30 / 4], h[0x3C / 4], donor.size()) && (!kind || (h[0x1DC / 4] <= 0x02F88000 - 0x02E80000 && within(h[0x1D0 / 4], h[0x1DC / 4], donor.size())));
	if (there && h[0x3C / 4] == 0x30000 && !locked) Card::must(arm7 == 0x30000, "a whole second program is not borrowed");
	if (!arm7) return;
	Card::must(arm7 <= 0x30000 && donor.size() >= 0x200 && within(h[0x30 / 4], arm7, donor.size()), "a borrowed program is not in its file, or too long for its place");
	if (kind) Card::must(arm7i <= 0x02F88000 - 0x02E80000 && within(h[0x1D0 / 4], arm7i, donor.size()), "a borrowed DSi half is not in its file, or too long");
}
void one(const uint8_t *data, size_t size) {
	if (!size) return;
	Card::counting(false);   // (the test's own memory)
	if (data[0] == 'D' && size > 1) {
		const int kind = data[1] % 2;
		const std::string good = goodGame(kind ? 2 : 0);
		if (size != 3) { std::string donor = good; change(donor, data + 2, size - 2); return borrow(kind, donor); }
		for (u32 v : {0u, 1u, u32(good.size()) - 1, u32(good.size()) + 1, 0x30001u, 0x01FFFFF0u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu}) {
			std::string donor = good; const u16 at = Field[data[2] % Fields];
			if (at == 0xFFFF) donor.resize(std::min(v, u32(good.size()))); else memcpy(&donor[at], &v, 4);
			borrow(kind, donor);
		}
		return;
	}
	const bool brew = data[0] == 'H' && size > 1, all = (data[0] == 'F' || brew) && size == 3;
	const int unit = (all || brew ? data[1] : data[0]) % 3;
	const std::string good = goodGame(Unit[unit]);
	if (all) {
		const u32 end = good.size();
		for (u32 v : {0u, 1u, 0x1FFu, end - 1, end, end + 1, 0x01FFFFF0u, 0x02280000u, 0x02FFF000u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFF0u, 0xFFFFFFFFu}) {
			std::string game = good; const u16 at = Field[data[2] % Fields];
			if (at == 0xFFFF) game.resize(std::min(v, end)); else memcpy(&game[at], &v, 4);
			start(game, unit, brew);
		}
		return;
	}
	std::string game = good;
	for (size_t i = brew ? 2 : 1; i + 6 <= size; i += 6) {
		u16 at; u32 v; memcpy(&at, data + i, 2); memcpy(&v, data + i + 2, 4);
		if (at == 0xFFFF) game.resize(std::min<size_t>(v, game.size()));
		else if (at == 0xFFFE) game.resize(std::min<size_t>(v, 0x1000000));
		else if ((at %= 0x400) + 4u <= game.size()) memcpy(&game[at], &v, 4);
	}
	start(game, unit, brew);
}
