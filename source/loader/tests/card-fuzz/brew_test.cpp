// The battery save of a game that an emulator of the DS kind gets as a disk in memory (brewSave.cpp, homebrew.cpp): what lies on the card before the start.
// The file under test says: which kind of game, what our save is like, what lies beside the game, what the loader's own file for it is like, the
// player's answer, which fault after how many reads or writes; behind that the game's own header, as far as it goes.
// sources: tests/card-fuzz/whole.cpp tests/card-fuzz/cardio.cpp retail/arm9/source/conf_sd.cpp retail/arm9/source/pck_load.cpp retail/arm9/source/homeLaunch.cpp retail/arm9/source/homeAssets.cpp
// sources: retail/arm9/source/homeGuestLocate.cpp retail/arm9/source/homebrew.cpp retail/arm9/source/brewSave.cpp retail/arm9/source/lzx.c retail/arm9/source/lzss.c retail/arm9/source/blz.c retail/arm9/source/u128_math.c
// sources: retail/arm9/libeasysave/source/ini/refresh.cpp retail/arm9/libeasysave/source/ini/fetch.cpp retail/arm9/libeasysave/source/ini/set.cpp retail/arm9/libeasysave/source/ini/flush.cpp
// include: tests/card-fuzz/shim/console retail/arm9/source retail/arm9/include retail/arm9/include/flashcard retail/arm9/include/polarssl retail/arm9/include/twltool retail/arm9/include/gm9i
// include: retail/arm9/include/nand retail/arm9/libeasysave/include retail/common/include $LIBNDS
// flags: -DWHOLE_NDS -DHOME_CATALOGUE_IO=1 -DHOME_THEMED -DHOME_GUEST -DHOME_HUD=1 -DHOME_KEEPER=1 -DNO_CARDID -DDEFAULT_CARD_READ_DMA -Diprintf=printf -Dsniprintf=snprintf -fno-sanitize=nonnull-attribute
// link: $CARDIO
#include "whole.h"
#include "load_crt0.h"
#include "home_brewsave.h"
const unsigned headerBytes = 7;
extern "C" void homebrewHandOver(const configuration *conf, loadCrt0 *loader);
int homebrewPrepare(configuration *conf);
enum { None, Whole, Other, Short, Long, Nothing, Folder, Blank, Shapes };
enum { NoOwn, EmptyOwn, CutOwn, FolderOwn, Scribble, Owns };
enum { Good, WritesStop, OneRead, ReadsStop, FullCard, SaveUnread, BesideUnread, SaveUnwritten, Faults };
static const char *const Ends[] = {".gen", ".md", ".smc", ".sfc", ".GEN", ".sms"};
static const char Own[] = "sd:/_nds/nds-bootstrap/brewSave.bin";
enum { Bytes = 0x2000, OwnBytes = BSV_SECTORS * 512 + BSV_SEENS * sizeof(BsvSeen) };
void seeds(const Add &add) {
	Card::fields = 0; Card::cuts = 1;   // (the bytes only choose a case)
	for (int ours = 0; ours < Shapes; ++ours) for (int beside = 0; beside < Shapes; ++beside) for (int answer = 0; answer < 2; ++answer)
		for (int own : {int(NoOwn), int(EmptyOwn)}) add(Card::Bytes().u8(ours & 1 ? 0 : 2).u8(ours).u8(beside).u8(own).u8(answer).u8(0).u8(0));
	for (int ours : {int(Whole), int(Short), int(None)}) for (int beside : {int(Other), int(None)}) {
		for (int own = 0; own < Owns; ++own) add(Card::Bytes().u8(0).u8(ours).u8(beside).u8(own).u8(1).u8(0).u8(0));
		for (int fault = 1; fault < Faults; ++fault) for (int n = 0; n < (fault >= FullCard ? 6 : 24); ++n) add(Card::Bytes().u8(0).u8(ours).u8(beside).u8(EmptyOwn).u8(1).u8(fault).u8(n));
	}
	for (int kind = 0; kind < 6; ++kind) add(Card::Bytes().u8(kind).u8(Whole).u8(Other).u8(EmptyOwn).u8(1).u8(0).u8(0));
	for (u32 end : {0u, 0x200000u, 0x200001u, 0x200003u, 0x200080u, 0x20FFFFu, 0x210000u, 0x7FFFFFFFu, 0xFFFFFFFFu})   // how much save memory a Mega Drive game says it has
		add(Card::Bytes().u8(0).u8(Whole).u8(Other).u8(EmptyOwn).u8(1).u8(0).u8(0).u8('R').u8('A').u8(0xF8).u8(0x20).u8(0).u8(0x20).u8(0).u8(1).u8(end >> 24).u8(end >> 16).u8(end >> 8).u8(end));
}
static std::string contents(int shape, char first) {
	std::string s(shape == Short ? Bytes / 2 : shape == Long ? Bytes + 0x210 : Bytes, 0);
	if (shape == Nothing) s.clear();
	if (shape != Blank) for (size_t i = 0; i < s.size(); ++i) s[i] = char(first + i * 7 + (i >> 8));
	return s;
}
static bool file(const std::string &path) { struct stat st; return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode); }
static void lay(const std::string &path, int shape, char first) {
	::unlink(path.c_str()); ::rmdir(path.c_str());
	if (shape == Folder) mkdir(path.c_str(), 0777); else if (shape != None) Card::put(path, contents(shape, first));
}
static void handOver(const std::string &game, const std::string &save, loadCrt0 *loader) {
	configuration conf = {};
	char none[] = "", nds[] = "sd:/roms/nds/Game.nds", *disk = strdup(game.c_str()), *mine = strdup(save.c_str());
	conf.ndsPath = nds; conf.homebrewArg = none; conf.homebrewDisk = disk; conf.homebrewSave = mine; conf.sdFound = true;
	CardIo::on = true; Card::counting(true);
	homebrewHandOver(&conf, loader);
	CardIo::on = false; Card::counting(false);
	free(disk); free(mine);
}
void one(const uint8_t *data, size_t size) {
	if (size < 7) return;
	memoryThere();
	static loadCrt0 loader;
	const std::string game = std::string("sd:/roms/md/Game One") + Ends[data[0] % 6], save = "sd:/roms/md/saves/" + game.substr(game.rfind('/') + 1) + ".srm", beside = "sd:/roms/md/Game One.srm";
	const int ours = data[1] % Shapes, theirs = data[2] % Shapes, own = data[3] % Owns, fault = data[5] % Faults, n = data[6];
	CardIo::start(); CardIo::on = false; Card::counting(false);
	std::string rom(0x10000, 'x');
	const bool snes = data[0] % 6 == 2 || data[0] % 6 == 3;
	if (snes) { const u8 h[] = {0x20, 2, 9, 3, 1, 0x33, 0, 0xFF, 0xFF, 0, 0}; memcpy(&rom[0x7FD5], h, sizeof h); rom[0x7FFD] = char(0x80); }
	else { memcpy(&rom[0x100], "SEGA MEGA DRIVE ", 16); const u8 h[] = {'R', 'A', 0xF8, 0x20, 0, 0x20, 0, 1, 0, 0x20, 0x1F, 0xFF}; memcpy(&rom[0x1B0], h, sizeof h); rom[0x1B4] = 0; rom[0x1B5] = 0x20; rom[0x1B6] = 0; rom[0x1B7] = 0; }
	if (size > 7) memcpy(&rom[snes ? 0x7FC0 : 0x1B0], data + 7, std::min<size_t>(size - 7, 0x40));
	Card::put(game, rom);
	for (int i = 1; i < 6; ++i) ::unlink((save + ".old" + (i > 1 ? std::to_string(i) : "")).c_str());
	lay(save, ours, 'a'); lay(beside, theirs, 'A');
	::unlink(Own); ::rmdir(Own); Card::put("sd:/_nds/nds-bootstrap/other", "x");   // (the folder is there: the start makes it before)
	if (own == EmptyOwn) Card::put(Own, std::string(OwnBytes, 0));
	if (own == CutOwn) Card::put(Own, std::string(700, 0));
	if (own == FolderOwn) mkdir(Own, 0777);
	if (own == Scribble) { std::string s(OwnBytes, 0); for (size_t i = 0; i < s.size(); ++i) s[i] = char(i * 13 + (i >> 9)); memcpy(&s[0], "SAVE", 4); Card::put(Own, s); }
	wholeAnswer = data[4] & 1;
	if (fault == WritesStop) CardIo::writesGood = n;
	if (fault == OneRead) { CardIo::readsGood = n; CardIo::readsBad = 1; }
	if (fault == ReadsStop) CardIo::readsGood = n;
	if (fault == FullCard) CardIo::room = n * 0x400;
	if (fault == SaveUnread) CardIo::unread = save;
	if (fault == BesideUnread) CardIo::unread = beside;
	if (fault == SaveUnwritten) CardIo::unwritten = save;
	memset(&loader, 0, sizeof loader);
	handOver(game, save, &loader);
	const std::string old = contents(ours, 'a');
	const auto kept = [&](const char *when) {
		Card::must(Card::slurp(game) == rom, "the game's own file was changed");
		if (theirs == Folder) { struct stat st; Card::must(stat(beside.c_str(), &st) == 0 && S_ISDIR(st.st_mode), "a folder beside the game is gone"); }
		else if (theirs != None) Card::must(file(beside) && Card::slurp(beside) == contents(theirs, 'A'), "the save beside the game was changed");
		if (ours == None || ours == Folder || old.empty()) return;
		bool there = file(save) && Card::slurp(save) == old;
		for (int i = 1; i < 6 && !there; ++i) { const std::string p = save + ".old" + (i > 1 ? std::to_string(i) : ""); there = file(p) && Card::slurp(p) == old; }
		// (one that is too short gets zeros behind it: nothing of it is lost by that)
		if (!there && ours == Short && file(save)) { const std::string now = Card::slurp(save); there = now.size() >= old.size() && now.compare(0, old.size(), old) == 0; }
		Card::must(there, when);
	};
	kept("the player's save is gone");
	const auto good = [&] {
		const u32 bytes = loader.brewSaveFile[1];
		if (!bytes) return;
		struct stat st;
		Card::must(stat(save.c_str(), &st) == 0 && S_ISREG(st.st_mode) && u32(st.st_size) >= bytes && loader.brewSaveFile[0] == u32(st.st_ino), "the game's save would be written to a place that is not its file's");
		Card::must(!(bytes & 3) && bytes <= BSV_MAX && stat(Own, &st) == 0 && st.st_size >= OwnBytes && loader.brewSaveFile[3] == u32(st.st_ino), "what a write needs is not there");
		std::string now = Card::slurp(save); now.resize(bytes);
		Card::must(bsvSum((const u32 *)now.data(), bytes, BSV_SEED, 0) == loader.brewSaveFile[2], "the save is not what the emulator is told it is");
	};
	good();
	// the next start, with a good card: what was cut off is finished, and nothing is lost by that either
	CardIo::start(); CardIo::on = false;
	memset(&loader, 0, sizeof loader);
	handOver(game, save, &loader);
	kept("the player's save is gone after the next start");
	good();
	if (size == 7 && data[0] % 6 < 5 && ours != Folder && own != FolderOwn && theirs != Folder) Card::must(loader.brewSaveFile[1] == Bytes, "the next start does not find its save again");
}
