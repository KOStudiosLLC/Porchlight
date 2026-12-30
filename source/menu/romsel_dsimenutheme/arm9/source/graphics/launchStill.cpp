#ifndef HOME_GUEST
#include "launchStill.h"
#include "fewColours.h"
#include "common/home_hop.h"
#include "common/nds_loader_arm9.h"
#include "gamePreview.h"
#include "launchCard.h"
#include "draw2d.h"
#include "homePaper.h"
#include "ThemeTextures.h"
#include "gameSfx.h"
#include "navCatalogue.h"
#include "navTrace.h"
#include <nds.h>
#include <malloc.h>
#include <cstdio>
#include <cstring>

extern void vBlankHandler();           // the menu's own, graphics.cpp
extern volatile u32 vblankCount;
extern int screenBrightness;
extern bool fadeType;
extern "C" bool menuFadesDark();
extern void themeAudioVBlank() noexcept;
extern FILE *homePlaceFile(unsigned number);   // homeWaits.cpp

namespace {
constexpr int Dots = FewColours::Dots, Steps = 6;
u16 *whole;                            // what the first engine shows out of block B; once it is up: what the menu had there
u8 *few;                               // the second engine's in 256 colours, out of blocks H and I; likewise
u16 colours[256], colourWas[256];
u16 from[3];                           // of the first engine and the other: the colour they come out of; the upper screen's
volatile bool on;
volatile int step;
bool mainAbove, lowerComes, paged, ofMenu, counted;       // counted: the refresh interrupt was on before (a start that goes straight on has none)
struct { u32 shows[2]; u16 layer[2], mix[2], how, first, power; u8 bankC, bankI; } was;

constexpr u32 AsLayer = MODE_5_2D | DISPLAY_BG3_ACTIVE, AsBlock = 0x00060000, AsPage = 0x000A0000;
u16 between(u16 a, u16 b, int k) {
	u16 c = 0;
	for (int i = 0; i < 15; i += 5) c |= ((a >> i & 31) * (Steps - k) + (b >> i & 31) * k + Steps / 2) / Steps << i;
	return c;
}
// The two as the loader's player and its house have them (home_hop.h HOP_STILL_*). The upper one comes up out of the game's colour, the lower one too if it is the
// game's own; the menu's page, or a plain colour, is there at once. While the first engine's comes, it is a layer over the colour.
void show() {
	REG_POWERCNT = 0x0203 | (mainAbove ? 0x8000 : 0) | (REG_POWERCNT & 0xC);
	if (mainAbove && step < Steps) {
		VRAM_B_CR = VRAM_ENABLE | VRAM_B_MAIN_BG_0x06040000;       // (block D is the menu's at 0x06020000)
		REG_BG3CNT = BG_BMP16_256x256 | BG_BMP_BASE(16);
		REG_BG3PA = REG_BG3PD = 256; REG_BG3PB = REG_BG3PC = 0; REG_BG3X = REG_BG3Y = 0;
		BG_PALETTE[0] = from[0];
		REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG3 | BLEND_DST_BACKDROP;
		REG_BLDALPHA = step * 16 / Steps | (16 - step * 16 / Steps) << 8;
		REG_DISPCNT = AsLayer;
	} else {
		REG_DISPCNT = AsBlock;
		VRAM_B_CR = VRAM_ENABLE;
	}
	REG_BG3CNT_SUB = HOP_STILL_BG3;
	REG_BG3PA_SUB = REG_BG3PD_SUB = 256;
	REG_BG3PB_SUB = REG_BG3PC_SUB = 0;
	REG_BG3X_SUB = REG_BG3Y_SUB = 0;
	REG_BLDCNT_SUB = 0;
	const bool comes = (!mainAbove || lowerComes) && step < Steps;
	for (int i = 0; i < 256; i++) BG_PALETTE_SUB[i] = comes ? between(from[1], colours[i], step) : colours[i];     // (the menu's letters may set theirs again)
	REG_DISPCNT_SUB = HOP_STILL_SUB;
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
}
// Between the menu and that: its page as it was taken, in block C, below; the colour above.
void pageStands() {
	vblankCount++;
	REG_DISPCNT = AsPage; REG_DISPCNT_SUB = 0x10000; BG_PALETTE_SUB[0] = from[2];
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
	themeAudioVBlank();
}
// Instead of the menu's own from here on: what that one still wants to draw would land in the picture.
void stands() {
	vblankCount++;
	if (step < Steps) step++;
	show();
	if (ofMenu) themeAudioVBlank();
}
void change(volatile u32 *there, u32 *here, u32 bytes) {
	for (u32 i = 0; i < bytes / 4; i++) { const u32 w = there[i]; there[i] = here[i]; here[i] = w; }
}
// Both ways: what stands in the blocks goes to main memory and what is there into them. As plain memory; no layer is on.
void changeBoth() {
	VRAM_B_CR = VRAM_ENABLE; VRAM_H_CR = VRAM_ENABLE; VRAM_I_CR = VRAM_ENABLE;
	change((volatile u32 *)0x06820000, (u32 *)whole, Dots * 2);
	change((volatile u32 *)0x06898000, (u32 *)few, Dots);
}
void away() { free(whole); free(few); whole = nullptr; few = nullptr; }

u16 *picture(unsigned number, unsigned sector) {      // of those the place has (home_hop.h HOP_PICTURES)
	FILE *f = homePlaceFile(number);
	if (!f) return nullptr;
	setvbuf(f, nullptr, _IONBF, 0);
	u16 *to = (u16 *)memalign(32, Dots * 2);
	if (to && (fseek(f, (HOP_PICTURES + sector) * 512, SEEK_SET) != 0 || fread(to, 1, Dots * 2, f) != Dots * 2)) { free(to); to = nullptr; }
	fclose(f);
	return to;
}
u16 mean(const u16 *whole) {
	u32 sum[3] = {};
	for (int i = 0; i < Dots; i++) for (int a = 0; a < 3; a++) sum[a] += whole[i] >> a * 5 & 31;
	return sum[0] / Dots | sum[1] / Dots << 5 | sum[2] / Dots << 10;
}
}

