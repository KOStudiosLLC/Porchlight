#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <algorithm>
#include <dirent.h>
#include <setjmp.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include "whole.h"
#include <nds/disc_io.h>
#include <fat.h>
#include "firm.h"
#include "igm_text.h"
#include <nds/arm9/dldi.h>
#include "dsi.h"

Whole whole;
bool wholeLocked, wholeAnswer = true;
std::string wholeTable;
std::map<u32, u32> wholeList;
u32 wholeCluster = 1u << 30, wholeKeys = KEY_START | KEY_A;
std::string theGame;
static jmp_buf g_out;
static bool g_running;
static unsigned g_waits;

// ---- the console's memory ----
enum { ProgramStart = 0x02280000, ProgramEnd = 0x02337000 };
static const struct { uintptr_t from, to; } g_places[] = {
	{0x02000000, 0x03000000}, {0x03000000, 0x04000000}, {0x04000000, 0x04200000}, {0x05000000, 0x05001000}, {0x06000000, 0x06900000}, {0x07000000, 0x07001000}};
bool placeIsGood(const void *p, size_t bytes) {
	const uintptr_t at = uintptr_t(p);
	if (at >= 0x08000000) return true;             // this machine's own memory: the address checks look after it
	if (!bytes) return true;
	if (at < ProgramEnd && at + bytes > ProgramStart) return false;
	for (const auto &m : g_places) if (at >= m.from && at + bytes <= m.to && at + bytes > at) return true;
	return false;
}
void memoryThere() {
	static bool done;
	if (done) return;
	done = true;
	for (const auto &m : g_places)
		if (mmap((void *)m.from, m.to - m.from, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE | MAP_NORESERVE, -1, 0) != (void *)m.from) { perror("memory"); _exit(3); }
	mprotect((void *)ProgramStart, ProgramEnd - ProgramStart, PROT_NONE);
}

