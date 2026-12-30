/* The driver's functions. On the second processor: the memory card's controller itself. Or, on either one, a disk that the
 * boot code has made in memory (../source/ramDisk.h). */
#include <nds/ndstypes.h>
#include "my_sdmmc.h"

extern const volatile u32 disk[2];      /* head.s */

/* what the controller's part (hb/dldi/source/my_sdmmc.c) wants from the libraries */
void swiDelay(uint32_t loops) {
	register uint32_t r0 asm("r0") = loops;
	asm volatile("swi 0x03" : "+r"(r0) : : "r1", "r2", "r3", "cc", "memory");
}
void nocashMessage(const char* text) { (void)text; }
void* memcpy(void* to, const void* from, __SIZE_TYPE__ n) {
	for (__SIZE_TYPE__ i = 0; i < n; i++) ((u8*)to)[i] = ((const u8*)from)[i];
	return to;
}

bool startup(void) {
	if (disk[1]) return true;
	sdmmc_init();
	return SD_Init() == 0;
}
bool isInserted(void) { return true; }
bool clearStatus(void) { return true; }
bool shutdown(void) { return true; }
static bool copy(u32 sector, u32 count, u8* at, bool in) {
	if (sector >= disk[1] || count > disk[1] - sector) return false;
	u8* const mine = (u8*)disk[0] + sector * 512;
	u8* const to = in ? at : mine;
	const u8* const from = in ? mine : at;
	const u32 n = count * 512;
	if ((u32)at & 3) for (u32 i = 0; i < n; i++) to[i] = from[i];
	else for (u32 i = 0; i < n; i += 4) *(u32*)(to + i) = *(const u32*)(from + i);
	return true;
}
/* The data mover writes whole words; to any other place, the processor does it. */
bool readSectors(u32 sector, u32 count, void* to) {
	if (disk[1]) return copy(sector, count, to, true);
	return my_sdmmc_sdcard_readsectors(sector, count, to, (u32)to & 3 ? -1 : 0) == 0;
}
bool writeSectors(u32 sector, u32 count, const void* from) {
	if (disk[1]) return copy(sector, count, (u8*)from, false);
	return my_sdmmc_sdcard_writesectors(sector, count, from, -1) == 0;
}
