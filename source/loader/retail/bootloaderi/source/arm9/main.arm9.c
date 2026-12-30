/*
 main.arm9.c

 By Michael Chisholm (Chishm)

 All resetMemory and startBinary functions are based
 on the MultiNDS loader by Darkain.
 Original source available at:
 http://cvs.sourceforge.net/viewcvs.py/ndslib/ndslib/examples/loader/boot/main.cpp

 License:
    NitroHax -- Cheat tool for the Nintendo DS
    Copyright (C) 2008  Michael "Chishm" Chisholm

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#define ARM9
#undef ARM7

#pragma GCC optimize("Os") // 4 KB for all of this program, its stacks included (load.ld)

#include <stddef.h> // NULL
#include <nds/memory.h>
#include <nds/arm9/background.h>
#include <nds/arm9/video.h>
#include <nds/interrupts.h>
#include <nds/timers.h>
#include <nds/ipc.h>
#include <nds/system.h>

#include "common.h"
#include "igm_text.h"
#include "locations.h"
#include "loading.h"
#ifdef HOME_BREW
#include "home_brew.h"
#endif
#include "../../../waitscene/waitscene.h"
#include "../../../waitscene/sign.h"
#include "../../../beadsound/voice.h"

#define REG_MBK_CACHE_START	0x4004044

extern void arm9_clearCache(void);
extern u32 arm9_tcm(u32 on);
extern void arm9_sceneOn(u32 irq);
extern void arm9_sceneOff(void);
extern void arm9code(u32* addr);

u32* arm9executeAddress = NULL;
bool arm9_supportsDSiMode = false;
bool dsiModeConfirmed = false;
static bool colorLutEnabled = false;
bool arm9_boostVram = false;
#ifdef HOME_GUEST
bool arm9_homeGuestReserved = false;
volatile u32 arm9_homeSeal = 0;
volatile u32 arm9_cardKeys = 0;	// where the table behind DS cards' keys lies, for the console's own menu (homeGuestInstall.c)
volatile u32 arm9_homeBytes = 0;	// Home's image: so long it is,
volatile u32 arm9_homeRead = 0;	// and so much of it has been read (WAIT_NO_IMAGE: it is none)
#endif
u32 arm9_SCFG_EXT = 0;
u16 arm9_SCFG_CLK = 0;
volatile bool esrbScreenPrepared = false;
volatile bool esrbOnlineNoticeFound = false;
volatile bool esrbOnlineNoticeDisplayed = false;
volatile bool noWhiteFade = false;
volatile bool topScreenFadedIn = false;
volatile bool bottomScreenFadedIn = false;
volatile bool esrbImageLoaded = false;
volatile int arm9_stateFlag = ARM9_BOOT;
volatile u32 arm9_waitLeft = 0;	// how long the loading still takes, for the scene

void transferToArm7(int slot) {
	*((vu8*)(REG_MBK_CACHE_START+slot)) |= 0x1;
}

void transferToArm9(int slot) {
	*((vu8*)(REG_MBK_CACHE_START+slot)) &= 0xFE;
}

void initMBKARM9(void) {
	// Default DSiWare settings

	// WRAM-B fully mapped to arm7 // inverted order
	*(vu32*)REG_MBK2 = 0x9195999D;
	*(vu32*)REG_MBK3 = 0x8185898D;

	// WRAM-C fully mapped to arm7 // inverted order
	*(vu32*)REG_MBK4 = 0x9195999D;
	*(vu32*)REG_MBK5 = 0x8185898D;

	// WRAM-A not mapped (reserved to arm7)
	REG_MBK6 = 0x00000000;
	// WRAM-B mapped to the 0x3740000 - 0x37BFFFF area : 512k // why? only 256k real memory is there
	REG_MBK7 = 0x07C03740; // Same as DSiWare
	// WRAM-C mapped to the 0x3700000 - 0x373FFFF area : 256k
	REG_MBK8 = 0x07403700; // Same as DSiWare
}

void initMBKARM9_dsiMode(void) {
	*(vu32*)REG_MBK1 = *(u32*)0x02FFE180;
	*(vu32*)REG_MBK2 = *(u32*)0x02FFE184;
	*(vu32*)REG_MBK3 = *(u32*)0x02FFE188;
	*(vu32*)REG_MBK4 = *(u32*)0x02FFE18C;
	*(vu32*)REG_MBK5 = *(u32*)0x02FFE190;
	REG_MBK6 = *(u32*)0x02FFE194;
	REG_MBK7 = *(u32*)0x02FFE198;
	REG_MBK8 = *(u32*)0x02FFE19C;
	WRAM_CR = *(u8*)0x02FFE1AF;
}

void SetBrightness(u8 screen, s8 bright) {
	if (noWhiteFade && bright > 0) {
		bright -= bright*2;
	}

	u16 mode = 1 << 14;

	if (bright < 0) {
		mode = 2 << 14;
		bright = -bright;
	}
	if (bright > 31) {
		bright = 31;
	}
	*(vu16*)(0x0400006C + (0x1000 * screen)) = bright + mode;
}

void fadeIn(u8 screens) {
	for (int i = 25; i >= 0; i--) {
		if (screens & BIT(0)) {
			SetBrightness(0, i);
		}
		if (screens & BIT(1)) {
			SetBrightness(1, i);
		}
		while (REG_VCOUNT != 191);
		while (REG_VCOUNT == 191);
	}
}

void fadeOut(u8 screens) {
	for (int i = 0; i <= 25; i++) {
		if (screens & BIT(0)) {
			SetBrightness(0, i);
		}
		if (screens & BIT(1)) {
			SetBrightness(1, i);
		}
		while (REG_VCOUNT != 191);
		while (REG_VCOUNT == 191);
	}
}

void waitFrames(int frames) {
	for (int i = 0; i < frames; i++) {
		while (REG_VCOUNT != 191);
		while (REG_VCOUNT == 191);
	}
}

/*-------------------------------------------------------------------------
The scene that the first program started (../waitscene/waitscene.h) goes on
over all of this one: its code, its state and its pictures are in the ITCM
and in video memory, so none of that is cleared until it is over. Then the
screens are made what they would have been without it.
--------------------------------------------------------------------------*/
volatile bool arm9_scene = false;
volatile u8 arm9_wanted = 0;	// Home is, by a press of POWER (the ARM7's to say)
#define scene arm9_scene
static u32 tcmBefore = 0;
static u32 waitTold = 0;
static bool sceneTold = false;		// its numbers are in the mailbox, or the ARM7 has them
static bool sceneBlack = false;		// the leap ended in black, as the program begins
static bool sceneClear = false;		// the screens were to be cleared for the game meanwhile

