// The old card library (libfat 1.1.5) does not look whether a sector could be read or written: a folder that cannot be read is "not
// there" to it, and a save, a folder or the settings were made anew over that answer. So it is seen here, under the library: once a
// sector could not be read or written in three tries, the card is lost until the next start.
// - Below the library a lost card says yes: what cannot be read is zeros (a folder and a chain end there), what is written is
//   dropped. Told no, the library keeps a changed page for ever, reads nothing more into its place, and walks a folder without end.
// - Above it every call that could have needed that says EIO: "not there", all that changes the card, and a read or the next name of
//   a folder in which a sector failed. So nothing dropped is ever taken for done. Reading goes on: the menu can still be started.
// On a full card the same library gives out the cluster behind the last one as free and clears it: that place is not the card's,
// and nothing is read or written there.
// While a card is mounted the ARM7 restarts the console after two seconds without a sign of life ("TIMR", systemdetails.cpp). Counting
// what is free on a big card takes longer, so every read that gets further along the card is such a sign. One that does not is none: a
// damaged card can lead the library in circles, and every read of that is good.
#include <errno.h>
#include <fat.h>
#include <string.h>
#include <sys/iosupport.h>
#include <sys/stat.h>
#include "common/cardMount.h"

#ifndef REBOOT_TIMER
#define REBOOT_TIMER ((volatile uint32_t *)0x02FFFD0C)
#endif

// The beginning of the library's own PARTITION (libfat 1.1.5, as built).
typedef struct { uint32_t a[9], dataStart, b, clusterSectors, c[4], lastCluster, firstFree, freeClusters; } Partition;
static struct {
	const DISC_INTERFACE *is;
	DISC_INTERFACE seen;
	bool lost;
	unsigned failed;   // reads that gave zeros
	sec_t end;   // of the card's file system; 0 until it is known
	sec_t furthest;   // read since it was mounted
	const Partition *part;
} cards[2];
static devoptab_t library;   // its own functions, the same for both cards

static void alive(int n, sec_t sector) {
	if (sector <= cards[n].furthest) return;
	cards[n].furthest = sector;
	const uint32_t timer = *REBOOT_TIMER;
	if (timer >> 8 == 0x54494D) *REBOOT_TIMER = (timer & ~0xFFu) | ((timer + 1) & 0xFF);
}
static bool readCard(int n, sec_t sector, sec_t count, void *to) {
	if (cards[n].end && sector >= cards[n].end) return false;
	for (int i = 0; i < 3; i++) if (cards[n].is->readSectors(sector, count, to)) {
		alive(n, sector);
		return true;
	}
	cards[n].lost = true;
	cards[n].failed++;
	memset(to, 0, count * 512);
	return true;
}
static bool writeCard(int n, sec_t sector, sec_t count, const void *from) {
	if (cards[n].end && sector >= cards[n].end) return false;
	for (int i = 0; i < 3 && !cards[n].lost; i++) if (cards[n].is->writeSectors(sector, count, from)) return true;
	cards[n].lost = true;
	return true;
}
static int no(struct _reent *r) { r->_errno = EIO; return -1; }

// Looking for a free place on a card without one, the library reads the whole table twice: 17 seconds on a 64 GB card (emulator). So
// who writes something that can wait asks cardRoom() first, and a new folder is asked for here. Only FAT32 is counted at the mount.
static bool room(int n, uint32_t bytes) {
	const Partition *const part = cards[n].part;
	if (!part || (part->a[2] & 0xFF) != 3) return true;
	const uint32_t cluster = part->clusterSectors * 512;
	return part->freeClusters >= (bytes + cluster - 1) / cluster;
}
bool cardRoom(const char *path, uint32_t bytes) { return room(strncmp(path, "sd:", 3) == 0 ? 0 : 1, bytes); }
static int newFolder(int n, struct _reent *r, const char *path, int mode) {
	struct stat st;
	if (room(n, 1) || library.stat_r(r, path, &st) == 0) return library.mkdir_r(r, path, mode);   // one that is there: the library says so
	r->_errno = ENOSPC;
	return -1;
}