// ---- ready before A. `few` (and its colours) is the second engine's, where that is one of the game's own; `upper` the first engine's.
namespace {
struct Ahead {
	unsigned number, of;
	FILE *file;
	int at;                                // 0 the word, 1.. reading, 100 the colours, 200 done
	u16 *read, *upper;
	u8 *flat;
	FewColoursRoom *room;
	FewColours work;
	u16 colours[256];
	bool ready;
} ahead;
constexpr int Reads = 4;
void aheadLess() { if (ahead.file) fclose(ahead.file); free(ahead.room); free(ahead.read); ahead.file = nullptr; ahead.room = nullptr; ahead.read = nullptr; }
bool aheadEnds(bool ready) {
	aheadLess();
	ahead.at = 200; ahead.ready = ready;
	if (!ready) { free(ahead.upper); free(ahead.flat); ahead.upper = nullptr; ahead.flat = nullptr; }
	return true;
}
}
void launchStillAheadDrop() { if (ahead.number) aheadEnds(false); ahead.number = 0; }
bool launchStillAhead(unsigned number) {
	if (number != ahead.number) { launchStillAheadDrop(); ahead.number = number; ahead.at = 0; ahead.of = 0; }
	if (!number || ahead.at == 200) return false;
	const bool above = ahead.of >> 8 & 4, own = above && (ahead.of >> 8 & 2);       // own: the lower one first, for the second engine; then the upper one as it is
	if (ahead.at == 0) {
		static HopHead h;
		u32 beside = 0;
		if (!(ahead.file = homePlaceFile(number))) return aheadEnds(false);
		setvbuf(ahead.file, nullptr, _IONBF, 0);
		if (fread(&h, 1, sizeof h, ahead.file) != sizeof h || h.magic != HOP_HEAD_MAGIC || h.state != HOP_WAITS || !h.left || fseek(ahead.file, (HOP_PICTURES + 55) * 512, SEEK_SET)
			|| fread(&beside, 1, sizeof beside, ahead.file) != sizeof beside || !(beside & 1)) return aheadEnds(false);
		ahead.of = number | (beside & 0xFF) << 8;
		ahead.at = 1;
		return true;
	}
	if (ahead.at <= Reads) {
		constexpr u32 Some = Dots * 2 / Reads;
		const bool lower = own && !ahead.flat;
		if (!ahead.read && !(ahead.read = (u16 *)memalign(32, Dots * 2))) return aheadEnds(false);
		if (fseek(ahead.file, (HOP_PICTURES + (lower ? 248 : 56)) * 512 + (ahead.at - 1) * Some, SEEK_SET) || fread((u8 *)ahead.read + (ahead.at - 1) * Some, 1, Some, ahead.file) != Some) return aheadEnds(false);
		if (ahead.at++ < Reads) return true;
		if (above && !lower) { ahead.upper = ahead.read; ahead.read = nullptr; return aheadEnds(true); }
		ahead.flat = (u8 *)memalign(32, Dots);
		ahead.room = (FewColoursRoom *)memalign(32, sizeof *ahead.room);
		if (!ahead.flat || !ahead.room) return aheadEnds(false);
		ahead.work.begin();
		ahead.at = 100;
		return true;
	}
	if (ahead.work.step(ahead.read, ahead.flat, ahead.colours, *ahead.room)) return true;
	if (!own) return aheadEnds(true);
	free(ahead.room); free(ahead.read); ahead.room = nullptr; ahead.read = nullptr;
	ahead.at = 1;
	return true;
}