// what the leap ended in, over both screens; under a colour filter that is dark or turned round, black (SetBrightness)
static void __attribute__((noinline)) coverScreens(void) {
	*(vu16*)0x0400006C = *(vu16*)0x0400106C = sceneBlack || noWhiteFade ? 0x801F : 0x401F;
}

static void initScreens(void) {
	VRAM_A_CR = 0x80;
	VRAM_B_CR = 0x80;
	// Don't mess with the VRAM used for execution
	//VRAM_C_CR = 0x80;
	//VRAM_D_CR = 0;
	VRAM_E_CR = 0x80;
	VRAM_F_CR = 0x80;
	VRAM_G_CR = 0x80;
	VRAM_H_CR = 0x80;
	VRAM_I_CR = 0x80;
	dmaFill9(0, BG_PALETTE, 2*1024);
	dmaFill9(0, OAM, 2*1024);
	// off is white, whatever the brightness, and filling the banks takes more than half a refresh: after a leap into black
	// both stay on without a layer, which is colour 0, cleared above
	REG_DISPCNT = REG_DISPCNT_SUB = sceneBlack << 16;
	for (vu16 *p = (vu16*)&REG_DISPCNT + 2; p <= (vu16*)&REG_MASTER_BRIGHT; p++)
	{
		// Skip VCOUNT. Writing to it was setting it to 0 causing a frame to be
		// misrendered. This can also have side effects on 3DS, even though the
		// official TWL_FIRM can recover from it.
		if (p != (vu16*)&REG_VCOUNT)
			*p = 0;
	}
	for (vu16 *p = (vu16*)&REG_DISPCNT_SUB + 2; p <= (vu16*)&REG_MASTER_BRIGHT_SUB; p++)
	{
		*p = 0;
	}
	coverScreens();
	dmaFill9(0, VRAM_A, 0x20000*3);		// Banks A, B, C
	dmaFill9(0, VRAM_D, 272*1024);		// Banks D (excluded), E, F, G, H, I

	GFX_STATUS = 0;

	//VRAM_A_CR = 0;
	VRAM_B_CR = 0;
	// Don't mess with the ARM7's VRAM
	//VRAM_C_CR = 0;
	//VRAM_D_CR = 0;
	VRAM_E_CR = 0;
	VRAM_F_CR = 0;
	VRAM_G_CR = 0;
	VRAM_H_CR = VRAM_ENABLE | VRAM_H_SUB_BG;
	VRAM_I_CR = VRAM_ENABLE | VRAM_I_SUB_BG_0x06208000;

	REG_DISPCNT = MODE_FB0;
	REG_DISPCNT_SUB = MODE_3_2D | DISPLAY_BG3_ACTIVE;
	REG_BG3CNT_SUB = (u16)BgSize_B8_256x256;

	REG_BG2PA_SUB = REG_BG2PD_SUB = 0x0100;
	REG_BG3PA_SUB = 0x0100;
	REG_BG3PD_SUB = 0x0100;

	REG_POWERCNT = BIT(0) | BIT(1) | BIT(9) | BIT(15); // POWER_LCD | POWER_2D_A | POWER_2D_B | POWER_SWAP_LCDS
}

