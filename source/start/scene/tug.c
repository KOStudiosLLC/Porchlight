// tug.c : see tug.h. The chain is a row of beads that keep their distance: each is thrown on by its own way and by its weight, then drawn to
// the one above it. Up and down is the switch's spring: chain comes out of the lamp and goes in again. The knob in the hand is where the hand is, as
// far as the chain lets it.
#include "tug.h"
#ifndef PORCH_HOST
#pragma GCC target ("arm")
#endif
enum { One = 256, Link = 6 * One, Rest = 102 * One, MouthX = 173 * One, MouthY = 157 * One, Lower = 236 * One, KnobDown = 15 * One };
enum { Weight = 1100, Lasts = 251, Even = 44, Heavy = 90 };                  // dots/256 a refresh and refresh; of 256: how much of its way a bead keeps when it is slow; how much it takes from its neighbours; how much straighter the knob draws the chain
enum { Follows = 20 * One, Gives = 26 * One, Slips = 92 * One };  // so far the knob stays under the hand; what the chain gives beyond at the most; here it slips from the hand
enum { Rests = 12 };                       // so many refreshes without a movement one could see, and it is not worked out any more until somebody comes
enum { ClickAt = 22 * One, ClickLeast = 12 * One, Enough = 9 * One };
static int root(u32 v) { u32 r = 0, b = v ? 1u << ((31 - __builtin_clz(v)) & ~1) : 0; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }
static int abs_(int v) { return v < 0 ? -v : v; }
static int least(int a, int b) { return a < b ? a : b; }
static int most(int a, int b) { return a > b ? a : b; }
static int within(int v, int m) { return v > m ? m : v < -m ? -m : v; }
static int length(int x, int y) { int k = 0; while (abs_(x) > 30000 || abs_(y) > 30000) { x /= 2; y /= 2; k++; } return root((u32)(x * x) + (u32)(y * y)) << k; }
static int middle(int a, int b, int c) { return most(least(a, b), least(most(a, b), c)); }
static int part(int a, int b, int c) { return (int)((long long)a * b / c); }        // a knob thrown to the bottom edge is more than 31 bits hold
static void toLength(Place *p, Place from, int dx, int dy, int l) {      // l from there, that way
	const int far = abs_(dx) < 2048 && abs_(dy) < 2048 ? dx * dx + dy * dy : 0;                // a bead is nearly always nearly right: then no root and no division, the same to a fiftieth of a dot
	const int q = l == Link && far > Link * (Link / 8 * 7) && far < Link * (Link / 8 * 9) ? 24576 - far / (Link * Link / 8192) : (l << 14) / (length(dx, dy) + 1); p->x = from.x + (dx * q >> 14); p->y = from.y + (dy * q >> 14);
}
static int beadsOut(int all) { const int k = (all + Link - 1) / Link; return k > TUG_BEADS ? TUG_BEADS : k; }

void tugBegin(Tug *s) { u8 *p = (u8 *)s; int i; for (i = 0; i < (int)sizeof *s; i++) p[i] = 0; s->armed = 1; s->turn = TUG_TURNS / 2; }

static void wake(Tug *s, int idle) {          // it hangs where the drawing has it: aside like a chain in the air, the lower the more
	int i;
	if (s->awake) return;
	s->awake = 1;
	for (i = 0; i < TUG_BEADS; i++) {
		const int up = i * Link, q = up < Rest ? (Rest - up) / 408 : 0;           // 0..64
		s->at[i].x = MouthX + part(idle, part(q * q, root(q << 8), 16), 64 * 64 * 8); s->at[i].y = MouthY + Rest - up; s->go[i].x = s->go[i].y = 0;
		s->seenX[i] = (s->at[i].x + 32) >> 6; s->seenY[i] = (s->at[i].y + 128) >> 8;
	}
}

void tugPull(Tug *s) { if (s->awake && s->armed) s->ghost = 1; }

