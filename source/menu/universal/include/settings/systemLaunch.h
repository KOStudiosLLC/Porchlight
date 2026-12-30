#pragma once
// Only the full menu or standalone Settings owns the reboot words.
#ifndef HOME_GUEST
#include "common/legacyFifoCompat.h"
extern void unlaunchSetHiyaBoot();
inline void dsiLaunchSystemSettings()
{
    char tmdpath[256];
    u8 titleID[4] = {0, 0x42, 0x4E, 0x48};
	switch (ms().sysRegion) {
		case TWLSettings::ERegionJapan:
			titleID[0] = 0x4A;		// JPN
			break;
		case TWLSettings::ERegionUSA:
			titleID[0] = 0x45;		// USA
			break;
		case TWLSettings::ERegionEurope:
			titleID[0] = 0x50;		// EUR
			break;
		case TWLSettings::ERegionAustralia:
			titleID[0] = 0x55;		// AUS
			break;
		case TWLSettings::ERegionChina:
			titleID[0] = 0x43;		// CHN
			break;
		case TWLSettings::ERegionKorea:
			titleID[0] = 0x4B;		// KOR
			break;
		case TWLSettings::ERegionDefault:
			break;
	}
	if (ms().sysRegion == -1) {
		for (u8 i = 0x41; i <= 0x5A; i++) {
			snprintf(tmdpath, sizeof(tmdpath), "sd:/title/00030015/484e42%x/content/title.tmd", i);
			if (access(tmdpath, F_OK) == 0) {
				titleID[0] = i;
				break;
			}
		}
	}

    *(u32 *)(0x02000300) = 0x434E4C54; // Set "CNLT" warmboot flag
    *(u16 *)(0x02000304) = 0x1801;
    *(u8 *)(0x02000308) = titleID[0];
    *(u8 *)(0x02000309) = titleID[1];
    *(u8 *)(0x0200030A) = titleID[2];
    *(u8 *)(0x0200030B) = titleID[3];
    *(u32 *)(0x0200030C) = 0x00030015;
    *(u8 *)(0x02000310) = titleID[0];
    *(u8 *)(0x02000311) = titleID[1];
    *(u8 *)(0x02000312) = titleID[2];
    *(u8 *)(0x02000313) = titleID[3];
    *(u32 *)(0x02000314) = 0x00030015;
    *(u32 *)(0x02000318) = 0x00000017;
    *(u32 *)(0x0200031C) = 0x00000000;
    *(u16 *)(0x02000306) = swiCRC16(0xFFFF, (void *)0x02000308, 0x18);

	unlaunchSetHiyaBoot();
	DC_FlushAll();						// Make reboot not fail
    fifoSendValue32(FIFO_USER_02, 1); // Reboot into System Settings
}
#endif
