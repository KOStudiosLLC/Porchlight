#include "settingsgui.h"

#include "graphics/fontHandler.h"
#include "graphics/graphics.h"
#include "common/bootstrapsettings.h"
#include "common/twlmenusettings.h"
#include <variant>
#include <algorithm>
#include <nds.h>
#include <maxmod9.h>
#include "soundeffect.h"
#include "language.h"
#include "common/gbarunner2settings.h"
#include "version.h"
#include "pagePaper.h"
#include "themeGround.h"
#include "updatesPage.h"
#include "common/nds_loader_arm9.h"

extern bool closesToMenu();   // main.cpp
extern void vBlankHandler();   // graphics.cpp

// Screen offsets for scrollbar
#define CURSOR_MIN 30
#define CURSOR_MAX (SCREEN_HEIGHT - 40)
#define CURSOR_HEIGHT (CURSOR_MAX - CURSOR_MIN)

extern bool fadeType; // false = out, true = in
extern int currentTheme;
extern bool currentMacroMode;
extern bool lcdSwapped;
extern int titleDisplayLength;

// C21 (2026-09-25): the swap no longer acts on SELECT's press - that made
// SELECT+volume (the console's brightness shortcut) swap the screens too. The
// main loop decides the tap through SettingsInput::SelectTap (the menu's own
// rules: release, clean, within TapMax, one grace wait for a late brightness
// report) and calls this. B still swaps back on its press when swapped.
void SettingsGUI::swapScreens()
{
	mmEffectEx(currentTheme == 4 ? &snd().snd_saturn_launch : &snd().snd_switch);
	fadeType = false;
	for (int i = 0; i < 25; i++) {
		swiWaitForVBlank();
	}
	lcdSwap();
	lcdSwapped = !lcdSwapped;
	fadeType = true;
}

static unsigned pageFresh() { return keysDown(); }
static void pageWrong() { mmEffectEx(&snd().snd_wrong); }
static void pageSelect() { mmEffectEx(currentTheme == 4 ? &snd().snd_saturn_select : &snd().snd_select); }
static void pageLaunch() { mmEffectEx(currentTheme == 4 ? &snd().snd_saturn_launch : &snd().snd_select); }
static void pageBack() { mmEffectEx(currentTheme == 4 ? &snd().snd_saturn_back : &snd().snd_select); }
static void pageSwitch(u8 pan) {
    mm_sound_effect sound = currentTheme == 4 ? snd().snd_saturn_launch : snd().snd_switch;
    sound.panning = pan;
    mmEffectEx(&sound);
}

#include "settings/settingsControls.inc"

// The screens are out. What was changed here will not be there the next time: that is said before the menu comes.
// True: leave all the same (a card that takes nothing more would keep one here for good). False: back to the lines.
static bool notSaved()
{
	pagePaperStay(vBlankHandler);   // where the page has left already for the menu: on again, and the menu comes over white
#include "settings/settingsSaveError.inc"
	fadeType = true;
	u32 down;
	do {
		swiWaitForVBlank();
		scanKeys();
		down = keysDown();
	} while (!(down & (KEY_A | KEY_B)));
	fadeType = false;
	while (!screenAllOut()) swiWaitForVBlank();
	clearText();
	updateText(true);
	updateText(false);
	return down & KEY_A;
}

void SettingsGUI::saveAndExit(int currentTheme)
{
	_isExited = true;
	mmEffectEx(currentTheme == 4 ? &snd().snd_saturn_back : &snd().snd_back);
	// Draw in between here.
	draw();

	// Back to the menu that opened this page: out to that menu's own ground, which stays on until it is there (pagePaper.h).
	// The text lies on the page's picture, so it is their colours that go.
	themeGroundSoon();
	static u16 colours[2][256];
	bool toMenu = closesToMenu() && pagePaperClose(colours);
	fadeType = false;
	if (toMenu) {
		fifoSendValue32(FIFO_USER_01, 3); // Fade out sound
		while (!screenAllOut()) swiWaitForVBlank();
		pagePaperLeave();
	} else for (int i = 0; i < 25; i++) {
		swiWaitForVBlank();
	}
	const bool kept = ms().saveSettings(), loaders = bs().saveSettings();
	gs().saveSettings();   // GBARunner2 may not be there at all
	if (!kept || !loaders) {
		toMenu = false;
		if (!notSaved()) {   // as it was, with every change still in it
			_isExited = false;
			fifoSendValue32(FIFO_USER_01, 2); // Fade in sound
			draw();
			fadeType = true;
			return;
		}
	}
	updatesKeep();
	_isSaved = true;
	themeGroundEnd();
	if (toMenu) {
		pagePaperSound();
		mmStop();
	} else {
		draw();
		for (int i = 0; i < 30; i++)
			swiWaitForVBlank();
		snd().stopBgMusic();
	}

	if (_exitCallback != nullptr) {
		_exitCallback();
	}
}

// The updates program looks for a new version and brings the menu back itself. It comes out of black.
void SettingsGUI::toUpdates() { const char *args[] = {"sd:/_nds/TWiLightMenu/updates.srldr", "page"}; toProgram(2, args); }
void SettingsGUI::toStart() { const char *args[] = {"sd:/boot.nds"}; toProgram(1, args); }
void SettingsGUI::toProgram(int n, const char **args)
{
	extern bool fadeNight;
	_isExited = true;
	fadeNight = true;
	fadeType = false;
	snd().stopBgMusic();
	for (int i = 0; i < 30; i++) swiWaitForVBlank();
	const bool kept = ms().saveSettings(), loaders = bs().saveSettings();
	gs().saveSettings();   // as saveAndExit()
	if ((!kept || !loaders) && !notSaved()) {   // as it was, with every change still in it
		fadeNight = false;
		_isExited = false;
		draw();
		fadeType = true;
		return;
	}
	updatesKeep();
	_isSaved = true;
	themeGroundEnd();
	setBrightness(3, -16);
	runNdsFile(args[0], n, args, true, true, false, false, true, true, false, -1);
	setBrightness(3, 0);
	fadeType = true;
	while (!screenFadedIn()) swiWaitForVBlank();
	fadeNight = false;
	_isExited = false;
}
