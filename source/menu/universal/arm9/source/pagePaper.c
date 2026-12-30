#include <nds.h>
#include "pagePaper.h"
#if (CURRENT_SCREEN_MODE == 1 || CURRENT_SCREEN_MODE == 5) && !defined(HOME_GUEST)
#include <string.h>
#include "../../../romsel_dsimenutheme/arm9/include/home_then.h"
#endif

void vramClearBehind(void) {
	const u32 zero = 0;
	VRAM_A_CR = VRAM_B_CR = VRAM_C_CR = VRAM_D_CR = VRAM_E_CR = VRAM_F_CR = VRAM_G_CR = VRAM_H_CR = VRAM_I_CR = VRAM_ENABLE;
	for (int i = 1; i < 512; i++) BG_PALETTE[i] = BG_PALETTE_SUB[i] = 0;
	dmaFillWords(zero, OAM, 0x800);
	dmaFillWords(zero, (void *)0x06800000, 656 * 1024);
	VRAM_A_CR = VRAM_A_MAIN_BG;
	VRAM_B_CR = VRAM_B_MAIN_SPRITE;
	VRAM_C_CR = VRAM_C_SUB_BG;
	VRAM_D_CR = VRAM_D_SUB_SPRITE;
}

#if (CURRENT_SCREEN_MODE == 1 || CURRENT_SCREEN_MODE == 3 || CURRENT_SCREEN_MODE == 5) && !defined(HOME_GUEST)
// Calico's start-up switches both engines off and they come on again a line later: not where it is seen.
extern void __real_systemStartup(void);
void __wrap_systemStartup(void) {
#ifdef START_PICTURE
	extern void startPictureStop(void);
	startPictureStop();
#endif
	if (REG_DISPCNT == 0x10000 && !(REG_MASTER_BRIGHT & 0x1F)) while (REG_VCOUNT != 192);
	__real_systemStartup();
}
#endif

#if (CURRENT_SCREEN_MODE == 1 || CURRENT_SCREEN_MODE == 5) && !defined(HOME_GUEST)
static bool on, opened;
static u16 paper = PAGE_PAPER;         // the first engine's
static u16 paperSub = PAGE_PAPER;
static u16 ground[2], keeps;           // the menu's: upper, lower
static u16 given[2];                   // as it left them
static int page;                       // of 16: how much of it is there
static bool closing;
static u16 own[2];                     // the page's first colours, when it closes
static volatile int since;             // pictures since then
static u16 (*all)[256];                // or all of them (first engine, other), for a page whose layers lie on each other

bool pagePaperOn(void) { return on; }
bool pagePaperOpened(void) { return opened; }

static u16 mixed(u16 of, u16 colour) {
	if (!on) return colour;
	u16 c = 0;
	for (int k = 0; k < 15; k += 5) c |= ((of >> k & 31) * (16 - page) + (colour >> k & 31) * page) / 16 << k;
	return c;
}

bool pagePaperFade(int left) {
	if (!on) return false;
	page = 16 - (left + 1) / 2;
	if (closing) since++;
	if (closing && all) {
		for (int i = 0; i < 256; i++) {
			BG_PALETTE[i] = mixed(paper, all[0][i]);
			BG_PALETTE_SUB[i] = mixed(paperSub, all[1][i]);
		}
		return true;
	}
	REG_BLDCNT = REG_BLDCNT_SUB = left ? PAGE_BLEND : 0;
	REG_BLDALPHA = REG_BLDALPHA_SUB = page | (16 - page) << 8;
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
	if (closing) {
		BG_PALETTE[0] = mixed(paper, own[0]);
		BG_PALETTE_SUB[0] = mixed(paperSub, own[1]);
	}
	if (!left) on = false;
	return true;
}

void pagePaperTurn(void) {
	if (!on) REG_BLDALPHA = REG_BLDALPHA_SUB = page = 16;   // the page as it is, until the next blank: with nothing here yet it was black
	on = true;
}

u16 pagePaperFirst(u16 colour) { return mixed(paper, colour); }
u16 pagePaperFirstSub(u16 colour) { return mixed(paperSub, colour); }

void pagePaperGround(const u16 *two) {
	if (closing) return;
	ground[0] = two ? two[0] : given[0];
	ground[1] = two ? two[1] : given[1];
}

bool pagePaperClose(u16 (*colours)[256]) {
	if (!opened || !(ground[0] & ground[1] & 0x8000)) return false;
	const bool above = REG_POWERCNT >> 15;                      // the first engine has the upper screen
	paper = ground[above ? 0 : 1] & 0x7FFF;
	paperSub = ground[above ? 1 : 0] & 0x7FFF;
	own[0] = BG_PALETTE[0];
	own[1] = BG_PALETTE_SUB[0];
	if (colours) for (int i = 0; i < 256; i++) {
		colours[0][i] = BG_PALETTE[i];
		colours[1][i] = BG_PALETTE_SUB[i];
	}
	all = colours;
	since = 0;
	on = closing = true;
	return true;
}

static u32 was[3];
static u16 wasColours[2][4];
static bool left;
static void counting(void) { since++; }

