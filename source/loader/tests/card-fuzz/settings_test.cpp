// nds-bootstrap.ini with anything in it, up to the start of the game. The file under test is the text behind the first lines.
// sources: tests/card-fuzz/whole.cpp tests/card-fuzz/cardio.cpp retail/arm9/source/conf_sd.cpp retail/arm9/source/pck_load.cpp retail/arm9/source/homeLaunch.cpp retail/arm9/source/homeAssets.cpp
// sources: retail/arm9/source/homeGuestLocate.cpp retail/arm9/source/homebrew.cpp retail/arm9/source/brewSave.cpp retail/arm9/source/lzx.c retail/arm9/source/lzss.c retail/arm9/source/blz.c retail/arm9/source/u128_math.c
// sources: retail/arm9/libeasysave/source/ini/refresh.cpp retail/arm9/libeasysave/source/ini/fetch.cpp retail/arm9/libeasysave/source/ini/set.cpp retail/arm9/libeasysave/source/ini/flush.cpp
// include: tests/card-fuzz/shim/console retail/arm9/source retail/arm9/include retail/arm9/include/flashcard retail/arm9/include/polarssl retail/arm9/include/twltool retail/arm9/include/gm9i
// include: retail/arm9/include/nand retail/arm9/libeasysave/include retail/common/include $LIBNDS
// flags: -DWHOLE_NDS -DHOME_CATALOGUE_IO=1 -DHOME_THEMED -DHOME_GUEST -DHOME_HUD=1 -DHOME_KEEPER=1 -DNO_CARDID -DDEFAULT_CARD_READ_DMA -Diprintf=printf -Dsniprintf=snprintf -fno-sanitize=nonnull-attribute
// link: $CARDIO
#include "whole.h"
#include "locations.h"
const unsigned headerBytes = 0;
static const char First[] = "[NDS-BOOTSTRAP]\nNDS_PATH = sd:/roms/nds/Game.nds\nSAV_PATH = sd:/roms/nds/saves/Game.sav\n";
static const char *const Words[] = {"APP_PATH", "PRV_PATH", "BNR_PATH", "SAV_PATH", "NDS_PATH", "QUIT_PATH", "MANUAL_PATH", "DONOR20_NDS_PATH", "DONOR5_NDS_PATH", "DONOR5_NDS_PATH_ALT", "DONORTWL_NDS_PATH",
	"DONORTWL0_NDS_PATH", "DONORTWLONLY_NDS_PATH", "DONORTWLONLY0_NDS_PATH", "GUI_LANGUAGE", "RAM_DRIVE_PATH", "HOMEBREW_ARG", "HOMEBREW_SAVE", "SLOT1_OTHER_PATH"};
static const char *const Numbers[] = {"DEBUG", "LOGGING", "LANGUAGE", "REGION", "USE_ROM_REGION", "SDNAND", "DSIWARE_SLOT1_MODE", "DSI_MODE", "CONSOLE_MODEL", "PATCH_MPU_SIZE", "ROMREAD_LED", "REMAPPED_KEY_A",
	"ASYNC_CARD_READ", "CARD_READ_DMA", "HOME_BEFORE_GAME", "MACRO_MODE", "BOOST_CPU", "BOOST_VRAM", "PHAT_COLORS", "HOTKEY", "HOMEBREW", "SAVE_RELOCATION"};
void seeds(const Add &add) {
	Card::cuts = 3;   // (the settings library itself is cut at every length by ini_test)
	add("");
	for (const char *w : Words) for (const std::string v : {std::string(), std::string("x"), std::string("sd:"), std::string("sd:/"), std::string("%s%n%99999d"), std::string("sd:/roms/nds"), "sd:/" + std::string(57, 'p'), "sd:/" + std::string(300, 'p') + ".nds", "sd:/" + std::string(3500, 'q')})
		add("DSI_MODE = 1\nSDNAND = 0\nHOMEBREW = 0\n" + std::string(w) + " = " + v + "\n");
	for (const char *w : Numbers) for (const char *v : {"", "-1", "-2", "1", "2", "255", "99999999999", "-99999999999", "0x80000000", "?"}) add(std::string(w) + " = " + v + "\n");
	add("HOMEBREW = 1\nRAM_DRIVE_PATH = sd:/roms/nds\nHOMEBREW_ARG = " + std::string(3000, 'a') + "\n");
	add("SAV_PATH = sd:/roms/nds/Game.nds\n");
	add("LOGGING = 1\nDEBUG = 1\n"); add("LOGGING = 1\nDEBUG = 1\n;no log\n"); add("DEBUG = 1\n;no log\n");
}
void one(const uint8_t *data, size_t size) {
	std::string more((const char *)data, size), ini;
	// what the menu says first stays, unless the text says it again: the settings library takes the first, so it goes in front
	ini = "[NDS-BOOTSTRAP]\n" + more + "\n" + (First + 16);
	wholeCard();
	if (more.compare(0, 12, "DSI_MODE = 1") == 0) Card::put("sd:/roms/nds/Game.nds", goodGame(2));
	Card::put("sd:/_nds/nds-bootstrap.ini", ini);
	static const char Log[] = "sd:/NDSBTSRP.LOG";
	::rmdir(Log); if (more.find(";no log") != std::string::npos) { ::unlink(Log); mkdir(Log, 0777); }   // a folder has its name
	remember();
	memoryThere();
	u8 *const names = (u8 *)0x02EFF400, *const back[] = {(u8 *)(LOADER_RETURN_LOCATION) + 256, (u8 *)(LOADER_RETURN_SDK5_LOCATION) + 256, (u8 *)(LOADER_RETURN_DSIWARE_LOCATION) + 256};
	memset(names, 0xEE, 32); for (u8 *b : back) memset(b, 0xEE, 32);
	CardIo::start(); CardIo::on = false;
	const End how = wholeStart();
	Card::must(sameCard(), "a file of the player's is not as it was");
	Card::must(how != STOPPED, "a dead end: the console has to be switched off");
	for (int i = 0; i < 32; ++i) Card::must(names[i] == 0xEE, "the program's short path goes over what lies behind it");
	for (u8 *b : back) for (int i = 0; i < 32; ++i) Card::must(b[i] == 0xEE, "the way back goes over what lies behind it");
	if (how == STARTED) Card::must(whole.to.save != whole.to.game, "the game's own file is handed over as its save");
}
