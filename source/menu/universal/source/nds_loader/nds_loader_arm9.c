// Modern-toolchain note: io_dldi_data/dldiGetInternal() declarations
// (dldiInternal.h) - see that header's own comment.
#include "common/porchLaunch.h"
#include "common/dldiInternal.h"
#include "common/launchSteps.h"
/*-----------------------------------------------------------------
 Copyright (C) 2005 - 2010
	Michael "Chishm" Chisholm
	Dave "WinterMute" Murphy

 This program is free software; you can redistribute it and/or
 modify it under the terms of the GNU General Public License
 as published by the Free Software Foundation; either version 2
 of the License, or (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

------------------------------------------------------------------*/
#include <stdio.h>
#include <string.h>
#include <nds.h>
#include <calico/nds/mm_env.h>
#include <nds/arm9/dldi.h>
#include "common/resetCompat.h"
#include <sys/stat.h>
#include <limits.h>

#include <unistd.h>
#include <fat.h>

#include "common/tonccpy.h"
#include "load_bin.h"

#ifndef _NO_BOOTSTUB_
struct __my_bootstub {
	u64	bootsig;
	VoidFn arm9reboot;
	VoidFn arm7reboot;
	u32 bootaddr;
	u32 bootsize;
};

#include "bootstub_bin.h"
#endif

#include "common/nds_loader_arm9.h"
#define LCDC_BANK_C (u16*)0x06848000
#define STORED_FILE_CLUSTER (*(((u32*)LCDC_BANK_C) + 1))
#define INIT_DISC (*(((u32*)LCDC_BANK_C) + 2))
#define WANT_TO_PATCH_DLDI (*(((u32*)LCDC_BANK_C) + 3))

// ---------------------------------------------------------------------------
// Keys held at a hand-off never reach the next program's own start-up keys.
//
// What reads the pad the moment the console is handed over: nds-bootstrap's
// ARM7, as it starts a game - B held turns its crash screen off for five titles
// (bootloaderi arm7 main.arm7.c, supportsExceptionHandler()), and L+R+DOWN+A
// writes 16 or 32 MB of RAM to the SD card before the game starts - and
// Unlaunch, which reads its own hotkeys on the reboot that launches DSiWare.
// The menu had one of its own as well (B, X, Y, LEFT or RIGHT held at an
// nds-bootstrap launch silently set that game's memory-protection patch); it is
// gone (romsel_dsimenutheme main.cpp).
//
// So the menu does not let go of the console while a button is down. A normal
// launch never waits here: the A that started it was let go long before the
// lead-in and the launch preparation ended, so this returns on its first look.
// Only a key still held waits, until it is let go - for at most
// LAUNCH_KEYS_UP_MAX_FRAMES, so a stuck button delays a launch by 3 s instead of
// hanging it. A key held that long past a launch is deliberate, which is the
// only way nds-bootstrap's own debug keys should ever be reached. The pen and
// the lid are not buttons. tools/host-tests/launch_keys_up_test.py.
#define LAUNCH_BUTTONS (KEY_A | KEY_B | KEY_SELECT | KEY_START | KEY_RIGHT | KEY_LEFT | KEY_UP | KEY_DOWN | KEY_R | KEY_L | KEY_X | KEY_Y)
#define LAUNCH_KEYS_UP_MAX_FRAMES 180
void launchWaitForKeysUp(void) {
	for (int frame = 0; frame < LAUNCH_KEYS_UP_MAX_FRAMES; frame++) {
		if (!(keysCurrent() & LAUNCH_BUTTONS)) return;
		swiWaitForVBlank();
	}
}


/*
	b	startUp

storedFileCluster:
	.word	0x0FFFFFFF		@ default BOOT.NDS
initDisc:
	.word	0x00000001		@ init the disc by default
wantToPatchDLDI:
	.word	0x00000001		@ by default patch the DLDI section of the loaded NDS
@ Used for passing arguments to the loaded app
argStart:
	.word	_end - _start
argSize:
	.word	0x00000000
dldiOffset:
	.word	_dldi_start - _start
dsiSD:
	.word	0
dsiMode:
	.word	0
*/

