// The other loader (hb), for homebrew started the old way: its whole main.cpp and what it hands over. First byte: which file the rest is.
// sources: hb/arm9/source/nds_loader_arm9.c hb/arm9/source/lzss.c tests/card-fuzz/cardio.cpp hb/arm9/libeasysave/source/ini/refresh.cpp hb/arm9/libeasysave/source/ini/fetch.cpp hb/arm9/libeasysave/source/ini/set.cpp
// include: tests/card-fuzz/shim/console hb/arm9/source hb/arm9/include hb/arm9/libeasysave/include hb/common/include $LIBNDS
// flags: -DWHOLE_NDS -Diprintf=printf -fno-sanitize=nonnull-attribute -Dchdir=cardFolder -Dgetcwd=cardWhere
// link: $CARDIO
#include "cardio.h"
#include <cstdarg>
#include <setjmp.h>
#include <sys/mman.h>
#include <unistd.h>
static std::string g_where; static jmp_buf g_out; static unsigned g_waits; static std::string g_said; static int g_end;
enum { STARTED = 1, TOLD, DARK };
extern "C" {
int cardFolder(const char *p) { g_where = p; return 0; }
char *cardWhere(char *to, size_t n) { if (g_where.size() + 1 > n) return nullptr; return strcpy(to, g_where.c_str()); }
}
#define main hbMain
#include "../../hb/arm9/source/main.cpp"
#undef main
#undef chdir
#undef getcwd
[[noreturn]] static void end(int how) { g_end = how; longjmp(g_out, 1); }
extern "C" {
bool __dsimode = true;
void swiWaitForVBlank(void) { if (++g_waits > 500) end(g_said.empty() ? DARK : TOLD); }
u32 keysDown(void) { return KEY_START; } void scanKeys(void) {}
bool fifoSendValue32(int, u32) { return true; } bool fifoCheckValue32(int) { return true; } u32 fifoGetValue32(int) { return 0; }
int nitroFSInit(const char *) { return 1; } bool fatMountSimple(const char *, const DISC_INTERFACE *) { return true; } const DISC_INTERFACE *get_io_dsisd(void) { return nullptr; }
int FAT_getAttr(const char *) { return 0; } int FAT_setAttr(const char *, uint8_t) { return 0; }
FirmPart *_FAT_partition_getPartitionFromPath(const char *) { return nullptr; } void _FAT_cache_invalidate(FirmCache *) {}
void nocashMessage(const char *) {} PrintConsole *consoleDemoInit(void) { g_said = "words"; CardIo::said.clear(); return nullptr; }
void resetARM7(u32) {} void swiSoftReset(void) { end(STARTED); }
void irqDisable(u32) {}
}
enum { Program, Ini, Disk, Notes, Args, Back, Nothing, Settings, Kinds };   // Settings: the emulator's, so many times 64 bytes
const unsigned headerBytes = 1 + 0x40;
static Card::Bytes program() { Card::Bytes b; b.text("HOMEBREW").u32(0).text("####"); b.fill(0x20 - b.size()); b.u32(0x200).u32(0x02000800).u32(0x02000000).u32(0x800).u32(0xA00).u32(0x037F8000).u32(0x037F8000).u32(0x200); b.fill(0x200 - b.size()).pattern(0xC00); return b; }
static Card::Bytes both() {   // one with a half for the DSi
	Card::Bytes b = program(); b[0x12] = 2;
	const u32 at[] = {0xE00, 0, 0x02400000, 0x100, 0xF00, 0, 0x02E80000, 0x100}; memcpy(&b[0x1C0], at, sizeof at);
	b.fill(0x1000 - b.size()); return b;
}
static Card::Bytes with(int kind, const std::string &s) { Card::Bytes b; b.u8(kind); b += s; return b; }
static const char Start[] = "[NDS-BOOTSTRAP]\nNDS_PATH = sd:/apps/tool.nds\nHOMEBREW_ARG = sd:/a.txt\nLANGUAGE = 1\n";
void seeds(const Add &add) {
	Card::fields = 1;   // (the program's own header)
	add(with(Program, program())); add(with(Program, both())); add(with(Ini, Start));
	const auto disk = [&](const char *ext, const std::string &what) { Card::Bytes b; b.u8(Disk).u8(strlen(ext)); b += ext; b += what; add(b); };
	Card::Bytes lz; lz.u32(0x10 | 0x40 << 8); for (int i = 0; i < 8; ++i) lz.u8(0).fill(8);
	for (const char *e : {".gen", ".md", ".smc", ".sfc", ".sms", ".gg", ".pce", ".lz77.gen", ".lz77.smc", ".img"}) { disk(e, lz); disk(e, "x"); disk(e, "\x10\xFF\xFF\xFF" + std::string(3000, 'z')); }
	add(with(Notes, std::string("\0\0\0\0AB/?\x12\x34", 10))); add(with(Notes, "x"));
	add(with(Args, "# words\ntool.nds one two\n")); add(with(Args, "")); add(with(Args, std::string(3000, 'a') + ".nds\n")); add(with(Args, "/")); add(with(Args, "nothere.nds"));
	for (int n = 0; n < 8; ++n) add(Card::Bytes().u8(Nothing).u8(n));
	for (u32 n : {0u, 1u, 0x1FFu, 0x200u, 0x201u, 0xFFFFu}) add(Card::Bytes().u8(Settings).u16(n));
	for (const char *p : {"", "a", "sd:", "sd:/", "sd:/apps", "sd:/apps/not.nds"}) add(with(Ini, std::string("[NDS-BOOTSTRAP]\nNDS_PATH = ") + p + "\n"));
	for (int n : {200, 250, 600, 3500}) add(with(Ini, "[NDS-BOOTSTRAP]\nNDS_PATH = sd:/apps/" + std::string(n, 'n') + ".nds\nHOMEBREW_ARG = " + std::string(n, 'a') + "\n"));
	add(with(Ini, std::string(Start) + "LOGGING = 1\nDEBUG = 1\n"));
	for (int at : {0x20, 0x28, 0x2C, 0x30, 0x38, 0x3C}) for (u32 v : {0u, 0x10000u, 0x01000000u, 0x02FF0000u, 0x04000000u, 0x7FFFFFFFu, 0xFFFFFFF0u}) { Card::Bytes p = program(); memcpy(&p[at], &v, 4); add(with(Program, p)); }
	for (int at : {0x1C0, 0x1C8, 0x1CC, 0x1D0, 0x1D8, 0x1DC}) for (u32 v : {0u, 0x10000u, 0x01000000u, 0x02FF0000u, 0x04000000u, 0x7FFFFFFFu, 0xFFFFFFF0u}) { Card::Bytes p = both(); memcpy(&p[at], &v, 4); add(with(Program, p)); }
}
void one(const uint8_t *data, size_t size) {
	if (!size) return;
	static bool there;
	if (!there) for (const auto &m : {std::pair<uintptr_t, uintptr_t>{0x02000000, 0x03000000}, {0x04000000, 0x04200000}, {0x06000000, 0x06900000}, {0x0C400000, 0x0D000000}})
		if (mmap((void *)m.first, m.second - m.first, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE | MAP_NORESERVE, -1, 0) != (void *)m.first) { perror("memory"); _exit(3); }
	there = true;
	const int kind = data[0] % Kinds; const std::string mine((const char *)data + 1, size - 1);
	Card::counting(false);
	Card::put("nitro:/load.bin", std::string(0x10000, 0)); Card::put("nitro:/loadInject.bin", std::string(0x8000, 0));
	std::string ini = Start;
	Card::put("fat:/apps/tool.nds", kind == Program ? mine : std::string(program()));
	if (kind == Ini) ini = mine;
	if (kind == Disk && mine.size() > 1) {
		const size_t n = std::min<size_t>((u8)mine[0] % 16, mine.size() - 1); std::string e = mine.substr(1, n); for (char &c : e) if (!isalnum((u8)c)) c = '.';
		Card::put("fat:/games/one" + e, mine.substr(1 + n)); ini += "RAM_DRIVE_PATH = sd:/games/one" + e + "\n";
	}
	if (kind == Args) { Card::put("fat:/apps/start.argv", mine); ini = "[NDS-BOOTSTRAP]\nNDS_PATH = sd:/apps/start.argv\n"; }
	Card::put("fat:/_nds/nds-bootstrap.ini", ini);
	const char *const Files[] = {"fat:/apps/tool.nds", "fat:/_nds/nds-bootstrap/srBackendId.bin", "fat:/_nds/nds-bootstrap/softResetParams.bin", "fat:/snemul.cfg"};
	Card::put(Files[1], std::string(8, 1)); Card::put(Files[3], kind == Settings && mine.size() > 1 ? std::string(((u8)mine[0] | (u8)mine[1] << 8) * 64, 'c') : std::string("cfg"));
	if (kind == Notes) Card::put(Files[2], mine); else ::unlink(Files[2]);
	if (kind == Nothing) for (int i = 0; i < 4; ++i) if (mine.size() && (mine[0] & 3) == i) { ::unlink(Files[i]); if (mine[0] & 4) mkdir(Files[i], 0777); }
	g_where = "fat:/"; g_waits = 0; g_said.clear(); debug = false; ramDiskSize = 0;
	CardIo::start(); Card::counting(true);
	static char own[] = "sd:/_nds/hb.nds"; char *args[] = {own, nullptr};
	if (setjmp(g_out) == 0) hbMain(1, args);
	CardIo::on = false; Card::counting(false);
	if (kind == Nothing && mine.size() && (mine[0] & 4)) ::rmdir(Files[mine[0] & 3]);
	Card::must(g_end != DARK, "the screen stays dark: nothing says what is wrong");
	if (kind == Nothing && mine.size() && !(mine[0] & 3)) Card::must(CardIo::said == "The program's file can't\nbe read.\n", "other words for a program that can not be read");
	if (g_end == STARTED) Card::must(*(u32 *)((u8 *)0x06860000 + 56) <= 0x8000, "minutes go by before the program starts");
	if (kind == Settings) Card::must(g_end == STARTED, "a program does not start because of an emulator's settings");
	if (g_end != STARTED || kind != Program) return;
	u32 h[16]; Card::must(mine.size() >= sizeof h, "a file without a whole header is started"); memcpy(h, mine.data(), sizeof h);
	for (int i : {0x20 / 4, 0x30 / 4}) Card::must(h[i] <= mine.size() && h[i + 3] <= mine.size() - h[i], "a program that is not in the file is started");
	u32 d[8]; if (mine.size() >= 0x1E0 && mine[0x12] & 2) {
		memcpy(d, &mine[0x1C0], sizeof d);
		for (int i : {0, 4}) Card::must(!d[i + 3] || (d[i] <= mine.size() && d[i + 3] <= mine.size() - d[i]), "a DSi half that is not in the file is started");
		for (int i : {0, 4}) Card::must(!d[i + 3] || (d[i + 2] >= 0x02000000 && d[i + 2] < 0x03810000 && d[i + 3] <= 0x03810000 - d[i + 2]), "a DSi half would be loaded where no memory is");
	}
	for (int i : {0x20 / 4, 0x30 / 4}) Card::must(!h[i + 3] || (h[i + 2] >= 0x02000000 && h[i + 2] < 0x03810000), "a program would be loaded where no memory is");
}
