/*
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

#include "home_diag.h"
#include <string.h>
#include <nds/ndstypes.h>
#include <nds/arm9/exceptions.h>
#include <nds/arm9/cache.h>
#include <nds/arm9/video.h>
#include <nds/bios.h>
#include <nds/system.h>
#include <nds/dma.h>
#include <nds/interrupts.h>
#include <nds/ipc.h>
#include <nds/timers.h>
#include <nds/fifomessages.h>
#include <nds/memory.h> // tNDSHeader
#include "ndma.h"
#include "tonccpy.h"
#include "hex.h"
#include "igm_text.h"
#include "pause_hblank_dma.h"
#include "igm_handoff.h"
#include "nds_header.h"
#include "cardengine.h"
/* The card cache's block size is a power of two (16 or 32 KiB): the block a
 * byte is in, without the division routine (284 bytes of ce9's 12 KiB). */
#define CE9_BLOCK_FLOOR(x) ((x) & ~(ce9->cacheBlockSize - 1))
#include "locations.h"
#include "cardengine_header_arm9.h"
#include "unpatched_funcs.h"

#define saveOnFlashcard BIT(0)
#define ROMinRAM BIT(1)
#define pingIpc BIT(3)
#define enableExceptionHandler BIT(4)
#define isSdk5 BIT(5)
#define overlaysCached BIT(6)
#define cacheFlushFlag BIT(7)
#define cardReadFix BIT(8)
#define cacheDisabled BIT(9)
#define slowSoftReset BIT(10)
#define dsiBios BIT(11)
#define asyncCardRead BIT(12)
#define useSharedWram BIT(13)
#define cloneboot BIT(14)
#define fntFatCached BIT(17)
// #define waitForPreloadToFinish BIT(18)
#define tFormersFix BIT(18)
#define useColorLut BIT(21)
#define colorLutBlockVCount BIT(22)
#define cardInSlot BIT(23)
#define noCard BIT(24)	// a program that may never read a card

//#ifdef DLDI
#include "my_fat.h"
#include "card.h"
//#endif

#define _16KB_READ_SIZE  0x4000
#define _32KB_READ_SIZE  0x8000
#define _64KB_READ_SIZE  0x10000
#define _128KB_READ_SIZE 0x20000
#define _192KB_READ_SIZE 0x30000
#define _256KB_READ_SIZE 0x40000
#define _512KB_READ_SIZE 0x80000
#define _768KB_READ_SIZE 0xC0000
#define _1MB_READ_SIZE   0x100000

#define ICACHE_SIZE      0x2000
#define DCACHE_SIZE      0x1000
#define CACHE_LINE_SIZE  32

#define THRESHOLD_CACHE_FLUSH 0x500

#define END_FLAG   0
#define BUSY_FLAG   4

extern cardengineArm9* volatile ce9;


extern void ndsCodeStart(u32* addr);
extern u32 getDtcmBase(void);

#ifdef TWLSDK
vu32* volatile sharedAddr = (vu32*)CARDENGINE_SHARED_ADDRESS_SDK5;
#else
#ifdef GSDD
vu32* volatile sharedAddr = (vu32*)CARDENGINE_SHARED_ADDRESS_SDK5;
#else
vu32* volatile sharedAddr = (vu32*)CARDENGINE_SHARED_ADDRESS_SDK1;
#endif
#endif

/* #ifndef TWLSDK
static unpatchedFunctions* unpatchedFuncs = (unpatchedFunctions*)UNPATCHED_FUNCTION_LOCATION;
#endif */

#ifdef TWLSDK
tNDSHeader* ndsHeader = (tNDSHeader*)NDS_HEADER_SDK5;
aFile* romFile = (aFile*)ROM_FILE_LOCATION_TWLSDK;
aFile* savFile = (aFile*)SAV_FILE_LOCATION_TWLSDK;
aFile* apFixOverlaysFile = (aFile*)OVL_FILE_LOCATION_TWLSDK;
aFile* sharedFontFile = (aFile*)FONT_FILE_LOCATION_TWLSDK;
#else
#ifdef GSDD
tNDSHeader* ndsHeader = (tNDSHeader*)NDS_HEADER_SDK5;
#else
tNDSHeader* ndsHeader = (tNDSHeader*)NDS_HEADER;
#endif // GSDD
aFile* romFile = (aFile*)ROM_FILE_LOCATION_MAINMEM;
aFile* savFile = (aFile*)SAV_FILE_LOCATION_MAINMEM;
aFile* apFixOverlaysFile = (aFile*)OVL_FILE_LOCATION_MAINMEM;
#endif // TWLSDK
//static aFile* gbaFile = (aFile*)GBA_FILE_LOCATION_MAINMEM;
//static aFile* gbaSavFile = (aFile*)GBA_SAV_FILE_LOCATION_MAINMEM;
#ifndef DLDI
//static u32 sdatAddr = 0;
//static u32 sdatSize = 0;
#ifdef TWLSDK
u32 cacheDescriptor[dev_CACHE_SLOTS_16KB_TWLSDK];
int cacheCounter[dev_CACHE_SLOTS_16KB_TWLSDK];
#else
u32* cacheAddressTable = (u32*)CACHE_ADDRESS_TABLE_LOCATION;
u32* cacheDescriptor = (u32*)CACHE_DESCRIPTOR_TABLE_LOCATION;
int* cacheCounter = (int*)CACHE_COUNTER_TABLE_LOCATION;
#endif // TWLSDK
int accessCounter = 0;
#ifdef ASYNCPF
static u32 asyncSector = 0;
//static u32 asyncQueue[5];
//static int aQHead = 0;
//static int aQTail = 0;
//static int aQSize = 0;
#endif // ASYNCPF
#endif // DLDI
#if defined(HOME_GUEST) && !defined(TWLSDK) && !defined(DLDI)
extern void homeVector(void); // card_engine_header.s
ReadState readState __attribute__((aligned(32))) = { .vector = (u32)homeVector, .rights = 0x15111111 }; // cardengine.h
#else
ReadState readState;
#endif
#ifdef DLDI
static bool driveInitialized = false;
#endif
/* #ifndef TWLSDK
static bool region0FixNeeded = false;
#endif */
bool igmReset = false;

extern bool isDma;
#if defined(HOME_GUEST) && !defined(TWLSDK) && !defined(DLDI)
extern void homeReadStart(ReadState* S, u32 bits); // homeGuestHook.c
extern void homeVectorTake(void);
extern void homeWatchLook(bool anew);
#elif defined(HOME_KEEPER) && defined(TWLSDK) && !defined(DLDI)
extern void homeVectorInstall(u32 irq); // homeGuestHook.c
#endif

extern void endCardReadDma();
extern void continueCardReadDmaArm7();
extern void continueCardReadDmaArm9();

void myIrqHandlerDMA(void);

extern void SetBrightness(u8 screen, s8 bright);
extern void holdScreens(void);

// Alternative to swiWaitForVBlank()
extern void waitFrames(int count);

/*static void waitMs(int count) {
	for (int i = 0; i < count; i++) {
		while ((REG_VCOUNT % 32) != 31);
		while ((REG_VCOUNT % 32) == 31);
	}
}*/

#ifndef DLDI
static bool inline asyncDataAvailable(u32 src) {
	for (int i = 0; i < 2; i++) {
		if (ce9->asyncDataSrc[i] == 0) {
			return false;
		}
		if (src >= ce9->asyncDataSrc[i] && src < ce9->asyncDataSrcEnd[i]) {
			return true;
		}
	}
	return false;
}

bool runSleepMs = false;
void sleepMs(int ms) {
	if (!runSleepMs) {
		swiDelay(50);
		return;
	}

	if (ce9->patches->sleepRef) {
		volatile void (*sleepRef)(int ms) = (volatile void*)ce9->patches->sleepRef;
		(*sleepRef)(ms);
	} else if (ce9->thumbPatches->sleepRef) {
		extern void callSleepThumb(int ms);
		callSleepThumb(ms);
	} else {
		swiDelay(50);
	}
}

/*static void getSdatAddr(u32 sector, u32 buffer) {
	if ((!ce9->patches->sleepRef && !ce9->thumbPatches->sleepRef) || sdatSize != 0) return;

	for (u32 i = 0; i < ce9->cacheBlockSize; i+=4) {
		if (*(u32*)(buffer+i) == 0x54414453 && *(u32*)(buffer+i+8) <= 0x20000000) {
			sdatAddr = sector+i;
			sdatSize = *(u32*)(buffer+i+8);
			break;
		}
	}
}*/

#ifdef TWLSDK
void resetSlots(void) {
	for (int i = 0; i < ce9->cacheSlots; i++) {
		cacheDescriptor[i] = 0;
		cacheCounter[i] = 0;
	}
	accessCounter = 0;
}
#endif

