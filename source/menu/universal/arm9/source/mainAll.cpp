#ifndef _NO_MAIN_ALL

#include <nds.h>
#include "common/legacyFifoCompat.h"
#include "common/navHooks.h"
#include "common/homeGuestFixed.h"
#if CURRENT_SCREEN_MODE == 3
#include "navFileOpsMenu.h"
#include "homePaper.h"
#endif
#include "pagePaper.h"


#include <fat.h>
#include <limits.h>
#include <stdio.h>
#include <sys/stat.h>

#include <string.h>
#include <unistd.h>

#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "myDSiMode.h"

#include "my_gurumeditation.h"
#if CURRENT_SCREEN_MODE == 3
#include "navCrashRecord.h"
#ifndef HOME_GUEST
#include "coldPages.h"
#endif
#endif

bool useTwlCfg = false;

// Ported from PAlib (obsolete)
static void SetBrightness(u8 screen, s8 bright) {
	u16 mode = 1 << 14;

	if (bright < 0) {
		mode = 2 << 14;
		bright = -bright;
	}
	if (bright > 31)
		bright = 31;
	*(vu16 *)(0x0400006C + (0x1000 * screen)) = bright + mode;
}

const char* mainSrldrPath(const bool sdPath) {
	return sdPath ? "sd:/_nds/TWiLightMenu/main.srldr" : "fat:/_nds/TWiLightMenu/main.srldr";
}

// The file this program is installed as. Some boot paths start it without
// argv; its NitroFS (fonts, pictures, sounds) must then come from its own
// file, not from main.srldr, which holds another program's files.
const char* ownSrldrPath(const bool sdPath) {
#if CURRENT_SCREEN_MODE == 3
	return sdPath ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr";
#elif CURRENT_SCREEN_MODE == 1
	return sdPath ? "sd:/_nds/TWiLightMenu/settings.srldr" : "fat:/_nds/TWiLightMenu/settings.srldr";
#elif CURRENT_SCREEN_MODE == 5
	return sdPath ? "sd:/_nds/TWiLightMenu/manual.srldr" : "fat:/_nds/TWiLightMenu/manual.srldr";
#else
	return mainSrldrPath(sdPath);
#endif
}

// argv[0] names the file this program was started from. With no argv, or an
// empty one, it is looked for at its installed path instead.
const char* runningPathFor(int argc, char **argv) {
	const bool haveArgv = argc > 0 && argv && argv[0] && argv[0][0];
	// Unlaunch names a file its own way: "sdmc:/" and short names. No device here has that name.
	if (haveArgv && strncmp(argv[0], "sdmc:", 5) == 0) return ownSrldrPath(true);
	return haveArgv ? argv[0] : ownSrldrPath(isDSiMode());
}

//---------------------------------------------------------------------------------
static void stop(void) {
//---------------------------------------------------------------------------------
	while (1) {
		swiWaitForVBlank();
	}
}

#if CURRENT_SCREEN_MODE == 3 && !defined(HOME_GUEST)
// The menu's own file cannot be read whole: the words of the start program for a damaged file, on white as there.
// (That one sees a file that is too short; this one also sees a wrong byte.)
static void damaged(void) {
#ifdef START_PICTURE
	startPictureOff();
#endif
	consoleDemoInit();
	BG_PALETTE[0] = BG_PALETTE_SUB[0] = RGB15(31, 31, 31);
	BG_PALETTE_SUB[255] = 0;
	SetBrightness(0, 0);
	SetBrightness(1, 0);
	iprintf("A part of Porchlight is damaged\non this SD card:\n\nsd:/_nds/TWiLightMenu/\ndsimenu.srldr\n\n"
	        "Put it on again with Porchlight\nSetup on a computer.\n\nPress B to restart.");
	// Pressed and let go, counted from a moment with B up. The first restart request can get lost: once a second.
	while (!(REG_KEYINPUT & KEY_B)) swiWaitForVBlank();
	while (REG_KEYINPUT & KEY_B) swiWaitForVBlank();
	while (!(REG_KEYINPUT & KEY_B)) swiWaitForVBlank();
	for (int i = 0;; i++) {
		if (i % 60 == 0) fifoSendValue32(FIFO_USER_02, 1);
		swiWaitForVBlank();
	}
}
#endif

static int screenMode = CURRENT_SCREEN_MODE;

