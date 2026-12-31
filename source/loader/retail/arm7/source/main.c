/*---------------------------------------------------------------------------------

default ARM7 core

Copyright (C) 2005 - 2010
	Michael Noland (joat)
	Jason Rogers (dovoto)
	Dave Murphy (WinterMute)

This software is provided 'as-is', without any express or implied
warranty.  In no event will the authors be held liable for any
damages arising from the use of this software.

Permission is granted to anyone to use this software for any
purpose, including commercial applications, and to alter it and
redistribute it freely, subject to the following restrictions:

1.	The origin of this software must not be misrepresented; you
	must not claim that you wrote the original software. If you use
	this software in a product, an acknowledgment in the product
	documentation would be appreciated but is not required.

2.	Altered source versions must be plainly marked as such, and
	must not be misrepresented as being the original software.

3.	This notice may not be removed or altered from any source
	distribution.

---------------------------------------------------------------------------------*/

#include <stdio.h>
#include <stdlib.h> // NULL
#include <string.h>
#include <nds/ndstypes.h>
#include <nds/arm7/input.h>
#include <nds/arm7/audio.h>
#include <nds/fifocommon.h>
#include <nds/system.h>
#include <nds/arm7/aes.h>
#include <nds/arm7/clock.h>
#include <nds/arm7/i2c.h>
#include <nds/debug.h>

#include "../../waitscene/waitscene.h"
#include "hex.h"
#include "fifocheck.h"
#ifdef HOME_GUEST
#include "../../common/include/home_switch.h"
#endif

//static vu32* wordCommandAddr;

void my_installSystemFIFO(void);
void my_sdmmc_get_cid(int devicenumber, u32 *cid);

void VcountHandler(void) {
	inputGetAndSend();
}

void set_ctr(u32* ctr){
	for (int i = 0; i < 4; i++) REG_AES_IV[i] = ctr[3-i];
}

// 10 11  22 23 24 25
void aes(void* in, void* out, void* iv, u32 method){ //this is sort of a bodged together dsi aes function adapted from this 3ds function
	REG_AES_CNT = ( AES_CNT_MODE(method) |           //https://github.com/TiniVi/AHPCFW/blob/master/source/aes.c#L42
					AES_WRFIFO_FLUSH |				 //as long as the output changes when keyslot values change, it's good enough.
					AES_RDFIFO_FLUSH | 
					AES_CNT_KEY_APPLY | 
					AES_CNT_KEYSLOT(3) |
					AES_CNT_DMA_WRITE_SIZE(2) |
					AES_CNT_DMA_READ_SIZE(1)
					);
					
    if (iv != NULL) set_ctr((u32*)iv);
	REG_AES_BLKCNT = (1 << 16);
	REG_AES_CNT |= 0x80000000;
	
	for (int j = 0; j < 0x10; j+=4) REG_AES_WRFIFO = *((u32*)(in+j));
	while(((REG_AES_CNT >> 0x5) & 0x1F) < 0x4); //wait for every word to get processed
	for (int j = 0; j < 0x10; j+=4) *((u32*)(out+j)) = REG_AES_RDFIFO;
	//REG_AES_CNT &= ~0x80000000;
	//if (method & (AES_CTR_DECRYPT | AES_CTR_ENCRYPT)) add_ctr((u8*)iv);
}

void myFIFOValue32Handler(u32 value, void* userdata) {
	nocashMessage("myFIFOValue32Handler");
 	nocashMessage("default");
	nocashMessage("fifoSendValue32");
	fifoSendValue32(FIFO_USER_02, *(u16*)value);
}

#if WAIT_VOICE && WAIT_SCENE != 1
#include "../../beadsound/pill7.h"
#endif

#ifdef HOME_GUEST
/* POWER while this program loads: the chip's cause goes to the ARM9, which keeps the wish and shows it (waitScene.c). The volume button: the
 * level pill over the scene (pill7.h). */
static void powerPressed(void) {
	const u8 cause = i2cReadRegister(I2C_PM, I2CREGPM_PWRIF);
	if (cause != 0xFF && (cause & 3)) fifoSendValue32(FIFO_USER_04, cause & 3);
#if WAIT_VOICE && WAIT_SCENE != 1
	if (cause != 0xFF && (cause & 0x40) && ((Voice*)VOICE_AT)->magic == VOICE_MAGIC) pillPress();
#endif
}

/* The ARM9 is about to write the wish down for the bootloader: from here on the chip keeps what is pressed (launchPressed there). */
static void powerLeft(u32 value, void* data) {
	irqDisableAUX(IRQ_I2C);
	fifoSendValue32(FIFO_USER_04, 4);
}
#endif