void tugPen(Tug *s, int down, int x, int y) {
	const Place q = {x * One, y * One + Lower};
	if (!down) { if (s->up < 255) s->up++; if (s->up >= 2) { s->down = 0; s->slipped = 0; } return; }        // a pen that jumps for one refresh is still there
	if (!s->down) s->pen[0] = s->pen[1] = s->pen[2] = q;
	s->up = 0; if (s->down < 255) s->down++;
	s->pen[2] = s->pen[1]; s->pen[1] = s->pen[0]; s->pen[0] = q;
}

static int click(Tug *s, int speed) {         // how loud: the quicker the pull
	s->armed = 0; if (s->clicks < 255) s->clicks++;
	return within(34 + (speed * 15 >> 8), 127);
}
static void letGo(Tug *s, TugSeen *seen) {
	// chain that was pulled out quickly runs back into itself: a wave goes up it, to the side the hand was on
	static const s8 wave[TUG_BEADS] = {40, 34, 22, 4, -18, -40, -56, -64, -62, -52, -36, -16, 6, 26, 42, 50, 48, 38, 22, 6, 0, 0, 0, 0, 0, 0, 0};
	const int whip = part(within(s->out, 36 * One), least(s->quick, 9 * One), 36 * One) * (s->pen[0].x + s->hold.x < MouthX ? 1 : -1); int i;
	for (i = 0; i < TUG_BEADS; i++) s->go[i].x += whip * wave[i] / 64;
	s->held = 0; s->heldFor = 0; s->quick = 0;
	if (s->armed && s->out >= Enough) seen->click = click(s, s->out / 8);
	else if (s->out > 4 * One) seen->back = within(20 + (s->out >> 8) * 2, 90);
}

