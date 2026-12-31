#include "../quickSwapPage.h"
#include "navAhead.h"
#include "../navSelectSheetView.h"
#include "../gameOverview.h"
#include "navFooter.h"
#include "navSheetText.h"
#include "../homeGuest/menuHome.h"
#include "navFx.h"
#include "navSheetText.h"
#include "navFooter.h"
// Modern-toolchain note: io_dldi_data/dldiGetInternal() declarations
// (dldiInternal.h) - see that header's own comment.
#include "common/dldiInternal.h"
#include "../navTransition.h"
#include "barMarks.h"
#include "../navInFolder.h"
#include "../navMotion.h"
#include "../navUndo.h"
#include "../navFileOpsRowMotion.h"
#include "../navCarryMotion.h"
#include "navFolderPreview.h"
#include "navFolderCardsArt.h"
#include "navTileLift.h"
#include "navRowPass.h"
#include "navStepTogether.h"
#include "navRowTile.h"
#include "../navBurst.h"
#include "../navObjectScene.h"
#include "navRowLean.h"
#include "../navEarly.h"
#include "topBox.h"
#include "launchCard.h"
#include "themeCircle.h"
#include "clipFade.h"
#include "tilePageMenu.h"
#include "iconHandler.h"
#include "../gameCover.h"
#include "../gameCase.h"
#include "navInput.h"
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

#include "../homePaper.h"
#include "graphics.h"
#include "common/homeGuestFixed.h"
#ifdef HOME_GUEST_HW
#include "homeGuestRuntime.h"   // hgHwMenuBright
#endif
#include "common/navHooks.h"
#include "navTrace.h"
#include "navLibrary.h"
#include "navHistory.h"
#include "navFolderOrder.h"
#include <ctime>
#include <cmath>
#include <dirent.h>
#include <maxmod9.h>
#include <nds/arm9/dldi.h>

#include "../errorScreen.h"
#include "../iconTitle.h"
#include "../language.h"
#include "../ndsheaderbanner.h"
#include "common/twlmenusettings.h"
#include "common/flashcard.h"
#include <gl2d.h>
#include "common/lzss.h"
#include "common/systemdetails.h"
#include "common/my_rumble.h"
#include "common/logging.h"
#include "myDSiMode.h"
#include "date.h"
#include "iconHandler.h"
#include "fileBrowse.h"
#include "fontHandler.h"
#include "graphics/ThemeTextures.h"
#include "graphics/draw2d.h"
#include "navHudLayer.h"
#include "common/lodepng.h"
#include "pngSize.h"
#include <new>
#include "gamePreview.h"
#include "launchDots.h"
#include "queueControl.h"
#include "sound.h"
#include "startborderpal.h"
//#include "ndma.h"
#include "color.h"
#include "ThemeConfig.h"
#include "themefilenames.h"
#include "common/ColorLut.h"
#include "tool/colortool.h"

#include "bubbles.h"	// For HBL theme

#define CONSOLE_SCREEN_WIDTH 32
#define CONSOLE_SCREEN_HEIGHT 24

#define colorsToCache (208*16)

// The HBL theme's bubbles: 16x16 tiles cut from a 32x64 bitmap, so
// glLoadTileSet() fills (32/16) * (64/16) = 8 entries (the draw uses 3-7).
// The table used to be sized by the bitmap, 32 * 64 = 2,048 entries: 40,960
// bytes of zero-filled data for 160 bytes of use (memory round 2).
constexpr int kBubbleTileW = 16, kBubbleTileH = 16, kBubbleBitmapW = 32, kBubbleBitmapH = 64;
static glImage hblBubbles[(kBubbleBitmapW / kBubbleTileW) * (kBubbleBitmapH / kBubbleTileH)];
static_assert(sizeof(hblBubbles) / sizeof(hblBubbles[0]) == 8, "the bubbles tile set fills 8 entries; the draw reads 3-7");
static int hblBubblesID = 0;

static int backBubblesYpos_def[4] = {256, 256+56, 256+32, 256+16};
static int frontBubblesYpos_def[3] = {256, 256+64, 256+32};

static int backBubblesYpos[4] = {256, 256+56, 256+32, 256+16};
static int frontBubblesYpos[3] = {256, 256+64, 256+32};

static float initialDropSpeed = 7.0f;

extern bool whiteScreen;
extern bool fadeType;
extern bool fadeSpeed;
extern bool navFastFade;
extern volatile bool navSlidePending;
extern bool fadeSleep;
extern bool controlTopBright;
extern bool controlBottomBright;
int fadeDelay = 0;


extern int colorRvalue;
extern int colorGvalue;
extern int colorBvalue;

extern bool dropDown;
int dropDelay[5];
int dropBounce[5];
float dropDownY[5] = { 0.0f };
float dropSpeed[5] = { 0.0f };
int titleboxYposDropDown[5];

extern int currentBg;
extern bool showSTARTborder;
extern bool needToPlayStopSound;
extern int waitForNeedToPlayStopSound;
extern int movingApp;
extern int movingAppYpos;
extern bool movingAppIsDir;
extern bool movingAppFolderTile;
extern int movingAppCustomIcon;
extern bool movingAppSysSettings;
extern int movingAppIconSlot;
extern bool draggingIcons;
float movingArrowYpos = 59;
bool movingArrowYdirection = true;
bool showMovingArrow = false;
// How far the carry's arrow is out from behind the raised tile, Q8: 0 hidden
// behind it, 256 hanging under it. VBlank handler only.
static int carryArrowOut = 0;
// A, B or X - the end of the carry - sends the arrow in from the VBlank that
// reads the press, not from the carry loop's next pass (a drop answered 3
// frames after the press, now 2: the floor for anything this handler draws in
// 3D, which reaches the screen the frame after next). VBlank handler only.
static bool carryArrowRecalled = false;
constexpr int CarryArrowLift = 82, CarryArrowHide = 30;   // the DSi lift the arrow's place is measured at; px it slides up to hide
bool displayGameIcons = false;
bool rumblePos = false;

extern bool buttonArrowTouched[2];
extern bool scrollWindowTouched;
extern bool useRumble;

extern bool applaunchprep;

int screenBrightness = 31;
static bool secondBuffer = false;

static int colonTimer = 0;
extern bool showColon;
//static int loadingSoundTimer = 30;

int movetimer = 0;

int titleboxYmovepos = 0;

extern int spawnedtitleboxes;
extern bool navNoGamesRow;

std::vector<std::string> photoList;
static std::string photoPath;
uint photoWidth, photoHeight;
int titleboxXmovespeed[8] = {12, 10, 8, 8, 8, 8, 6, 4};
#define titleboxXscrollspeed 8
int titleboxXpos[2] = {0};
int titleboxXdest[2] = {0};
int titleboxYpos = 85; // 85, when dropped down
int iconYposOnTitleBox = 12;
int titlewindowXpos[2] = {0};
int titlewindowXdest[2] = {0};
int titleboxXspeed = 3; // higher is SLOWER
int titleboxXspacing = 58;

bool reloadDate = false;
bool reloadTime = false;
bool showLshoulder = false;
bool showRshoulder = false;

bool showProgressIcon = false;
bool showProgressBar = false;
int progressBarLength = 0;
extern bool useTwlCfg;

int progressAnimNum = 0;
int progressAnimDelay = 0;

bool startBorderZoomOut = false;
int startBorderZoomAnimSeq[5] = {0, 1, 2, 1, 0};
int startBorderZoomAnimNum = 0;
int startBorderZoomAnimDelay = 0;


// int launchDotFrame[12];
// int launchDotCurrentChangingFrame = 0;
// bool launchDotDoFrameChange = false;

bool showdialogbox = false;
bool dboxInFrame = false;
bool dboxStopped = true;
bool dbox_showIcon = false;
bool dbox_iconUp = false;      // the same, as the sheet's page on the screen has it (navSheetTextVBlank)
bool dbox_selectMenu = false;
float dbox_movespeed = 22;
float dbox_Ypos = -192;
int bottomScreenBrightness = 255;

int bottomBgState = 0; // 0 = Uninitialized, 1 = No Bubble, 2 = bubble, 3 = moving.
int prevBottomBgState = 1;

int vblankRefreshCounter = 0;

// FEATURE: VBLANK_GL_AFTER_TEXTURES. graphicsInit() installs vBlankHandler()
// before iconManagerInit() has made the icon banks and the transition copies,
// and making them grows libnds's texture and palette tables (glGenTextures past
// name 32 reallocates the table). libnds keeps that state, and the "active
// texture" that glTexImage2D/glColorTableEXT act on, with no interrupt safety,
// and every GL call the handler makes reads or changes it: glBoxFilled (the
// white start-up screen) unbinds through texturePtrs[0], sprites bind their
// textures, icon uploads and the palette refresh bind the banks. The heap lock
// (heapLock.cpp) holds IME off for the whole realloc, so a VBlank that arrives
// during it is taken the moment the old table has been freed and before the new
// one is stored: the unbind read a malloc free-list link as a texture and died
// on the palette behind it (owner's DSi, v59e41, the menu starting after
// Settings). A VBlank a little later lands
// between a bank's bind and its upload and leaves the upload on texture 0: on
// affected LOGGING=0 boot timings a transition copy had no palette. Home also
// invokes this handler before its iconManagerInit() finishes. Both startup
// paths publish readiness only after every start-up texture exists.
static volatile bool vblankTexturesReady = false;
void graphicsTexturesReady() { vblankTexturesReady = true; }
void graphicsTexturesRest() { vblankTexturesReady = false; }
#ifndef HOME_GUEST
static volatile bool rowAnew = false;   // graphicsThemeCame(): the row stands still, but its tiles are others
#endif

u32 rotatingCubesLoaded = false;	// u32 used instead of bool, to fix a weird bug

bool rocketVideo_playVideo = false;
int rocketVideo_videoYpos = 78;
int frameOf60fps = 60;
int rocketVideo_videoFrames = 249;
int rocketVideo_currentFrame = -1;
u8 rocketVideo_fps = 25;
u8 rocketVideo_height = 56;
int rocketVideo_frameDelay = 0;
bool rocketVideo_frameDelayEven = true; // For 24FPS
bool rocketVideo_loadFrame = true;
u16* colorTable = NULL;

int bubbleYpos = 80;
int bubbleXpos = 122;

void vramcpy_ui(void *dest, const void *src, int size) {
	u16 *destination = (u16 *)dest;
	u16 *source = (u16 *)src;
	while (size > 0) {
		*destination++ = *source++;
		size -= 2;
	}
}

extern mm_sound_effect snd_stop;
//extern mm_sound_effect snd_loading;
extern mm_sound_effect mus_menu;

#if PORCH_UPDATES && !defined(HOME_GUEST)
bool lidDarkTillLit = false;   // the lid opened on a page that was not up yet (the menu came back behind it): both screens stay black and come up out of black, together
#endif

void ClearBrightness(void) {
	fadeType = true;
	screenBrightness = 0;
	swiWaitForVBlank();
}

bool screenFadedIn(void) { return (screenBrightness == 0); }
bool screenFadedOut(void) { return !launchCardMoves() && (screenBrightness > 24); }   // a start on its way: once its colour is there
// The tile has fallen in and its big bounce is over (or nothing falls in this theme).
bool dropDownLanded(int tile) { return !dropDown || ms().theme != TWLSettings::EThemeDSi || dropBounce[tile % 5] >= 2; }

bool invertedColors = false;
bool noWhiteFade = false;

// Ported from PAlib (obsolete)
extern "C" bool menuFadesDark() { return tc().darkLoading(); }   // homePaper.c
// A page with nothing but a message on it (ThemeTextures::clearTopScreen): black under a light ink, white under a dark one, on both
// screens. How the theme fades says nothing about its ink: Persona 5 fades by way of black and writes in nearly black.
bool messagePage = false;
bool messagePageDark() { const u16 ink = tc().fontPalette4(); return (ink & 31) * 2 + (ink >> 5 & 31) * 5 + (ink >> 10 & 31) > 124; }

void SetBrightness(u8 screen, s8 bright) {
#ifdef START_PICTURE
	if (startPictureStays(screen, bright)) return;
#endif
#ifndef HOME_GUEST
	if (homePaperFade(screen, fadeSleep ? 0 : bright) && !fadeSleep) return;   // the menu comes out of a colour, not out of white
#endif
	if (!fadeSleep && ((invertedColors && bright != 0) || (noWhiteFade && bright > 0))) {   // (the lid's fade ends in black, whatever filter)
		bright -= bright*2; // Invert brightness to match the inverted colors
	}
#if PORCH_UPDATES && !defined(HOME_GUEST)
	if (bright != 0 && navInputLidClosed()) bright = -31;   // the menu comes back behind a shut lid: no white light out of a shut console
	if (bright > 0 && lidDarkTillLit) bright = -bright;
#endif

	u16 mode = 1 << 14;

	if (bright < 0) {
		mode = 2 << 14;
		bright = -bright;
	}
	if (bright > 31)
		bright = 31;
#ifdef HOME_GUEST_HW
	hgHwMenuBright[screen ? 1 : 0] = bright + mode;   // a hardware visit: its own fade has the last word on the real ones (hgHwVisit.c)
#else
	*(vu16*)HG_GUEST_VALUE((0x0400006C + (0x1000 * screen)), (screen ? &REG_MASTER_BRIGHT_SUB : &REG_MASTER_BRIGHT)) = bright + mode; // Home: the virtual engines' (the real ones are Home's fade)
#endif
}

//-------------------------------------------------------
// set up a 2D layer construced of bitmap sprites
// this holds the image when rendering to the top screen
//-------------------------------------------------------

// void initSubSprites(void) {

// 	oamInit(&oamSub, SpriteMapping_Bmp_2D_256, false);
// 	int id = 0;

// 	// set up a 4x3 grid of 64x64 sprites to cover the screen
// 	for (int y = 0; y < 3; y++)
// 		for (int x = 0; x < 4; x++) {
// 			oamSub.oamMemory[id].attribute[0] = ATTR0_BMP | ATTR0_SQUARE | (64 * y);
// 			oamSub.oamMemory[id].attribute[1] = ATTR1_SIZE_64 | (64 * x);
// 			oamSub.oamMemory[id].attribute[2] = ATTR2_ALPHA(1) | (8 * 32 * y) | (8 * x);
// 			++id;
// 		}

// 	swiWaitForVBlank();

// 	oamUpdate(&oamSub);
// }

// Main thread only (graphicsInit, then navBottomBgService() from bgOperations).
// It used to run from the VBlank handler, which made every background switch
// a 96 KB copy - or, for a compressed theme background, a BIOS decompression -
// inside an interrupt, and in macro mode formatted the clock there (newlib's
// TZ and environment locks). The picture still changes on the same frame: the
// draw goes to the shadow and the handler's flushBgMainCommit() copies it at
// the top of the next VBlank. Only the init draw and macro mode (whose clock,
// battery and name are drawn straight into VRAM after the background) commit
// synchronously.
void bottomBgLoad(int drawBubble, bool init = false) {
	const bool deferCommit = !init && !ms().macroMode;
	if (init || drawBubble == 0 || (drawBubble == 2 && ms().theme == TWLSettings::ETheme3DS)) {
		if (bottomBgState != 1) {
			tex().drawBottomBg(1, deferCommit);
			bottomBgState = 1;
		}
	} else if (drawBubble == 1) {
		if (bottomBgState != 2) {
			tex().drawBottomBg(2, deferCommit);
			bottomBgState = 2;
		}
	} else if (drawBubble == 2 && ms().theme == TWLSettings::EThemeDSi) {
		if (bottomBgState != 3) {
			tex().drawBottomBg(3, deferCommit);
			bottomBgState = 3;
		}
	}
	if (ms().macroMode && prevBottomBgState != bottomBgState) {
		reloadDate = true;
		reloadTime = true;
		tex().resetCachedBatteryLevel();
		tex().resetProfileName();
		drawCurrentDate();
		drawCurrentTime();
		tex().drawVolumeHudMacro();
		tex().drawBatteryImageCached();
		tex().drawProfileName();
		prevBottomBgState = bottomBgState;
	}
}

void bottomBgRefresh() { bottomBgLoad(currentBg, false); }

// The per-pump service (bgOperations): the background the current state wants,
// drawn by the main thread. The handler only commits (flushBgMainCommit).
void navBottomBgService() {
	if (!navTransitionActive()) bottomBgRefresh();
}

// The dim of the base picture behind a sheet: 0 (none) .. 16 (black).
#ifdef HG_PAINTED
#define BASE_DIM(level) (REG_BLDY = (level))
#else
#define BASE_DIM(level) d2BaseDim(level)
#endif

void drawBubble(const glImage *images) { navTransitionSprite(bubbleXpos, bubbleYpos, GL_FLIP_NONE, &images[0]); }

void drawDbox() {
	const int panelY = (int)dbox_Ypos; // snap once, not separately for each tile
#ifdef HG_PAINTED
	// This is a contiguous 256-wide atlas. Submit the visible rectangle
	// once, without transforming and clipping 192 separate tiles per IRQ.
	glImage panel = tex().dialogboxImage()[0];
	const int first = std::max(0, -panelY);
	panel.width = 256;
	panel.height = 192 - std::abs(panelY);
	panel.v_off += first;
	if (panel.height > 0) navTransitionSprite(0, panelY + first, GL_FLIP_NONE, &panel);
#else
	// The top 256x192 of the panel's picture, as one plain layer (draw2d.h).
	d2Panel(&tex().dialogboxImage()[0], panelY);
#endif
}

void reloadDboxPalette() { tex().reloadPalDialogBox(); }

u8 *rotatingCubesLocation = (u8*)NULL;

