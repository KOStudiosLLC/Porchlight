// The old card library (libfat 1.1.5) takes a free count of 0 for "not known" and counts the whole table at every mount: on a full 64 GB
// card that is 15,232 sectors, about 500 refreshes. It writes down what it found, and then the sector says free 0, next 0. So that pair
// is believed: counted before, nothing free. But only on a card that was left in order: whoever deletes files on a computer and pulls
// the card out may leave the old 0 behind, and the menu's library gives out nothing at a count of 0. FAT32 has two marks for that
// (Windows and macOS: bit 27 of the table's second entry; Linux: byte 0x41 of the first sector). Anything else is counted as before.
// Below it: what the library does once it knows that nothing is free. All three functions are linked with --wrap.
#include <nds/disc_io.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

// The beginning of the library's own PARTITION, as built.
typedef struct {
	const DISC_INTERFACE *disc;
	void *cache;
	uint32_t type, a;
	uint64_t size;
	uint32_t b[3], dataStart, sectorBytes, clusterSectors, clusterBytes, countSector, tableStart, tableSectors, lastCluster, firstFree;
} Partition;
_Static_assert(sizeof(void *) != 4 || (offsetof(Partition, countSector) == 52 && offsetof(Partition, tableStart) == 56 && offsetof(Partition, lastCluster) == 64 && offsetof(Partition, firstFree) == 68), "libfat's PARTITION");
enum { FAT32 = 3 };

unsigned int __real__FAT_fat_freeClusterCount(Partition *part);

static uint32_t word(const uint8_t *s, int at) { return s[at] | s[at + 1] << 8 | s[at + 2] << 16 | (uint32_t)s[at + 3] << 24; }

static bool countedFull(const Partition *part, uint8_t *s) {
	const DISC_INTERFACE *const card = part->disc;
	return part->type == FAT32
		&& card->readSectors(part->countSector, 1, s) && word(s, 0) == 0x41615252 && word(s, 484) == 0x61417272 && !word(s, 488) && !word(s, 492)
		&& card->readSectors(part->countSector - 1, 1, s) && s[510] == 0x55 && s[511] == 0xAA && s[48] == 1 && !s[49] && !(s[0x41] & 1)
		&& card->readSectors(part->tableStart, 1, s) && (word(s, 4) & 0x08000000);
}

unsigned int __wrap__FAT_fat_freeClusterCount(Partition *part) {
	uint8_t *const s = malloc(512);   // not on the stack: the other processor writes into it
	const bool full = s && countedFull(part, s);
	free(s);
	return full ? 0 : __real__FAT_fat_freeClusterCount(part);
}

// A search in vain leaves the first free place behind the last one, and the library's next try begins there: at the table's spare entry,
// which is 0 and passes for free. It is linked to the end of the folder or file that wants to grow, and only then the caller finds that
// there is no such place. So with nothing free the library is not asked.
enum { FirstCluster = 2, NoCluster = 0xFFFFFFFF };
uint32_t _FAT_fat_nextCluster(Partition *part, uint32_t cluster);
uint32_t __real__FAT_fat_linkFreeCluster(Partition *part, uint32_t cluster);
uint32_t __real__FAT_fat_linkFreeClusterCleared(Partition *part, uint32_t cluster);
static bool grows(Partition *part, uint32_t cluster) {
	if (part->firstFree <= part->lastCluster) return true;
	if (cluster < FirstCluster || cluster > part->lastCluster) return false;
	const uint32_t next = _FAT_fat_nextCluster(part, cluster);
	return next >= FirstCluster && next <= part->lastCluster;   // it goes on already: that one is given back
}
uint32_t __wrap__FAT_fat_linkFreeCluster(Partition *part, uint32_t cluster) {
	return grows(part, cluster) ? __real__FAT_fat_linkFreeCluster(part, cluster) : NoCluster;
}
uint32_t __wrap__FAT_fat_linkFreeClusterCleared(Partition *part, uint32_t cluster) {
	return grows(part, cluster) ? __real__FAT_fat_linkFreeClusterCleared(part, cluster) : NoCluster;
}
