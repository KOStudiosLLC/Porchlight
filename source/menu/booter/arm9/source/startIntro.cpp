#ifdef START_PICTURE
#include <nds.h>
#include <maxmod9.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vector>
#include "startIntro.h"
#include "start_direct.h"
#include "gif.hpp"			// title/arm9/source/graphics
#include "common/lodepng.h"
#include "common/nitrofs.h"
#include "common/tonccpy.h"

#define TITLE "sd:/_nds/TWiLightMenu/main.srldr"
#define OWN "sd:/_nds/TWiLightMenu/extras/"
enum { DsBoot, DsiBoot, Select };		// title/arm9/include/soundbank.h
enum { FadeIn = 25, FadeOut = 16 };

u16 *colorTable = nullptr;			// gif.cpp; with other colours chosen the title program shows it
static char upperGif[80], lowerGif[80], bank[40];
static bool custom, pain, nintendo;
static int look, colour, autoSkip, bootSound;

static bool there(const char *path) { return access(path, F_OK) == 0; }

bool startIntroThere(const StartIntros *want, bool cardIn) {
	if (want->macro || there("sd:/_nds/colorLut/currentSetting.txt") || !nitroFSInit(TITLE)) return false;
	look = want->dsi;
	colour = want->colour;
	autoSkip = want->autoSkip;
	const u8 *const console = (const u8 *)0x02000400;	// the console's settings: 5 the country, 6 the language, 0x46 the birthday's month, 0x47 its day
	const int language = want->language >= 0 && want->language < 8 ? want->language : console[6] & 7;
	const bool japan = want->region == -1 ? console[5] == 1 : want->region == 0;
	time_t now = time(NULL);
	const struct tm *t = localtime(&now);
	const int day = (t->tm_mon + 1) * 100 + t->tm_mday;
	pain = want->eggs && (day == 401 || day == (japan ? 721 : 814));
	const bool ds = want->opposite;
	const char *const its = pain ? "virtualPain" : language == 6 ? "iquedsi" : ds ? "ds" : "dsi";
	custom = look == 3;
	if (custom && !pain && there(OWN "splashtop.gif")) strcpy(upperGif, OWN "splashtop.gif");
	else snprintf(upperGif, sizeof upperGif, "nitro:/video/splash/%s.gif", its);
	lowerGif[0] = 0;
	if (pain) strcpy(lowerGif, "nitro:/video/hsmsg/virtualPain.gif");
	else if (look < 3) snprintf(lowerGif, sizeof lowerGif, "nitro:/video/%s/%i.gif", look == 1 ? "tttstc" : "hsmsg", language);
	else if (there(OWN "splashbottom.gif")) strcpy(lowerGif, OWN "splashbottom.gif");
	strcpy(bank, day == console[0x46] * 100 + console[0x47] ? "nitro:/soundbank_bday.bin" : "nitro:/soundbank.bin");
	bootSound = ds ? DsBoot : DsiBoot;
	nintendo = cardIn && !custom;
	return there(upperGif) && (!lowerGif[0] || there(lowerGif)) && there(bank);
}

// What was pressed while it is read: then nothing more is read and nothing of it is shown.
static volatile u32 early;
static void listen(void) { early |= keysCurrent() & ~KEY_LID; }

static void *sounds;
static void soundsLoad(void) {
	FILE *f = fopen(bank, "rb");
	if (!f) return;
	fseek(f, 0, SEEK_END);
	const long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	sounds = malloc(n);
	long at = 0;
	while (sounds && at < n && !early) {
		const size_t got = fread((u8 *)sounds + at, 1, n - at < 0x10000 ? n - at : 0x10000, f);
		if (!got) break;
		at += got;
	}
	if (sounds && at == n) {
		mmInitDefaultMem((mm_addr)sounds);
		mmLoadEffect(bootSound);
		mmLoadEffect(Select);
	} else {
		free(sounds);
		sounds = nullptr;
	}
	fclose(f);
}
static void sound(int which) {
	if (!sounds) return;
	mm_sound_effect e = {{(mm_word)which}, 1 << 10, 0, 255, 128};
	mmEffectEx(&e);
}

// The word below the logo when a card is in the slot, two sprites
static void word(void) {
	static const u16 Tint[4] = {0, 0x001F, 0x7C00, 0x7C1F};		// as it is, red, blue, magenta
	std::vector<unsigned char> image;
	unsigned width = 0, height = 0;
	if (lodepng::decode(image, width, height, pain ? "nitro:/graphics/nintendoPain.png" : "nitro:/graphics/nintendo.png") || width > 128 || height > 32) return;
	vramSetBankB(VRAM_B_MAIN_SPRITE);
	oamInit(&oamMain, SpriteMapping_Bmp_1D_128, false);
	u16 *half[2];
	for (int i = 0; i < 2; i++) {
		half[i] = oamAllocateGfx(&oamMain, SpriteSize_64x32, SpriteColorFormat_Bmp);
		toncset(half[i], 0, 64 * 32 * 2);
		oamSet(&oamMain, i, 67 + i * 64, pain ? 130 : 142, 0, 15, SpriteSize_64x32, SpriteColorFormat_Bmp, half[i], 0, false, false, false, false, false);
	}
	for (unsigned y = 0; y < height; y++) for (unsigned x = 0; x < width; x++) {
		const unsigned char *const p = &image[4 * (y * width + x)];
		if (p[3]) half[x >= 64][y * 64 + x % 64] = BIT(15) | (!pain && colour > 0 && colour < 4 ? Tint[colour] : p[0] >> 3 | p[1] >> 3 << 5 | p[2] >> 3 << 10);
	}
	oamUpdate(&oamMain);
}