void frameRateHandler(void) {
	frameOf60fps++;
	if (frameOf60fps > 60) frameOf60fps = 1;

	if (!rocketVideo_playVideo)
		return;
	if (!rocketVideo_loadFrame) {
		rocketVideo_frameDelay++;
		switch (rocketVideo_fps) {
			case 11:
				rocketVideo_loadFrame = (rocketVideo_frameDelay == 5+rocketVideo_frameDelayEven);
				break;
			case 24:
				rocketVideo_loadFrame = (rocketVideo_frameDelay == 2+rocketVideo_frameDelayEven);
				break;
			case 25:
				rocketVideo_loadFrame = (frameOf60fps == 1
									  || frameOf60fps == 3
									  || frameOf60fps == 5
									  || frameOf60fps == 7
									  || frameOf60fps == 9
									  || frameOf60fps == 11
									  || frameOf60fps == 14
									  || frameOf60fps == 16
									  || frameOf60fps == 19
									  || frameOf60fps == 21
									  || frameOf60fps == 24
									  || frameOf60fps == 26
									  || frameOf60fps == 29
									  || frameOf60fps == 31
									  || frameOf60fps == 34
									  || frameOf60fps == 36
									  || frameOf60fps == 39
									  || frameOf60fps == 41
									  || frameOf60fps == 44
									  || frameOf60fps == 46
									  || frameOf60fps == 49
									  || frameOf60fps == 51
									  || frameOf60fps == 54
									  || frameOf60fps == 56
									  || frameOf60fps == 59);
				break;
			case 48:
				rocketVideo_loadFrame = (frameOf60fps != 3
							&& frameOf60fps != 8
							&& frameOf60fps != 13
							&& frameOf60fps != 18
							&& frameOf60fps != 23
							&& frameOf60fps != 28
							&& frameOf60fps != 33
							&& frameOf60fps != 38
							&& frameOf60fps != 43
							&& frameOf60fps != 48
							&& frameOf60fps != 53
							&& frameOf60fps != 58);
				break;
			case 50:
				rocketVideo_loadFrame = (frameOf60fps != 3
							&& frameOf60fps != 9
							&& frameOf60fps != 16
							&& frameOf60fps != 22
							&& frameOf60fps != 28
							&& frameOf60fps != 34
							&& frameOf60fps != 40
							&& frameOf60fps != 46
							&& frameOf60fps != 51
							&& frameOf60fps != 58);
				break;
			default:
				rocketVideo_loadFrame = (rocketVideo_frameDelay == 60/rocketVideo_fps);
				break;
		}
	}
}

void playRotatingCubesVideo(void) {
	if (!rocketVideo_playVideo || !rocketVideo_loadFrame)
		return;

	dmaCopyWordsAsynch(1, rotatingCubesLocation+(rocketVideo_currentFrame*(0x200*rocketVideo_height)), (u16*)BG_GFX_SUB+(256*rocketVideo_videoYpos), 0x200*rocketVideo_height);

	rocketVideo_currentFrame++;
	if (rocketVideo_currentFrame > rocketVideo_videoFrames) {
		rocketVideo_currentFrame = 0;
	}
	rocketVideo_frameDelay = 0;
	rocketVideo_frameDelayEven = !rocketVideo_frameDelayEven;
	rocketVideo_loadFrame = false;
}

// Counts real vblanks. The preview samples this per browse-loop iteration to
// measure how many frames an iteration actually costs.
volatile u32 vblankCount = 0;

// The stop sound (the START border settling on a title) is DECIDED in the
// VBlank handler and PLAYED by the main thread, here, from bgOperations().
// mmEffectEx sends its packet to the ARM7 through pxiSendExtPacket, which takes
// Calico's PXI send mutex. Taken from an interrupt while the main thread holds
// that mutex (it is inside any pxiSend*: a sound effect, a FIFO message, Wi-Fi
// traffic), mutexLock parks the interrupted thread as a waiter on its own
// mutex and the menu never runs again; with the main thread blocked inside
// the send (FIFO full), mutexUnlock's owner check spins forever with
// interrupts off. Both constructed and seen in the rig (lane/irq-context-work,
// hazard 1). tools/host-tests/irq_stack_guard.py now fails on any such path.
static volatile bool stopSoundDue = false;
void navPlayStopSoundIfDue() {
	if (!stopSoundDue) return;
	stopSoundDue = false;
	snd().playStop();
}

// Reordering's two "no"s. Started by fileBrowse.cpp, drawn below as pure
// functions of their age (navFolderOrder.h) until they are at rest. The flag is
// cleared before the stamp moves and set after, so the handler never pairs a
// new flag with an old stamp.
static volatile u32 carryNudgeStart = 0, backShakeStart = 0;
static volatile int carryNudgeDir = 0;
static NavRowLean rowLean;   // the end of a row (navRowLean.h)
void navRowEndPush(int dir) {
	if (navEarlyTake(dir > 0 ? KEY_RIGHT : KEY_LEFT)) return;
	const int irq = enterCriticalSection(); rowLean.push(dir); leaveCriticalSection(irq);
}
volatile bool navRowRedraw = false;   // something on the row at rest looks different now: draw it once more
// navEarly.h
static volatile unsigned earlyArrows = 0, earlyEnds = 0, earlyTaken = 0;
static volatile int earlySlot = 0;
static volatile unsigned earlyPage = 0;
static void earlyWords(int dir, bool back) {
#ifdef NAV_AHEAD
	if (!earlyPage) return;
	const unsigned from = navEarlyWordKey(earlyPage, earlySlot), to = navEarlyWordKey(earlyPage, earlySlot + dir);
	if (back) navSideWordsEarlyBack(dir > 0, from, to); else navSideWordsEarly(dir > 0, from, to);
#endif
}
void navEarlyArm(unsigned arrows, unsigned ends, int slot, unsigned page) {
	extern bool navInputPending(); extern unsigned navKeyCatcherBanked();
	const int irq = enterCriticalSection();
	// Begun while the loop was on its way here, and the press still waits for it: the next pass finds both.
	if ((earlyTaken & NavEarlySheets) || (earlyTaken && (navInputPending() || navKeyCatcherBanked()))) { leaveCriticalSection(irq); return; }
	if (earlyTaken) navEarlyCancel();
	earlyEnds = ends; earlySlot = slot; earlyPage = page; earlyArrows = arrows; leaveCriticalSection(irq);
}
void navEarlyDisarm() { earlyArrows = 0; }
unsigned navEarlyStarted() { return earlyTaken; }
bool navEarlyTake(unsigned arrow) { if (earlyTaken != arrow) return false; earlyTaken = 0; return true; }
// The box of the tile that is left goes in the same refresh, if it stands there and nothing else has the screen.
static void topScreenLeaves(bool step, int side = 0) { if (gamePreviewEarlyLeave()) return; if (!gamePreviewOwnsTopScreen() && !ThemeTextures::bgSubLocked()) topBoxEarly(step, !CASE_BODY ? TopBoxWay::Shrinks : !side ? TopBoxWay::Hinge : side > 0 ? TopBoxWay::Left : TopBoxWay::Right); }
static int earlyGlide(unsigned key) { return key == KEY_L && (earlyEnds & NavEarlyLGlides) ? -1 : key == KEY_R && (earlyEnds & NavEarlyRGlides) ? 1 : 0; }
void navEarlyStart(unsigned arrow) {
	const unsigned may = earlyArrows;
	earlyArrows = 0;
	if (!(may & arrow) || (arrow & (arrow - 1)) || showdialogbox || dboxInFrame || movingApp != -1) return;
	if (arrow & (KEY_LEFT | KEY_RIGHT)) {
		const int dir = arrow == KEY_RIGHT ? 1 : -1;
		if (earlyEnds & (dir > 0 ? NavEarlyRightEnd : NavEarlyLeftEnd)) rowLean.push(dir);
		else {
			titleboxXdest[ms().secondaryDevice] = (earlySlot + dir) * titleboxXspacing;
			titlewindowXdest[ms().secondaryDevice] = (earlySlot + dir) * 5;
			earlyWords(dir, false);
			if (!gameCaseRidesEarly(dir)) topScreenLeaves(true, dir);
		}
	} else if (arrow & NavEarlySheets) {
#ifdef NAV_AHEAD
		const int kind = arrow == KEY_Y ? NavSheetDetails : earlyEnds & NavEarlyFolderSheet ? NavSheetFolder : NavSheetSelect;
		if (dbox_Ypos != -192 || (kind == NavSheetSelect && !navSelectViewEarlyReady()) || !navSheetEarlyStart(kind)) return;
		if (kind == NavSheetSelect) { gamePreviewEarlyLeave(); navSelectViewEarly(); }
		else navFooterSheetBare(kind == NavSheetFolder);
		if (kind == NavSheetDetails) gameOverviewEarly();
		dbox_showIcon = dbox_selectMenu = dboxStopped = false;
		showdialogbox = true;
#else
		return;
#endif
	} else if (const int way = earlyGlide(arrow)) {
		titleboxXdest[ms().secondaryDevice] = (earlySlot + way) * titleboxXspacing;
		titlewindowXdest[ms().secondaryDevice] = (earlySlot + way) * 5;
	} else if (arrow & NavEarlyAside) {
		if (!navTransitionEarlyAside(arrow == KEY_R || (arrow == KEY_A && !(earlyEnds & NavEarlyABack)) ? 1 : -1, arrow & (KEY_L | KEY_R))) return;
	} else if (!navTransitionEarly(arrow == KEY_UP ? -1 : 1)) return;
	if (!(arrow & (KEY_LEFT | KEY_RIGHT | NavEarlySheets)) && !((earlyEnds & NavEarlySameTop) && !gamePreviewOwnsTopScreen() && (arrow & (KEY_UP | KEY_DOWN)))) topScreenLeaves(!(arrow & (KEY_A | KEY_B)), arrow == KEY_R ? 1 : arrow == KEY_L ? -1 : 0);
	earlyTaken = arrow;
}
static_assert(NavEarlyPen == KEY_TOUCH);
extern int last_used_box;                              // fileBrowse.cpp
static struct { int slot = -1, by, x, gives; u32 since; unsigned may, ends; bool down; } penOn;
static bool penLoop = false;
static int penStarted = 0;
static struct { volatile bool on = false; int x, at, v; } pull;     // where the pen was, the row's place without the giving, its speed (Q4 dots a refresh)
bool navEarlyPulls() { return pull.on; }
void navEarlyPull(int x) {
	const int irq = enterCriticalSection();
	pull.x = x; pull.at = titleboxXpos[ms().secondaryDevice]; pull.v = 0; pull.on = true;
	leaveCriticalSection(irq);
}
static void pullOn(bool down, int x);
void navEarlyPenAside() {
	const int irq = enterCriticalSection();
	if (pull.on) { pull.on = draggingIcons = false; titleboxXdest[ms().secondaryDevice] = titleboxXpos[ms().secondaryDevice]; }
	penOn.slot = -1; penOn.gives = 0; penLoop = false; penStarted = 0;
	leaveCriticalSection(irq);
}
static int penGives(int slot) { return slot == penOn.slot ? penOn.gives : 0; }
void navEarlyPen(bool fresh, bool down, int x, int y) {
	if (pull.on) pullOn(down, x);
	if (fresh) {
		const int by = NavFolderOrder::rowTouchOffset(x), slot = earlySlot + by;
		if (penOn.slot >= 0) navRowRedraw = true;
		penOn.slot = -1;
		if ((earlyArrows & NavEarlyPen) && !earlyTaken && !showdialogbox && !dboxInFrame && movingApp == -1 && y > 76 && y < 164 && slot >= 0 && slot <= last_used_box)
			penOn = {slot, by, x, 0, vblankCount, earlyArrows, earlyEnds, true};
	}
	if (penOn.slot < 0) return;
	const u32 age = vblankCount - penOn.since;
	const int gave = penOn.gives;
	if (penOn.down) {
		penOn.gives = std::min<int>(age + 1, 2);
		const bool pulls = down && abs(x - penOn.x) > NavFolderOrder::HoldSlopPx;
		if (!down || pulls || HG_GUEST_VALUE(age >= NavFolderOrder::HoldLiftVblanks, false)) {
			penOn.down = false; penOn.since = vblankCount;
			if (down) penOn.by = 1;                        // (no tap: it comes up at once)
			else if (penLoop && penOn.by && (penOn.may & (penOn.by > 0 ? KEY_RIGHT : KEY_LEFT)) && penOn.slot - penOn.by == earlySlot && !earlyTaken) {
				// The next tile's step, or towards the far one as L and R go to an end of the row: the pictures that brings into view are there.
				const unsigned key = penOn.by == 1 ? KEY_RIGHT : penOn.by == -1 ? KEY_LEFT : penOn.by > 0 ? KEY_R : KEY_L;
				earlyArrows = key; earlyEnds = penOn.ends | NavEarlyLGlides | NavEarlyRGlides;
				navEarlyStart(key);
				earlyArrows = 0;
				if (earlyTaken == key) penStarted = penOn.by;
			}
		}
	} else {
		// The middle one stays let in for a moment: the start, or the way back into the game, goes on from there.
		const int late = (int)age - (penOn.by ? 0 : 4);
		penOn.gives = late <= 0 ? 2 : 1;
		if (late > 1) { penOn.gives = 0; penOn.slot = -1; }
	}
	if (penOn.gives != gave) navRowRedraw = true;
}
int navEarlyPenLoop(bool waits) {
	const int irq = enterCriticalSection();
	const int started = penStarted;
	penLoop = waits; penStarted = 0;
	leaveCriticalSection(irq);
	return started;
}
void navEarlyCancel() {
#ifdef NAV_AHEAD
	if (earlyTaken & NavEarlySheets) { earlyTaken = 0; gamePreviewEarlyBack(); if (navSelectViewActive()) navSelectViewEnd(); navSheetEarlyBack(); gameOverviewEarlyBack(); return; }
#endif
	const int irq = enterCriticalSection();
	const unsigned taken = earlyTaken;
	earlyTaken = 0;
	if (taken) { topBoxBack(); gamePreviewEarlyBack(); }
	if (earlyGlide(taken)) {
		titleboxXdest[ms().secondaryDevice] = earlySlot * titleboxXspacing;
		titlewindowXdest[ms().secondaryDevice] = earlySlot * 5;
	} else if (taken & (KEY_LEFT | KEY_RIGHT)) {
		if (!(earlyEnds & (taken == KEY_RIGHT ? NavEarlyRightEnd : NavEarlyLeftEnd))) {
			titleboxXdest[ms().secondaryDevice] = earlySlot * titleboxXspacing;
			titlewindowXdest[ms().secondaryDevice] = earlySlot * 5;
			earlyWords(taken == KEY_RIGHT ? 1 : -1, true);
		}
	} else if (taken) navTransitionEarlyBack();
	leaveCriticalSection(irq);
}
static volatile bool backShakeOn = false;
static volatile int backShakeSlot = 0, backShakePage = 0;
void navCarryNudge(int dir) {
	if (ms().theme == TWLSettings::EThemeDSi) {   // the row gives as it does without a carried tile, and the tile with it
		const int irq = enterCriticalSection(); rowLean.push(dir); leaveCriticalSection(irq);
		return;
	}
	carryNudgeDir = 0;
	carryNudgeStart = vblankCount;
	carryNudgeDir = dir;
}
void navBackTileShake(int slot, unsigned delay) {
	backShakeOn = false;
	backShakeSlot = slot; backShakePage = PAGENUM;
	backShakeStart = vblankCount + delay;
	backShakeOn = true;
}
// The carry's touch-down (navCarryMotion.h): the carried tile falls into its
// seat and the row closes up around it. Started by fileBrowse.cpp once the row
// has been handed its resting spacing, drawn below as a pure function of its
// age like the two "no"s, and ended by fileBrowse.cpp once it is still.
static volatile u32 carryLandStart = 0;
static volatile int carryLandHeight = 0;
static volatile bool carryLandOn = false;
// Coming down INTO the tile at CURPOS rather than into its own seat (a drop
// on a tile open to receive it; navFolderOrder.h CarryDwell): the row closes
// up from the hovered row (NavCarryMotion::rowOffsetInto) and the entry sinks
// behind that tile.
static volatile bool carryInto = false;
// How far a folder open to receive shows it: the sheet rising in its pocket
// (px; its mouth is 6 px under the tab, so the top 5 px of paper clear it) and
// its face art lifting.
constexpr int CarryOpenSheetRise = 15, CarryOpenArtLift = 2;
void navCarryLand(int height, bool into) {
	carryLandOn = false;
	carryLandStart = vblankCount;
	carryLandHeight = height;
	carryInto = into;
	carryLandOn = true;
}
// The tile the carried entry is held over, open to receive it: a listing
// index, and how far open it is (NavCarryMotion::TargetOpen, ticked below).
static volatile int carryTargetIndex = -1;
static volatile bool carryTargetWanted = false;
static NavCarryMotion::TargetOpen carryTarget;
void navCarryTarget(int index) {
	const int irq = enterCriticalSection();
	if (index >= 0) { carryTargetIndex = index; carryTargetWanted = true; }
	else if (index == -1) carryTargetWanted = false;               // it shuts, then lets go
	else { carryTargetIndex = -1; carryTargetWanted = false; carryTarget = {}; }   // gone at once
	leaveCriticalSection(irq);
}
void navCarryTargetMoved(int index) { carryTargetIndex = index; }
bool navCarryLandStill() {
	return !carryLandOn || int(vblankCount - carryLandStart) >= NavCarryMotion::stillFrom(carryLandHeight);
}
void navCarryLandEnd() { carryLandOn = false; carryInto = false; }
// The lift, its mirror (navCarryMotion.h lifting()): the tile glides up out of
// the resting row and the row parts under it, drawn as a function of its age.
static volatile u32 carryLiftStart = 0;
static volatile int carryLiftHeight = 0;
static volatile bool carryLiftOn = false;
void navCarryLift(int height) {
	carryLiftOn = false;
	carryLiftStart = vblankCount;
	carryLiftHeight = height;
	carryLiftOn = true;
}
bool navCarryLiftStill() {
	return !carryLiftOn || int(vblankCount - carryLiftStart) >= NavCarryMotion::liftStillFrom(carryLiftHeight);
}
void navCarryLiftEnd() { carryLiftOn = false; }
// A carry step's slide (NavCarryMotion::StepShape): while an entry is lifted
// the row glides to its target instead of following it (NavMotion::follow moves
// a 76 px step 26 px in its first frame). `carryRowPx` is the position the glide
// last wrote: anything else that sets titleboxXpos (a page turn, the lift's
// hand-over) is taken as the new start, at rest.
static NavCarryMotion::Glide carryRow;
static int carryRowPx = -0x7fffffff;
// A carried folder's cards (NavCarryMotion::fanTick): they fan out as it is
// lifted, trail each step and close up one at a time at the touch-down. Ticked
// once a VBlank below, read by navLiftedFolderTileArt().
static NavCarryMotion::CardFan carryFan;
// A drop saved somewhere new renumbers the listing, and the page's tables and
// icon textures are refilled slot by slot over several frames. Drawn meanwhile,
// the row mixed the old order with the new one: for 4 frames of the drop the
// carried entry's own icon showed two slots to the left and a neighbour
// vanished. Held, the row keeps its last picture - drawn from the old tables,
// which the old raised index draws in the new order - and the new icons wait
// with it. The hold ends in two steps, because the 3D row a VBlank draws is
// rendered with the textures of the NEXT VBlank: first the row is drawn in the
// new order, and the icons it needs go up one VBlank later, just before that
// picture is rendered (let go together, one frame showed the new textures
// under the old picture).
static volatile bool carryRowHeld = false;      // no row drawn, no icon uploaded
NavFileOpsRowMotion::State NavFileOpsRowMotion::state;
static volatile bool carryIconsHeld = false;    // the new row is drawn; its icons wait one VBlank
void navCarryRowHold(bool held) {
	if (held && movingApp != -1) navTransitionFinish();   // a page turned under the carried tile lands first: held, it never would
	if (held) { carryIconsHeld = true; carryRowHeld = true; }
	else carryRowHeld = false;   // carryIconsHeld ends after the next row is drawn
}
bool navCarryRowHeld() { return carryRowHeld; }

