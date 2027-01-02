/* What a card engine does for the resident part (KprCe7, home_keeper.h), for a homebrew program: the way back to the menu,
 * and a few words. The program has the memory card for itself; the resident part uses its own driver. */
#include <stddef.h>
#include <nds/ndstypes.h>
#include <nds/bios.h>
#include <nds/arm7/i2c.h>
#include <nds/system.h>
#include "home_brew.h"
#include "home_brewsave.h"
#include "home_close.h"
#include "my_sdmmc.h"

extern u16 brewHotkey;
extern u32 brewFrontId[2], brewBricked;
struct mmcdevice brewDevice;
char brewWay[BREW_WAY_BYTES];
extern volatile BrewJob brewJob;        /* self9.c */
extern volatile BrewDone brewDone;
extern BrewSave brewSave;

/* The console's restart into a file, by the boot program (Unlaunch); the same three steps as cardenginei/arm7. */
static void switchOff(void);
static void wayBack(int way) {
	if (brewDone.off) switchOff();                  /* (the visit has written what was new: other9.c) */
	const u8* name = (const u8*)brewWay;
	u32 colours = 0x7FFF7FFF, i;
	const u32* words = (const u32*)(brewWay + HOME_RESTART_OFFSET);
	if (!name[0]) return;
	if (words[0]) {
		name += HOME_CLOSE_MENU_OFFSET;
		if (way != KPR_WAY_HOME) {
			u32* mark = (u32*)(0x02000000 + HOME_CLOSE_OFFSET);
			mark[0] = words[0];
			mark[1] = words[1];
			mark[2] = words[3];
			if (words[3]) colours = words[3] & 0x7FFF7FFF;
		}
	}
	static const char id[12] = "AutoLoadInfo";
	for (i = 0; i < 12; i++) ((vu8*)0x02000800)[i] = id[i];
	*(vu16*)0x0200080C = 0x3F0;                     /* so much the sum is over */
	*(vu16*)0x0200080E = 0;
	*(vu32*)0x02000810 = BIT(0) | BIT(1);           /* the name below, with these colours */
	*(vu32*)0x02000814 = colours;
	for (i = 0; i < 0x20 + 0x208 + 0x1C0; i += 4) *(vu32*)(0x02000818 + i) = 0;
	for (i = 0; name[i]; i++) ((vu16*)0x02000838)[i] = name[i];
	*(vu16*)0x0200080E = swiCRC16(0xFFFF, (void*)0x02000810, 0x3F0);
}
static void wayId(bool front) {
	if (!brewFrontId[0] && !brewFrontId[1]) return;
	*(vu32*)0x02000300 = 0x434E4C54;                /* 'TLNC' */
	*(vu16*)0x02000304 = 0x1801;
	*(vu32*)0x02000308 = 0;
	*(vu32*)0x0200030C = 0;
	*(vu32*)0x02000310 = brewFrontId[0];
	*(vu32*)0x02000314 = brewFrontId[1];
	*(vu32*)0x02000318 = brewFrontId[1] == 0x00030000 ? 0x13 : 0x17;
	*(vu32*)0x0200031C = 0;
	*(vu16*)0x02000306 = swiCRC16(0xFFFF, (void*)0x02000308, 0x18);
}
static void restart(void) {
	*(vu32*)0x04000208 = 0;                         /* IME, IE, DISPSTAT, sound: what stays on goes on through the restart */
	*(vu32*)0x04000210 = 0;
	*(vu16*)0x04000004 = 0;
	*(vu16*)0x04000500 = 0;
	*(vu16*)0x04000508 = 0;
	for (int i = 0; i < 16; i++) *(vu32*)(0x04000400 + i * 16) = 0;
	for (int i = 0; i < 4; i++) {
		*(vu32*)(0x040000B8 + i * 12) = 0;
		*(vu32*)(0x0400411C + i * 28) = 0;
	}
	if (brewBricked) {
		extern int writePowerManagement(int reg, int command);
		writePowerManagement(0x10, writePowerManagement(0x90, 0) | BIT(0));
		return;
	}
	i2cWriteRegister(0x4A, 0x12, i2cReadRegister(0x4A, 0x12) | 1);
	i2cWriteRegister(0x4A, 0x70, 0x01);
	i2cWriteRegister(0x4A, 0x11, 0x01);
}

/* ---- the save's way to the card while the game runs (self9.c) ----------------------
 * Called at each vertical blank, before the program's own handler. Never waits for the card: a command of one or two sectors goes out and is fed,
 * and whether it is over, and the card ready for more, is looked at in the next picture. An emulator with a save has its game as a disk in memory,
 * and nobody else in it uses the card. What is written lies in the two files of the save, nowhere else. */
