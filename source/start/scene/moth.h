// The moth answers a touch: asleep on the letters, on its way, in the air. Whole numbers only, no library; by chance nothing.
// Nobody touches: mothPen and mothStep leave everything to the scene, dot for dot.
#pragma once
#include "porch.h"
typedef struct { s16 at, x, y; } MothKey;
typedef struct {
	u8 mode, taps, answer, answers;         // what it does (moth.c); how often it was touched asleep; which of its answers, how many so far
	u8 mine, still, asked, tugs;            // the pen is on it; for how long the pen has not moved; it was round this pen already; tugs in vain
	s16 clock, answerAt, held, aside;       // refreshes in this mode, since the answer began, the pen on it; how far it has moved on its letter
	s16 penX, penY, downAt;                 // the pen, both screens' dots
	s32 x, y;                               // where it is, 1/64
	s32 fromX, fromY; s16 fade, fades;      // it comes over from there
	s32 pushX, pushY, goX, goY;             // thrown out of its way
	s16 loop, wide; s8 turns, away;         // the loop on top: refreshes left, how wide, which way round
	s32 j; s16 late;                        // where in its flight, 1/256
	u8 keys; MothKey key[8];
	s16 dustAt; s32 dustX, dustY;           // the dots it lost
	u8 sound, stage, seen, size;            // asked for this refresh; in the air: as usual, staying about, the last way; it is on the lower screen
} Moth;
typedef struct { int n, t, left, flies, knobX, knobY, byHand, taken; const Start *s; int seatX, seatY; } MothKnows;   // t: since the light; left: refreshes to the scene's own pull, big if not known; flies: the camera sets out in so many, big if not known; taken: somebody has the string
typedef struct { s32 x, y; int pose, tilt, look, up, arms, turn, size, dark; } MothSeen;
void mothBegin(Moth *m);
int mothPen(Moth *m, int down, int x, int y, int knob);         // knob: how far the pen is from the knob, dots squared. 1: the pen is the moth's
int mothStep(Moth *m, const MothKnows *k, MothSeen *o);         // 1: it is drawn as said there; 0: the scene draws it
int mothGrip(const Moth *m, int *x, int *y);                    // it has the string: where it wants the knob, dots off its rest
int mothComes(const Moth *m);                                   // it is on its way to pull: the scene waits with its own pull
