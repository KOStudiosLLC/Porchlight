/*
 * The keeper's second-processor part (home_keeper.h). The pause, the exact
 * timers, the keys and the power chip are homeGuestService.c's, the same text
 * the card engine of a DS-mode game runs; here is what is different: how it is
 * entered, and what is served while the program's memory is moved.
 */
#include <nds/ndstypes.h>
#include <nds/bios.h>
#include <nds/ipc.h>
#include <nds/interrupts.h>
#include <nds/system.h>
#include "home_supervisor.h"
#include "home_keeper.h"
#include "my_sdmmc.h"
#include "home_close.h"
#include "home_title.h"

static const KprCe7* ce7At;             /* what the card engine lends; its own memory, for as long as the program runs */
#define ce7 (*ce7At)
/* The card in pieces of many sectors goes through its driver, in fast memory and with a transfer channel. (Home's records
 * go through this part's own copy, home_sdmmc_*: that engine has no bounded calls.) */
static bool cardRead(u32 sector, u32 count, void* to);       /* (not every program has that engine, and one's stream may have the channel) */
static void cardStop(void);
#define my_sdio_ReadSectors(sector, count, to)              cardRead(sector, count, to)
#define my_sdmmc_sdcard_writesectors(sector, count, from)   (ce7.sdWrite ? ce7.sdWrite(sector, count, from) : (my_sdmmc_sdcard_writesectors)(sector, count, from))
static void keeperServe(volatile HsvLink* L, bool locked);
static void keeperCard(void);
/* The first processor stood first and has waited for this one, some lines as a rule, never more than 64 (k9_main.c ASK_LINES). It
 * goes on as much sooner: a picture in which only this side's line is still far enough ahead is too near for it. */
#define HTP_ARM9_AHEAD  (8000u + 64u * 2130u)
#include "../../cardenginei/arm7/source/homeGuestService.c"

#define KPR_IE2      (*(vuint32*)0x04000218)
#define KPR_IF2      (*(vuint32*)0x0400021C)
#define KPR_POWER    BIT(6)
#define BOX          ((volatile KprBox*)KPR_BOX)

/* The steps that count cycles (homeTimerPhase.s) in the card engine's fast memory, for as long as its save lock is ours:
 * their descriptors first, then the code. At the start of every pause: a file read since the last one has used the place. */
u32 kprFastMove;
void* kprFastScratch;
static bool fastLent;                   /* it is the program's own memory, whose contents wait in ce7.fastKeep */
static void fastBack(void) {
	if (fastLent) for (u32 i = 0; i < KPR_FAST_BYTES / 4; i++) ce7.fast[i] = ce7.fastKeep[i];
	fastLent = false;
}
static void kprFastMake(void) {
	extern const u32 htpFirst[] __asm__("htpBurst5"), htpEnd[];
	extern void kprCopy32(u32* to, const u32* from, const u32* fromEnd);
	u32* const code = ce7.fast + sizeof(HtpTimed) * 2 / 4;
	if (ce7.fastKeep && !fastLent) {
		for (u32 i = 0; i < KPR_FAST_BYTES / 4; i++) ce7.fastKeep[i] = ce7.fast[i];
		fastLent = true;
	}
	if (ce7.blockHeld) ce7.blockHeld[0] = ce7.blockHeld[1] = -1;
	kprCopy32(code, htpFirst, htpEnd);
	kprFastMove = (u32)code - (u32)htpFirst;
	kprFastScratch = ce7.fast;
}
u16 igmHotkey;
static u16 writes;                      /* > 0: the program wrote to its own card in the last second (cardWatch) */
u16 homeGuestSaveTimer(void) { if (ce7.saveSeen) ce7.saveSeen(); return ce7.saveTimer ? (u16)*ce7.saveTimer : writes; }
extern int writePowerManagement(int reg, int command);
bool homeGuestPowerLater(void) { return ce7.frame && ce7.frame(true); }
void homeGuestPowerOff(void) { writePowerManagement(PM_CONTROL_REG, PM_SYSTEM_PWR); }
/* already on the keeper's own stack (k7_start.s) */
int homeGuestIpcOnStack(bool readBusy, int* saveMutex, u32 seq) { return homeGuestIpcSession(readBusy, saveMutex, seq); }