#define STORED_FILE_CLUSTER_OFFSET 4
#define INIT_DISC_OFFSET 8
#define WANT_TO_PATCH_DLDI_OFFSET 12
#define ARG_START_OFFSET 16
#define ARG_SIZE_OFFSET 20
#define HAVE_DSISD_OFFSET 28
#define DSIMODE_OFFSET 32
#define CLEAR_MASTER_BRIGHT_OFFSET 36
#define DSMODE_SWITCH_OFFSET 40
#define LOADFROMRAM_OFFSET 44
#define LANGUAGE_OFFSET 48
#define TSC_TGDS_OFFSET 52
#define KEEP_FROM_OFFSET 56
#define KEEP_TO_OFFSET 60
#define SOUND_OFFSET 64
#define LOADER_NEXT_OFFSET 68


typedef signed int addr_t;
typedef unsigned char data_t;

#define FIX_ALL	0x01
#define FIX_GLUE	0x02
#define FIX_GOT	0x04
#define FIX_BSS	0x08

enum DldiOffsets {
	DO_magicString = 0x00,			// "\xED\xA5\x8D\xBF Chishm"
	DO_magicToken = 0x00,			// 0xBF8DA5ED
	DO_magicShortString = 0x04,		// " Chishm"
	DO_version = 0x0C,
	DO_driverSize = 0x0D,
	DO_fixSections = 0x0E,
	DO_allocatedSpace = 0x0F,

	DO_friendlyName = 0x10,

	DO_text_start = 0x40,			// Data start
	DO_data_end = 0x44,				// Data end
	DO_glue_start = 0x48,			// Interworking glue start	-- Needs address fixing
	DO_glue_end = 0x4C,				// Interworking glue end
	DO_got_start = 0x50,			// GOT start					-- Needs address fixing
	DO_got_end = 0x54,				// GOT end
	DO_bss_start = 0x58,			// bss start					-- Needs setting to zero
	DO_bss_end = 0x5C,				// bss end

	// IO_INTERFACE data
	DO_ioType = 0x60,
	DO_features = 0x64,
	DO_startup = 0x68,
	DO_isInserted = 0x6C,
	DO_readSectors = 0x70,
	DO_writeSectors = 0x74,
	DO_clearStatus = 0x78,
	DO_shutdown = 0x7C,
	DO_code = 0x80
};

static addr_t readAddr (data_t *mem, addr_t offset) {
	return ((addr_t*)mem)[offset/sizeof(addr_t)];
}

static void writeAddr (data_t *mem, addr_t offset, addr_t value) {
	((addr_t*)mem)[offset/sizeof(addr_t)] = value;
}

/* static addr_t quickFind (const data_t* data, const data_t* search, size_t dataLen, size_t searchLen) {
	const int* dataChunk = (const int*) data;
	int searchChunk = ((const int*)search)[0];
	addr_t i;
	addr_t dataChunkEnd = (addr_t)(dataLen / sizeof(int));

	for ( i = 0; i < dataChunkEnd; i++) {
		if (dataChunk[i] == searchChunk) {
			if ((i*sizeof(int) + searchLen) > dataLen) {
				return -1;
			}
			if (memcmp (&data[i*sizeof(int)], search, searchLen) == 0) {
				return i*sizeof(int);
			}
		}
	}

	return -1;
} */

// Normal DLDI uses "\xED\xA5\x8D\xBF Chishm"
// Bootloader string is different to avoid being patched
// static const data_t dldiMagicLoaderString[] = "\xEE\xA5\x8D\xBF Chishm";	// Different to a normal DLDI file

#define DEVICE_TYPE_DLDI 0x49444C44