static void clearScreens(void) {
	REG_DISPSTAT = 0;
	VRAM_A_CR = 0;
	VRAM_H_CR = 0;
	VRAM_I_CR = 0;
	REG_DISPCNT = REG_DISPCNT_SUB = sceneBlack << 16; // off is white; on without a layer is colour 0, cleared
	REG_BG3CNT_SUB = 0;
	// the two layers' scales stay at 1.0, as a game's own library sets them: nothing can read them back, and Home's painter
	// (sv_watch.h) has to know what a game that never writes them has
	REG_BG2PA_SUB = REG_BG2PD_SUB = 0x0100;
	REG_BG3PA_SUB = REG_BG3PD_SUB = 0x0100;
	REG_POWERCNT = 0x820F;
	SetBrightness(0, 0);
	SetBrightness(1, 0);
}

static void clearTcm(int from, int bytes) {
	for (int i = from; i < from+bytes; i += 4) {
		*(vu32*)i = 0x00000000;
	}
}

static void sceneEnd(void) {
	scene = false;
#if WAIT_VOICE && WAIT_SCENE != 1
	if (waitPlayer->say && arm9_stateFlag == ARM9_DISPERR) {
		((Voice*)waitPlayer->say)->word = VOICE_HUSH;
	}
#endif
#ifndef HOME_BREW                       /* nobody there asks for its numbers, and the program finds the mailbox empty */
	if (!sceneTold) {
		waitPlayer->tell(); // while its code is still to be found at its address
	}
#endif
	arm9_sceneOff();
	sceneBlack = REG_MASTER_BRIGHT >> 14 == 2;
	coverScreens(); // first of all: it may be in the middle of a picture
	REG_IE = 0;
	REG_IF = ~0;
	TIMER_CR(3) = 0;
	clearTcm(0x00000000, 32*1024);
	clearTcm(0x00800000, 16*1024);
	arm9_tcm(tcmBefore);
	initScreens();
	if (sceneClear) {
		clearScreens();
	}
}