NavRowTiles navRowTiles;
// The place of a tile that is away: where the theme's frame closes round it, a pit in the frame's own colour; elsewhere nothing.
static void drawEmptyPlace(int x, int y) {
	int count; const ThemeTextures::Pit *pit = tex().emptyPlace(count);
	for (; count > 0; --count, ++pit) d2Box(x + pit->x0, y + pit->y0, x + pit->x1, y + pit->y1, pit->colour);
}
#if NAV_ROW_PASS
// The row under the standing frame (navRowPass.h). Ticked and drawn in the VBlank handler only.
static NavRowPass rowPass;
static void pullOn(bool down, int x) {
	int &pos = titleboxXpos[ms().secondaryDevice], &goal = titleboxXdest[ms().secondaryDevice];
	const int end = last_used_box * titleboxXspacing;
	if (down) {
		const int by = pull.x - x;
		pull.x = x; pull.at += by; pull.v = (pull.v + by * 16) / 2;
		goal = pos = pull.at < 0 ? pull.at / 2 : pull.at > end ? end + (pull.at - end) / 2 : pull.at;
	} else {
		goal = std::clamp((pos + pull.v / 2 + titleboxXspacing / 2) / titleboxXspacing, 0, last_used_box) * titleboxXspacing;     // eight refreshes on
		rowPass.at(pos); rowPass.v = pull.v * 16;
		pull.on = draggingIcons = false;
	}
	navRowRedraw = true;
}
#endif

// A folder is a folder whether or not someone gave it an icon, so every folder
// tile is cut from the same derived shell and only the icon area differs. This
// is the one place that decides it; everything below asks here instead of
// testing customIcon[] again.
//
// Anything that is not a seated folder tile - the Back entry, a non-DSi theme,
// or a theme whose art the shell could not be derived from - keeps exactly the
// image it had before.
static inline bool navShellFolderTile(int slot) {
	return navFolderTile(slot) && tex().folderShellSeated();
}

static inline const glImage *navFolderTileImage(int slot) {
	// One picture for every seated folder now. Frame 3 - the same shell with a
	// mark pressed into the icon area - is gone: a folder with nothing of its
	// own is the plain shell, and what it holds is said by the art ON the shell.
	if (navShellFolderTile(slot)) return tex().folderShellImage();
	return customIcon[slot] > 0 ? tex().boxfullImage() : tex().folderImage();
}

// The art that sits ON a folder tile. (x, y) is the seat a GAME's icon occupies
// on a tile of this row, before any folder nudge: 4 px of face to its left and
// 4 to its right. Three things can be there:
//   * the folder's own assigned picture, when it has one - unchanged art,
//     unchanged bank, and the ONLY difference from before is that it is now
//     centred on the face with the game icons instead of sitting 1 px right of
//     centre (NAV_FOLDER_ART_DX);
//   * the first item's own icon on a stack of cards, when the folder has no
//     picture of its own and its contents are known;
//   * nothing at all, which is both an empty folder and a folder nobody has
//     looked inside yet - the two are never told apart by guessing.
// The stack is ONE 32x32 card sprite drawn n+1 times, back to front, each copy
// two pixels right of and above the one in front (navFolderCardsArt.h).
static void navFolderTileArt(int x, int y, int slot, bool seated, int artLift) {
	if (!seated) {
		if (customIcon[slot] > 0) drawIcon(x, y, slot);
		return;
	}
	const int seatY = y + NAV_FOLDER_ART_DY - artLift;
	const int seatX = x + NAV_FOLDER_ART_DX;
	if (customIcon[slot] > 0) { drawIcon(seatX, seatY, slot); return; }
	const int cards = NavFolderPreview::cardsBehind(slot);
	const glImage *card = tex().folderCardImage();
	if (card && cards > 0)
		for (int k = cards; k >= 0; --k)
			navTransitionSprite(seatX - cards + NAV_CARD_STEP * k, seatY - NAV_CARD_STEP * k,
					 GL_FLIP_NONE, card);
	if (NavFolderPreview::hasIcon(slot)) drawIcon(seatX - cards, seatY, slot);
}

#ifdef WIDE_TILES
bool navTilePicture(int slot) {                        // a page's title box shows the tile's picture: a folder may have none
	if (slot < 0 || bnrSysSettings[slot]) return false;
	return !isDirectory[slot] || customIcon[slot] > 0 || (navShellFolderTile(slot) && NavFolderPreview::hasIcon(slot));
}
bool navTileTabbed(int slot) { return navFolderTile(slot) && tex().folderFocusImage(0); }
int navTileOpens() { return tex().tileFace().left; }
int navTileWordTexture() { const glImage *const word = tex().selectionActionImage(int(NavSelectionAction::Open)); return word ? word->textureID : -1; }
int navTileTexture(int slot) { return (isDirectory[slot] ? navFolderTileImage(slot) : &tex().boxfullImage()[0])->textureID; }
#endif
// The same art for the raised tile of an entry being reordered, which draws
// from snapshots taken when it was picked up rather than from a live slot;
// slot 40 is the raised tile's own banner slot. `icon` is what drawIcon() draws
// the art from: -1 (slot 40) or, while that is still loading, the lifted slot.
static void navLiftedFolderTileArt(int x, int y, bool folderTile, int custom, int icon) {
	const bool seated = folderTile && tex().folderShellSeated();
	if (!seated) { if (custom > 0) drawIcon(x, y, icon); return; }
	const int seatY = y + NAV_FOLDER_ART_DY, seatX = x + NAV_FOLDER_ART_DX;
	if (custom > 0) { drawIcon(seatX, seatY, icon); return; }
	const int cards = NavFolderPreview::cardsBehind(40);
	const glImage *card = tex().folderCardImage();
	if (card && cards > 0)
		for (int k = cards; k >= 0; --k)
			navTransitionSprite(seatX - cards + NAV_CARD_STEP * k + NavCarryMotion::fanX(carryFan, k),
					 seatY - NAV_CARD_STEP * k + NavCarryMotion::fanY(carryFan, k), GL_FLIP_NONE, card);
	if (NavFolderPreview::hasIcon(40)) drawIcon(seatX - cards, seatY, icon);
}

// The theme's pre-baked folder picture sits 3px lower inside its cell than the
// box art does, which is why it was lifted. The shell inherits the box art's
// own geometry, so a shell folder must NOT be lifted.
static inline bool navFolderTileNeedsLift(int slot) {
	return customIcon[slot] <= 0 && !navShellFolderTile(slot);
}

// The raised copy of an entry being reordered draws from a snapshot taken when
// it was picked up (fileBrowse.cpp), not from a slot: `movingApp` indexes the
// whole listing, the tables above describe the page currently on screen, and
// L/R can turn that page while the entry is still in the air. Using movingApp
// as a slot is what dropped the raised default folder out of the shell branch
// on every page after the first and gave it the old dark folder picture back.
static inline const glImage *navLiftedFolderTileImage(bool folderTile, int custom) {
	if (folderTile && tex().folderShellSeated()) return tex().folderShellImage();
	return custom > 0 ? tex().boxfullImage() : tex().folderImage();
}

#if NAV_STILL_ICON_LIFT && !defined(HG_PAINTED)
static NavTileLift tileLift;
// A game's own tile: its icon where it lies, or up off the tile over its shadow (navTileLift.h).
static void drawTileIcon(int x, int y, int slot) {
	const int up = tileLift.height(slot);
	if (up) if (const glImage *shade = iconShade(slot % 6, tex().tileShade())) navTransitionSprite(x, y, GL_FLIP_NONE, shade);
	drawIcon(x, y - up, slot);
}
#else // NAV_STILL_ICON_LIFT
static inline void drawTileIcon(int x, int y, int slot) { drawIcon(x, y, slot); }
#endif // NAV_STILL_ICON_LIFT

unsigned long navLinesNow() {
	const int irq = enterCriticalSection(); const int line = REG_VCOUNT; const u32 v = vblankCount; leaveCriticalSection(irq);
	return v * NavStepTogether::Refresh + (line >= 192 ? line - 192 : line + 71);
}
// The middle of the box's drawing; no blank between the two clocks.
void navStepHalf() { const int irq = enterCriticalSection(); navStepTogether.half(navLinesNow()); leaveCriticalSection(irq); }
void navStepDrawn() {
	const int irq = enterCriticalSection();
	if (!tex().caseStageWaits()) { navStepTogether.dropped(); navTextHold(false); }
	else {
		navStepTogether.done(navLinesNow());
#ifdef HOME_GUEST_HW
		// A little after its blank: both go now, as if that blank's handler had come late. The beam is above the box's first row and the page's:
		// over the name stands the place in the row ("4 / 12"), but where the folder or Recent says it.
		const int top = navFolderLabelTop() + (navInFolderNamed() || navLibraryRecent() ? compactFontHeight() + 4 : 0);
		if (navStepTogether.lateNow(navLinesNow(), 71 + top) && ThemeTextures::caseStageMayLate()) {
			navStepTogether.state = NavStepTogether::Free;
			if (!navTextHeldNow()) navTextHold(false);        // first: its row is the higher one, and this is one store
			ThemeTextures::caseStageLate();
		}
#endif
	}
	leaveCriticalSection(irq);
}