static bool dldiPatchLoader (void)
{
	data_t *pDH = (data_t*)(io_dldi_data);

	data_t *pAH = (data_t*)0x02FF8000;

	if (*((u32*)(pDH + DO_ioType)) == DEVICE_TYPE_DLDI) {
		// No DLDI patch
		return false;
	}

	if (*(u32*)0x02FF8004 == 0x69684320 || *(u32*)0x02FF8000 == 0x53535A4C) {
		return true; // Existing or compressed DLDI file is already in place
	}

	size_t dldiFileSize = 1 << pDH[DO_driverSize];
	tonccpy (pAH, pDH, (dldiFileSize > 0x4000) ? 0x4000 : dldiFileSize);

	return true;
}

static const void* sceneFor = NULL;	// the next runNdsFile() takes it
static const void* scenePlayer = NULL;
static u32 sceneBytes = 0;
static const void* sceneSound = NULL;
static u32 keepFrom = 0, keepTo = 0;	// main memory the boot helper leaves alone

void launchKeepsMemory(u32 from, u32 to) {
	keepFrom = from;
	keepTo = to;
}

static bool memoryLeft = false;	// a game that waits comes: its own memory comes over the lowest 2.5 MB (bootloader_menu/source/boot.c clearOnce)

void launchLeavesMemory(bool so) {
	memoryLeft = so;
}

void launchWithScene(const void* player, u32 bytes, const void* sound) {
	sceneFor = player;
	sceneBytes = bytes;
	sceneSound = sound;
}

