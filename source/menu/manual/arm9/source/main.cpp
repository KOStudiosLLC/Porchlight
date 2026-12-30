#include "common/homePageSettings.h"
#include <nds.h>
#include <nds/arm9/dldi.h>
#include <maxmod9.h>

#include <stdio.h>
#include <fat.h>
#include <sys/stat.h>
#include <limits.h>

#include <algorithm>
#include <string.h>
#include <unistd.h>

#include "graphics/graphics.h"

#include "common/systemdetails.h"
#include "common/nds_loader_arm9.h"
#include "common/twlmenusettings.h"
#include "common/flashcard.h"
#include "errorScreen.h"

#include "graphics/fontHandler.h"

#include "myDSiMode.h"
#include "common/inifile.h"
#include "common/tonccpy.h"
#include "language.h"
#include "pagePaper.h"
#include "common/legacyFifoCompat.h"
#include "common/lidSleep.h"

#include "soundbank.h"
#include "soundbank_bin.h"

struct DirEntry {
	std::string name;
	bool isDirectory;
};

struct PageLink {
	std::string dest;
	int x;
	int y;
	int w;
	int h;

	PageLink(std::string dest, int x, int y, int w, int h) : dest(dest), x(x), y(y), w(w), h(h) {}
};

bool fadeType = false;		// false = out, true = in
bool fadeSleep = false;		// the lid is shut: out is black, not white (vBlankHandler)
bool controlTopBright = true;
bool controlBottomBright = true;

// extern int bgColor1;
// extern int bgColor2;
// extern u16* colorTable;

extern bool leaveTopBarIntact;

std::vector<DirEntry> manPagesList;
std::vector<PageLink> manPageLinks;
std::string manPageTitle;

int manPageTitleX = 4;
Alignment manPageTitleAlign = Alignment::left;

int pageYpos = 0;
int pageYsize = 0;

char filePath[PATH_MAX];

mm_sound_effect snd_wrong;
mm_sound_effect snd_back;
mm_sound_effect snd_switch;

bool sortPagesPredicate(const DirEntry &lhs, const DirEntry &rhs) {
	return strcasecmp(lhs.name.c_str(), rhs.name.c_str()) < 0;
}

void loadPageList() {
	struct stat st;

	DIR *pdir = opendir(".");

	if (pdir == NULL) {
		printSmall(true, manPageTitleX, 0, "Unable to open the directory.", Alignment::center);
		updateText(true);
	} else {

		while (true) {
			DirEntry dirEntry;

			struct dirent* pent = readdir(pdir);
			if (pent == NULL) break;

			stat(pent->d_name, &st);
			dirEntry.name = pent->d_name;
			dirEntry.isDirectory = (st.st_mode & S_IFDIR) ? true : false;

			if (dirEntry.name.substr(dirEntry.name.find_last_of(".") + 1) == "gif" && dirEntry.name.substr(0, 2) != "._") {
				char path[PATH_MAX] = {0};
				getcwd(path, PATH_MAX);
				manPagesList.push_back(dirEntry);
			} else if ((dirEntry.isDirectory) && (dirEntry.name.compare(".") != 0) && (dirEntry.name.compare("..") != 0)) {
				chdir(dirEntry.name.c_str());
				loadPageList();
				chdir("..");
			}
		}
		closedir(pdir);
	}
}

void loadPageInfo(std::string pagePath) {
	manPageLinks.clear();

	CIniFile pageIni(pagePath);

	manPageTitle = pageIni.GetString("INFO","TITLE","Porchlight Manual");
	/* toncset16(BG_PALETTE_SUB + 0xF6, pageIni.GetInt("INFO","BG_COLOR_1",0x6F7B), 1);
	toncset16(BG_PALETTE_SUB + 0xF7, pageIni.GetInt("INFO","BG_COLOR_2",0x77BD), 1);
	if (colorTable) {
		BG_PALETTE_SUB[0xF6] = colorTable[BG_PALETTE_SUB[0xF6] % 0x8000];
		BG_PALETTE_SUB[0xF7] = colorTable[BG_PALETTE_SUB[0xF7] % 0x8000];
	} */

	for (int i=0;true;i++) {
		std::string link = "LINK" + std::to_string(i);
		if (pageIni.GetString(link,"DEST","NONE") == "NONE")
			break;

		manPageLinks.emplace_back(pageIni.GetString(link,"DEST","NONE"),
								  pageIni.GetInt(link,"X",0),
								  pageIni.GetInt(link,"Y",0),
								  pageIni.GetInt(link,"W",0),
								  pageIni.GetInt(link,"H",0));
	}
}

