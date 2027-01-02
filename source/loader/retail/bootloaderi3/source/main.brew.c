/*
 * The boot code for homebrew: it starts a program as the menu's own boot helper does
 * (menu/universal/bootloader_menu/source/boot.c: header, both programs, memory map, arguments), and
 * puts Home's resident part (common/include/home_keeper.h, home_brew.h) at the end of memory first,
 * so that the program can be held. A program in which the known places are not all found (hbPatch.h)
 * starts all the same, without it. No program is named.
 */
#include <nds/ndstypes.h>
#include <nds/bios.h>
#include <nds/arm7/audio.h>
#include <nds/arm7/i2c.h>
#include <nds/dma.h>
#include <nds/interrupts.h>
#include <nds/ipc.h>
#include <nds/memory.h>
#include <nds/system.h>
#include <nds/timers.h>
#include "common.h"
#include "dmaTwl.h"
#include "home_brew.h"
#include "home_brewsave.h"
#include "hbPatch.h"
#include "cardDriver.h"
#include "touchDs.h"
#include "ramDisk.h"
#include "locations.h"
#include "my_fat.h"
#include "my_sdmmc.h"
#include "nds_header.h"
#include "tonccpy.h"
#include "../../waitscene/waitscene.h"

extern u32 storedFileCluster, romSize, brewHotkey, brewFrontId[2], brewArgBytes;
extern u8 consoleModel;
extern u32 brewDisk[4], brewSaveFile[4];
extern char brewArgs[512], brewWayBack[BREW_WAY_BYTES], brewDiskKind[4];
extern void arm7code(u32* addr);
extern void readFirmware(u32 address, void* destination, u32 size);
extern void homeGuestCaptureLauncher(void), homeKeeperReserve(const tNDSHeader* ndsHeader), homeKeeperInstall(bool ownCard);
extern bool homeKeeperReserved;
extern const u8 brewImage[], brewImageEnd[];
extern struct mmcdevice handleSD;

/* what homeGuestInstall.c and the first processor's half (main.arm9.c) look at */
bool homeResidentReserved = false, isDSiWare = false, scfgSdmmcEnabled = false, volumeFix = false;
u32 iUncompressedSize = 0, waitStands = 0;
bool scfgBios9i(void) { extern u16 a9ScfgRom; return REG_SCFG_EXT == 0 ? (u8)a9ScfgRom == 1 : !(REG_SCFG_ROM & BIT(1)); }
u32 scfgRom7(void) { return REG_SCFG_ROM; }

#define KEEPER7 ((volatile KprHeader*)KPR_A7_BASE)
#define KEEPER9 ((volatile KprHeader*)KPR_A9_BASE)
#define BREW    ((volatile BrewHeader*)BREW_BASE)
#define TWLHEAD ((volatile u32*)0x02FFE000)
#define REG_GPIO_WIFI (*(vu16*)0x04004C04)
#define ARGV    ((volatile u32*)0x02FFFE70)     /* libnds' __system_argv, calico's EnvNdsArgvHeader */

static void state9(int s) { arm9_stateFlag = s; while (arm9_stateFlag != ARM9_READY); }
/* The scene that the first program started (waitscene.h) to its end: the screens and the first processor's fast memory are
 * then as without it. It leaps so many pictures after sceneLeap; if its icon was not whole in time it goes white without a
 * leap and does not say so, hence the limit, counted from there. */
static void sceneLeap(int pictures) {
	TIMER_CR(1) = TIMER_ENABLE | TIMER_CASCADE;
	TIMER_CR(0) = TIMER_ENABLE | TIMER_DIV_1024;
	waitLeft(pictures, 0);
}
static void sceneOver(int pictures) {
	while (arm9_scene && (TIMER_DATA(0) | (u32)TIMER_DATA(1) << 16) < (u32)(pictures + 4) * 547);
	TIMER_CR(0) = TIMER_CR(1) = 0;
}
__attribute__((noreturn)) static void stop(void) { arm9_stateFlag = ARM9_DISPERR; for (;;); }