extern u32 kpr7Game;
extern void kpr7Vector(void);

static void cardStart(void);
static u8 chipLook;                     /* > 0: the power chip is to be asked without its interrupt (chipWatch); so many tries */
/* The power chip's interrupt is switched off as soon as the program has switched it on, before its own handler looks: that one asks for itself what is
 * enabled and pending, and a press that came after our look was the program's. It ended, or stood still in white (a title with its microphone on:
 * 2 presses of 16). The press stands in the flag all the same, and every blank asks for it (homeGuestPowerFrame). */
static void powerOurs(void) {
	if (!(KPR_IE2 & KPR_POWER)) return;
	KPR_IE2 &= ~KPR_POWER;
	if (ce7.fastKeep) chipLook = 3;
}
/* Called by the card engine at each vertical blank, in the program's handler: the program has set its own by then.
 * With a homebrew program once, by the loader, before the program begins (fastKeep). */
bool kpr7Install(const KprCe7* c) {
	vu32* vector = (vu32*)0x0380FFFC;
	if (((volatile HsvLink*)HSV_LINK_BASE)->a7.magic != HSV_LINK_MAGIC) return false;
	ce7At = c;
	const u32 now = *vector;
	if (now != (u32)kpr7Vector) {
		kpr7Game = now;
		*vector = (u32)kpr7Vector;
	}
	powerOurs();                            /* (the program's handler goes on after this and looks once more) */
	REG_IPC_SYNC |= IPC_SYNC_IRQ_ENABLE;    /* the first processor's word that it stands (in a game with a card its engine has this on) */
	REG_IE |= IRQ_IPC_SYNC;
	if (c->fastKeep) {
		cardStart();
		/* A Power tap while it was loading stands in the power chip. Its library would find it there before our first
		 * picture, and end the program: it is taken here, and Home opens as soon as the program can be held. */
		homeGuestPowerFrame(true, !(REG_EXTKEYINPUT & BIT(7)), true);
		chipLook = 3;
	}
	return true;
}

/* ---- a memory card the program has for itself --------------------------------------
 * A DSi-only title's system library drives the card itself. A visit comes between two of its commands, never inside one:
 * not while the controller is at work or has data to hand over, not when its interrupt is about to come, and not while the
 * title is still finding the card (the commands of reading and writing follow that). Its driver leaves the end of its last
 * command standing in the controller, and may not have looked at it yet: such an end stands there again after the visit. */
#define SD16(a)      (*(vu16*)(0x04004800 + (a)))
#define OWN_CARD     (!ce7.saveTimer)
#define NDMA0(i)     (*(vu32*)(0x04004104 + 4 * (i)))   /* the channel the card engine's driver reads with; 6: its control word */
#define CARD_IN_USE  (BIT(12) | BIT(13) | BIT(16) | BIT(17) | BIT(18) | BIT(22) | BIT(23) | BIT(24) | BIT(25))
/* A homebrew program finds the card anew, whenever it likes: it resets the controller, and until its first command (some
 * pictures later) the loader's last one stands there still. So: how the loader left it, and whether the program has moved
 * data since. While it is finding the card, but not for more than a second, there is no visit. */
#define CARD_MOVES   (BIT(12) | BIT(17) | BIT(18) | BIT(24) | BIT(25))
static const u8 startPlace[] = { 0x00, 0x04, 0x06, 0x08, 0x24, 0x28 };     /* the command and what it was about; stop, clock, lines */
#define START_PLACES (sizeof(startPlace) / sizeof(startPlace[0]))
static struct { u16 sd[START_PLACES]; u8 frames; bool found; } start = { .found = true };       /* (a title that is no homebrew) */
static void cardStart(void) {
	start.found = false;
	for (u32 i = 0; i < START_PLACES; i++) start.sd[i] = SD16(startPlace[i]);
}
static bool cardSought(void) {
	if (start.found) return false;
	u32 other = 0;
	for (u32 i = 0; i < START_PLACES; i++) if (SD16(startPlace[i]) != start.sd[i]) other |= BIT(i);
	if (!other) return false;                                   /* it has not touched it yet */
	if (start.frames < 60 && (!(other & 7) || !(BIT(SD16(0x00) & 0x1F) & CARD_MOVES) || (SD16(0x00) & 0x20))) return true;
	start.found = true;
	return false;
}
/* The controller at work (bit 14), or a block of a read that the program has not fetched yet. The status has a bit for such a block, and one for "a block
 * may come" (8, 9); both stand until the driver takes them back. One that moves its data by words goes by the flags of that buffer instead (0x100: full,
 * not empty) and may leave them for ever. Taken for work, they put a tap off for 180 tries, six seconds: nothing happened. A block is fetched within the
 * picture: one that is still said to be there at the fifth try is left over as well. */
