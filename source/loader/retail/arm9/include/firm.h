/* firm.h - a new file, one that gets longer, or a new folder: what the card's entry names is on the card before the entry names it.
 *
 * fclose() alone hands the card all the library still holds, page by page as they lie in its memory: the contents, the table of the clusters,
 * the entry with the size. A power cut in between can leave the file listed whole on clusters the table calls free. The next new file is laid
 * over it, and whoever writes into one of the two spoils the other. Its own attributes set to what they are: with that the library writes out
 * all it holds while the entry still has the old size, and closing it writes the entry alone (libfat 1.1.5, FAT_setAttr and _FAT_syncToDisc).
 * The menu's: universal/include/common/firmFile.h. */
#pragma once
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <fat.h>

static inline void firmFile(FILE *f, const char *path) {
	if (fflush(f)) return;
	const int attr = FAT_getAttr(path);
	if (attr >= 0) FAT_setAttr(path, attr);
}
static inline int firmClose(FILE *f, const char *path) {
	firmFile(f, path);
	return fclose(f);
}

/* A new folder. The library writes its entry and the table in the order its pages lie in memory: a power cut in between leaves the folder listed on a place
 * the table calls free, and the next new file is laid over it. With two pages only it has to let go of the table's before it can clear the folder's place, so
 * the table is on the card before anything names that place. Files that are open stay so. (The library's own beginning of its two records, version 1.1.5:
 * partition.h, cache.h. If they do not look like that the folder is made as ever, and a save's list is not looked at.) */
typedef struct { const void *disc; u32 end; unsigned int pages, sectorsPerPage, bytesPerSector; } FirmCache;
typedef struct {
	const void *disc; FirmCache *cache;
	u32 type, gap, size[2], rootAt, rootCluster, sectors, dataAt, bytesPerSector, sectorsPerCluster, bytesPerCluster, infoAt, listAt, sectorsPerList, lastCluster;
} FirmPart;
#ifdef __cplusplus
extern "C" {
#endif
FirmPart *_FAT_partition_getPartitionFromPath(const char *path);
void _FAT_cache_invalidate(FirmCache *cache);		/* writes all it holds, then forgets it */
void _FAT_partition_createFSinfo(FirmPart *part);	/* counts the free clusters and writes the number down */
void _FAT_partition_writeFSinfo(FirmPart *part);	/* writes down the number it has kept since it read it */
uint32_t _FAT_fat_nextCluster(FirmPart *part, uint32_t cluster);	/* what the card's list says comes after this one; it may be anything */
#ifdef __cplusplus
}
#endif
static inline void firmFolder(const char *path) {
	struct stat info;
	for (int n = 0; n < 2; n++) {		/* (it says "not there" for a card it can not read as well: asked twice) */
		errno = 0;
		if (stat(path, &info) == 0) return;
	}
	if (errno != ENOENT) return;
	const FirmPart *const part = _FAT_partition_getPartitionFromPath(path);
	FirmCache *const cache = part ? part->cache : NULL;
	const unsigned int pages = cache ? cache->pages : 0;
	const bool known = pages > 2 && pages <= 64 && cache->sectorsPerPage == 8 && cache->bytesPerSector == 512;
	if (known) { _FAT_cache_invalidate(cache); cache->pages = 2; }
	mkdir(path, 0777);
	if (known) { _FAT_cache_invalidate(cache); cache->pages = pages; }
}