// The menu has its screens again, both out in its own way: it comes in as after any page. Its upper picture is in main memory too.
static void pageOver() {
	const int irq = enterCriticalSection();
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = menuFadesDark() ? 0x801F : 0x401F;
	VRAM_C_CR = was.bankC;
	armCopyMem32(BG_GFX_SUB, ThemeTextures::bgSubStands(), Dots * 2);
	memcpy(BG_PALETTE_SUB, colourWas, sizeof colourWas);
	BG_PALETTE[0] = was.first;
	REG_BLDCNT = was.mix[0]; REG_BLDCNT_SUB = was.mix[1]; REG_BLDALPHA = was.how; REG_POWERCNT = was.power;
	REG_DISPCNT = was.shows[0]; REG_DISPCNT_SUB = was.shows[1];
	paged = false;
	irqSet(IRQ_VBLANK, vBlankHandler);
	leaveCriticalSection(irq);
}

bool launchStillOn() { return on; }
void launchStillWhole() { while (on && step < Steps) {} }

// The menu's lower page, all layers and sprites, into block C: the upper screen has only a colour by then. A capture is the picture after the next blank.
// Then it stands, and nothing of the menu draws any more.
static u16 *takePage() {
	u16 *to = (u16 *)memalign(32, Dots * 2);
	if (!to) return nullptr;
	swiWaitForVBlank();
	was.bankC = VRAM_C_CR;
	VRAM_C_CR = VRAM_ENABLE;
	REG_DISPCAPCNT = DCAP_ENABLE | DCAP_BANK(2) | DCAP_SIZE(3) | DCAP_A(16);
	for (int i = 0; i < 3 && REG_DISPCAPCNT & DCAP_ENABLE; i++) swiWaitForVBlank();
	const int irq = enterCriticalSection();
	launchColourOver();
	was.shows[0] = REG_DISPCNT; was.shows[1] = REG_DISPCNT_SUB & ~(DISPLAY_WIN0_ON | DISPLAY_WIN1_ON); was.first = BG_PALETTE[0]; was.power = REG_POWERCNT;
	was.mix[0] = REG_BLDCNT; was.mix[1] = REG_BLDCNT_SUB; was.how = REG_BLDALPHA;
	memcpy(colourWas, BG_PALETTE_SUB, sizeof colourWas);
	paged = true;
	irqSet(IRQ_VBLANK, pageStands);
	REG_DISPCNT = AsPage; REG_DISPCNT_SUB = 0x10000; BG_PALETTE_SUB[0] = from[2];
	leaveCriticalSection(irq);
	const vu32 *const page = (vu32 *)0x06840000;
	for (int i = 0; i < Dots / 2; i++) ((u32 *)to)[i] = page[i] | 0x80008000;
	return to;
}

