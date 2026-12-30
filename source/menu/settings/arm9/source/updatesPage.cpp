#include "updatesPage.h"
#include "settingsgui.h"
#include "soundeffect.h"
#include "language.h"
#include "common/twlmenusettings.h"
#include "common/updatesAsked.h"
#include "graphics/fontHandler.h"
#include <maxmod9.h>
#include <nds.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

extern int currentTheme;

static void pageWrong() { mmEffectEx(&snd().snd_wrong); }
static void pageLaunch() { mmEffectEx(currentTheme == 4 ? &snd().snd_saturn_launch : &snd().snd_select); }
static void pageBack() { mmEffectEx(currentTheme == 4 ? &snd().snd_saturn_back : &snd().snd_back); }
static void keyMusic() { snd().playBgMusic(ms().settingsMusic); }
static unsigned keyFrame() { swiWaitForVBlank(); scanKeys(); return keysHeld(); }
#include "settings/settingsUpdates.inc"

namespace Updates {
static News &updatesNews() { static News news; return news; }
static void check(void) {
	if (access("sd:/_nds/TWiLightMenu/updates.srldr", F_OK)) { pageWrong(); return; }
	pageLaunch(); gui().toUpdates();
}
// It lies on the card and goes in when the console starts Porchlight. The updates program does that, for it asks first if games wait that would not come back
static void putIn(void) { if (!access("sd:/_nds/TWiLightMenu/updates.srldr", F_OK)) return check(); pageLaunch(); gui().toStart(); }
}

static int choiceWas;
void updatesKeep(void) {
	if (isDSiMode() && ms().updates != choiceWas && updatesAsked()) choiceWas = ms().updates;
}
void updatesAddPage(SettingsGUI &gui) {
	if (!isDSiMode()) return;
	choiceWas = ms().updates;
	Updates::addPage(gui);
}