int allocateCacheSlot(void) {
	int slot = 0;
	int lowerCounter = accessCounter;
	for (int i = 0; i < ce9->cacheSlots; i++) {
		if (cacheCounter[i] <= lowerCounter) {
			lowerCounter = cacheCounter[i];
			slot = i;
			if (!lowerCounter) {
				break;
			}
		}
	}
	cacheDescriptor[slot] = 0xFFFFFFFF; // (empty, as Home marks it) from here on it holds neither the old block nor yet the new one, whoever looks in between or starts the game again
	return slot;
}

int getSlotForSector(u32 sector) {
	#ifndef TWLSDK
	const int last = readState.slot; // small reads come one after the other: mostly the same block again
	if (USUAL(cacheDescriptor[last] == sector)) return last;
	#endif
	const int slots = ce9->cacheSlots;
	for (int i = 0; i < slots; i++) {
		if (cacheDescriptor[i] == sector) {
			readState.slot = i;
			return i;
		}
	}
	return -1;
}

vu8* getCacheAddress(int slot) {
	#ifdef TWLSDK
	return (vu8*)(ce9->cacheAddress + slot*ce9->cacheBlockSize);
	#else
	return (vu8*)(cacheAddressTable[slot]);
	#endif
}

void updateDescriptor(int slot, u32 sector) {
	cacheDescriptor[slot] = sector;
	cacheCounter[slot] = accessCounter;
}

#ifdef ASYNCPF
void addToAsyncQueue(u32 sector) {
	asyncQueue[aQHead] = sector;
	aQHead++;
	aQSize++;
	if(aQHead>4) {
		aQHead=0;
	}
	if(aQSize>5) {
		aQSize=5;
		aQTail++;
		if(aQTail>4) aQTail=0;
	}
}

u32 popFromAsyncQueueHead() {
	if(aQSize>0) {

		aQHead--;
		if(aQHead == -1) aQHead = 4;
		aQSize--;

		return asyncQueue[aQHead];
	} else return 0;
}

void triggerAsyncPrefetch(u32 src, u32 sector) {
	if (asyncSector == 0) {
		return;
	}
	int slot = getSlotForSector(sector);
	// read max 32k via the WRAM cache
	// do it only if there is no async command ongoing
	if(slot==-1) {
		//addToAsyncQueue(sector);
		// send a command to the arm7 to fill the main RAM cache
		const u32 commandRead = (isDma ? 0x020FF80A : 0x020FF808);

		slot = allocateCacheSlot();

		vu8* buffer = getCacheAddress(slot);

		cacheDescriptor[slot] = sector;
		cacheCounter[slot] = 0x0FFFFFFF; // async marker
		asyncSector = sector;

		DC_InvalidateRange((u32*)buffer, ce9->cacheBlockSize);

		// write the command
		sharedAddr[0] = (vu32)buffer;
		sharedAddr[1] = ce9->cacheBlockSize;
		sharedAddr[2] = ((ce9->valueBits & overlaysCached) && src >= newOverlayOffset && src < newOverlayOffset+newOverlaysSize) ? sector+0x80000000 : sector;
		sharedAddr[3] = commandRead;

		// IPC_SendSync(0x4);

		// do it asynchronously
		/*waitForArm7();*/
	}
}

void processAsyncCommand() {
	if (asyncSector == 0) {
		return;
	}
	int slot = getSlotForSector(asyncSector);
	if(slot!=-1 && cacheCounter[slot] == 0x0FFFFFFF) {
		// get back the data from arm7
		if(sharedAddr[3] == (vu32)0) {
			updateDescriptor(slot, asyncSector);
			asyncSector = 0;
		}
	}
}

void getAsyncSector() {
	if (asyncSector == 0) {
		return;
	}
	int slot = getSlotForSector(asyncSector);
	if(slot!=-1 && cacheCounter[slot] == 0x0FFFFFFF) {
		// get back the data from arm7
		const u32 commandRead = (isDma ? 0x020FF80A : 0x020FF808);
		while (sharedAddr[3] == commandRead) {
			sleepMs(1);
		}

		updateDescriptor(slot, asyncSector);
		asyncSector = 0;
	}
}
#endif
#endif

/*static void sleep(u32 ms) {
    if(ce9->patches->sleepRef) {
        volatile void (*sleepRef)(u32) = ce9->patches->sleepRef;
        (*sleepRef)(ms);
    } else if(ce9->thumbPatches->sleepRef) {
        callSleepThumb(ms);
    }
}*/


extern void setExceptionHandler2();

/* static inline bool isPreloadFinished(void) {
	return (sharedAddr[5] == 0x44454C50); // 'PLED'
} */

#if defined(HOME_GUEST) && !defined(DLDI)
/* A game that reads the card with interrupts off (IME 0) does not take the
 * words its own ARM7 program sends it (touch samples, sound and microphone
 * answers). When the 16-word queue is full that program waits for room inside
 * its interrupt handler, where ce7's card service, which needs an interrupt,
 * can never run: this read would wait for ever (Big Bang Mini, 16 touch words
 * into a long read; on a real card, and with the whole ROM in memory, a read
 * needs no ARM7). So while the queue is full, the game's own handler for it,
 * and no other interrupt, is let through; then the game's mask is back. */
static void queueRelief(void) {
	if (REG_IME != 0 || !(*(vu16*)0x04000184 & 0x0200)) {
		return;
	}
	const u32 ie = REG_IE;
	if (!(ie & (1u << 18))) {
		return;
	}
	REG_IE = 1u << 18;
	REG_IME = 1;
	for (int i = 0; i < 64 && (*(vu16*)0x04000184 & 0x0200); i++) {
		swiDelay(8);
	}
	REG_IME = 0;
	REG_IE = ie;
}
#else
#define queueRelief()
#endif

/* An order for a block is written: the ARM7 is called. Where its halt is ours (newSwiHalt; else pingIpc) it looks for an order
 * before each halt, so it only has to come out of the one it is in (homeGuestIpcHook). */
static inline void callArm7(void) {
	if (ce9->valueBits & pingIpc) {
		IPC_SendSync(0x4);
	}
	#if defined(HOME_GUEST) && !defined(TWLSDK) && !defined(DLDI) && HOME_TIMER_PHASE
	else {
		sharedAddr[5] = CARD_WAKE_WORD;
		REG_IPC_SYNC = (REG_IPC_SYNC & 0x4F00) | IPC_SYNC_IRQ_REQUEST; // (what the game last sent stays as it is)
	}
	#endif
}

static inline void waitForArm7(void) {
	callArm7();
	while (sharedAddr[3] != (vu32)0) {
		queueRelief();
		#ifdef DLDI
		swiDelay(50);
		#else
		sleepMs(1);
		if (sharedAddr[5] == 0x474E4950) { // 'PING'
			sharedAddr[5] = 0;
			IPC_SendSync(0x4);
		}
		#endif
	}
}

#ifndef DLDI
static inline bool checkArm7(void) {
	// IPC_SendSync(0x4);
	return (sharedAddr[3] == (vu32)0);
}
#endif

extern void hookIPC_SYNC(void);
extern void enableIPC_SYNC(void);

#ifndef TWLSDK
extern void initialize(void);
#endif

//static void clearIcache (void) {
      // Seems to have no effect
      // disable interrupt
      /*int oldIME = enterCriticalSection();
      IC_InvalidateAll();
      // restore interrupt
      leaveCriticalSection(oldIME);*/
//}

#ifdef TWLSDK
#ifndef DLDI
// For testing with FS SDK functions
/*static bool ctxInited = false;
static const char* rompath = "";
static const char* savepath = "";
static const char* apFixOverlaysPath = "sdmc:/_nds/nds-bootstrap/apFixOverlays.bin";
static u32 fsCtx[0x80/sizeof(u32)];*/

// Face Training (EUR)
/*volatile void (*FS_InitCtx)(u8*) = (volatile void*)0x020F1320;
volatile void (*FS_Open)(u32*, const char*, u32) = (volatile void*)0x020F1470;
volatile void (*FS_Close)(u32*) = (volatile void*)0x020F14F4;
volatile void (*FS_Seek)(u32*, u32, u32) = (volatile void*)0x020F15B8;
volatile void (*FS_Read)(u32*, u32, u32) = (volatile void*)0x020F15E4;
volatile void (*FS_Write)(u32*, u32, u32) = (volatile void*)0x020F1638;*/

// Rabbids Go Home (USA)
/*volatile void (*FS_InitCtx)(u8*) = (volatile void*)0x0203C264;
volatile void (*FS_Open)(u32*, const char*, u32) = (volatile void*)0x0203C3FC;
volatile void (*FS_Close)(u32*) = (volatile void*)0x0203C480;
volatile void (*FS_Seek)(u32*, u32, u32) = (volatile void*)0x0203C54C;
volatile void (*FS_Read)(u32*, u32, u32) = (volatile void*)0x0203C578;
volatile void (*FS_Write)(u32*, u32, u32) = (volatile void*)0x0203C5C8;*/

