#include "page.h"
#include "tileOwn.h"
#include "pagePaper.h"
#include <calico.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include "porch.h"
#include "startLetters.h"

// Video memory below. The pages: banks A and B in one row from 0x06000000, E their sprites. The porch: D its layers (0x06020000), B its sprites (0x06420000).
// So only one of them can be there at a time. What stands or moves over the change is a photograph: bank C, and D for a page that comes up.
namespace {
constexpr int Steps = 16, Way = 20, Fetched = PORCH_FETCHED;
Start start;
volatile PageLower lower = PageLower::Tiles;
volatile bool shown, dark, making, held, falls, whole; volatile int bright = -Steps, step, edge, lit, target;
alignas(32) u32 behind[0x20000 / 4];                   // bank B as the pages left it
alignas(8) u8 stack[6 * 1024]; Thread scene;

void picture(int block, int y) {                       // one photograph on the whole lower screen, from its line y on
	DMA0_CR = 0; REG_BLDCNT = 0; REG_BG3CNT = BG_PRIORITY(0) | BG_BMP_BASE(block) | BG_BMP16_256x256;
	REG_BG3PA = REG_BG3PD = 256; REG_BG3PB = REG_BG3PC = 0; REG_BG3X = 0; REG_BG3Y = y * 256; REG_DISPCNT = MODE_5_2D | DISPLAY_BG3_ACTIVE;
}
struct { u32 screen, from, to, how; u16 back, mix; } asShown;      // what the porch's picture has set of all that picture() changes
int pageBlock(void) { return falls ? 0 : 8; }          // C at 0x06000000, D at 0x06020000
void cut(void) {                                       // the line before the page's upper edge
	while (!(REG_DISPSTAT & DISP_IN_HBLANK)) {}
	const int y = REG_VCOUNT + 1 - edge; if (y >= 0 && REG_VCOUNT < 191) picture(pageBlock(), y);
}
void moves(void) {
	if (!step) { if (falls) VRAM_C_CR = VRAM_ENABLE | VRAM_C_MAIN_BG_0x06000000; else { VRAM_A_CR = VRAM_B_CR = VRAM_ENABLE; VRAM_C_CR = VRAM_ENABLE | VRAM_C_MAIN_BG_0x06000000; VRAM_D_CR = VRAM_ENABLE | VRAM_D_MAIN_BG_0x06020000; } }
	++step; const int t = falls ? step : Way - step; edge = (192 * t * t + Way * Way / 2) / (Way * Way);
	lcdSetVCountCompare(false, 0);
	if (step == Way) {
		VRAM_C_CR = VRAM_ENABLE;
		if (falls) { lower = PageLower::Porch; porchLight(target, 1); }
		else { VRAM_D_CR = VRAM_ENABLE; VRAM_A_CR = VRAM_ENABLE | VRAM_A_MAIN_BG_0x06000000; VRAM_B_CR = VRAM_ENABLE | VRAM_B_MAIN_BG_0x06020000; tilesRegisters(); tilesAway(false); lower = PageLower::Tiles; }
		return;
	}
	if (!falls) picture(0, 0);                         // the porch as it stood
	if (edge) lcdSetVCountCompare(true, edge - 1); else picture(pageBlock(), 0);
}
void blank(void) {
	const int at = REG_VCOUNT; const bool intime = at >= 192 && at < 225;      // kept waiting: rather the same picture again than one that changes while it is drawn
	const bool cuts = lower == PageLower::Moves && falls;
	if (intime && !making && !held) {
		porchShow(); if (lower == PageLower::Porch && lit < target) lit = lit + 4 < target ? lit + 4 : target;
		if (cuts) asShown = {REG_DISPCNT, DMA0_SRC, DMA0_DEST, DMA0_CR, REG_BG3CNT, REG_BLDCNT};
	} else if (cuts && step) { DMA0_CR = 0; REG_BG3CNT = asShown.back; REG_BLDCNT = asShown.mix; REG_DISPCNT = asShown.screen; DMA0_SRC = asShown.from; DMA0_DEST = asShown.to; DMA0_CR = asShown.how; }      // the same one again above the page
	if (intime && lower == PageLower::Moves) moves();
	const int to = shown ? 0 : -Steps; if (bright < to) bright = bright + 1; else if (bright > to) bright = bright - 1;
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0x8000 | (dark ? Steps : -bright);
	tilesBlank();
	if (lower == PageLower::Waits) REG_DISPCNT = (REG_DISPCNT & ~(3 << 16 | 3 << 18)) | 2 << 16 | 2 << 18;      // bank C as it is; the layers go on being made behind it
}
int living(void *) {                                   // the picture after the one that is shown, whatever the main thread waits for
	for (;;) { threadWaitForVBlank(); if (!held) { making = true; porchNext(); making = false; } }
	return 0;
}
void photograph(int bank) {                            // of the next picture of the lower screen, as its layers make it
	vu8 *const cr = bank == 2 ? &VRAM_C_CR : &VRAM_D_CR; swiWaitForVBlank(); *cr = VRAM_ENABLE;
	REG_DISPCAPCNT = DCAP_ENABLE | DCAP_MODE(DCAP_MODE_A) | DCAP_SRC_A(DCAP_SRC_A_COMPOSITED) | DCAP_SIZE(DCAP_SIZE_256x192) | DCAP_BANK(bank);
	do swiWaitForVBlank(); while (REG_DISPCAPCNT & DCAP_ENABLE);
	vu32 *const p = (vu32 *)(0x06800000 + bank * 0x20000); for (int i = 0; i < 256 * 96; i++) p[i] = p[i] | 0x80008000;
}
void porchBanks(void) { VRAM_A_CR = VRAM_ENABLE; VRAM_B_CR = VRAM_ENABLE | VRAM_B_MAIN_SPRITE_0x06420000; VRAM_D_CR = VRAM_ENABLE | VRAM_D_MAIN_BG_0x06020000; }
void lay(int light) { held = true; porchLight(lit = light, 0); porchUpperOnly(0); whole = true; held = false; }
void unlay(void) { held = true; porchUpperOnly(1); DMA0_CR = 0; whole = false; VRAM_D_CR = VRAM_ENABLE; held = false; }

// ---- the railing: four sprites of 64 x 64, their first line at 128
u32 field[3][64 * 8 * 4]; int turn; char said[64] = "";
void words(u32 *f, int x, int top, const char *t) {
	for (; *t; t++) {
		const auto &l = letters[*t == '\1' ? 96 : *t >= ' ' && *t <= '~' ? *t - ' ' : 0]; if (x + l.wide > 256) return;
		for (int r = 0; r < LetterRows && top + r < 64; r++) for (int k = 0; k < l.wide; k++) if (l.row[r] >> k & 1) { const int px = x + k, y = top + r; f[(px >> 6) * 512 + (y >> 3) * 64 + (px >> 3 & 7) * 8 + (y & 7)] |= 7u << 4 * (px & 7); }
		x += l.wide;
	}
}
int wide(const char *t) { int x = 0; for (; *t; t++) x += letters[*t >= ' ' && *t <= '~' ? *t - ' ' : 0].wide; return x; }
} // namespace