static bool cardData(void) {
	const u32 status = SD16(0x1E), words = SD16(0x100);
	if (status & BIT(14)) return true;
	return (words & BIT(1)) ? words & (BIT(8) | BIT(9)) : (status & BIT(8)) && ((volatile HsvLink*)HSV_LINK_BASE)->a7.retries < 4;
}
static bool cardBusy(void) {
	const u32 command = SD16(0x00) & 0x3F;
	if (cardSought()) return true;
	if (cardData() || (*(vu32*)0x04000218 & *(vu32*)0x0400021C & BIT(8)) || command > 25 || !(BIT(command) & CARD_IN_USE)) return true;
	for (u32 n = 0; n < 4; n++) if ((NDMA0(6 + 7 * n) & 0x9F000000) == 0x88000000) return true;     /* a channel waits for the card's data */
	return false;
}
static u32 written;                     /* where the last write went */
/* The command that stands in the controller now is ours: no save of the program's, and it is not looking for the card */
static __attribute__((noinline)) void cardOurs(void) {
	written = SD16(0x04) | (u32)SD16(0x06) << 16;
	if (!start.found) cardStart();
}
static void cardWatch(void) {
	if (cardSought()) start.frames++;
	const u32 command = SD16(0x00) & 0x3F, to = SD16(0x04) | (u32)SD16(0x06) << 16;
	if ((command == 24 || command == 25) && to != written) { written = to; writes = 60; }
	else if (writes) writes--;
}
static const u16 sdPlace[] = { 0x02, 0x04, 0x06, 0x08, 0x0A, 0x26, 0x28, 0x24, 0xD8, 0x104, 0x108, 0x100, 0x20, 0x22 };
#define SD_PLACES (sizeof(sdPlace) / sizeof(sdPlace[0]))
static struct { u16 sd[SD_PLACES], end[2]; u32 dma[7]; } kept;
static void cardKeep(void) {
	for (u32 i = 0; i < SD_PLACES; i++) kept.sd[i] = SD16(sdPlace[i]);
	for (u32 i = 0; i < 2; i++) kept.end[i] = SD16(0x1C + 2 * i);
	for (u32 i = 0; i < 7; i++) kept.dma[i] = NDMA0(i);
	SD16(0x20) = 0;                                             /* (its driver looks at the answers itself) */
	SD16(0x22) = 0;
	SD16(0x1C) = 0;
	SD16(0x1E) = 0;
}
extern int home_sdmmc_ready(void), home_sdmmc_wait(void), home_sdmmc_lost(void);
extern void home_sdmmc_stop(void);
/* A command without looking at how it went: set the length of a block, or read the card's first one and let it go. */
static void cardCommand(bool data) {
	vu16* sd = &SD16(0);
	__asm__ ("" : "+r"(sd));                                     /* one address for all of them: there is little room here */
	sd[0x1C / 2] = 0;
	sd[0x1E / 2] = 0;
	sd[0x04 / 2] = data ? 0 : 512;
	sd[0x06 / 2] = 0;
	if (data) {
		sd[0xD8 / 2] = 0;                                     /* by halfwords */
		sd[0x100 / 2] = 0;
		sd[0x26 / 2] = 512;
		sd[0x0A / 2] = 1;
		sd[0x08 / 2] = 0x100;
	}
	sd[0x00 / 2] = data ? 0x3C12 : 0x0410;
	for (u32 n = 0; n < 200000; n++) {
		const u32 now = sd[0x1E / 2];
		if (now & 0x007F) break;
		if (data && (now & BIT(8))) {
			sd[0x1E / 2] = (u16)~BIT(8);
			for (u32 i = 0; i < 256; i++) (void)sd[0x30 / 2];
		} else if (!(now & BIT(14)) && (sd[0x1C / 2] & (data ? BIT(2) : BIT(0)))) break;
	}
}
static void cardGiveBack(void) {
	const bool ready = home_sdmmc_ready();                      /* (it also sets the card's clock and lines) */
	SD16(0x20) = 0xFFFF;                                        /* nothing of this is for the title's interrupt */
	SD16(0x22) = 0xFFFF;
	if (ready) cardCommand(kept.end[0] & BIT(2));
	for (u32 i = 0; i < 2; i++) SD16(0x1C + 2 * i) = kept.end[i]; /* (a bit written as 1 stays as it is) */
	for (u32 i = 0; i < SD_PLACES; i++) SD16(sdPlace[i]) = sdPlace[i] == 0x100 ? kept.sd[i] & ~BIT(10) : kept.sd[i];
	if (!(kept.dma[6] & BIT(31))) for (u32 i = 0; i < 7; i++) NDMA0(i) = kept.dma[i];
	*(vu32*)0x0400021C = BIT(8);
	cardOurs();
}