#endif
#endif

#ifndef DLDI
#ifndef TWLSDK
static bool vramAccess = false;

static void vramToWram(u32 dst) {
	// Reduce black screen flashes
	if (dst >= 0x06800000 && dst < 0x06894000 && VRAM_CR == 0x80808080) {
		VRAM_CR = 0x9B938B83;
		VRAM_F_CR = 0x83;
		vramAccess = true;
	}
}

static void wramToVram(void) {
	if (!vramAccess) return;
	while (REG_VCOUNT < 191);
	VRAM_CR = 0x80808080;
	VRAM_F_CR = 0x80;
	vramAccess = false;
}
#endif
#endif

#if defined(HOME_PLAY_COUNTS) && defined(HOME_GUEST) && !defined(TWLSDK) && !defined(DLDI)
/* Guest Home, the play counters (home_marks.h HGM_PLAY_*): a read the store did not hold, and how long the game
 * waited for it. Lines are summed from one look at the line counter to the next (each look within a millisecond
 * of the last), so the sum is right over any number of frames; when another thread of the game ran for more than
 * a frame inside one wait it is short by whole frames ("at least"). */
volatile u32 homeGuestPlayCounts[2];
static inline void waitForArm7Counted(void) {
	u32 lines = 0, last = REG_VCOUNT;
	callArm7();
	while (sharedAddr[3] != (vu32)0) {
		queueRelief();
		sleepMs(1);
		if (sharedAddr[5] == 0x474E4950) { // 'PING'
			sharedAddr[5] = 0;
			IPC_SendSync(0x4);
		}
		const u32 now = REG_VCOUNT;
		lines += now >= last ? now - last : now + 263 - last;
		last = now;
	}
	const u32 now = REG_VCOUNT;
	lines += now >= last ? now - last : now + 263 - last;
	homeGuestPlayCounts[0]++;
	if (lines > homeGuestPlayCounts[1]) homeGuestPlayCounts[1] = lines;
}
#else
#define waitForArm7Counted waitForArm7
#endif

#ifndef DLDI
extern int askForBlock(u32 src, u32 commandRead); // cardDma.thumb.c

/* The block of src from the SD card into the cache; back, with its slot, when it is there. */
int fillCacheSlot(u32 src, u32 commandRead) {
	const int slot = askForBlock(src, commandRead);

	waitForArm7Counted();

	// fileRead((char*)buffer, ((ce9->valueBits & overlaysCached) && src >= ce9->overlaysSrcAlign && src < ce9->overlaysSrcAlign+ce9->overlaysSizeAlign) ? apFixOverlaysFile : romFile, sector, ce9->cacheBlockSize);

	updateDescriptor(slot, CE9_BLOCK_FLOOR(src));
	return slot;
}

/* The film player of 55 of 467 games (Actimagine's; its files begin with 'VXDS') asks for the next piece of its film, decodes the
 * picture before, and then takes the size of the piece after that out of the new one's last bytes BEFORE it waits for that read to
 * end. From a cartridge it has long been there. Here an asynchronous read that runs into a block the cache does not hold waits for
 * the SD card, and that can take longer than a picture: the size was an old number and the next read went past the buffer
 * (Xenosaga I+II, crash in the opening film). So the blocks of such a read are in the cache before it starts (cardSetDma).
 * Two films: one a screen (Contra 4). The library starts the second one's read in the interrupt that ends the first one's; nobody
 * may wait there, that read goes the usual way. */
u32 filmStart[2]; // (used in cardDma.thumb.c)
u32 filmLen[2];
u32 filmNext[2]; // where each one's next piece begins

static inline void noteFilm(const u32* head, u32 src) { // word 10: the place of the film's last table
	if (src != filmStart[0]) { // (the one before last opened again: they change places)
		filmStart[1] = filmStart[0];
		filmLen[1] = filmLen[0];
		filmNext[1] = filmNext[0];
		filmStart[0] = src;
		filmLen[0] = head[10];
	}
	filmNext[0] = src;
}
#endif

static inline void cardReadNormal(u8* dst, u32 src, u32 len) {
#ifdef DLDI
	// while (sharedAddr[3]==0x444D4152);	// Wait during a RAM dump
	fileRead((char*)dst, ((ce9->valueBits & overlaysCached) && src >= ce9->overlaysSrc && src < ndsHeader->arm7romOffset) ? apFixOverlaysFile : romFile, src, len);
#else
	const cardengineArm9* const E = ce9; // (ce9 itself is volatile: each use of it is a load)
	const u32 blockSize = E->cacheBlockSize;
	const u32 from = src;
	u32 commandRead = 0; // asked for once a read, at the first block that is missing

	accessCounter++;

	#ifdef ASYNCPF
	processAsyncCommand();
	#endif

	sysSetCardOwner(BUS_OWNER_ARM7);

	/* if ((ce9->valueBits & cacheDisabled) && (u32)dst >= 0x02000000 && (u32)dst < 0x03000000) {
		DC_InvalidateRange((u32*)dst, len);

		// Write the command
		sharedAddr[0] = (vu32)dst;
		sharedAddr[1] = len;
		sharedAddr[2] = ((ce9->valueBits & overlaysCached) && src >= ce9->overlaysSrc && src < ndsHeader->arm7romOffset) ? src+0x80000000 : src;
		sharedAddr[3] = commandRead;

		waitForArm7();
		// fileRead((char*)dst, ((ce9->valueBits & overlaysCached) && src >= ce9->overlaysSrcAlign && src < ce9->overlaysSrcAlign+ce9->overlaysSizeAlign) ? apFixOverlaysFile : romFile, src, len);
	} else { */
		// Read via the main RAM cache
		//bool runSleep = true;
		while (len > 0) {
			const u32 sector = src & -blockSize; // CE9_BLOCK_FLOOR
			int slot = getSlotForSector(sector);
			vu8* buffer = getCacheAddress(slot);
			#ifdef ASYNCPF
			u32 nextSector = sector+ce9->cacheBlockSize;
			#endif
			// Read max CACHE_READ_SIZE via the main RAM cache
			if (RARE(slot == -1)) {
				if (!commandRead) {
					runSleepMs = (((ce9->valueBits & asyncCardRead) || ce9->strmLoadFlag) && REG_IME != 0 && REG_IF != 0);
					commandRead = ((isDma || ce9->strmLoadFlag || asyncDataAvailable(from)) ? 0x025FFB09 : 0x025FFB08);
				}
				#ifndef TWLSDK
				if (ce9->valueBits & tFormersFix) vramToWram((u32)dst);
				#endif

				#ifdef ASYNCPF
				getAsyncSector();
				#endif

				slot = fillCacheSlot(src, commandRead);
				buffer = getCacheAddress(slot);

				#ifdef ASYNCPF
				updateDescriptor(slot, sector);

				triggerAsyncPrefetch(src + ce9->cacheBlockSize, nextSector);
				#endif

				#ifndef TWLSDK
				if (ce9->valueBits & tFormersFix) wramToVram();
				#endif
			} else {
				#ifdef ASYNCPF
				if(cacheCounter[slot] == 0x0FFFFFFF) {
					// prefetch successfull
					getAsyncSector();

					triggerAsyncPrefetch(src + ce9->cacheBlockSize, nextSector);
				} /*else {
					int i;
					for(i=0; i<5; i++) {
						if(asyncQueue[i]==sector) {
							// prefetch successfull
							triggerAsyncPrefetch(nextSector);
							break;
						}
					}
				}*/
				updateDescriptor(slot, sector);
				#endif
			}

			//getSdatAddr(sector, (u32)buffer);

			u32 len2 = len;
			if (RARE((src - sector) + len2 > blockSize)) {
				len2 = sector - src + blockSize;
			}

			#ifndef ASYNCPF
			updateDescriptor(slot, sector);
			#endif

			#ifdef DEBUG
			// Send a log command for debug purpose
			// -------------------------------------
			commandRead = 0x026ff800;

			sharedAddr[0] = dst;
			sharedAddr[1] = len2;
			sharedAddr[2] = buffer+src-sector;
			sharedAddr[3] = commandRead;

			waitForArm7();
			// -------------------------------------
			#endif

    		// Copy directly
			/*if (isDma) {
				ndmaCopyWordsAsynch(0, (u8*)buffer+(src-sector), dst, len2);
				while (ndmaBusy(0)) {
					if (runSleep) {
						sleepMs(1);
					}
				}
			} else {*/
				tonccpy(dst, (u8*)buffer+(src-sector), len2);
			//}

			len -= len2;
			if (RARE(len > 0)) {
				src += len2;
				dst += len2;
				accessCounter++;
			}
		}
	// }
	runSleepMs = false;
#endif

	#ifndef GSDD
	#ifndef TWLSDK
	if (RARE(ce9->valueBits & cacheFlushFlag)) {
		cacheFlush(); //workaround for some weird data-cache issue in Bowser's Inside Story.
	}
	#endif
	#endif
}

