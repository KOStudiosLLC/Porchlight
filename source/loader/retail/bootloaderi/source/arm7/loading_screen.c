#include "common.h"
#include <nds/ndstypes.h>
#include <nds/bios.h>
#include <nds/arm7/i2c.h>
#include "loading_screen.h"
#include "slot1_file.h"

void clearScreen(void) {

	// Wait until the ARM9 is ready
	while (arm9_stateFlag != ARM9_READY);

	arm9_stateFlag = ARM9_SCRNCLR;

	// Wait until the ARM9 is ready
	while (arm9_stateFlag != ARM9_READY);
}

void esrbOutput(void) {
	// Wait until the ARM9 is ready
	while (arm9_stateFlag != ARM9_READY);

	arm9_stateFlag = ARM9_DISPESRB;

	// Wait until the ARM9 is ready
	//while (arm9_stateFlag != ARM9_READY);
}

void pleaseWaitOutput(void) {
	// Wait until the ARM9 is ready
	while (arm9_stateFlag != ARM9_READY);

	arm9_stateFlag = ARM9_DISPSCRN;

	// Wait until the ARM9 is ready
	while (arm9_stateFlag != ARM9_READY);
}

char slot1Other[SLOT1_NAMED] = {0};

void errorOutput(void) {
	if (slot1Other[0]) {	// a real card that cannot be started so: the console restarts into the program that can (slot1_file.h)
		slot1OtherWay(slot1Other);
		i2cWriteRegister(I2C_PM, I2CREGPM_RESETFLAG, 1);
		i2cWriteRegister(I2C_PM, I2CREGPM_PWRCNT, 1);
		while (1);
	}

	// Wait until the ARM9 is ready
	while (arm9_stateFlag != ARM9_READY);

	arm9_stateFlag = ARM9_DISPERR;

	// Stop
	while (1);
}
