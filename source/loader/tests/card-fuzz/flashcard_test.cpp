// The list of a file's places as a game on a flashcard has it (my_fat.thumb.c): a save longer than its file does not go on into the next file.
// The bytes: how long the save is taken to be, in sectors past its end, then its places on the card, one byte each.
// sources:
// include: retail/cardenginei/arm9/include_ext tests/card-fuzz/shim/console retail/common/include retail/cardenginei/arm9_dldi/source_ext $LIBNDS
// flags: -DDLDI -D_NO_SDMMC -DNO_CARDID -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -fpermissive -fno-sanitize=alignment
// planted: retail/cardenginei/arm9_dldi/source_ext/my_fat.thumb.c | save-longer-than-its-file |  && fatCache < end) | )
// planted: retail/cardenginei/arm9_dldi/source_ext/my_fat.thumb.c | save-longer-than-its-file | if (fatCache + clusterIndex >= end) return CLUSTER_EOF; | 
#include "card.h"
#include <algorithm>
#include <map>
#include <array>
#include <nds/ndstypes.h>
#define CARD_H
#define BYTES_PER_SECTOR 512
typedef std::array<uint8_t, 512> Sector;
static std::map<u32, Sector> card; static u32 g_wrong, g_strange; static bool g_mine(u32 sector), g_data(u32 sector);
static bool CARD_StartUp() { return true; }
static bool CARD_ReadSectors(u32 at, int n, void *to) { for (int i = 0; i < n; i++) { if (g_data(at + i) && !g_mine(at + i)) g_strange++; Sector s = {}; auto f = card.find(at + i); if (f != card.end()) s = f->second; memcpy((char *)to + i * 512, s.data(), 512); } return true; }
static bool CARD_ReadSector(u32 at, void *to, u32 = 0, u32 = 0) { return CARD_ReadSectors(at, 1, to); }
static bool CARD_WriteSectors(u32 at, int n, const void *from) { for (int i = 0; i < n; i++) { if (!g_mine(at + i)) g_wrong++; memcpy(card[at + i].data(), (const char *)from + i * 512, 512); } return true; }
static bool CARD_WriteSector(u32 at, const void *from) { return CARD_WriteSectors(at, 1, from); }
#include "tonccpy.h"
#define __PACKED __attribute__((packed))
extern "C" {
#include "my_fat.thumb.c"
}
const unsigned headerBytes = 4;
static std::vector<u32> g_list;      // the clusters that are the save's
static bool g_mine(u32 sector) { for (u32 c : g_list) { const u32 at = FAT_ClustToSect(c); if (sector >= at && sector < at + (u32)discSecPerClus) return true; } return false; }
static bool g_data(u32 sector) { return discSecPerClus && sector >= (u32)FAT_ClustToSect(2); }
void seeds(const Add &add) {
	add(Card::Bytes().u8(3).u8(10).u8(11)); add(Card::Bytes().u8(3).u8(10)); add(Card::Bytes().u8(9).u8(10).u8(20).u8(21).u8(15)); add(Card::Bytes().u8(255).u8(30).u8(29).u8(28));
}
void one(const uint8_t *data, size_t size) {
	g_list.clear(); card.clear(); g_wrong = 0; discSecPerClus = 0;
	for (size_t i = 1; i < size && g_list.size() < 100; i++) if (data[i] >= 2 && data[i] < 250 && std::find(g_list.begin(), g_list.end(), data[i]) == g_list.end()) g_list.push_back(data[i]);
	if (g_list.empty()) return;
	BOOT_SEC b = {}; b.bpb.bytesPerSector = 512; b.bpb.sectorsPerCluster = 2; b.bpb.reservedSectors = 32; b.bpb.numFATs = 2; b.bpb.numSectors = 200000; b.extBlock.fat32.sectorsPerFAT32 = 1024; b.extBlock.fat32.rootClus = 2; memcpy(b.extBlock.fat32.fileSysType, "FAT32   ", 8);
	memcpy(b.jmpBoot, "\xEB\x58\x90", 3);
	Sector s; memcpy(s.data(), &b, 512); card[0] = s;
	Card::must(FAT_InitFiles(true), "the card does not start");
	const u32 own = g_list.size() * discBytePerClus, all = own + (size ? data[0] % 32 + 1 : 1) * 512;
	static char from[0x20000], to[0x20000]; memset(from, 0x5A, sizeof from);
	for (int packed = 0; packed < 2; packed++) {
		// As the boot code leaves them: the save's list, and right behind it the next file's, whose place is right behind the save's
		std::vector<u32> list;
		if (packed) for (u32 c : g_list) { if (list.size() && list[list.size() - 2] + list.back() == c) list.back()++; else { list.push_back(c); list.push_back(1); } }
		else list = g_list;
		const u32 bytes = list.size() * 4;
		for (int i = 0; i < 40; i++) { list.push_back(g_list.back() + 1 + i); if (packed) list.push_back(1); }
		aFile save = {}; getFileFromCluster(&save, g_list[0]); save.fatTableSettings = packed ? fatCached | fatCompressed : fatCached; save.fatTableCache = list.data(); save.fatTableCacheSize = bytes;
		g_strange = 0;
		for (u32 done = 0; done < all; done += 0x600) {
			const u32 n = std::min(all - done, 0x600u), there = fileWrite(from, &save, done, n);
			Card::must(!g_wrong, "a save is written over something else on the card");
			Card::must((there >= n) == (done + n <= own), "what is said of the write is not so");
		}
		for (u32 n : {0x200u, 0x600u, 0x1234u}) for (u32 at : {0u, own - std::min(own, n), own - 0x200, own, own + 0x400}) {
			memset(to, 0, n); const u32 in = at >= own ? 0 : std::min(n, own - at), there = fileRead(to, &save, at, n);
			Card::must(in == n || there == in, "a read does not end where the file ends"); Card::must(!memcmp(to, from, in), "the save is not read as it was written");
		}
		Card::must(!g_strange, "something else on the card is read as the save");
	}
}
