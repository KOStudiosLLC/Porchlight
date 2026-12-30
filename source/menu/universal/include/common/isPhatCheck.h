#ifndef IS_PHAT_CHECK_H
#define IS_PHAT_CHECK_H

#include <string.h>

// Modern-toolchain note: readFirmware(address, buffer, length) is gone
// from modern libnds/Calico on the ARM7 side specifically - it only
// remains as an ARM9-only inline in nds/system.h (wrapping pmReadNvram,
// an ARM9->ARM7 IPC call - confirmed by reading the header). This file is
// only ever included from ARM7 code (romsel_dsimenutheme/arm7/source/
// main.c - confirmed, the only includer in this project), so that ARM9
// wrapper was never reachable here regardless. The real, direct ARM7-
// native replacement is calico/nds/arm7/nvram.h's own
// nvramReadDataBytes(data, addr, len) - same underlying SPI flash read,
// just data-then-address instead of address-then-data.
#include <calico/nds/arm7/nvram.h>

#define FLASHM_BACKUPHEADER 0x3f680
#define FLASHME_MAJOR_VER 0x17c

static inline bool isPhat() {
	if(!!(REG_SNDEXTCNT)) return false;
	u8 consoleType = 0;
	nvramReadDataBytes(&consoleType, 0x1D, 1);
	if(consoleType == 0xff) return true;

	u8 flashmeVersion = 0;
	nvramReadDataBytes(&flashmeVersion, FLASHME_MAJOR_VER, 1);

	if(flashmeVersion != 0xff){
		u8 contentsOnLite[6] = {0xff,0xff,0xff,0xff,0xff,0x00};
		u8 unusedShouldBeZeroFilledOnPhat[6];
		nvramReadDataBytes(&unusedShouldBeZeroFilledOnPhat, FLASHM_BACKUPHEADER+0x30, 6);
		return memcmp(unusedShouldBeZeroFilledOnPhat, contentsOnLite,6) != 0;
	}
	return false;
}

#endif //IS_PHAT_CHECK_H