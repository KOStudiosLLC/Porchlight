// wayPick.h : which start comes next. One that is made at the first attempt, and never the last one's kind of flight, nor its sleeper in its place.
#pragma once
#include "wayDice.h"
#include "waySlow.h"
static u32 wayLook(u16 number, u8 *sleeper) {
	u8 temper, seat; int kind[4], i;
	begins(number, &temper, &seat); for (i = 0; i < 4; i++) roll();         // its waking
	kinds(seat, kind); *sleeper = temper << 2 | seat; return kind[0] | kind[1] << 1 | kind[2] << 3 | kind[3] << 5;
}
static u16 wayNext(int last, u16 chance) {                                 // last: below 0 when nobody knows
	u8 was = 255, is; const u32 kind = last < 0 ? ~0u : wayLook(last, &was); int i;
	for (i = 0; i < 256; i++, chance += 40503)                         // odd: it meets every number
		if (!(waySlow[chance >> 3] >> (chance & 7) & 1) && wayLook(chance, &is) != kind && is != was) break;
	return chance;
}
