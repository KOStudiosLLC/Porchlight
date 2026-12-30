/*-----------------------------------------------------------------
 Copyright (C) 2015
	Matthew Scholefield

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

#include "graphics.h"
#include "userpal.h"
#include "../errorScreen.h"
#include "fontHandler.h"
#include "fileCopy.h"
#include "common/colorTableRead.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "graphics/gif.hpp"
#include "pagePaper.h"

#include <nds.h>

extern bool fadeType;
extern bool fadeSleep;
extern bool controlTopBright;
extern bool controlBottomBright;

// u8 bgColor1 = 0xF6;
// u8 bgColor2 = 0xF7;

int screenBrightness = 31;
bool updatePalMidFrame = true;
bool leaveTopBarIntact = false;

u16 bmpImageBuffer[256*192] = {0};
u16 topBarPal[10] = {0}; // For both font and top bar palettes
static u16 pagePal[256] = {0};
static u16 first = 0;          // the page's first colour as it is now (pagePaper.h)
static const int BarRows = 18; // the title's bar; the page begins below it
u16* colorTable = NULL;
std::vector<u8> pageImage;

extern int pageYpos;
extern int pageYsize;

int bg3Sub;
int bg2Main;
int bg3Main;
int bg2Sub;

bool screenFadedIn(void) { return (screenBrightness == 0); }
bool screenFadedOut(void) { return (screenBrightness >= 31); }

bool invertedColors = false;
bool noWhiteFade = false;

// Ported from PAlib (obsolete)
void SetBrightness(u8 screen, s8 bright) {
	if (!fadeSleep && ((invertedColors && bright != 0) || (noWhiteFade && bright > 0))) {   // (the lid's fade ends in black, whatever filter)
		bright -= bright*2; // Invert brightness to match the inverted colors
	}

	u16 mode = 1 << 14;

	if (bright < 0) {
		mode = 2 << 14;
		bright = -bright;
	}
	if (bright > 31) bright = 31;
	*(vu16*)(0x0400006C + (0x1000 * screen)) = bright + mode;
}

/* u16 convertVramColorToGrayscale(u16 val) {
	u8 b,g,r,max,min;
	b = ((val)>>10)&31;
	g = ((val)>>5)&31;
	r = (val)&31;
	// Value decomposition of hsv
	max = (b > g) ? b : g;
	max = (max > r) ? max : r;

	// Desaturate
	min = (b < g) ? b : g;
	min = (min < r) ? min : r;
	max = (max + min) / 2;

	return BIT(15)|(max<<10)|(max<<5)|(max);
} */

void vBlankHandler() {
	const int step = pagePaperOn() ? 4 : 1;
	if (fadeType) {
		screenBrightness -= step;
		if (screenBrightness < 0) screenBrightness = 0;
	} else {
		screenBrightness += step;
		if (screenBrightness > 31) screenBrightness = 31;
	}

	if (fadeSleep) {   // the lid: black over the page as it stands, no paper's colour
		SetBrightness(0, -screenBrightness);
		if (!ms().macroMode) SetBrightness(1, -screenBrightness);
	} else if (pagePaperFade(screenBrightness)) {
		if (leaveTopBarIntact) REG_BLDCNT = 0;
		else if (screenBrightness) REG_DISPCNT &= ~DISPLAY_BG2_ACTIVE;   // the title comes when its white bar is there
		else REG_DISPCNT |= DISPLAY_BG2_ACTIVE;
		first = pagePaperFirst(pagePal[0]);
		if (!ms().macroMode) BG_PALETTE_SUB[0] = pagePaperFirstSub(pagePal[0]);
		if (!leaveTopBarIntact) BG_PALETTE[0] = first;
	} else {
		first = pagePal[0];
		if (controlTopBright) SetBrightness(0, leaveTopBarIntact ? 0 : screenBrightness);
		if (controlBottomBright && !ms().macroMode) SetBrightness(1, screenBrightness);
	}
	if (leaveTopBarIntact || updatePalMidFrame) tonccpy(BG_PALETTE + 0xF6, topBarPal, 10 * 2);
}

// Below the title's bar the page has the colours to itself. (The handler above used to wait here for the line: a third of
// all time, the loading's too.)
static void belowTopBar() {
	if (!leaveTopBarIntact && !updatePalMidFrame) return;
	// The bar's last row: it shows none of these. What it does show changes after it, before the page's first row begins.
	tonccpy(BG_PALETTE + 1, pagePal + 1, (0xF6 - 1) * 2);
	while (REG_VCOUNT == BarRows - 1 && !(REG_DISPSTAT & DISP_IN_HBLANK));
	if (leaveTopBarIntact && !fadeSleep) {
		if (pagePaperOn()) REG_BLDCNT = PAGE_BLEND;
		else if (controlTopBright) SetBrightness(0, screenBrightness);
	}
	BG_PALETTE[0] = first;
	tonccpy(BG_PALETTE + 0xF6, pagePal + 0xF6, 10 * 2);
}