static inline void cardReadRAM(u8* dst, u32 src, u32 len/*, int romPartNo*/) {
	#ifdef DEBUG
	// Send a log command for debug purpose
	// -------------------------------------
	commandRead = 0x026ff800;

	sharedAddr[0] = dst;
	sharedAddr[1] = len;
	sharedAddr[2] = ce9->romLocation[romPartNo]+src;
	sharedAddr[3] = commandRead;

	waitForArm7();
	// -------------------------------------
	#endif

	if (RARE(src < 0x160)) {
		u32 newSrc = (u32)ndsHeader+src;
		tonccpy(dst, (u8*)newSrc, len);
		return;
	}

	// Copy directly
	#ifdef TWLSDK
	u32 newSrc = ce9->romLocation/*[romPartNo]*/+src;
	if (src > *(u32*)0x02FFE1C0) {
		newSrc -= *(u32*)0x02FFE1CC;
	}
	tonccpy(dst, (u8*)newSrc, len);
	#else
	// tonccpy(dst, (u8*)ce9->romLocation/*[romPartNo]*/+src, len);
	u32 newSrc = 0;
	u32 newLen = 0;
	bool srcFound = false;
	int i = 0;
	for (i = 0; i < ce9->romMapLines; i++) {
		if (src >= ce9->romMap[i][0] && (i == ce9->romMapLines-1 || src < ce9->romMap[i+1][0])) {
			srcFound = true;
			break;
		}
	}
	if (!srcFound) {
		toncset(dst, 0, len); // Fill dst with 0 if ROM area is not within the map
		return;
	}
	if (ce9->valueBits & useSharedWram) {
		WRAM_CR = 0; // Set shared WRAM to ARM9
	}
	while (len > 0) {
		newLen = len;
		if (i < ce9->romMapLines) {
			newSrc = (ce9->romMap[i][1]-ce9->romMap[i][0])+src;
			while (newSrc+newLen > ce9->romMap[i][2]) {
				newLen--;
			}
			tonccpy(dst, (u8*)newSrc, newLen);
		} else {
			toncset(dst, 0, newLen); // Fill dst with 0 if ROM area is not within the map
		}
		src += newLen;
		dst += newLen;
		len -= newLen;
		i++;
	}
	#endif
}

bool isNotTcm(u32 address, u32 len) {
    u32 base = (getDtcmBase()>>12) << 12;
    return    // test data not in ITCM
    address > 0x02000000
    // test data not in DTCM
    && (address < base || address> base+0x4000)
    && (address+len < base || address+len> base+0x4000);
}

void setBL(int arg1, int arg2) {
	*(u32*)arg1 = (((u32)(arg2 - arg1 - 8) >> 2) & 0xFFFFFF) | 0xEB000000;
}

#ifndef TWLSDK
#ifndef GSDD
static int counter=0;
int cardReadPDash(u32* cacheStruct, u32 src, u8* dst, u32 len) {
	vu32* volatile cardStruct = (vu32* volatile)ce9->cardStruct0;

    cardStruct[0] = src;
    cardStruct[1] = (vu32)dst;
    cardStruct[2] = len;

	cardRead(cacheStruct, dst, src, len);

    counter++;
	return counter;
}
#else
void gsddFix(void) {
	const u32 gsddOverlayOffset = *(u32*)0x02FFF000;
	extern u32 gsdd_fix2;

	// Patch overlay 335 (DSProtect v2.01s)
	if (*(u32*)gsddOverlayOffset == 0xE163F679)
	{
		setBL(gsddOverlayOffset+0x115C, gsdd_fix2);
	} else // Patch overlay 334 (DSProtect v2.01)
	if (*(u32*)gsddOverlayOffset == 0xE544AA7C)
	{
		VoidFn decrypt = (VoidFn)(gsddOverlayOffset+0x1210);
		(*decrypt)();

		setBL(gsddOverlayOffset+0xA4C, gsdd_fix2);
	}
}

void gsddFix2(u32* code) {
	// Patch overlay 335 (DSProtect v2.01s) (Part 2)
	if (code[0] == 0xE92D4FF8 && code[1] == 0xE24DDF92 && code[2] == 0xE3A0BA07) {
		code[0x224/sizeof(u32)] += 0xE0000000; // beq -> b
		code[0x278/sizeof(u32)] = 0xE3A01000; // mov r1, #0
		code[0x27C/sizeof(u32)] = 0xE3A00000; // mov r0, #0
		code[0x284/sizeof(u32)] = 0xE1A00000; // nop
		code[0x288/sizeof(u32)] = 0xE1A00000; // nop
	} else // Patch overlay 334 (DSProtect v2.01) (Part 2)
	if (code[0] == 0xE92D4FF0 && code[1] == 0xE24DDF93 && code[2] == 0xE58D000C && code[3] == 0xE3A0BA07) {
		code[0x228/sizeof(u32)] += 0xE0000000; // beq -> b
		code[0x2C4/sizeof(u32)] = 0xE3A01000; // mov r1, #0
		code[0x2C8/sizeof(u32)] = 0xE3A00000; // mov r0, #0
		code[0x2D0/sizeof(u32)] = 0xE1A00000; // nop
		code[0x2D4/sizeof(u32)] = 0xE1A00000; // nop
	}
}

#endif
#endif

#ifndef GSDD
void setB(int arg1, int arg2) {
	*(u32*)arg1 = (((u32)(arg2 - arg1 - 8) >> 2) & 0xFFFFFF) | 0xEA000000;
}
#endif

//extern void region2Disable();

// Required for proper access to the extra DSi RAM
extern void debugRamMpuFix();

// Revert region 0 patch
extern void region0Fix();

static inline void applyColorLut(bool processExtPalettes) {
	#ifdef TWLSDK
	if (*(u16*)(CARDENGINEI_ARM9_CLUT_LOCATION+2) != 0xEA00) {
		return;
	}
	#endif
	volatile void (*code)(bool) = (volatile void*)CARDENGINEI_ARM9_CLUT_LOCATION;
	(*code)(processExtPalettes);
}