/*-------------------------------------------------------------------------
arm9_main

Clears the ARM9's DMA channels and resets video memory
Jumps to the ARM9 NDS binary in sync with the display and ARM7
Written by Darkain.
Modified by Chishm:
 * Changed MultiNDS specific stuff
--------------------------------------------------------------------------*/
void arm9_main(void) {
 	register int i, reg;
  
	// Set shared ram to ARM7
	WRAM_CR = 0x03;
	REG_EXMEMCNT = 0xE880;

	initMBKARM9();

	arm9_stateFlag = ARM9_START;

	REG_IME = 0;
	REG_IE = 0;
	REG_IF = ~0;

	arm9_clearCache();

	tcmBefore = arm9_tcm(BIT(16) | BIT(18));
	scene = waitAliveAt(WAIT_CODE - 0x01000000);
	if (!scene) {
		arm9_tcm(tcmBefore);
		clearTcm(0x00000000, 32*1024); // Clear ITCM
	}
	clearTcm(0x00800000, 16*1024); // Clear DTCM

	arm9_stateFlag = ARM9_MEMCLR;

	// Clear out ARM9 DMA channels
	for (i = 0; i < 4; i++) {
		DMA_CR(i) = 0;
		DMA_SRC(i) = 0;
		DMA_DEST(i) = 0;
		if (i < 3 || !scene) { // the last one is the scene's clock
			TIMER_CR(i) = 0;
			TIMER_DATA(i) = 0;
		}
		for(reg=0; reg<0x1c; reg+=4)*((vu32*)(0x04004104 + ((i*0x1c)+reg))) = 0;//Reset NDMA.
	}

	// Clear out FIFO
	REG_IPC_SYNC = 0;
	REG_IPC_FIFO_CR = IPC_FIFO_ENABLE | IPC_FIFO_SEND_CLEAR;
	REG_IPC_FIFO_CR = 0;

#ifndef HOME_BREW                       /* only a game's start writes a filter */
	if (*(u16*)(CARDENGINEI_ARM9_CLUT_BUFFERED_LOCATION+2) == 0xEA00) {
		const u32 flags = *(u32*)(CARDENGINEI_ARM9_CLUT_BUFFERED_LOCATION+4);
		noWhiteFade = ((flags & BIT(0)) || (flags & BIT(1)));
		sceneBlack = noWhiteFade; // without a scene too: the screens stay on, black
	}
#endif

	if (!scene) {
		initScreens();
	}

	esrbOnlineNoticeFound = (*(u32*)IMAGES_LOCATION == 0x494C4E4F); // 'ONLI'

	if (scene) {
		REG_DISPSTAT = DISP_VBLANK_IRQ;
		REG_IE = IRQ_VBLANK;
		for (u32 i = 0; i < SIGN_CARRY->bytes/4; i++) {
			((vu32*)(SIGN_CODE - 0x01000000))[i] = SIGN_CARRY->code[i];
		}
		*(vu32*)(SIGN_CARRY->wanted - 0x01000000) = (u32)&arm9_wanted;
		arm9_sceneOn(SIGN_CARRY->irq); // from here on the player is at its address
		waitPlayer->part = WAIT_IN_SECOND;
	}

	// Return to passme loop
	//*(vu32*)0x02FFFE04 = (u32)0xE59FF018; // ldr pc, 0x02FFFE24
	//*(vu32*)0x02FFFE24 = (u32)0x02FFFE04; // Set ARM9 Loop address

	//asm volatile(
	//	"\tbx %0\n"
	//	: : "r" (0x02FFFE04)
	//);

	// Set ARM9 state to ready and wait for it to change again
	arm9_stateFlag = ARM9_READY;
	while (arm9_stateFlag != ARM9_BOOTBIN) {
		if (scene) {
			if (arm9_waitLeft != waitTold) {
				waitTold = arm9_waitLeft;
				waitPlayer->expect(waitTold & 0xFFFF, waitTold >> 16);
			}
			if (waitPlayer->over || arm9_stateFlag == ARM9_DISPERR) {
				sceneEnd();
			} else if (arm9_stateFlag == ARM9_SCRNCLR || arm9_stateFlag == ARM9_DISPSCRN) {
				sceneClear |= (arm9_stateFlag == ARM9_SCRNCLR);
				arm9_stateFlag = ARM9_READY;
			}
		}
		if (!scene && arm9_stateFlag == ARM9_SCRNCLR) {
			if (topScreenFadedIn || bottomScreenFadedIn) {
				u8 screens = 0;
				if (topScreenFadedIn) {
					screens |= BIT(0);
				}
				if (bottomScreenFadedIn) {
					screens |= BIT(1);
				}
				fadeOut(screens);
				dmaFill9(0, BG_PALETTE, 2*1024);
				dmaFill9(0, VRAM_A, 0x18000);		// Bank A
				dmaFill9(0, BG_GFX_SUB, 0xC000);		// Bank H-I
			}
			clearScreens();
			arm9_stateFlag = ARM9_READY;
		}
#ifndef HOME_BREW                       /* (nobody there asks for it) */
		if (arm9_stateFlag == ARM9_DISPESRB) { // Display ESRB rating and descriptor(s) for current title
			if (*(u32*)IMAGES_LOCATION != 0) {
				esrbScreenPrepared = true;
				if (bottomScreenFadedIn && esrbOnlineNoticeFound) {
					fadeOut(BIT(1));
					bottomScreenFadedIn = false;
				}
				arm9_esrbScreen();
				esrbImageLoaded = true;
				u8 screens = BIT(0);
				if (!bottomScreenFadedIn && esrbOnlineNoticeFound) {
					screens |= BIT(1);
					bottomScreenFadedIn = true;
				}
				if (!topScreenFadedIn) {
					fadeIn(screens);
					topScreenFadedIn = true;
					waitFrames(60*3); // Wait a minimum of 3 seconds
				}
				esrbOnlineNoticeDisplayed = esrbOnlineNoticeFound;
			}
			arm9_stateFlag = ARM9_READY;
		}
#endif
		if (!scene && arm9_stateFlag == ARM9_DISPSCRN) { // Display nds-bootstrap: Please wait
			arm9_pleaseWaitText();
			if (!bottomScreenFadedIn) {
				fadeIn(BIT(1));
				bottomScreenFadedIn = true;
			}
			arm9_stateFlag = ARM9_READY;
		}
		if (!scene && arm9_stateFlag == ARM9_DISPERR) { // Display nds-bootstrap: An error has occurred
			if (esrbOnlineNoticeDisplayed) {
				fadeOut(BIT(1));
				bottomScreenFadedIn = false;
			}
			arm9_errorText();
			if (!bottomScreenFadedIn) {
				fadeIn(BIT(1));
				bottomScreenFadedIn = true;
			}
			arm9_stateFlag = ARM9_READY;
		}
		if (arm9_stateFlag == ARM9_VOICEOVER) {
			if (scene) waitPlayer->say = NULL;
			arm9_stateFlag = ARM9_READY;
		}
		if (arm9_stateFlag == ARM9_INITMBK) {
			initMBKARM9_dsiMode();
			arm9_stateFlag = ARM9_READY;
		}
		if (arm9_stateFlag == ARM9_WRAMONARM7) {
			if (REG_MBK7 != 0) {
				for (int i = 0; i < 16; i++) {
					transferToArm7(i);
				}
			}
			arm9_stateFlag = ARM9_READY;
		}
		if (arm9_stateFlag == ARM9_WRAMONARM9) {
			if (REG_MBK7 != 0) {
				for (int i = 0; i < 16; i++) {
					transferToArm9(i);
				}
				colorLutEnabled = true;
			}
			arm9_stateFlag = ARM9_READY;
		}
		if (arm9_stateFlag == ARM9_WAITTELL) {
			if (scene) {
				waitPlayer->tell();
			}
			sceneTold = true;
			arm9_stateFlag = ARM9_READY;
		}
#ifdef HOME_GUEST
		if (arm9_stateFlag == ARM9_HOMESEAL) { // The supervisor's look at Home's image: its address in, the CRC out
			if (scene) {
				arm9_homeSeal = waitPlayer->seal(arm9_homeBytes, &arm9_homeRead); // while it is read
			} else {
				while (arm9_homeRead < arm9_homeBytes);
				if (arm9_homeRead != WAIT_NO_IMAGE) {
					arm9_homeSeal = ((u32 (*)(void))arm9_homeSeal)();
				}
			}
			arm9_stateFlag = ARM9_READY;
		}
#endif
#ifdef HOME_BREW
		if (arm9_stateFlag == ARM9_SAY) { // This game's progress can not be saved (resident/say9.c)
			if (scene) {
				sceneEnd();
			}
			((void (*)(u32))((volatile BrewHeader*)BREW_BASE)->say9)(BREW_SAY_SAVE);
			arm9_stateFlag = ARM9_READY;
		}
#endif
		if (arm9_stateFlag == ARM9_SETSCFG) {
#ifdef HOME_BREW
			if (!dsiModeConfirmed) {        /* a DS program: as the DS is, but with all of the memory, and not locked */
				REG_SCFG_EXT = 0x8300C000 | BIT(16);
			} else
#endif
			if (dsiModeConfirmed) {
				if (arm9_supportsDSiMode && !colorLutEnabled) {
					initMBKARM9_dsiMode(); // This is needed for camera to init properly in some games, even when called with the ARM9_INITMBK flag prior
				}
				REG_SCFG_EXT = 0x8307F100;
#ifndef HOME_BREW                       /* a homebrew program switches on what it needs of these by itself */
				REG_SCFG_CLK = 0x87;
				REG_SCFG_RST = 1;
#endif
				if (!arm9_supportsDSiMode) {
					if (!arm9_boostVram) {
						REG_SCFG_EXT &= ~BIT(13);
					}
					// transferToArm9(15);
					for (int i = 0; i < 16; i++) {
						transferToArm9(i);
					}
				}
			} else {
				arm9_SCFG_EXT = REG_SCFG_EXT = 0x8300C000 | BIT(16);	// Bit 16: NDMA
				arm9_SCFG_CLK = REG_SCFG_CLK;
				// transferToArm9(15);
				for (int i = 0; i < 16; i++) {
					transferToArm9(i);
				}
				// lock SCFG
#ifdef HOME_GUEST
				// guest Home runs at 133 MHz: its supervisor switches the ARM9 clock around a session (Stage 0c)
				if (!arm9_homeGuestReserved)
#endif
				REG_SCFG_EXT &= ~(1UL << 31);
			}
			arm9_stateFlag = ARM9_READY;
		}
	}

	if (scene) { // the loading was faster than expected
		sceneEnd();
	}

	REG_IPC_FIFO_CR = 0; // the scene's numbers went through it

	// Clear out ARM9 DMA channel 3
	DMA_CR(3) = 0;
	DMA_SRC(3) = 0;
	DMA_DEST(3) = 0;

#ifdef HOME_GUEST
	if (arm9_cardKeys) {
		const u32 tcm = arm9_tcm(BIT(18));
		for (i = 0; i < 0x1048/4; i++) {
			((vu32*)0x00004894)[i] = ((vu32*)arm9_cardKeys)[i];	// 0x01FFC894
		}
		arm9_tcm(tcm);
	}
#endif

	while (REG_VCOUNT != 191);
	while (REG_VCOUNT == 191);

#ifdef HOME_BREW                        /* the way to a program ends in a white fade: a game's library takes it off, a homebrew program expects none */
	*(vu16*)0x0400006C = 0;
	*(vu16*)0x0400106C = 0;
#endif
	// Start ARM9
	arm9code(arm9executeAddress);
}
