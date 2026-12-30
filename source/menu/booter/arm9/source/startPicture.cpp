// The scene of the start, from boot.nds on (START_PICTURE). See start_picture.h.
#ifdef START_PICTURE
#include <nds.h>
#include <stdio.h>
#include <time.h>
#include "start_picture.h"
#include "startPicture.h"
#include "startWait.h"
extern "C" {
#include "wayPick.h"			// lanes/IN/console
}
#include "porchPacked.h"			// its length and sum, by starter.sh
#include "startporch_bin.h"		// lanes/IN/console/blob: code and pictures, packed
#include "startair_bin.h"		// lanes/OS/tools/airpack.py: its sound, for the menu
#include "common/tonccpy.h"
typedef char airFits[PORCH_AIR_FILE_BYTES <= PORCH_AIR_BYTES ? 1 : -1];

static u32 sumOf(const void *of, u32 bytes) {
	u32 sum = 0;
	for (u32 i = 0; i < bytes / 4; i++) sum = (sum << 5 | sum >> 27) + ((const u32 *)of)[i];
	return sum;
}
bool startPictureWhole(void) {
	return startporch_bin_size == PORCH_PACKED_BYTES && sumOf(startporch_bin, PORCH_PACKED_BYTES) == PORCH_PACKED_SUM
		&& startair_bin_size == PORCH_AIR_FILE_BYTES && sumOf(startair_bin, PORCH_AIR_FILE_BYTES) == PORCH_AIR_FILE_SUM;
}

int startPictureNumber(int last) {
	return wayNext(last, (u32)time(NULL) * 0x9E3779B1u >> 13 ^ REG_VCOUNT);
}

void startPictureSet(int number, int at) {
	irqDisable(IRQ_VBLANK);			// the text's own drawing
	decompress(startporch_bin, (void *)PORCH_PLACE, LZ77);
	tonccpy((void *)PORCH_AIR, startair_bin, PORCH_AIR_FILE_BYTES);
	DC_FlushAll();
	IC_InvalidateAll();
	while (REG_VCOUNT != 192);
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	startPictureBanks();
	PORCH_HEAD->beginAt(number, at);			// the first picture comes from startHand.cpp: nothing stands still between it and the next
}

void startPictureShow(int number, u32 theme, u32 length) {
	if (startWaitRuns()) startWaitStop();	// it goes on where it is
	else startPictureSet(number);
	PORCH_HAND->theme = theme;
	PORCH_HAND->length = length;
	DC_FlushAll();
	START_PICTURE_MARK[0] = START_PICTURE_WORD;
	START_PICTURE_MARK[1] = ~START_PICTURE_WORD;
	char line[40];				// for an emulator
	snprintf(line, sizeof line, "T9 PORCH start %05x\n", number);
	nocashMessage(line);
}
#endif