void pageInit(void) {
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0x8000 | Steps; lcdMainOnBottom(); REG_DISPCNT = REG_DISPCNT_SUB = 0x10000; BG_PALETTE[0] = 0;
	VRAM_C_CR = VRAM_D_CR = VRAM_ENABLE; VRAM_H_CR = VRAM_ENABLE | VRAM_H_SUB_BG; VRAM_I_CR = VRAM_ENABLE | VRAM_I_SUB_SPRITE;
	porchStart(&start, (u16)((u32)time(nullptr) * 0x9E3779B1u >> 13 ^ REG_VCOUNT)); porchUpperOnly(1); porchBeginAt(&start, 467, 0x7FFF, 0x7FFF); porchWaits(1, 0); porchNext();
	threadPrepare(&scene, living, nullptr, &stack[sizeof stack], MAIN_THREAD_PRIO - 1); threadStart(&scene);
	irqSet(IRQ_VCOUNT, cut); irqEnable(IRQ_VCOUNT); irqSet(IRQ_VBLANK, blank); irqEnable(IRQ_VBLANK);
}
void pageShow(bool on) { shown = on; }
bool pageStands(void) { return bright == (shown ? 0 : -Steps) && lower != PageLower::Moves; }
void pageDark(bool on) { dark = on; }
PageLower pageLower(void) { return lower; }

