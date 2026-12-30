// The colour both screens keep through Home's Switch: the paper of the next game's scene (home_switch.h, homeSwitchPaper).
// Home melts to it, Unlaunch shows it, and this menu, which nobody is to see then, goes on with it from its first
// instruction (menuEntry.s) until that scene begins: an engine without a layer shows its first colour.
// The same for a start that ends in the menu, after Close in Home or from the Settings or the manual: the colours are those
// of the menu's own ground then, and the menu fades in out of them (homePaperStay, homePaperFade).
#ifndef HOME_GUEST
#include <nds.h>
#include "home_close.h"
#include "home_then.h"
#include "home_switch.h"
#include "homePaper.h"
#include "pagePaper.h"
#ifdef START_PICTURE
#include "startPicture.h"
#endif

enum { Steps = 6 };
extern void usual(void) __asm__("_Z13vBlankHandlerv"); // the menu's own handler, graphics.cpp
static u16 two[2], to[2];              // on the screens: upper, lower; what they melt to
static bool on, melting;
static int step = Steps, from = 31;
static u32 was[4];
static u16 sprites[256];               // the first word of each, the main engine's and the other's: the menu sets some only once
static bool put;
static bool dark;                      // melts by way of black
static bool cut;                       // the look does not fade (Saturn): nothing to wait for and nothing to melt from
extern bool menuFadesDark(void);       // graphics.cpp: what the menu fades out to is black, not white
extern bool fadeType;                  // main.cpp: false while the screens fade out or are out
static u16 marks[8];                   // the first four colours of each engine before the mark
static bool marked;
static bool came;                      // the colours that are on are the menu's own ground: it opens out of them
static bool still;                     // the next game's own colour is on, and nothing of the menu has been seen yet (homePaperHide)
static u16 keeps;                      // the word a page gave back
static u8 coming;                      // the engines whose picture is still to come, a bit each
static u16 paper[2], own[2], blend[2]; // of the first engine and the other: the colour that is on, the picture's own first
                                       // one, the blend word that was there

// Anywhere in the vertical blank: an interrupt may hold its first line.
static void blank(void) {
	u32 line;
	do line = REG_VCOUNT; while (line < 192 || line > 250);
}
// The same, and nothing else runs from here on: the menu's own interrupt begins at line 192 and may last past 250. A refresh at the most.
static int blankAlone(void) {
	const int irq = enterCriticalSection();
	blank();
	return irq;
}

static void show(void) {
	REG_POWERCNT = 0x8203 | (REG_POWERCNT & 0xC);             // the first engine above
	BG_PALETTE[0] = two[0];
	BG_PALETTE_SUB[0] = two[1];
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
}

bool homePaperOn(void) { return on; }
bool homePaperCovers(void) { return still; }
bool homePaperShown(u16 colours[2]) {
	if (!on && !still) return false;
	colours[0] = on ? two[0] : paper[1];
	colours[1] = on ? two[1] : paper[0];
	return true;
}

extern volatile u32 vblankCount;       // graphics.cpp

// The last part of a start: what is still to be put away switches the sprites on again.
static void hold(void) {
	vblankCount++;
	show();
}

bool homePaperTo(const u16 colours[2]) {
	if (!melting) return on && two[0] == colours[0] && two[1] == colours[1];
	if (to[0] != colours[0] || to[1] != colours[1]) return false;
	cut = fadeType;
	while (step < Steps) swiWaitForVBlank();
	irqSet(IRQ_VBLANK, hold);
	for (int i = 0; i < 128; i++) {
		sprites[i] = OAM[i * 4];
		sprites[128 + i] = OAM_SUB[i * 4];
		OAM[i * 4] = OAM_SUB[i * 4] = ATTR0_DISABLED;
	}
	put = true;
	return true;
}

void homePaperShow(const u16 colours[2]) {
	step = Steps;
	two[0] = colours[0];
	two[1] = colours[1];
	on = true;
	show();
}

// The menu's own handler goes on: it counts, and it is wanted again if the start is refused.
static void melt(void) {
	usual();
	if (!on) {
		if (dark) {
			REG_MASTER_BRIGHT = 0x8000 | (REG_MASTER_BRIGHT & 0x1F);
			REG_MASTER_BRIGHT_SUB = 0x8000 | (REG_MASTER_BRIGHT_SUB & 0x1F);
		}
		if (!cut && ((REG_MASTER_BRIGHT & 0x1F) < 16 || (REG_MASTER_BRIGHT_SUB & 0x1F) < 16)) return;
		from = REG_MASTER_BRIGHT >> 14 == 1 ? 31 : 0; // white, or black
		was[0] = REG_DISPCNT;
		was[1] = REG_DISPCNT_SUB;
		was[2] = REG_POWERCNT;
		was[3] = BG_PALETTE[0] | BG_PALETTE_SUB[0] << 16;
		on = true;
	}
	if (cut) step = Steps;
	else if (step < Steps) step++;
	for (int e = 0; e < 2; e++) {
		u16 c = 0;
		for (int k = 0; k < 15; k += 5) c |= (from + ((to[e] >> k & 31) - from) * step / Steps) << k;
		two[e] = c;
	}
	show();
}

