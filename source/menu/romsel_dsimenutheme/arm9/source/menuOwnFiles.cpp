#include "menuOwnFiles.h"

#include <nds.h>
#include <stdio.h>
#include <string.h>

#include "common/systemdetails.h"
#include "common/logging.h"

extern const char* ownSrldrPath(const bool sdPath);
extern void stop(void);

bool menuOwnFilesFound(void) {
	return sys().useNitroFS();
}

void menuOwnFilesMissingScreen(void) {
	const char *path = ownSrldrPath(sys().isRunFromSD());
	logPrint("Menu files not found (no NitroFS): expected %s\n", path);

	// Same screen as "FAT init failed!": the menu's fonts are among the
	// missing files, so only the built-in text console can speak.
#ifdef START_PICTURE
	startPictureOff();
#endif
	REG_MASTER_BRIGHT = 0;
	REG_MASTER_BRIGHT_SUB = 0;
	videoSetMode(MODE_0_2D); // top screen on, no layers: plain black, not "display off" white
	BG_PALETTE[0] = 0;
	consoleDemoInit();
	const char *name = strrchr(path, '/') + 1; // folder, then file: each fits a line
	iprintf("Porchlight is missing a file:\n\n%.*s\n%s\n\n", (int)(name - path), path, name);
	iprintf("Run Porchlight Setup\non a computer.");
	stop();
}