/* All the new memory to this processor, at the usual places (bootloaderi, initMBK). */
static void mapAll(void) {
	REG_MBK9 = 0x3000000F;
	*(vu32*)REG_MBK1 = 0x8185898D;
	*(vu32*)REG_MBK2 = 0x9195999D;
	*(vu32*)REG_MBK3 = 0x8185898D;
	*(vu32*)REG_MBK4 = 0x9195999D;
	*(vu32*)REG_MBK5 = 0x8185898D;
	REG_MBK6 = 0x080037C0;
	REG_MBK7 = 0x07C03740;
	REG_MBK8 = 0x07403700;
}
/* The program's own map, from its header. */
static void mapProgram(void) {
	*(vu32*)REG_MBK1 = TWLHEAD[0x180/4];
	*(vu32*)REG_MBK2 = TWLHEAD[0x184/4];
	*(vu32*)REG_MBK3 = TWLHEAD[0x188/4];
	*(vu32*)REG_MBK4 = TWLHEAD[0x18C/4];
	*(vu32*)REG_MBK5 = TWLHEAD[0x190/4];
	REG_MBK6 = TWLHEAD[0x1A0/4];
	REG_MBK7 = TWLHEAD[0x1A4/4];
	REG_MBK8 = TWLHEAD[0x1A8/4];
	REG_MBK9 = TWLHEAD[0x1AC/4];
}

/* What a DS program finds on this console, the same as with the older homebrew loader (hb/bootloader): the DS's BIOS, the
 * touch screen and sound of the DS, and its few shared words where a DS has them. All of the memory stays open. */
static void dsStart(bool held) {
	if ((REG_SNDEXTCNT & SNDEXTCNT_ENABLE) && (REG_SNDEXTCNT & BIT(13))) *(vu16*)0x04004700 &= ~BIT(13);     /* 32 kHz */
	touchDsMode();
	REG_SCFG_ROM = 0x703;
	REG_GPIO_WIFI |= BIT(8);
	if (!held) {                                    /* the Power button by itself; the resident part takes it otherwise */
		i2cWriteRegister(0x4A, 0x12, 0x00);
		i2cWriteRegister(0x4A, 0x70, 0x01);
	}
}

static void clear(u32 from, u32 to) { dma_twlFill32(0, 0, (u32*)from, to - from); }
/* As the boot helper leaves it: everything empty but the first 16 KB (the console's settings among them) and the last 48
 * KB (the way back to the menu that the program itself knows, and the shared words). */
static void resetMemory(void) {
	REG_IME = 0;
	for (int i = 0; i < 16; i++) {
		SCHANNEL_CR(i) = 0;
		SCHANNEL_TIMER(i) = 0;
		SCHANNEL_SOURCE(i) = 0;
		SCHANNEL_LENGTH(i) = 0;
	}
	REG_SOUNDCNT = 0;
	REG_SNDCAP0CNT = 0;
	REG_SNDCAP1CNT = 0;
	REG_SNDCAP0DAD = 0;
	REG_SNDCAP0LEN = 0;
	REG_SNDCAP1DAD = 0;
	REG_SNDCAP1LEN = 0;
	for (int i = 0; i < 4; i++) {
		DMA_CR(i) = 0;
		DMA_SRC(i) = 0;
		DMA_DEST(i) = 0;
		TIMER_CR(i) = 0;
		TIMER_DATA(i) = 0;
		for (int reg = 0; reg < 0x1C; reg += 4) *(vu32*)(0x04004104 + i * 0x1C + reg) = 0;
	}
	REG_RCNT = 0;
	REG_IPC_SYNC = 0;
	REG_IPC_FIFO_CR = IPC_FIFO_ENABLE | IPC_FIFO_SEND_CLEAR;
	REG_IPC_FIFO_CR = 0;
	clear(0x036F0000, 0x03810000);
	clear(0x02004000, 0x023BF000);                  /* (there is the first processor's half; the resident part's start clears it) */
	clear(0x023C0000, 0x02FF4000);
	*(vu32*)0x02FFFD9C = 0;                         /* an exception handler */
	REG_IE = 0;
	REG_IF = ~0;
	REG_AUXIE = 0;
	REG_AUXIF = ~0;
	*(vu32*)0x0380FFFC = 0;
	*(vu32*)0x0380FFF8 = 0;
	REG_POWERCNT = 1;
	/* the console's settings of the DS kind, the newer of the two copies */
	u32 at = 0;
	u8 count[2];
	readFirmware(0x20, &at, 2);
	at *= 8;
	readFirmware(at + 0x070, &count[0], 1);
	readFirmware(at + 0x170, &count[1], 1);
	readFirmware((count[0] & 0x7F) == ((count[1] + 1) & 0x7F) ? at : at + 0x100, (void*)0x02FFFC80, 0x70);
	extern u8 language;
	if (language <= 7) *(vu8*)0x02FFFCE4 = language;
	((vu32*)0x040044F0)[2] = 0x202DDD1D;
	((vu32*)0x040044F0)[3] = 0xE1A00005;
	while (*(vu32*)0x04004400 & 0x02000000);
}