/* ---- the program's end ----------------------------------------------------------
 * The console starts again into the front end, as from a DS-mode game (cardenginei/arm7 returnToLoader). way: KPR_WAY_HOME: Home's
 * Switch (request) or its Close; KPR_WAY_TITLE: into the loader, title: the header of what it is to start; else the plain way back. */
__attribute__((noreturn)) static void leave(const HomeSwitchRequest* request, int way, const vu32* title) {
	u32* const area = (u32*)0x02000000;
	bool native = false;
	REG_IME = 0;
	for (u32 i = 0; i < 0x100; i++) area[i] = 0;
	area[0] = BIT(0) | BIT(1) | BIT(2);
	area[1] = 0x54455352;                                       /* 'RSET' */
	if (request) {
		area[0] |= HOME_SWITCH_BOOT_BIT;
		for (u32 i = 0; i < HOME_SWITCH_BYTES / 4; i++) ((u32*)HOME_SWITCH_HANDOFF)[i] = ((const u32*)request)[i];
	} else if (way == KPR_WAY_HOME) homeCloseMarkSet(area);
	else if (way == KPR_WAY_TITLE) native = homeTitleSet(area, title);
	const u32* const settings = *(const u32* const*)0x02FFFDFC;  /* the console's own, for the program that starts next */
	if (settings && (u32)settings != 0x02000400) for (u32 i = 0; i < 0x128 / 4; i++) area[0x100 + i] = settings[i];
	ce7.returnPath(way);
	if (native) {
		homeTitlePath((u16*)0x02000838, title);
		*(vu16*)0x0200080E = swiCRC16(0xFFFF, (void*)0x02000810, 0x3F0);
	}
	ce7.returnId(true);
	for (u32 n = 0; n < 5; n++) {                               /* (the screens settle) */
		while (REG_VCOUNT != 191) {}
		while (REG_VCOUNT == 191) {}
	}
	REG_IF = ~0;
	*(vu32*)0x04000218 = 0;
	*(vu32*)0x0400021C = ~0;
	ce7.restart();
	for (;;) {}
}
bool homeGuestSwitchValid(const HomeSwitchRequest* request) { return homeSwitchValid(request, (const char*)0x02FFFE0C); }
void homeGuestSwitchTake(const HomeSwitchRequest* request) { leave(request, KPR_WAY_HOME, NULL); }

/* ---- what a hold would cut in two ------------------------------------------------
 * A byte on a slow bus, a command to a card, a block for the cipher unit: each ends within the frame, and the pause waits
 * for it. A transfer channel at work is waited for too, but not for ever: a stream (the microphone's, the wireless') never
 * ends, and stands when its source does (streamsStop). */