void vBlankHandler() {
	vblankCount++;
	struct Takes { const u32 from = navLinesNow(); ~Takes() { navStepTogether.handled(int(navLinesNow() - from)); } } takes;
#ifdef START_PICTURE
	if (startPictureUp) startPictureShow();
	struct Through { ~Through() { if (startPictureUp) startPictureNext(); } } through;
#endif
	if (REG_VCOUNT >= 192 && REG_VCOUNT < 230 && navStepTogether.blank(vblankCount * NavStepTogether::Refresh)) navTextHold(false);   // the name with its box
	clipFadeStep();
	navSheetTextVBlank();
	navInputVBlank();
	navPenVBlank();
	// ISR_TOTAL. The band-limited top-screen commit below is what has to keep
	// this inside 4.0ms at p95 once a box-art swap is committed on every cursor
	// step rather than once per preview release - see nav_design.md 5.1.
	const u32 navIsrT0 = navTicks();
	navSelectViewVBlank();
	// No GL work (uploads, palette refresh, the draw) before every start-up
	// texture exists: VBLANK_GL_AFTER_TEXTURES above.
	const bool glReady = vblankTexturesReady;
	if (glReady) navTransitionVBlank();   // its snapshot re-uploads icon banks
	// Texture uploads have a tighter deadline than bitmap scanout commits.
	// Drain after the outgoing snapshot, before full-screen DMA and audio work.
	// Not while a dropped entry's page is renumbered (navCarryRowHold()).
	if (!carryIconsHeld && glReady) {
		execDeferredIconUpdates();
		loadDeferredIconPalettes();
		d2TexApplyNow();   // queued pictures belong to the frame now on screen, however late in the blank
	}

	// The top-screen commit goes out HERE, first thing, and nowhere else.
	// Issuing it from the main loop after swiWaitForVBlank() was unsafe: once
	// an iteration runs longer than a frame the vblank flag is already set, so
	// swiWaitForVBlank() returns immediately and the DMA started mid-scanout -
	// which is what put a seam across rows ~172-190 at every frame change.
	// Driven from the IRQ it cannot start anywhere but the top of vblank.
#ifdef NAV_AHEAD
	navTransitionBeside();
#endif
#ifndef HOME_GUEST
	themeCircleVBlank();
#endif
	gameManualVBlank(true);   // while a manual's page turns: the upper part of the leaf below, which is shown first, and the copy here can take all of the blank
#ifdef HOME_GUEST_HW
	{ extern void homeEndingVBlank(); homeEndingVBlank(); }   // first of what goes to the upper screen: its rows have to be there before the beam
#endif
#ifdef HOME_GUEST_HW
	navObjectGamesVBlank();   // the games that fall into the row are the lower screen's, and that is shown first: the copy for the upper one takes the processor well past its first rows here
#endif
	tex().flushBgSubCommit();
#ifndef HOME_GUEST
	d2StillVBlank();
#endif
	topBoxVBlank(ThemeTextures::bgSubCommitSeqDone());
	launchCardVBlank();
#ifndef HOME_GUEST_HW
	navObjectGamesVBlank();
#endif
	navBurstVBlank();
	// The bottom background the main thread drew since the last blank
	// (navBottomBgService): committed here, never drawn here.
	tex().flushBgMainCommit();
	gameManualVBlank(false);
    u32 sectionAt = navTicks();
    navSpanAdd(NavSpanIsrCommit, sectionAt - navIsrT0);
	navHookVBlankBeforePreview();
	gamePreviewVBlank();
    // The top screen's sprites - the volume pill, the POWER
    // reply - placed by the HUD layer from the HUD core (navHudLayer.h). After the
    // top-screen commit above, so a restored bar and the pill leaving share a VBlank.
    hudLayerVBlank();
    navHookVBlank();
    navFxVBlank();
#ifdef NAV_AHEAD
    navTransitionBesideLate();
#endif
    navFooterVBlank();
    navSpanAdd(NavSpanIsrPreview, navTicks() - sectionAt); sectionAt = navTicks();   // video page flip / mode switch
	// Keep scanout commits first. Mixer filling uses elapsed hardware time
	// and cannot wait behind the potentially long icon/texture work below.
	themeAudioVBlank();
#ifndef HOME_GUEST
	tex().drawVolumeHudLate();   // the volume pill's picture, where the main loop makes no pass
#endif

	execQueue();		   // Execute any actions queued during last vblank.
    navSpanAdd(NavSpanIsrQueue, navTicks() - sectionAt); sectionAt = navTicks();

	if (waitForNeedToPlayStopSound > 0) {
		waitForNeedToPlayStopSound++;
		if (waitForNeedToPlayStopSound == 5) {
			waitForNeedToPlayStopSound = 0;
		}
		needToPlayStopSound = false;
	}

	static bool updateFrame = true;
	// The "previous value" latches are primed on the first VBlank by the block
	// below, not by dynamic initialisers. A function-local static with a
	// non-constant initialiser compiles to __cxa_guard_acquire, which takes
	// libstdc++'s static-init mutex through pthread_mutex_lock -> mutexLock:
	// a mutex taken from an interrupt, which parks the interrupted thread for
	// good if the main thread holds it (lane/irq-context-work, hazard 1). The
	// values are the same ones the initialisers read, at the same moment.
	static bool vblankLatchesPrimed = false;
	static bool whiteScreenPrev = false;
	static int currentBgPrev = 0;
	static bool showSTARTborderPrev = false;
	static bool displayGameIconsPrev = false;
	static bool showProgressIconPrev = false;
	static bool showProgressBarPrev = false;
	static int progressBarLengthPrev = 0;
	static bool dbox_showIconPrev = false;
	static bool dbox_selectMenuPrev = false;
	static int movingAppYposPrev = 0;
	if (!vblankLatchesPrimed) {
		vblankLatchesPrimed = true;
		whiteScreenPrev = whiteScreen;
		currentBgPrev = currentBg;
		showSTARTborderPrev = showSTARTborder;
		displayGameIconsPrev = displayGameIcons;
		showProgressIconPrev = showProgressIcon;
		showProgressBarPrev = showProgressBar;
		progressBarLengthPrev = progressBarLength;
		dbox_showIconPrev = dbox_iconUp;
		dbox_selectMenuPrev = dbox_selectMenu;
		movingAppYposPrev = movingAppYpos;
	}

	if (whiteScreenPrev != whiteScreen) {
		whiteScreenPrev = whiteScreen;
		if (!whiteScreen) messagePage = false;
		updateFrame = true;
	}

	if (currentBgPrev != currentBg) {
		currentBgPrev = currentBg;
		updateFrame = true;
	}

	if (showSTARTborderPrev != showSTARTborder) {
		showSTARTborderPrev = showSTARTborder;
		updateFrame = true;
	}
	static bool sheetLiftedPrev = false;   // while Sort's sheet is drawn up there is no word on the frame (below)
	if (sheetLiftedPrev != navSelectViewQuiet()) {
		sheetLiftedPrev = !sheetLiftedPrev;
		updateFrame = true;
	}
#ifndef HOME_GUEST
	static bool waitsPrev = false;         // "Resume" on the chosen tile, or "Play" since its game was closed
	if (waitsPrev != navTileWaits()) {
		waitsPrev = !waitsPrev;
		updateFrame = true;
	}
#endif

#ifdef HOME_GUEST
	static bool heldPrev = false;          // Resume or Play under the tile (below): the held game was closed with the frame on it, and nothing else moves
	if (heldPrev != homeMenuPausedSelection()) {
		heldPrev = !heldPrev;
		updateFrame = true;
	}
#endif

	if (displayGameIconsPrev != displayGameIcons) {
		displayGameIconsPrev = displayGameIcons;
		updateFrame = true;
	}

	if (showProgressIconPrev != showProgressIcon) {
		showProgressIconPrev = showProgressIcon;
		updateFrame = true;
	}

	if (showProgressBarPrev != showProgressBar) {
		showProgressBarPrev = showProgressBar;
		updateFrame = true;
	}

	if (progressBarLengthPrev != progressBarLength) {
		progressBarLengthPrev = progressBarLength;
		updateFrame = true;
	}

	if (dbox_showIconPrev != dbox_iconUp) {
		dbox_showIconPrev = dbox_iconUp;
		updateFrame = true;
	}

	// The select-menu icon column below is drawn from this same frame, and the
	// frame is only redrawn when one of these tracked values changes. Nothing
	// ever turned the column OFF while a dialog stayed up, so it was never
	// missed - until Menu preferences, which opens inside the SELECT menu's own
	// dialog box and clears the flag. Without this the icons stayed in the last
	// rendered frame and sat over the preferences labels, which are written to
	// the text layer and do keep updating.
	if (dbox_selectMenuPrev != dbox_selectMenu) {
		dbox_selectMenuPrev = dbox_selectMenu;
		updateFrame = true;
	}

	// The same row easing closes/opens file-operation gaps after publication.
	const bool fileOpsRowMoving = !carryRowHeld && NavFileOpsRowMotion::state.tick();
	if (fileOpsRowMoving) updateFrame = true;
#ifndef HOME_GUEST
	if (glReady && rowAnew) { rowAnew = false; updateFrame = true; }
#endif
	// Move title box/window closer to destination if moved
	if (ms().theme == TWLSettings::EThemeDSi && !draggingIcons && !scrollWindowTouched) {
		if (movingApp != -1) {
			// Carried: the row glides (see carryRow above).
			int &pos = titleboxXpos[ms().secondaryDevice];
			if (pos != carryRowPx) { carryRow.x = pos * 256; carryRow.v = 0; }
			if (pos != titleboxXdest[ms().secondaryDevice] || carryRow.v) {
				NavCarryMotion::glide(carryRow, titleboxXdest[ms().secondaryDevice] * 256, NavCarryMotion::StepShape);
				pos = NavCarryMotion::px(carryRow.x);
				updateFrame = true;
			}
			carryRowPx = pos;
		}
#if NAV_ROW_PASS
		else if (ms().theme == TWLSettings::EThemeDSi) {
			if (rowPass.tick(titleboxXpos[ms().secondaryDevice], titleboxXdest[ms().secondaryDevice], navInputRuns(), navStepTogether.slot)) updateFrame = true;
		}
#endif
		else if (titleboxXpos[ms().secondaryDevice] != titleboxXdest[ms().secondaryDevice]) {
            // A fixed 3px/frame fell behind a held key indefinitely. Follow
            // the current target with bounded easing, including reversals.
            titleboxXpos[ms().secondaryDevice] = NavMotion::follow(
                titleboxXpos[ms().secondaryDevice], titleboxXdest[ms().secondaryDevice]);
            updateFrame = true;
        }
		if (movingApp == -1) { carryRowPx = -0x7fffffff; carryRow.v = 0; }

		if (titlewindowXpos[ms().secondaryDevice] > titlewindowXdest[ms().secondaryDevice]) {
			titlewindowXpos[ms().secondaryDevice] -= std::max((titlewindowXpos[ms().secondaryDevice] - titlewindowXdest[ms().secondaryDevice]) / titleboxXspeed, 1);
			updateFrame = true;
		} else if (titlewindowXpos[ms().secondaryDevice] < titlewindowXdest[ms().secondaryDevice]) {
			titlewindowXpos[ms().secondaryDevice] += std::max((titlewindowXdest[ms().secondaryDevice] - titlewindowXpos[ms().secondaryDevice]) / titleboxXspeed, 1);
			updateFrame = true;
		}
	} else if (ms().theme != TWLSettings::EThemeSaturn) {
		if (titleboxXpos[ms().secondaryDevice] > titleboxXdest[ms().secondaryDevice]) {
			titleboxXpos[ms().secondaryDevice] -= std::max((titleboxXpos[ms().secondaryDevice] - titleboxXdest[ms().secondaryDevice]) / titleboxXspeed, 1);
			updateFrame = true;
		} else if (titleboxXpos[ms().secondaryDevice] < titleboxXdest[ms().secondaryDevice]) {
			titleboxXpos[ms().secondaryDevice] += std::max((titleboxXdest[ms().secondaryDevice] - titleboxXpos[ms().secondaryDevice]) / titleboxXspeed, 1);
			updateFrame = true;
		}

		if (titlewindowXpos[ms().secondaryDevice] > titlewindowXdest[ms().secondaryDevice]) {
			titlewindowXpos[ms().secondaryDevice] -= std::max((titlewindowXpos[ms().secondaryDevice] - titlewindowXdest[ms().secondaryDevice]) / titleboxXspeed, 1);
			updateFrame = true;
		} else if (titlewindowXpos[ms().secondaryDevice] < titlewindowXdest[ms().secondaryDevice]) {
			titlewindowXpos[ms().secondaryDevice] += std::max((titlewindowXdest[ms().secondaryDevice] - titlewindowXpos[ms().secondaryDevice]) / titleboxXspeed, 1);
			updateFrame = true;
		}
	} else if (titleboxXpos[ms().secondaryDevice] != titleboxXdest[ms().secondaryDevice]) { // In saturn theme just move instantly
		titleboxXpos[ms().secondaryDevice] = titleboxXdest[ms().secondaryDevice];
		titlewindowXpos[ms().secondaryDevice] = titlewindowXdest[ms().secondaryDevice];
		updateFrame = true;
	}

	if (ms().theme == TWLSettings::ETheme3DS && rotatingCubesLoaded) {
		playRotatingCubesVideo();
	}

	if (navSlidePending) {
		navSlidePending = false;
		navVbSpanEnd(NavVbMoveToSlide);
	}

	if (fadeType) {
		if (!fadeDelay) {
			screenBrightness -= fadeSleep ? 1 : (navFastFade ? 8 : 1+(ms().theme<4 && fadeSpeed));
			if (screenBrightness < 0)
				screenBrightness = 0;
		}
		if (!fadeSpeed) {
			fadeDelay++;
			if (fadeDelay == 3)
				fadeDelay = 0;
		} else {
			fadeDelay = 0;
		}
	} else {
		if (!fadeDelay) {
			screenBrightness += fadeSleep ? 1 : (navFastFade ? 8 : 1+(ms().theme<4 && fadeSpeed));
			if (screenBrightness > 31)
				screenBrightness = 31;
		}
		if (!fadeSpeed) {
			fadeDelay++;
			if (fadeDelay == 3)
				fadeDelay = 0;
		} else {
			fadeDelay = 0;
		}
	}

	// The lid's fade (customSleep sets fadeSleep) is to black whatever the theme:
	// a light theme fades to white, and with the backlights on (the menu build
	// leaves them alone) a shut console showed a lit white page (the test DSi, owner,
	// 2026-09-23). A fade to white in progress when the lid shuts goes on to black.
	const bool fadeDark = tc().darkLoading() || fadeSleep;
	if (controlBottomBright)
		SetBrightness(0, fadeDark ? -screenBrightness : screenBrightness);
#if PORCH_UPDATES && !defined(HOME_GUEST)
	if (lidDarkTillLit && !controlTopBright && !ms().macroMode) SetBrightness(1, -screenBrightness);
	if (screenBrightness == 0) lidDarkTillLit = false;
#endif
	if (controlTopBright && !ms().macroMode)
		SetBrightness(1, fadeDark ? -screenBrightness : screenBrightness);

#if NAV_SELECT_SHEET
	if (navSelectViewActive()) {
		if (navSheetTextCanAdvance()) {
			const int next = navSelectViewPanelY();
			if (next != (int)dbox_Ypos) updateFrame = true;
			dbox_Ypos = next;
			dboxStopped = navSelectViewPanelStopped();
			dboxInFrame = next > -192 && next < 192;
			BASE_DIM(navSelectViewDim());
			bottomScreenBrightness = 255 - 16 * navSelectViewDim();
		}
	} else
#endif
	if (!navSheetTextCanAdvance()) {
		// Keep the panel frame paired with its text through a late IRQ.
	} else if (showdialogbox && !navSheetTextReady()) {
		// Assemble content while the entire panel is off screen.
		dbox_Ypos = -192; dbox_movespeed = 22;
		dboxStopped = false; dboxInFrame = false;
	} else if (showdialogbox) {
		// Dialogbox moving into view...
		dboxInFrame = true;
		if (ms().theme == TWLSettings::ETheme3DS) {
			dbox_movespeed = 0;
			if (dbox_Ypos != 0) {
				dbox_Ypos = 0;
				updateFrame = true;
			}
		}
		if (dbox_movespeed <= 1) {
			if (dbox_Ypos >= 0) {
				// dbox stopped
				if (!dboxStopped || dbox_Ypos != 0) {
					dboxStopped = true;
					dbox_movespeed = 0;
					dbox_Ypos = 0;
					bottomScreenBrightness = 127;
					BASE_DIM((0b0100 << 1));
					updateFrame = true;
				}
			} else {
				// dbox moving into view
				dbox_movespeed = 1;
			}
		} else {
			// Dbox decel
			dboxStopped = false;
			dbox_movespeed -= 1.25;
			bottomScreenBrightness -= 7;
			if (bottomScreenBrightness < 127) {
				bottomScreenBrightness = 127;
			}
			if (bottomScreenBrightness > 231)
				BASE_DIM(0);
			if (bottomScreenBrightness > 199 && bottomScreenBrightness <= 231)
				BASE_DIM((0b0001 << 1));
			if (bottomScreenBrightness > 167 && bottomScreenBrightness <= 199)
				BASE_DIM((0b0010 << 1));
			if (bottomScreenBrightness > 135 && bottomScreenBrightness <= 167)
				BASE_DIM((0b0011 << 1));
			if (bottomScreenBrightness > 103 && bottomScreenBrightness <= 135)
				BASE_DIM((0b0100 << 1));
		}
		if (dbox_movespeed) {
			dbox_Ypos += dbox_movespeed;
			updateFrame = true;
		}
	} else {
		// Dialogbox moving down...
		if (ms().theme == TWLSettings::ETheme3DS || dbox_Ypos <= -192 || dbox_Ypos >= 192) {
			// A short sheet is off the screen before its dimming has run out (two steps a refresh): the rest of it goes here.
			if (dboxStopped || dbox_Ypos != -192 || bottomScreenBrightness != 255) {
				dboxInFrame = false;
				dboxStopped = false;
				dbox_movespeed = 22;
				dbox_Ypos = -192;
				bottomScreenBrightness = 255;
				BASE_DIM(0);
				updateFrame = true;
			}
		} else {
			dbox_movespeed += 1;
			dbox_Ypos += dbox_movespeed;
			bottomScreenBrightness += 7;
			if (bottomScreenBrightness > 255) {
				bottomScreenBrightness = 255;
			}
			if (bottomScreenBrightness > 231)
				BASE_DIM(0);
			if (bottomScreenBrightness > 199 && bottomScreenBrightness <= 231)
				BASE_DIM((0b0001 << 1));
			if (bottomScreenBrightness > 167 && bottomScreenBrightness <= 199)
				BASE_DIM((0b0010 << 1));
			if (bottomScreenBrightness > 135 && bottomScreenBrightness <= 167)
				BASE_DIM((0b0011 << 1));
			if (bottomScreenBrightness > 103 && bottomScreenBrightness <= 135)
				BASE_DIM((0b0100 << 1));

			updateFrame = true;
		}
	}

#ifdef START_PICTURE
	if (startPictureUp) {}   // the tiles fall when they are to be seen
	else
#endif
	if (!whiteScreen && dropDown && ms().theme == TWLSettings::EThemeDSi) { // perform dropdown anim in the DSi theme
		static constexpr float gravity = 0.375f;
		static constexpr float restitution = 0.37f;
		
		int i2 = CURPOS - 2;
		if (i2 < 0)
			i2 += 5;

		for (int i = i2, d = 0; i < i2 + 5; i++, d++) {
			if (dropDelay[d] > 0) continue; // Skip if not ready

			int b = i % 5;
			if (dropBounce[b] < 3) {
				dropSpeed[b] += gravity;

				if (dropDownY[b] + dropSpeed[b] >= 0.0f) { // We collided, now bounce
					dropDownY[b] = 0.0f;
					dropSpeed[b] *= -restitution;
					dropBounce[b]++;
				} else
					dropDownY[b] += dropSpeed[b]; // Otherwise, move Y

				// Update drawing position
				titleboxYposDropDown[b] = (int)(floorf(dropDownY[b]));
				updateFrame = true;
			}
			else if (dropBounce[b] < 4) { // Stop dropdown
				dropDownY[b] = 0.0f;
				titleboxYposDropDown[b] = 0;
				dropBounce[b]++;
			}
		}

		// Update delays
		for (int i = 0; i < 5; i++) {
			if (dropDelay[i] > 0)
				dropDelay[i]--;
		}
	}

	// The carry's arrow (DSi theme) hangs under the raised tile: it glides out
	// from behind it once the tile is up and back in the moment the carry ends,
	// riding the tile all the while, so it never pops in or out (carryArrowOut).
	if (movingApp != -1 && !carryLiftOn && !carryLandOn && (navCarryButtonsPeek() & (KEY_A | KEY_B | KEY_X))) carryArrowRecalled = true;
	if (movingApp == -1) carryArrowRecalled = false;
	if (movingApp != -1 && ms().theme == TWLSettings::EThemeDSi) {
		const int goal = showMovingArrow && !carryArrowRecalled ? 256 : 0;
		if (carryArrowOut != goal) {
			const int d = goal - carryArrowOut;
			const int stepQ8 = d / 3 + (d > 0 ? 8 : -8);   // an ease-out, never slower than 1/32 of the way a tick
			carryArrowOut = (d > 0 ? stepQ8 >= d : stepQ8 <= d) ? goal : carryArrowOut + stepQ8;
			updateFrame = true;
		}
	} else carryArrowOut = 0;
	if (movingApp != -1 && ms().theme == TWLSettings::EThemeDSi && showMovingArrow) {
		if (movingArrowYdirection) {
			movingArrowYpos += 0.33;
			if (movingArrowYpos > 67)
				movingArrowYdirection = false;
		} else {
			movingArrowYpos -= 0.33;
			if (movingArrowYpos < 59)
				movingArrowYdirection = true;
		}
		updateFrame = true;
	}

	// Reordering's "no"s: redrawn every frame until each is at rest, and once
	// more at rest. Motion and sound pass hook: end bump, refusal.
	int carryNudgeX = 0, backShakeX = 0;
	if (applaunchprep || (movingApp == -1 && titleboxXpos[ms().secondaryDevice] != titleboxXdest[ms().secondaryDevice])) rowLean.stop();
	else if (rowLean.tick()) updateFrame = true;
	if (carryNudgeDir) {
		const u32 age = vblankCount - carryNudgeStart;
		if (age >= NavFolderOrder::NudgeFrames) carryNudgeDir = 0;
		else carryNudgeX = NavFolderOrder::nudgeOffset(age) * carryNudgeDir;
		updateFrame = true;
	}
	if (movingApp != -1) carryNudgeX += rowLean.at(0);   // the raised tile gives as the selected one does
	if (backShakeOn) {
		const int32_t age = int32_t(vblankCount - backShakeStart);
		if (age >= int(NavFolderOrder::BackShakeFrames)) backShakeOn = false;
		else if (age >= 0) backShakeX = NavFolderOrder::backShakeOffset(age);
		updateFrame = true;
	}
	// The carry's touch-down: every frame of it is drawn, and the row is in its
	// resting layout under it (see navCarryLand()).
	// The lift is drawn the same way: the row at its resting spacing, parting
	// under the tile as it rises (see navCarryLift()).
	const bool carryLanding = carryLandOn && movingApp != -1;
	const bool carryLifting = carryLiftOn && movingApp != -1 && !carryLanding;
	const bool carryBlend = carryLanding || carryLifting;
	NavCarryMotion::Pose carryLand;
	if (carryLanding) {
		carryLand = NavCarryMotion::landing(vblankCount - carryLandStart, carryLandHeight);
		updateFrame = true;
	} else if (carryLifting) {
		carryLand = NavCarryMotion::lifting(vblankCount - carryLiftStart, carryLiftHeight);
		updateFrame = true;
	}
	// The row keeps the lifted layout's gap only while the entry is up in the air.
	const bool carryGap = movingApp != -1 && !carryBlend;
	// The tile open to receive the carried entry (navCarryTarget).
	if (carryTargetIndex >= 0) {
		NavCarryMotion::targetTick(carryTarget, carryTargetWanted);
		if (!carryTargetWanted && carryTarget.x == 0 && carryTarget.v == 0) carryTargetIndex = -1;
		updateFrame = true;
	}
	// A carried folder's cards: every VBlank while it is carried (see carryFan).
	if (movingApp != -1 && movingAppIsDir) {
		NavCarryMotion::fanTick(carryFan, !carryLanding, carryRow.v, carryLanding ? int(vblankCount - carryLandStart) : -1);
		if (!NavCarryMotion::fanAtRest(carryFan)) updateFrame = true;
	} else carryFan = NavCarryMotion::CardFan{};

	if (movingAppYposPrev != movingAppYpos) {
		movingAppYposPrev = movingAppYpos;
		updateFrame = true;
	}

	if (applaunchprep && titleboxYmovepos < 192) {
		titleboxYmovepos += 5;
		updateFrame = true;
	}

	if (ms().theme == TWLSettings::EThemeHBL) {
		// Back bubbles
		for (int i = 0; i < 4; i++) {
			backBubblesYpos[i]--;
			if (backBubblesYpos[i] < -16) {
				backBubblesYpos[i] = backBubblesYpos_def[i];
			}
		}
		// Front bubbles
		for (int i = 0; i < 3; i++) {
			frontBubblesYpos[i] -= 2;
			if (frontBubblesYpos[i] < -32) {
				frontBubblesYpos[i] = frontBubblesYpos_def[i];
			}
		}
		updateFrame = true;
	}

	// Blink colon once per second
	if (colonTimer >= 60) {
		colonTimer = 0;
		showColon = !showColon;
	}

	colonTimer++;

	if (showProgressIcon) {
		/*loadingSoundTimer++;

		if (loadingSoundTimer >= 60) {
			loadingSoundTimer = 0;
			mmEffectEx(&snd_loading);
		}*/

		progressAnimDelay++;
		if (progressAnimDelay == 3) {
			progressAnimNum++;
			if (progressAnimNum > 7)
				progressAnimNum = 0;
			progressAnimDelay = 0;
			updateFrame = true;
		}
	}

#if NAV_STILL_ICON_LIFT && !defined(HG_PAINTED)
	{
		const int dev = ms().secondaryDevice;
		const bool row = ms().theme == TWLSettings::EThemeDSi && displayGameIcons && ms().animateDsiIcons && CURPOS >= 0 && CURPOS < 40;
		const bool away = !row || movingApp != -1 || carryLandOn || carryLiftOn || carryRowHeld || draggingIcons || HG_GUEST_VALUE(homePageStill, false);
		bool there = titleboxXpos[dev] == titleboxXdest[dev] && titlewindowXpos[dev] == titlewindowXdest[dev] && !scrollWindowTouched;
		for (int b = 0; b < 5; ++b) if (titleboxYposDropDown[b] != 0) there = false;
		// A page still turning or a screen still dark is not a landing yet; a scene or a preview is something else to look at.
		// (Home has a row that came up or down ready four refreshes before the menu has: its icon waits for the menu's moment.)
		if (navTransitionActive() || HG_GUEST_VALUE(false, navTransitionLanding()) || whiteScreen || !fadeType || screenBrightness != 0 || fileOpsRowMoving || homePageStill) there = false;
		const bool busy = showdialogbox || dboxInFrame || applaunchprep || startBorderZoomOut || carryNudgeDir || backShakeOn || gamePreviewOwnsTopScreen();
		if (tileLift.tick(int(navTransitionTurns() & 0xffff) * 64 + PAGENUM, CURPOS,   // another row: no height is taken over
		     row && !isDirectory[CURPOS] && !bnrSysSettings[CURPOS] && !bnriconisDSi[CURPOS], there, busy, away)) updateFrame = true;
	}
#endif // NAV_STILL_ICON_LIFT

	if (displayGameIcons || dbox_iconUp) {
		// Playback animated icons
		for (int i = 0; i < ((movingApp != -1) ? 41 : 40); i++) {
			if (bnriconisDSi[i] && playBannerSequence(i) && !updateFrame) {
				updateFrame = (displayGameIcons && (ms().theme != TWLSettings::EThemeSaturn)) ? ((i >= CURPOS-2 && i <= CURPOS+2) || i == 40) : (i == CURPOS);
			}
		}
	}

	if (ms().theme == TWLSettings::ETheme3DS) {
		if (homePageStill) startBorderZoomAnimNum = startBorderZoomAnimDelay = 0;
		else startBorderZoomAnimDelay++;
		if (startBorderZoomAnimDelay == 8) {
			startBorderZoomAnimNum++;
			if (startBorderZoomAnimSeq[startBorderZoomAnimNum] == 0) {
				startBorderZoomAnimNum = 0;
			}
			startBorderZoomAnimDelay = 0;
			updateFrame = true;
		}
	} else if (startBorderZoomOut) {
		if (useRumble) {
			rumblePos = !rumblePos;
			my_setRumble(rumblePos);
		}
		startBorderZoomAnimNum++;
		if (startBorderZoomAnimSeq[startBorderZoomAnimNum] == 0) {
			if (useRumble) {
				rumblePos = false;
				my_setRumble(rumblePos);
			}
			startBorderZoomAnimNum = 0;
			startBorderZoomOut = false;
		}
		updateFrame = true;
	} else {
		startBorderZoomAnimNum = 0;
	}

	// if (applaunchprep && ms().theme == TWLSettings::EThemeDSi && launchDotDoFrameChange) {
	// 	launchDotFrame[0]--;
	// 	if (launchDotCurrentChangingFrame >= 1)
	// 		launchDotFrame[1]--;
	// 	if (launchDotCurrentChangingFrame >= 2)
	// 		launchDotFrame[2]--;
	// 	if (launchDotCurrentChangingFrame >= 3)
	// 		launchDotFrame[3]--;
	// 	if (launchDotCurrentChangingFrame >= 4)
	// 		launchDotFrame[4]--;
	// 	if (launchDotCurrentChangingFrame >= 5)
	// 		launchDotFrame[5]--;
	// 	if (launchDotCurrentChangingFrame >= 6)
	// 		launchDotFrame[6]--;
	// 	if (launchDotCurrentChangingFrame >= 7)
	// 		launchDotFrame[7]--;
	// 	if (launchDotCurrentChangingFrame >= 8)
	// 		launchDotFrame[8]--;
	// 	if (launchDotCurrentChangingFrame >= 9)
	// 		launchDotFrame[9]--;
	// 	if (launchDotCurrentChangingFrame >= 10)
	// 		launchDotFrame[10]--;
	// 	if (launchDotCurrentChangingFrame >= 11)
	// 		launchDotFrame[11]--;
	// 	for (int i = 0; i < 12; i++) {
	// 		if (launchDotFrame[i] < 0)
	// 			launchDotFrame[i] = 0;
	// 	}
	// 	launchDotCurrentChangingFrame++;
	// 	if (launchDotCurrentChangingFrame > 11)
	// 		launchDotCurrentChangingFrame = 11;
	// }
	// if (applaunchprep && ms().theme == TWLSettings::EThemeDSi)
	// 	launchDotDoFrameChange = !launchDotDoFrameChange;

#if NAV_ROW_PASS
	// The row passes under the frame unless something else has taken it apart; then it is drawn as it always was.
	if (titleboxXpos[ms().secondaryDevice] != rowPass.px) rowPass.at(titleboxXpos[ms().secondaryDevice]);
	// A theme may put the frame off the screen: then nothing stands in the middle, and its row stays the open one.
	const bool rowFramed = tc().startBorderRenderY() < titleboxYpos + 64 && tc().startBorderRenderY() + tc().startBorderSpriteH() > titleboxYpos;
	const bool rowPlaces = ms().theme == TWLSettings::EThemeDSi && movingApp == -1 && !carryBlend && rowFramed;
	const bool rowPasses = rowPlaces && showSTARTborder && displayGameIcons && !applaunchprep && !fileOpsRowMoving && spawnedtitleboxes > 0;
	const int rowKey = rowPasses ? std::clamp(rowPass.shown(titleboxXdest[ms().secondaryDevice]), 0, std::min(spawnedtitleboxes, 40) - 1) : CURPOS;
#else
	const int rowKey = CURPOS;
#endif
	// The first row drawn after a held one lets the icons go at the next VBlank.
	if (carryIconsHeld && !carryRowHeld) { carryIconsHeld = false; updateFrame = true; }
	if (navRowRedraw) { navRowRedraw = false; updateFrame = true; }
	// The tile of the game that starts gives under the key, and is away while it is a card (launchCard.h).
	const bool cardGone = launchCardGone() && !homePageStill;   // (on Home's page it lies in the row)
	const int stands = launchCardTile() + NavUndo::sinks() + tilePageSinks() + (NavUndo::asks() << 8) + (NavUndo::counts() << 9);   // (the key's word changes with the question)
	if (static int tileWas = 0, away = -1; stands != tileWas || cardGone != (away >= 0)) {
		tileWas = stands;
		if (cardGone != (away >= 0)) { navRowTileGone(away < 0 ? CURPOS : away, away < 0); away = away < 0 ? CURPOS : -1; }
		updateFrame = true;
	}
	if (navRowTiles.begin(keysCurrent())) updateFrame = true;   // a picture away or landing
	bool paged = false;
	if (glReady) paged = tilePageFrame(updateFrame);   // a page of wide tiles has the lower screen
	if (paged) {}
	else if (glReady && navTransitionCanRender() && (updateFrame || navTransitionActive() || navTransitionKeeping()) && !carryRowHeld
        && (!(showdialogbox || dboxInFrame) || navSheetTextCanAdvance())) {
		d2Begin();
		navTransitionFrameBegin();

		int bg_R = bottomScreenBrightness / 8;
		int bg_G = (bottomScreenBrightness / 8);
		int bg_B = (bottomScreenBrightness / 8);

		if (!invertedColors) {
			d2Color(RGB15(bg_R, bg_G, bg_B));
		}

		if (ms().theme == TWLSettings::EThemeHBL) {
			// Back bubbles
			int bubbleXpos = 16;
			for (int i = 0; i < 4; i++) {
				navTransitionSprite(bubbleXpos, backBubblesYpos[i], GL_FLIP_NONE, &hblBubbles[3]);
				bubbleXpos += 64;
			}
			// Front bubbles
			bubbleXpos = 32;
			for (int i = 0; i < 3; i++) {
				navTransitionSprite(bubbleXpos, frontBubblesYpos[i], GL_FLIP_NONE, &hblBubbles[4]);
				navTransitionSprite(bubbleXpos+16, frontBubblesYpos[i], GL_FLIP_NONE, &hblBubbles[5]);
				navTransitionSprite(bubbleXpos, frontBubblesYpos[i]+16, GL_FLIP_NONE, &hblBubbles[6]);
				navTransitionSprite(bubbleXpos+16, frontBubblesYpos[i]+16, GL_FLIP_NONE, &hblBubbles[7]);
				bubbleXpos += 64;
			}
		}

		const bool emptyRow = (navLibraryRecent() || navNoGamesRow) && spawnedtitleboxes == 0;
		if (ms().theme == TWLSettings::EThemeDSi) {
			if (ms().macroMode) {
			navTransitionSprite(16 + titlewindowXpos[ms().secondaryDevice], 171, GL_FLIP_NONE,
				 tex().scrollwindowImage());
			const glImage *several = tex().barMarksImage();
			BarMarks::draw(several ? BarMarks::Most : 1, [&](int i) { return i >= spawnedtitleboxes ? 1 : bnrSysSettings[i] ? 2 : 0; }, [&](int i, int kind, int many) {
				navTransitionSprite(27 + i * BarMarks::Apart, 178, GL_FLIP_NONE, several ? &several[kind * BarMarks::Most + many - 1] : &tex().bipsImage()[kind]);
			});
			navTransitionSprite(16 + titlewindowXpos[ms().secondaryDevice], 171, GL_FLIP_NONE,
				 &tex().buttonarrowImage()[2 + scrollWindowTouched]);
			}
			// One action, one affordance: a corner arrow appears only when that
			// direction can actually turn a page, which is exactly when the top
			// screen shows its "Previous"/"Next" label un-greyed. Recent is
			// capped at one page, so it never shows either arrow.
			// navLibraryFooterAction() drops the matching touch zone in step.
			if (showLshoulder)
				navTransitionSprite(0, 171, GL_FLIP_NONE, &tex().buttonarrowImage()[0 + buttonArrowTouched[0]]);
			if (showRshoulder)
				navTransitionSprite(224, 171, GL_FLIP_H, &tex().buttonarrowImage()[0 + buttonArrowTouched[1]]);
			navTransitionRowBegin();
		}

		if (displayGameIcons || emptyRow) {
			// for (int i = 0; i < 11; i++) {
			// 		navTransitionSprite(76 + launchDotX[i], 69 + launchDotY[i], GL_FLIP_NONE,
			// 			&tex().launchdotImage()[5 & 15]);

			// 			//  &tex().launchdotImage()[(launchDotFrame[i]) & 15]);
			// 		if (launchDotX[i] == 0)
			// 			launchDotXMove[i] = true;
			// 		if (launchDotX[i] == 88)
			// 			launchDotXMove[i] = false;
			// 		if (launchDotY[i] == 0)
			// 			launchDotYMove[i] = true;
			// 		if (launchDotY[i] == 88)
			// 			launchDotYMove[i] = false;
			// 		if (launchDotXMove[i] == false) {
			// 			launchDotX[i]--;
			// 		} else if (launchDotXMove[i] == true) {
			// 			launchDotX[i]++;
			// 		}
			// 		if (launchDotYMove[i] == false) {
			// 			launchDotY[i]--;
			// 		} else if (launchDotYMove[i] == true) {
			// 			launchDotY[i]++;
			// 		}
			// }

			int spawnedboxXpos = 96;
			int iconXpos = 112;

			int realCurPos = (titleboxXpos[ms().secondaryDevice] + 32) / titleboxXspacing;
			int titleboxOffset = (realCurPos * titleboxXspacing) - (titleboxXpos[ms().secondaryDevice]);

			int maxIconNumber = (ms().theme == TWLSettings::EThemeSaturn ? 0 : 3);
            // Cull around what is physically visible, not the destination.
            // Otherwise a stream of inputs can evict the whole on-screen row.
            const int visibleCentre = ms().theme == TWLSettings::EThemeDSi ? realCurPos : CURPOS;
			auto drawRaised = [&] {
				// The raised tile, leaning toward a row end it ran into (navCarryNudge),
				// and a little into a step while the row glides under it.
				const int refusalX = carryLanding && carryLand.landed && CURPOS == backShakeSlot && PAGENUM == backShakePage ? backShakeX : 0;
				const int liftedX = 96 + carryNudgeX + refusalX + NavCarryMotion::leanPx(carryRow.v);
				// How high it is: rising (navCarryLift()), held by the carry, or
				// touching down (navCarryLand()).
				const int liftedRise = carryBlend ? NavCarryMotion::tileRise(carryLand) : movingAppYpos;
				// Its icon: its own (slot 40, sprite 6) once that is uploaded; until
				// then the slot it was lifted from lends it the one already on screen,
				// so the lift never shows a blank or an unknown-game picture.
				const int liftedIcon = movingAppIconSlot >= 0 ? movingAppIconSlot : -1;
				// Snapshot, not slot - see navLiftedFolderTileImage() above.
				// (titleboxYposDropDown is indexed mod 5 and 40 mod 5 is 0, so
				// `movingApp % 5` is the entry's own row phase on any page and
				// is left exactly as it was.)
				if (movingAppIsDir) {
					if (ms().theme == TWLSettings::ETheme3DS)
						navTransitionSprite(liftedX, titleboxYpos - liftedRise, GL_FLIP_NONE,
								 navLiftedFolderTileImage(movingAppFolderTile, movingAppCustomIcon));
					else
						navTransitionSprite(liftedX, titleboxYpos - liftedRise + titleboxYposDropDown[movingApp % 5],
								 GL_FLIP_NONE, navLiftedFolderTileImage(movingAppFolderTile, movingAppCustomIcon));
					// The folder tile's own art (its picture, or its first game's on the
					// stack of cards), seated as on the row, leaning with the tile.
					navLiftedFolderTileArt(liftedX + 16,
							 (titleboxYpos + iconYposOnTitleBox) - liftedRise + titleboxYposDropDown[movingApp % 5],
							 movingAppFolderTile, movingAppCustomIcon, liftedIcon);
				} else {
					if (!movingAppSysSettings) {
						if (ms().theme == TWLSettings::ETheme3DS) {
							navTransitionSprite(liftedX, titleboxYpos - liftedRise, GL_FLIP_NONE,
									 tex().boxfullImage());
						} else {
							navTransitionSprite(liftedX,
									 titleboxYpos - liftedRise + titleboxYposDropDown[movingApp % 5],
									 GL_FLIP_NONE, &tex().boxfullImage()[0]);
						}
					}
					if (movingAppSysSettings)
						navTransitionSprite(liftedX,
								 (titleboxYpos - 1) - liftedRise + titleboxYposDropDown[movingApp % 5],
								 GL_FLIP_NONE, &tex().settingsImage()[1]);
					else
						drawIcon(liftedX + 16, (titleboxYpos + iconYposOnTitleBox) - liftedRise + titleboxYposDropDown[movingApp % 5], liftedIcon);
				}
			};
			auto drawArrow = [&] {
				if (movingApp == -1 || ms().theme != TWLSettings::EThemeDSi || carryArrowOut <= 0) return;
				// The carry's arrow, drawn BEFORE the raised tile so the tile covers
				// it: it hangs from the tile - where it always hung (59..67, bobbing)
				// while the tile is up, lower by as much as the tile is - and slides
				// up behind it as it goes in.
				const int rise = carryBlend ? NavCarryMotion::tileRise(carryLand) : movingAppYpos;
				const int hidden = CarryArrowHide * (256 - carryArrowOut) / 256;
				navTransitionSprite(115 + carryNudgeX + NavCarryMotion::leanPx(carryRow.v),
							 int(movingArrowYpos) + (CarryArrowLift - rise) - hidden, GL_FLIP_NONE, tex().movingArrowImage());
			};
			if (movingApp != -1 && carryLanding && carryInto) { drawArrow(); drawRaised(); }
			// Pictures on their way over the frame's own tile. Each is drawn on its own tile and once more on the standing one, there
			// only inside the tile's face. art: -1 a game's, otherwise how far a folder's is lifted.
			struct { int16_t x, y; int8_t slot, art; bool seated; } over[4];
			int overs = 0;
			auto overLater = [&](int x, int y, int slot, int art, bool seated) {
#if NAV_ROW_PASS
				if (!rowPasses || bnrSysSettings[slot] || !navRowTiles.picture(slot) || overs >= 4) return;
				if (rowPass.counting || navTransitionDealing() ? slot != rowKey : std::abs(x - 112) >= 48) return;
				over[overs++] = {int16_t(rowPass.counting ? 112 : x), int16_t(y), int8_t(slot), int8_t(art), seated};
#endif
			};
			navTransitionFolder(navInFolderStands());
			for (int pos = std::max(visibleCentre - maxIconNumber, 0); pos <= std::min(visibleCentre + maxIconNumber, 39); pos++) {
				int i = pos;

				// Stop drawing if the rest of the boxes are empty (with hide empty boxes enabled)
				// An empty row that says so retains its normal start and trailing slots.
				if (ms().hideEmptyBoxes && !emptyRow && (i != 0 && i >= spawnedtitleboxes - carryGap))
					break;

				if (!carryGap) {
					spawnedboxXpos = 96 + pos * titleboxXspacing;
					iconXpos = 112 + pos * titleboxXspacing;

#if NAV_ROW_PASS
					if (rowPlaces) {
						spawnedboxXpos = 96 + titleboxXpos[ms().secondaryDevice] + rowPass.tileX(pos, showSTARTborder);
						iconXpos = spawnedboxXpos + 16;
					} else
#endif
					if (ms().theme == TWLSettings::EThemeDSi) {
						if (titleboxOffset >= 22 && titleboxOffset <= 32 && (i == realCurPos || i == realCurPos - 1)) {
							int adjust = 0;
							if (i == realCurPos)
								adjust = (titleboxOffset - 22) * 7 / 10;
							else if (i == realCurPos - 1)
								adjust = -((10 - (titleboxOffset - 22)) * 7 / 10);

							spawnedboxXpos += adjust;
							iconXpos += adjust;
						} else if (i < realCurPos) {
							spawnedboxXpos -= 7;
							iconXpos -= 7;
						} else if (i > realCurPos) {
							spawnedboxXpos += 7;
							iconXpos += 7;
						}
					}
					// Lifting or touching down: the row parting or closing up between
					// its resting place and where the carry has it.
					if (carryBlend) {
						const int spread = ms().theme == TWLSettings::EThemeDSi ? NavCarryMotion::RestSpread : 0;
						const int closeX = carryLanding && carryInto ? NavCarryMotion::rowOffsetInto(pos - CURPOS, carryLand, spread)
						                                              : NavCarryMotion::rowOffset(pos - CURPOS, carryLand, spread);
						spawnedboxXpos += closeX;
						iconXpos += closeX;
						// In the carry's own order: a drop somewhere new comes down
						// before its page is renumbered (NavCarryMotion::blendSlot).
						// Into a tile, the page already is the row without the entry.
						if (!(carryLanding && carryInto)) i = NavCarryMotion::blendSlot(pos, CURPOS, movingApp - PAGENUM * 40);
					}
				} else {
					spawnedboxXpos = 96 + 38 + pos * titleboxXspacing;
					iconXpos = 112 + 38 + pos * titleboxXspacing;

					if (i >= movingApp - (PAGENUM * 40))
						i++;
				}
				// A finished file operation eases the row into place (file ops round 2).
				if (movingApp == -1 && i >= 0 && i < 40) {
					spawnedboxXpos += NavFileOpsRowMotion::state.offset[i];
					iconXpos += NavFileOpsRowMotion::state.offset[i];
				}
				// The row takes another order: each tile on the way to its place.
				if (const int off = navTransitionDealShift(pos - CURPOS)) { spawnedboxXpos += off; iconXpos += off; }
				navTransitionRowTile(pos - CURPOS);
				if (rowLean.x) { const int give = rowLean.at(pos - CURPOS + (carryGap && pos >= CURPOS ? 1 : 0)); spawnedboxXpos += give; iconXpos += give; }
				// The Back tile or the selected tile after a refused save: the same "no".
				if (backShakeX && i == backShakeSlot && PAGENUM == backShakePage) {
					spawnedboxXpos += backShakeX;
					iconXpos += backShakeX;
				}

				// The tile open to receive the carried entry: how far open (Q8).
				const int targetOpen = carryTargetIndex >= 0 && PAGENUM * 40 + i == carryTargetIndex && ms().theme == TWLSettings::EThemeDSi
				    ? carryTarget.x : 0;
#if NAV_ROW_PASS
				// Up and down the frame's own tile stands in this one's place.
				navTransitionRowPart(rowPasses && i == rowKey ? NavRowPart::Behind : NavRowPart::Slides);
#endif
				const bool tileHere = navRowTiles.tile(i), pictureHere = navRowTiles.picture(i);   // navRowTile.h
				const int sink = navRowTiles.sink(i), pen = penGives(i), given = i == CURPOS ? launchCardTile() + tilePageSinks() : 0;   // given: Y is down on it
				const int put = given + (i == CURPOS ? NavUndo::sinks() : 0), press = pen ? std::max<int>(pen, put) : put, pressFolder = pen ? std::max<int>(pen, given) : given;
				navRowTiles.at(i, spawnedboxXpos + 32 - titleboxXpos[ms().secondaryDevice], titleboxYpos + iconYposOnTitleBox + 16 + titleboxYposDropDown[i % 5]);
				if (carryBlend && pos == CURPOS && !(carryLanding && carryInto)) {
					// The carried entry, rising or touching down: drawn below as the raised copy.
				} else if (i < spawnedtitleboxes) {
					if (isDirectory[i]) {
						// A folder opening to receive: a sheet rises in its pocket, drawn
						// behind the shell so only what clears its mouth shows.
						if (targetOpen && navFolderTile(i) && tex().folderCardImage())
							navTransitionSprite(iconXpos - titleboxXpos[ms().secondaryDevice] + NAV_FOLDER_ART_DX,
									(titleboxYpos + iconYposOnTitleBox) + NAV_FOLDER_ART_DY + titleboxYposDropDown[i % 5]
									- NavCarryMotion::openPx(carryTarget, CarryOpenSheetRise), GL_FLIP_NONE, tex().folderCardImage());
                        const int folderDistance=abs(spawnedboxXpos-titleboxXpos[ms().secondaryDevice]-96);
                        const int folderFocus=navFolderTile(i) && ms().theme==TWLSettings::EThemeDSi ? std::max(0,titleboxXspacing-folderDistance)*256/titleboxXspacing : 0;
                        const bool seatedFolder=navFolderTile(i) && ms().theme==TWLSettings::EThemeDSi;
                        const int artLift=(folderFocus*folderFocus+32768)/65536 + (targetOpen ? NavCarryMotion::openPx(carryTarget, CarryOpenArtLift) : 0);
						if (ms().theme == TWLSettings::ETheme3DS)
							navTransitionSprite(spawnedboxXpos - titleboxXpos[ms().secondaryDevice],
									 titleboxYpos, GL_FLIP_NONE,
									 navFolderTileImage(i));
						else if (tileHere)
							navTransitionSprite(spawnedboxXpos - titleboxXpos[ms().secondaryDevice],
									 (titleboxYpos - (navFolderTileNeedsLift(i) ? 3 : 0)) + titleboxYposDropDown[i % 5] + pressFolder,
									 GL_FLIP_NONE, navFolderTileImage(i));
						overLater(iconXpos - titleboxXpos[ms().secondaryDevice], (titleboxYpos + iconYposOnTitleBox) + titleboxYposDropDown[i % 5] + sink + pressFolder, i, artLift, seatedFolder);
						if (pictureHere) navFolderTileArt(iconXpos - titleboxXpos[ms().secondaryDevice],
								 (titleboxYpos + iconYposOnTitleBox) + titleboxYposDropDown[i % 5] + sink + pressFolder,
								 i, seatedFolder, artLift);
					} else if (!applaunchprep || CURPOS != i) { // Only draw the icon if we're not launching the selcted app
						if (!bnrSysSettings[i]) {
							if (ms().theme == TWLSettings::ETheme3DS) {
								navTransitionSprite(spawnedboxXpos - titleboxXpos[ms().secondaryDevice],
										 titleboxYpos, GL_FLIP_NONE,
										 tex().boxfullImage());
							} else {
								const int bx = spawnedboxXpos - titleboxXpos[ms().secondaryDevice], by = titleboxYpos + titleboxYposDropDown[i % 5];
								if (tileHere) navTransitionSprite(bx, by + press, GL_FLIP_NONE, &tex().boxfullImage()[0]);
								else if (!rowPasses) drawEmptyPlace(bx, by);
								if (i == CURPOS && !rowPasses) launchCardPiece(0, bx, by, GL_FLIP_NONE, &tex().boxfullImage()[0]);
							}
						}
						// A game opening to receive: a small folder forms - the folder's own
						// cards fan out from behind its icon, which settles onto the front
						// of the stack (navFolderCardsArt.h's stack, placed, never redrawn).
						const int formX = targetOpen ? NavCarryMotion::openPx(carryTarget, NAV_CARD_STEP) : 0;
						if (targetOpen && !bnrSysSettings[i] && tex().folderCardImage())
							for (int k = 2; k >= 1; --k)
								navTransitionSprite(iconXpos - titleboxXpos[ms().secondaryDevice] + formX * (k - 1),
										(titleboxYpos + iconYposOnTitleBox) + titleboxYposDropDown[i % 5] - formX * k,
										GL_FLIP_NONE, tex().folderCardImage());
						overLater(iconXpos - titleboxXpos[ms().secondaryDevice] - formX, (titleboxYpos + iconYposOnTitleBox) + titleboxYposDropDown[i % 5] + sink + press, i, -1, false);
						if (bnrSysSettings[i])
							navTransitionSprite(spawnedboxXpos - titleboxXpos[ms().secondaryDevice],
									 (titleboxYpos - 1) + titleboxYposDropDown[i % 5] + press,
									 GL_FLIP_NONE, &tex().settingsImage()[1]);
						else if (pictureHere)
							drawTileIcon(iconXpos - titleboxXpos[ms().secondaryDevice] - formX,
										(titleboxYpos + iconYposOnTitleBox) + titleboxYposDropDown[i % 5] + sink + press,
										i);
					}
				} else {
					// Empty box
					if (ms().theme > TWLSettings::EThemeDSi) {
						navTransitionSprite(spawnedboxXpos - titleboxXpos[ms().secondaryDevice],
								 titleboxYpos + titleboxYposDropDown[i % 5],
								 GL_FLIP_NONE, tex().boxemptyImage());
					} else {
						navTransitionSprite(spawnedboxXpos - titleboxXpos[ms().secondaryDevice],
								 titleboxYpos + titleboxYposDropDown[i % 5],
								 GL_FLIP_NONE, &tex().boxfullImage()[1]);
					}
				}
			}

			navTransitionRowTiles();
			if (navInFolderStands() >= 0) {
				navTransitionFrontComes();
				navTransitionRowPart(NavRowPart::Front);
				navInFolderFront(rowKey);
				navTransitionRowPart(NavRowPart::Slides);
			}
#if NAV_ROW_PASS
			navTransitionRowPart(NavRowPart::Slides);
			if (rowPasses) {
				// The frame's own tile: it stands, so the frame is never open. Then the pictures passing over it.
				const int give = rowLean.at(0) + (backShakeX && rowKey == backShakeSlot && PAGENUM == backShakePage ? backShakeX : 0);
				const int drop = titleboxYposDropDown[rowKey % 5];
				navTransitionRowPart(NavRowPart::Under);
				const int press = rowKey == CURPOS ? launchCardTile() + NavUndo::sinks() + tilePageSinks() : 0;
				if (!navRowTiles.tile(rowKey)) drawEmptyPlace(96 + give, titleboxYpos + drop);
				else if (isDirectory[rowKey]) navTransitionSprite(96 + give, titleboxYpos - (navFolderTileNeedsLift(rowKey) ? 3 : 0) + drop + (rowKey == CURPOS ? tilePageSinks() : 0), GL_FLIP_NONE, navFolderTileImage(rowKey));
				else if (bnrSysSettings[rowKey]) navTransitionSprite(96 + give, titleboxYpos - 1 + drop, GL_FLIP_NONE, &tex().settingsImage()[1]);
				else if (!tex().frameIsTile()) navTransitionSprite(96 + give, titleboxYpos + drop + press, GL_FLIP_NONE, &tex().boxfullImage()[0]);
				if (rowKey == CURPOS && !isDirectory[rowKey] && !bnrSysSettings[rowKey]) launchCardPiece(0, 96 + give, titleboxYpos + drop, GL_FLIP_NONE, &tex().boxfullImage()[0]);
				navTransitionRowPart(NavRowPart::Rides);
				for (int k = 0; k < overs; ++k) {
					navTransitionRowFace(over[k].x != 112 + give);   // at rest it is whole, whatever it stands out over
					if (over[k].art >= 0) navFolderTileArt(over[k].x, over[k].y, over[k].slot, over[k].seated, over[k].art);
					else drawTileIcon(over[k].x, over[k].y, over[k].slot);
				}
				navTransitionRowFace(false);
				navTransitionRowPart(NavRowPart::Slides);
			}
#endif
			// Coming down into a tile open to receive it, the carried entry is drawn
			// before the row: it sinks behind that tile (navCarryLand(..., into)).
			// Not part of the row: a page turned under it slides away without it.
			navTransitionRowPause(true);
			if (movingApp != -1 && !(carryLanding && carryInto)) { drawArrow(); drawRaised(); }
			navTransitionRowPause(false);
		}

		// Top icons for 3DS theme
		if (ms().theme == TWLSettings::ETheme3DS) {
			int topIconXpos = 116;
			for (int i = 0; i < 3; i++) {
				topIconXpos -= 16;
			}
			if ((isDSiMode() && sdFound()) || bothSDandFlashcard()) {
				//for (int i = 0; i < 2; i++) {
					topIconXpos -= 16;
				//}
				if (ms().secondaryDevice) {
					navTransitionSprite(topIconXpos, 1, GL_FLIP_NONE, &tex().smallCartImage()[2]); // SD card
				} else {
					navTransitionSprite(topIconXpos, 1, GL_FLIP_NONE,
						 &tex().smallCartImage()[(REG_SCFG_MC == 0x11) ? 1 : 0]); // Slot-1 card
				}
				topIconXpos += 32;
			} else if (ms().gbaBooter == TWLSettings::EGbaNativeGbar2 && (io_dldi_data->disc.features & FEATURE_SLOT_NDS)) {
				// for (int i = 0; i < 2; i++) {
					topIconXpos -= 16;
				//}
				//if (ms().gbaBooter == TWLSettings::EGbaGbar2) {
				//	drawSmallIconGBA(topIconXpos, 1); // GBARunner2
				//} else {
					navTransitionSprite(topIconXpos, 1, GL_FLIP_NONE, &tex().smallCartImage()[3]); // GBA Mode
				//}
				topIconXpos += 32;
			}
			if (io_dldi_data->disc.features & FEATURE_SLOT_GBA) {
				topIconXpos -= 16;
				navTransitionSprite(topIconXpos, 1, GL_FLIP_NONE,
					 &tex().smallCartImage()[0]); // Slot-1 card
				topIconXpos += 32;
			}
			navTransitionSprite(topIconXpos, 1, GL_FLIP_NONE, &tex().smallCartImage()[5]); // Pictochat
			topIconXpos += 32;
			navTransitionSprite(topIconXpos, 1, GL_FLIP_NONE, &tex().smallCartImage()[6]); // DS Download Play
			topIconXpos += 32;
			navTransitionSprite(topIconXpos, 1, GL_FLIP_NONE, &tex().smallCartImage()[7]); // Internet Browser
			topIconXpos += 32;
			navTransitionSprite(topIconXpos, 1, GL_FLIP_NONE, &tex().smallCartImage()[4]); // Manual

			// Replace by baked-in backgrounds on 3DS.

			// navTransitionSprite(0, 0, GL_FLIP_NONE, &tex().cornerButtonImage()[0]);
			// if (!sys().isRegularDS())
			// 	navTransitionSprite(256 - 44, 0, GL_FLIP_NONE, &tex().cornerButtonImage()[1]);
		}

		if (applaunchprep) {
			if (isDirectory[CURPOS]) {
				navTransitionSprite(96, (navFolderTileNeedsLift(CURPOS) ? 87 : 84) - titleboxYmovepos, GL_FLIP_NONE, navFolderTileImage(CURPOS));
				navFolderTileArt(112, 96 - titleboxYmovepos, CURPOS,
						 navFolderTile(CURPOS) && ms().theme==TWLSettings::EThemeDSi, 0);
			} else {
				if (!bnrSysSettings[CURPOS]) {
					navTransitionSprite(96, 84 - titleboxYmovepos, GL_FLIP_NONE, tex().boxfullImage());
				}
				if (bnrSysSettings[CURPOS])
					navTransitionSprite(96, 83 - titleboxYmovepos, GL_FLIP_NONE, &tex().settingsImage()[1]);
				else
					drawTileIcon(112, 96 - titleboxYmovepos, CURPOS);
			}
			// Draw dots after selecting a game/app
			dots().drawAuto();
		}
		if (showSTARTborder && displayGameIcons && (ms().theme < 4)) {
#if NAV_ROW_PASS
			if (rowPlaces) navTransitionRowPart(NavRowPart::Over);
#endif
            const int focusFrame=startBorderZoomAnimSeq[startBorderZoomAnimNum] & (tc().startBorderSpriteH()-1);
            // The folder-shaped frame belongs to the tile's silhouette, not to
            // whether someone assigned it an icon. folderFocusImage() is null
            // unless a shell was actually derived, so non-DSi themes fall
            // through to the square frame exactly as before.
            const glImage *folderFocus=navFolderTile(rowKey) ? tex().folderFocusImage(focusFrame) : nullptr;
            const int give = rowLean.at(0);
            if (folderFocus) navTransitionSprite(96+give,tc().startBorderRenderY(),GL_FLIP_NONE,folderFocus);
            else {
                navTransitionSprite(96+give,tc().startBorderRenderY(),GL_FLIP_NONE,&tex().startbrdImage()[focusFrame]);
                launchCardPiece(2,96+give,tc().startBorderRenderY(),GL_FLIP_NONE,&tex().startbrdImage()[focusFrame]);
                navTransitionSprite(96+give+tc().startBorderSpriteW(),tc().startBorderRenderY(),GL_FLIP_H,&tex().startbrdImage()[focusFrame]);
            }
			if (bnrWirelessIcon[rowKey] > 0)
				navTransitionSprite(96 + give, tc().startBorderRenderY(), GL_FLIP_NONE,
					 &tex().wirelessIcons()[(bnrWirelessIcon[rowKey] - 1) & 31]);

			if (currentBg == 1 && tc().playStopSound() && needToPlayStopSound &&
				waitForNeedToPlayStopSound == 0) {
				stopSoundDue = true;   // played by the main thread: see navPlayStopSoundIfDue()
				waitForNeedToPlayStopSound = 1;
				needToPlayStopSound = false;
			}
			// if (ms().theme == TWLSettings::EThemeDSi) {
				// navTransitionSprite(96, tc().startBorderRenderY(), GL_FLIP_NONE,
				// 	 &tex().startbrdImage()[startBorderZoomAnimSeq[startBorderZoomAnimNum] &
				// (tc().startBorderSpriteH() - 1)]); navTransitionSprite(96 + tc().startBorderSpriteW(),
				// tc().startBorderRenderY(), GL_FLIP_H,
				// 	 &tex().startbrdImage()[startBorderZoomAnimSeq[startBorderZoomAnimNum] &
				// (tc().startBorderSpriteH() - 1)]); if (bnrWirelessIcon[CURPOS] > 0) 	navTransitionSprite(96,
				// tc().startBorderRenderY(), GL_FLIP_NONE,
				// 		 &tex().wirelessIcons()[(bnrWirelessIcon[CURPOS] - 1) & 31]);
			// }
		}

		if (showSTARTborder && displayGameIcons && ms().theme == TWLSettings::EThemeDSi) {
			const auto action=navLibrarySelectionAction(rowKey);
            if(action!=NavSelectionAction::None && !navSelectViewQuiet())   // A belongs to the line on the sheet then
                navTransitionSprite(96,tc().startTextRenderY(),GL_FLIP_NONE,
                    tex().selectionActionImage(
#ifdef HOME_GUEST
                        action == NavSelectionAction::Play && homeMenuPausedSelection() ? 0 :
#else
                        action == NavSelectionAction::Play && (homePageStill || navTileWaits(rowKey)) ? 0 :
#endif
                        static_cast<int>(action)));
		}

        navTransitionRowEnd();
        // The speech-bubble tip belongs to the anchored title panel (a carry has none).
        if ((currentBg == 1 || (navTransitionActive() && movingApp == -1)) && ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL)
            drawBubble(tex().bubbleImage());

		d2Color(RGB15(31, 31, 31));
		if (dbox_Ypos != -192 || (ms().theme == TWLSettings::EThemeSaturn && currentBg == 1) || ms().theme == TWLSettings::EThemeHBL) {
			// Draw the dialog box.
			if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
				drawDbox();
				if (navFooterEnabled()) {
					// Footer B: the sheet reaches the screen's foot, its own side
					// frame (the art's plain side tiles) carried down past the
					// art's bottom edge, and its strip's paper between.
					const int panelY = (int)dbox_Ypos;
					if (!tex().sheetGoesOn()) {
						navTransitionSprite(0, panelY + 176, GL_FLIP_NONE, &tex().dialogboxImage()[10 * 16 + 0]);
						navTransitionSprite(240, panelY + 176, GL_FLIP_NONE, &tex().dialogboxImage()[10 * 16 + 15]);
					}
					navFooterDrawPanel(panelY);
				}
			}
			if (dbox_iconUp && !isDirectory[CURPOS]) {
				drawIcon(ms().rtl() ? 256 - 56 : 24,
							((ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL) ? 0 : (int)dbox_Ypos) + 24,
							CURPOS);
			}
			if (dbox_selectMenu) {
				int selIconYpos = 96;
				int selIconXpos = ms().rtl() ? 256 - 56 : 32;
				if (ms().kioskMode) {
					if (sdFound()) {
						for (int i = 0; i < 3; i++) {
							selIconYpos -= 14;
						}
					} else {
						for (int i = 0; i < 2; i++) {
							selIconYpos -= 14;
						}
					}
				} else {
					if (sdFound()) {
						for (int i = 0; i < 4; i++) {
							selIconYpos -= 14;
						}
					} else {
						for (int i = 0; i < 3; i++) {
							selIconYpos -= 14;
						}
					}
				}
				if (!sys().isRegularDS()) {
					navTransitionSprite(selIconXpos, (ms().theme == TWLSettings::EThemeSaturn ? 0 : (int)dbox_Ypos) + selIconYpos, GL_FLIP_NONE,
						 &tex().cornerButtonImage()[1]); // System Menu
					selIconYpos += 28;
				}
				if (!ms().kioskMode) {
					navTransitionSprite(selIconXpos, (ms().theme == TWLSettings::EThemeSaturn ? 0 : (int)dbox_Ypos) + selIconYpos, GL_FLIP_NONE,
						 &tex().cornerButtonImage()[0]); // Settings
					selIconYpos += 28;
				}
				if (sdFound()) {
					if (ms().secondaryDevice) {
						navTransitionSprite(selIconXpos, (ms().theme == TWLSettings::EThemeSaturn ? 0 : (int)dbox_Ypos) + selIconYpos, GL_FLIP_NONE,
							 &tex().smallCartImage()[2]); // SD card
					} else {
						navTransitionSprite(
							selIconXpos, (ms().theme == TWLSettings::EThemeSaturn ? 0 : (int)dbox_Ypos) + selIconYpos, GL_FLIP_NONE,
							&tex().smallCartImage()[(REG_SCFG_MC == 0x11) ? 1
												  : 0]); // Slot-1 card
					}
					selIconYpos += 28;
				}
				if (io_dldi_data->disc.features & FEATURE_SLOT_GBA) {
					navTransitionSprite(
						selIconXpos, (ms().theme == TWLSettings::EThemeSaturn ? 0 : (int)dbox_Ypos) + selIconYpos, GL_FLIP_NONE,
						&tex().smallCartImage()[0]); // Slot-1 card
					selIconYpos += 28;
				} else if (sys().isRegularDS() && ms().gbaBooter != 2) {
				/*	drawSmallIconGBA(selIconXpos, (ms().theme == TWLSettings::EThemeSaturn ? 0 : (int)dbox_Ypos) + selIconYpos); // GBARunner2
				} else {*/
					navTransitionSprite(selIconXpos, (ms().theme == TWLSettings::EThemeSaturn ? 0 : (int)dbox_Ypos) + selIconYpos, GL_FLIP_NONE,
						 &tex().smallCartImage()[3]); // GBA Mode
					selIconYpos += 28;
				}
				navTransitionSprite(selIconXpos, (ms().theme == TWLSettings::EThemeSaturn ? 0 : (int)dbox_Ypos) + selIconYpos, GL_FLIP_NONE,
					 tex().manualImage()); // Manual
			}
		}

		// Show button_arrowPals (debug feature)
		/*for (int i = 0; i < 16; i++) {
				for (int i2 = 0; i2 < 16; i2++) {
					glBox(i2,i,i2,i,button_arrowPals[(i*16)+i2]);
				}
			}*/
		if (whiteScreen && !navTransitionActive()) {
			u16 fillColor = (messagePage ? messagePageDark() : tc().darkLoading()) ? RGB15(0, 0, 0) : RGB15(31, 31, 31);
			if (colorTable) fillColor = colorTable[fillColor % 0x8000];
			d2Box(0, 0, 256, 192, fillColor);
		}
		if (showProgressIcon && ms().theme != TWLSettings::EThemeSaturn) {
			navTransitionSprite(ms().rtl() ? 16 : 224, 152, GL_FLIP_NONE, &tex().progressImage()[progressAnimNum]);
		}
		if (showProgressBar) {
			if (progressBarLength > 192) progressBarLength = 192;
			int barXpos = ms().rtl() ? 256 - 19 : 19;
			int barYpos = 157;
			if (ms().theme == TWLSettings::EThemeSaturn) {
				barXpos += ms().rtl() ? -12 : 12;
				barYpos += 12;
			}
			extern int getFavoriteColor(void);
			u16 fillColor = tc().progressBarUserPalette() ? progressBarColors[getFavoriteColor()] : tc().progressBarColor();
			u16 fillColorBack = tc().darkLoading() ? RGB15(6, 6, 6) : RGB15(23, 23, 23);
			if (colorTable) {
				fillColor = colorTable[fillColor % 0x8000];
				fillColorBack = colorTable[fillColorBack % 0x8000];
			}
			if (ms().rtl()) {
				d2Box(barXpos, barYpos, barXpos-192, barYpos+5, fillColorBack);
				if (progressBarLength > 0) {
					d2Box(barXpos, barYpos, barXpos-progressBarLength, barYpos+5, fillColor);
				}
			} else {
				d2Box(barXpos, barYpos, barXpos+192, barYpos+5, fillColorBack);
				if (progressBarLength > 0) {
					d2Box(barXpos, barYpos, barXpos+progressBarLength, barYpos+5, fillColor);
				}
			}
		}

		//}
		navTransitionFrameEnd();
		d2End();
		navSheetTextSubmitted((int)dbox_Ypos, dbox_Ypos != -192);
#ifdef HG_PAINTED
		GFX_FLUSH = 0;
#endif
		updateFrame = false;
	}
	topBoxVBlankLast();
	gameCaseCoverVBlank();
	launchCardVBlankLast();
