#include <nds.h>
#include <stdio.h>
#include <maxmod9.h>
#include "common/legacyFifoCompat.h"


// #include "autoboot.h"
#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "common/flashcard.h"
#include "common/tonccpy.h"
#include "graphics/fontHandler.h"
#include "graphics/navSheetLayout.h"
#include "graphics/themeCircle.h"
// #include "graphics/ThemeTextures.h"
#include "language.h"
#include "pages/pageAsk.h"
#include "sound.h"
#include "navInput.h"
#include "common/powerTapReply.h"
#ifdef HOME_GUEST
#include "homeGuest/menuHome.h"
#include "homeEnding.h"
void homeSoundLidPause();
#endif
#if MENU_POWER_TAP_REPLY
#include "navPowerReply.h"
#endif

extern u16* colorTable;

extern const char *unlaunchAutoLoadID;
extern char unlaunchDevicePath[256];
extern void unlaunchSetHiyaBoot();

extern bool boxArtColorDeband;
extern volatile u32 vblankCount;
extern bool rocketVideo_playVideo;
extern bool showdialogbox;
extern float dbox_Ypos;
extern bool fadeType;
extern int screenBrightness;

static int timeTillChangeToNonExtendedImage = 0;
static bool showNonExtendedImage = false;

void checkSdEject(void) {
#ifdef HOME_GUEST
	// While a game is held, Home takes over no screen: a card pulled then is the loader's to answer (its card service
	// reports the reads that fail). Once the game is closed and Home stays, Home is the menu, and says it as the menu does.
	if (!ms().sdRemoveDetect) return;
	// Home's letters come from the card as they are drawn. This page's are fetched while it is there, and kept: one a pass, from the
	// third second of Home on (its opening has the card to itself), never during a scene.
	static size_t letter = 0;
	static int text = 0;
	static u32 opened = 0;
	if (text < 2 && !homeMenuPreparing() && !homeEndingRuns()) {
		if (!opened) opened = vblankCount | 1;
		else if (vblankCount - opened > 120) {
			if (fontKeepLetter(text ? STR_REINSERT_SD_CARD : STR_SD_WAS_REMOVED, letter)) ++letter; else { letter = 0; ++text; }
		}
	}
	if (!homeMenuStayed() || !homeMenuCardGone()) return;
	showNonExtendedImage = true;
	homeMenuPowerTaken();   // a tap from before is not meant for this page
	homeSoundLidPause();    // the music's file is out of reach
#else
	if (!ms().sdRemoveDetect) return;

	if (sys().sdStatus() == SystemDetails::ESDStatus::SDOk || !isDSiMode() || !sdFound()) {
		if (!showNonExtendedImage) {
			timeTillChangeToNonExtendedImage++;
			if (timeTillChangeToNonExtendedImage > 10) {
				showNonExtendedImage = true;
			}
		}
		return;
	}
#endif

	// The SD card is actually gone and this function is about to take over
	// the pad in the wait loop below, so this is where it hands the key
	// catcher over - not unconditionally at the top of the function, where
	// it ran on every single frame (this function is called from
	// bgOperations()) and threw away banked A/B presses even on ordinary
	// frames where the card was never touched.
	navKeyCatcherResync();

#ifdef START_PICTURE
	startPictureOver();
#endif
#ifndef HOME_GUEST
	themeCircleOver();
#endif
#ifdef WIDE_TILES
	// Over a row that stands: the page's letters are kept (language.cpp), its pictures are part of the program. Nothing here reads the card, and nothing
	// else goes on. In any other state, and without memory, the screen below.
	if (showNonExtendedImage && fadeType && screenBrightness == 0 && !showdialogbox && ms().theme == TWLSettings::EThemeDSi) {
		TilePages::drop();
		snd().stopStream();
		mmEffectCancelAll();
		auto page = pageSay(Say::CardOut);
		if (page) page->icon = -1;
		if (page && TilePages::open(std::move(page))) while (TilePages::pass()) {
			swiWaitForVBlank();
#if MENU_POWER_TAP_REPLY && !defined(HOME_GUEST)
			powerReplyDeadEnd();
#endif
		}
	}
#endif
	// Show "SD removed" screen
	fadeType = true;		// also before the menu's first page: it would fade out again, or stay under the start's colour
	screenBrightness = 0;
	boxArtColorDeband = false;
	rocketVideo_playVideo = false;
	
	if (showdialogbox) {
		showdialogbox = false;
		dbox_Ypos = 192;
	}
#ifndef HOME_GUEST
	snd().stopStream();
	mmEffectCancelAll();
#endif

	videoSetMode(MODE_0_2D | DISPLAY_BG2_ACTIVE);	// the text's layer, made of tiles (graphics/draw2d.cpp: d2VideoLayers), and nothing else
	videoSetModeSub(MODE_0_2D);

#ifndef HOME_GUEST   // (Home never fades with it)
	REG_BLDY = 0;
#endif

	// Change to white text palette
	u16 palette[] = {
		0x0000,
		0xB9CE,
		0xD6B5,
		0xFFFF,
	};
	if (colorTable) {
		for (int i = 0; i < 4; i++) {
			palette[i] = colorTable[palette[i] % 0x8000];
		}
	}
	tonccpy(BG_PALETTE, palette, sizeof(palette));
	tonccpy(BG_PALETTE_SUB, palette, sizeof(palette));

	clearText();

	if (showNonExtendedImage) {
		printLarge(false, 0, 45, STR_SD_WAS_REMOVED, Alignment::center);
		// Its own line breaks are for a font they fit in. In a wider one every line broke once more, and single words stood alone.
		std::u16string says = FontGraphic::utf8to16(STR_REINSERT_SD_CARD);
		int widest = 0;
		for (size_t at = 0, end; at < says.size(); at = end + 1) {
			end = std::min(says.find(u'\n', at), says.size());
			widest = std::max(widest, calcLargeFontWidth(std::u16string_view(says).substr(at, end - at)));
		}
		constexpr int Room = NavSheet::Right - NavSheet::Left - 2;
		if (widest > Room) {
			says = NavSheet::reflow(says);
			// Broken at its words, as narrow as the same number of lines allows: no last line of one word. Without words (0 lines): the printer breaks it.
			const auto broken = [&](int room, std::u16string &out) {
				out = says;
				int lines = 1;
				for (size_t from = 0, space = says.npos, at = 0; at <= says.size(); ++at) {
					if (at < says.size() && says[at] != u' ') continue;
					if (calcLargeFontWidth(std::u16string_view(says).substr(from, at - from)) > room) {
						if (space == says.npos) return 0;
						out[space] = u'\n';
						from = space + 1;
						++lines;
						if (calcLargeFontWidth(std::u16string_view(says).substr(from, at - from)) > room) return 0;
					}
					space = at;
				}
				return lines;
			};
			std::u16string best, next;
			if (const int lines = broken(Room, best)) {
				for (int room = Room - 4; room > 80 && broken(room, next) == lines; room -= 4) best = next;
				says = best;
			}
		}
		printLarge(false, 0, 75, says, Alignment::center);
	} else {
		printLarge(false, 0, 37, STR_ERROR_HAS_OCCURRED, Alignment::center);
		printSmall(false, 0, 67, STR_DISABLE_SD_REMOVAL_CHECK, Alignment::center);
	}

	fitDialogText(); // this full-screen error deliberately has no sliding sheet
	updateText(false);

	while (1) {
		// Currently not working
		/*scanKeys();
		if (keysDown() & KEY_B) {
			if (ms().consoleModel < 2 && ms().launcherApp != -1) {
				memcpy((u8*)0x02000800, unlaunchAutoLoadID, 12);
				*(u16*)(0x0200080C) = 0x3F0;		// Unlaunch Length for CRC16 (fixed, must be 3F0h)
				*(u16*)(0x0200080E) = 0;			// Unlaunch CRC16 (empty)
				*(u32*)(0x02000810) = (BIT(0) | BIT(1));		// Load the title at 2000838h
																// Use colors 2000814h
				*(u16*)(0x02000814) = 0x7FFF;		// Unlaunch Upper screen BG color (0..7FFFh)
				*(u16*)(0x02000816) = 0x7FFF;		// Unlaunch Lower screen BG color (0..7FFFh)
				memset((u8*)0x02000818, 0, 0x20+0x208+0x1C0);		// Unlaunch Reserved (zero)
				int i2 = 0;
				for (int i = 0; i < (int)sizeof(unlaunchDevicePath); i++) {
					*(u8*)(0x02000838+i2) = unlaunchDevicePath[i];		// Unlaunch Device:/Path/Filename.ext (16bit Unicode,end by 0000h)
					i2 += 2;
				}
				while (*(u16*)(0x0200080E) == 0) {	// Keep running, so that CRC16 isn't 0
					*(u16*)(0x0200080E) = swiCRC16(0xFFFF, (void*)0x02000810, 0x3F0);		// Unlaunch CRC16
				}
			} 
			fifoSendValue32(FIFO_USER_02, 1);	// ReturntoDSiMenu
			swiWaitForVBlank();
		}
		if (sys().sdStatus() == SystemDetails::ESDStatus::SDInserted && !sys().arm7SCFGLocked()) {
			if (ms().consoleModel < 2) {
				unlaunchSetHiyaBoot();
			}
			memcpy((u32*)0x02000300, autoboot_bin, 0x020);
			fifoSendValue32(FIFO_USER_02, 1);	// ReturntoDSiMenu
			swiWaitForVBlank();
		}*/
		swiWaitForVBlank();
#ifdef HOME_GUEST
		if (homeMenuPowerTaken()) homeMenuClose();   // a reset, as in the menu: the loader's Close
#elif MENU_POWER_TAP_REPLY
		powerReplyDeadEnd();   // the card is gone: a POWER tap resets, as it always did
#endif
	}
}