int runNds (const void* loader, u32 loaderSize, u32 cluster, bool initDisc, bool dldiPatchNds, bool loadFromRam, const char* filename, int argc, const char** argv, bool clearMasterBright, bool dsModeSwitch, bool lockScfg, bool boostCpu, bool boostVram, bool tscTgds, int language)
{
	char* argStart;
	u16* argData;
	u16 argTempVal = 0;
	int argSize;
	const char* argChar;

	// The last moment the menu owns the console: nothing held reaches the
	// program it hands over to (launchWaitForKeysUp() says why).
	launchWaitForKeysUp();
	// From here the loader owns IRQs/VRAM; a return is not a recoverable menu.
	launchCommit();
	irqDisable(IRQ_ALL);

	// Direct CPU access to VRAM bank C
	VRAM_C_CR = VRAM_ENABLE | VRAM_C_LCD;
	// Load the loader/patcher into the correct address
	tonccpy (LCDC_BANK_C, loader, loaderSize);
	toncset (LCDC_BANK_C+loaderSize, 0, 0x18000-loaderSize);

	// Set the parameters for the loader
	// STORED_FILE_CLUSTER = cluster;
	writeAddr ((data_t*) LCDC_BANK_C, STORED_FILE_CLUSTER_OFFSET, cluster);
	// INIT_DISC = initDisc;
	writeAddr ((data_t*) LCDC_BANK_C, INIT_DISC_OFFSET, initDisc);

	writeAddr ((data_t*) LCDC_BANK_C, DSIMODE_OFFSET, isDSiMode());
	if (filename[0]=='s' && filename[1]=='d') {
		writeAddr ((data_t*) LCDC_BANK_C, HAVE_DSISD_OFFSET, 1);
	}

	writeAddr ((data_t*) LCDC_BANK_C, CLEAR_MASTER_BRIGHT_OFFSET, clearMasterBright);
	if (isDSiMode()) {
		writeAddr ((data_t*) LCDC_BANK_C, DSMODE_SWITCH_OFFSET, dsModeSwitch);
	}
	writeAddr ((data_t*) LCDC_BANK_C, LOADFROMRAM_OFFSET, loadFromRam);
	writeAddr ((data_t*) LCDC_BANK_C, LANGUAGE_OFFSET, language);
	writeAddr ((data_t*) LCDC_BANK_C, TSC_TGDS_OFFSET, tscTgds);
	const bool scene = scenePlayer && clearMasterBright && !dsModeSwitch;
	if (scene && sceneSound) writeAddr ((data_t*) LCDC_BANK_C, SOUND_OFFSET, true);
	if (scenePlayer && isDSiMode() && !dsModeSwitch && !loadFromRam) {	// only the loader knows what to do with it
		writeAddr ((data_t*) LCDC_BANK_C, KEEP_FROM_OFFSET, keepFrom);
		writeAddr ((data_t*) LCDC_BANK_C, KEEP_TO_OFFSET, keepTo);
		// Its code begins where its first instruction jumps to; an older helper has it here already, and clears everything itself
		const u32 jump = readAddr ((data_t*) LCDC_BANK_C, 0);
		if (scene && jump >> 24 == 0xEA && 8 + (jump & 0xFFFFFF) * 4 > LOADER_NEXT_OFFSET) writeAddr ((data_t*) LCDC_BANK_C, LOADER_NEXT_OFFSET, memoryLeft ? 2 : 1);
	}

	// WANT_TO_PATCH_DLDI = dldiPatchNds;
	writeAddr ((data_t*) LCDC_BANK_C, WANT_TO_PATCH_DLDI_OFFSET, dldiPatchNds);
	// Give arguments to loader
	argStart = (char*)LCDC_BANK_C + readAddr((data_t*)LCDC_BANK_C, ARG_START_OFFSET);
	argStart = (char*)(((int)argStart + 3) & ~3);	// Align to word
	argData = (u16*)argStart;
	argSize = 0;

	for (; argc > 0 && *argv; ++argv, --argc) {
		for (argChar = *argv; *argChar != 0; ++argChar, ++argSize) {
			if (argSize & 1) {
				argTempVal |= (*argChar) << 8;
				*argData = argTempVal;
				++argData;
			} else {
				argTempVal = *argChar;
			}
		}
		if (argSize & 1) {
			*argData = argTempVal;
			++argData;
		}
		argTempVal = 0;
		++argSize;
	}
	*argData = argTempVal;

	writeAddr ((data_t*) LCDC_BANK_C, ARG_START_OFFSET, (addr_t)argStart - (addr_t)LCDC_BANK_C);
	writeAddr ((data_t*) LCDC_BANK_C, ARG_SIZE_OFFSET, argSize);


	if (dldiPatchNds) {
		// Patch the loader with a DLDI for the card
		if (!dldiPatchLoader ()) {
			return 3;
		}
	}

	irqDisable(IRQ_ALL);

	if (REG_SCFG_EXT != 0 && dsModeSwitch) {
		tonccpy((u32*)0x023F4000, (u32*)0x02FF4000, 0x8000); // Relocate data to 4MB RAM area

		if (!boostCpu) {
			REG_SCFG_CLK = 0x80;
		}
		if (lockScfg) {
			REG_SCFG_EXT = (boostVram ? 0x03002000 : 0x03000000);		// 4MB memory mode, and lock SCFG
		} else {
			REG_SCFG_EXT = (boostVram ? 0x83002000 : 0x83000000);		// 4MB memory mode
		}
	}

	// Give the VRAM to the ARM7
	VRAM_C_CR = VRAM_ENABLE | VRAM_C_ARM7_0x06000000;
	// Reset into a passme loop
	REG_EXMEMCNT |= ARM7_OWNS_ROM | ARM7_OWNS_CARD;
	*((vu32*)0x02FFFFFC) = 0;
	*((vu32*)0x02FFFE04) = (u32)0xE59FF018;
	*((vu32*)0x02FFFE24) = (u32)0x02FFFE04;

	resetARM7(0x06008000);

	if (scene)
		sceneSoftReset(scenePlayer, sceneBytes, sceneSound);
	swiSoftReset();
	return true;
}

bool runNds9 (const char* filename, bool dsModeSwitch) {
	if (isDSiMode() || (io_dldi_data->disc.features & FEATURE_SLOT_GBA)) return false;
	const bool isDSi = (REG_SCFG_EXT != 0);

	if (isDSi) {
		if (dsModeSwitch) return false;
	} else {
		return false;
	}

	FILE* ndsFile = fopen(filename, "rb");
	if (!ndsFile) return false;
	fseek(ndsFile, 0, SEEK_SET);
	fread(__DSiHeader, 1, 0x1000, ndsFile);
	if (__DSiHeader->ndshdr.arm9binarySize > 0x380000 || __DSiHeader->ndshdr.arm7binarySize > 0x80000) {	// no room there
		fclose(ndsFile);
		return false;
	}
	fseek(ndsFile, __DSiHeader->ndshdr.arm9romOffset, SEEK_SET);
	fread((void*)0x02800000, 1, __DSiHeader->ndshdr.arm9binarySize, ndsFile);
	fseek(ndsFile, __DSiHeader->ndshdr.arm7romOffset, SEEK_SET);
	fread((void*)0x02B80000, 1, __DSiHeader->ndshdr.arm7binarySize, ndsFile);
	fclose(ndsFile);

	return true;
}

