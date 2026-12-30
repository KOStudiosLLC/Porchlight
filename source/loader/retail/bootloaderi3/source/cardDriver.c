/* The memory card's driver ("DLDI") for a program that keeps a place for one. The form is Michael Chisholm's: a header of 128
 * bytes, then code; the program finds the functions in the header. */
#include <nds/ndstypes.h>
#include "cardDriver.h"
#include "ramDisk.h"

extern const u32 driverImage[], driverImageEnd[];
enum { SIZES = 3, TEXT = 16, DATA_END, GLUE, GLUE_END, GOT, GOT_END, BSS, BSS_END, FIRST = 26, READ = 28, LAST = 31, DISK = 32, NOTED = 34 };      /* words of the header */

static void move(u32* at, u32 from, u32 to, u32 size, u32 by) {
	for (u32 i = from / 4; i < to / 4; i++) {
		if (at[i] - driverImage[TEXT] < size) at[i] += by;
	}
}
bool cardDriver(const HbImage* m, u32 disk, volatile BrewFiled* filed) {
	const u32 words = (u32)(driverImageEnd - driverImage), base = driverImage[TEXT], end = driverImage[BSS_END] - base;
	for (u32 w = 0; w + 32 <= m->bytes / 4; w++) {
		u32* const at = (u32*)m->at + w;
		if (at[0] != driverImage[0] || at[1] != driverImage[1] || at[2] != driverImage[2]) continue;
		const u32 room = at[SIZES] >> 24;
		if (room > 20 || end > 1u << room || w * 4 + end > m->bytes) continue;
		const u32 there = at[TEXT] ? at[TEXT] : at[FIRST] - 128;        /* where the program will run it */
		if (!disk && there >> 24 != 3) continue;
		const u32 by = there - base;
		for (u32 i = 0; i < words; i++) at[i] = driverImage[i];
		for (u32 i = words; i < end / 4; i++) at[i] = 0;
		at[SIZES] = (at[SIZES] & 0x00FFFFFF) | room << 24;
		for (u32 i = TEXT; i <= BSS_END; i++) at[i] += by;
		for (u32 i = FIRST; i <= LAST; i++) at[i] += by;
		move(at, driverImage[GLUE] - base, driverImage[GLUE_END] - base, end, by);
		move(at, driverImage[GOT] - base, driverImage[GOT_END] - base, end, by);
		at[DISK] = disk ? RAM_DISK : 0;
		at[DISK + 1] = disk;
		if (filed) {
			at[NOTED] = (u32)filed;
			at[READ] = at[NOTED + 1] + by;
		}
		return true;
	}
	return false;
}