void cardRead(u32* cacheStruct, u8* dst0, u32 src0, u32 len0) {
	//nocashMessage("\narm9 cardRead\n");
	#ifdef TWLSDK
	u32 src = src0;
	u8* dst = dst0;
	u32 len = len0;

	if (src == ndsHeader->romSize) {
		tonccpy(dst, (u8*)0x02FFDC00, len); // Load pre-loaded RSA key
		return;
	}
	#else
	#ifdef GSDD
	u32 src = src0;
	u8* dst = dst0;
	u32 len = len0;

	if (src == ndsHeader->romSize) {
		tonccpy(dst, (u8*)0x027FFEC0, len); // Load pre-loaded RSA key
		return;
	}
#if defined(HOME_GUEST) && !defined(DLDI)
	homeReadStart(&readState, ce9->valueBits); // universal Home entry, this engine variant too (no title is named anywhere)
#endif
	#else
#if defined(HOME_GUEST) && !defined(DLDI)
	homeReadStart(&readState, ce9->valueBits); // these two, and the rest of what is done before a read (homeGuestHook.c)
#else
	initialize();

	if (!(ce9->valueBits & isSdk5)) {
		debugRamMpuFix();
	}
#endif

	u32 src = src0;
	u8* dst = dst0;
	u32 len = len0;

	if (!(ce9->valueBits & isSdk5)) {
		const vu32* const cardStruct = (vu32*)ce9->cardStruct0;
		src = cardStruct[0];
		dst = (u8*)cardStruct[1];
		len = cardStruct[2];
	} else if (RARE(src == ndsHeader->romSize)) {
		tonccpy(dst, (u8*)0x027FFEC0, len); // Load pre-loaded RSA key
		return;
	}
	#endif
	#endif

#if !defined(HOME_GUEST) || defined(TWLSDK) || defined(DLDI) // (else: homeReadStart)
	if (!flagsSet) {
		/* #ifndef TWLSDK
		if (!(ce9->valueBits & isSdk5) && region0FixNeeded) {
			region0Fix();
		}
		#endif */
		#ifdef DLDI
		if (!driveInitialized) {
			FAT_InitFiles(false);
			driveInitialized = true;
		}
		#endif
		if (ce9->valueBits & enableExceptionHandler) {
			setExceptionHandler2();
		}
		flagsSet = true;
	}
#if defined(HOME_KEEPER) && defined(TWLSDK) && !defined(DLDI)
	homeVectorInstall(IRQ_VBLANK); // Home in a program that owns all of main memory (home_keeper.h); it takes the exception pointer set just above
#endif

	enableIPC_SYNC();
#endif

	cardengineArm9* const E = ce9; // (ce9 itself is volatile: each use of it is a load)
	const u32 bits = E->valueBits;

	// Simulate ROM mirroring
	while (RARE(src >= E->romPaddingSize)) {
		src -= E->romPaddingSize;
	}

	#ifdef DEBUG
	u32 commandRead;

	// send a log command for debug purpose
	// -------------------------------------
	commandRead = 0x026ff800;

	sharedAddr[0] = dst;
	sharedAddr[1] = len;
	sharedAddr[2] = src;
	sharedAddr[3] = commandRead;

	waitForArm7();
	// -------------------------------------*/
	#endif

	#ifdef GSDD
	if (src < 0x8000) {
		// Fix reads below 0x8000
		src = 0x8000 + (src & 0x1FF);
	}
	#else
	if (RARE(src < 0x8000) && (bits & cardReadFix)) {
		// Fix reads below 0x8000
		src = 0x8000 + (src & 0x1FF);
	}
	#endif

	bool part = false;
	//int romPartNo = 0;
	if (!(bits & ROMinRAM)) {
		#ifndef TWLSDK
		for (int i = 0; i < 4; i++) {
			if (USUAL(E->romPartSrc[i] == 0)) {
				break;
			}
			part = (src >= E->romPartSrc[i] && src < E->romPartSrcEnd[i]);
			if (part) {
				// romPartNo = i;
				break;
			}
		}
		#else
		part = (E->romPartSrc[0] > 0 && src >= E->romPartSrc[0] && src < E->romPartSrcEnd[0]);
		#endif
		/* #ifndef DLDI
		#ifndef TWLSDK
		if (romPart && (ce9->valueBits & waitForPreloadToFinish)) {
			if (isPreloadFinished()) {
				sharedAddr[5] = 0;
				ce9->valueBits &= ~waitForPreloadToFinish;
			} else {
				romPart = false;
			}
		}
		#endif
		#endif */
	}
	romPart = part;
	if ((bits & ROMinRAM) || part) { // (as usual as the other way: small games lie in the memory as a whole)
		cardReadRAM(dst, src, len/*, romPartNo*/);
	#ifndef TWLSDK
	} else if ((bits & fntFatCached) && RARE(src >= E->fntSrc && src < E->fntSrc+E->fntFatSize)) {
		tonccpy(dst, (u8*)((0x03700000-E->fntSrc)+src), len);
	#endif
	} else {
#if !defined(DLDI) && ((defined(HOME_GUEST) && !defined(TWLSDK)) || (defined(HOME_KEEPER) && defined(TWLSDK)))
		homeGuestCardReadBusy++; // guest Home: the card cache is in use
#endif
		cardReadNormal(dst, src, len);
#if !defined(DLDI) && ((defined(HOME_GUEST) && !defined(TWLSDK)) || (defined(HOME_KEEPER) && defined(TWLSDK)))
		homeGuestCardReadBusy--;
#endif
		#ifndef DLDI
		if (len >= 0x2C && RARE(*(u32*)dst == 0x53445856)) { // 'VXDS', the head of a film
			noteFilm((u32*)dst, src);
		}
		#endif
	}
	E->strmLoadFlag = 0;
	isDma = false;
	#ifndef GSDD
	if (RARE(E->mobiclipEndOffset)) {
		static bool patched = false;
		u32* endOffset = ce9->mobiclipEndOffset;
		if (
			endOffset[0] == 0xE25AA002
		 && endOffset[1] == 0xCAFFFEA1
		 && endOffset[2] == 0xE28DD018
		 && endOffset[3] == 0xE8BD9FF0
		) {
			if (!patched) {
				u32* offset = ce9->mobiclipStartOffset;
				bool found = false;
				int add = 16;

				offset -= 0xBC/4;
				found = (offset[16] == 0xE597000C);

				if (!found) {
					offset = ce9->mobiclipStartOffset;
					offset += 0x1864/4;
					add++;

					found = (offset[17] == 0xE597000C);
				}

				if (!found) {
					offset = ce9->mobiclipStartOffset;
					offset += 0x1A64/4;

					found = (offset[17] == 0xE597000C);
				}

				if (!found) {
					offset = ce9->mobiclipStartOffset;
					offset += 0x1A88/4;

					found = (offset[17] == 0xE597000C);
				}

				if (!found) {
					return;
				}

				if (found) {
					offset += add;
					setBL((u32)offset, (u32)ce9->patches->strmLoadFlagEnable_mobiclip);
				}

				patched = true;
			}
		} else {
			patched = false;
		}
	}
	if (RARE(E->postCardReadCodeOffset)) {
		volatile void (*code)() = (volatile void*)ce9->postCardReadCodeOffset;
		(*code)();
	}
	#endif
}

/*void cardPullOut(void) {
	if (*(vu32*)(0x027FFB30) != 0) {
		// volatile int (*terminateForPullOutRef)(u32*) = *ce9->patches->terminateForPullOutRef;
        // (*terminateForPullOutRef);
		// sharedAddr[3] = 0x5245424F;
		// waitForArm7();
	}
}*/

#define SMALL __attribute__((optimize("Os"))) // it waits for the SD card, or runs once: room counts, not time

SMALL bool nandRead(void* dst, u32 src, u32 len /* , u32 dma */) {
#ifdef DLDI
	if (ce9->valueBits & saveOnFlashcard) {
		sysSetCardOwner(BUS_OWNER_ARM9);
		bool res = fileRead(dst, savFile, src, len);
		sysSetCardOwner(BUS_OWNER_ARM7);
		return res;
	}
#endif
	// Send a command to the ARM7 to read the nand save
	const u32 commandRead = 0x025FFC01;
#if defined(HOME_GUEST) && !defined(TWLSDK) && !defined(DLDI)
	homeGuestCardReadBusy++; // guest Home: the card and its cache are in use
#endif

	#ifndef DLDI
	accessCounter++;

	while (len > 0) {
		u32 sector = CE9_BLOCK_FLOOR(src);
		int slot = getSlotForSector(sector+1);
		vu8* buffer = getCacheAddress(slot);
		// Read max CACHE_READ_SIZE via the main RAM cache
		if (slot == -1) {
			slot = allocateCacheSlot();

			buffer = getCacheAddress(slot);

			DC_InvalidateRange((u32*)buffer, ce9->cacheBlockSize);

			// Write the command
			sharedAddr[0] = (vu32)buffer;
			sharedAddr[1] = ce9->cacheBlockSize;
			sharedAddr[2] = sector;
			sharedAddr[3] = commandRead;

			waitForArm7();
		}

		updateDescriptor(slot, sector+1);

		u32 len2 = len;
		if ((src - sector) + len2 > ce9->cacheBlockSize) {
			len2 = sector - src + ce9->cacheBlockSize;
		}

		tonccpy(dst, (u8*)buffer+(src-sector), len2);

		len -= len2;
		if (len > 0) {
			src += len2;
			dst += len2;
			accessCounter++;
		}
	}
	#else
	DC_InvalidateRange(dst, len);

	// Write the command
	sharedAddr[0] = (u32)dst;
	sharedAddr[1] = len;
	sharedAddr[2] = src;
	sharedAddr[3] = commandRead;

	waitForArm7();
	#endif
#if defined(HOME_GUEST) && !defined(TWLSDK) && !defined(DLDI)
	homeGuestCardReadBusy--;
#endif
    return true;
}