// `two`: the game's own colours, upper and lower; null: they are not known, and the picture's own mean does for both. From the menu (`menu`; `room`: launchColourRoom())
// the colour is open over the upper screen already, or opens now; never by way of white. Below, the menu's page stays until the game is there; where the place has the
// game's own lower picture too, the colour goes on over that screen and both come up. Where no menu is seen the colours are on already, and the lower one stays.
static u16 leading;
u16 launchStillLeading() { return leading; }
static bool go(unsigned of, const u16 *two, bool menu, void *room) {
	const u32 begin = vblankCount;
	const unsigned place = of & 0xFF;
	mainAbove = of >> 8 & 4;
	u16 is[2];
	const bool there = homePaperShown(is);      // no menu is seen
	const bool seen = menu && !there;
	leading = seen ? d2BaseLeading() : 0;       // before its memory changes hands
	if (there) two = is;
	u16 *upper = nullptr, *lower = nullptr, *page = nullptr;
	if (seen && two && room) {
		if (launchColourOpen(LaunchUpper, two, room)) while (!launchColourWhole(LaunchUpper)) swiWaitForVBlank();
		gamePreviewRelease(); gameSfxRelease();
	}
	const u32 out = vblankCount;
	const bool pre = seen && two && ahead.ready && ahead.of == of;
	bool own = false;                           // the lower screen's is the game's own
	if (pre) { upper = ahead.upper; ahead.upper = nullptr; own = mainAbove && ahead.flat; }
	else {
		launchStillAheadDrop();
		upper = picture(place, 56);
		if (mainAbove && of >> 8 & 2) lower = picture(place, 248);
		own = lower;
	}
	const bool has = upper || pre;
	const u32 got = vblankCount;
	if (!two) {
		is[0] = is[1] = upper ? mean(upper) : 0; two = is;
		if (seen) {
			if (room && launchColourOpen(LaunchUpper, two, room)) while (!launchColourWhole(LaunchUpper)) swiWaitForVBlank();
			gamePreviewRelease(); gameSfxRelease();
		}
	}
	if (menu && there) { homePaperMelt(two); gamePreviewRelease(); gameSfxRelease(); }
	from[2] = two[0]; from[0] = two[mainAbove ? 0 : 1]; from[1] = two[mainAbove ? 1 : 0];
	paged = false;
	const bool covered = seen && launchColourOn();
	if (covered && has && !own) page = takePage();
	if (seen && !page) {                                    // the colour on both, as after any start
		if (covered) { launchColourOpen(LaunchLower, two, room); while (!launchColourWhole(LaunchLower)) swiWaitForVBlank(); }
		const int irq = enterCriticalSection();
		launchColourOver(); homePaperNow(two);
		leaveCriticalSection(irq);
	}
	fadeType = false; screenBrightness = 31;                // for whoever waits for the screens to be out
	lowerComes = own;
	// the first engine's as it is, the other's in 256 colours
	int kinds = 0;
	u16 *deep = mainAbove ? upper : page, *flat = mainAbove ? lower ? lower : page : upper;
	const u16 below = two[1] & 0x7FFF;
	if (pre && ahead.flat) { few = ahead.flat; ahead.flat = nullptr; memcpy(colours, ahead.colours, sizeof colours); flat = nullptr; kinds = -1; }
	else few = has ? (u8 *)memalign(32, Dots) : nullptr;
	if (kinds < 0) { }
	else if (few && !flat) { memset(few, 0, Dots); memset(colours, 0, sizeof colours); colours[0] = below; }
	else if (few) {
		FewColoursRoom *work = (FewColoursRoom *)memalign(32, sizeof *work);
		if (work) kinds = FewColours::make(flat, few, colours, *work);
		else { free(few); few = nullptr; }
		free(work);
	}
	free(flat);
	if (few && !deep && (deep = (u16 *)memalign(32, Dots * 2))) for (int i = 0; i < Dots; i++) deep[i] = below | 0x8000;
	whole = deep;
	launchStillAheadDrop();
	const bool made = whole && few;
	if (menu && navTrace()) {
		char note[128];
		snprintf(note, sizeof note, "start: it waits: out=%luVB read=%luVB made=%luVB colours=%d main %s lower=%s place=%u%s", (unsigned long)(out - begin), (unsigned long)(got - begin),
			(unsigned long)(vblankCount - begin), kinds, mainAbove ? "above" : "below", own ? "own" : page ? "page" : "colour", place, made ? "" : " no picture");
		navLogNote(note);
	}
	if (!made) {                                            // no memory, or no picture: the colour stands
		if (paged) { pageOver(); homePaperNow(two); }
		away();
		return false;
	}
	if (menu) swiWaitForVBlank();      // whatever a handler began is done
	const int irq = enterCriticalSection();
	if (!paged) {
		was.shows[0] = REG_DISPCNT; was.shows[1] = REG_DISPCNT_SUB; was.mix[0] = REG_BLDCNT; was.mix[1] = REG_BLDCNT_SUB; was.how = REG_BLDALPHA;
		was.first = BG_PALETTE[0]; was.power = REG_POWERCNT;
		memcpy(colourWas, BG_PALETTE_SUB, sizeof colourWas);
	}
	was.layer[0] = REG_BG3CNT; was.layer[1] = REG_BG3CNT_SUB; was.bankI = VRAM_I_CR;
	changeBoth();                      // what is on meanwhile, the page in block C or the colours, needs none of these
	if (!paged) VRAM_C_CR = VRAM_ENABLE;      // it lies where H and I come
	VRAM_H_CR = VRAM_ENABLE | VRAM_H_SUB_BG;
	VRAM_I_CR = VRAM_ENABLE | VRAM_I_SUB_BG_0x06208000;
	step = 0; ofMenu = menu; counted = REG_IE & IRQ_VBLANK; on = true;
	irqSet(IRQ_VBLANK, stands);
	irqEnable(IRQ_VBLANK);
	leaveCriticalSection(irq);
	launchLeavesMemory(true);
	return true;
}