int runUnlaunchDsi (const char* filename, u32 sector) {
	// Quiesce before this second, separate launch-preparation path. Its
	// validation failures below are recoverable; runNds seals hardware takeover.
	// It loads and later jumps to a different ARM9/ARM7 binary pair
	// than runNdsFile()'s own, reached directly from runNdsFile() before
	// its own quiesce call - not covered by it.
	launchBegin();
	porchLaunchBegins();
	if (launchRefused())
		return launchFailed(LAUNCH_REFUSED); // nothing was handed over
	FILE* ndsFile = fopen(filename, "rb");
	if (!ndsFile) return launchFailed(4);
	fseek(ndsFile, 0, SEEK_SET);
	fread(__DSiHeader, 1, 0x1000, ndsFile);
	if (__DSiHeader->ndshdr.arm9binarySize > 0x380000 || __DSiHeader->ndshdr.arm7binarySize > 0x80000) {	// no room there
		fclose(ndsFile);
		return launchFailed(4);
	}
	fseek(ndsFile, __DSiHeader->ndshdr.arm9romOffset, SEEK_SET);
	fread((void*)0x02800000, 1, __DSiHeader->ndshdr.arm9binarySize, ndsFile);
	fseek(ndsFile, __DSiHeader->ndshdr.arm7romOffset, SEEK_SET);
	fread((void*)0x02B80000, 1, __DSiHeader->ndshdr.arm7binarySize, ndsFile);
	fclose(ndsFile);

	extern int *removeLauncherPatchesPtr;
	if (!removeLauncherPatchesPtr)
		return launchFailed(10);

	char ver19String[3];
	tonccpy(ver19String, (char*)0x0280A591, 3);
	char ver20String[3];
	tonccpy(ver20String, (char*)0x0280A616, 3);

	// Patch out splash and sound disable patches
	if (*removeLauncherPatchesPtr == 0) { // 'Off', change launcher TID to block all patches
		const char newID[3] = {'S','A','N'};

		if (memcmp(ver19String, "1.9", 3) == 0) {
			tonccpy((char*)0x02806E74, newID, 3);
		} else if (memcmp(ver20String, "2.0", 3) == 0) {
			tonccpy((char*)0x02806E91, newID, 3);
		} else {
			return launchFailed(11);
		}
	} else if(*removeLauncherPatchesPtr == 2) { // 'Default', just remove the sound/splash patches
		void *patchSection = (void *)0x02804580;
		const long patchSectionSize = 0x67FD;
		const u32 sanityCheck = 0x00931C10; // First word of the section we're about to patch

		if (memcmp(ver20String, "2.0", 3) != 0)
			return launchFailed(11);

		FILE *patch = fopen("nitro:/unlaunch-patch.bin", "rb");
		if (!patch)
			return launchFailed(12);

		fseek(patch, 0, SEEK_END);
		long size = ftell(patch);
		fseek(patch, 0, SEEK_SET);

		if (size > patchSectionSize) { // Ensure the patch isn't too big
			fclose(patch);
			return launchFailed(13);
		} else if(*(u32 *)patchSection != sanityCheck) { // Something's up
			fclose(patch);
			return launchFailed(14);
		}

		toncset(patchSection, 0, patchSectionSize);
		if (fread(patchSection, 1, size, patch) != size) {
			fclose(patch);
			return launchFailed(15);
		}

		fclose(patch);
	}

	extern const char *charUnlaunchBg;
	char bgPath[256];
	snprintf(bgPath, sizeof(bgPath), "sd:/_nds/TWiLightMenu/unlaunch/backgrounds/%s", charUnlaunchBg);

	FILE* gifFile = fopen(bgPath, "rb");
	long fsize = 0;
	if (gifFile) {
		fseek(gifFile, 0, SEEK_END);
		fsize = ftell(gifFile); // Get file size
	}

	if (fsize > 0 && fsize <= 0x3C70) {
		// Check GIF
		u16 gifWidth;
		u16 gifHeight;
		fseek(gifFile, 6, SEEK_SET);
		fread(&gifWidth, 1, sizeof(u16), gifFile);
		fread(&gifHeight, 1, sizeof(u16), gifFile);

		if (gifWidth == 256 && gifHeight == 192) {
			// Replace Unlaunch background with custom one

			const u32 gifSignatureStart = 0x38464947;
			const u32 gifSignatureEnd = 0x3B000044;

			u32 iEnd = 0;
			for (u32 i = 0x02800000; i < 0x02810000; i += 4) {
				iEnd = i+0x3C6C;
				if (*(u32*)i == gifSignatureStart && *(u32*)iEnd == gifSignatureEnd) {
					fseek(gifFile, 0, SEEK_SET);
					fread((void*)i, 1, 0x3C70, gifFile);
					break;
				}
			}
		}
		fclose(gifFile);
	}

	return runNds (load_bin, load_bin_size, sector, true, false, true, filename, 0, NULL, true, false, false, true, true, false, -1);
}

