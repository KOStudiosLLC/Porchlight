// WHERE THE NEXT NEW PIECE OF A FILE GOES, KEPT WHILE A FILE IS OVERWRITTEN.
// FatFs remembers the last cluster it gave out and looks for the next free one from there, in one go. Opening a file to empty it moves that mark back to the file's own old place. On a
// card that is nearly full nothing else is free around there: srFrontendId.bin (one cluster, written anew at every start of a game) left the mark in front of 1311 sectors of the table
// that are all taken (27 Dec 2026), and the next file that grew, in the menu or in Home, which begins from the same mark, waited for them: one second or two. So the mark goes back to
// where it was: roomStep (homePlacesMake.h) has set it to a long free stretch. The old place is free now and is found when the search comes by.
#pragma once
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#ifdef __NDS__
#include <sys/iosupport.h>
#endif
class NavFreeMark {
	uint32_t *mark = nullptr, was = 0;
public:
	// v: libdvm's volume, as ruleNext (homeWaits.cpp) checks it: its own address, FAT32, the mark, how many are free, how many there are
	static uint32_t *in(void *volume) {
		uint32_t *const w = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(volume) + 12);
		return w[0] == uint32_t(uintptr_t(volume)) && reinterpret_cast<uint8_t *>(w)[4] == 3 && w[5] >= 2 && w[5] < w[8] && w[6] <= w[8] ? w + 5 : nullptr;
	}
	explicit NavFreeMark(const char *path, int flags) {
#ifdef __NDS__
		if (!path || !(flags & O_TRUNC)) return;
		const devoptab_t *const d = GetDeviceOpTab(path);
		if (!d || !d->name || !d->deviceData || (strcmp(d->name, "sd") && strcmp(d->name, "fat"))) return;
		if ((mark = in(d->deviceData))) was = *mark;
#else
		(void)path; (void)flags;
#endif
	}
	~NavFreeMark() { if (mark && *mark != was) *mark = was; }
	NavFreeMark(const NavFreeMark &) = delete; NavFreeMark &operator=(const NavFreeMark &) = delete;
};
