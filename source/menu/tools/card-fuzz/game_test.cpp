// A game file on the card, as a tile takes it (iconTitle.cpp getGameInfo) and as Details and a start do: .nds, .gba, .gbc and .argv
// files, their icon files (icons/<name>.bin and .png) and the banner beside a save; and any name such a file can have.
// The file: kind, second kind, how many pieces of 64 KB the icon file is longer (if the next byte is L), then the game file; behind "ICON", if it is in there, the icon file; the name comes from the kind.
// sources: romsel_dsimenutheme/arm9/source/module_params.cpp universal/source/lodepng/lodepng.cpp
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
// cut: romsel_dsimenutheme/arm9/source/iconTitle.cpp pngIcon keepBanner bannerLanguage getGameInfo navApplyRomFacts convertIconPalette clearTitle
// cut: romsel_dsimenutheme/arm9/source/ndsheaderbanner.cpp checkDsiBinaries getSDKVersion checkRomAP grabBannerSequence clearBannerSequence playBannerSequence
#include "card.h"
#include "pngSize.h"
#include "pictures.h"
#include <algorithm>
#include <functional>
#include <string_view>
#include <strings.h>
#include <sys/stat.h>
#include <ctype.h>
#define BIT(n) (1 << (n))
#include "ndsheaderbanner.h"
#include "module_params.h"
#include "common/lodepng.h"
#include "argvFile.h"
#include "bannerAnimationPolicy.h"
#include "navFolderIconCache.h"
#include "navGameTitle.h"
using std::vector;

// What they stand on, no more.
struct NavRomFacts { char gameCode[4], gameTitle[12]; u8 unitCode, romversion; u16 headerCRC16; u32 a7mbk6, arm9destination, arm9executeAddress, arm9binarySize, arm7binarySize, arm7executeAddress, arm7destination, arm7idestination, accessControl; u8 dsi_flags; u32 sig[4]; };
namespace TWLSettings { enum { ETWLMFolder = 1, EGamesFolder = 2, ESavesFolder = 0, EDSiRetail = 0 }; }
static struct Settings {
	bool showCustomIcons = true, animateDsiIcons = true, bootstrapFile = false; int saveLocation = 0, secondaryDevice = 0, consoleModel = 0;
	std::string romfolder[2] = {"sd:/games/", "fat:/"};
	int getGameLanguage() { return 1; } int getTitleLanguage() { return 1; }
} settings;
static Settings &ms() { return settings; }
static struct Machine { bool isRunFromSD() { return true; } bool arm7SCFGLocked() { return false; } bool dsDebugRam() { return false; } bool regularDS() { return false; } } machine;
static struct Loader { int b4dsMode = 0; } loader;
static Loader &bs() { return loader; }
static bool dsiFeatures() { return true; }
static bool isDSiMode() { return false; }
#define HG_RELOC(a) (a)
static const u32 REG_MBK9 = 0;
static Machine &sys() { return machine; }
#define logPrint(...) ((void)0)
#define HG_GUEST_UNREACHABLE() ((void)0)
#define __getline getline
static void navIoDelay() {}
static bool navLibraryEnabled() { return true; }
static bool navLetterIs(const char *) { return false; }
namespace NavGames { static int grouping() { return 0; } }
static bool navLetterPicture(const char *, u8 *, u16 *) { return false; }
static void effectColorModePalette(u16 *p, u16 n) { for (int i = 0; i < n; ++i) p[i] ^= 1; }
static void *toncset(void *p, int v, u32 n) { return memset(p, v, n); }
static void *tonccpy(void *d, const void *s, u32 n) { return memcpy(d, s, n); }
static u16 swiCRC16(u16 crc, const void *data, u32 n) { for (u32 i = 0; i < n; ++i) { crc ^= ((const u8 *)data)[i]; for (int k = 0; k < 8; ++k) crc = crc & 1 ? crc >> 1 ^ 0xA001 : crc >> 1; } return crc; }
static void bootFSInit(const char *path) { Card::must(strlen(path) < 256, "a name"); }
static std::string nameInSavesFolder(const std::string &, const std::string &f) { return f; }
int getSaveNo(std::string) { return 0; }
void RemoveTrailingSlashes(std::string &s) { while (s.size() > 1 && s.back() == '/') s.pop_back(); }
std::string getBnrExtension() { return ".bnr"; }
static std::string replaceAll(std::string s, const std::string &from, const std::string &to) { for (size_t at = 0; !from.empty() && (at = s.find(from, at)) != s.npos; at += to.size()) s.replace(at, from.size(), to); return s; }
bool extension(const std::string_view filename, const std::vector<std::string_view> extensions) {
	for (const auto &e : extensions) if (filename.size() > e.size() && strncasecmp(filename.data() + filename.size() - e.size(), e.data(), e.size()) == 0) return true;
	return false;
}
static void loadParentReturnArt(sNDSBannerSlot &, int) {}
static u8 dsiMenuTiles[512]; static u16 dsiMenuPalette[16];
static int perGameSettings_bootstrapFile = -1;
enum { GL_FLIP_NONE = 1, GL_FLIP_V = 2, GL_FLIP_H = 4 };
static bool homePageStill;