// A program can only be handed the console when all of it is there: a file cut off, or another with the name of one, is a black
// screen that only the power button leaves. Both halves have to lie in the file (a last sector left away is let through).
static bool programWhole(const char* filename) {
	u32 head[0x40 / 4];	// 0x20: where the ARM9's half stands, 0x2C: its size; 0x30, 0x3C: the ARM7's
	FILE* file = fopen(filename, "rb");
	if (!file) return false;	// a folder too
	bool whole = fread(head, sizeof(head), 1, file) == 1 && fseek(file, 0, SEEK_END) == 0;
	const u32 end = whole ? (u32)ftell(file) + 0x200 : 0;
	fclose(file);
	for (int i = 0x20 / 4; whole && i <= 0x30 / 4; i += 4)
		whole = head[i] != 0 && head[i + 3] != 0 && head[i] <= end && head[i + 3] <= end - head[i];
	return whole;
}

int runNdsFile (const char* filename, int argc, const char** argv, bool isRunFromSD, bool dldiPatchNds, bool clearMasterBright, bool dsModeSwitch, bool boostCpu, bool boostVram, bool tscTgds, int language) {
	struct stat st;
	char filePath[PATH_MAX];
	int pathLen;
	const char* args[1];

	scenePlayer = sceneFor;
	sceneFor = NULL;

	if (stat (filename, &st) < 0) {
		return 1;
	}
	if (!programWhole(filename)) {	// as it was asked for: below the name can become another
		return 4;
	}

	if (argc <= 0 || !argv) {
		// Construct a command line if we weren't supplied with one
		if (!getcwd (filePath, PATH_MAX)) {
			return 2;
		}
		pathLen = strlen (filePath);
		strcpy (filePath + pathLen, filename);
		args[0] = filePath;
		argv = args;
	}

	if (strncmp(filename, "sd", 2) != 0 && strncmp(filename, "fat", 3) != 0) {
		filename = argv[0];
	}

	const bool havedsiSD = (access("sd:/", F_OK) == 0);

	if (REG_SCFG_EXT != 0 && havedsiSD) {
		// Check for Unlaunch
		char gameTitle[0xC] = {0};
		FILE* ndsFile = fopen(filename, "rb");
		if (ndsFile) {
			fread(&gameTitle, 1, 0xC, ndsFile);
			fclose(ndsFile);
		}

		if (memcmp(gameTitle, "UNLAUNCH.DSI", 0xC) == 0) {
			return runUnlaunchDsi (filename, st.st_ino);
		}
	}

	bool lockScfg = (strncmp(filename, "fat:/_nds/GBARunner2", 20) != 0
					&& strncmp(filename, "fat:/_nds/TWiLightMenu/emulators/gameyob", 40) != 0);

	// Quiesce networking before launch preparation. The real point-of-no-return
	// is runNds()'s IRQ/VRAM takeover; preparation failures below can recover.
	// This boundary is shared by launch paths (game/PICtochat/DLPlay/
	// Unlaunch alike all funnel through runNdsFile(); the Unlaunch branch
	// above returns earlier via runUnlaunchDsi(), which does not use this
	// function's own ARM7 handoff and is a separate concern) - quiesce
	// here, once, rather than at each of the 10+ individual call sites in
	// fileBrowse.cpp, so no launch path can be missed. Placed after the
	// validation above (stat/Unlaunch check) so a failed/rejected launch
	// attempt does not needlessly drop a live session.
	launchBegin();
	porchLaunchBegins();
	if (launchRefused())
		return launchFailed(LAUNCH_REFUSED); // nothing was handed over
	bool loadFromRam = runNds9(filename, dsModeSwitch);

	#ifndef _NO_BOOTSTUB_
	if (!installBootStub(havedsiSD, isRunFromSD, dsModeSwitch)) {
		return launchFailed(5); // Bootstub too small; no hardware takeover.
	}
	#endif

	return runNds (load_bin, load_bin_size, st.st_ino, true, (dldiPatchNds && memcmp(io_dldi_data->iface_name, "Default", 7) != 0), loadFromRam, filename, argc, argv, clearMasterBright, dsModeSwitch, lockScfg, boostCpu, boostVram, tscTgds, language);
}