#define KPR_MIC      (*(vu16*)0x04004600)
#define KPR_DMA(n)   (*(vu32*)(0x040000B8 + 12 * (n)))
#define KPR_NDMA(n)  (*(vu32*)(0x0400411C + 28 * (n)))
#define STREAM_TRIES 60u
static bool programBusy(void) {
	/* Three seconds on end is no byte on a bus: a bit that says so here is not what it is taken for. The first processor stands already when its
	 * commit came late (homeGuestArm7), and nothing else would ever let either of them go on. */
	const u32 tries = ((volatile HsvLink*)HSV_LINK_BASE)->a7.retries;
	if (tries >= 3 * STREAM_TRIES) return false;
	if ((*(vu16*)0x040001C0 & 0x0880) || HGS_I2C_IN_USE || (*(vu8*)0x04000138 & BIT(2)) ||
	    (*(vu16*)0x0400481E & BIT(14)) || (*(vu16*)0x04004A1E & BIT(14)) || (*(vu32*)0x04004400 & BIT(31))) return true;
	if (OWN_CARD && cardBusy()) return true;
	if (tries >= STREAM_TRIES) return false;
	for (u32 n = 0; n < 4; n++) if ((KPR_DMA(n) | KPR_NDMA(n)) & BIT(31)) return true;
	return false;
}
static struct { u16 mic; u32 dma[4], ndma[4]; } stream;
/* The card in pieces of many sectors: with a transfer channel (the engine's driver, or this part's own where there is no
 * engine; cardKeep has the channel's registers then), unless the program's stream has it. */
static bool cardRead(u32 sector, u32 count, void* to) {
	for (u32 tries = 2; tries; tries--) {                       /* one that breaks off is done again */
		const bool channel = !(KPR_NDMA(0) & BIT(31));
		sdmmc_set_ndma_slot(channel ? 0 : 4);
		if (!(channel && ce7.sdRead ? ce7.sdRead : my_sdmmc_sdcard_readsectors)(sector, count, to)) return true;
		cardStop();
	}
	return false;
}
/* So that the next try finds the card listening, and with the slower clock: this part's own driver and the engine's. */
static void cardStop(void) {
	CARD_SLOWER((struct mmcdevice*)ce7.sdDevice);
	home_sdmmc_stop();
}
static void streamsStop(void) {
	stream.mic = KPR_MIC;
	if (stream.mic & BIT(15)) KPR_MIC = stream.mic & ~BIT(15);  /* its channel stays as it is and gets nothing more */
	for (u32 n = 0; n < 4; n++) {                               /* those the display starts go on by themselves: stopped */
		const u32 d = KPR_DMA(n), e = KPR_NDMA(n);
		stream.dma[n] = (d & BIT(31)) && ((d >> 28) & 3) == 1 ? d : 0;
		if (stream.dma[n]) KPR_DMA(n) = d & ~BIT(31);
		stream.ndma[n] = (e & BIT(31)) && ((e >> 24) & 31) == 6 ? e : 0;
		if (stream.ndma[n]) KPR_NDMA(n) = e & ~BIT(31);
	}
}
static void streamsStart(void) {
	for (u32 n = 0; n < 4; n++) {
		if (stream.dma[n]) KPR_DMA(n) = stream.dma[n];
		if (stream.ndma[n]) KPR_NDMA(n) = stream.ndma[n];
	}
	if (stream.mic & BIT(15)) KPR_MIC = stream.mic;
}

/* An interrupt of the power chip that comes while the program itself is on that chip's bus can be answered only later: the chip is asked again in
 * the next picture, up to so many times (chipLook). Homebrew: the chip's cause may stand there with no interrupt to say so, as the program's start
 * clears what is pending: it is asked in the first picture, too, and in the first one after the program has switched that interrupt on. */
static void chipWatch(void) {
	if (!chipLook || HGS_I2C_IN_USE) return;
	const int cause = hgsPmRead(0x10);
	chipLook = cause < 0 ? chipLook - 1 : 0;
	if (cause >= 0) homeGuestPowerInterrupt((unsigned)cause);
}

/* ---- a program started in the console's own menu ----------------------------------
 * The menu has read its header: from here on it loads the program over all of memory, this place too, and jumps into it. Some pictures pass before
 * it gets here. A write of the menu's own to the card may end; then the first processor stops at its next interrupt (kprStarting) and takes the
 * screens to white, the sound goes down with them, and the console restarts into that program. This side stands too: it would wait for ever for the
 * first to take its messages. */
