// wayDice.h : the dice of a start, as far as they decide what kind it is. way.c makes the start with them; boot.nds only looks ahead (wayPick.h).
#pragma once
typedef int64_t s64_;
static u32 dice;
static u32 roll(void) {
	u32 x = dice ? dice : 1;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return dice = x;
}
static int whole(int a, int b) { return a + (int)(((s64_)(b + 1 - a) * (roll() >> 8)) >> 24); }	// a to b
// weights in tenths, -1 ends the row
static int pick(const s16 *w) {
	s32 sum = 0; int i;
	for (i = 0; w[i] >= 0; i++) sum += w[i];
	s64_ t = (s64_)(roll() >> 8) * sum;
	for (i = 0; w[i + 1] >= 0; i++) { t -= (s64_)w[i] << 24; if (t < 0) return i; }
	return i;
}
enum { NearLeft, NearRight };                      // which side of the shade it goes up; it comes down at the other, behind the shade or before it
static const s16 four[] = { 10, 10, 10, 10, -1 };
static void begins(u16 number, u8 *temper, u8 *seat) {
	static const s16 seats[] = { 60, 20, 20, -1 }; int i;
	dice = number * 0x9E3779B1u + 0x6D2B79F5u; for (i = 0; i < 4; i++) roll();
	*temper = pick(four); *seat = pick(seats);
}
// after the four moments of its waking: which side of the lamp, what over the garden, from where to the moon, behind the lamp's shade or before it
static void kinds(int seat, int kind[4]) {
	static const s16 side[] = { 40, 40, -1 }, garden[] = { 30, 22, -1 }, wide[] = { 0, 20, 30, -1 }, last[] = { 30, 30, 20, -1 }, before[] = { 60, 40, -1 };
	kind[0] = seat == 2 ? NearRight : pick(side); kind[1] = pick(kind[0] == NearRight ? wide : garden); kind[2] = pick(last); kind[3] = pick(before);
}