char gameTid[41][5]; u8 romVersion[41], unitCode[41]; u16 headerCRC[41]; u32 a7mbk6[41];
static sNDSBannerSlot slots[41];
#define bnriconTile slots
int bnriconPalLoaded[41], bnriconPalLine[41], bnriconframenumY[41], bannerFlip[41], bnriconPalLinePrev[41], bnriconframenumYPrev[41], bannerFlipPrev[41], currentbnriconframeseq[41];
u32 bannerSlotEpoch[41]; static u16 bannerDelayNum[41]; static u16 bnriconframeseq[41][64]; u32 arm9Sig[3][4];
bool isValid[41], isCutShort[41], isTwlm[41], isUnlaunch[41], isDirectory[41], bnrSysSettings[41], bnriconisDSi[41], isDSiWare[41], isHomebrew[41], isModernHomebrew[41], requiresRamDisk[41];
int bnrRomType[41], bnrWirelessIcon[41], requiresDonorRom[41], customIcon[41];
char customIconPath[256];
static bool infoFound[41]; static const char16_t *cachedTitle[41], *blankTitle = u""; static NavFolderIconCache folderIcons; static u32 arm9StartSig[4];
alignas(32) static sNDSBannerExt bannerRead;
void getGameInfo(bool isDir, const char *name, int num, bool fromArgv, bool iconKnownAbsent = false); void navApplyRomFacts(int num, const NavRomFacts &f); void clearTitle(int); void convertIconPalette(sNDSBannerSlot *);
#include "cut/checkDsiBinaries.inc"
#include "cut/pngIcon.inc"

