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

#include <nds.h>
#include <gl2d.h>
#include "bios_decompress_callback.h"
#include "FontGraphic.h"

#include "dsimenupp_banner.h"
#include "sub_bg.h"
#include "font6x8.h"
#include "graphics.h"
#include "fontHandler.h"
#include "../startWait.h"

#define CONSOLE_SCREEN_WIDTH 32
#define CONSOLE_SCREEN_HEIGHT 24

extern bool fadeType;
extern bool waitBeforeFade;
int screenBrightness = 31;
#ifdef START_PICTURE
#define FadedTo(b) -(b)		// black, from the first instruction on (startBlack.s): the lamp comes up out of it
#else
#define FadedTo(b) (b)
#endif
int fadeWaitTimer = 0;

int subBgTexID;
glImage subBgImage[(256 / 16) * (256 / 16)];

void vramcpy_ui (void* dest, const void* src, int size) 
{
	u16* destination = (u16*)dest;
	u16* source = (u16*)src;
	while (size > 0) {
		*destination++ = *source++;
		size-=2;
	}
}

// Ported from PAlib (obsolete)
void SetBrightness(u8 screen, s8 bright) {
	u16 mode = 1 << 14;

	if (bright < 0) {
		mode = 2 << 14;
		bright = -bright;
	}
	if (bright > 31) bright = 31;
	*(u16*)(0x0400006C + (0x1000 * screen)) = bright + mode;
}

//-------------------------------------------------------
// set up a 2D layer construced of bitmap sprites
// this holds the image when rendering to the top screen
//-------------------------------------------------------

void initSubSprites(void)
{

	oamInit(&oamSub, SpriteMapping_Bmp_2D_256, false);
	int id = 0;

	//set up a 4x3 grid of 64x64 sprites to cover the screen
	for (int y = 0; y < 3; y++)
		for (int x = 0; x < 4; x++) {
			oamSub.oamMemory[id].attribute[0] = ATTR0_BMP | ATTR0_SQUARE | (64 * y);
			oamSub.oamMemory[id].attribute[1] = ATTR1_SIZE_64 | (64 * x);
			oamSub.oamMemory[id].attribute[2] = ATTR2_ALPHA(1) | (8 * 32 * y) | (8 * x);
			++id;
		}

	swiWaitForVBlank();

	oamUpdate(&oamSub);
}

void drawBG(glImage *images)
{
	for (int y = 0; y < 256 / 16; y++) {
		for (int x = 0; x < 256 / 16; x++) {
			int i = y * 16 + x;
			glSprite(x * 16, y * 16, GL_FLIP_NONE, &images[i & 255]);
		}
	}
}

void vBlankHandler()
{
#ifdef START_PICTURE
	if (waitBeforeFade) {		// nothing to read, only a start that takes its time: the porch, not a page of text
		if (++fadeWaitTimer > 90) startWaitBegin();
		return;
	}
#endif
	glBegin2D();
	{
		if (waitBeforeFade) {
			fadeWaitTimer++;
			if (fadeWaitTimer > 60*4) {
				waitBeforeFade = false;
			}
		} else {
			if (fadeType == true) {
				screenBrightness--;
				if (screenBrightness < 0) screenBrightness = 0;
			} else {
				screenBrightness++;
				if (screenBrightness > 31) screenBrightness = 31;
			}
		}
		SetBrightness(0, FadedTo(screenBrightness));
		SetBrightness(1, FadedTo(screenBrightness));

		/*if (renderingTop) {
			drawBG(mainBgImage);
			updateText(renderingTop);
		} else {*/
			drawBG(subBgImage);
			glColor(RGB15(31, 31, 31));
			updateText(false);
		//}
	}
	glEnd2D();
	GFX_FLUSH = 0;
}

#ifdef START_PICTURE
// A program that begins with white screens comes next: they go there from black, with nothing on them.
static u32 page[3];		// the display words and first colours of the text
static void nothing(void) {}
void screensToWhite(void)
{
	enum { Steps = 6 };
	irqSet(IRQ_VBLANK, nothing);
	swiWaitForVBlank();
	for (int i = 1; i <= Steps; i++) {
		BG_PALETTE[0] = BG_PALETTE_SUB[0] = 31 * i / Steps * 0x421;
		REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
		SetBrightness(0, 0);
		SetBrightness(1, 0);
		if (i < Steps) swiWaitForVBlank();
	}
}
// Or with black ones, and a page of text may be on ("Please wait...").
void screensToBlack(void)
{
	irqSet(IRQ_VBLANK, nothing);
	irqEnable(IRQ_VBLANK);			// a porch that was on has switched it off (startWaitStop)
	swiWaitForVBlank();
	BG_PALETTE[0] = BG_PALETTE_SUB[0] = 0;
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	SetBrightness(0, 0);
	SetBrightness(1, 0);
}
// It could not be started: there is something to read.
void screensToPage(void)
{
	SetBrightness(0, FadedTo(31));
	SetBrightness(1, FadedTo(31));
	screenBrightness = 31;
	BG_PALETTE[0] = page[2];
	BG_PALETTE_SUB[0] = page[2] >> 16;
	REG_DISPCNT = page[0];
	REG_DISPCNT_SUB = page[1];
	irqSet(IRQ_VBLANK, vBlankHandler);
}
#endif