#ifdef TWLM_CONTROL_DIRTY_VRAM
// ===================================================================
// EMULATOR CONTROL BUILD ONLY - NOT PART OF THE PRODUCT.
// TWLM_CONTROL_DIRTY_VRAM is never defined by any Makefile in this
// tree; it is passed on the command line only by the two control
// builds under this packet's controls/ directory. With the define
// absent, nothing below is compiled and nothing below is linked.
//
// Purpose: reproduce, in an emulator, the one precondition an emulator
// never supplies - video memory that is NOT zero when the program
// starts. Real hardware hands the menu whatever the previous boot
// stage left behind; melonDS hands it zeros, which is why the glitch
// has never been seen there.
// ===================================================================
static void twlmControlDirtyFillVideoMemory(void) {
	// 0xF81F = opaque magenta, 0x83E0 = opaque green (RGB555, alpha bit
	// set in both). Read back as the 16-bit direct-colour bitmap the menu
	// actually configures, this is a one-pixel-wide magenta/green vertical
	// stripe covering the whole screen edge to edge, with no black
	// anywhere. No boot stage could leave that behind, so the fill itself
	// can never be mistaken for the stale-VRAM glitch under test.
	const u32 loudPattern = 0xF81F83E0;

	// systemStartup() leaves every VRAM bank disabled, so the LCDC window
	// at 0x06800000 is not writable yet. Map all nine banks there, fill,
	// then put VRAMCNT back to exactly the all-disabled state
	// systemStartup() left, so the rest of boot sees unmodified v30
	// register state and the only difference is the memory contents.
	// 0x04000247 is WRAMCNT, not a VRAM bank, and is never written here.
	vramSetBankA(VRAM_A_LCD);
	vramSetBankB(VRAM_B_LCD);
	vramSetBankC(VRAM_C_LCD);
	vramSetBankD(VRAM_D_LCD);
	vramSetBankE(VRAM_E_LCD);
	vramSetBankF(VRAM_F_LCD);
	vramSetBankG(VRAM_G_LCD);
	vramSetBankH(VRAM_H_LCD);
	vramSetBankI(VRAM_I_LCD);

	dmaFillWords(loudPattern, (void *)0x06800000, 0xA4000); // 656 KB, banks A-I
	dmaFillWords(loudPattern, (void *)0x05000000, 0x800);   // both engines' palettes
	dmaFillWords(loudPattern, (void *)0x07000000, 0x800);   // both engines' OAMs

	VRAM_A_CR = 0;
	VRAM_B_CR = 0;
	VRAM_C_CR = 0;
	VRAM_D_CR = 0;
	VRAM_E_CR = 0;
	VRAM_F_CR = 0;
	VRAM_G_CR = 0;
	VRAM_H_CR = 0;
	VRAM_I_CR = 0;
}
#endif // TWLM_CONTROL_DIRTY_VRAM

