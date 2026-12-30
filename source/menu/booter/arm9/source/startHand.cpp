#ifdef START_HAND
#include "startHand.h"
#ifdef START_PEN_LOG
#include <string.h>
#endif
#ifdef START_PICTURE
#include "start_picture.h"
#endif

#define ITCM_ARM __attribute__((section(".itcm"), target("arm"), noinline, used, externally_visible, optimize("no-tree-loop-distribute-patterns")))
#define ARM9_GOES_TO (*(vu32 *)0x02FFFE24)	// the helper's ARM7 puts the next piece of ARM9 code here
#define ARM9_STARTS  (*(vu8 *)0x02FFFDFB)	// and 1 here when the menu is loaded
#define CLEAR_TO 0x02FF4000			// as the helper
#define KEEPS 5					// the menu's four programs, and the scene's place if there is one
#define RANGES (KEEPS + 1)

struct Hand {
	u32 from[RANGES], to[RANGES];		// what is still to be cleared
	u32 range;
	u32 shown;
	u32 scene;				// START_PICTURE: START_HAND_..., startHand.h
	u32 calm[2], step;			// START_HAND_CALM: the colours of the two engines, out of black
	u32 picture, probe;			// or out of a picture that stands: as soon as the menu is loaded up to here
	u16 was[2][256];			// its colours
	u32 mpu[13];				// what the protection unit and the caches were set to
#ifdef START_PEN
	int pen[3];				// down, x, y
	bool heard;				// the menu has music: the string and the moth are heard
	int penBy[2], penPlus[2];		// dots = (raw * by + plus) >> 19, for x and y; 0: no pen
#endif
};
#define hand (*(Hand *)0x01002000)		// behind the interrupt code of the library
#define HAND_STACK "0x01007F00"