typedef struct Part { u32 from, to, bytes; } Part;
static Part part(u32 at) { return (Part){ TWLHEAD[at/4], TWLHEAD[at/4 + 2], TWLHEAD[at/4 + 3] }; }
static bool clearOf(const Part* p) { return !p->bytes || p->to >= KPR_ARENA_END || p->to + p->bytes <= BREW_BASE; }

/* The part of ours that stays, before the resident one; and what both need of each other. */
static void brewInstall(void) {
	vu32* const to = (vu32*)BREW_BASE;
	const u32* const from = (const u32*)brewImage;
	const u32 words = (u32)(brewImageEnd - brewImage) / 4;
	for (u32 i = 0; i < words; i++) to[i] = from[i];
	for (u32 i = words; i < (BREW->bssEnd - BREW_BASE) / 4; i++) to[i] = 0;
	const u8 chip = i2cReadRegister(0x4A, 0);
	BREW->bricked = chip == 0 || chip == 0xFF;
	BREW->install9 = KEEPER9->install;
	BREW->handler9 = KEEPER9->handler;
	BREW->taken9 = KEEPER9->taken;
	KEEPER9->other = BREW->other9;
	KEEPER9->below = BREW_BASE;
	BREW->stack9 = KEEPER9->bssEnd;
	BREW->hotkey = brewHotkey;
	BREW->frontId[0] = brewFrontId[0];
	BREW->frontId[1] = brewFrontId[1];
	for (u32 i = 0; i < BREW_WAY_BYTES; i++) ((vu8*)BREW->way)[i] = brewWayBack[i];
	tonccpy((void*)BREW->device, &handleSD, sizeof(struct mmcdevice));
}

/* What the emulator does with its save memory goes through the part that stays, which then knows it (home_brewsave.h). */
static bool saveWatch(const HbImage* arm9) {
	BrewSave save;
	uint32_t was[4];
	if (!hbSave(arm9, BREW->around9, &save, was)) return false;
	for (u32 n = 0; n < 4; n++) {
		vu32* const piece = (vu32*)BREW->around9 + n * BSV_AROUND;
		if (!save.hook[n]) continue;
		piece[BSV_AROUND_WAS] = was[n];
		piece[BSV_AROUND_GO] = save.hook[n] + 4;
	}
	save.bytes = brewSaveFile[1];
	save.first = brewSaveFile[2];
	save.keep = ramDiskKeep;
	/* while the game runs it goes to the card by itself: the program puts its interrupts' handler into a word of the part that stays (brew.s brewTick9).
	 * A program with a vector table of its own never writes one: it is called through brewBack9. */
	u32 words = 0;
	for (u32 i = 0; i < arm9->bytes / 4; i++) if (arm9->at[i] == KEEPER9->handler) { arm9->at[i] = BREW->tick9; words++; }
	BREW->ticks = words || BREW->table9;
	save.copy = BREW->ticks ? ramDiskCopy : 0;
	*(volatile BrewSave*)BREW->save = save;
	return true;
}
/* A game with a save, but nothing of its progress will be kept: the player knows it before the game starts. */
static void sayUnsaved(int leap) {
	if (KEEPER9->magic != KPR_MAGIC9) return;
	if (BREW->magic != BREW_MAGIC) brewInstall();
	sceneOver(leap);
	state9(ARM9_SCRNCLR);
	state9(ARM9_SAY);
}

/* A program of the oldest library was made before this console: nothing of it changes the map of the new memory, where the WRAM-A
 * before the second processor's old 32 KB is empty and nobody's (mapAll; Home's music takes WRAM-B and -C). */