void pagePaperLeave(void) {
	irqDisable(IRQ_VCOUNT);
	u32 line;
	do line = REG_VCOUNT; while (line < 192 || line > 250);    // anywhere in the blank: at its first line the page's own interrupt runs, for five lines
	irqSet(IRQ_VBLANK, counting);
	was[0] = REG_DISPCNT;
	was[1] = REG_DISPCNT_SUB;
	was[2] = REG_POWERCNT;
	for (int i = 0; i < 4; i++) {
		wasColours[0][i] = BG_PALETTE[i];
		wasColours[1][i] = BG_PALETTE_SUB[i];
	}
	left = true;
	REG_POWERCNT = 0x8203 | (REG_POWERCNT & 0xC);
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	REG_BLDCNT = REG_BLDCNT_SUB = 0;
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
	BG_PALETTE[0] = ground[0];
	BG_PALETTE_SUB[0] = ground[1];
	BG_PALETTE[1] = PAGE_MARK_MAIN;
	BG_PALETTE_SUB[1] = PAGE_MARK_SUB;
	BG_PALETTE[PAGE_KEEPS] = keeps;
}

void pagePaperSound(void) { while (since < 16) swiWaitForVBlank(); }

void pagePaperStay(void (*handler)(void)) {
	if (!left) return;
	left = false;
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0x401F;
	REG_DISPCNT = was[0];
	REG_DISPCNT_SUB = was[1];
	REG_POWERCNT = was[2];
	for (int i = 0; i < (all ? 256 : 4); i++) {
		BG_PALETTE[i] = all ? all[0][i] : wasColours[0][i];
		BG_PALETTE_SUB[i] = all ? all[1][i] : wasColours[1][i];
	}
	on = closing = false;
	irqSet(IRQ_VBLANK, handler);
	irqEnable(IRQ_VCOUNT);
}

// ---- Straight after Home. Its request is taken out of the reboot area, as the menu does it: whoever comes next must not
// act on it again.
#define AREA ((vu32 *)0x02000000)
#define RSET 0x54455352
static HomeSwitchRequest asked;
static bool fromHome;

static bool homeAsked(u16 *two) {
	const HomeSwitchRequest *const r = (const HomeSwitchRequest *)HOME_SWITCH_HANDOFF;
	if (!(AREA[0] & HOME_SWITCH_BOOT_BIT) || AREA[1] != RSET) return false;
	fromHome = homeSwitchValid(r, NULL) && homeThen(r, NULL, NULL) >= HOME_THEN_ROW && homeSwitchPaper(r, two);
	asked = *r;
	AREA[0] &= ~HOME_SWITCH_BOOT_BIT;
	*(vu32 *)HOME_SWITCH_HANDOFF = 0;
	return fromHome;
}

void pagePaperTile(bool goes) {
	if (!fromHome) return;
	int recent;
	uint32_t tile;
	homeThen(&asked, &recent, &tile);
	homeThenSet(&asked, HOME_THEN_PLACE, recent, tile);
	const u16 none[2] = {0, 0};
	if (ground[0] & ground[1] & 0x8000) homeSwitchPaperSet(&asked, ground);   // what this page has gone out to
	else memcpy(asked.path + HOME_SWITCH_PAPER_AT, none, 4);
	asked.check = homeSwitchCheck(&asked);
	*(HomeSwitchRequest *)HOME_SWITCH_HANDOFF = asked;
	AREA[1] = RSET;
	if (goes) AREA[0] |= HOME_SWITCH_BOOT_BIT; else AREA[0] &= ~HOME_SWITCH_BOOT_BIT;
}

// Calico's systemStartup() clears the display's registers and calls this next.
extern void __real_pmInit(void);
void __wrap_pmInit(void) {
	on = opened = BG_PALETTE[1] == PAGE_MARK_MAIN && BG_PALETTE_SUB[1] == PAGE_MARK_SUB;
	BG_PALETTE[1] = BG_PALETTE_SUB[1] = 0;
	u16 two[2];
	if (on) {
		ground[0] = BG_PALETTE[PAGE_GROUND];
		ground[1] = BG_PALETTE_SUB[PAGE_GROUND];
	} else if (homeAsked(two)) {
		on = opened = true;
		BG_PALETTE[0] = BG_PALETTE_SUB[0] = two[0];
		if (!homeThenGround(&asked, ground)) ground[0] = ground[1] = 0;
		else if (asked.pathBytes < PAGE_KEEPS_AT) keeps = (u8)asked.path[PAGE_KEEPS_AT] | (u8)asked.path[PAGE_KEEPS_AT + 1] << 8;
	}
	if (on) {
		paper = paperSub = BG_PALETTE[0];
		given[0] = ground[0];
		given[1] = ground[1];
		if (!fromHome) keeps = BG_PALETTE[PAGE_KEEPS];
		REG_POWERCNT = 0x8203 | (REG_POWERCNT & 0xC);
		REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
		pagePaperFade(31);
	}
	__real_pmInit();
}

bool pagePaperVram(void) {
	if (on) vramClearBehind();
	return on;
}
#endif