// ---- what stands in for the console ----
[[noreturn]] static void end(End how) { whole.end = how; g_running = false; longjmp(g_out, 1); }
extern "C" {
bool __dsimode = true;
void swiWaitForVBlank(void) { if (g_running && ++g_waits > 5000) end(STOPPED); }
u32 keysDown(void) { return wholeKeys; }
u32 keysHeld(void) { return 0; }
void scanKeys(void) {}
bool fifoSendValue32(int channel, u32 value) {
	if (g_running && channel == FIFO_USER_07) { for (const u16 *c = (u16 *)0x02000838; *c && whole.words.size() < 0x80; ++c) whole.words += char(*c); end(MENU); }
	return true;
}
bool fifoCheckValue32(int) { return true; }
u32 fifoGetValue32(int) { return 0; }
bool fifoSetValue32Handler(int, FifoValue32HandlerFunc, void *) { return true; }
void waitSceneStart(void) {} void waitSceneGame(FILE *, const char *, bool, bool) {} void waitSceneFiles(void) {} void waitSceneIcon(const void *, const void *) {}
void waitSceneHomebrew(u32) {} bool waitScenePaper(const char *, u16 *) { return false; } u32 waitSceneFile(void) { return 0; } u32 waitSceneWanted(void) { return 0; }
void waitSceneAsks(bool) {} void waitSceneHandOver(bool) {} bool waitSceneBlack(void) { return true; } void waitSceneStop(void) {}
int nitroFSInit(const char *) { return 1; }
int romFSInit(const char *) { return access("rom:/", F_OK) == 0; }
off_t offsetOfOpenedNitroFile;
bool fatMountSimple(const char *, const DISC_INTERFACE *) { return true; }
int FAT_getAttr(const char *path) { struct stat st; return stat(path, &st) ? -1 : (S_ISDIR(st.st_mode) ? ATTR_DIRECTORY : ATTR_ARCHIVE) | (st.st_mode & 0200 ? 0 : ATTR_READONLY); }
int FAT_setAttr(const char *path, uint8_t attr) { return chmod(path, attr & ATTR_READONLY ? 0444 : 0644); }
extern const DISC_INTERFACE __my_io_dsisd;
FirmPart *_FAT_partition_getPartitionFromPath(const char *) {
	static FirmPart part;
	part.disc = &__my_io_dsisd;	// (the loader asks the card itself whether it still answers)
	part.bytesPerSector = 512; part.bytesPerCluster = wholeCluster; part.sectorsPerCluster = wholeCluster / 512; part.lastCluster = 0xFFFFFFEF;
	return &part;
}
u32 _FAT_fat_nextCluster(FirmPart *, u32 cluster) { const auto next = wholeList.find(cluster); return next == wholeList.end() ? 0xFFFFFFFF : next->second; }
void _FAT_cache_invalidate(FirmCache *) {}
void _FAT_partition_createFSinfo(FirmPart *) {} void _FAT_partition_writeFSinfo(FirmPart *) {}
void DC_FlushRange(const void *, u32) {} void DC_FlushAll(void) {} void DC_InvalidateRange(const void *, u32) {}
void nocashMessage(const char *) {}
PrintConsole *consoleDemoInit(void) { return nullptr; } void consoleClear(void) { CardIo::said.clear(); }
void powerOn(int) {} void powerOff(int) {} bool setCpuClock(bool) { return true; }
void readFirmware(u32, void *to, u32 bytes) { memset(to, 0, bytes); }
void enableSlot1(void) {} void disableSlot1(void) {} void cardReset(void) {} u32 cardReadID(u32) { return 0; }
void cardParamCommand(u8, u32, u32, u32 *to, u32 bytes) { memset(to, 0, bytes); }
uint16 swiCRC16(uint16 crc, void *data, uint32 bytes) {
	for (const u8 *p = (const u8 *)data; bytes--; ++p) { crc ^= *p; for (int i = 0; i < 8; ++i) crc = crc >> 1 ^ (crc & 1 ? 0xA001 : 0); }
	return crc;
}
static const DLDI_INTERFACE g_dldi = {};
const DLDI_INTERFACE *io_dldi_data = &g_dldi;
const DISC_INTERFACE *dldiGetInternal(void) { return nullptr; }
static bool sectorRead(sec_t at, sec_t n, void *to) {
	memset(to, 0, n * 512);
	if (wholeTable.size() != 512) memcpy((char *)to + 0x52, "FAT32", 5);
	else if (!at) memcpy(to, wholeTable.data(), 512);
	else if (!(at & 0xFF) && (u8)wholeTable[0] >> (at >> 8 & 7) & 1) memcpy((char *)to + 0x52, "FAT32", 5);
	return true;
}
extern const DISC_INTERFACE io_dsi_nand = {}, __my_io_dsisd = {0, 0, nullptr, nullptr, sectorRead, nullptr, nullptr, nullptr};
void _M3_changeMode(u32) {} void _G6_SelectOperation(u16) {} void _SC_changeMode(u8) {}
extern const uint8_t DSi_KEY_MAGIC[16] = {};
void dsi_set_key(dsi_context *, const unsigned char *) {} void dsi_set_ctr(dsi_context *, const unsigned char *) {}
void dsi_crypt_ctr_block(dsi_context *, const unsigned char *, unsigned char *out) { memset(out, 0, 16); }
bool brewPage(int) { return wholeAnswer; }
int slot1Take(bool, const char *) { return 1; }
int runNds(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g, u32 h, u32 i, u32 j, u32 k, u32 l, u32 m, u32 n, u32 o, u32 p, u32 q, u32 r, configuration *conf) {
	CardIo::on = false; Card::counting(false);
	whole.to = {a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r};
	whole.conf = *conf;
	static std::string menu; menu.assign(sizeof(IgmText), 0);   // the in-game menu's words lie there by now (static: the way out is a jump, which gives nothing back)
	FILE *page = fopen("sd:/_nds/pagefile.sys", "rb");
	menu.resize(page ? fread(&menu[0], 1, menu.size(), page) : 0);
	if (page) fclose(page);
	whole.shot = menu.size() == sizeof(IgmText) ? ((const IgmText *)menu.data())->currentScreenshot : -1;
	end(STARTED);
}
}
#include "text.h"
IgmFont extendedFont;
void setIgmString(const char *src, unsigned char *dst) { while ((*dst++ = *src++)) {} }
#define main loaderMain
#include "main.cpp"
#undef main

