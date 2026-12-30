/* A disk with a partition table and one FAT16 partition, 1 KB a cluster: what the oldest card library reads. */
#include <nds/ndstypes.h>
#include "dmaTwl.h"
#include "home_brew.h"
#include "my_fat.h"
#include "ramDisk.h"

enum { FIRST = 32, ROOT = 512, LEAST = 5086 };                  /* the partition's sector; root entries; fewer clusters would be FAT12 */
static void put(u32 at, u32 v, u32 bytes) { while (bytes--) { *(vu8*)at++ = v; v >>= 8; } }
static void name(u32 at, const char* text, u32 bytes) { while (bytes--) *(vu8*)at++ = *text++; }

static u32 fat, data, next;
u32 ramDiskKeep, ramDiskCopy;
/* so many clusters in a row; the first one's number */
static u32 chain(u32 bytes) {
	const u32 first = next, n = (bytes + 1023) / 1024;
	for (u32 i = 0; i < n; i++, next++) ((vu16*)fat)[next] = i + 1 < n ? next + 1 : 0xFFFF;
	return first;
}
static u32 place(u32 cluster) { return data + (cluster - 2) * 1024; }
static void entry(u32 at, const char* text, u32 kind, u32 cluster, u32 bytes) {
	name(at, text, 11);
	put(at + 11, kind, 1);
	put(at + 24, 0x3021, 2);                                /* a day: 2004-01-01 */
	put(at + 26, cluster, 2);
	put(at + 28, bytes, 4);
}
static void file(u32 at, const char* text, const u32 from[2]) {
	const u32 first = chain(from[1]);
	aFile file;
	entry(at, text, 0x20, first, from[1]);
	getFileFromCluster(&file, from[0], false);
	fileRead((char*)place(first), &file, 0, from[1]);
}

u32 ramDiskMake(const u32 game[2], const char* kind, const u32 cfg[2], const u32 save[2]) {
	const u32 bytes = game[1];
	const bool snes = kind[0] == 'S' && kind[1] == 'M' && kind[2] == 'C';
	u32 clusters = bytes / 1024 + cfg[1] / 1024 + (save[1] + 1023) / 1024 * 3 + 512;    /* some room for what the program writes */
	if (clusters < LEAST) clusters = LEAST;
	const u32 table = ((clusters + 2) * 2 + 511) / 512, size = 1 + table * 2 + ROOT / 16 + clusters * 2;
	if (!bytes || clusters > 65000 || (FIRST + size) * 512 > BREW_BASE - RAM_DISK) return 0;
	const u32 part = RAM_DISK + FIRST * 512;
	fat = part + 512;
	const u32 root = fat + table * 2 * 512;
	data = root + ROOT * 32;
	next = 2;
	dma_twlFill32(0, 0, (u32*)RAM_DISK, data - RAM_DISK);

	put(RAM_DISK + 0x1BE + 4, 6, 1);
	put(RAM_DISK + 0x1BE + 8, FIRST, 4);
	put(RAM_DISK + 0x1BE + 12, size, 4);
	put(RAM_DISK + 510, 0xAA55, 2);
	put(part, 0x903CEB, 3);
	name(part + 3, "MSDOS5.0", 8);
	put(part + 11, 512, 2);
	put(part + 13, 2, 1);
	put(part + 14, 1, 2);
	put(part + 16, 2, 1);
	put(part + 17, ROOT, 2);
	put(part + 19, size, 2);                                /* (below 65536: the disk ends below the resident part) */
	put(part + 21, 0xF8, 1);
	put(part + 22, table, 2);
	put(part + 28, FIRST, 4);
	put(part + 36, 0x80, 1);
	put(part + 38, 0x29, 1);
	name(part + 43, "RAM DISK   FAT16   ", 19);
	put(part + 510, 0xAA55, 2);
	put(fat, 0xFFFFFFF8, 4);

	u32 at = root;
	char text[11] = { 'R', 'O', 'M', ' ', ' ', ' ', ' ', ' ', kind[0], kind[1], kind[2] };
	if (snes) {
		const u32 folder = chain(1024);
		entry(at, "SNES       ", 0x10, folder, 0);
		at += 32;
		if (cfg[0] && cfg[1]) file(at, "SNEMUL  CFG", cfg);
		at = place(folder);
		dma_twlFill32(0, 0, (u32*)at, 1024);
		entry(at, ".          ", 0x10, folder, 0);
		entry(at + 32, "..         ", 0x10, 0, 0);
		at += 64;
	}
	file(at, text, game);
	if (save[1]) {
		file(at + 32, "ROM     SRM", save);
		ramDiskKeep = place(chain(save[1]));
		ramDiskCopy = place(chain(save[1]));
	}
	for (u32 i = 0; i < table * 512 / 4; i++) ((vu32*)(fat + table * 512))[i] = ((vu32*)fat)[i];
	return FIRST + size;
}