int tugStep(Tug *s, int idle, TugSeen *seen) {
	Place to[TUG_BEADS], was[TUG_BEADS]; int i, k, count, all; const Place pen = {middle(s->pen[0].x, s->pen[1].x, s->pen[2].x), middle(s->pen[0].y, s->pen[1].y, s->pen[2].y)};
	seen->click = seen->back = 0;
	// ---- the hand
	if (s->down && s->down < 4 && !s->held && !s->slipped) {
		wake(s, idle);
		{ const int dx = pen.x - s->at[0].x, dy = pen.y - (s->at[0].y + KnobDown), gx = s->pen[0].x - s->pen[2].x, gy = s->pen[0].y - s->pen[2].y;
		if (abs_(dx) < 34 * One && dy > -44 * One && dy < 42 * One) {
			// it lands already on its way to the side or up: a flick, the knob is only knocked
			if (s->down >= 2 && length(gx, gy) > 9 * One && gy < abs_(gx)) { s->go[0].x += within(gx * 3 / 4, 16 * One); s->go[1].x += gx / 3; s->go[2].x += gx / 5; s->slipped = 1; }
			else if (s->down == 3) { s->held = 1; s->heldFor = 0; s->hold.x = s->at[0].x - pen.x; s->hold.y = s->at[0].y - pen.y; }
		} else if (s->down == 1) { const int far = length(dx, dy) >> 8; s->go[0].x += (dx > 0 ? -1 : 1) * 40000 / (far + 60); s->slipped = 1; } }          // touched elsewhere: it only trembles
	} else if (s->held && !s->down) letGo(s, seen);
	if (!s->awake) return 0;
	if (s->down || s->held || s->ghost || idle) s->still = 0;
	else if (s->still >= Rests) return 1;                            // it hangs still: as it was drawn last
	for (i = 0; i < TUG_BEADS; i++) was[i] = s->at[i];
	const Place mouth = {MouthX + s->side, MouthY};
	s->outWas[2] = s->outWas[1]; s->outWas[1] = s->outWas[0]; s->outWas[0] = s->out;
	Place hand = {0, 0}; int taut = 0;
	if (s->held) {
		int far, pull;
		hand.x = pen.x + s->hold.x; hand.y = pen.y + s->hold.y; far = length(hand.x - mouth.x, hand.y - mouth.y); pull = far - Rest;
		if (s->heldFor < 255) s->heldFor++;
		if (pull > 0) {
			const int more = pull - Follows, want = more > 0 ? Follows + part(more, Gives, Gives + more) : pull; int speed;
			s->outGo = within(want - s->out, 18 * One); s->out += s->outGo; taut = 1;
			hand.x = mouth.x + part(hand.x - mouth.x, Rest + s->out, far); hand.y = mouth.y + part(hand.y - mouth.y, Rest + s->out, far);
			speed = (s->out - s->outWas[2]) / 3; s->quick = most(speed, s->quick * 63 / 64);
			if (s->armed && s->out >= ClickLeast && s->out + 2 * speed >= ClickAt) seen->click = click(s, speed);
			if (pull > Slips) { letGo(s, seen); s->slipped = 1; }
		}
	}
	if (s->ghost) {          // as in the film: five refreshes down, three held
		static const u8 way[8] = {0, 2, 7, 14, 20, 24, 24, 24};
		if (!s->held && s->ghost < 8) { s->outGo = way[s->ghost] * One - s->out; if (s->outGo < 0) s->outGo = 0; s->out += s->outGo; }
		if (s->ghost == 5 && s->armed) { s->armed = 0; s->clicks++; }
		if (++s->ghost > 8) s->ghost = 0;
	}
	if (!taut && !(s->ghost && !s->held)) { s->outGo = (162 * s->outGo - 95 * s->out) / 256; s->out += s->outGo; }      // the switch's spring
	if (!s->armed && s->out < 3 * One && !s->held) s->armed = 1;
	all = Rest + s->out; count = beadsOut(all);
	// ---- the beads. The air holds what is quick
	const int lasts = Lasts - least(abs_(s->go[0].x) * 5 / 1024, 26);
	for (i = 0; i < count; i++) {
		const Place *g = s->go; const int a = i ? i - 1 : 0, b = i + 1 < count ? i + 1 : i;
		int gx = g[i].x + ((g[a].x + g[b].x - 2 * g[i].x) * Even >> 8), gy = g[i].y + ((g[a].y + g[b].y - 2 * g[i].y) * Even >> 8);
		gx = gx * lasts / 256 + part(idle, Weight, Rest); gy = gy * lasts / 256 + Weight;
		to[i].x = s->at[i].x + gx; to[i].y = s->at[i].y + gy;
	}
	if (s->held && taut) {      // a straight line, at once near the hand, a refresh or two later above
		const int ex = ((hand.x - mouth.x) * 4096) / all, ey = ((hand.y - mouth.y) * 4096) / all;
		for (i = 0; i < count; i++) { const int far = all - i * Link, x = mouth.x + (ex * far >> 12), y = mouth.y + (ey * far >> 12); to[i].x = (to[i].x + 3 * x) / 4; to[i].y = y; }
		to[0] = hand;
	} else if (s->held) {       // loose between the lamp and the hand
		for (k = 0; k < 3; k++) {
			to[0] = hand;
			for (i = 1; i < count; i++) toLength(to + i, to[i - 1], to[i].x - to[i - 1].x, to[i].y - to[i - 1].y, Link);
			for (i = count - 1; i >= 0; i--) { const Place p = i == count - 1 ? mouth : to[i + 1]; toLength(to + i, p, to[i].x - p.x, to[i].y - p.y, i == count - 1 ? all - i * Link : Link); }
		}
		to[0] = hand;
	} else {
		// the knob is heavy: it pulls the chain straight, a little more in every refresh
		{ const int dx = to[0].x - mouth.x, dy = most(to[0].y - mouth.y, abs_(to[0].x - mouth.x) / 2), d = length(dx, dy) + 1, ex = (dx * 4096) / d, ey = (dy * 4096) / d;
		for (i = 0; i < count; i++) { const int far = all - i * Link; to[i].x += (mouth.x + (ex * far >> 12) - to[i].x) * Heavy >> 8; to[i].y += (mouth.y + (ey * far >> 12) - to[i].y) * Heavy >> 8; } }
		for (i = count - 1; i >= 0; i--) {
		const Place p = i == count - 1 ? mouth : to[i + 1]; const int l = i == count - 1 ? all - i * Link : Link; const int dx = to[i].x - p.x; int dy = to[i].y - p.y;
		if (dy < abs_(dx) / 2) dy = abs_(dx) / 2;                      // no bead stands over the one that carries it
		if (dy < 16) dy = 16;
		toLength(to + i, p, dx, dy, l);
		}
	}
	for (i = 0; i < TUG_BEADS; i++) {
		if (i >= count) { to[i].x = mouth.x; to[i].y = mouth.y - (i * Link - all); s->go[i].x = s->go[i].y = 0; }
		else { s->go[i].x = within(to[i].x - was[i].x, 24 * One); s->go[i].y = within(to[i].y - was[i].y - (s->held ? 0 : s->outGo), 24 * One); }
		s->at[i] = to[i];
	}
	// ---- the lamp
	{ const int o = s->out, want = o > 24 * One ? 5 * One + (o - 24 * One) / 8 : o * 5 / 24, lean = part(hand.x - mouth.x, taut ? least(o, 30 * One) : 0, Rest) / 6;
	s->sagGo = (s->sagGo * 132 + (want - s->sag) * 128) / 256; s->sag += s->sagGo; s->sideGo = (s->sideGo * 150 + (lean - s->side) * 90) / 256; s->side += s->sideGo; }
	{ int moves = abs_(s->outGo) | abs_(s->sagGo) | abs_(s->sideGo) | (abs_(s->out) >> 4) | (abs_(s->sag) >> 4) | (abs_(s->side) >> 4) | (abs_(s->at[0].x - MouthX) >> 2);
	for (i = 0; i < count; i++) moves |= abs_(s->go[i].x);
	s->still = moves < 16 ? least(s->still + 1, Rests) : 0;
	if (s->still == Rests) for (i = 0; i < TUG_BEADS; i++) { s->at[i].x = MouthX; s->at[i].y = MouthY + Rest - i * Link; } }
	// ---- what is seen: a bead leaves its dot only when it is clearly past the middle
	seen->count = count; seen->held = s->held; seen->sag = (s->sag + 128) >> 8; seen->side = (s->side + 128) >> 8;
	for (i = 0; i < TUG_BEADS; i++) {
		if (abs_(s->at[i].x - s->seenX[i] * 64) > (s->still > 5 ? 33 : 51)) s->seenX[i] = (s->at[i].x + 32) >> 6;
		if (abs_(s->at[i].y - s->seenY[i] * 256) > (s->still > 5 ? 130 : 180)) s->seenY[i] = (s->at[i].y + 128) >> 8;
		seen->x[i] = s->seenX[i]; seen->y[i] = s->seenY[i];
	}
	{ static const u16 tan[7] = {0, 36, 73, 114, 160, 215, 284}; int dx = s->at[2].x - s->at[0].x, dy = most(s->at[0].y - s->at[2].y, 64), a = abs_(dx) * 256 / dy, t = 0;      // 8 degrees apart
	while (t < 6 && a > (tan[t] + tan[t + 1]) / 2) t++;
	t = TUG_TURNS / 2 + (dx > 0 ? t : -t); if (t != s->turn && !(abs_(t - s->turn) == 1 && abs_(a - (tan[abs_(t - 6)] + tan[abs_(s->turn - 6)]) / 2) < 6)) s->turn = t; seen->turn = s->turn; }
	return 1;
}