#ifdef HOME_GUEST
/* The console restarts, into what the ARM9 left for Unlaunch (slot1_file.h). Or the lights, as the menu sets them at every start of its own: this
 * loader was opened by the restart (home_next.h). */
static void restart(u32 value, void* userdata) {
	if (value >> 16 == 0x4C54) {
		const u8 wifi = value >> 8, power = value;
		i2cWriteRegister(I2C_PM, 0x30, wifi);
		if (wifi == 0x13) *(vu16*)0x04004020 |= BIT(0); else *(vu16*)0x04004020 &= ~BIT(0);	// SCFG_WL
		if (i2cReadRegister(I2C_PM, 0x63) != power) i2cWriteRegister(I2C_PM, 0x63, power);
		return;
	}
	i2cWriteRegister(I2C_PM, I2CREGPM_RESETFLAG, 1);
	i2cWriteRegister(I2C_PM, I2CREGPM_PWRCNT, 1);
}
#endif

#if WAIT_VOICE && WAIT_SCENE != 1
/* The sound of the scene (beadsound/voice.h), once a picture: the menu's, which is on already, or one that the ARM9 puts there. */
static bool voice = false;
static int chipRead(uint8_t reg) { return i2cReadRegister(I2C_PM, reg); }
static void voiceBlank(void) {
	Voice* const v = (Voice*)VOICE_AT;
	if (v->magic != VOICE_MAGIC) {
		if (!voice) return;
		for (int i = BS_FIRST; i < 16; i++) SCHANNEL_CR(i) = 0;
		voice = false;
		v->gone = 1; // the ARM9 waits for this: its place is somebody else's now (waitScene.c, voiceDrop)
		return;
	}
	if (!voice) {
		if (v->live != VOICE_LIVE) return;
		v->live = 0;
		voice = true;
		REG_POWERCNT |= 1; // the sound's power
		if (!(REG_SOUNDCNT >> 15)) REG_SOUNDCNT = 0x807F; // the menu's launch sound may still ring
	}
	voiceStep(VOICE_AT);
	if (REG_AUXIE & IRQ_I2C) pillLook(chipRead, v->word); // (else the main program is at the chip itself)
}
#endif

#ifdef HOME_GUEST
/* The handler of the mailbox (libnds, fifosystem.c) looks whether a message is whole and says only after that, with the interrupts on, that it
 * has finished. The rest of a message that comes in between is put away and looked at by nobody: the ARM9 waits for the card for ever. So the
 * handler runs once more at every picture. */
extern struct IntTable irqTable[];
static void mailAgain(void) {
	for (const struct IntTable* i = irqTable; i->mask; i++) {
		if (i->mask != IRQ_FIFO_NOT_EMPTY) continue;
		const int ime = enterCriticalSection();	// as an interrupt finds it
		i->handler();
		leaveCriticalSection(ime);
		return;
	}
}
#endif