/*
	b	startUp

storedFileCluster:
	.word	0x0FFFFFFF		@ default BOOT.NDS
initDisc:
	.word	0x00000001		@ init the disc by default
wantToPatchDLDI:
	.word	0x00000001		@ by default patch the DLDI section of the loaded NDS
@ Used for passing arguments to the loaded app
argStart:
	.word	_end - _start
argSize:
	.word	0x00000000
dldiOffset:
	.word	_dldi_start - _start
dsiSD:
	.word	0
*/

#ifndef _NO_BOOTSTUB_
bool installBootStub(const bool havedsiSD, const bool isRunFromSD, const bool dsModeSwitch) {
	// The heap limit is live Calico ARM7 memory. Use its reserved bootstub area,
	// stopping before the DLDI copy at 0x02ff8000.
	const u32 bootstubBase = MM_ENV_HB_BOOTSTUB;
	const size_t capacity = 0x02ff8000 - MM_ENV_HB_BOOTSTUB;
	if (bootstub_bin_size > capacity || load_bin_size > capacity - bootstub_bin_size) {
		return false;
	}
	struct __my_bootstub *bootstub = (struct __my_bootstub *)bootstubBase;
	u32 *bootloader = (u32*)(bootstubBase + bootstub_bin_size);

	tonccpy(bootstub,bootstub_bin,bootstub_bin_size);
	tonccpy(bootloader,load_bin,load_bin_size);

	bootloader[8] = dsModeSwitch ? 0 : isDSiMode();
	if (havedsiSD && !dsModeSwitch) {
		if (memcmp(io_dldi_data->iface_name, "Default", 7) != 0) {
			dldiPatchLoader ();
		} else {
			bootloader[3] = 0; // don't dldi patch
		}
		if (isRunFromSD) {
			bootloader[7] = 1; // use internal dsi SD code
		}
	} else {
		dldiPatchLoader ();
	}
	bootstub->arm9reboot = (VoidFn)(((u32)bootstub->arm9reboot)+bootstubBase);
	bootstub->arm7reboot = (VoidFn)(((u32)bootstub->arm7reboot)+bootstubBase);
	bootstub->bootaddr += bootstubBase;
	bootstub->bootsize = load_bin_size;

	DC_FlushAll();
	return true;
}
#endif
