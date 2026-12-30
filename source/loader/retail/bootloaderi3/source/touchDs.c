/* The touch screen and sound chip as a DS-mode program expects them: the same steps as the game loader's NDSTouchscreenMode
 * (bootloaderi/source/arm7/main.arm7.c), as a list. */
#include <nds/ndstypes.h>
#include <nds/arm7/codec.h>
#include <nds/system.h>
#include "touchDs.h"

extern int writePowerManagement(int reg, int command);
#define READ 0x80
static const u8 steps[][3] = {
	{ CDC_SOUND, 0x26, 0xA7 }, { CDC_SOUND, 0x27, 0xA7 }, { CDC_SOUND, 0x2E, 0x03 }, { CDC_TOUCHCNT, 0x03, 0x00 },
	{ CDC_SOUND, 0x21, 0x20 }, { CDC_SOUND, 0x22, 0xF0 }, { CDC_SOUND, 0x22, 0x70 }, { CDC_CONTROL, 0x52, 0x80 },
	{ CDC_CONTROL, 0x51, 0x00 }, { CDC_TOUCHCNT, 0x02 | READ, 0 }, { CDC_TOUCHCNT, 0x02, 0x98 }, { 0xFF, 0x05, 0x00 },
};
void touchDsMode(void) {
	for (u32 i = 0; i < sizeof steps / 3; i++) {
		if (steps[i][1] & READ) cdcReadReg(steps[i][0], steps[i][1] & ~READ);
		else cdcWriteReg(steps[i][0], steps[i][1], steps[i][2]);
	}
	writePowerManagement(PM_READ_REGISTER, 0);
	writePowerManagement(PM_CONTROL_REG, 0x0D);     /* sound, both lights */
	*(vu16*)0x04000500 = 0x807F;
}
