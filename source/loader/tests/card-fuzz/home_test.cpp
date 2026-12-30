// What Home finds on the card before a game starts: its pack, the list of what was played last, the game's own icon and name, Home's
// program with its warm set, the ring of visits, the menu's settings (homeLaunch.cpp, homeGuestLocate.cpp).
// The first byte says which file the rest is; the others are good ones.
// sources: tests/card-fuzz/whole.cpp tests/card-fuzz/cardio.cpp retail/arm9/source/conf_sd.cpp retail/arm9/source/pck_load.cpp retail/arm9/source/homeLaunch.cpp retail/arm9/source/homeAssets.cpp
// sources: retail/arm9/source/homeGuestLocate.cpp retail/arm9/source/homebrew.cpp retail/arm9/source/brewSave.cpp retail/arm9/source/lzx.c retail/arm9/source/lzss.c retail/arm9/source/blz.c retail/arm9/source/u128_math.c
// sources: retail/arm9/libeasysave/source/ini/refresh.cpp retail/arm9/libeasysave/source/ini/fetch.cpp retail/arm9/libeasysave/source/ini/set.cpp retail/arm9/libeasysave/source/ini/flush.cpp
// include: tests/card-fuzz/shim/console retail/arm9/source retail/arm9/include retail/arm9/include/flashcard retail/arm9/include/polarssl retail/arm9/include/twltool retail/arm9/include/gm9i
// include: retail/arm9/include/nand retail/arm9/libeasysave/include retail/common/include $LIBNDS
// flags: -DWHOLE_NDS -DHOME_CATALOGUE_IO=1 -DHOME_THEMED -DHOME_GUEST -DHOME_HUD=1 -DHOME_KEEPER=1 -DNO_CARDID -DDEFAULT_CARD_READ_DMA -Diprintf=printf -Dsniprintf=snprintf -fno-sanitize=nonnull-attribute
// link: $CARDIO
#include "whole.h"
#include "homeLaunch.h"
#include "home_pack.h"
#include "homeGuestAbi.h"
#include "home_trace.h"
#include "home_close.h"
#include "locations.h"
extern void homeGuestLocate(configuration *, const char *);
enum { Pack, Recent, Game, Guest, Warm, Trace, Settings, Name, Store, Kinds };
const unsigned headerBytes = 1 + 64;
static u32 fnv(const void *p, size_t n) { u32 h = 0x811C9DC5; for (size_t i = 0; i < n; ++i) h = (h ^ ((const u8 *)p)[i]) * 0x01000193; return h; }
static Card::Bytes catalogue() {   // SHC1: two games
	const std::string paths = "roms/nds/Game.ndsroms/nds/Other.nds";
	Card::Bytes b; b.text("SHC1").u32(1).u32(0).u32(2).u32(64).u32(0).u32(64 + 48).u32(paths.size()); b.fill(64 - b.size());
	b.u32(0).u32(0).u16(17).u16(0).text("ZZZE").u32(1).u32(2);
	b.u32(17).u32(0).u16(18).u16(0).text("ZZZF").u32(3).u32(4);
	b += paths; b.fill(0x400 - b.size()); return b;
}
static Card::Bytes pack() {
	const Card::Bytes c = catalogue(); const u32 all = 0x1000 + 0x400;
	Card::Bytes b; b.u32(HOME_PACK_MAGIC).u16(HOME_PACK_VERSION).u16(64).u32(all).u16(1).u16(32).u32(64).u32(0).text("mine"); b.fill(64 - b.size());
	b.u32(HOME_PACK_SECTION_SHC1).u32(0x1000).u32(c.size()).u32(0); b.fill(0x1000 - b.size()); b += c; return b;
}
static Card::Bytes raw(const std::string &s) { Card::Bytes b; b += s; return b; }
static Card::Bytes game() { return raw(goodGame()); }
static Card::Bytes trace() { std::vector<u32> t(128 * 512); for (u32 i = 0; i < 512; ++i) { u32 *p = &t[i * 128]; p[0] = HGT_MAGIC; p[1] = i; if (i < 9) { p[2] = 1 + i; p[5] = i == 8 ? HGT_EARLY : 0; } p[127] = hgtCheck(p); } return raw(std::string((const char *)t.data(), t.size() * 4)); }
static Card::Bytes guest() { HomeGuestHeader h = {}; h.magic = HGA_GUEST_MAGIC; h.headerBytes = sizeof h; h.imageBytes = sizeof h + 0x100; Card::Bytes b = raw(std::string((const char *)&h, sizeof h)); b.fill(0x100); return b; }
static const char Played[] = "[FAVORITES]\n0=sd:/roms/nds/Game.nds\n[RECENT]\n0=sd:/roms/nds/Game.nds\n 1 = fat:/roms/nds/OTHER.nds \n19=sd:/x\n20=y\n999999999999=z\n=\n0\n";
static Card::Bytes with(int kind, const std::string &s) { Card::Bytes b; b.u8(kind); b += s; return b; }
void seeds(const Add &add) {
	Card::fields = 3; Card::cuts = 50;
	add(with(Pack, pack())); add(with(Guest, guest())); add(with(Game, game())); add(with(Trace, trace())); add(with(Recent, Played)); add(with(Warm, "warm"));
	add(with(Settings, "[SRLOADER]\nDSI_THEME = Mine\nTHEME = 0\nSHOW_MAIN_MENU = 0\n"));
	add(with(Name, "\xe3\x83\x9d\xe3\x82\xb1\xe3\x83\xa2\xe3\x83\xb3 - A name that goes on and on.nds"));
	for (int n : {1, 40, 126, 127, 128, 200, 250}) add(with(Name, std::string(n, 'n') + "\xe3\x83\x9d" ".nds"));
	add(with(Recent, "[RECENT]\n0=" + std::string(2000, 'n') + "\n1=sd:/roms/nds/Game.nds"));
	add(with(Recent, "size"));
	add(with(Store, "short"));
	Card::Bytes p = pack(); const u32 far = 0xFFFFFFF0;
	for (int at : {8, 12, 64 + 4, 64 + 8, 0x1000 + 12, 0x1000 + 16, 0x1000 + 24, 0x1000 + 28, 0x1040, 0x1048}) { Card::Bytes q = p; memcpy(&q[at], &far, 4); add(with(Pack, q)); }
	for (u32 banner : {0x1FFu, 0x63FFu, 0x7FFFFFFFu, 0xFFFFFFF0u, 0u}) { Card::Bytes g = game(); memcpy(&g[0x68], &banner, 4); add(with(Game, g)); }
}
static bool letters(const std::string &s) {   // are these whole letters? (on the card every name is)
	for (size_t i = 0; i < s.size(); ) {
		const u8 c = s[i]; size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
		if (!n || i + n > s.size()) return false;
		for (++i; --n; ++i) if (((u8)s[i] & 0xC0) != 0x80) return false;
	}
	return true;
}
void one(const uint8_t *data, size_t size) {
	if (!size) return;
	const int kind = data[0] % Kinds; const std::string mine((const char *)data + 1, size - 1);
	const auto file = [&](int k, const char *path, const std::string &good) { Card::put(path, kind == k ? mine : good); };
	Card::counting(false);
	wholeCard();
	std::string name = kind == Name ? mine : "Game.nds";
	if (kind == Name) { for (char &c : name) if ((u8)c < 32 || strchr("<>:\"/\\|?*", c)) c = '_'; if (name.size() > 250) name.resize(250); if (name.empty() || name == "." || name == "..") name = "x"; }
	const std::string path = "sd:/roms/nds/" + name;
	static const std::string aGame = game(), aPack = pack(), aGuest = guest(), aTrace = trace();
	Card::put(path, kind == Game ? mine : aGame);
	file(Pack, "sd:/_nds/nds-bootstrap/home/mine.hpk", aPack);
	if (kind == Recent && mine == "size") { Card::put("sd:/_nds/TWiLightMenu/nav-library.ini", std::string("[RECENT]\n")); if (truncate("sd:/_nds/TWiLightMenu/nav-library.ini", 64 << 20)) Card::fault("no room for this test"); }
	else file(Recent, "sd:/_nds/TWiLightMenu/nav-library.ini", Played);
	file(Guest, HGA_GUEST_FILE, aGuest); file(Warm, HGA_WARM_FILE, "warm"); file(Trace, HGT_FILE, aTrace);
	file(Settings, "sd:/_nds/TWiLightMenu/settings.ini", "[SRLOADER]\nDSI_THEME = Mine\nTHEME = 0\n");
	if (kind == Store) Card::put(HGS_STORE_FILE, mine); else ::unlink(HGS_STORE_FILE);
	remember();
	Card::counting(true);
	alignas(4) static u8 image[HOME_LAUNCH_OFFSET + 1024]; memset(image, 0xAA, sizeof image);
	configuration conf = {}; conf.ndsPath = (char *)path.c_str(); conf.sdFound = true; conf.menuGround = 0x1234;
	memoryThere(); strcpy((char *)(LOADER_RETURN_LOCATION), HOME_CLOSE_RETURN_PATH);
	CardIo::start();
	homeLaunchPrepare(&conf, image, true);
	homeGuestLocate(&conf, "ZZZE");
	configuration keeper = conf; homeGuestLocate(&keeper, nullptr);
	CardIo::on = false; Card::counting(false);
	Card::must(CardIo::reads < 100000 && CardIo::passed < 24 << 20, "minutes go by before the game starts");
	Card::must(sameCard(), "a file of the player's is not as it was");
	const HomeLaunchRecord &r = *(const HomeLaunchRecord *)(image + HOME_LAUNCH_OFFSET);
	Card::must(r.magic == HOME_LAUNCH_MAGIC && memchr(r.title, 0, sizeof r.title) && memchr(r.packTheme, 0, sizeof r.packTheme), "Home gets a name without an end");
	Card::must(r.recentCount <= HOME_LAUNCH_RECENT, "Home gets more games than there is room for");
	// a name that is cut has to end with a whole letter
	if (kind == Name && letters(name)) Card::must(letters(r.title), "the name ends in the middle of a letter");
	if (kind == Recent && mine == Played) Card::must(r.recentCount == 2 && r.catalogueIndex == 0, "the games played last are not found");
	(void)fnv;
}