#define START_PICTURES 18u              /* the screens' way to white, and up to two before it begins */
static void startWatch(bool blank) {
	static u8 waited;
	if (!BOX->starts || !homeTitleThere(BOX->starts)) return;
	const u32 command = SD16(0x00) & 0x3F, volume = REG_MASTER_VOLUME & 0x7F;
	if ((command == 24 || command == 25) && cardBusy() && waited < 3) {
		waited += blank;
		return;
	}
	((volatile HsvLink*)HSV_LINK_BASE)->a7.phase = HSV_A7_REQUEST;
	REG_IPC_SYNC = (REG_IPC_SYNC & 0x4F00) | IPC_SYNC_IRQ_REQUEST;
	for (u32 n = 1; n <= START_PICTURES; n++) {
		while (REG_VCOUNT != 191) {}
		while (REG_VCOUNT == 191) {}
		REG_MASTER_VOLUME = n < 16 ? volume * (16 - n) >> 4 : 0;
	}
	leave(NULL, KPR_WAY_TITLE, (const vu32*)BOX->starts);
}

/* Once a frame, before the program's own handler. */
static void frame(void) {
	igmHotkey = *ce7.hotkey;
	if (ce7.fastKeep) {                                         /* its start switched off what kpr7Install had on, and nobody calls that again */
		REG_IPC_SYNC |= IPC_SYNC_IRQ_ENABLE;
		REG_IE |= IRQ_IPC_SYNC;
	}
	if (OWN_CARD) cardWatch();
	homeGuestPowerFrame(true, !(REG_EXTKEYINPUT & BIT(7)), true);
	if (ce7.frame && ce7.frame(false)) cardOurs();              /* (behind the line above: it may keep a tap back, brew7.c) */
	chipWatch();
	/* five seconds with the first processor taking no interrupt: the unmodified console's answer to a tap */
	if (homeGuestCloseDue() && !(homeGuestSaveTimer() & ~HSV_SAVE_LOST) && !*ce7.readOngoing) leave(NULL, KPR_WAY_BACK, NULL);
	const u32 key = igmHotkey, other = ((key >> 10) & 3) | ((key >> 6) & 0xC0);
	homeGuestArm7(!(REG_KEYINPUT & key) && !(REG_EXTKEYINPUT & other) && (*ce7.valueBits & KPR_HOTKEY_ON) && !*ce7.wireless,
		*ce7.readOngoing || programBusy(), ce7.saveMutex);
}

/* irq, irq2: what is enabled and pending. Returns 1 when nothing of it is left for the program. */
u32 kpr7Irq(u32 irq, u32 irq2) {
	powerOurs();
	startWatch(irq & IRQ_VBLANK);
	if (irq & IRQ_VBLANK) {
		frame();                                    /* (a Power tap's flag is read there, too) */
		/* The first processor may have called meanwhile. A library whose program has no handler of its own for this
		 * interrupt clears all that are pending with it: the call would be lost. */
		irq |= REG_IE & REG_IF & IRQ_IPC_SYNC;
	} else if (irq2 & KPR_POWER) {
		if (!HGS_I2C_IN_USE) {
			const int cause = hgsPmRead(0x10);
			if (cause >= 0) {
				KPR_IF2 = KPR_POWER;
				homeGuestPowerInterrupt((unsigned)cause);
				irq2 &= ~KPR_POWER;
			}
		}
	}
	if (irq2 & KPR_POWER) {                         /* the program never sees it: it would end */
		if (KPR_IF2 & KPR_POWER) {                  /* (nobody has asked the chip yet: its bus is in use) */
			KPR_IF2 = KPR_POWER;
			chipLook = 3;
		}
		irq2 &= ~KPR_POWER;
	}
	if ((irq & IRQ_IPC_SYNC) && homeGuestIpc(*ce7.readOngoing || programBusy(), ce7.saveMutex)) {
		REG_IF = IRQ_IPC_SYNC;
		irq &= ~IRQ_IPC_SYNC;
	}
	fastBack();
	return !irq && !irq2;
}