static void bright(int white, bool upperToo) {
	const u16 w = 0x4000 | (white > 16 ? 16 : white);
	if (upperToo) REG_MASTER_BRIGHT = w;
	REG_MASTER_BRIGHT_SUB = w;
}

static void toColours(u16 upper, u16 lower) {
	static u16 was[2][256];
	tonccpy(was[0], BG_PALETTE, 512);
	tonccpy(was[1], BG_PALETTE_SUB, 512);
	REG_BLDCNT = BLEND_DST_BG3 | BLEND_DST_BACKDROP;		// what a see-through sprite lies over
	for (int step = 1; step <= FadeOut; step++) {
		swiWaitForVBlank();
		for (int e = 0; e < 2; e++) for (int i = 0; i < 256; i++) {
			const u16 a = was[e][i], b = e ? lower : upper;
			u16 c = 0;
			for (int k = 0; k < 15; k += 5) c |= ((a >> k & 31) * (FadeOut - step) + (b >> k & 31) * step) / FadeOut << k;
			(e ? BG_PALETTE_SUB : BG_PALETTE)[i] = c;
		}
		if (nintendo) {
			const int alpha = 15 - 15 * step / FadeOut;
			for (int i = 0; i < 2; i++) OAM[i * 4 + 2] = (OAM[i * 4 + 2] & 0xFFF) | alpha << 12;
		}
	}
	swiWaitForVBlank();
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;			// nothing but the first colour
	REG_BLDCNT = 0;
}


// From black into the white the logo begins with, while it is read.
enum { WhiteSteps = 6 };
static volatile int white;
static void toWhite(void) {
	listen();
	if (white == WhiteSteps) return;
	white++;
	BG_PALETTE[0] = BG_PALETTE_SUB[0] = 31 * white / WhiteSteps * 0x421;
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;	// nothing but the first colour
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
}

bool startIntroShow(u16 upperColour, u16 lowerColour, bool stays) {
	irqSet(IRQ_VBLANK, toWhite);			// the text's own handler keeps both screens black
	soundsLoad();
	Gif::giveUp = &early;
	Gif top, low;
	if (!early) top.load(upperGif, true, true);
	if (!early && lowerGif[0]) low.load(lowerGif, false, true);
	while (white < (early ? 1 : WhiteSteps)) swiWaitForVBlank();
	irqSet(IRQ_VBLANK, listen);
	if (early) {
		Gif::forget();
		stays = false;
	} else {
		bright(31, true);
		videoSetMode(MODE_5_2D | DISPLAY_SPR_ACTIVE | DISPLAY_SPR_1D_BMP | DISPLAY_SPR_1D_BMP_SIZE_128);
		videoSetModeSub(MODE_5_2D);
		vramSetBankA(VRAM_A_MAIN_BG);
		vramSetBankH(VRAM_H_SUB_BG);			// 48 KB, a screen of it: C is the boot helper's
		vramSetBankI(VRAM_I_SUB_BG_0x06208000);
		REG_POWERCNT |= POWER_SWAP_LCDS;
		toncset(OAM, 0, 1024);
		for (int i = 0; i < 128; i++) OAM[i * 4] = ATTR0_DISABLED;
		bgInit(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
		bgSetPriority(3, 3);
		bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
		bgSetPriority(7, 3);
		toncset(BG_GFX, 0, 256 * 192);
		toncset(BG_GFX_SUB, 0, 256 * 192);
		BG_PALETTE[0] = BG_PALETTE_SUB[0] = 0x7FFF;
		if (!custom) {
			low.displayFrame();
			low.pause();
		}
		if (nintendo) word();
		timerStart(0, ClockDivider_1024, TIMER_FREQ_1024(100), Gif::timerHandler);

		const bool atOnce = !custom && !pain;		// both begin white: the upper one needs no way out of it
		scanKeys();
		bool said = false;
		for (int i = 0, white = atOnce ? FadeIn : 31; ; i++) {
			swiWaitForVBlank();
			if (white > 0) white--;
			bright(white, !atOnce);
			if (atOnce && i == 0) REG_MASTER_BRIGHT = 0;
			scanKeys();
			const u32 pressed = keysDown() & ~KEY_LID;
			const bool waits = top.waitingForInput() || low.waitingForInput();
			if (top.loopForever() && low.loopForever()) {
				if (i >= 60 * 3 || pressed) { stays &= !pressed; break; }
			} else if ((top.finished() && low.finished()) || (pressed && (!waits || (pressed & KEY_START)))) { stays &= !pressed; break; }
			if (top.waitingForInput()) {
				if (!custom && low.paused() && !autoSkip) low.unpause();
				if (pressed || autoSkip) {
					top.resume();
					if (!autoSkip) sound(Select);
				}
			}
			if (low.waitingForInput() && (pressed || autoSkip)) {
				low.resume();
				if (!autoSkip) sound(Select);
			}
			if (!custom && !said && top.currentFrame() == 26) {
				sound(bootSound);
				said = true;
			}
		}
		timerStop(0);
		Gif::forget();
		bright(0, true);
	}
	if (stays) return true;				// and its sound rings on until the helper has the ARM7
	toColours(upperColour, lowerColour);
	if (sounds) {
		mmEffectCancelAll();
		swiWaitForVBlank();
		free(sounds);
	}
	return false;
}
#endif