extern "C" {
// 512 bytes of main memory. Not cached: about 400 bus cycles.
ITCM_ARM static void handClear(u32 *to) {
	asm volatile(
		"mov r2, #0\n mov r3, #0\n mov r4, #0\n mov r5, #0\n mov r6, #0\n mov r7, #0\n mov r8, #0\n mov r9, #0\n"
		".rept 16\n stmia %0!, {r2-r9}\n .endr\n" : "+r"(to) : : "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "memory");
}

#ifdef START_PICTURE
#define CP_GET(v, op) asm volatile("mrc p15, 0, %0, " op : "=r"(v))
#define CP_SET(op, v) asm volatile("mcr p15, 0, %0, " op : : "r"(v))
// The scene's place is cached while we are here, and nothing else.
ITCM_ARM static void handCaches(bool on) {
	u32 control, zero = 0, *const w = hand.mpu;
	if (on) {
		CP_GET(w[0], "c1, c0, 0");
		CP_GET(w[1], "c6, c0, 0"); CP_GET(w[2], "c6, c1, 0"); CP_GET(w[3], "c6, c2, 0"); CP_GET(w[4], "c6, c3, 0");
		CP_GET(w[5], "c6, c4, 0"); CP_GET(w[6], "c6, c5, 0"); CP_GET(w[7], "c6, c6, 0"); CP_GET(w[8], "c6, c7, 0");
		CP_GET(w[9], "c2, c0, 0"); CP_GET(w[10], "c2, c0, 1"); CP_GET(w[11], "c3, c0, 0"); CP_GET(w[12], "c5, c0, 2");
	}
	for (u32 set = 0; set < 4; set++) for (u32 i = 0; i < 32; i++) CP_SET("c7, c14, 2", set << 30 | i << 5);
	CP_SET("c7, c10, 4", zero);
	CP_GET(control, "c1, c0, 0");
	control &= ~0x1005;
	CP_SET("c1, c0, 0", control);
	CP_SET("c7, c5, 0", zero);
	CP_SET("c7, c6, 0", zero);
	if (on) {
		CP_SET("c6, c0, 0", 0x3F);			// everything
		CP_SET("c6, c1, 0", PORCH_PLACE | 17 << 1 | 1);	// 256 KB
		CP_SET("c6, c2, 0", zero); CP_SET("c6, c3, 0", zero); CP_SET("c6, c4, 0", zero);
		CP_SET("c6, c5, 0", zero); CP_SET("c6, c6, 0", zero); CP_SET("c6, c7, 0", zero);
		CP_SET("c2, c0, 0", 2); CP_SET("c2, c0, 1", 2); CP_SET("c3, c0, 0", 2);
		CP_SET("c5, c0, 2", 0x33); CP_SET("c5, c0, 3", 0x33);
		CP_SET("c1, c0, 0", control | 0x1005);
	} else {
		CP_SET("c6, c0, 0", w[1]); CP_SET("c6, c1, 0", w[2]); CP_SET("c6, c2, 0", w[3]); CP_SET("c6, c3, 0", w[4]);
		CP_SET("c6, c4, 0", w[5]); CP_SET("c6, c5, 0", w[6]); CP_SET("c6, c6, 0", w[7]); CP_SET("c6, c7, 0", w[8]);
		CP_SET("c2, c0, 0", w[9]); CP_SET("c2, c0, 1", w[10]); CP_SET("c3, c0, 0", w[11]); CP_SET("c5, c0, 2", w[12]); CP_SET("c5, c0, 3", w[12]);
		CP_SET("c1, c0, 0", w[0]);
	}
}
#endif

#ifdef START_PICTURE
enum { Late = 16 };				// steps out of a picture
#define NOT_YET 0x5941574F			// 'OWAY', until the ARM7 writes over it
// One step of it, in the blank: the pictures' colours, and the sprites of the word below the logo.
ITCM_ARM static void handLate(void) {
	const u32 step = ++hand.step;
	for (u32 e = 0; e < 2; e++) for (u32 i = 0; i < 256; i++) {
		const u32 a = hand.was[e][i], b = hand.calm[e];
		u32 c = 0;
		for (u32 k = 0; k < 15; k += 5) c |= ((a >> k & 31) * (Late - step) + (b >> k & 31) * step) >> 4 << k;
		((vu16 *)0x05000000)[512 * e + i] = c;
	}
	for (u32 i = 0; i < 2; i++) ((vu16 *)0x07000000)[4 * i + 2] = (((vu16 *)0x07000000)[4 * i + 2] & 0xFFF) | (15 - (15 * step >> 4)) << 12;
	if (step == Late) {
		REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
		REG_BLDCNT = 0;
	}
}
#endif

#ifdef START_PEN
// Is the pen down, and on which dot? Up, or nothing known: x and y stay as they are.
ITCM_ARM u32 handPen(int *x, int *y) {
	const u32 word = *(vu32 *)START_PEN_WORD;
	if (word >> 30 != 3 || !hand.penBy[0] || !hand.penBy[1]) return 0;
	const int px = ((int)(word & 0xFFF) * hand.penBy[0] + hand.penPlus[0]) >> 19, py = ((int)(word >> 12 & 0xFFF) * hand.penBy[1] + hand.penPlus[1]) >> 19;
	*x = px < 0 ? 0 : px > 255 ? 255 : px;
	*y = py < 0 ? 0 : py > 191 ? 191 : py;
	return 1;
}

// A sound, begun by the ARM7 within a refresh. Of two in the same refresh only the first. timer: SOUNDxTMR, above it SOUNDxPNT.
ITCM_ARM void handSound(u32 channel, const void *from, u32 timer, u32 words, u32 cnt) {
	vu32 *const box = (vu32 *)START_SOUND_BOX;
	if (box[0]) return;
	u32 zero = 0;				// the samples lie in the cached place, and the ARM7 reads memory: all 4 KB of the cache, written back
	for (u32 set = 0; set < 4; set++) for (u32 i = 0; i < 32; i++) asm volatile("mcr p15, 0, %0, c7, c10, 2" : : "r"(set << 30 | i << 5));
	asm volatile("mcr p15, 0, %0, c7, c10, 4" : : "r"(zero));
	box[1] = (u32)from;
	box[2] = timer;
	box[3] = words;
	box[4] = cnt & ~BIT(31);
	box[0] = channel + 1;
}
#endif

#ifdef START_PEN_LOG
// For an emulator: a line of its log at every step, and one when the menu starts.
ITCM_ARM static void handLog(const char *line, u32 a, u32 b) {
	register u32 r0 asm("r0") = a, r1 asm("r1") = b;
	asm volatile("str %2, [%3]" : : "r"(r0), "r"(r1), "r"(line), "r"(0x04FFFA18) : "memory");
}
#define LogStep ((char *)0x02003E00)		// it reads the line from main memory
#define LogGo ((char *)0x02003E80)
#endif

ITCM_ARM static void handTick(void) {
#ifdef START_PICTURE
	if (!hand.scene) return;
	const bool blank = REG_VCOUNT >= 192;
	// The first time it comes at any line: a picture begun late in the blank would still be written while it is shown
	if (blank && !hand.shown && (hand.scene != START_HAND_SCENE || REG_VCOUNT < 210)) {
		if (hand.scene == START_HAND_SCENE) {
#ifdef START_PEN
			hand.pen[0] = handPen(&hand.pen[1], &hand.pen[2]);
#endif
#ifdef START_PEN_LOG
#ifdef START_PEN
			handLog(LogStep, *(vu32 *)START_PEN_WORD, hand.pen[0] << 16 | hand.pen[1] << 8 | hand.pen[2]);
#else
			handLog(LogStep, 0, 0);
#endif
#endif
#ifdef START_PEN
			PORCH_HEAD->pen(hand.pen[0], hand.pen[1], hand.pen[2]);
#endif
			PORCH_HEAD->step();
#ifdef START_PEN
			u32 sound[4];
			const u32 channel = PORCH_HEAD->says(sound);	// it belongs to the picture that is shown next: the ARM7 begins it 64 lines before
			if (channel && hand.heard) handSound(channel - 1, (const void *)sound[0], sound[1], sound[2], sound[3]);
#endif
		}
		else if (hand.picture) { if (hand.picture == 2 && hand.step < Late && (hand.step || *(vu32 *)hand.probe != NOT_YET)) handLate(); }
		else if (hand.step < START_CALM_STEPS) {
			hand.step++;
			for (u32 e = 0; e < 2; e++) {
				u32 c = 0;
				for (u32 k = 0; k < 15; k += 5) c |= ((hand.calm[e] >> k & 31) * hand.step >> 3) << k;
				((vu16 *)0x05000000)[512 * e] = c;
			}
		}
	}
	hand.shown = blank;
#endif
}

ITCM_ARM void handWork(u32 loading, u32 self) {
#ifdef START_PICTURE
	if (hand.scene == START_HAND_SCENE) handCaches(true);
	if (hand.picture && loading) {			// the ARM7 begins with the menu's first program: it is far from there
		*(vu32 *)hand.probe = NOT_YET;
		hand.picture = 2;
	}
#endif
	while (loading ? ARM9_STARTS != 1 : ARM9_GOES_TO == self) {
		handTick();
		if (loading && hand.range < RANGES && ARM9_STARTS != 1) {		// again: a picture of the scene takes a while
			u32 &at = hand.from[hand.range];
			if (at < hand.to[hand.range]) { handClear((u32 *)at); at += 512; } else hand.range++;
		}
	}
#ifdef START_PICTURE
	if (hand.scene == START_HAND_SCENE) {
		if (loading) PORCH_HEAD->keep();
		handCaches(false);
	}
	if (hand.picture && loading) while (hand.step < Late) {		// a fast card: two blanks at the most
		while (REG_VCOUNT >= 192 && hand.shown);
		while (REG_VCOUNT < 192);
		hand.shown = 1;
		if (hand.step < Late / 2 - 1) hand.step = Late / 2 - 1; else hand.step = Late - 1;
		handLate();
	}
#endif
#ifdef START_PEN_LOG
	if (loading) handLog(LogGo, 0, 0);
#endif
	((void (*)(void))ARM9_GOES_TO)();
}

// Where the helper's ARM9 goes from its second step, and in the third, while the ARM7 loads.
ITCM_ARM __attribute__((naked)) void handBetween(void) { asm("ldr sp, =" HAND_STACK "\n mov r0, #0\n adr r1, handBetween\n b handWork\n .ltorg"); }
ITCM_ARM __attribute__((naked)) void handLoading(void) { asm("ldr sp, =" HAND_STACK "\n mov r0, #1\n b handWork\n .ltorg"); }
}

// The menu's four programs, each from the first to behind the last of its 512 bytes.
static void programs(const u8 *header, u32 from[4], u32 to[4]) {
	static const u16 At[4][2] = {{0x28, 0x2C}, {0x38, 0x3C}, {0x1C8, 0x1CC}, {0x1D8, 0x1DC}};
	for (int i = 0; i < 4; i++) {
		from[i] = *(const u32 *)(header + At[i][0]) & ~511;
		to[i] = (*(const u32 *)(header + At[i][0]) + *(const u32 *)(header + At[i][1]) + 511) & ~511;
	}
}

#ifdef START_PICTURE
bool startHandRoom(const u8 *header) {
	u32 from[4], to[4];
	programs(header, from, to);
	for (int i = 0; i < 4; i++) if (from[i] < PORCH_PLACE + PORCH_ALL_BYTES && to[i] > PORCH_PLACE) return false;
	return true;
}
#endif

#ifdef START_PICTURE
void startHandCalm(u16 upper, u16 lower, int from) {
	hand.calm[0] = upper;
	hand.calm[1] = lower;
	if (from == START_CALM_THERE) hand.step = START_CALM_STEPS;
	if (from == START_CALM_PICTURE) {
		for (int i = 0; i < 256; i++) {
			hand.was[0][i] = BG_PALETTE[i];
			hand.was[1][i] = BG_PALETTE_SUB[i];
		}
		REG_BLDCNT = BLEND_DST_BG3 | BLEND_DST_BACKDROP;	// what a see-through sprite lies over
		hand.picture = 1;
	}
	if (from != START_CALM_BLACK) return;
	irqDisable(IRQ_VBLANK);				// the text's own drawing
	while (REG_VCOUNT != 192);
	REG_POWERCNT |= POWER_SWAP_LCDS;		// the first engine above
	BG_PALETTE[0] = BG_PALETTE_SUB[0] = 0;
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;	// an engine without a layer shows its first colour
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
}
#endif

#ifdef START_PEN
extern "C" const u32 startPenCode[], startPenCodeEnd[];		// startPen.s
#define PEN_CODE 0x0600A100	// the helper's settings of the touch controller for the emulator no$gba (NDSTouchscreenMode): never run
#define PEN_ROOM 512
#define PEN_ROOM_SUM 0x6D3A8849
#define PEN_CALL (0xF800F000 | (PEN_CODE - 0x060087DC) >> 12 & 0x7FF | ((PEN_CODE - 0x060087DC) >> 1 & 0x7FF) << 16)	// thumb: bl

// The pen's part of the helper. Not what is expected there: no pen, and everything else goes on.
static bool penInto(u32 *helper, u32 bytes, bool heard) {
	u32 &loop = helper[(0x060087D8 - 0x06008000) / 4], *const room = helper + (PEN_CODE - 0x06008000) / 4, sum = 0;
	*(vu32 *)(START_PEN_WORD + 0x0A000000) = *(vu32 *)(START_SOUND_BOX + 0x0A000000) = 0;		// past our cache
	hand.pen[0] = hand.pen[1] = hand.pen[2] = hand.penBy[0] = hand.penBy[1] = 0;
	if (bytes < PEN_CODE - 0x06008000 + PEN_ROOM || (startPenCodeEnd - startPenCode) * 4 > PEN_ROOM) return false;
	for (int i = 0; i < PEN_ROOM / 4; i++) sum = (sum << 5 | sum >> 27) + room[i];
	if (loop != 0x88104659 || sum != PEN_ROOM_SUM) return false;	// mov r1, fp; ldrh r0, [r2]: the card is busy, look again

	// the console's own two crosses, as libnds takes them
	const auto &p = *PersonalData;
	const int raw[2][2] = {{p.calX1, p.calX2}, {p.calY1, p.calY2}}, dot[2][2] = {{p.calX1px, p.calX2px}, {p.calY1px, p.calY2px}};
	for (int i = 0; i < 2; i++) if (raw[i][0] == raw[i][1]) return false;
	for (int i = 0; i < 2; i++) {
		const int by = ((dot[i][1] - dot[i][0]) << 19) / (raw[i][1] - raw[i][0]);
		hand.penBy[i] = by;
		hand.penPlus[i] = (by - ((raw[i][0] + raw[i][1]) * by - ((dot[i][0] + dot[i][1]) << 19))) / 2;
	}
	for (int i = 0; i < startPenCodeEnd - startPenCode; i++) room[i] = startPenCode[i];
	loop = PEN_CALL;
	u32 &quiet = helper[(0x0600957C - 0x06008000) / 4];		// its ARM7 switches the sound off (strh to SOUNDCNT): a string pulled this early has to be heard
	hand.heard = heard && quiet == 0x801AD1F8;
	if (hand.heard) quiet = 0x46C0D1F8;
	return true;
}
#endif

bool startHandInto(u32 *helper, u32 bytes, const u8 *header, int scene, bool heard) {
	const struct { u32 at, was, is; } words[] = {
		// after its second ARM9 step (memory regions); after its first our memory is still switched off by the reset
		{0x0600AAF4, 0x02FFFE04, (u32)handBetween},
		{0x0600AAF8, 0xE59FF018, (u32)&ARM9_GOES_TO},
		{0x0600AAE0, 0xE58A0000, 0xE1A00000},
		{0x0600AAE4, 0xE28A1020, 0xE1A01000},		// mov r1, r0
		{0x060082D4, 0xE1D230B6, 0xE51FF004},		// the third: ldr pc, [pc, #-4]
		{0x060082D8, 0xE35300BF, (u32)handLoading},
		{0x06009C5C, 0x023F4000, 0x02004400 - 0xC00000},	// its ARM7 clears 1 KB; the rest is ours
		// with something on the screens only, from here on
		{0x06008190, 0xE5801240, 0xE1A00000},		// the video blocks stay as they are, and the screens' order
		{0x0600819C, 0xE5C32140, 0xE1A00000}, {0x060081A0, 0xE5C32141, 0xE1A00000}, {0x060081A4, 0xE5C32143, 0xE1A00000},
		{0x060081A8, 0xE5C32144, 0xE1A00000}, {0x060081AC, 0xE5C32145, 0xE1A00000}, {0x060081B0, 0xE5C32146, 0xE1A00000},
		{0x060081B4, 0xE5C32148, 0xE1A00000}, {0x060081B8, 0xE5C32149, 0xE1A00000}, {0x060081BC, 0xE1C670B4, 0xE1A00000},
	};
	const int count = scene ? sizeof words / sizeof *words : 7;
	for (int i = 0; i < count; i++) {
		const auto &w = words[i];
		if (w.at - 0x06008000 >= bytes || helper[(w.at - 0x06008000) / 4] != w.was) return false;
	}

	// what the menu is loaded to stays out: its four programs, in the order of their places
	u32 from[KEEPS], to[KEEPS];
	programs(header, from, to);
	from[4] = to[4] = CLEAR_TO;
#ifdef START_PICTURE
	if (scene == START_HAND_SCENE) { from[4] = PORCH_PLACE; to[4] = PORCH_PLACE + PORCH_ALL_BYTES; }
#endif
	for (int i = 0; i < KEEPS; i++) for (int j = i + 1; j < KEEPS; j++) if (from[j] < from[i]) {
		const u32 f = from[i], t = to[i];
		from[i] = from[j]; to[i] = to[j]; from[j] = f; to[j] = t;
	}
	u32 at = 0x02004400;
	for (int i = 0; i < RANGES; i++) {
		hand.from[i] = at;
		hand.to[i] = i < KEEPS && from[i] < CLEAR_TO ? from[i] : CLEAR_TO;
		if (i < KEEPS && to[i] > at) at = to[i];
	}
	hand.range = hand.shown = hand.step = 0;
#ifdef START_PICTURE
	hand.picture = 0;
	hand.probe = *(const u32 *)(header + 0x28) + (*(const u32 *)(header + 0x2C) / 25 * 23 & ~511);	// 92 of 100 of the first program, which is nearly all
#endif
	hand.scene = scene;
#ifdef START_PEN_LOG
	strcpy(LogStep + 0x0A000000, "T9 step %r0% %r1% clock %totalclks%");
	strcpy(LogGo + 0x0A000000, "T9 go %r0% %r1% clock %totalclks%");
#endif
	for (int i = 0; i < count; i++) helper[(words[i].at - 0x06008000) / 4] = words[i].is;
#ifdef START_PEN
	if (scene == START_HAND_SCENE && header[0x1BF] & 1) penInto(helper, bytes, heard);	// that bit: the touch controller stays as it is
#endif
	return true;
}

#endif