void pageFalls(void (*drop)(void)) {
	if (lower != PageLower::Tiles) return;
	photograph(2); lower = PageLower::Waits; swiWaitForVBlank();
	drop(); swiWaitForVBlank(); tilesAway(true);
	const vu32 *const b = (vu32 *)0x06020000; for (unsigned i = 0; i < sizeof behind / 4; i++) behind[i] = b[i];
	porchBanks(); lay(0); swiWaitForVBlank(); swiWaitForVBlank();      // its first picture is on, behind the photograph
	falls = true; step = 0; lower = PageLower::Moves;
}
static void tilesBack(void) {
	unlay(); VRAM_A_CR = VRAM_ENABLE | VRAM_A_MAIN_BG_0x06000000; VRAM_B_CR = VRAM_ENABLE | VRAM_B_MAIN_BG_0x06020000;
	vu32 *const b = (vu32 *)0x06020000; for (unsigned i = 0; i < sizeof behind / 4; i++) b[i] = behind[i];
	tilesAgain(); swiWaitForVBlank(); tilesRegisters(); if (lower == PageLower::Waits) REG_DISPCNT = (REG_DISPCNT & ~(3 << 16)) | 2 << 16 | 2 << 18;      // still in the blank
	tilesAway(false);
}
void pageReturns(void) {
	if (lower != PageLower::Porch) return;
	photograph(2); lower = PageLower::Waits; swiWaitForVBlank(); tilesBack();
}
void pageRises(void) {
	if (lower != PageLower::Waits) return;
	swiWaitForVBlank(); swiWaitForVBlank(); photograph(3); tilesAway(true);      // its tiles come on a blank later than itself
	falls = false; step = 0; lower = PageLower::Moves;
}
void pagePorch(void) { if (lower != PageLower::Tiles) return; tilesAway(true); porchBanks(); lay(target); lower = PageLower::Porch; }
void pageTiles(void) {
	while (lower == PageLower::Moves) swiWaitForVBlank();
	if (lower == PageLower::Porch) { lower = PageLower::Tiles; if (tilesThere()) tilesBack(); else unlay(); }
	else if (lower == PageLower::Waits) { lower = PageLower::Tiles; tilesRegisters(); }
}

void pageLight(unsigned t) { target = (int)(t > 1000 ? 1000 : t) * Fetched / 1000; if (lower == PageLower::Porch) porchLight(target, 1); }
bool pageLit(void) { return whole && lit >= target; }
void pageWaits(bool unknown) { static int was = 1; const int how = unknown ? 1 | 2 : 1; if (how != was) porchWaits(was = how, 0); }
void pageSays(const char *left, const char *right, bool stop) {
	char now[64]; snprintf(now, sizeof now, "%.30s\n%.20s\n%d", left, right, stop); if (!strcmp(now, said)) return;
	strcpy(said, now); if (!*left && !*right && !stop) { porchLine(nullptr, 0); return; }
	u32 *const f = field[turn = (turn + 1) % 3]; memset(f, 0, sizeof field[0]); words(f, 24, 11, left);
	if (const int at = 240 - wide(right); *right && at > 24 + wide(left) + 6) words(f, at, 11, right);
	if (stop) words(f, 158, 54, "\1 Stop");
	porchLine(f, PORCH_STAYS);
}
// Both screens are black by brightness; from here on by colour, with the mark that a page of the menu leaves (universal/include/pagePaper.h): the menu then opens
// out of black instead of out of white, which behind a shut lid would be two seconds of light.
void pageLeave(void) {
	held = true; irqDisable(IRQ_VCOUNT); lcdSetVCountCompare(false, 0); irqSet(IRQ_VBLANK, [] {});
	while (REG_VCOUNT != 192);
	DMA0_CR = 0; REG_POWERCNT = 0x8203 | (REG_POWERCNT & 0xC); REG_DISPCNT = REG_DISPCNT_SUB = 0x10000; REG_BLDCNT = REG_BLDCNT_SUB = 0;
	BG_PALETTE[0] = BG_PALETTE_SUB[0] = 0; BG_PALETTE[1] = PAGE_MARK_MAIN; BG_PALETTE_SUB[1] = PAGE_MARK_SUB; BG_PALETTE[PAGE_KEEPS] = 0;
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
}
