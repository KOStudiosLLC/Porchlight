/* A GBA emulator keeps the start of its game's file in one large area of memory, and Home's place lies in there (../source/hbPatch.h area9). What its card
 * driver, this one, reads into that place is noted page by page: where it lies on the card, and a sum of what came. So a visit need not write to the card
 * what is there already (home_keeper.h KprFiled).
 * The sums are made while the card delivers: a read of many sectors is one command, and the processor would only wait for its end. The last word of each
 * sector's place is marked before; when the mark is gone, that sector is there. So the start of a large game takes no longer than ever. */
#include <nds/ndstypes.h>
#include "my_sdmmc.h"
#include "home_brew.h"

#define MARK 0x6B9D4E27                 /* (should this be the file's own word there: then that sector is there when the command is over) */
extern volatile BrewFiled* const volatile noted;        /* head.s */
bool readSectors(u32 sector, u32 count, void* to);      /* card.c */

static volatile KprFiled* place(u32 page) {             /* 0: not of that area, or not of Home's place */
	const u32 start = noted->start;
	if (page - start >= noted->end - start) return 0;
	if (page - KPR_LO_START < KPR_LO_END - KPR_LO_START) return KPR_FILED + (page - KPR_LO_START) / KPR_PAGE;
	if (page - KPR_HI_START < KPR_HI_END - KPR_HI_START) return KPR_FILED + (page - KPR_HI_START + KPR_LO_END - KPR_LO_START) / KPR_PAGE;
	return 0;
}
bool readNoted(u32 sector, u32 count, void* to) {
	static u32 next, first;                 /* a page that comes in several reads: where it goes on, and its first sector */
	static unsigned long long sum;
	if (((u32)to >> 24 != 0x02 && (u32)to >> 24 != 0x0C) || ((u32)to & 511) || !count) return readSectors(sector, count, to);
	const u32 start = 0x02000000 | ((u32)to & 0x00FFFFFF), end = start + count * 512;       /* (main memory comes again at 0x0C000000) */
	for (u32 at = start; at < end; at += 512) *(vu32*)(at + 508) = MARK;
	const int command = my_sdmmc_sdcard_readsectors_nonblocking(sector, count, to, 0);
	bool over = false;
	for (u32 at = start, s = sector; at < end; at += 512, s++) {
		while (!over && *(vu32*)(at + 508) == MARK) over = my_sdmmc_sdcard_check_command(command, 0);
		const u32 in = at & (KPR_PAGE - 1);
		volatile KprFiled* const f = place(at - in);
		if (!in) { next = at; first = s; sum = 0; }
		if (!f || at != next || s - first != in / 512) continue;
		sum = brewSum(at, at + 512, sum);
		next = at + 512;
		if (next & (KPR_PAGE - 1)) continue;
		f->sector = 0;                          /* (Home may come between two of these) */
		f->sum = brewSumEnd(sum);
		f->sector = first | KPR_FILED_COMES;
	}
	while (!over) over = my_sdmmc_sdcard_check_command(command, 0);
	const bool good = !(getMMCDevice(1)->error & 4);        /* a sector that came wrong is only known now */
	if (!good) next = 0;
	for (u32 page = start & ~(KPR_PAGE - 1); page < end; page += KPR_PAGE) {
		volatile KprFiled* const f = place(page);
		if (f && (f->sector & KPR_FILED_COMES)) f->sector = good ? f->sector & ~KPR_FILED_COMES : 0;
	}
	return good;
}