bool launchStillGo(unsigned of, const u16 *two, void *room) { return go(of, two, true, room); }
bool launchStillStraight(unsigned of) { return go(of, nullptr, false, nullptr); }

// After a start that was refused; the colour (homePaper.c) may have been ended before this or not.
void launchStillOver() {
	if (!on) return;
	launchLeavesMemory(false);
	const int irq = enterCriticalSection();
	for (int e = 0; e < 2; e++) {      // where the picture is still on
		volatile u32 *const shows = e ? &REG_DISPCNT_SUB : &REG_DISPCNT;
		if (e ? *shows == HOP_STILL_SUB : *shows == AsBlock || *shows == AsLayer) *shows = 0x10000;
	}
	changeBoth();
	VRAM_B_CR = VRAM_ENABLE | VRAM_B_MAIN_SPRITE_0x06420000;
	VRAM_C_CR = VRAM_ENABLE | VRAM_C_SUB_BG_0x06200000;
#if QUICK_SWAP
	VRAM_H_CR = VRAM_ENABLE;           // (draw2d.cpp StoreAt)
#else
	VRAM_H_CR = VRAM_ENABLE | VRAM_H_SUB_BG_EXT_PALETTE;
#endif
	VRAM_I_CR = was.bankI;
	REG_BG3CNT = was.layer[0]; REG_BG3CNT_SUB = was.layer[1];
	on = false;
	if (paged) pageOver();
	else {
		memcpy(BG_PALETTE_SUB, colourWas, sizeof colourWas);
		REG_BLDCNT = was.mix[0]; REG_BLDCNT_SUB = was.mix[1]; REG_BLDALPHA = was.how; REG_POWERCNT = was.power;
		if (homePaperOn()) homePaperAgain();
		else {
			BG_PALETTE[0] = was.first;
			if (REG_DISPCNT == 0x10000) REG_DISPCNT = was.shows[0];
			if (REG_DISPCNT_SUB == 0x10000) REG_DISPCNT_SUB = was.shows[1];
			irqSet(IRQ_VBLANK, vBlankHandler);
		}
	}
	if (!counted) irqDisable(IRQ_VBLANK);
	leaveCriticalSection(irq);
	away();
}
#endif