SMALL bool nandWrite(void* src, u32 dst, u32 len /* , u32 dma */) {
#ifdef DLDI
	if (ce9->valueBits & saveOnFlashcard) {
		sysSetCardOwner(BUS_OWNER_ARM9);
		bool res = fileWrite(src, savFile, dst, len);
		sysSetCardOwner(BUS_OWNER_ARM7);
		return res;
	}
#endif
	// Send a command to the ARM7 to write the nand save
	const u32 commandWrite = 0x025FFC02;
#if defined(HOME_GUEST) && !defined(TWLSDK) && !defined(DLDI)
	homeGuestCardReadBusy++; // guest Home: the card and its cache are in use
#endif

	#ifndef DLDI
	const u32 commandRead = 0x025FFC01;

	accessCounter++;

	while (len > 0) {
		u32 sector = CE9_BLOCK_FLOOR(dst);
		int slot = getSlotForSector(sector+1);
		vu8* buffer = getCacheAddress(slot);
		// Read max CACHE_READ_SIZE via the main RAM cache
		if (slot == -1) {
			slot = allocateCacheSlot();

			buffer = getCacheAddress(slot);

			DC_InvalidateRange((u32*)buffer, ce9->cacheBlockSize);

			// Write the command
			sharedAddr[0] = (vu32)buffer;
			sharedAddr[1] = ce9->cacheBlockSize;
			sharedAddr[2] = sector;
			sharedAddr[3] = commandRead;

			waitForArm7();
		}

		updateDescriptor(slot, sector+1);

		u32 len2 = len;
		if ((dst - sector) + len2 > ce9->cacheBlockSize) {
			len2 = sector - dst + ce9->cacheBlockSize;
		}

		tonccpy((u8*)buffer+(dst-sector), src, len2);

		DC_FlushRange((u32*)buffer, ce9->cacheBlockSize);

		// Write the command
		sharedAddr[0] = (vu32)buffer;
		sharedAddr[1] = ce9->cacheBlockSize;
		sharedAddr[2] = sector;
		sharedAddr[3] = commandWrite;

		waitForArm7();

		len -= len2;
		if (len > 0) {
			dst += len2;
			src += len2;
			accessCounter++;
		}
	}
	#else
	DC_FlushRange(src, len);

	// Write the command
	sharedAddr[0] = (u32)src;
	sharedAddr[1] = len;
	sharedAddr[2] = dst;
	sharedAddr[3] = commandWrite;

	waitForArm7();
 	#endif
#if defined(HOME_GUEST) && !defined(TWLSDK) && !defined(DLDI)
	homeGuestCardReadBusy--;
#endif
	return true;
}

#ifdef TWLSDK
bool sharedFontRead(void* dst, u32 src, u32 len /* , u32 dma */) {
#ifdef DLDI
	// if (ce9->valueBits & saveOnFlashcard) {
		sysSetCardOwner(BUS_OWNER_ARM9);
		bool res = fileRead(dst, sharedFontFile, src, len);
		sysSetCardOwner(BUS_OWNER_ARM7);
		return res;
	// }
#endif
	// Send a command to the ARM7 to read the shared font
	const u32 commandRead = 0x025FFC03;

	#ifndef DLDI
	accessCounter++;

	while (len > 0) {
		u32 sector = CE9_BLOCK_FLOOR(src);
		int slot = getSlotForSector(sector+2);
		vu8* buffer = getCacheAddress(slot);
		// Read max CACHE_READ_SIZE via the main RAM cache
		if (slot == -1) {
			slot = allocateCacheSlot();

			buffer = getCacheAddress(slot);

			DC_InvalidateRange((u32*)buffer, ce9->cacheBlockSize);

			// Write the command
			sharedAddr[0] = (vu32)buffer;
			sharedAddr[1] = ce9->cacheBlockSize;
			sharedAddr[2] = sector;
			sharedAddr[3] = commandRead;

			waitForArm7();
		}

		updateDescriptor(slot, sector+2);

		u32 len2 = len;
		if ((src - sector) + len2 > ce9->cacheBlockSize) {
			len2 = sector - src + ce9->cacheBlockSize;
		}

		tonccpy(dst, (u8*)buffer+(src-sector), len2);

		len -= len2;
		if (len > 0) {
			src += len2;
			dst += len2;
			accessCounter++;
		}
	}
	#else
	DC_InvalidateRange(dst, len);

	// Write the command
	sharedAddr[0] = (u32)dst;
	sharedAddr[1] = len;
	sharedAddr[2] = src;
	sharedAddr[3] = commandRead;

	waitForArm7();
	#endif
    return true;
}

static bool sharedFontOpened = false;
static bool dsiSaveInited = false;
static bool dsiSaveExists = false;
static u32 dsiSavePerms = 0;
static s32 dsiSaveSeekPos = 0;
static s32 dsiSaveSize = 0;
static s32 dsiSaveResultCode = 0;

typedef struct dsiSaveInfo
{
	u32 attributes;
	u32 ctime[6];
	u32 mtime[6];
	u32 atime[6];
	u32 filesize;
	u32 id;
}
dsiSaveInfo;

static void dsiSaveInit(void) {
	if (dsiSaveInited) {
		return;
	}
	u32 existByte = 0;

	int oldIME = enterCriticalSection();
	nandRead((char*)&dsiSaveSize, ce9->saveSize-4, 4);
	nandRead((char*)&existByte, ce9->saveSize-8, 4);
	leaveCriticalSection(oldIME);

	// Only 1 is ever written here. Anything else is what the card held before the save was made, and so is the length.
	dsiSaveExists = (existByte == 1);
	if (!dsiSaveExists) dsiSaveSize = 0;
	dsiSaveInited = true;
}

u32 dsiSaveCheckExists(void) {
	if (savFile->firstCluster == CLUSTER_FREE || savFile->firstCluster == CLUSTER_EOF) {
		return 1;
	}

	dsiSaveInit();

	return dsiSaveExists ? 0 : 1;
}

u32 dsiSaveGetResultCode(const char* path) {
	if (savFile->firstCluster == CLUSTER_FREE || savFile->firstCluster == CLUSTER_EOF) {
		return 0xE;
	}

	dsiSaveInit();

	if (strcmp(path, "data") == 0) // Specific to EnjoyUp-developed games
	{
		return dsiSaveExists ? 8 : 0xE;
	}
	return dsiSaveResultCode;
}

bool dsiSaveCreate(const char* path, u32 permit) {
	dsiSaveSeekPos = 0;
	if (savFile->firstCluster == CLUSTER_FREE || savFile->firstCluster == CLUSTER_EOF) {
		dsiSaveResultCode = 0xE;
		return false;
	}

	dsiSaveInit();
	//if ((!dsiSaveExists && permit == 1) || (dsiSaveExists && permit == 2)) {
	//	return false;
	//}

	if (strcmp(path, "data") == 0) // Specific to EnjoyUp-developed games
	{
		return !dsiSaveExists;
	} else
	if (!dsiSaveExists) {
		u32 made[2] = {1, 0};	// it exists, and is empty

		int oldIME = enterCriticalSection();
		nandWrite((char*)made, ce9->saveSize-8, 8);
		leaveCriticalSection(oldIME);

		dsiSaveExists = true;
		dsiSaveResultCode = 0;
		return true;
	}
	dsiSaveResultCode = 8;
	return false;
}

bool dsiSaveDelete(const char* path) {
	dsiSaveSeekPos = 0;
	if (savFile->firstCluster == CLUSTER_FREE || savFile->firstCluster == CLUSTER_EOF) {
		dsiSaveResultCode = 0xE;
		return false;
	}

	if (dsiSaveExists) {
		dsiSaveSize = 0;

		int oldIME = enterCriticalSection();
		nandWrite((char*)&dsiSaveSize, ce9->saveSize-4, 4);
		nandWrite((char*)&dsiSaveSize, ce9->saveSize-8, 4);
		leaveCriticalSection(oldIME);

		dsiSaveExists = false;
		dsiSaveResultCode = 0;
		return true;
	}
	dsiSaveResultCode = 8;
	return false;
}

bool dsiSaveGetInfo(const char* path, dsiSaveInfo* info) {
	toncset(info, 0, sizeof(dsiSaveInfo));
	if (savFile->firstCluster == CLUSTER_FREE || savFile->firstCluster == CLUSTER_EOF) {
		dsiSaveResultCode = 0xE;
		return false;
	}

	dsiSaveInit();
	dsiSaveResultCode = 0;

	if (strcmp(path, "dataPub:") == 0 || strcmp(path, "dataPub:/") == 0
	 || strcmp(path, "dataPrv:") == 0 || strcmp(path, "dataPrv:/") == 0)
	{
		return true;
	} else if (!dsiSaveExists) {
		dsiSaveResultCode = 0xB;
		return false;
	}

	info->filesize = dsiSaveSize;
	return true;
}

u32 dsiSaveSetLength(void* ctx, s32 len) {
	dsiSaveSeekPos = 0;
	if (savFile->firstCluster == CLUSTER_FREE || savFile->firstCluster == CLUSTER_EOF) {
		dsiSaveResultCode = 1;
		return 1;
	}

	if (len > ce9->saveSize-0x200) {
		len = ce9->saveSize-0x200;
	}

	dsiSaveSize = len;

	int oldIME = enterCriticalSection();
	bool res = nandWrite((char*)&dsiSaveSize, ce9->saveSize-4, 4);
	dsiSaveResultCode = res ? 0 : 1;
	toncset32(ctx+0x14, dsiSaveResultCode, 1);
	leaveCriticalSection(oldIME);

	return dsiSaveResultCode;
}