int main(int argc, char **argv) {
#if defined(HOME_GUEST) && !defined(HOME_GUEST_HELLO)
	// Built as the Home guest (make guest): the menu's own start-up on the
	// guest platform, entered by the Home supervisor while a game is paused
	// (romsel_dsimenutheme/arm9/source/homeGuest/menuHome.cpp). Nothing below
	// runs in Home: it programs hardware the paused game owns.
	extern int hgMenuHome(int argc, char **argv);
	return hgMenuHome(argc, argv);
#endif
	// overwrite reboot stub identifier
	/*extern char *fake_heap_end;
	*fake_heap_end = 0;*/

#ifdef TWLM_CONTROL_DIRTY_VRAM
	// Control builds only - see the comment on the function above.
	twlmControlDirtyFillVideoMemory();
#endif

#ifndef TWLM_CONTROL_SKIP_VRAM_CLEAR
	// Restore the startup clear of video memory that the toolchain port
	// silently dropped.
	//
	// Legacy libnds did this for us before main() ever ran: its crt0
	// called initSystem(), and initSystem() called vramDefault(), which
	// zero-fills all 656 KB of VRAM (banks A-I through the LCDC window at
	// 0x06800000), both engines' palette RAM (2 KB at 0x05000000) and both
	// engines' OAM (2 KB at 0x07000000).
	//
	// Modern libnds/Calico does not. Its systemStartup() zeroes the
	// display *registers* - DISPCNT, DISPSTAT, MASTER_BRIGHT, the BG /
	// window / blend register blocks - and disables every VRAM bank, but
	// it never writes to video *memory*. vramDefault() still ships in
	// libnds9.a, but nothing calls it any more, so it was not even being
	// linked into this program.
	//
	// That is visible on real hardware. ThemeTextures::videoSetup() turns
	// the main engine on (videoSetMode, graphics display mode with BG3
	// active) and then maps banks B/C/D to displayed backgrounds, but the
	// menu does not draw its first frame until graphicsInit(), many SD
	// reads later. For that whole window the screens show whatever the
	// previous boot stage left in VRAM. Emulators hide it because they
	// hand the program zero-filled video memory at reset.
	//
	// Called before anything in this program can map or enable a layer.
	// vramDefault() leaves banks A/B/C/D mapped to main BG / main OBJ /
	// sub BG / sub OBJ and E-I in LCDC mode; videoSetup() later sets all
	// nine banks explicitly, so that is only a transient state. It writes
	// no main-RAM address at all, so no shared-RAM word is disturbed.
#if CURRENT_SCREEN_MODE == 3 && !defined(HOME_GUEST)
	const bool paper = homePaperVram();	// Home's Switch: one colour stays on both screens (homePaper.c)
	if (!paper)
#elif CURRENT_SCREEN_MODE == 1 || CURRENT_SCREEN_MODE == 5
	const bool paper = pagePaperVram();	// the menu has opened this page: its colour stays on both screens (pagePaper.h)
	if (!paper)
#else
	constexpr bool paper = false;
#endif
	vramDefault();
#else
	constexpr bool paper = false;
#endif
#if CURRENT_SCREEN_MODE == 3
	// Both screens white from here to the first page. What runs before this program leaves them white (the title
	// program; Home's Close and Switch, which hold them white through the restart), graphicsInit() puts them to
	// white, and in between - fonts, theme, 2.9 s on a console - they were black. A dark theme says so as soon as
	// the settings are read (dsiMenuTheme).
	if (!paper) {
		SetBrightness(0, 31);
		SetBrightness(1, 31);
	}
#endif
	(void)paper;

	// legacyFifoCompatInit() as the first statement that can talk to the
	// other core (mirroring arm7/source/main.c) - lead-flagged: this
	// project's own compat shim existed but was never called, silently
	// dropping every message on every FIFO_USER_* channel. Called before
	// anything that can send, so this core's own receivers are installed
	// first. The vramDefault() above is ordered ahead of it deliberately
	// and does not weaken that invariant: it only touches video memory,
	// the VRAMCNT bytes and DMA channel 3, and neither sends nor waits on
	// anything across the PXI/FIFO boundary.
	legacyFifoCompatInit();
	myExceptionHandler();
#if CURRENT_SCREEN_MODE == 3
	// Crash records (lane G6): whether this console keeps them (and, in a
	// CRASH_TEST_KEYS debug build only, the deliberate crash).
	crashRecordArm();
#endif
	// FIFO_PM/PM_REQ_SLEEP_DISABLE (old libnds) - ARM9 used to relay this
	// sleep-disable request to ARM7 via the classic FIFO_PM channel,
	// served by stock libnds's own internal powerValueHandler (ARM7 side,
	// my_system.c). Both the classic protocol AND that internal handler
	// are gone from modern libnds/Calico (confirmed: powerValueHandler is
	// not defined anywhere in this project - it relied on stock libnds
	// providing it, which no longer does). The real modern replacement is
	// calico/nds/pm.h's pmSetSleepAllowed(), directly callable from
	// ARM9 (confirmed core-agnostic by reading the header's own #ifdef
	// ARM9 guards - this function sits outside both of them) - Calico
	// relays it to ARM7 internally, with no per-project protocol needed.
	pmSetSleepAllowed(false);

	sys().initFilesystem(runningPathFor(argc, argv));
	sys().initArm7RegStatuses();

	if (!sys().fatInitOk()) {
#ifdef START_PICTURE
		startPictureOff();
#endif
		SetBrightness(0, 0);
		SetBrightness(1, 0);
		consoleDemoInit();
		iprintf("FAT init failed!");
		stop();
	}

#if CURRENT_SCREEN_MODE == 3 && !defined(HOME_GUEST)
	// The larger half of the menu is not in the program file (romsel_dsimenutheme/arm9/start_page_ds9.ld): from here on it is there.
	if (!coldPageStart()) damaged();
#endif

#if CURRENT_SCREEN_MODE == 3
	// FEATURE: NAV_FILE_OPS_WIRING. Recovery precedes every menu writer,
	// including logInit and settings. Never allocate over unresolved damage:
	// the menu opens then, says why, and changes nothing on the card.
	if (!navFileOpsRecover()) sys().cardsReadOnly();
#endif

#if CURRENT_SCREEN_MODE == 3
	// Crash records (lane G6): a record the last crash left in RAM becomes
	// crash/crash-<n>.txt now - after the recovery above, before any other
	// writer.
	crashRecordBootCollect(sys().isRunFromSD() ? 1 : 0);
#endif

	navHookStart();

	useTwlCfg = (HG_GUEST_VALUE(dsiFeatures(), HG_TWL_SETTINGS_CAPTURED) && (*(u8*)HG_RELOC(0x02000400) != 0) && (*(u8*)HG_RELOC(0x02000401) == 0) && (*(u8*)HG_RELOC(0x02000402) == 0) && (*(u8*)HG_RELOC(0x02000404) == 0) && (*(u8*)HG_RELOC(0x02000448) != 0));

	sysSetCartOwner(BUS_OWNER_ARM9); // Allow arm9 to access GBA ROM

	ms();

	while (1) {
		switch (screenMode) {
			case 0:
				extern int titleMode(void);
				titleMode();
				break;
			case 1:
				extern int settingsMode(void);
				settingsMode();
				break;
			case 2:
				extern int dsClassicMenu(void);
				dsClassicMenu();
				break;
			case 3:
				extern int dsiMenuTheme(void);
				dsiMenuTheme();
				break;
			case 4:
				extern int r4Theme(void);
				r4Theme();
				break;
			case 5:
				extern int manualScreen(void);
				manualScreen();
				break;
			case 6:
				extern int imageViewer(void);
				imageViewer();
				break;
			case 7:
				extern int akTheme(void);
				akTheme();
				break;
		}
	}

	return 0;
}

#endif