#ifndef HOME_GUEST
	themeCircleVBlankLast();
#endif
	clipFadeVBlank();

	if (vblankRefreshCounter >= REFRESH_EVERY_VBLANKS) {
		if (glReady && showdialogbox && dbox_Ypos == -192) {
			// Reload the dialog box palettes here...
			reloadDboxPalette();
		} else if (glReady && !showdialogbox) {
			reloadIconPalettes();
		}
		vblankRefreshCounter = 0;
	} else {
		vblankRefreshCounter++;
	}

    navSpanAdd(NavSpanIsrDraw, navTicks() - sectionAt); sectionAt = navTicks();
	if (boxArtColorDeband) {
		//ndmaCopyWordsAsynch(0, tex().frameBuffer(secondBuffer), BG_GFX, 0x18000);
		// Not while the 8-bit video preview owns bank C: this pushes 16-bit
		// pixels to the sub screen on EVERY vblank.
		// A word at a time: the same 96 KB, in half the transfers. The DSi's
		// VRAM is on a 32-bit bus (SCFG_EXT bit 13; the test DSi's is 8307F100), and a
		// halfword transfer held the bus - and, in the emulator, the CPU - for
		// about 3 ms of every VBlank against about 1.5 (lane/renderer-speed).
		// Nor while a start's card owns it: the clip under the card, from which its label is made, was written over with the stage (garbage).
		// The same for a clip that leaves, until the layer has it (clipFade.cpp change()).
		if (!ThemeTextures::bgSubLocked() && !launchCardOn() && !clipFadeDue()
#if QUICK_SWAP_MENU
		    && !quickSwapUp()
#endif
		    )
			dmaCopyWordsAsynch(1, tex().frameBufferBot(secondBuffer), BG_GFX_SUB, 0x18000);
		secondBuffer = !secondBuffer;
	}

	// The background refresh that ran here moved to the main thread
	// (navBottomBgService, from bgOperations); see bottomBgLoad().

    navSpanAdd(NavSpanIsrTail, navTicks() - sectionAt);