// ---- the program's own files: as good as any for what the loader does with them ----
void ownFileThere(const char *path) {
	struct stat st;
	const char *end = strrchr(path, '.');
	if (!end || stat(path, &st) == 0) return;
	Card::Bytes b;
	if (!strcmp(end, ".lz77")) { b.u32(0x10 | 0x400 << 8); for (int i = 0; i < 0x80; ++i) b.u8(0).fill(8); }   // 0x400 bytes, none of them packed
	else if (!strcmp(end, ".pck")) b.text(".PCK").fill(0x200);
	else if (!strcmp(end, ".bin")) b.fill(0x4000);
	else if (!strcmp(end, ".lut")) b.fill(0x10000);
	else return;
	const bool was = CardIo::on; CardIo::on = false; Card::put(path, b); CardIo::on = was;
}

// ---- the card ----
static const char *const OwnFiles[] = {   // the loader makes, changes and removes these
	"sd:/_nds/nds-bootstrap/", "sd:/NDSBTSRP.LOG", "sd:/_nds/pagefile.sys", "sd:/_nds/TWiLightMenu/gamesettings/", "sd:/_nds/TWiLightMenu/extras/"};
struct Was { std::string bytes; bool folder; };
static std::map<std::string, Was> g_was;
static void look(const std::string &at, std::map<std::string, Was> &into) {
	DIR *d = opendir(at.c_str());
	if (!d) return;
	std::vector<std::string> names;
	while (const dirent *e = readdir(d)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) names.push_back(e->d_name);
	closedir(d);
	for (const std::string &name : names) {
		const std::string path = at + name;
		bool own = false;
		for (const char *o : OwnFiles) own = own || path + "/" == o || path.compare(0, strlen(o), o) == 0;
		if (own) continue;
		struct stat st;
		if (stat(path.c_str(), &st)) continue;
		if (S_ISDIR(st.st_mode)) { into[path] = {"", true}; look(path + "/", into); }
		else into[path] = {Card::slurp(path), false};
	}
}
void remember() { g_was.clear(); look("sd:/", g_was); }
bool sameCard() {
	std::map<std::string, Was> now;
	look("sd:/", now);
	bool same = true;
	for (const auto &w : g_was) {
		const auto n = now.find(w.first);
		if (n == now.end()) { fprintf(stderr, "gone: %s\n", w.first.c_str()); same = false; }
		else if (n->second.bytes != w.second.bytes || n->second.folder != w.second.folder) { fprintf(stderr, "changed: %s (%zu bytes, was %zu)\n", w.first.c_str(), n->second.bytes.size(), w.second.bytes.size()); same = false; }
	}
	return same;
}
std::string goodGame(unsigned unitCode) {
	Card::Bytes b;
	b.text("TESTGAME").fill(4).text("ZZZE").text("01").u8(unitCode).u8(0).u8(0).fill(7).u8(0).u8(0).u8(0).u8(0);
	b.u32(0x4000).u32(0x02000800).u32(0x02000000).u32(0x1000);   // the ARM9's program
	b.u32(0x5000).u32(0x02380000).u32(0x02380000).u32(0x800);    // the ARM7's
	b.u32(0x5800).u32(9).u32(0x5810).u32(8);                     // names and places of its files
	b.fill(16);                                                  // overlays
	b.u32(0x00586000).u32(0x001808F8).u32(0x5A00).u16(0).u16(0x051E);
	b.u32(0).u32(0).u32(0).u32(0);
	b.u32(0x6400).u32(0x4000);
	b.fill(0x4000 - b.size());
	b.pattern(0x1000 + 0x800);
	b.u32(8).u16(0).u16(1).u8(0).fill(7);
	b.u32(0x5900).u32(0x5910);
	b.fill(0x5A00 - b.size());
	b.u16(1).fill(0x840 - 2);
	b.fill(0x6400 - b.size());
	if (!unitCode) return b;
	const auto put = [&](size_t at, uint32_t v) { memcpy(&b[at], &v, 4); };       // the DSi's half
	put(0x1A0, 0x00403000); put(0x1C0, 0x7000); put(0x1C8, 0x02400000); put(0x1CC, 0x800); put(0x1D0, 0x7800); put(0x1D4, 0x02FE71B0);
	put(0x1D8, 0x02E80000); put(0x1DC, 0x800); put(0x210, 0x8000); put(0x220, 0x7000); put(0x224, 0x800); put(0x228, 0x7800); put(0x22C, 0x800);
	b[0x1C] = 3;
	b.fill(0x7000 - b.size()).pattern(0x1000);
	return b;
}
void wholeCard() {
	Card::counting(false);
	static bool made;
	theGame = goodGame();
	Card::put("sd:/roms/nds/Game.nds", theGame);
	Card::Bytes save; save.text("SAVE").pattern(0x2000 - 4);
	Card::put("sd:/roms/nds/saves/Game.sav", save);
	Card::put("sd:/_nds/nds-bootstrap.ini", std::string("[NDS-BOOTSTRAP]\nNDS_PATH = sd:/roms/nds/Game.nds\nSAV_PATH = sd:/roms/nds/saves/Game.sav\nQUIT_PATH = sd:/_nds/TWiLightMenu/dsimenu.srldr\nMANUAL_PATH = sd:/_nds/igm.txt\n"
		"LANGUAGE = -1\nREGION = -2\nDSI_MODE = 0\nBOOST_CPU = 0\nBOOST_VRAM = 0\nCARD_READ_DMA = 1\nASYNC_CARD_READ = 0\n"));
	if (!made) {
		made = true;
		Card::put("sd:/_nds/nds-bootstrap-nightly.nds", std::string("the loader"));
		Card::put("sd:/_nds/TWiLightMenu/dsimenu.srldr", std::string("the menu"));
		Card::put("sd:/roms/nds/saves/Other.sav", std::string(0x200, 'o'));
		Card::put("sd:/photos/picture.jpg", std::string("a picture of the player's"));
		Card::folder("sd:/_nds/nds-bootstrap/x");
		Card::put("nand:/shared1/TWLCFG0.dat", std::string(0x4000, 0));
		Card::put("nand:/sys/HWINFO_N.dat", std::string(0x4000, 0));
	}
	if (access(TheMenu, F_OK)) Card::put(TheMenu, std::string("the menu"));   // (a test may have taken it away)
	remember();
}
End wholeStart(const char *ini) {
	memoryThere();
	memset((void *)0x02000000, 0, 0x2000);
	memset((void *)0x02FF0000, 0, 0x10000);
	*(u16 *)0x02FFFC30 = 1;                            // nothing in the lower slot of a DS
	*(u8 *)0x02FFFDF4 = 1; *(u32 *)0x02FFFDF0 = wholeLocked ? 0 : 0x93FFFB06; memset((void *)0x026B0000, 0, 0x10); *(vu32 *)0x04004008 = 0x8307F100;
	whole = Whole();
	g_waits = 0;
	for (std::string *name : {&wideCheatFilePath, &cheatFilePath, &ramDumpPath, &srParamsFilePath, &screenshotPath, &apFixOverlaysPath, &musicsFilePath, &pageFilePath, &sharedFontPath}) name->clear();   // each start on the console is a new program
	patchOffsetCacheFilePath[0] = 0; debug = sdFound = bootstrapOnFlashcard = colorTable = invertedColors = noWhiteFade = false;
	static char own[] = "sd:/_nds/nds-bootstrap-nightly.nds";
	char name[256]; snprintf(name, sizeof name, "%s", ini ? ini : "");
	char *args[] = {own, name};
	CardIo::on = true; g_running = true; Card::counting(true);
	if (setjmp(g_out) == 0) { loaderMain(ini ? 2 : 1, args); whole.end = STOPPED; }
	CardIo::on = false; g_running = false; Card::counting(false);
	return whole.end;
}