void homePaperAgain(void) {
	if (on) show();
	irqSet(IRQ_VBLANK, put ? hold : melting ? melt : usual);
}

static void windowsAway(void);

void homePaperMelt(const u16 colours[2]) {
	if (still) {                        // the hidden menu starts its game: the colour is there already
		const int irq = blankAlone();
		windowsAway();
		homePaperNow(colours);
		leaveCriticalSection(irq);
		return;
	}
	homePaperFade(0, 0);                // the menu had only begun to come
	homePaperFade(1, 0);
	if (on || melting) return;
	to[0] = colours[0];
	to[1] = colours[1];
	step = 0;
	melting = true;
	irqSet(IRQ_VBLANK, melt);
}

void homePaperNow(const u16 colours[2]) {
	if (on || melting) return;
	for (int e = 0; e < 2; e++) two[e] = to[e] = colours[e];
	was[0] = REG_DISPCNT;
	was[1] = REG_DISPCNT_SUB;
	was[2] = REG_POWERCNT;
	was[3] = BG_PALETTE[0] | BG_PALETTE_SUB[0] << 16;
	from = menuFadesDark() ? 0 : 31;
	step = Steps;
	on = melting = true;
	irqSet(IRQ_VBLANK, melt);
	show();
}

void homePaperToPage(u16 colour) {
	const u16 both[2] = {colour, colour};
	dark = true;
	homePaperMelt(both);
}

void homePaperMark(const u16 ground[2], u16 word) {
	for (int i = 0; i < 4; i++) {
		marks[i] = BG_PALETTE[i];
		marks[4 + i] = BG_PALETTE_SUB[i];
	}
	marked = true;
	BG_PALETTE[1] = PAGE_MARK_MAIN;
	BG_PALETTE_SUB[1] = PAGE_MARK_SUB;
	BG_PALETTE[PAGE_GROUND] = ground[0];
	BG_PALETTE_SUB[PAGE_GROUND] = ground[1];
	BG_PALETTE[PAGE_KEEPS] = word | 0x8000;
}

bool homePaperKept(u16 word) { return keeps == (word | 0x8000); }
bool homePaperFromPage(void) { return keeps & 0x8000; }

// ---- the menu comes out of it
#define WIN(e, at) (*(vu16 *)(0x04000040 + 0x1000 * (e) + (at)))        // 0: across, 4: down, 8: inside, 10: outside
// Until it does, a window without any layer lies over both engines: whatever the start sets up behind it, its first
// colour is all there is to see. Only a whole new word for an engine takes the window away (homePaperCover).
void homePaperCover(void) {
	for (int e = 0; e < 2; e++) if (coming & 1 << e) {
		WIN(e, 0) = WIN(e, 4) = WIN(e, 8) = WIN(e, 10) = 0;
		*(e ? &REG_DISPCNT_SUB : &REG_DISPCNT) |= DISPLAY_WIN0_ON;
	}
}

void homePaperStay(void) {
	if (!on || !came) {
		homePaperEnd();
		return;
	}
	blank();
	REG_POWERCNT = 0x0203 | (REG_POWERCNT & 0xC);             // the menu's: the first engine below
	paper[0] = own[0] = BG_PALETTE[0] = two[1];
	paper[1] = own[1] = BG_PALETTE_SUB[0] = two[0];
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
	on = false;
	coming = 3;
	homePaperCover();
}

// Home's Switch, and this menu makes the start itself, out of sight (homeSwitch.h): the game's colour stays until its scene begins.
// Should the menu have to be shown after all, it comes out of that colour, as out of its own ground.
void homePaperHide(void) {
	came = true;
	still = on;
	homePaperStay();
}

// What is behind the windows is the menu's own again: for whoever covers it in the same blank.
static void windowsAway(void) {
	for (int e = 0; e < 2; e++) {
		volatile u16 *const colour = e ? BG_PALETTE_SUB : BG_PALETTE;
		if (*colour == paper[e]) *colour = own[e];
		WIN(e, 8) = WIN(e, 10) = 0x3F3F;
		*(e ? &REG_DISPCNT_SUB : &REG_DISPCNT) &= ~DISPLAY_WIN0_ON;
	}
	coming = 0;
	still = false;
}

#ifdef START_PICTURE
void homePaperGround(const u16 colours[2], u16 *palettes) {
	for (int e = 0; e < 2; e++) {
		u16 *const first = palettes + 512 * e;
		own[e] = *first;
		paper[e] = *first = colours[1 - e] & 0x7FFF;          // the first engine is the lower screen
	}
	coming = 3;
}
#endif

u16 homePaperFirst(int e, u16 colour) {
	if (!(coming & 1 << e)) return colour;
	own[e] = colour;
	return paper[e];
}