//---------------------------------------------------------------------------------
void stop (void) {
//---------------------------------------------------------------------------------
	while (1) {
		swiWaitForVBlank();
	}
}

void InitSound() {
	mmInitDefaultMem((mm_addr)soundbank_bin);

	mmLoadEffect(SFX_WRONG);
	mmLoadEffect(SFX_BACK);
	mmLoadEffect(SFX_SWITCH);

	snd_wrong = {
		{ SFX_WRONG } ,			// id
		(int)(1.0f * (1<<10)),	// rate
		0,		// handle
		255,	// volume
		128,	// panning
	};
	snd_back = {
		{ SFX_BACK } ,			// id
		(int)(1.0f * (1<<10)),	// rate
		0,		// handle
		255,	// volume
		128,	// panning
	};
	snd_switch = {
		{ SFX_SWITCH } ,			// id
		(int)(1.0f * (1<<10)),	// rate
		0,		// handle
		255,	// volume
		128,	// panning
	};
}

// The page goes, its title stays: over the pages' paper, not over white.
static void pageOut() {
	leaveTopBarIntact = true;
	fadeType = false;
	pagePaperTurn();
}

extern void vBlankHandler();   // graphics.cpp

void loadROMselect() {
	mmEffectEx(&snd_back);
	leaveTopBarIntact = false;
	// Back to the menu that opened this: out to that menu's own ground, which stays on until it is there (pagePaper.h).
	const bool toMenu = !ms().macroMode && pagePaperClose(NULL);
	fadeType = false;	// Fade out to white
	if (toMenu) {
		fifoSendValue32(FIFO_USER_01, 3); // Fade out sound
		while (!screenFadedOut()) swiWaitForVBlank();
		pagePaperLeave();
		pagePaperSound();
	} else for (int i = 0; i < 25; i++) {
		swiWaitForVBlank();
	}

	std::vector<char *> argarray;

	switch (ms().theme) {
		case TWLSettings::EThemeDSi:
		case TWLSettings::EThemeHBL:
		case TWLSettings::EThemeSaturn:
			if (!ms().showSelectMenu && !pagePaperOpened()) {   // back to the menu that opened it
				argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/mainmenu.srldr" : "fat:/_nds/TWiLightMenu/mainmenu.srldr"));
				break;
			}
			// fall through
		case TWLSettings::ETheme3DS:
			argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr"));
			break;
		case TWLSettings::EThemeR4:
		case TWLSettings::EThemeGBC:
			argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/r4menu.srldr" : "fat:/_nds/TWiLightMenu/r4menu.srldr"));
			break;
		case TWLSettings::EThemeWood:
			// argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/akmenu.srldr" : "fat:/_nds/TWiLightMenu/akmenu.srldr"));
			argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/mainmenu.srldr" : "fat:/_nds/TWiLightMenu/mainmenu.srldr"));
			break;
	}

	const bool tile = strstr(argarray[0], "/dsimenu.srldr");
	if (tile) pagePaperTile(true);
	runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	if (tile) pagePaperTile(false);
	pagePaperStay(vBlankHandler);
	fifoSendValue32(FIFO_USER_01, 0); // Cancel sound fade out
	fadeType = true;	// Fade in from white
}