/* The card for the first processor: reads anywhere, writes only into the file that is there for it. */
static u32 cardServe(const volatile KprReq* q) {
	const u32 sector = q->sector, count = q->count, address = q->address;
	if (!count || count > KPR_CARD_MAX || (address & 3) || address < 0x02000000 || address > 0x03000000 - count * 512) return 1;
	if (q->op == KPR_CARD_READ) return !cardRead(sector, count, (void*)address);
	if (q->op != KPR_CARD_WRITE) return 1;
	for (u32 f = 0; f < KPR_FILES; f++) {
		if (f == KPR_F_GUEST) continue;
		const volatile KprExtent* e = &BOX->extent[BOX->file[f].first];
		for (u32 n = BOX->file[f].pieces; n && e < &BOX->extent[KPR_MAX_EXTENTS]; n--, e++) {
			const u32 first = e->sector, have = e->count;
			if (sector >= first && sector - first < have && count <= have - (sector - first)) {
				if (!my_sdmmc_sdcard_writesectors(sector, count, (const u8*)address) && !home_sdmmc_lost()) return 0;
				cardStop();
				(void)home_sdmmc_wait();
				return 1;
			}
		}
	}
	return 1;
}

/* A card request of the first processor's, also while Home is served (serve): the program's memory is still moving then. */
static void keeperCard(void) {
	const u32 seq = BOX->req.seq;
	if (seq == BOX->ans.done || BOX->req.op > KPR_CARD_WRITE) return;       /* (another kind that has just come in is keeperServe's) */
	BOX->ans.status = cardServe(&BOX->req);
	BOX->ans.done = seq;
}

/* Home itself, until its supervisor says that the visit is over. A program may have a screen's light switched off (a Game Boy
 * emulator the lower one's), or the sound amplifier: Home uses both screens and has its sound. (The bus is free: programBusy.) */
#define PM_HOME_NEEDS 0x0D
static void homeServe(bool locked, vu32* power7) {
	const int power = writePowerManagement(PM_CONTROL_REG | 0x80, 0);
	const bool off = (power & PM_HOME_NEEDS) != PM_HOME_NEEDS;
	if (off) writePowerManagement(PM_CONTROL_REG, power | PM_HOME_NEEDS);
	serve((volatile HsvLink*)KPR_VISIT_LINK, locked);
	const u32 next = ((volatile HsvLink*)KPR_VISIT_LINK)->a9.pad[2];
	if (next) *power7 = next;                   /* what another tap on POWER means (sv_main.c, HSV_KEPT) */
	if (off) writePowerManagement(PM_CONTROL_REG, power);
}

/* The visit on this side: the program stands (pauseGameArm7), the first processor moves its memory. */
static void keeperServe(volatile HsvLink* L, bool locked) {
	volatile HsvA7Private* P = &L->a7p;
	if (!P->soundFrozen) {
		P->soundcnt = HGS_HOLD_REG;
		HGS_HOLD_REG = HGS_HOLD_OFF(P->soundcnt);
		P->soundFrozen = 1;
	}
	const int oldIME = enterCriticalSection();
	u32 samples = 0;
	L->a7.loops = 0;
	streamsStop();
	cardKeep();
	handleSD = *(const struct mmcdevice*)ce7.sdDevice;
	BOX->ans.done = BOX->req.seq;               /* nothing from before this visit */
	L->a7.phase = HSV_A7_SERVING;
	P->powerPending = 0;
	P->powerCooldown = 12;
	for (;;) {
		if (L->a9.phase != HSV_A9_IN_SESSION) break;
		const u32 seq = BOX->req.seq;
		if (seq != BOX->ans.done && BOX->req.op == KPR_HOME) {
			BOX->ans.done = seq;
			BOX->ans.home = seq;
			homeServe(locked, (vu32*)&P->powerArmed);
			BOX->ans.over = seq;
		} else if (seq != BOX->ans.done && BOX->req.op == KPR_LEAVE) {
			leave(NULL, KPR_WAY_BACK, NULL);
		} else {
			keeperCard();
		}
		L->a7.loops = L->a7.loops + 1;
		htpTrack();
	}
	cardGiveBack();
	streamsStart();
	if (htpRec()->mode == HSV_TP_MODE_EXACT) {
		htpResume(P);
		waitGoWithKeys(L, &samples);
	} else {
		waitGoWithKeys(L, &samples);
		/* the display line it stood at, for the first time since (the first processor does the same: k9_main.c onLine) */
		if (P->sendLine < 192) while (REG_VCOUNT >= 192) {}
		while (REG_VCOUNT < P->sendLine) {}
		timers7Restore(P, true);
	}
	L->a7.phase = HSV_A7_LEFT;
	*(vu16*)&P->pending = 0;
	leaveCriticalSection(oldIME);
}