// A bitmap sprite does not listen to the engine's blend, it has its own.
static void bitmaps(int e, int page) {
	static u8 last[2] = {15, 15};
	volatile u16 *const oam = e ? OAM_SUB : OAM;
	const int now = page ? page - 1 : 0;
	for (int i = 0; i < 128; i++) {
		const u16 a = oam[i * 4 + 2];
		if ((oam[i * 4] & 0xC00) == 0xC00 && (a >> 12 == 15 || a >> 12 == last[e])) oam[i * 4 + 2] = (a & 0xFFF) | now << 12;
	}
	last[e] = now;
}

bool homePaperFade(int e, int bright) {
	if (!(coming & 1 << e)) return false;
	if (bright < 0) bright = -bright;
	const int page = bright < 16 ? 16 - bright : 0;
	volatile u16 *const colour = e ? BG_PALETTE_SUB : BG_PALETTE;
	vu32 *const shows = e ? &REG_DISPCNT_SUB : &REG_DISPCNT;
	vu16 *const effect = e ? &REG_BLDCNT_SUB : &REG_BLDCNT;
	if (*colour != paper[e]) own[e] = *colour;                  // the menu has set its own
	*colour = page < 16 ? paper[e] : own[e];
	if (*effect != PAGE_BLEND) blend[e] = *effect;
	if (page) {
		still = false;
		WIN(e, 8) = WIN(e, 10) = 0x3F3F;
		*(e ? &REG_BLDALPHA_SUB : &REG_BLDALPHA) = page | (16 - page) << 8;
		bitmaps(e, page);
	} else homePaperCover();
	*effect = page && page < 16 ? PAGE_BLEND : blend[e];
	if (page == 16) {
		*(e ? &REG_BLDALPHA_SUB : &REG_BLDALPHA) = 0;
		*shows &= ~DISPLAY_WIN0_ON;
		coming &= ~(1 << e);
	}
	return true;
}

void homePaperEnd(void) {
	if (still) {
		const int irq = blankAlone();
		REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = menuFadesDark() ? 0x801F : 0x401F;
		windowsAway();
		leaveCriticalSection(irq);
	}
	dark = cut = false;
	if (marked) for (int i = 1; i < 4; i++) {
		BG_PALETTE[i] = marks[i];
		BG_PALETTE_SUB[i] = marks[4 + i];
	}
	marked = false;
	if (melting) irqSet(IRQ_VBLANK, usual);
	if (put) for (int i = 0; i < 128; i++) {
		OAM[i * 4] = sprites[i];
		OAM_SUB[i * 4] = sprites[128 + i];
	}
	put = false;
	if (!on) {
		melting = false;
		return;
	}
	if (melting) {
		REG_POWERCNT = was[2];
		BG_PALETTE[0] = was[3];
		BG_PALETTE_SUB[0] = was[3] >> 16;
	}
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = (melting ? from : !menuFadesDark()) ? 0x401F : 0x801F;
	if (melting) {
		REG_DISPCNT = was[0];
		REG_DISPCNT_SUB = was[1];
	}
	on = melting = false;
}

// Calico's systemStartup() clears the display's registers and calls this next.
extern void __real_pmInit(void);
void __wrap_pmInit(void) {
	const vu32 *const area = (vu32 *)0x02000000;
	const HomeSwitchRequest *const r = (const HomeSwitchRequest *)HOME_SWITCH_HANDOFF;
#ifdef START_PICTURE
	if (startPictureBack()) {
		homeCloseMarkClear((void *)0x02000000);        // the two colours were for a menu that does not know this scene
		__real_pmInit();
		return;
	}
#endif
	if ((area[0] & HOME_SWITCH_BOOT_BIT) && area[1] == 0x54455352 && homeSwitchValid(r, NULL) && homeSwitchPaper(r, two)) {
		on = true;
		came = homeThen(r, 0, 0) != 0;                          // no game starts: the menu opens out of its own ground
		if (homeThen(r, 0, 0) == HOME_THEN_PLACE && BG_PALETTE[1] == PAGE_MARK_MAIN && BG_PALETTE_SUB[1] == PAGE_MARK_SUB) keeps = BG_PALETTE[PAGE_KEEPS];
	} else if (BG_PALETTE[1] == PAGE_MARK_MAIN && BG_PALETTE_SUB[1] == PAGE_MARK_SUB) {   // a page has closed (pagePaper.c)
		two[0] = BG_PALETTE[0];
		two[1] = BG_PALETTE_SUB[0];
		keeps = BG_PALETTE[PAGE_KEEPS];
		on = came = true;
	} else if (area[1] == 0x54455352 && homeClosePaper((void *)&area[HOME_CLOSE_OFFSET / 4], two)) {
		on = true;
		came = !(area[0] & HOME_RESTART_BIT);                 // else the last game starts again and its scene comes
	}
	BG_PALETTE[1] = BG_PALETTE_SUB[1] = 0;
	if (on) show();
	else REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0x401F;
	__real_pmInit();
}

// vramDefault(), but for the two colours that are on.
bool homePaperVram(void) {
#ifdef START_PICTURE
	if (startPictureVram()) return true;
#endif
	if (on) vramClearBehind();
	return on;
}
#endif
