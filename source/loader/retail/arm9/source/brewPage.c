/*
 * The page at the start of a Mega Drive or Super Nintendo game that has something to say about its save (home_brewsave.h, brewSaveAsk). Its words, and
 * where they stand: tools/brewwords.py.
 *
 * It lies on the lower screen, on the scene's own paper, when the beads have left it: the icon is laid out above meanwhile, and stands there until the
 * player has answered. The scene has that screen's BG3 and banks H and I, which show up everywhere among its backgrounds, so the page is made of what
 * the scene does not use there: twelve sprites side by side, bank D (nobody else needs it before the second program is put there) and the first sprite
 * colours. Without a scene both screens are white, and so is the paper.
 * The answers work by the pen too, where their words stand.
 */
#ifdef HOME_KEEPER
#include <nds.h>
#include "tonccpy.h"
#include "waitScene.h"
#include "home_brewsave.h"
#include "../../waitscene/waitscene.h"
#include "brewPageWords.h"

#define PAPER	6			// the lower paper's place among the scene's colours (wait.c, PAPER_LOW), on every dot of an empty screen
#define SCREEN	((vu32*)0x06200000)
#define DOTS	((vu16*)0x06600000)
#define SPRITES	12			// 64 x 64 each
#define STEPS	16			// pictures of a fade
#define PATIENCE 240		// so many pictures at most the beads are waited for

static u16 between(u16 a, u16 b, int part, int whole) {
	u16 c = 0;
	for (int k = 0; k < 15; k += 5) {
		const int from = a >> k & 31, to = b >> k & 31;
		c |= (from + (to-from)*part / whole) << k;
	}
	return c;
}

static void letters(const u8* line) {
	for (; *line != 255; line++) {
		const int y = line[1];
		int x = *line;
		for (line += 2; *line != 255; line++) {
			const u32 g = pageGlyph[*line];
			const u8* const dots = pageDots + (g & 4095);
			const int wide = g >> 12 & 15, high = g >> 16 & 15;
			for (int i = 0; i < wide*high; i++) {
				const int dot = dots[i >> 2] >> (i & 3)*2 & 3, px = x + (g >> 24 & 15) + i % wide, py = y + (g >> 20 & 15) + i / wide;
				if (dot) DOTS[((py / 64 * 4 + px / 64)*64 + py % 64 / 8 * 8 + px % 64 / 8)*16 + py % 8 * 2 + px % 8 / 4] |= dot << px % 4 * 4;
			}
			x += g >> 28;
		}
	}
}

static void fade(u16 paper, int step) {
	// what is seen of the scene is the paper only: a dark shade of it, as if printed on it
	const u16 ink = between(paper, 0, 25, 32);
	for (int i = 1; i <= 3; i++) SPRITE_PALETTE_SUB[i] = between(paper, ink, i*step, 3*STEPS);
}

static bool empty(void) {
	for (int i = 0; i < 0xC000/4; i++) if (SCREEN[i] != PAPER * 0x01010101) return false;
	return true;
}

// The dot for what the pen's chip has measured. The second processor sends that, but no dots: it never calls touchInit, which would also set the chip up
// anew before every game.
static int dot(int raw, int raw1, int raw2, int dot1, int dot2) {
	return raw1 == raw2 ? -1 : dot1 + (raw - raw1)*(dot2 - dot1) / (raw2 - raw1);
}

// Which answer the pen is on; 0: none
static int under(int what) {
	touchPosition pen;
	touchRead(&pen);
	const int x = dot(pen.rawx, PersonalData->calX1, PersonalData->calX2, PersonalData->calX1px, PersonalData->calX2px);
	const int y = dot(pen.rawy, PersonalData->calY1, PersonalData->calY2, PersonalData->calY1px, PersonalData->calY2px);
	for (int i = 0; i < 2; i++) {
		const u8* const box = pageTouch[what - 1][i];
		if (x >= box[0] && x <= box[1] && y >= box[2] && y <= box[3]) return i + 1;
	}
	return 0;
}