bool dsiSaveOpen(void* ctx, const char* path, u32 mode) {
	dsiSaveSeekPos = 0;
	if (strcmp(path, "nand:/<sharedFont>") == 0) {
		if (sharedFontFile->firstCluster == CLUSTER_FREE || sharedFontFile->firstCluster == CLUSTER_EOF) {
			dsiSaveResultCode = 0xE;
			toncset32(ctx+0x14, dsiSaveResultCode, 1);
			return false;
		}
		dsiSaveResultCode = 0;
		toncset32(ctx+0x14, dsiSaveResultCode, 1);
		sharedFontOpened = true;
		return true;
	}
	if (savFile->firstCluster == CLUSTER_FREE || savFile->firstCluster == CLUSTER_EOF) {
		dsiSaveResultCode = 0xE;
		toncset32(ctx+0x14, dsiSaveResultCode, 1);
		return false;
	}

	dsiSaveInit();
	dsiSaveResultCode = dsiSaveExists ? 0 : 0xB;
	toncset32(ctx+0x14, dsiSaveResultCode, 1);

	dsiSavePerms = mode;
	return dsiSaveExists;
}

bool dsiSaveClose(void* ctx) {
	dsiSaveSeekPos = 0;
	if (sharedFontOpened) {
		sharedFontOpened = false;
		if (sharedFontFile->firstCluster == CLUSTER_FREE || sharedFontFile->firstCluster == CLUSTER_EOF) {
			dsiSaveResultCode = 0xE;
			toncset32(ctx+0x14, dsiSaveResultCode, 1);
			return false;
		}
		dsiSaveResultCode = 0;
		toncset32(ctx+0x14, dsiSaveResultCode, 1);
		return true;
	}
	if (savFile->firstCluster == CLUSTER_FREE || savFile->firstCluster == CLUSTER_EOF) {
		dsiSaveResultCode = 0xE;
		toncset32(ctx+0x14, dsiSaveResultCode, 1);
		return false;
	}
	//toncset(ctx, 0, 0x80);
	dsiSaveResultCode = dsiSaveExists ? 0 : 0xB;
	toncset32(ctx+0x14, dsiSaveResultCode, 1);
	return dsiSaveExists;
}

u32 dsiSaveGetLength(void* ctx) {
	dsiSaveSeekPos = 0;
	if (savFile->firstCluster == CLUSTER_FREE || savFile->firstCluster == CLUSTER_EOF) {
		return 0;
	}

	if (dsiSaveExists) {
		dsiSaveResultCode = 0;
		toncset32(ctx+0x14, dsiSaveResultCode, 1);
	}
	return dsiSaveSize;
}

u32 dsiSaveGetPosition(void* ctx) {
	if (savFile->firstCluster == CLUSTER_FREE || savFile->firstCluster == CLUSTER_EOF) {
		return 0;
	}

	return dsiSaveSeekPos;
}

bool dsiSaveSeek(void* ctx, s32 pos, u32 mode) {
	if (sharedFontOpened) {
		if (sharedFontFile->firstCluster == CLUSTER_FREE || sharedFontFile->firstCluster == CLUSTER_EOF) {
			dsiSaveResultCode = 0xE;
			return false;
		}
		dsiSaveSeekPos = pos;
		dsiSaveResultCode = 0;
		toncset32(ctx+0x14, dsiSaveResultCode, 1);
		return true;
	}
	if (savFile->firstCluster == CLUSTER_FREE || savFile->firstCluster == CLUSTER_EOF) {
		dsiSaveResultCode = 0xE;
		toncset32(ctx+0x14, dsiSaveResultCode, 1);
		return false;
	}
	if (!dsiSaveExists) {
		dsiSaveResultCode = 1;
		toncset32(ctx+0x14, dsiSaveResultCode, 1);
		return false;
	}
	dsiSaveSeekPos = pos;
	dsiSaveResultCode = 0;
	toncset32(ctx+0x14, dsiSaveResultCode, 1);
	return true;
}

s32 dsiSaveRead(void* ctx, void* dst, u32 len) {
	if (!sharedFontOpened) {
		if (dsiSavePerms == 2 || !dsiSaveExists) {
			dsiSaveResultCode = 1;
			toncset32(ctx+0x14, dsiSaveResultCode, 1);
			return -1; // Return if only write perms are set
		}

		if (dsiSaveSize == 0) {
			dsiSaveResultCode = 1;
			toncset32(ctx+0x14, dsiSaveResultCode, 1);
			return 0;
		}

		while (dsiSaveSeekPos+len > dsiSaveSize) {
			len--;
		}

		if (len == 0) {
			dsiSaveResultCode = 1;
			toncset32(ctx+0x14, dsiSaveResultCode, 1);
			return 0;
		}
	}

	int oldIME = enterCriticalSection();
	bool res = sharedFontOpened ? sharedFontRead(dst, dsiSaveSeekPos, len) : nandRead(dst, dsiSaveSeekPos, len);
	dsiSaveResultCode = res ? 0 : 1;
	toncset32(ctx+0x14, dsiSaveResultCode, 1);
	leaveCriticalSection(oldIME);
	if (res) {
		dsiSaveSeekPos += len;
		return len;
	}
	return -1;
}

s32 dsiSaveWrite(void* ctx, void* src, s32 len) {
	if (dsiSavePerms == 1 || !dsiSaveExists) {
		dsiSaveResultCode = 1;
		toncset32(ctx+0x14, dsiSaveResultCode, 1);
		return -1; // Return if only read perms are set
	}

	if (dsiSaveSeekPos >= ce9->saveSize-0x200) {
		return 0;
	}

	while (dsiSaveSeekPos+len > ce9->saveSize-0x200) {
		// Do not overwrite exist flag and save file size
		len--;
	}

	int oldIME = enterCriticalSection();
	bool res = nandWrite(src, dsiSaveSeekPos, len);
	dsiSaveResultCode = res ? 0 : 1;
	toncset32(ctx+0x14, dsiSaveResultCode, 1);
	leaveCriticalSection(oldIME);
	if (res) {
		if (dsiSaveSize < dsiSaveSeekPos+len) {
			dsiSaveSize = dsiSaveSeekPos+len;

			int oldIME = enterCriticalSection();
			nandWrite((char*)&dsiSaveSize, ce9->saveSize-4, 4);
			leaveCriticalSection(oldIME);
		}
		dsiSaveSeekPos += len;
		return len;
	}
	return -1;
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
	REG_MBK9 = *(u32*)0x02FFE1AC;
}
#endif

/*u32 cartRead(u32 dma, u32 src, u8* dst, u32 len, u32 type) {
	if (src >= 0x02000000 ? (gbaSavFile->firstCluster == CLUSTER_FREE) : (gbaFile->firstCluster == CLUSTER_FREE)) {
		return false;
	}

	fileRead(dst, src >= 0x02000000 ? *gbaSavFile : *gbaFile, src, len, 0);
	return true;
	return 0;
}*/

extern void reset(u32 param, u32 tid2);

void inGameMenu(s32* exRegisters) {
	int oldIME = enterCriticalSection();
	u16 hblankDma[4];
	volatile u16 *dmaControl = (volatile u16*)0x040000BA; // DMA0CNT_H
	const unsigned hblankMask = pauseHblankDma(dmaControl, hblankDma);

#ifdef HOME_DIAG_ENTRY_TIMING
	/* EMULATOR-ONLY TIMING DIAGNOSTIC. These two loops already tick once per
	 * frame, so counting their iterations measures, in WHOLE FRAMES, how long
	 * the ARM9 waited for the ARM7 to announce IGML and then how long the ARM7
	 * held it while loadInGameMenu wrote 40 KiB of game RAM to the SD page file
	 * and read 40 KiB of menu back. Frames cannot wrap. Nothing is bypassed:
	 * the waits themselves are unchanged. The block is reset here, at the first
	 * point in the entry this build can reach, so a later stale read is
	 * impossible. */
	hdiagReset();
	hdiagState(HDIAG_S_PRE_IGML);
	{
		unsigned before = 0, during = 0;
		while (sharedAddr[5] != 0x4C4D4749) { // 'IGML'
			while (REG_VCOUNT != 191) swiDelay(100);
			while (REG_VCOUNT == 191) swiDelay(100);
			++before; hdiagTick();
		}
		while (sharedAddr[5] == 0x4C4D4749) { // 'IGML'
			while (REG_VCOUNT != 191) swiDelay(100);
			while (REG_VCOUNT == 191) swiDelay(100);
			++during; hdiagTick();
		}
		hdiagCount(HDIAG_W_PRE_IGML_FRAMES, before);
		hdiagCount(HDIAG_W_IGML_HELD_FRAMES, during);
		hdiagState(HDIAG_S_MENU);
	}
#else
	while (sharedAddr[5] != IGM_LOADED) swiDelay(100);
#endif

	#ifndef TWLSDK
	if (ce9->valueBits & useSharedWram) {
		WRAM_CR = 0; // Set shared WRAM to ARM9
	}
	#endif

	*(u32*)(INGAME_MENU_LOCATION + IGM_TEXT_SIZE_ALIGNED) = (u32)sharedAddr;
	volatile u32 (*inGameMenu)(s32*, u32, s32*) = (volatile void*)INGAME_MENU_LOCATION + IGM_ENTRY;
	const u32 res = (*inGameMenu)(&ce9->mainScreen, ce9->consoleModel, exRegisters);

	// Do not let ARM7 replace this image until ARM9 has returned from it.
	// A latched completion also cannot be missed when page IO is fast.
	sharedAddr[5] = IGM_UNLOAD_READY;
	while (sharedAddr[5] != IGM_UNLOAD_DONE) swiDelay(100);
	sharedAddr[5] = 0;

	#ifdef TWLSDK
	if (res == 0x54495845) {
		igmReset = true;
		if (*(u32*)0x02FFE234 == 0x00030004 || *(u32*)0x02FFE234 == 0x00030005) {
			reset(0, 0);
		} else {
			reset(0xFFFFFFFF, 0);
		}
	} else
	#endif
	if (res == 0x52534554) {
		igmReset = true;
	#ifdef TWLSDK
		if (*(u32*)0x02FFE234 == 0x00030004 || *(u32*)0x02FFE234 == 0x00030005) { // If DSiWare...
			reset(*(u32*)0x02FFE230, *(u32*)0x02FFE234);
		} else {
	#endif
			reset(0, 0);
	#ifdef TWLSDK
		}
	#endif
	}

	if (hblankMask) {
		// Re-arm the original raster table during VBlank, after all menu IO
		// and display restoration. The game's pending frame IRQ runs next.
		while (REG_VCOUNT < 192) swiDelay(100);
		restoreHblankDma(dmaControl, hblankDma, hblankMask);
	}
	leaveCriticalSection(oldIME);
}

