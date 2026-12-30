// What lies where the loader looks: each of its files and folders missing, empty, a folder, read-only, cut, too long or wrong inside,
// alone and by twos; a read or a write that fails in the middle of the start; a card without room.
// sources: tests/card-fuzz/whole.cpp tests/card-fuzz/cardio.cpp retail/arm9/source/conf_sd.cpp retail/arm9/source/pck_load.cpp retail/arm9/source/homeLaunch.cpp retail/arm9/source/homeAssets.cpp
// sources: retail/arm9/source/homeGuestLocate.cpp retail/arm9/source/homebrew.cpp retail/arm9/source/brewSave.cpp retail/arm9/source/lzx.c retail/arm9/source/lzss.c retail/arm9/source/blz.c retail/arm9/source/u128_math.c
// sources: retail/arm9/libeasysave/source/ini/refresh.cpp retail/arm9/libeasysave/source/ini/fetch.cpp retail/arm9/libeasysave/source/ini/set.cpp retail/arm9/libeasysave/source/ini/flush.cpp
// include: tests/card-fuzz/shim/console retail/arm9/source retail/arm9/include retail/arm9/include/flashcard retail/arm9/include/polarssl retail/arm9/include/twltool retail/arm9/include/gm9i
// include: retail/arm9/include/nand retail/arm9/libeasysave/include retail/common/include $LIBNDS
// flags: -DWHOLE_NDS -DHOME_CATALOGUE_IO=1 -DHOME_THEMED -DHOME_GUEST -DHOME_HUD=1 -DHOME_KEEPER=1 -DNO_CARDID -DDEFAULT_CARD_READ_DMA -Diprintf=printf -Dsniprintf=snprintf -fno-sanitize=nonnull-attribute
// link: $CARDIO
#include "whole.h"
#include <dirent.h>
#include <algorithm>
static const char *const Where[] = {
	"sd:/roms/nds/Game.nds", "sd:/roms/nds/saves/Game.sav", "sd:/_nds/nds-bootstrap.ini", "sd:/_nds/pagefile.sys",
	"sd:/_nds/nds-bootstrap/screenshots.tar", "sd:/_nds/nds-bootstrap/ramDump.bin", "sd:/_nds/nds-bootstrap/apFixOverlays.bin",
	"sd:/_nds/nds-bootstrap/softResetParams.bin", "sd:/_nds/nds-bootstrap/patchOffsetCache/ZZZE-0000.bin", "sd:/_nds/nds-bootstrap/patchOffsetCache",
	"sd:/_nds/nds-bootstrap", "sd:/_nds/nds-bootstrap/cheatData.bin", "sd:/_nds/nds-bootstrap/wideCheatData.bin", "sd:/_nds/nds-bootstrap/esrb.bin",
	"sd:/_nds/colorLut/currentSetting.txt", "sd:/_nds/colorLut/some.lut", "sd:/_nds/nds-bootstrap/TWLFontTable.dat", "sd:/_nds/nds-bootstrap/apFix/Game.ips",
	"sd:/_nds/nds-bootstrap/apFix/ZZZE-0000.bin", "sd:/_nds/nds-bootstrap/home/guest.hgi", "sd:/_nds/nds-bootstrap/home/warm.bin",
	"sd:/_nds/TWiLightMenu/extras/suspend-catalogue.shc", "sd:/_nds/TWiLightMenu/gamesettings/store.bin", "sd:/_nds/TWiLightMenu/gamesettings",
	"sd:/_nds/TWiLightMenu/settings.ini", "sd:/_nds/TWiLightMenu/dsimenu.srldr", "sd:/_nds/TWiLightMenu/nav-library.ini",
	"sd:/private/ds/app/484E494A/pit.bin", "sd:/_nds/igm.txt", "sd:/NDSBTSRP.LOG", "sd:/_nds/nds-bootstrap/extfont.lz77"};