bool brewPage(int what) {
	static const u8* const pages[] = { [BSV_ASK_BESIDE] = ASK_BESIDE, [BSV_ASK_EMPTY] = ASK_EMPTY, [BSV_ASK_NONE] = ASK_NONE };
	const bool scene = waitAliveAt(WAIT_CODE);
	const u32 shown = REG_DISPCNT_SUB;
	const u16 power = REG_POWERCNT, bright = REG_MASTER_BRIGHT_SUB, behind = BG_PALETTE_SUB[0];
	u16 colours[3], sprites[128*4];
	u32 old = ~0, held, now;
	int from = 0, on = 0, answer = 0;		// the answer the pen came down on, the one it is on; 1: no, 2: yes
	bool down = false;

	waitSceneAsks(true);
	for (int i = 0; scene && i < PATIENCE && !empty(); i++) swiWaitForVBlank();

	const u16 paper = scene ? BG_PALETTE_SUB[PAPER] : 0x7FFF;
	for (int i = 0; i < 3; i++) colours[i] = SPRITE_PALETTE_SUB[1 + i];
	tonccpy(sprites, OAM_SUB, sizeof(sprites));
	for (int i = 0; i < 128; i++) {
		OAM_SUB[i*4 + 1] = ATTR1_SIZE_64 | (i & 3)*64;
		OAM_SUB[i*4 + 2] = i*2048/64;
		OAM_SUB[i*4] = i < SPRITES ? ATTR0_COLOR_16 | ATTR0_SQUARE | i/4*64 : ATTR0_DISABLED;
	}
	VRAM_D_CR = VRAM_ENABLE | VRAM_D_SUB_SPRITE;	// (libnds has put it there already, and it is empty)
	letters(pages[what]);
	fade(paper, 0);

	swiWaitForVBlank();
	if (scene) REG_DISPCNT_SUB = shown | DISPLAY_SPR_ACTIVE | DISPLAY_SPR_1D | DISPLAY_SPR_1D_SIZE_64;
	else {
		BG_PALETTE_SUB[0] = paper;
		REG_DISPCNT_SUB = MODE_0_2D | DISPLAY_SPR_ACTIVE | DISPLAY_SPR_1D | DISPLAY_SPR_1D_SIZE_64;
		REG_POWERCNT = power | POWER_ALL_2D | POWER_SWAP_LCDS;
		REG_MASTER_BRIGHT_SUB = 0;
	}

	// A key or a pen that is down before the whole page stands is no answer to it.
	for (int step = 1; step <= STEPS; step++) {
		swiWaitForVBlank();
		fade(paper, step);
	}
	const u32 yes = what == BSV_ASK_BESIDE ? KEY_X : 0, no = KEY_A | KEY_B | KEY_START;
	do {
		swiWaitForVBlank();
		scanKeys();
		held = keysHeld();
		old &= held;
		now = held & ~old;
		if (now & KEY_TOUCH) {
			on = under(what);
			if (!down) from = on;
		} else if (down && on == from) answer = on;		// lifted where it came down
		down = now & KEY_TOUCH;
		if (now & yes) answer = 2;
		if (now & no) answer = 1;			// (both at once: his progress stays)
	} while (!answer);

	waitSceneAsks(false);
	for (int step = STEPS; step-- > 0;) {
		swiWaitForVBlank();
		fade(paper, step);
	}
	swiWaitForVBlank();
	REG_DISPCNT_SUB = shown;
	if (!scene) {
		REG_POWERCNT = power;
		REG_MASTER_BRIGHT_SUB = bright;
		BG_PALETTE_SUB[0] = behind;
	}
	for (int i = 0; i < 3; i++) SPRITE_PALETTE_SUB[1 + i] = colours[i];
	tonccpy(OAM_SUB, sprites, sizeof(sprites));
	for (int i = 0; i < SPRITES*2048/2; i++) DOTS[i] = 0;
	return answer == 2;
}
#endif