#if QUICK_SWAP_MENU
	quickSwapMenuVBlank();
#endif
	navSpanAdd(NavSpanIsrTotal, navTicks() - navIsrT0);
	d2Last();
	tilePageIsr();
#ifdef NAV_AHEAD
	navSheetEarlyCopy();   // last: into the hidden page, at any line
#endif
}

static bool currentPhotoIsBootstrap = false;
static std::string currentPhotoPath;
static int currentBootstrapPhoto = 0;
static bool photoRead = false;   // photoBuffer() holds a finished picture

static void photoToScreen();
void loadPhoto(const std::string &path, const bool bufferOnly);
bool loadBootstrapScreenshot(FILE *file, const bool bufferOnly);   // false: that place holds none; nothing is changed

// behind: only made ready, the screen shows the stage without it
bool loadPhotoList(const bool behind) {
	if (!tex().photoBuffer()) {
		return false;
	}

	DIR *dir;
	struct dirent *ent;
	std::string photoDir;
	std::string dirPath = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu/photos/" : "fat:/_nds/TWiLightMenu/dsimenu/photos/";
	unsigned photos = 0;   // each has the same chance, and no list of thousands is kept for it

	if ((dir = opendir(dirPath.c_str())) == NULL) {
		dirPath = sys().isRunFromSD() ? "fat:/_nds/TWiLightMenu/dsimenu/photos/" : "sd:/_nds/TWiLightMenu/dsimenu/photos/";
		dir = opendir(dirPath.c_str());
	}

	if (dir) {
		/* print all the files and directories within directory */
		while ((ent = readdir(dir)) != NULL) {
			photoDir = ent->d_name;
			if (photoDir == ".." || photoDir == "..." || photoDir == "." || photoDir.substr(0, 2) == "._" ||
				photoDir.substr(photoDir.find_last_of(".") + 1) != "png")
				continue;

			if (rand() % ++photos == 0) currentPhotoPath = dirPath + photoDir;
		}
		closedir(dir);
		if (photos) {
			loadPhoto(currentPhotoPath, behind);
			currentPhotoIsBootstrap = false;
			return true;
		}
	}

	// If no photos found, try find a bootstrap screenshot
	FILE *file = fopen(sys().isRunFromSD() ? "sd:/_nds/nds-bootstrap/screenshots.tar" : "fat:/_nds/nds-bootstrap/screenshots.tar", "rb");
	if (!file)
		file = fopen(sys().isRunFromSD() ? "fat:/_nds/nds-bootstrap/screenshots.tar" : "sd:/_nds/nds-bootstrap/screenshots.tar", "rb");
	
	if (file) {
		std::vector<int> screenshots;
		fseek(file, 0x200, SEEK_SET);
		for (int i = 0; i < 50; i++) {
			if (fgetc(file) == 'B')
				screenshots.push_back(i);
			fseek(file, 0x18400 - 1, SEEK_CUR);
		}

		if (screenshots.size() > 0) {
			currentBootstrapPhoto = screenshots[rand() % screenshots.size()];
			fseek(file, 0x200 + 0x18400 * currentBootstrapPhoto, SEEK_SET);
			currentPhotoIsBootstrap = loadBootstrapScreenshot(file, behind);
		}
		fclose(file);
		if (screenshots.size() > 0 && currentPhotoIsBootstrap) return true;
	}

	// If no photos or screenshots found, then draw the default
	char path[64];
	snprintf(path, sizeof(path), "nitro:/languages/%s/photo_default.png", ms().getGuiLanguageString().c_str());
	currentPhotoPath = path;
	loadPhoto(path, behind);
	currentPhotoIsBootstrap = false;
	return true;
}