int main(void) {
	*(u16*)0x02FFFC30 = *(vu16*)0x4004700; // SNDEXCNT (Used for checking for regular DS or DSi/3DS in DS mode)

	// Grab from DS header in GBA slot
	*(u16*)0x02FFFC36 = *(u16*)0x0800015E;	// Header CRC16
	*(u32*)0x02FFFC38 = *(u32*)0x0800000C;	// Game Code

	*(u32*)0x02FFFDF0 = REG_SCFG_EXT;
#ifdef HOME_GUEST
	// Started by Home after a DS game, without a reset: the registers are locked, but as the loader had them (home_switch.h)
	if (REG_SCFG_EXT == 0 && *(vu32*)HOME_START_AT == HOME_START_MAGIC) {
		*(u32*)0x02FFFDF0 = HOME_START_SCFG;
		writePowerManagement(PM_AMPLIFIER_REG, 0);	// the microphone, which the last game may have left on
	} else if (*(vu32*)HOME_START_AT == HOME_START_MAGIC) {
		*(vu32*)HOME_START_AT = 0;	// the registers are open, so the console restarted: this is left of a start that did not get here
	}
#endif

	*(vu32*)0x400481C = 0;				// Clear SD IRQ stat register
	*(vu32*)0x4004820 = 0x8B7F0305;
	*(u8*)0x02FFFDF4 = (*(vu32*)0x4004820 != 0) ? 1 : 0; // SD/MMC access is enabled in SCFG
	*(vu32*)0x4004820 = 0;				// Clear SD IRQ mask register

	// read User Settings from firmware
	readUserSettings();
#ifdef HOME_GUEST
	/* On a DSi irqInit lets the SDK's handler for the power chip in, which resets the console at a tap of POWER, also for one
	 * that came while this program was being loaded and is still waiting. This program has a handler of its own, further down. */
	extern bool __dsimode;
	const bool dsi = __dsimode;
	__dsimode = false;
	irqInit();
	__dsimode = dsi;
#else
	irqInit();
#endif
#if WAIT_VOICE && WAIT_SCENE != 1
	irqSet(IRQ_VBLANK, voiceBlank);
#endif

	// Start the RTC tracking IRQ
	initClockIRQ();
	fifoInit();

	SetYtrigger(80);

	my_installSystemFIFO();

	irqSet(IRQ_VCOUNT, VcountHandler);

	irqEnable(IRQ_VBLANK | IRQ_VCOUNT);

	if (isDSiMode()) {
#ifdef HOME_GUEST
		/* A Power tap during the launch must reset nothing: the chip keeps its cause (PM 0x10) in
		 * interrupt mode, and the bootloader decides at its end what becomes of it (homeLaunchPower in
		 * bootloaderi/source/arm7/main.arm7.c). */
		REG_AUXIE &= ~IRQ_I2C;
		i2cWriteRegister(I2C_PM, I2CREGPM_MMCPWR, 1);
		powerPressed(); /* the menu reads the cause as long as it listens: what is still there came during this start */
		irqSetAUX(IRQ_I2C, powerPressed);
		irqEnableAUX(IRQ_I2C);
#else
		i2cWriteRegister(I2C_PM, I2CREGPM_MMCPWR, 0);		// Press power button for auto-reset
#endif
		//i2cWriteRegister(I2C_PM, I2CREGPM_MMCPWR, 1);		// Have IRQ check for power button press
		//i2cWriteRegister(I2C_PM, I2CREGPM_RESETFLAG, 1);		// SDK 5 --> Bootflag = Warmboot/SkipHealthSafety
	}

	if (isDSiMode() && *(u32*)0x02FFFDF0 == 0) {
		u32 wordBak = *(vu32*)0x037C0000;
		*(vu32*)0x037C0000 = 0x414C5253;
		if (*(vu32*)0x037C0000 == 0x414C5253 && *(vu32*)0x037C8000 != 0x414C5253) {
			*(u32*)0x02FFE1A0 = 0x080037C0;
		}
		*(vu32*)0x037C0000 = wordBak;
	}

	if (isDSiMode()) {
		u8 *out=(u8*)0x02074000;
		memset(out, 0, 17);

		// Save whether this is a dev unit or not. For 3DS NAND reading...
		// This does not imply 32 MBs of RAM!
		out[16] = (*((uint16_t*)0x04004024)) & 0x13; // Is this a dev unit?

		/*for (int i = 0; i < 8; i++) {
			*(u8*)(0x2FFFD00+i) = *(u8*)(0x4004D07-i);	// Get ConsoleID
		}*/

		// For getting ConsoleID without reading from 0x4004D00...

		u8 base[16]={0};
		u8 in[16]={0};
		u8 iv[16]={0};
		u8 *scratch=(u8*)0x02074200; 
		u8 *key3=(u8*)0x40044D0;
		
		aes(in, base, iv, 2);

		//write consecutive 0-255 values to any byte in key3 until we get the same aes output as "base" above - this reveals the hidden byte. this way we can uncover all 16 bytes of the key3 normalkey pretty easily.
		//greets to Martin Korth for this trick https://problemkaputt.de/gbatek.htm#dsiaesioports (Reading Write-Only Values)
		for(int i=0;i<16;i++){  
			for(int j=0;j<256;j++){
				*(key3+i)=j & 0xFF;
				aes(in, scratch, iv, 2);
				if(!memcmp(scratch, base, 16)){
					out[i]=j;
					//hit++;
					break;
				}
			}
		}
	}

	swiIntrWait(0, IRQ_FIFO_NOT_EMPTY);

	SCFGFifoCheck();

#ifdef HOME_GUEST
	fifoSetValue32Handler(FIFO_USER_04, powerLeft, NULL);
#endif
	fifoSendValue32(FIFO_USER_05, 1);

	fifoSetValue32Handler(FIFO_USER_01, myFIFOValue32Handler, NULL);
#ifdef HOME_GUEST
	if (isDSiMode()) fifoSetValue32Handler(FIFO_USER_07, restart, NULL);
#endif

	// Keep the ARM7 mostly idle
	while (1) {
		if (*(u32*)(0x2FFFD0C) == 0x454D4D43) {
			my_sdmmc_get_cid(true, (u32*)0x2FFD7BC);	// Get eMMC CID
			*(u32*)(0x2FFFD0C) = 0;
		}
#ifdef HOME_GUEST
		swiIntrWait(0, IRQ_FIFO_NOT_EMPTY | IRQ_VBLANK);	// the question above comes without a message
		mailAgain();
#else
		swiIntrWait(0, IRQ_FIFO_NOT_EMPTY);
#endif
	}
	
	return 0;
}