void graphicsInit()
{
	static bool inited = false;
	if (inited) {
		return;
	}

	irqSet(IRQ_VBLANK, vBlankHandler);
	irqEnable(IRQ_VBLANK);
	////////////////////////////////////////////////////////////
	videoSetMode(MODE_5_3D);
	videoSetModeSub(MODE_0_2D | DISPLAY_BG0_ACTIVE);


	// Initialize gl2d
	glScreen2D();

	// Set up enough texture memory for our textures
	// Bank A is just 128kb and we are using 194 kb of
	// sprites
	vramSetBankA(VRAM_A_TEXTURE);
	vramSetBankB(VRAM_B_TEXTURE);
	vramSetBankD(VRAM_D_TEXTURE);
	vramSetBankF(VRAM_F_TEX_PALETTE); // Allocate VRAM bank for all the palettes

	vramSetBankE(VRAM_E_MAIN_BG);
	lcdMainOnBottom();
	
	vramSetBankC(VRAM_C_SUB_BG_0x06200000);
	REG_BG0CNT_SUB = BG_MAP_BASE(0) | BG_COLOR_256 | BG_TILE_BASE(2);
	u16* bgMapSub = (u16*)SCREEN_BASE_BLOCK_SUB(0);
	for (int i = 0; i < CONSOLE_SCREEN_WIDTH*CONSOLE_SCREEN_HEIGHT; i++) {
		bgMapSub[i] = (u16)i;
	}
	
	*(u16*)(0x0400006C) |= BIT(14);
	*(u16*)(0x0400006C) &= BIT(15);
	SetBrightness(0, FadedTo(31));
	SetBrightness(1, FadedTo(31));

	swiDecompressLZSSVram ((void*)dsimenupp_bannerTiles, (void*)CHAR_BASE_BLOCK_SUB(2), 0, &decompressBiosCallback);
	vramcpy_ui (&BG_PALETTE_SUB[0], dsimenupp_bannerPal, dsimenupp_bannerPalLen);
	
	subBgTexID = glLoadTileSet(subBgImage, // pointer to glImage array
							16, // sprite width
							16, // sprite height
							256, // bitmap width
							256, // bitmap height
							GL_RGB16, // texture type for glTexImage2D() in videoGL.h
							TEXTURE_SIZE_256, // sizeX for glTexImage2D() in videoGL.h
							TEXTURE_SIZE_256, // sizeY for glTexImage2D() in videoGL.h
							TEXGEN_OFF, // param for glTexImage2D() in videoGL.h
							16, // Length of the palette to use (256 colors)
							(u16*) sub_bgPal, // Load our 256 color tiles palette
							(u8*) sub_bgBitmap // image data generated by GRIT
							);

	/* mainBgTexID = glLoadTileSet(mainBgImage, // pointer to glImage array
								16, // sprite width
								16, // sprite height
								256, // bitmap width
								256, // bitmap height
								GL_RGB256, // texture type for glTexImage2D() in videoGL.h
								TEXTURE_SIZE_256, // sizeX for glTexImage2D() in videoGL.h
								TEXTURE_SIZE_256, // sizeY for glTexImage2D() in videoGL.h
								GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T | TEXGEN_OFF | GL_TEXTURE_COLOR0_TRANSPARENT, // param for glTexImage2D() in videoGL.h
								256, // Length of the palette to use (256 colors)
								(u16*) dsimenupp_bannerPal, // Load our 256 color tiles palette
								(u8*) dsimenupp_bannerBitmap // image data generated by GRIT
								); */

#ifdef START_PICTURE
	page[0] = REG_DISPCNT;
	page[1] = REG_DISPCNT_SUB;
	page[2] = BG_PALETTE[0] | BG_PALETTE_SUB[0] << 16;
#endif
	inited = true;
}