#define QUICK7 ((vu32*)0x037C0000)
extern const u32 brewQuick7[], brewQuick7To[], brewQuick7End[];
static void quick7(void) {
	for (u32 i = 0; brewQuick7 + i < brewQuick7End; i++) QUICK7[i] = brewQuick7[i];
	const u32 to = brewQuick7To - brewQuick7;
	QUICK7[to] = KEEPER7->handler;
	QUICK7[to + 1] = *(vu32*)0x0380FFFC;            /* (kpr7Install has just put it there) */
	*(vu32*)0x0380FFFC = (u32)QUICK7;
}

int arm7_main(void) {
	homeGuestCaptureLauncher();                     /* before the memory is cleared */
	mapAll();
	while (arm9_stateFlag < ARM9_START);
	resetMemory();
	if (!FAT_InitFiles(true, false)) stop();

	aFile file;
	getFileFromCluster(&file, storedFileCluster, false);
	fileRead((char*)TWLHEAD, &file, 0, 0x1000);
	const Part arm9 = part(0x20), arm7 = part(0x30);
	const u32 entry9 = TWLHEAD[0x24/4], entry7 = TWLHEAD[0x34/4];
	const bool twl = *(vu8*)0x02FFE012 & BIT(1);
	const Part none = { 0, 0, 0 }, arm9i = twl ? part(0x1C0) : none, arm7i = twl ? part(0x1D0) : none;
	if (!arm9.bytes || !arm7.bytes) stop();

	/* Home first: getting it ready uses memory that is the program's after that */
	arm9_supportsDSiMode = dsiModeConfirmed = twl;
	if (clearOf(&arm9) && clearOf(&arm7) && clearOf(&arm9i) && clearOf(&arm7i)) homeKeeperReserve((const tNDSHeader*)TWLHEAD);
	bool unsaved = brewSaveFile[1];                 /* (0 after the next line if the hold can not write there) */
	homeKeeperInstall(false);
	bool oldest = false;
	u32 area = 0;                                   /* (hbPatch.h area9) */
	bool held = homeKeeperReserved && ((volatile HsvLink*)KPR_LINK)->a7.magic == HSV_LINK_MAGIC;

	const int leap = waitBrew(arm9.bytes + arm7.bytes + arm9i.bytes + arm7i.bytes);
	sceneLeap(leap);

	/* its own memory map before it is read: a part of it may lie in the shared memory, where the map says */
	if (twl) {
		mapProgram();
		state9(ARM9_INITMBK);
	}
	fileRead((char*)arm9.to, &file, arm9.from, arm9.bytes);
	fileRead((char*)arm7.to, &file, arm7.from, arm7.bytes);
	if (arm9i.bytes) fileRead((char*)arm9i.to, &file, arm9i.from, arm9i.bytes);
	if (arm7i.bytes) fileRead((char*)arm7i.to, &file, arm7i.from, arm7i.bytes);
	for (u32 i = 0; i < 0x170/4; i++) ((vu32*)0x02FFFE00)[i] = TWLHEAD[i];

	if (held) {
		brewInstall();
		const HbImage m9 = { (uint32_t*)arm9.to, arm9.to, arm9.bytes & ~3 }, m7 = { (uint32_t*)arm7.to, arm7.to, arm7.bytes & ~3 };
		const HbPlaces to = { KEEPER9->handler, KEEPER7->handler, BREW->end9, BREW->vector9, BREW_BASE, BREW->rights9, BREW->side9, (uint32_t*)BREW->side9, twl, BREW->wait9 };
		_Static_assert(BREW_BASE < KPR_BASE && KPR_ARENA_END <= (BREW_BASE & 0xFFFE0000) + 0x20000, "hbPatch.c, ownMap: the region for what is ours");
		HbFound found;
		hbPatch(&m9, &m7, &to, &found);
		held = HB_HELD(&found);
		if (held && !found.vector9) area = found.area9;
		oldest = !twl && found.small9;
		if (found.vector9) KEEPER9->vector = twl ? 0x02FFFD9C : 0x027FFD9C;     /* (it uses the console's vectors) */
		else KEEPER9->vector = found.fault9;
		if (held && arm7i.bytes) hbPower(&(const HbImage){ (uint32_t*)arm7i.to, arm7i.to, arm7i.bytes & ~3 }, &found);
		BREW->table9 = found.irq9;
		if (held) BREW->pause = hbPause(&m9);
		if (!held) {                            /* as it is in its file, and nobody at the end of memory */
			fileRead((char*)arm9.to, &file, arm9.from, arm9.bytes);
			fileRead((char*)arm7.to, &file, arm7.from, arm7.bytes);
		}
	}
	if (!held) {
		if (unsaved) sayUnsaved(leap);
		unsaved = false;
		clear(BREW_BASE, KPR_ARENA_END);
		/* a program of 4 MB still needs to find them behind themselves; the few instructions that takes lie where it never looks */
		const HbImage m9 = { (uint32_t*)arm9.to, arm9.to, arm9.bytes & ~3 }, m7 = { (uint32_t*)arm7.to, arm7.to, arm7.bytes & ~3 };
		const HbPlaces to = { .end = BREW_BASE, .side9 = BREW_BASE, .side = (uint32_t*)BREW_BASE };
		HbFound found = { 0 };
		if (!twl) hbMemory(&m9, &m7, &to, &found);
	}
	if (!twl) {
		const u32 disk = brewDisk[0] ? ramDiskMake(brewDisk, brewDiskKind, brewDisk + 2, brewSaveFile) : 0;
		if (disk && held && brewSaveFile[1] && saveWatch(&(const HbImage){ (uint32_t*)arm9.to, arm9.to, arm9.bytes & ~3 })) unsaved = false;
		volatile BrewFiled* const filed = area && !disk ? (volatile BrewFiled*)BREW->filed : 0;
		if (filed) {
			filed->start = 0x02000000 | (area & 0x00FFFFFF);
			filed->end = BREW_BASE;
		}
		if (cardDriver(&(const HbImage){ (uint32_t*)arm9.to, arm9.to, arm9.bytes & ~3 }, disk, filed) && filed) KEEPER9->filed = filed->page9;
	}

	/* its arguments: behind its first program, or behind the DSi half of it */
	if (brewArgBytes) {
		u32 at = (arm9.to + arm9.bytes + 3) & ~3;
		if (arm9i.bytes && arm9i.to + arm9i.bytes > at) at = (arm9i.to + arm9i.bytes + 3) & ~3;
		if (arm9.bytes > 0x3F4000) at = 0x02FFD000 - ((brewArgBytes + 3) & ~3);
		for (u32 i = 0; i < brewArgBytes; i++) ((vu8*)at)[i] = brewArgs[i];
		for (u32 i = 0; i < 8; i++) ARGV[i] = 0;
		ARGV[0] = 0x5F617267;                   /* "_arg" */
		ARGV[1] = at;
		ARGV[2] = brewArgBytes;
	}

	if (unsaved) sayUnsaved(leap);
	sceneOver(leap);                                /* before anything of the program's own is switched on */
	state9(ARM9_SCRNCLR);                           /* no video memory shown, no layer on: a program finds what it never sets as after the console's start */

	if (twl) {
		state9(ARM9_SETSCFG);
	} else {
		dsStart(held);
		state9(ARM9_SETSCFG);
		/* the words at the end of a DS's memory: the settings, the header, the arguments; empty beside them, as the old
		 * loader leaves them (some programs take a word there for zero at their start) */
		for (u32 i = 0; i < 0x400; i += 4) {
			const bool its = (i >= 0x80 && i < 0xF0) || (i >= 0x200 && i < 0x380) || (i >= 0x3C0 && i < 0x3F0);
			*(vu32*)(0x027FFC00 + i) = *(vu32*)(0x023FFC00 + i) = its ? *(vu32*)(0x02FFFC00 + i) : 0;
		}
	}
	if (held) {                                     /* (it can not say no: the link page was looked at above) */
		BREW->entry9 = entry9;
		((bool (*)(const KprCe7*))KEEPER7->install)((const KprCe7*)BREW->hand);
		if (oldest) quick7();
	}

	/* nothing of ours goes on: the card's data mover and the cipher unit (the resident part's look at Home's files) */
	for (u32 r = 0x04004104; r < 0x04004174; r += 4) *(vu32*)r = 0;
	*(vu32*)0x04004400 = 0;

	/* the card's controller as the boot helper leaves it: a program's own driver starts from there */
	*(vu32*)0x0400481C = 0;
	*(vu32*)0x04004820 = 0x8B7F0305;

	arm9executeAddress = (u32*)(held ? BREW->start9 : entry9);
	arm9_stateFlag = ARM9_BOOTBIN;
	while (REG_VCOUNT != 191);
	while (REG_VCOUNT == 191);
	arm7code((u32*)entry7);
	return 0;
}