void pageLoad(const std::string &filename) {
	Gif gif (filename.c_str(), false, false, true);
	pageImage = gif.frame(0).image.imageData;
	pageYsize = gif.frame(0).descriptor.h;

	// From the blank on, also when reading took longer than the fade: begun lower down, the bar's edge showed the new page's first
	// rows in the old page's colours.
	do swiWaitForVBlank(); while (!screenFadedOut());

	/* tonccpy(BG_PALETTE, gif.gct().data(), std::min(0xF6u, gif.gct().size()) * 2);
	if (colorTable) {
		for (int i = 0; i < (int)std::min(0xF6u, gif.gct().size()); i++) {
			BG_PALETTE[i] = colorTable[BG_PALETTE[i] % 0x8000];
		}
	} */
	tonccpy(pagePal, gif.gct().data(), gif.gct().size() * 2);
	if (colorTable) {
		for (int i = 0; i < (int)gif.gct().size(); i++) {
			pagePal[i] = colorTable[pagePal[i] % 0x8000];
		}
	}
	if (!ms().macroMode) {
		tonccpy(BG_PALETTE_SUB + 1, pagePal + 1, gif.gct().size() * 2 - 2);
		BG_PALETTE_SUB[0] = pagePaperFirstSub(pagePal[0]);
	}

	dmaCopyWordsAsynch(0, pageImage.data(), bgGetGfxPtr(bg3Main)+(9*256), 174*256);
	if (!ms().macroMode) dmaCopyWordsAsynch(1, pageImage.data()+(174*256), bgGetGfxPtr(bg3Sub), 192*256);

	fadeType = true; // Fade in from white
	while (!screenFadedIn()) { swiWaitForVBlank(); }

	while (dmaBusy(0) || dmaBusy(1));
}

void pageScroll(void) {
	dmaCopyWordsAsynch(0, pageImage.data()+(pageYpos*256), bgGetGfxPtr(bg3Main)+(9*256), 174*256);
	if (!ms().macroMode) dmaCopyWordsAsynch(1, pageImage.data()+((174+pageYpos)*256), bgGetGfxPtr(bg3Sub), 192*256);
	while (dmaBusy(0) || dmaBusy(1));
}

void topBarLoad(void) {
	Gif gif ("nitro:/graphics/topbar.gif", false, false, true);
	const auto &frame = gif.frame(0);
	u16 *dst = bgGetGfxPtr(bg3Main);

	extern bool useTwlCfg;
	int favoriteColor = (int)(useTwlCfg ? *(u8*)0x02000444 : PersonalData->theme);
	if (favoriteColor < 0 || favoriteColor >= 16) favoriteColor = 0; // Invalid color found, so default to gray

	/* tonccpy(BG_PALETTE + 0xFC, gif.gct().data(), gif.gct().size() * 2);
	if (colorTable) {
		for (int i = 0xFC; i < (int)0xFC + gif.gct().size(); i++) {
			BG_PALETTE[i] = colorTable[BG_PALETTE[i] % 0x8000];
		}
	} */
	tonccpy(topBarPal+4, gif.gct().data(), std::min<size_t>(gif.gct().size(), 6) * 2);   // the picture's table can be longer (8)
	topBarPal[4+4] = palUserFont[favoriteColor][1];
	topBarPal[4+5] = palUserFont[favoriteColor][0];
	if (colorTable) {
		for (int i = 0; i < 6; i++) {
			topBarPal[4+i] = colorTable[topBarPal[i+4] % 0x8000];
		}
	}

	for (uint i = 0; i < frame.image.imageData.size(); i += 2) {
		toncset16(dst++, (frame.image.imageData[i] + 0xFA) | (frame.image.imageData[i + 1] + 0xFA) << 8, 1);
	}
	for (int i = 0; i < 256/2; i++) {
		toncset16(dst++, 0xFEFE, 1);
	}
	for (int i = 0; i < 256/2; i++) {
		toncset16(dst++, 0xFFFF, 1);
	}
}

void graphicsInit() {
	colorTable = colorTableRead(sys().isRunFromSD() ? "sd" : "fat");
	if (colorTable) {
		const u16 color0 = colorTable[0] | BIT(15);
		const u16 color7FFF = colorTable[0x7FFF] | BIT(15);

		invertedColors =
		  (color0 >= 0xF000 && color0 <= 0xFFFF
		&& color7FFF >= 0x8000 && color7FFF <= 0x8FFF);
		if (!invertedColors) noWhiteFade = (color7FFF < 0xF000);

		vramSetBankD(VRAM_D_LCD);
		tonccpy(VRAM_D, colorTable, 0x10000); // Copy LUT to VRAM
		delete[] colorTable; // Free up RAM space
		colorTable = VRAM_D;
	}

	if (!pagePaperOn()) {
		*(vu16*)(0x0400006C) |= BIT(14);
		*(vu16*)(0x0400006C) &= BIT(15);
		SetBrightness(0, 31);
		SetBrightness(1, 31);
	}

	////////////////////////////////////////////////////////////
	videoSetMode(MODE_5_2D);
	videoSetModeSub(MODE_5_2D);

	vramSetBankA(VRAM_A_MAIN_BG);
	vramSetBankC(VRAM_C_SUB_BG);

	bg3Main = bgInit(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
	bgSetPriority(bg3Main, 3);

	bg2Main = bgInit(2, BgType_Bmp8, BgSize_B8_256x256, 3, 0);
	bgSetPriority(bg2Main, 0);

	bg3Sub = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
	bgSetPriority(bg3Sub, 3);

	bg2Sub = bgInitSub(2, BgType_Bmp8, BgSize_B8_256x256, 3, 0);
	bgSetPriority(bg2Sub, 0);

	if (ms().macroMode) {
		lcdMainOnBottom();
	}

	irqSet(IRQ_VBLANK, vBlankHandler);
	irqSet(IRQ_VCOUNT, belowTopBar);
	lcdSetVCountCompare(true, BarRows - 1);
	irqEnable(IRQ_VBLANK | IRQ_VCOUNT);
}