void customSleep() {
	extern int screenBrightness;
	fadeSleep = true;
	fadeType = false;
	while (screenBrightness < 31) {
		swiWaitForVBlank();
	}
	LidSleep slept = {};
	const bool stops = isDSiMode() && sdFound();   // the console itself, as soon as it may (common/lidSleep.h); until then awake on black
	while (keysHeld() & KEY_LID) {
		if (stops && lidSleepTry(ms().lidSleep, &slept)) {
			scanKeys();   // a button held as it opens is no press
			break;
		}
		scanKeys();
		swiWaitForVBlank();
	}
	// The page is as it was: whole on the next refresh, no fade.
	screenBrightness = 0;
	fadeType = true;
	fadeSleep = false;
	SetBrightness(0, 0);
	if (!ms().macroMode) SetBrightness(1, 0);
	swiWaitForVBlank();
	if (slept.slept) {
		swiWaitForVBlank();   // a whole page is on the screens before their light is
		lidSleepLights();
		lidSleepNote(&slept);
	}
}

//---------------------------------------------------------------------------------
int manualScreen(void) {
//---------------------------------------------------------------------------------
	keysSetRepeat(25, 25);

	if (sys().isRunFromSD()) HomePageSettings::begin();
	ms().loadSettings();

	graphicsInit();
	fontInit();

	InitSound();

	if (ms().rtl()) {
		manPageTitleX = 256 - manPageTitleX;
		manPageTitleAlign = Alignment::right;
	}
	int ySizeSub = ms().macroMode ? 174 : 366;

	langInit();

	chdir(("nitro:/pages/" + ms().getGuiLanguageString()).c_str());

	loadPageList();
	// Move index.gif to the start
	std::sort(manPagesList.begin(), manPagesList.end(), [](DirEntry a, DirEntry b) { return a.name == "index.gif"; });

	loadPageInfo(manPagesList[0].name.substr(0,manPagesList[0].name.length()-3) + "ini");
	topBarLoad();
	printSmall(true, manPageTitleX, 0, manPageTitle, manPageTitleAlign);
	updateText(true);
	pageLoad(manPagesList[0].name);

	int pressed = 0;
	int held = 0;
	int repeat = 0;
	int currentPage = 0, returnPage = -1;
	bool isScrolling = false;
	touchPosition touch;

	while (1) {
		do {
			scanKeys();
			touchRead(&touch);
			pressed = keysDown();
			held = keysHeld();
			repeat = keysDownRepeat();
			checkSdEject();
			swiWaitForVBlank();
		} while (!held);

		if ((pressed & KEY_LID) && ms().sleepMode) {
			customSleep();
		}

		if (pressed & KEY_B) {
			if (returnPage != -1) {
				pageOut();
				mmEffectEx(&snd_back);
				currentPage = returnPage;
				returnPage = -1;
				pageYpos = 0;
				loadPageInfo(manPagesList[currentPage].name.substr(0,manPagesList[currentPage].name.length()-3) + "ini");
				pageLoad(manPagesList[currentPage].name);
				clearText(true);
				printSmall(true, manPageTitleX, 0, manPageTitle, manPageTitleAlign);
				updateText(true);
				leaveTopBarIntact = false;
			} else {
				loadROMselect();   // no page to go back to: back to the menu, as with START
			}
		} else if (held & KEY_UP) {
			pageYpos -= 4;
			if (pageYpos < 0) {
				if ((pressed & KEY_UP) || isScrolling) mmEffectEx(&snd_wrong);
				pageYpos = 0;
				isScrolling = false;
			} else {
				isScrolling = true;
			}
			pageScroll();
		} else if (held & KEY_DOWN) {
			pageYpos += 4;
			if (pageYpos > pageYsize-ySizeSub) {
				if ((pressed & KEY_DOWN) || isScrolling) mmEffectEx(&snd_wrong);
				pageYpos = pageYsize-ySizeSub;
				isScrolling = false;
			} else {
				isScrolling = true;
			}
			pageScroll();
		} else if (repeat & KEY_LEFT) {
			if (currentPage > 0) {
				pageOut();
				mmEffectEx(&snd_switch);
				pageYpos = 0;
				currentPage--;
				loadPageInfo(manPagesList[currentPage].name.substr(0,manPagesList[currentPage].name.length()-3) + "ini");
				pageLoad(manPagesList[currentPage].name);
				clearText(true);
				printSmall(true, manPageTitleX, 0, manPageTitle, manPageTitleAlign);
				updateText(true);
				leaveTopBarIntact = false;
			} else {
				mmEffectEx(&snd_wrong);
			}
		} else if (repeat & KEY_RIGHT) {
			if (currentPage < (int)manPagesList.size()-1) {
				pageOut();
				mmEffectEx(&snd_switch);
				pageYpos = 0;
				currentPage++;
				loadPageInfo(manPagesList[currentPage].name.substr(0,manPagesList[currentPage].name.length()-3) + "ini");
				pageLoad(manPagesList[currentPage].name);
				clearText(true);
				printSmall(true, manPageTitleX, 0, manPageTitle, manPageTitleAlign);
				updateText(true);
				leaveTopBarIntact = false;
			} else {
				mmEffectEx(&snd_wrong);
			}
		} else if (pressed & KEY_TOUCH) {
			touchPosition touchStart = touch;
			while ((touch.px < touchStart.px+10) && (touch.px > touchStart.px-10) && (touch.py < touchStart.py+10) && (touch.py > touchStart.py-10)) {
				touchRead(&touch);
			}
			scanKeys();
			if (keysHeld() & KEY_TOUCH) {
				touchStart = touch;
				touchPosition prevTouch2 = touch;
				while (1) {
					touchRead(&touch);
					scanKeys();
					if (!(keysHeld() & KEY_TOUCH)) {
						bool tapped = false;
						int dY = (-(touchStart.py - prevTouch2.py));
						while (!(dY < 0.25 && dY > -0.25)) {
							pageYpos += dY;
							if (pageYpos < 0) {
								pageYpos = 0;
								pageScroll();
								break;
							} else if (pageYpos > (pageYsize-ySizeSub)) {
								pageYpos = pageYsize-ySizeSub;
								pageScroll();
								break;
							}
							scanKeys();
							if (keysHeld() & KEY_TOUCH) {
								touchRead(&touch);
								tapped = true;
								break;
							}

							pageScroll();
							dY = dY / 1.125;
							swiWaitForVBlank();
						}
						if (tapped) {
							touchStart = touch;
							prevTouch2 = touch;
							continue;
						} else {
							break;
						}
					}

					if (((pageYpos + touchStart.py - touch.py) > 0) && ((pageYpos + touchStart.py - touch.py) < (pageYsize - ySizeSub)))
						pageYpos += touchStart.py - touch.py;
					pageScroll();

					prevTouch2 = touchStart;
					touchStart = touch;
					swiWaitForVBlank();
				}
			} else {
				for (uint i=0;i<manPageLinks.size();i++) {
					if (((touchStart.px >= manPageLinks[i].x) && (touchStart.px <= (manPageLinks[i].x + manPageLinks[i].w))) &&
						(((touchStart.py + pageYpos) >= manPageLinks[i].y - (ms().macroMode ? 0 : 174)) && ((touchStart.py + pageYpos) <= (manPageLinks[i].y - (ms().macroMode ? 0 : 174) + manPageLinks[i].h)))) {
						pageOut();
						mmEffectEx(&snd_switch);
						pageYpos = 0;
						returnPage = currentPage;
						for (uint j=0;j<manPagesList.size();j++) {
							if (manPagesList[j].name == (manPageLinks[i].dest + ".gif")) {
								currentPage = j;
								break;
							}
						}
						loadPageInfo(manPageLinks[i].dest + ".ini");
						pageLoad(manPagesList[currentPage].name);
						clearText(true);
						printSmall(true, manPageTitleX, 0, manPageTitle, manPageTitleAlign);
						updateText(true);
						leaveTopBarIntact = false;
					}
				}
			}
		}
		if (pressed & KEY_START) {
			loadROMselect();
		}
	}

	return 0;
}