void reloadPhoto() {
	if (!currentPhotoIsBootstrap) {
		loadPhoto(currentPhotoPath, true);
		return;
	}

	// If no photos found, try find a bootstrap screenshot
	FILE *file = fopen(sys().isRunFromSD() ? "sd:/_nds/nds-bootstrap/screenshots.tar" : "fat:/_nds/nds-bootstrap/screenshots.tar", "rb");
	if (!file)
		file = fopen(sys().isRunFromSD() ? "fat:/_nds/nds-bootstrap/screenshots.tar" : "sd:/_nds/nds-bootstrap/screenshots.tar", "rb");
	
	if (!file) {
		return;
	}

	std::vector<int> screenshots;
	fseek(file, 0x200, SEEK_SET);
	for (int i = 0; i < 50; i++) {
		if (fgetc(file) == 'B')
			screenshots.push_back(i);
		fseek(file, 0x18400 - 1, SEEK_CUR);
	}

	if (screenshots.size() > 0) {
		fseek(file, 0x200 + 0x18400 * currentBootstrapPhoto, SEEK_SET);
		loadBootstrapScreenshot(file, true);
	}
	fclose(file);
}

void loadPhoto(const std::string &path, const bool bufferOnly) {
	std::vector<unsigned char> image;
	bool alternatePixel = false;

	if (!pngFits(path.c_str(), 208, 156, 256 * 1024) || lodepng::decode(image, photoWidth, photoHeight, path) != 0) {
		image.clear();
		// Image is too big or broken, load the default
		if (lodepng::decode(image, photoWidth, photoHeight, "nitro:/graphics/photo_default.png") != 0 || photoWidth > 208 || photoHeight > 156) {
			image.clear();
			photoWidth = photoHeight = 0;
		}
	}

	for (uint i=0;i<image.size()/4;i++) {
		u8 pixelAdjustInfo = 0;
		if (boxArtColorDeband) {
			if (alternatePixel) {
				if (image[(i*4)] >= 0x4 && image[(i*4)] < 0xFC) {
					image[(i*4)] += 0x4;
					pixelAdjustInfo |= BIT(0);
				}
				if (image[(i*4)+1] >= 0x4 && image[(i*4)+1] < 0xFC) {
					image[(i*4)+1] += 0x4;
					pixelAdjustInfo |= BIT(1);
				}
				if (image[(i*4)+2] >= 0x4 && image[(i*4)+2] < 0xFC) {
					image[(i*4)+2] += 0x4;
					pixelAdjustInfo |= BIT(2);
				}
				if (image[(i*4)+3] >= 0x4 && image[(i*4)+3] < 0xFC) {
					image[(i*4)+3] += 0x4;
					pixelAdjustInfo |= BIT(3);
				}
			}
		}
		u16 color = image[i*4]>>3 | (image[(i*4)+1]>>3)<<5 | (image[(i*4)+2]>>3)<<10 | BIT(15);
		if (image[(i*4)+3] == 255) {
			tex().photoBuffer()[i] = color;
		} else {
			tex().photoBuffer()[i] = alphablend(color, 0, image[(i*4)+3]);
		}
		if (colorTable) {
			tex().photoBuffer()[i] = colorTable[tex().photoBuffer()[i] % 0x8000] | BIT(15);
		}
		if (boxArtColorDeband) {
			if (alternatePixel) {
				if (pixelAdjustInfo & BIT(0)) {
					image[(i*4)] -= 0x4;
				}
				if (pixelAdjustInfo & BIT(1)) {
					image[(i*4)+1] -= 0x4;
				}
				if (pixelAdjustInfo & BIT(2)) {
					image[(i*4)+2] -= 0x4;
				}
				if (pixelAdjustInfo & BIT(3)) {
					image[(i*4)+3] -= 0x4;
				}
			} else {
				if (image[(i*4)] >= 0x4 && image[(i*4)] < 0xFC) {
					image[(i*4)] += 0x4;
				}
				if (image[(i*4)+1] >= 0x4 && image[(i*4)+1] < 0xFC) {
					image[(i*4)+1] += 0x4;
				}
				if (image[(i*4)+2] >= 0x4 && image[(i*4)+2] < 0xFC) {
					image[(i*4)+2] += 0x4;
				}
				if (image[(i*4)+3] >= 0x4 && image[(i*4)+3] < 0xFC) {
					image[(i*4)+3] += 0x4;
				}
			}
			color = image[i*4]>>3 | (image[(i*4)+1]>>3)<<5 | (image[(i*4)+2]>>3)<<10 | BIT(15);
			if (image[(i*4)+3] == 255) {
				tex().photoBuffer2()[i] = color;
			} else {
				tex().photoBuffer2()[i] = alphablend(color, 0, image[(i*4)+3]);
			}
			if (colorTable) {
				tex().photoBuffer2()[i] = colorTable[tex().photoBuffer2()[i] % 0x8000] | BIT(15);
			}
			if ((i % photoWidth) == photoWidth-1) alternatePixel = !alternatePixel;
			alternatePixel = !alternatePixel;
		}
	}

	photoRead = !image.empty();
	tex().photoChanged();

	if (!bufferOnly) photoToScreen();
}