enum { Files = sizeof Where / sizeof Where[0], Shapes = 10 };
enum { Missing, Empty, Folder, ReadOnly, OneByte, Half, Long, Wrong, Asked, Huge };
enum { None, ReadsStop, OneReadFails, WritesStop, FileUnread, FileUnwritten, Room, Parts, SaveList, Button, Again, Faults };   // Room: so many MB are free on the card, and the loader's own files are not there yet. Parts: the card's partitions, which one is active (4: none), what kind each is, which hold a file system. SaveList: how many places the save has, which of them (from 0) is followed by something else, and by what. Button: the game's file has this shape, and the player presses this button first. Again: the game was started once before, so all files are there; then this one is marked read-only (AllFiles: every one, NoFile: none), and 1: no cluster is free, 2: the save's list is asked place by place
enum { Nothing, Free, First, End16, OffTheCard, Itself, TheStart, OneBefore, Longer, Whats };   // what follows a place of the save instead: nothing (the file ends), no place, place 1, a damaged place, one behind the card, the same, the first, the one before, or the list goes on behind the save's size
enum { AllFiles = 200, NoFile };
const unsigned headerBytes = 0;
void seeds(const Add &add) {
	add("");
	for (int f = 0; f < Files; ++f) for (int s = 0; s < Shapes; ++s) add(Card::Bytes().u8(None).u8(0).u8(f).u8(s));
	for (int f : {FileUnread, FileUnwritten}) for (int n = 0; n < Files; ++n) add(Card::Bytes().u8(f).u8(n));
	for (int f : {ReadsStop, OneReadFails, WritesStop}) for (int n = 0; n < 40; ++n) add(Card::Bytes().u8(f).u8(n));
	for (int n = 40; n < 256; ++n) add(Card::Bytes().u8(OneReadFails).u8(n));
	for (int n = 0; n < 64; ++n) add(Card::Bytes().u8(Room).u8(n));
	for (int active = 0; active < 5; ++active) for (int kinds = 1; kinds < 16; ++kinds) for (int fats = 0; fats < 32; fats += 6) add(Card::Bytes().u8(Parts).u8(active).u8(kinds).u8(fats));
	for (int places : {1, 2, 3, 4, 9, 64, 200}) for (int at : {0, 1, 2, 3, 7, 8, 62, 63, 199}) for (int what = 0; what < Whats; ++what) if (at < places) add(Card::Bytes().u8(SaveList).u8(places).u8(at).u8(what));
	for (int s : {Missing, Empty, Folder, OneByte}) for (int key = 0; key < 14; ++key) add(Card::Bytes().u8(Button).u8(s).u8(key));
	for (int f = 0; f < Files + 2; ++f) for (int how = 0; how < 4; ++how) add(Card::Bytes().u8(Again).u8(f < Files ? f : AllFiles + f - Files).u8(how));
	for (int more = 1; more < 4; ++more) add(Card::Bytes().u8(Parts).u8(4).u8(1).u8(2).u8(more));
	for (int n : {0, 1, 4, 40, 50, 56}) for (int s : {OneByte, Half, Folder}) for (int f = 3; f < 9; ++f) add(Card::Bytes().u8(Room).u8(n).u8(f).u8(s));
}
static void away(const std::string &path) {   // on the test's own card, in the test's own folder
	struct stat st;
	if (lstat(path.c_str(), &st)) return;
	if (!S_ISDIR(st.st_mode)) { ::unlink(path.c_str()); return; }
	std::vector<std::string> names;
	if (DIR *d = opendir(path.c_str())) { while (const dirent *e = readdir(d)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) names.push_back(e->d_name); closedir(d); }
	for (const auto &n : names) away(path + "/" + n);
	::rmdir(path.c_str());
}
static void mark(const std::string &path) { struct stat st; if (!stat(path.c_str(), &st) && S_ISREG(st.st_mode)) chmod(path.c_str(), 0444); }
static void shape(const std::string &path, int how) {
	for (size_t at = path.find('/', 4); at != std::string::npos; at = path.find('/', at + 1)) { struct stat st; if (!stat(path.substr(0, at).c_str(), &st) && !S_ISDIR(st.st_mode)) return; }   // its folder is a file by now
	const std::string was = Card::slurp(path);
	away(path);
	switch (how) {
	case Missing: return;
	case Empty: Card::put(path, std::string()); return;
	case Folder: Card::put(path + "/a photo of the player's.jpg", std::string("a photo")); return;
	case ReadOnly: Card::put(path, was.empty() ? std::string(0x200, 1) : was); chmod(path.c_str(), 0444); return;
	case OneByte: Card::put(path, std::string("B")); return;
	case Half: Card::put(path, was.size() < 2 ? std::string("half a wo") : was.substr(0, was.size() / 2)); return;
	case Long: Card::put(path, was + std::string(0x30000, 'l')); return;
	case Wrong: { std::string w; for (int i = 0; i < 0x1800; ++i) w += char(i * 73 >> 3 ^ i); Card::put(path, w); return; }
	case Asked: Card::put(path, std::string(0x1000, '%')); return;
	case Huge: { Card::put(path, std::string("\n[RECENT]\n")); if (truncate(path.c_str(), 64 << 20)) Card::fault("no room for this test"); return; }   // a film with that name
	}
}
static void toWrite(u32 place, unsigned size, const char *what) {   // what the game's part of the loader writes to later has to be a file, and long enough
	if (!place) return;
	std::string found; long long bytes = -1;
	std::function<void(const std::string &)> look = [&](const std::string &at) {
		DIR *d = opendir(at.c_str()); if (!d) return;
		std::vector<std::string> names;
		while (const dirent *e = readdir(d)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) names.push_back(e->d_name);
		closedir(d);
		for (const auto &n : names) {
			struct stat st; const std::string path = at + "/" + n;
			if (stat(path.c_str(), &st)) continue;
			if (u32(st.st_ino) == place) { found = path; bytes = S_ISREG(st.st_mode) ? st.st_size : -1; }
			if (S_ISDIR(st.st_mode)) look(path);
		}
	};
	look("sd:");
	char words[200];
	if (bytes < 0) { snprintf(words, sizeof words, "%s would be written over the folder %s", what, found.c_str()); Card::fault(words); }
	if (bytes < size) { snprintf(words, sizeof words, "%s would be written behind the end of %s (%lld bytes)", what, found.c_str(), bytes); Card::fault(words); }
}
void one(const uint8_t *data, size_t size) {
	static std::vector<std::string> changed;
	for (const auto &c : changed) away(c);
	changed.clear();
	wholeCard();
	const bool parts = size > 3 && data[0] % Faults == Parts;
	int ours = -1, theirs = -1;   // the partition of the library, of the second processor
	wholeTable.clear();
	if (parts) {
		const int more = size > 4 ? data[4] & 3 : 0;   // 1: the first is a list of further ones; 2: it begins behind the first 8 GB
		wholeTable.assign(512, 0); wholeTable[0] = data[3];
		for (int i = 3; i >= 0; --i) {
			char *const p = &wholeTable[0x1BE + i * 16];
			p[4] = data[2] >> i & 1 ? !i && more & 1 ? 0x0F : 0x0B : 0; p[9] = i + 1; if (!i && more & 2) p[11] = 1;
			if (p[4] && (data[3] >> (i + 1) & 1 || p[4] == 0x0F)) ours = i;
			if (p[4]) theirs = i;
		}
		if (data[1] % 5 < 4) { wholeTable[0x1BE + data[1] % 5 * 16] = char(0x80); theirs = data[1] % 5; }
		if (!ours && more) theirs = -1;
	}
	const bool list = size > 3 && data[0] % Faults == SaveList;
	bool kept = true;
	wholeList.clear(); wholeCluster = 1u << 30;
	if (list) {
		const u32 places = data[1] ? data[1] : 1, at = data[2] % places, what = data[3] % Whats;
		wholeCluster = 512; away(Where[5]);
		Card::put(Where[1], std::string(places * 512 - 100, 's')); changed.push_back(Where[1]);
		struct stat save; Card::must(!stat(Where[1], &save), "no save");
		const u32 first = save.st_ino;
		for (u32 i = 0; i + 1 < places; ++i) wholeList[first + i] = first + i + 1;
		const u32 instead[] = {0xFFFFFFFF, 0, 1, 0xFFFFFFF7, 0xFFFFFFF0, first + at, first, first + at - (at > 0)};
		if (what == Longer) { wholeList[first + places - 1] = first + places; wholeList[first + places] = first + places + 1; }
		else wholeList[first + at] = instead[what];
		kept = what == Longer || (what < Itself && at == places - 1);
	}
	const bool button = size == 3 && data[0] % Faults == Button;
	if (button) { changed.push_back(Where[0]); shape(Where[0], data[1] % 4 == 3 ? OneByte : data[1] % 4); }
	for (size_t i = 2; !parts && !list && !button && i + 1 < size && i < 8; i += 2) {
		const std::string path = Where[data[i] % Files];
		changed.push_back(path);
		shape(path, data[i + 1] % Shapes);
	}
	const int fault = size ? data[0] % Faults : 0, n = size > 1 ? data[1] : 0;
	if (fault == Room) for (int f = 3; f < 9; ++f) if (std::find(changed.begin(), changed.end(), Where[f]) == changed.end()) away(Where[f]);
	remember();
	CardIo::start(); CardIo::on = false;
	if (fault == Room) CardIo::room = (long long)n << 20;
	if (fault == ReadsStop) CardIo::readsGood = n;
	if (fault == OneReadFails) { CardIo::readsGood = n; CardIo::readsBad = 1; }
	if (fault == FileUnread) CardIo::unread = Where[n % Files];
	if (fault == FileUnwritten) CardIo::unwritten = Where[n % Files];
	if (fault == WritesStop) CardIo::writesGood = n;
	if (fault) changed.insert(changed.end(), {Where[3], Where[4], Where[5], Where[6], Where[7], Where[8]});
	if (button) {
		wholeKeys = 1u << data[2] % 14 & ~KEY_A;
		const End other = wholeStart();
		wholeKeys = KEY_START | KEY_A;
		Card::must(other == STOPPED, "the page goes at another button than the one it names");
	}
	const bool again = size == 3 && data[0] % Faults == Again;
	Clusters before = {};
	if (again) {
		CardIo::room = -1;
		Card::must(wholeStart() == STARTED, "a good card does not start");
		before = whole.to; changed.insert(changed.end(), Where, Where + 9);
		for (int f = 0; f < Files; ++f) if (n == f || n == AllFiles) { mark(Where[f]); changed.push_back(Where[f]); }
		remember();
		CardIo::start(); CardIo::on = false;
		if (data[2] & 1) CardIo::room = 0;
		if (data[2] & 2) {
			struct stat save; wholeCluster = 512;
			if (!stat(Where[1], &save)) for (u32 i = 0; i + 1 < (save.st_size + 511) / 512; ++i) wholeList[save.st_ino + i] = save.st_ino + i + 1;
		}
	}
	const End how = wholeStart();
	if (again) {
		Card::must(how == STARTED, data[2] & 1 ? "a full card with all files there does not start its game" : "a file is marked read-only, and the game does not start");
		if (memcmp(&before, &whole.to, sizeof before)) { for (u32 i = 0; i < sizeof before / 4; ++i) if (((u32 *)&before)[i] != ((u32 *)&whole.to)[i]) fprintf(stderr, "file %u of the start\n", i); Card::fault("the second start takes other files than the first"); }
	}
	if (how == MENU) Card::must(CardIo::said.size() > 21 && CardIo::said.substr(CardIo::said.size() - 21) == "\nA  Back to the menu\n", "the page does not say how to go back");
	Card::must(sameCard(), "a file of the player's is not as it was");
	struct stat menu;
	Card::must(how != STOPPED || stat(TheMenu, &menu), "a dead end: the console has to be switched off");
	if (parts) Card::must(how == (ours < 0 || ours == theirs ? STARTED : MENU), ours < 0 || ours == theirs ? "a good card does not start" : "the second processor would write into another partition");
	if (list) Card::must(how == (kept ? STARTED : MENU), kept ? "a game with a good save does not start" : "a game starts whose save can not be kept");
	if (list && !kept) Card::must(CardIo::said == "Couldn't load your save.\n\nIf it keeps happening, check\nyour SD card on a computer.\n\nA  Back to the menu\n", "other words than the menu's");
	if (list && !kept) Card::must(stat(Where[5], &menu) != 0, "files are made for a game that does not start");
	if (parts && how == MENU) Card::must(CardIo::said == "This SD card has several\npartitions.\n\nGames need a card with one.\n\nA  Back to the menu\n", "other words for the card's partitions");
	if (button) Card::must(CardIo::said == "The game's file can't be read.\n\nA  Back to the menu\n", "other words for a game that can not be read");
	if (fault == Room && size == 2 && (n <= 40 || n >= 50)) Card::must(how == (n <= 40 ? MENU : STARTED), n <= 40 ? "a start without room does not lead back to the menu" : "a card with room does not start");
	if (fault == Room && size == 2 && n >= 60) Card::must(whole.to.screenshots && whole.to.ramDump && whole.to.overlays, "a file has room and is not made");
	// (on the console every single read is a way to the card and back, and a megabyte a second)
	Card::must(CardIo::reads < 100000 && CardIo::passed < 24 << 20, "minutes go by before the game starts");
	if (how != STARTED) return;
	toWrite(whole.to.save, whole.conf.saveSize ? whole.conf.saveSize : 1, "the game's save");
	toWrite(whole.to.page, 0x400000, "the game's memory");
	toWrite(whole.to.srParams, 0x50, "the start's notes");
	toWrite(whole.to.ramDump, 0x02000000, "a picture of the memory");
	toWrite(whole.to.screenshots, 0x4BCC00, "a screenshot");
	toWrite(whole.to.overlays, 0xA00000, "a part of the game");
	toWrite(whole.to.patchCache, 0x200, "the patches' list");
}