#define SECTORS   2u                            /* at a time */
#define PATIENCE  600u                          /* pictures without anything done: the card does not answer */
#define FEED      400u                          /* looks for room in the controller, about a third of a millisecond; the rest then comes a picture later */
#define SD_BAD    0x807F                        /* its status: an answer that did not come, or was wrong */
#define SD_LOST   0xC4388000u                   /* the card's own word that it could not keep something: said once, in whichever answer comes next */
#define SD_BUSY   TMIO_STAT1_CMD_BUSY
static struct { u32 seq, at, late, said; u8 out, fed, tap; } work;   /* said: all its answers since the last command with data */
static u32 answer(void) { return sdmmc_read16(REG_SDRESP0) | (u32)sdmmc_read16(REG_SDRESP1) << 16; }
static void command(u32 what, u32 about) {
	sdmmc_write16(REG_SDSTATUS0, 0);
	sdmmc_write16(REG_SDSTATUS1, 0);
	sdmmc_write16(REG_SDCMDARG0, about);
	sdmmc_write16(REG_SDCMDARG1, about >> 16);
	sdmmc_write16(REG_SDCMD, what);
}
/* Its status, by a command without data: some millionths of a second. False: it is still writing, or does not answer. By the address the loader gave it, on
 * purpose: a card put in meanwhile has none or another one and gets nothing. (Should a program ever have given ours a new one, this stays silent, too, and
 * the save waits for the next visit, which asks without an address.) */
static bool cardReady(void) {
	if (sdmmc_read16(REG_SDSTATUS1) & SD_BUSY) return false;
	sdmmc_mask16(REG_SDPORTSEL, 3, brewDevice.devicenumber);
	setckl(brewDevice.clk);
	sdmmc_mask16(REG_SDOPT, brewDevice.SDOPT ? 0x8000 : 0, brewDevice.SDOPT ? 0 : 0x8000);
	command(0x040D, brewDevice.initarg << 16);
	for (u32 n = 0; n < FEED; n++) {
		if (sdmmc_read16(REG_SDSTATUS1) & SD_BAD) return false;
		if (!(sdmmc_read16(REG_SDSTATUS1) & SD_BUSY) && (sdmmc_read16(REG_SDSTATUS0) & TMIO_STAT0_CMDRESPEND)) {
			work.said |= answer();
			return (answer() & 0x1F00) == 0x0900;
		}
	}
	return false;
}
/* Where row `at` of the file lies, and how many of `count` lie there in a row; 0: not in the file */
static u32 place(u32 f, u32 at, u32* count) {
	const volatile KprBox* const box = (const volatile KprBox*)KPR_BOX;
	if (f != KPR_F_SAVE && f != KPR_F_BESIDE) return 0;
	const volatile KprExtent* e = &box->extent[box->file[f].first];
	for (u32 n = box->file[f].pieces; n; n--, e++) {
		if (at < e->count) {
			if (*count > e->count - at) *count = e->count - at;
			return e->sector + at;
		}
		at -= e->count;
	}
	return 0;
}
static void feed(bool read) {
	u32* p = (u32*)(brewJob.address + (work.at + work.fed) * 512);
	for (; work.fed < work.out; work.fed++) {
		const u16 is = read ? 0x100 : 0;        /* reading: the controller has a sector; writing: it has room for one (0x200 is off) */
		for (u32 n = 0; (sdmmc_read16(REG_SDDATACTL32) & (read ? 0x100 : 0x200)) != is; n++)
			if (n == FEED || (sdmmc_read16(REG_SDSTATUS1) & SD_BAD)) return;
		for (u32 i = 0; i < 128; i++) if (read) *p++ = sdmmc_read32(REG_SDFIFO32); else sdmmc_write32(REG_SDFIFO32, *p++);
	}
}
static void through(u32 status) {
	if (status) command(0x050C, 0);                 /* it must listen again */
	brewDone.status = status;
	brewDone.seq = work.seq;
}
/* True: the controller had a command of ours (k7_main.c: that is not the program's) */
static bool saveFrame(void) {
	const u32 seq = brewJob.seq;
	if (seq == brewDone.seq) return false;
	if (seq != work.seq) {
		work.seq = seq;
		work.at = work.late = work.out = 0;
	}
	const bool read = brewJob.op == KPR_CARD_READ;
	if (!brewJob.op) through(0);
	else if (work.out) {
		if (work.fed < work.out) feed(read);
		const u16 is = sdmmc_read16(REG_SDSTATUS1);
		if ((is & SD_BAD) || ++work.late > PATIENCE) through(1);
		else if (work.fed == work.out && !(is & SD_BUSY) && (sdmmc_read16(REG_SDSTATUS0) & TMIO_STAT0_DATAEND)) {
			work.said |= answer();                  /* (to the stop the controller has sent: home_sdmmc_lost) */
			work.at += work.out;
			work.out = work.late = 0;
			sdmmc_write16(REG_SDSTATUS0, 0);        /* (what stands there would hold a visit up: k7_main.c cardBusy) */
			sdmmc_write16(REG_SDSTATUS1, 0);
		}
		if (work.out) return true;
	}
	if (seq == brewDone.seq || ((volatile HsvLink*)KPR_LINK)->a7.phase == HSV_A7_REQUEST) return true;     /* (Home comes: nothing more is begun) */
	if (!cardReady()) {
		if (++work.late > PATIENCE) through(1);
		return true;
	}
	if (work.at && !read && (work.said & SD_LOST)) { through(1); return true; }
	u32 count = brewJob.count - work.at;
	if (!count) { through(0); return true; }
	if (count > SECTORS) count = SECTORS;
	const u32 sector = place(brewJob.file, brewJob.at + work.at, &count);
	if (!sector) { through(1); return true; }
	work.out = count;
	work.fed = 0;
	work.said = 0;
	sdmmc_write16(REG_SDIRMASK0, 0);
	sdmmc_write16(REG_SDIRMASK1, 0);
	sdmmc_write16(REG_SDDATACTL, 2);                /* by words */
	sdmmc_mask16(REG_SDDATACTL32, 0x1800, 0x402);
	sdmmc_write16(REG_SDSTOP, 0x100);
	sdmmc_write16(REG_SDBLKCOUNT32, count);
	sdmmc_write16(REG_SDBLKLEN32, 512);
	sdmmc_write16(REG_SDBLKLEN, 512);
	sdmmc_write16(REG_SDBLKCOUNT, count);
	command(read ? 0x3C12 : 0x2C19, brewDevice.isSDHC ? sector : sector << 9);
	feed(read);
	return true;
}
/* POWER held. An emulator whose game has a save: Home's own way to the first processor, which writes what is new, as in any visit, and then ends it
 * (other9.c). If it does not come, or the card does not end, the console goes off all the same. */
