// blob.c : the scene as boot.nds carries it: one piece that stands at its own place in main memory (porchPlace.h), away from everything
// the menu is loaded to, and goes on from there while the rest of memory is cleared and the menu is read.
#include "porch.h"
#include "porchPlace.h"
#define PORCH_CLICK_SOUND
#include "porchClick.h"
#include "mothSounds.h"
extern u32 __bss_start[], __bss_end[];
static void beginAt(u32 number, int at) {
	u32 *p; for (p = __bss_start; p < __bss_end; p++) *p = 0;
	PORCH_HAND->number = number;
	porchStart(&PORCH_HAND->h.start, number);
	porchBeginAt(&PORCH_HAND->h.start, at, 0x7FFF, 0x7FFF);
}
static void begin(u32 number) { beginAt(number, 0); }
static void step(void) { porchStep(); }
static void keep(void) { porchKeep(&PORCH_HAND->h); porchTouchKeep(&PORCH_HAND->touch); PORCH_HAND->touchWord = TOUCH_WORD; PORCH_HAND->word = PORCH_WORD; PORCH_HAND->check = ~PORCH_WORD; }
// After a step: what the pen has made to sound, as the four registers of a channel (SOUNDxSAD; TMR and above it PNT; LEN; CNT without the
// start). 0: nothing, else the channel + 1. One a refresh: the string first, the moth's answer has time until the next. As the menu has it
// (startPicture.cpp): the click in its two halves on 15, the moth on 9 and 10 in turn.
static int says(u32 *r) {
	static u8 waits, turnabout; int back; const int loud = porchSounds(&back), chirp = porchChirp(), v = loud ? loud : back;
	if (chirp) waits = chirp;
	if (v) {
		const int from = loud ? 3610 : 5248, to = loud ? 5248 : ClickCount;
		r[0] = (u32)(clickSound + from); r[1] = 0x10000 - 16756991 / (ClickRate * (663 + v) / 790); r[2] = (to - from) / 2; r[3] = v | 64 << 16 | 2 << 27 | 1 << 29;
		return 15 + 1;
	}
	if (waits) {
		const int c = waits, sleeps = c == 5, loudness = sleeps ? MothSleepVolume[0] : MothTapVolume[c - 1]; waits = 0;
		r[0] = (u32)(sleeps ? MothSleep : MothTap); r[1] = 0x10000 - (sleeps ? MothSleepTimer[0] : MothTapTimer[c - 1]); r[2] = sleeps ? MothSleepWords : MothTapWords; r[3] = loudness >> 2 | 2 << 8 | 64 << 16 | 2 << 27 | 2 << 29;      // of 2047: a quarter of 511
		return ((turnabout ^= 1) ? 10 : 9) + 1;
	}
	return 0;
}
__attribute__((section(".head"), used)) const PorchHead head = { PORCH_WORD, begin, step, keep, clickSound, porchPen, says, beginAt, porchWaits, porchLight, porchLine };