static void photoToScreen() {
	u16 *bgSubBuffer = tex().beginBgSubModify();
	u16* bgSubBuffer2 = tex().bgSubBuffer2();

	// Fill area with black
	for (int y = 24; y < 180; y++) {
		dmaFillHalfWords(0x8000, bgSubBuffer + (y * 256) + 24, 208 * 2);
		if (boxArtColorDeband) {
			dmaFillHalfWords(0x8000, bgSubBuffer2 + (y * 256) + 24, 208 * 2);
		}
	}

	// Start loading
	u16 *src = tex().photoBuffer();
	u16 *src2 = tex().photoBuffer2();
	uint startX = 24 + (208 - photoWidth) / 2;
	uint y = 24 + ((156 - photoHeight) / 2);
	uint x = startX;
	for (uint i = 0; i < photoWidth * photoHeight; i++) {
		if (x >= startX + photoWidth) {
			x = startX;
			y++;
		}
		bgSubBuffer[y * 256 + x] = *(src++);
		if (boxArtColorDeband) {
			bgSubBuffer2[y * 256 + x] = *(src2++);
		}
		x++;
	}
	tex().commitBgSubModify();
}

bool loadBootstrapScreenshot(FILE *file, const bool bufferOnly) {
	// Simple check to ensure we're seeked to a BMP
	if (fgetc(file) != 'B' || fgetc(file) != 'M')
		return false;

	// All nds-bootstrap screenshots should be this size, if it's not something's wrong
	u32 bmpSize = 0;
	fread(&bmpSize, 4, 1, file);
	if (bmpSize != 0x18046)
		return false;

	fseek(file, 0x40, SEEK_CUR);
	u16 *buffer = new (std::nothrow) u16[256 * 192];
	if (!buffer || fread(buffer, 2, 256 * 192, file) != 256 * 192) {
		delete[] buffer;
		return false;
	}
	photoWidth = 208;
	photoHeight = 156;

	u16 *bgSubBuffer = tex().beginBgSubModify();
	u16* bgSubBuffer2 = tex().bgSubBuffer2();

	if (!bufferOnly) {
		// Fill area with black
		for (int y = 24; y < 180; y++) {
			dmaFillHalfWords(0x8000, bgSubBuffer + (y * 256) + 24, 208 * 2);
		}
	}

	// Start loading
	for (uint row = 0; row < photoHeight; row++) {
		for (uint col = 0; col < photoWidth; col++) {
			u16 val = buffer[(row * 12 / 10) * 256 + (col * 12 / 10)];

			// RGB 565 -> BGR 5551
			val = ((val >> 11) & 0x1F) | ((val & (0x1F << 6)) >> 1) | ((val & 0x1F) << 10) | BIT(15);
			/* if (colorTable) {
				val = colorTable[val % 0x8000] | BIT(15); // TODO: Remove this when nds-bootstrap supports color modes
			} */

			u8 y = photoHeight - row - 1;
			if (!bufferOnly) {
				bgSubBuffer[(24 + y) * 256 + 24 + col] = val;
			}
			tex().photoBuffer()[y * photoWidth + col] = val;
			if (boxArtColorDeband) {
				if (!bufferOnly) {
					bgSubBuffer2[(24 + y) * 256 + 24 + col] = val;
				}
				tex().photoBuffer2()[y * photoWidth + col] = val;
			}
		}
	}
	photoRead = true;
	tex().photoChanged();
	if (!bufferOnly) {
		tex().commitBgSubModify();
	}

	delete[] buffer;
	return true;
}

static std::string loadedDate;

void drawCurrentDate() {
	// The per-title preview owns the whole top screen while it is up. This
	// draw stamps a rectangle of theme background behind the glyphs, so it
	// would punch a hole in the image. Guarding here rather than at the call
	// site means no caller can sneak one through.
	if (gamePreviewOwnsTopScreen() || gameCoverActive()) { reloadDate = true; return; }

	// Load date
	std::string currentDate = getDate();
	if (currentDate == loadedDate && !reloadDate)
		return;

	loadedDate = currentDate;

	if (ms().macroMode) {
		tex().drawDateTimeMacro(loadedDate.c_str(), tc().dateRenderX(), tc().dateRenderY(), true);
	} else if (!tex().drawDateTime(loadedDate.c_str(), tc().dateRenderX(), tc().dateRenderY(), true)) {
		// Locked out, nothing drawn: stay flagged and try again next frame
		// rather than waiting for the string to change - which for the date
		// means tomorrow.
		loadedDate.clear();
		return;
	}

	reloadDate = false;
}

static std::string loadedTime;

// See graphics.h. The shadow-only draw is what makes this safe while a video
// preview's 8-bit page is still in VRAM: its colours come from BG_PALETTE, the
// main engine's, which the clip never touches, and nothing is written to VRAM
// until the vblank handoff publishes the whole composite at once.
void drawCurrentDateInComposite() {
	if (ms().macroMode) { drawCurrentDate(); return; }   // macro draws its bar on the main screen
	std::string currentDate = getDate();
	if (!tex().drawDateTime(currentDate.c_str(), tc().dateRenderX(), tc().dateRenderY(), true, /*shadowOnly=*/true)) return;
	loadedDate = currentDate;
	reloadDate = false;
}

void drawCurrentTimeInComposite() {
	if (ms().macroMode) { drawCurrentTime(); return; }
	std::string currentTime = retTime();
	if (currentTime[0] == ' ')
		currentTime[0] = '0';
	currentTime[2] = showColon ? ':' : ' ';
	if (!tex().drawDateTime(currentTime.c_str(), tc().timeRenderX(), tc().timeRenderY(), false, /*shadowOnly=*/true)) return;
	loadedTime = currentTime;
	reloadTime = false;
}

void drawCurrentTime() {
	// Same as drawCurrentDate. This one matters most: showColon flips every
	// 60 frames, so the string changes every second and the cache would not
	// stop it re-stamping over the preview once a second, forever.
	if (gamePreviewOwnsTopScreen() || gameCoverActive()) { reloadTime = true; return; }

	// Load time
	std::string currentTime = retTime();
	if (currentTime[0] == ' ')
		currentTime[0] = '0';
	currentTime[2] = showColon ? ':' : ' ';

	if (currentTime == loadedTime && !reloadTime)
		return;

	loadedTime = currentTime;

	if (ms().macroMode) {
		tex().drawDateTimeMacro(currentTime.c_str(), tc().timeRenderX(), tc().timeRenderY(), false);
	} else if (!tex().drawDateTime(currentTime.c_str(), tc().timeRenderX(), tc().timeRenderY(), false)) {
		loadedTime.clear();   // see drawCurrentDate: retry, do not drop the update
		return;
	}

	reloadTime = false;
}

void clearBoxArt() {
	if (ms().macroMode || gamePreviewOwnsTopScreen()) return;
	// No VCOUNT spin and no 96KB read-back of VRAM on the move path. The stock
	// commitBgSubModify() busy-waits for REG_VCOUNT == 191, so an iteration
	// landing just after scanline 191 burned almost a whole frame here, on
	// every cursor step - and the browse loop polls the keys once per
	// iteration. Compose into the shadow buffer and let the VBlank IRQ issue
	// the DMA, exactly as the preview's release path already does.
	//
	// Nestable: updateBoxArt() wraps the clear and the draw in one batch, and
	// this must not end that batch early.
	// drawOverBoxArt() commits its own band through commitArtRect(), which is
	// the only commit this needs: no VCOUNT spin, no 96KB, and no read-back,
	// because the band is the art rect and the clock, date and shoulder labels
	// are all outside it. A full-screen queueBgSubCommit() here would also copy
	// field A over field B for the whole screen, which is exactly wrong when
	// the photo's second field is a different image.
	const bool wasDeferred = tex().bgSubDeferred();
	if (!wasDeferred) tex().deferBgSub(true);
	tex().drawOverBoxArt(photoWidth, photoHeight);
	if (!wasDeferred) tex().deferBgSub(false);

	extern uint boxArtWidth, boxArtHeight;
	boxArtWidth = boxArtHeight = 0;
}

// static char videoFrameFilename[256];

#ifndef HOME_GUEST
// The new theme's places and pictures under the row that stands (themeLive.cpp), as graphicsInit() puts them up at a start.
void graphicsThemeCame() {
	titleboxYpos = tc().titleboxRenderY();
	bubbleYpos = tc().bubbleTipRenderY();
	bubbleXpos = tc().bubbleTipRenderX();
	bottomBgState = 0;
	bottomBgLoad(0, true);
	bottomBgRefresh();
	rowAnew = true;   // the row is drawn only when something on it has changed
}
void graphicsThemeTop() {
	const bool stage = ms().theme == TWLSettings::EThemeDSi && ms().showBoxArt != 0;   // as graphicsInit()
	tex().drawTopBg(stage);
	tex().drawProfileName();
	reloadDate = reloadTime = true;
	drawCurrentDate();
	drawCurrentTime();
	if (ms().showPhoto && tc().renderPhoto()) {
		if (!photoRead || !tex().photoBuffer()) loadPhotoList(stage);
		else {                                 // the same photo in the new frame: nothing of it is the theme's
			tex().photoChanged();
			if (!stage) photoToScreen();
		}
	}
	tex().drawVolumeHud();
	tex().drawBatteryImageCached();
}
#endif

void graphicsInit() {
	logPrint("graphicsInit()\n");

	// for (int i = 0; i < 12; i++) {
	// 	launchDotFrame[i] = 5;
	// }

	if (ms().theme == TWLSettings::EThemeDSi) {
		titleboxXspeed = 8;
		iconYposOnTitleBox = 13;
	}

	for (int i = 0; i < 5; i++) {
		dropBounce[i] = 0;
		dropSpeed[i] = initialDropSpeed;

		if (ms().theme == TWLSettings::ETheme3DS || ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL) {
			dropDownY[i] = 0.0f;
			titleboxYposDropDown[i] = 0;
		} else {
			dropDownY[i] = -85.0f - 80.0f;
			titleboxYposDropDown[i] = dropDownY[i];
		}
	}
	int dropDownType = rand() % 4;
	switch (dropDownType) {
		// Left to Right
		case 0:
			for (int i = 0; i < 5; i++) dropDelay[i] = 6 + i * 4;
			break;

		// Right to Left
		case 1:
			for (int i = 0; i < 5; i++) dropDelay[i] = 6 + (4-i) * 4;
			break;

		// V-Shape (\/)
		case 2:
			dropDelay[2] = 8;
			for (int i = 1; i <= 2; i++) {
				dropDelay[2+i] = 8+(i*3);
				dropDelay[2-i] = 8+(i*3);
			}
			break;

		// Inverted V-Shape (/\)
		case 3:
		default:
			dropDelay[2] = 14;
			for (int i = 1; i <= 2; i++) {
				dropDelay[2+i] = 14-(i*3);
				dropDelay[2-i] = 14-(i*3);
			}
			break;
	}
	dropDown = false;

	titleboxXpos[0] = ms().cursorPosition[0] * titleboxXspacing;
	titleboxXdest[0] = ms().cursorPosition[0] * titleboxXspacing;
	titlewindowXpos[0] = ms().cursorPosition[0] * 5;
	titlewindowXdest[0] = ms().cursorPosition[0] * 5;
	titleboxXpos[1] = ms().cursorPosition[1] * titleboxXspacing;
	titleboxXdest[1] = ms().cursorPosition[1] * titleboxXspacing;
	titlewindowXpos[1] = ms().cursorPosition[1] * 5;
	titlewindowXdest[1] = ms().cursorPosition[1] * 5;

	SetBrightness(0, tc().darkLoading() ? -31 : 31);
	SetBrightness(1, tc().darkLoading() && !ms().macroMode ? -31 : 31);

	// videoSetup() Called here before.
	// REG_BLDCNT = BLEND_SRC_BG3 | BLEND_FADE_BLACK;

	// swiWaitForVBlank();
	titleboxYpos = tc().titleboxRenderY();
	bubbleYpos = tc().bubbleTipRenderY();
	bubbleXpos = tc().bubbleTipRenderX();

	if (ms().theme == TWLSettings::ETheme3DS) {
		//tex().load3DSTheme();
		rocketVideo_videoYpos = std::clamp(tc().rotatingCubesRenderY(), 0, 192 - int(rocketVideo_height));   // after the film is read: it stays on the screen
	}

	// Where box art stands on the stage, the menu comes up with the empty stage too: the photo, or its "No photo.", stood
	// there for a second until the first preview came.
	const bool stage = ms().theme == TWLSettings::EThemeDSi && ms().showBoxArt != 0;
	if (!ms().macroMode) {
		tex().drawTopBg(stage);
	}
	bottomBgLoad(false, true);
	// consoleDemoInit();

	if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
		tex().drawProfileName();
	}

	drawCurrentDate();
	drawCurrentTime();

	// printf("drawn bgload");
	// while (1) {}
	if (!ms().macroMode && ms().showPhoto && tc().renderPhoto()
#ifdef HOME_GUEST
	    && !stage                                  // nobody ever sees it there (objectPhotoHidden), and a pause stood a quarter of a second for it
#endif
	) {
		srand(time(NULL));
		loadPhotoList(stage);
	}

	if (ms().theme == TWLSettings::EThemeHBL) {
		u16* newPalette = (u16*)bubblesPal;
		if (colorTable) {
			for (int i2 = 0; i2 < 6; i2++) {
				*(newPalette+i2) = colorTable[*(newPalette+i2) % 0x8000];
			}
		}

		// Load the texture here.
		hblBubblesID = d2LoadTileSetKept(hblBubbles,   // pointer to glImage array
					   kBubbleTileW,	// sprite width
					   kBubbleTileH,	// sprite height
					   kBubbleBitmapW,	// bitmap width
					   kBubbleBitmapH,	// bitmap height
					   GL_RGB16,	   // texture type for glTexImage2D() in videoGL.h
					   TEXTURE_SIZE_32, // sizeX for glTexImage2D() in videoGL.h
					   TEXTURE_SIZE_64, // sizeY for glTexImage2D() in videoGL.h
					   TEXGEN_OFF | GL_TEXTURE_COLOR0_TRANSPARENT, // param for glTexImage2D() in videoGL.h
					   6,	    // Length of the palette to use (6 colors)
					   (u16 *)newPalette, // Load our 16 color tiles palette
					   (u8 *)bubblesBitmap   // image data generated by GRIT
		);
	}

	tex().drawVolumeHud();
	tex().drawBatteryImageCached();
	HG_NOT_IN_GUEST(irqSet(IRQ_VBLANK, vBlankHandler)); // Home: the runtime's VBlank IRQ stays (it counts); hgVBlankHook calls this handler
	HG_NOT_IN_GUEST(irqEnable(IRQ_VBLANK));
	HG_NOT_IN_GUEST(irqSet(IRQ_VCOUNT, frameRateHandler)); // Home: no VCount IRQ (only the 3DS theme's cubes video uses it)
	HG_NOT_IN_GUEST(irqEnable(IRQ_VCOUNT));
	// consoleDemoInit();
}