#define OFF_FRAMES 180u
static void switchOff(void) {
	extern int writePowerManagement(int reg, int command);
	for (u32 n = 0; n < 2000 && !cardReady(); n++) swiDelay(0x400);         /* what the card has taken it puts away, for at most some tenths of a second */
	for (;;) { writePowerManagement(PM_CONTROL_REG, PM_SYSTEM_PWR); swiDelay(64); }
}
/* A program may ask to be told before it is held (README.md, "For homebrew"): one that has the sound processor at work, or the speakers at the other
 * rate, leaves Home without sound, and only the program itself can put that away and set it up again. Two words of its own: [0] not 0: Home is coming,
 * 0: it is over; [1] not 0: it is ready. The tap is kept here until then, so that nothing of the visit has begun yet. The program has so many pictures
 * for it, counted in [0]: one that is loading something does not look, and Home comes all the same. */
#define PAUSE_PICTURES 20u
extern volatile u32* volatile brewPause;        /* brew.s */
static void tapFrame(void) {
	volatile HsvLink* const L = (volatile HsvLink*)KPR_LINK;
	volatile HsvA7Private* P = &L->a7p;
	__asm__ ("" : "+r"(P));                         /* one address for all of them: there is little room here */
	volatile u32* const words = brewPause;
	if (!words || L->a7.magic != HSV_LINK_MAGIC) return;
	work.tap |= P->powerPending;
	P->powerPending = 0;
	if (!P->powerAllowed) work.tap = 0;
	if (work.tap) {
		const u32 pictures = words[0] + 1;
		words[0] = pictures;
		if (pictures < PAUSE_PICTURES && !words[1]) return;
		P->powerPending = work.tap;
		work.tap = 0;
	} else if (!P->pending && L->a9.phase != HSV_A9_IN_SESSION) words[0] = 0;
}
static bool frame7(bool off) {
	static u16 waited;
	if (off && brewSave.kind && brewSave.bytes) brewDone.off = 1;
	if (off) return brewDone.off;
	brewDone.pictures = brewDone.pictures + 1;
	tapFrame();
	if (brewDone.off && ++waited > OFF_FRAMES) switchOff();
	return saveFrame();
}

static int saveMutex;
static volatile u8 readOngoing;
static bool wireless;
static const u32 valueBits = KPR_HOTKEY_ON;
static u32 fastKeep[KPR_FAST_BYTES / 4];
const KprCe7 brewHand = { &saveMutex, &readOngoing, NULL, &brewHotkey, &brewDevice, (uint32_t*)BREW_FAST, NULL, NULL,
	wayBack, wayId, restart, &valueBits, &wireless, fastKeep, .frame = frame7 };