const unsigned headerBytes = 0x230 + 4;
using Card::Bytes;
static std::string banner(int version) {
	Bytes b; b.u16(version).fill(8).fill(22).pattern(512).pattern(32);
	for (int l = 0; l < 8; ++l) { Bytes t; for (const char c : std::string("A Game\nIts maker")) t.u16(c); t.resize(256); b += t; }
	if (version == NDS_BANNER_VER_DSi) {
		b.fill(0x800); Bytes a; a.pattern(8 * 512).pattern(8 * 32).u16(0x0004).u16(0x4108).u16(0x9A02).fill(122); b += a;
		const u16 c = swiCRC16(0xFFFF, a.data(), 0x1180); b[8] = c & 255; b[9] = c >> 8;
	}
	return b;
}
static std::string game(int unit, int version, unsigned flags) {
	sNDSHeaderExt h = {};
	memcpy(h.gameTitle, "A GAME", 6); memcpy(h.gameCode, "ABCE", 4); h.unitCode = unit; h.dsi_flags = flags;
	h.arm9romOffset = 0x400; h.arm9executeAddress = h.arm9destination = 0x02000000; h.arm9binarySize = 0x200; h.unknownRAM1 = 0x02000104;
	h.arm7romOffset = 0x600; h.arm7executeAddress = h.arm7destination = 0x02380000; h.arm7binarySize = 0x20; h.bannerOffset = 0x640; h.romSize = 0x640;
	h.arm9iromOffset = h.arm7iromOffset = 0x8000;
	std::string s((char *)&h, sizeof h); s.resize(0x400);
	Bytes p; p.u32(0xE3A0C301).u32(0xE58CC208).u32(0xEB000000).u32(0xE3A00000).fill(0xF0).u32(0x02000120).fill(0x1C).pattern(0x1C).u32(0xDEC00621).u32(0x2106C0DE); p.resize(0x200); s += p;
	s.resize(0x640); return s + banner(version);
}
void seeds(const Add &add) {
	const auto file = [&](int kind, int second, const std::string &rest) { add(std::string{char(kind), char(second), 0, 0} + rest); };
	for (int second : {0, 1, 2, 3}) for (int version : {1, 3, 0x103}) file(0, second, game(second & 1 ? 2 : 0, version, second & 2 ? 4 : 0));
	file(0, 8, game(0, 1, 0) + "ICON" + banner(0x103)); file(0, 8, game(0, 1, 0) + "ICON" + banner(1)); file(0, 4, game(2, 1, 4) + "ICON" + Pictures::png(32, 32)); file(0, 4, game(0, 1, 0) + "ICON" + Pictures::png(16, 24));
	file(0, 4, game(0, 1, 0) + "ICON" + Pictures::png(1800, 1200));   // somebody's photo
	{ std::string full = game(0, 1, 0); for (size_t i = 0x640 + 0x240; i < full.size(); i += 2) full[i] = 'M'; file(0, 0, full); }   // a title to the last letter of its place
	file(0, 16, game(2, 0x103, 4) + "ICON" + banner(0x103));
	file(1, 0, "# a note\n  /games/A Game.nds  one two\r\nthree"); file(1, 0, "inner.nds first second"); file(1, 0, "loop.argv"); file(1, 0, std::string(3000, 'x') + ".nds"); file(1, 0, "\n\n\t \n#"); file(1, 4, std::string("inner.nds\0x", 11) + "ICON" + Pictures::png(32, 32));
	file(2, 0, std::string(0xB4, 'G')); file(3, 0, std::string(0x150, 'C')); file(4, 4, "ICON" + Pictures::png(32, 32));
}
static std::string named(int by, const char *ending) {   // the names a stranger gives: long, of any letters, with dots, without
	static const std::string names[] = {"A Game", std::string(250, 'W'), std::string(200, '%') + "s", "a.nds.b", "..x", "\xE3\x83\x9D\xE3\x82\xB1", " ", std::string(84, '\xE3') + ".nds"};
	return names[by & 7] + ending;
}
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	const int kind = data[0] % 5, second = data[1];
	std::string_view rest((const char *)data + 4, size - 4), icon;
	if (const size_t at = rest.rfind("ICON"); at != rest.npos) { icon = rest.substr(at + 4); rest = rest.substr(0, at); }
	static const char *const endings[] = {".nds", ".argv", ".gba", ".gbc", ""};
	const std::string name = named(second >> 5, endings[kind]);
	static bool made = false;
	if (!made) { made = true; Card::folder("sd:/_nds/TWiLightMenu/icons/x"); Card::folder("sd:/games/saves/x"); const std::string in = game(0, 1, 0); Card::put("inner.nds", in); }
	settings.saveLocation = second & 3;
	const std::string icons = "sd:/_nds/TWiLightMenu/icons/" + name, bin = icons + ".bin", pngs = icons + ".png", beside = "sd:/games/" + replaceAll(name, ".nds", ".bnr");
	if (kind != 4) Card::put(name, rest.data(), rest.size());
	const bool iconFits = name.size() < 251;
	if (second & 8 && iconFits) Card::put(bin, icon.data(), icon.size());
	if (second & 4 && iconFits) {
		Card::put(pngs, icon.data(), icon.size());
		if (data[3] == 'L') truncate(pngs.c_str(), icon.size() + (data[2] << 16));
	}
	if (second & 16 && iconFits) Card::put(beside, icon.data(), icon.size());
	const int slot = second & 1 ? 40 : 7;
	memset(&slots[slot], 0xEE, sizeof slots[slot]);   // the tile before it
	if (kind == 4) folderIcons.forget();
	getGameInfo(kind == 4, name.c_str(), slot == 40 ? -1 : slot, false, false);
	Card::must(gameTid[slot][4] == 0, "a game's four letters without an end");
	if (cachedTitle[slot]) { size_t n = 0; while (n < 128 && cachedTitle[slot][n]) ++n; Card::must(n < 128, "a title without an end"); NavGameTitle::firstLine(cachedTitle[slot]); NavGameTitle::body(cachedTitle[slot]); NavGameTitle::maker(cachedTitle[slot]); }
	for (int i = 0; i < 70 && bnriconisDSi[slot]; ++i) {
		playBannerSequence(slot);
		Card::must((unsigned)bnriconPalLine[slot] < 8 && (unsigned)bnriconframenumY[slot] < 8, "a picture of an icon that is none");
	}
	if (kind == 0) {
		if (FILE *f = fopen(name.c_str(), "rb")) { getSDKVersion(f); fclose(f); }
		checkDsiBinaries(name.c_str(), slot);
		checkRomAP(name.c_str(), slot, {});
	}
	if (kind == 1) for (const auto &w : argvWords(name.c_str())) Card::must(!w.empty() && w.size() <= 768, "a word");
	if (kind != 4) unlink(name.c_str());
	if (second & 8) unlink(bin.c_str());
	if (second & 4) unlink(pngs.c_str());
	if (second & 16) unlink(beside.c_str());
}
