// The player's own patch for a game (nds-bootstrap/apFix/NAME.ips): the loader looks at it (pck_load.cpp), the start's second half
// writes with it (bootloaderi, ips.c; in DS mode bootloader's). What the first lets through must not leave the game with the second.
// Its stack there is some 1000 bytes in DS mode: no list in it may be as long as the patch says (-Werror=vla).
// sources: retail/arm9/source/pck_load.cpp retail/bootloaderi/source/arm7/ips.c tests/card-fuzz/ips_ds.c tests/card-fuzz/cardio.cpp
// include: tests/card-fuzz/shim/console retail/arm9/source retail/arm9/include retail/common/include retail/common/include_fat $LIBNDS
// flags: -fno-sanitize=pointer-overflow,shift-base -DWHOLE_NDS -Wno-pointer-arith -Werror=vla
// link: $CARDIO
#include "cardio.h"
#include <sys/mman.h>
#include <algorithm>
#include <map>
#include <nds.h>
#include "configuration.h"
#include "nds_header.h"
#include "locations.h"
extern "C" { off_t offsetOfOpenedNitroFile; bool romFSInit(const char *) { return false; } }
off_t getFileSize(FILE *f) { fseek(f, 0, SEEK_END); return ftell(f); }
off_t getFileSize(const char *path) { FILE *f = fopen(path, "rb"); const off_t n = f ? getFileSize(f) : 0; if (f) fclose(f); return n; }
extern void loadApFix(configuration *, const char *, const char *, const u16);
extern "C" {
u8 gameOnFlashcard, consoleModel, _io_dldi_size; bool dsiModeConfirmed, sharedWramEnabled, overlaysInRam; u32 romMapLines; u32 romMap[5][3];
bool scfgBios9i(void) { return false; }
bool romLocationAdjust(const tNDSHeader *, const bool, const bool, u32 *, const u16) { return false; }
bool applyIpsPatch(const tNDSHeader *, u8 *, const bool, const bool, const bool, const bool, const u32);
bool ipsHasOverlayPatch(const tNDSHeader *, u8 *);
bool applyIpsPatchDS(const tNDSHeader *, u8 *, bool, bool, const bool); bool ipsHasOverlayPatchDS(const tNDSHeader *, u8 *);
u32 apFixOverlaysCluster, romLocation; bool extendedMemory, dsDebugRam;
}
enum { Arm9 = 0x4000, Arm9Bytes = 0x3000, Arm7 = 0x20000, Arm7Bytes = 0x800 };
const unsigned headerBytes = 16;
static Card::Bytes rec(u32 at, const std::string &what) { Card::Bytes b; b.u8(at >> 16).u8(at >> 8).u8(at).u8(what.size() >> 8).u8(what.size()); b += what; return b; }
static Card::Bytes run(u32 at, u16 n, u8 v) { Card::Bytes b; b.u8(at >> 16).u8(at >> 8).u8(at).u16(0).u8(n >> 8).u8(n).u8(v); return b; }
void seeds(const Add &add) {
	const std::string P = "PATCH", E = "EOF";
	add(P + rec(0x4010, "abcd") + run(0x5000, 40, 7) + rec(0x20010, "seven") + E);
	add(P + rec(0x15E, "xy") + rec(0x4010, "abcd") + rec(0x8000, "overlay") + E);
	add(P + rec(0x9000, "unpacked program") + E + "\xA9");
	add(P + rec(0x207FE, "behind the second program") + E);
	add(P + rec(0x6FFF, "over the end") + E);
	add(P + rec(0x4010, "a") + rec(0x7F0000, "b") + E);
	add(P + run(0xFFFFFF, 0xFFFF, 1) + E + "\xA9");
	add(P + run(0x4010, 0, 1) + rec(0x4020, "abcd") + E);
	add(P + run(0x4010, 0x2F00, 1) + run(0x7010, 0x9001, 2) + run(0x20001, 0x7FF, 3) + E);
	add(P + rec(0x4010, "no end"));
	add(P + E);
	add("PATCH");
	add("<html>not a patch at all</html>");
	add(std::string(5000, 'P'));
}
static std::map<u32, u8> g_file;   // what is written to the overlays' own file, by place
extern "C" void getFileFromCluster(void *, u32) {}
extern "C" u32 fileWrite(const char *from, void *, u32 at, u32 bytes) { for (u32 i = 0; i < bytes; ++i) g_file[at + i] = from[i]; return bytes; }
void one(const uint8_t *data, size_t size) {
	static u8 *const memory = (u8 *)mmap((void *)0x02000000, 0x337000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
	static u8 *const nothing = (u8 *)mmap((void *)0x00010000, 0x1100000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
	Card::must(memory == (u8 *)0x02000000 && nothing == (u8 *)0x00010000, "the console's memory can not be had here");
	std::vector<u8> seven(Arm7Bytes);
	alignas(8) static u8 head[0x400]; tNDSHeader *const h = (tNDSHeader *)head;
	h->arm9romOffset = Arm9; h->arm9destination = (decltype(h->arm9destination))0x02000000; h->arm9binarySize = Arm9Bytes;
	h->arm7romOffset = Arm7; h->arm7destination = (decltype(h->arm7destination))0x03800000; h->arm7binarySize = Arm7Bytes;
	Card::put("sd:/roms/G.nds", head, sizeof head);
	Card::put("sd:/_nds/nds-bootstrap/apFix/G.nds.ips", data, size);
	static char path[0x1000]; path[0] = 0;
	configuration conf = {}; conf.apPatchPath = path; conf.ndsPath = (char *)"sd:/roms/G.nds";
	CardIo::start(); loadApFix(&conf, "sd:/loader.nds", "ZZZE", 0x1234); CardIo::on = false;
	if (std::string((const char *)data, size) == "PATCH" + rec(0x4010, "abcd") + run(0x5000, 40, 7) + rec(0x20010, "seven") + "EOF") Card::must(conf.apPatchSize, "a good patch is not taken");
	if (!conf.apPatchSize || conf.apPatchSize > 0x1000) return;
	h->arm7destination = (decltype(h->arm7destination))seven.data();
	std::vector<u8> ips(data, data + size);
	const bool nine = ips.back() == 0xA9;
	if (!nine) ipsHasOverlayPatch(h, ips.data());
	// (the first processor's own ROM and nothing lie at the lowest addresses: there is no such memory here)
	for (size_t i = 5; !nine && i + 5 <= size; ) {
		const u32 at = data[i] << 16 | data[i + 1] << 8 | data[i + 2], n = data[i + 3] << 8 | data[i + 4];
		if (at >= Arm9 && at < Arm7 + Arm7Bytes) break;
		if (at < 0x10000) return;
		i += 5 + (n ? n : 3);
	}
	memset(memory, 0, Arm9Bytes); applyIpsPatch(h, ips.data(), nine, false, false, false, 0x4000);
	const std::vector<u8> first(memory, memory + Arm9Bytes), second(seven);
	memset(memory, 0, Arm9Bytes); std::fill(seven.begin(), seven.end(), 0); g_file.clear();
	if (!nine) ipsHasOverlayPatchDS(h, ips.data());
	applyIpsPatchDS(h, ips.data(), nine, false, false);
	bool only = !nine;   // nothing but changes inside the two programs and the overlays: then both copies do the same, and as the patch says
	std::vector<u8> as9(Arm9Bytes), as7(Arm7Bytes); std::map<u32, u8> file; bool overlay = false;
	for (size_t i = 5; only && i + 5 <= size && (i == 5 || memcmp(&data[i], "EOF", 3)); ) {   // (the loader looks for the end only after a change)
		const u32 at = data[i] << 16 | data[i + 1] << 8 | data[i + 2]; u32 n = data[i + 3] << 8 | data[i + 4]; const bool fill = !n; i += 5;
		if (fill) { n = data[i] << 8 | data[i + 1]; i += 2; }
		overlay = overlay || (at >= Arm9 + Arm9Bytes && at < Arm7);   // (there the DSi's copy ends, unless they are in memory)
		for (u32 k = 0; only && k < n; ++k) {
			const u32 to = at + k; const u8 v = data[fill ? i : i + k];
			if (at >= Arm9 && to < Arm9 + Arm9Bytes) as9[to - Arm9] = v; else if (at >= Arm7 && to < Arm7 + Arm7Bytes) as7[to - Arm7] = v;
			else if (at >= Arm9 + Arm9Bytes && to < Arm7) file[to] = v; else only = false;
		}
		i += fill ? 1 : n;
	}
	if (!only) return;
	Card::must(std::equal(as9.begin(), as9.end(), memory) && as7 == seven, "in DS mode a patch does not change what it says");
	Card::must(g_file == file, "in DS mode a patch for the overlays does not change what it says");
	if (!overlay) Card::must(first == as9 && second == as7, "a patch does not change what it says");
}