// what changes the card
#define CHANGE(n, name, type, params, args) \
	static type name##n params { \
		if (cards[n].lost) return no(r); \
		const type result = library.name##_r args; \
		return cards[n].lost ? no(r) : result; \
	}
// what only reads
#define READ(n, name, type, params, args) \
	static type name##n params { \
		const unsigned was = cards[n].failed; \
		const type result = library.name##_r args; \
		return cards[n].failed != was ? no(r) : result; \
	}
#define CARD(n) \
	static bool readSectors##n(sec_t sector, sec_t count, void *to) { return readCard(n, sector, count, to); } \
	static bool writeSectors##n(sec_t sector, sec_t count, const void *from) { return writeCard(n, sector, count, from); } \
	static int mkdir##n(struct _reent *r, const char *path, int mode) { \
		if (cards[n].lost) return no(r); \
		const int result = newFolder(n, r, path, mode); \
		return cards[n].lost ? no(r) : result; \
	} \
	CHANGE(n, unlink, int, (struct _reent *r, const char *path), (r, path)) \
	CHANGE(n, rename, int, (struct _reent *r, const char *from, const char *to), (r, from, to)) \
	CHANGE(n, ftruncate, int, (struct _reent *r, void *file, off_t size), (r, file, size)) \
	CHANGE(n, fsync, int, (struct _reent *r, void *file), (r, file)) \
	CHANGE(n, write, ssize_t, (struct _reent *r, void *file, const char *from, size_t size), (r, file, from, size)) \
	READ(n, read, ssize_t, (struct _reent *r, void *file, char *to, size_t size), (r, file, to, size)) \
	READ(n, dirnext, int, (struct _reent *r, DIR_ITER *dir, char *name, struct stat *st), (r, dir, name, st)) \
	static int close##n(struct _reent *r, void *file) { \
		const int result = library.close_r(r, file); \
		return cards[n].lost ? no(r) : result; \
	} \
	static int open##n(struct _reent *r, void *file, const char *path, int flags, int mode) { \
		if (cards[n].lost && (flags & 3)) return no(r);   /* 3: for writing */ \
		const int result = library.open_r(r, file, path, flags, mode); \
		return result == -1 && cards[n].lost ? no(r) : result; \
	} \
	static int stat##n(struct _reent *r, const char *path, struct stat *st) { \
		const int result = library.stat_r(r, path, st); \
		return result == -1 && cards[n].lost ? no(r) : result; \
	}
CARD(0)
CARD(1)

bool cardMount(const char *name, const DISC_INTERFACE *card) {
	const int n = strcmp(name, "sd") == 0 ? 0 : 1;
	cards[n].is = card;
	cards[n].seen = *card;
	cards[n].seen.readSectors = n ? readSectors1 : readSectors0;
	cards[n].seen.writeSectors = n ? writeSectors1 : writeSectors0;
	cards[n].lost = false;
	cards[n].end = cards[n].furthest = 0;
	cards[n].part = NULL;
	if (!fatMountSimple(name, &cards[n].seen)) {
		cards[n].lost = false;   // no card for us: nothing is asked of it, and it must not stop the other one
		return false;
	}
	devoptab_t *const device = (devoptab_t *)GetDeviceOpTab(n ? "fat:" : "sd:");   // the library's own copy for this card, in RAM
	if (device->open_r != open0 && device->open_r != open1) library = *device;
	Partition *const part = device->deviceData;
	cards[n].part = part;
	cards[n].end = part->dataStart + (part->lastCluster - 1) * part->clusterSectors;
	if (!room(n, 1)) part->firstFree = part->lastCluster + 1;   // counted, and nothing is free: what the library notes itself after a search in vain (freeCount.c). Whatever is deleted takes this back
#define SET(name) device->name##_r = n ? name##1 : name##0;
	SET(open) SET(stat) SET(close) SET(read) SET(write) SET(ftruncate) SET(fsync) SET(mkdir) SET(unlink) SET(rename) SET(dirnext)
	return true;
}

bool cardLost(void) { return cards[0].lost || cards[1].lost; }