//---------------------------------------------------------------------------------
void myIrqHandlerVcount(void) {
//---------------------------------------------------------------------------------
	#ifdef DEBUG
	nocashMessage("myIrqHandlerVcount");
	#endif

	applyColorLut(false);

	/* #ifndef TWLSDK
	if (sharedAddr[4] == 0x554E454D) {
		while (sharedAddr[4] != 0x54495845);
	}
	#endif */
}

//---------------------------------------------------------------------------------
void myIrqHandlerIPC(void) {
//---------------------------------------------------------------------------------
	#ifdef DEBUG
	nocashMessage("myIrqHandlerIPC");
	#endif

#ifndef GSDD
	/* Home is no longer entered here: the IPC sync interrupt is always one of
	 * ce7's own commands now (the request comes in at the BIOS IRQ pointer,
	 * card_engine_header.s homeVector), so none of them is ever swallowed. */
	const int ipcGetSync = IPC_GetSync();

	if (sharedAddr[4] == 0x39414D44) {
		sharedAddr[4] = 0;
		extern bool dmaDirectRead;
		if (dmaDirectRead) {
			endCardReadDma();
		}
		#ifndef DLDI
		else { // new dma method
			continueCardReadDmaArm7();
			continueCardReadDmaArm9();
		}
		#endif
	}

	switch (ipcGetSync) {
		case 0x3:
			break;
		case 0x5:
			igmReset = true;
			sharedAddr[3] = 0x54495845;
			#ifdef TWLSDK
			if (*(u32*)0x02FFE234 == 0x00030004 || *(u32*)0x02FFE234 == 0x00030005) {
				reset(0, 0);
			} else {
				reset(0xFFFFFFFF, 0);
			}
			#else
			reset(0xFFFFFFFF, 0);
			#endif
			break;
		case 0x7:
			ce9->mainScreen++;
			if(ce9->mainScreen > 2)
				ce9->mainScreen = 0;
		case 0x6: {
			if (ce9->valueBits & useColorLut) {
				if (!(ce9->valueBits & colorLutBlockVCount)) {
					u32* vcountHandler = ce9->irqTable + 2;
					if (*vcountHandler != (u32)ce9->patches->vcountHandlerRef) {
						ce9->intr_vcount_orig_return = *vcountHandler;
						*vcountHandler = (u32)ce9->patches->vcountHandlerRef;
					}

					SetYtrigger(0);
					REG_DISPSTAT |= DISP_YTRIGGER_IRQ;
					REG_IE |= IRQ_VCOUNT;
				}
				applyColorLut(true);

				if (ce9->mobiclipEndOffset) {
					u32* endOffset = ce9->mobiclipEndOffset;
					u32* offset = ce9->mobiclipStartOffset;
					if (
						endOffset[0] == 0xE25AA002
					 && endOffset[1] == 0xCAFFFEA1
					 && endOffset[2] == 0xE28DD018
					 && endOffset[3] == 0xE8BD9FF0
					 && offset[11] == 0xE5901004
					) {
						// Patch Mobiclip ARM9 overlay code
						u32* ce9clut = (u32*)CARDENGINEI_ARM9_CLUT_LOCATION;

						offset[11] = 0xE1A0E00F; // mov lr, pc
						offset[12] = 0xE51FF004; // ldr pc, =saveMobiclipFrameDst
						offset[13] = ce9clut[2];

						u32 branchOffset = (u32)endOffset;
						branchOffset += 0xC;
						setB(branchOffset, ce9clut[3]); // applyColorLutMobiclip
					}
				}
			}

			if (ce9->mainScreen == 1)
				REG_POWERCNT &= ~POWER_SWAP_LCDS;
			else if (ce9->mainScreen == 2)
				REG_POWERCNT |= POWER_SWAP_LCDS;
		}	break;
		case 0x9:
			inGameMenu((s32*)0);
			break;
	}

	if (sharedAddr[4] == 0x57534352) {
		holdScreens();
	}
#endif
}

u32 myIrqEnable(u32 irq, u32 unused, u32 from) {	// from: a real card's game only (CardIrqPlace)
	#ifdef DEBUG
	nocashMessage("myIrqEnable\n");
	#endif

	#ifdef GSDD
	return irq;
	#else

	int oldIME = enterCriticalSection();

	#ifdef TWLSDK
	if (!(ce9->valueBits & dsiBios) && *(u32*)0x02F70000 == 0xEA00002E) {
		extern void setLowVectors();

		u32* itcmAddr = (u32*)0x01000000;
		u32* newVectorAddr = (u32*)0x02000000;
		for (int i = 0; i < 8; i++) {
			itcmAddr[i] = 0xEA7FFFFE;
			newVectorAddr[i] = 0xEA3DBFFE;
		}

		setLowVectors();
	}
	#else
	initialize();
	#endif

	if (ce9->valueBits & enableExceptionHandler) {
		setExceptionHandler2();
	}

	/* #ifndef TWLSDK
	if (!(ce9->valueBits & isSdk5) && unpatchedFuncs->mpuDataOffset) {
		region0FixNeeded = unpatchedFuncs->mpuInitRegionOldData == 0x4000033;
	}
	#endif */

#if defined(HOME_KEEPER) && (defined(HOME_GUEST) || defined(TWLSDK)) && !defined(DLDI)
	if (ce9->valueBits & cardInSlot) {
		// The game reads its real card itself: this is the one moment for Home, and else nothing but the game's own function
		const u32 before = REG_IE;
		const bool started = (before | irq) & IRQ_VBLANK;	// (its library has set the exception pointer by then)
		#ifdef TWLSDK
		homeVectorInstall(irq);
		#else
		homeVectorTake();
		if (started) homeWatchLook(true);
		#endif
		const CardIrqPlace* place = (const CardIrqPlace*)ce9->romMap;
		if (started && place->back) {
			u32* const at = (u32*)(from - place->back);
			tonccpy(at, place->was, sizeof(place->was));
			DC_FlushRange(at, sizeof(place->was));
			IC_InvalidateRange(at, sizeof(place->was));
		}
		REG_IE = before | irq;
		leaveCriticalSection(oldIME);
		return before;
	}
	#ifndef TWLSDK
	homeVectorTake(); // a program that never reads its card (PictoChat's kind) has no other moment for it
	if ((ce9->valueBits & noCard) && ((REG_IE | irq) & IRQ_VBLANK)) homeWatchLook(true); // nor for the picture of the top screen (cardInSlot, above)
	#endif
#endif
	hookIPC_SYNC();

	u32 irq_before = REG_IE | IRQ_IPC_SYNC;
	irq |= IRQ_IPC_SYNC;
	REG_IPC_SYNC |= IPC_SYNC_IRQ_ENABLE;

	if ((ce9->valueBits & useColorLut) && !(ce9->valueBits & colorLutBlockVCount)) {
		irq_before = IRQ_VCOUNT;
		irq |= IRQ_VCOUNT;
		SetYtrigger(0);
		REG_DISPSTAT |= DISP_YTRIGGER_IRQ;
	}

	REG_IE |= irq;
	leaveCriticalSection(oldIME);
	return irq_before;

	#endif
}
