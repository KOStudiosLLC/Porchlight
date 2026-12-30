// The card's own lists (my_fat.c, the loader's half): a damaged card must not get a save written over another file, or over the lists;
// nor does a save longer than its file go on into the next one.
// The bytes: the kind of card, the save's length in clusters by its size, then what the list of the save says, two bytes a cluster.
// sources:
// include: tests/card-fuzz/shim/console retail/common/include retail/common/include_fat retail/common/source $LIBNDS
// planted: retail/common/source/my_fat.c | save-longer-than-its-file |  && fatCache < end) | )
// planted: retail/common/source/my_fat.c | save-longer-than-its-file | if (fatCache + clusterIndex >= end) return CLUSTER_EOF; | 
// planted: retail/common/source/my_fat.c | save-longer-than-its-file | file->fatTableCacheSize = 0; | 
// flags: -DTWOCARD -DBUILDFATTABLE -DWHOLE_NDS -DHOME_GUEST -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -fpermissive -fno-sanitize=alignment
#include "card.h"
#include <map>
#include <array>
#include <sys/mman.h>
#include <nds/ndstypes.h>
#define ARM7
#define CARD_H
#define BYTES_PER_SECTOR 512
typedef std::array<uint8_t, 512> Sector;
static std::map<u32, Sector> card; static u32 g_wrong, g_strange; static bool g_mine(u32 sector), g_data(u32 sector);
static void readFrom(u32 at, u32 n, void *to) { for (u32 i = 0; i < n; i++) { if (g_data(at + i) && !g_mine(at + i)) g_strange++; Sector s = {}; auto f = card.find(at + i); if (f != card.end()) s = f->second; memcpy((char *)to + i * 512, s.data(), 512); } }
static bool CARD_StartUp(bool) { return true; }
static bool CARD_ReadSector(u32 at, void *to, u32, u32, bool) { readFrom(at, 1, to); return true; }
static bool CARD_ReadSectors(u32 at, int n, void *to, bool) { readFrom(at, n, to); return true; }
static int CARD_ReadSectorsNonBlocking(u32 at, int n, void *to) { readFrom(at, n, to); return 0; }
static int CARD_CheckCommand(int) { return 1; }
static bool CARD_WriteSectors(u32 at, int n, const void *from, bool) { for (int i = 0; i < n; i++) { if (!g_mine(at + i)) g_wrong++; memcpy(card[at + i].data(), (const char *)from + i * 512, 512); } return true; }
static bool CARD_WriteSector(u32 at, const void *from, bool) { return CARD_WriteSectors(at, 1, from, false); }
#include "tonccpy.h"
#define __PACKED __attribute__((packed))
extern "C" {
#include "my_fat.c"
}
const unsigned headerBytes = 8;
static std::vector<u32> g_list;      // the clusters that are the save's
static bool g_mine(u32 sector) { for (u32 c : g_list) { const u32 at = FAT_ClustToSect(c, false); if (sector >= at && sector < at + (u32)discSecPerClus[0]) return true; } return false; }
static bool g_data(u32 sector) { return discSecPerClus[0] && sector >= (u32)FAT_ClustToSect(2, false); }
static void start() { void *p = mmap((void *)0x02700000, 0x100000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); Card::must(p == (void *)0x02700000, "no memory at the console's place"); }
void seeds(const Add &add) {
	for (int active = 0; active < 3; ++active) add(Card::Bytes().u8(0xF0).u8(active));   // two partitions: what the first processor's check (samePartition) says of this one
	for (int kind = 0; kind < 3; kind++) {
		auto s = [&](int clusters, std::initializer_list<int> list) { Card::Bytes b; b.u8(kind).u8(clusters); for (int v : list) b.u16(v); return b; };
		add(s(4, {11, 12, 13, 0xFFFF}));                  // a good one
		add(s(4, {20, 30, 40, 0xFFFF}));
		add(s(4, {11, 0xFFFF})); add(s(4, {11, 0}));       // ends early, breaks off
		add(s(4, {1})); add(s(4, {0xFFF6})); add(s(4, {0xFFF7})); add(s(4, {10}));
		add(s(2, {11, 0xFFFF})); add(s(2, {30, 0xFFFF}));   // ends where the next file begins (the game takes it to be longer)
		add(s(0, {0xFFFF})); add(s(200, {11, 12, 0}));
	}
}
void one(const uint8_t *data, size_t size) {
	static bool begun = false; if (!begun) { begun = true; start(); }
	if (size == 2 && data[0] == 0xF0) {
		card.clear();
		Sector table = {}; table[510] = 0x55; table[511] = 0xAA;
		const u32 at[] = {0x800, 0x80000};
		for (int i = 0; i < 2; ++i) {
			table[0x1BE + i * 16 + 4] = 0x0B; memcpy(&table[0x1BE + i * 16 + 8], &at[i], 4); if (data[1] == i) table[0x1BE + i * 16] = 0x80;
			BOOT_SEC b = {}; b.bpb.bytesPerSector = 512; b.bpb.sectorsPerCluster = 1; b.bpb.reservedSectors = 32; b.bpb.numFATs = 2; b.bpb.numSectors = 130000; b.extBlock.fat32.sectorsPerFAT32 = 1024; b.extBlock.fat32.rootClus = 2; memcpy(b.extBlock.fat32.fileSysType, "FAT32   ", 8);
			Sector s; memcpy(s.data(), &b, 512); card[at[i]] = s;
		}
		card[0] = table;
		FAT_InitFiles(true, false);
		Card::must(u32(discFAT[0]) == at[data[1] == 1] + 32, "the second processor does not take the active partition, else the first");
		return;
	}
	const int kind = size ? data[0] % 3 : 0; const u32 clusters = size > 1 ? data[1] : 1;
	static const u32 perList[] = {1024, 128, 12}, perCluster[] = {1, 8, 8}, all[] = {130000, 200000, 20000};
	card.clear(); g_wrong = g_strange = 0; g_list.clear(); discSecPerClus[0] = 0;
	BOOT_SEC b = {}; memcpy(b.jmpBoot, "\xEB\x58\x90", 3); b.bpb.bytesPerSector = 512; b.bpb.sectorsPerCluster = perCluster[kind]; b.bpb.reservedSectors = 32; b.bpb.numFATs = 2;
	b.bpb.numSectors = all[kind];
	if (kind == 0) { b.extBlock.fat32.sectorsPerFAT32 = perList[0]; b.extBlock.fat32.rootClus = 2; memcpy(b.extBlock.fat32.fileSysType, "FAT32   ", 8); }
	else { b.bpb.sectorsPerFAT = perList[kind]; b.bpb.rootEntries = 512; memcpy(b.extBlock.fat16.fileSysType, "FAT16   ", 8); }
	Sector s; memcpy(s.data(), &b, 512); card[0] = s;
	const auto set = [&](u32 cluster, u32 v) {
		if (kind == 2) {
			for (int k = 0; k < 2; k++) { const u32 at = cluster * 3 / 2 + k; uint8_t &to = card[32 + at / 512][at % 512]; const u32 w = cluster & 1 ? v << 4 : v; const u32 keep = cluster & 1 ? (k ? 0 : 0x0F) : (k ? 0xF0 : 0); to = (to & keep) | ((w >> (8 * k)) & ~keep & 255); }
			return;
		}
		const u32 bytes = kind == 0 ? 4 : 2, at = cluster * bytes; memcpy(&card[32 + at / 512][at % 512], &v, bytes);
	};
	set(0, kind == 0 ? 0x0FFFFFF8 : 0xFFF8); set(1, kind == 0 ? 0x0FFFFFFF : 0xFFFF);
	u32 at = 10; bool ended = false; g_list.push_back(at);
	for (size_t i = 2; i + 1 < size && g_list.size() < 300; i += 2) {
		u32 v = data[i] | data[i + 1] << 8;
		if (kind == 0 && v >= 0xFFF0) v |= 0x0FFF0000; if (kind == 2) v &= 0xFFF;
		set(at, v);
		if (v >= (kind == 0 ? 0x0FFFFFF8u : kind == 1 ? 0xFFF8u : 0xFF8u)) { ended = true; at = 0; break; }
		bool again = false; for (u32 c : g_list) again |= c == v;
		if (v < 2 || v >= (kind == 0 ? 0x0FFFFFF0u : kind == 1 ? 0xFFF0u : 0xFF7u) || again) { at = 0; break; }
		g_list.push_back(at = v);
	}
	if (at) ended = true, set(at, kind == 0 ? 0x0FFFFFFF : kind == 1 ? 0xFFFF : 0xFFF);
	const size_t listed = g_list.size();
	const u32 past = kind == 0 ? perList[0] * 128 : kind == 1 ? perList[1] * 256 : 0xFF7;
	for (size_t i = 0; i < g_list.size(); i++) if (g_list[i] >= past) g_list.resize(i);

	const u32 perClus = perCluster[kind] * 512, bytes = clusters * perClus, own = g_list.size() * perClus;
	const bool good = ended && listed == g_list.size() && listed >= clusters;
	// The next file lies right behind the save, on the card as in the console's memory
	const u32 next = g_list.empty() ? 0 : g_list.back() + 1;
	bool room = good && next + 1 < past; for (u32 c : g_list) room &= c != next && c != next + 1;
	if (room) { set(next, next + 1); set(next + 1, kind == 0 ? 0x0FFFFFFF : kind == 1 ? 0xFFFF : 0xFFF); }
	static char bufferOf[0x20000]; char *from = bufferOf; memset(from, 0x5A, sizeof bufferOf);
	for (int way = 0; way < 3; way++) { // the list packed, as it is, and none: looked up on the card
		memset((void *)0x02700000, 0, 0x3000); lastClusterCacheUsed = (u32 *)CLUSTER_CACHE; clusterCacheSize = 0x3000; currentClusterCacheSize = 0;
		prevNextClust[0] = -1; prevFirstClust[0] = prevSect[0] = prevClust[0] = -1;
		Card::must(FAT_InitFiles(true, false), "the card does not start");
		aFile save, behind; memset(&save, 0x7E, sizeof save); memset(&behind, 0x7E, sizeof behind); // (they lie where anything may have been)
		getFileFromCluster(&save, 10, false); getFileFromCluster(&behind, next, false);
#ifdef OLD_LOADER
		const bool whole = true;
#else
		const bool whole = fileWhole(&save, bytes);
#endif
		if (!whole) save.firstCluster = save.currentCluster = CLUSTER_FREE;
		if (good && clusters) Card::must(whole, "a good save is not taken");
		if (way == 0) { buildFatTableCacheCompressed(&save); if (room) buildFatTableCacheCompressed(&behind); }
		if (way == 1) { buildFatTableCache(&save); if (room) buildFatTableCache(&behind); }
		g_strange = 0;
		const u32 all = good ? own + 3 * perClus : bytes;   // the game may take its save to be longer than the file is
		for (u32 done = 0; done < all; done += 0x600) {
			const u32 n = std::min(all - done, 0x600u), there = fileWrite(from, &save, done, n);
			Card::must(!g_wrong, "a save is written over something else on the card");
			if (whole && done + n <= bytes) Card::must(there == n, "a good save is not written");
			if (good && done + n > own) Card::must(there != n, "what has no place in the save is said to be written");
		}
		if (!good || !whole) continue;
		// The same for what is read: nothing of the next file, and what is the save's is all there
		static char to[0x20000] __attribute__((aligned(4)));
		for (u32 n : {0x200u, 0x600u, 0x1234u, 0x8000u}) for (u32 at : {0u, own - std::min(own, n), own - std::min(own, 0x300u), own - 0x200, own, own + perClus}) {
			memset(to, 0, n); const u32 in = at >= own ? 0 : std::min(n, own - at), there = fileRead(to, &save, at, n);
			Card::must(in == n || there == in, "a read does not end where the file ends"); Card::must(!memcmp(to, from, in), "the save is not read as it was written");
			if (at % 4 == 0) {
				memset(to, 0, n); bool over = fileReadNonBLocking(to, &save, at, n);
				for (int turn = 0; !over; turn++) { Card::must(turn < 1000, "a read never ends"); over = resumeFileRead(); }
				Card::must(!memcmp(to, from, in), "the save is not read as it was written, piece by piece");
			}
			if (way < 2 && !((at | n) % 512)) Card::must(fileReadSectorsHome(to, &save, at, n) == (at + n > own), "Home's read does not end where the file ends");
		}
		Card::must(!g_strange, "something else on the card is read as the save");
	}
}
