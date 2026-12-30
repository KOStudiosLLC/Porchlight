// moth.c : the moth answers a touch (moth.h)
#include "moth.h"
#include "porchPoses.h"
enum { Scene, Sits, Goes, Hangs, Thrown, Air, Hovers };         // Scene: as the scene has it, with an answer on top
enum { Peeks = 1, Shuffles, Leans };
enum { Long = 40, Short = 24, Least = 50, Plunge = 13 };        // refreshes: the two ways to the knob; the shortest from its letter to the click; the last pull
enum { One = 64, Under = 48, KnobRest = 274, Low = 236, Home = 32, Coming = 32, Turn = 5, Falls = 4 * Turn };
#define BIG (1 << 19)
// the grip: how far the knob is wanted under its rest, a refresh each. It hangs on and looks up; two tugs in vain; the third with its whole weight
static const signed char hangs[] = {0,3,6,8,8,7,6,5,5,6,6,6,6,6,6,6,6,6}, tug1[] = {5,3,1,0, 4,8,9,8, 6,5,5,6,6}, tug2[] = {4,2,0,0, 5,10,10,8, 6,5,5,6,6,6,6,6,6}, last[] = {4,2,1,0,-1,-1,-1,-1, 4,14,24,30,32,32,32,32};
static const struct { const signed char *way; int count; } parts[4] = {{hangs, sizeof hangs}, {tug1, sizeof tug1}, {tug2, sizeof tug2}, {last, sizeof last}};

static int abs_(int a) { return a < 0 ? -a : a; }
static int within(int a, int b) { return a > b ? b : a < -b ? -b : a; }
static int wave(int a) { const int p = a & 127, v = p * (128 - p) >> 4; return a & 128 ? -v : v; }      // a whole turn is 256; 256 high
static int long_(int x, int y) { x = abs_(x); y = abs_(y); return x > y ? x + 3 * y / 8 : y + 3 * x / 8; }

void mothBegin(Moth *m) { unsigned char *p = (unsigned char *)m; int i; for (i = 0; i < (int)sizeof *m; i++) p[i] = 0; }
int mothComes(const Moth *m) { return m->mode == Sits || m->mode == Goes || m->mode == Hangs || (m->mode == Hovers && !m->late); }
int mothGrip(const Moth *m, int *x, int *y) {
	if (m->mode != Hangs) return 0;
	*x = m->tugs ? 0 : (m->clock < 9 ? m->clock : m->clock < 18 ? 18 - m->clock : 0) / 4; *y = parts[m->tugs].way[m->clock < parts[m->tugs].count ? m->clock : parts[m->tugs].count - 1]; return 1;
}
static void enter(Moth *m, int mode) { m->mode = mode; m->clock = 0; }
static void flies(Moth *m, const MothKnows *k, int fades) { m->fromX = m->x; m->fromY = m->y; m->fade = m->fades = fades; m->j = (k->t > k->s->wake[3] ? k->t - k->s->wake[3] : 0) * 256; m->stage = m->late = 0; m->size = m->mode == Scene ? k->s->z[(m->j >> 8) < k->s->count ? m->j >> 8 : k->s->count - 1] : 0; enter(m, Air); }
static void comes(Moth *m, int fades) { m->fromX = m->x; m->fromY = m->y; m->fade = m->fades = fades; }      // what follows is reached from where it is

// ---- its way through a few points, round at each
static void point(Moth *m, int at, int x, int y) { MothKey *k = m->key + m->keys++; k->at = at; k->x = x; k->y = y; }
static void route(Moth *m, int far) {
	const int x = m->x / One, y = m->y / One, s = x < 173 ? -1 : 1; m->keys = 0; point(m, 0, x, y);
	if (far) {      // up beside the knob, past it by a hair, and back from the other side
		point(m, 4, x, y + 3); point(m, 10, x + (173 + 34 * s - x) / 2 + 6 * s, y < 296 ? y - 10 : 286); point(m, 17, 173 + 23 * s, 262); point(m, 24, 173 - 23 * s, 276); point(m, 30, 173 - 39 * s, 300); point(m, 35, 173 - 25 * s, 318); point(m, Long, 173, KnobRest + Under - 14);
	} else { point(m, 3, x, y + 3); point(m, 12, (x + 173) / 2 + 8 * s, y < 300 ? y + 6 : 296); point(m, 19, 173 + 10 * s, 324); point(m, Short, 173, KnobRest + Under - 14); }
	enter(m, Goes);
}
static void along(Moth *m) {
	const MothKey *k = m->key, *const end = m->key + m->keys - 1, *a, *b; int f, p0, p1, p2, p3, c, r[2];
	while (k + 1 < end && k[1].at <= m->clock) k++;
	a = k > m->key ? k - 1 : k; b = k + 1 < end ? k + 2 : k + 1; f = (m->clock - k->at) * 256 / (k[1].at - k->at); if (f > 256) f = 256;
	for (c = 0; c < 2; c++) {
		p0 = c ? a->y : a->x; p1 = c ? k->y : k->x; p2 = c ? k[1].y : k[1].x; p3 = c ? b->y : b->x;
		r[c] = (512 * p1 + (p2 - p0) * f + ((2 * p0 - 5 * p1 + 4 * p2 - p3) * f / 256) * f + (((3 * p1 - p0 - 3 * p2 + p3) * f / 256) * f / 256) * f) / 8;
	}
	m->x = r[0]; m->y = r[1];
}

// ---- out of the way of the pen, a small turn in the air, and back. Each time another one, the quicker the oftener
static void dart(Moth *m, int dx, int dy) {
	const int often = m->answers < 5 ? m->answers : 5, l = long_(dx, dy) + 1, v = 60 * (8 + often); int gx = dx * v / l, gy = dy * v / l - 60 * often;
	if (l < 4) { gx = m->answers & 1 ? v : -v; gy = -v; }
	if (gy > -v / 3 && gy < v / 3) gy -= v / 3;
	m->goX = within(m->goX / 2 + gx, 15 * One); m->goY = within(m->goY / 2 + gy, 15 * One);
	m->loop = 20; m->wide = 11 + 2 * often; m->turns = (m->answers & 3) == 0 ? 1 : (m->answers & 3) == 2 ? -1 : 0; m->away = gx > 0 ? 1 : -1;
	m->dustAt = 1; m->dustX = m->x; m->dustY = m->y;
}
static void cry(Moth *m) { static const unsigned char height[4] = {1, 3, 2, 4}; m->sound = height[(m->answers + (m->answers >> 2)) & 3]; m->answers++; }

int mothPen(Moth *m, int down, int px, int py, int knob) {
	if (!down) { m->mine = m->still = m->asked = 0; m->held = 0; m->downAt = 0; return 0; }
	if (!m->downAt) {
		const int dx = m->x / One - px, dy = m->y / One - py, far = dx * dx + dy * dy, air = m->mode >= Goes, rx = air ? 42 : 31, ry = air ? 38 : 24;
		m->downAt = 1; m->penX = px; m->penY = py; m->still = 0;
		if (m->seen && abs_(dx) < rx && abs_(dy) < ry && (far < knob || knob > 44 * 44)) { m->mine = 1; m->held = 1;
			if (m->mode == Scene || m->mode == Sits) { if (m->taps < 200) m->taps++; m->answer = 0; m->away = dx < 0 || (!dx && m->aside > 0) ? -1 : 1; }
			else { cry(m); dart(m, dx, dy); if (m->mode == Goes || m->mode == Hangs) { comes(m, 12); enter(m, Hovers); m->late = 0; } } }
		return m->mine;
	}
	if (abs_(px - m->penX) > 3 || abs_(py - m->penY) > 3) { m->penX = px; m->penY = py; m->still = 0; } else if (m->still < 200) m->still++;
	if (m->mine && m->held < 999) m->held++;
	return m->mine;
}

static int sits(MothSeen *o, int p, int up) { o->pose = p; o->up = up; return 2; }
// asleep on its letter
static int asleep(Moth *m, const MothKnows *k, MothSeen *o) {
	int c;
	if (m->mine && m->held == 1) {
		if (m->taps >= 3 && k->left >= Least) { cry(m); enter(m, Sits); return -1; }
		m->answer = m->taps & 1 ? Peeks : Shuffles; m->answerAt = k->n; m->sound = 5;
	}
	if (m->mine && m->held == 14 && m->taps < 3) { m->answer = Leans; m->answerAt = k->n; m->taps--; }       // no tap: it is stroked
	if (!m->answer) return 0;
	c = k->n - m->answerAt; o->look = 2;
	if (m->answer == Leans) {
		if (!m->mine) { if (m->answerAt > k->n - 400) m->answerAt = k->n - 400; if (c > 424) m->answer = 0; return sits(o, POSE_full, 0); }
		o->x = c < 6 ? 0 : m->penX * One > m->x ? 2 : -2; return sits(o, c / 22 & 1 ? POSE_sleep : POSE_full, 0);
	}
	if (m->answer == Peeks) { if (c > 40) m->answer = 0; return sits(o, c < 3 || (c > 5 && c < 9) ? POSE_twitch : POSE_peek, 0); }
	if (c >= 5 && c < 11) { if (abs_(m->aside + m->away) <= 12) m->aside += m->away; }      // one small hop on its letter
	if (c > 48) m->answer = 0;
	if (c < 14) { o->look = 3; return sits(o, POSE_duck, c >= 5 && c < 11 ? 3 : 0); }
	return sits(o, c < 34 ? POSE_peek : POSE_sleep, 0);
}

static int stands(MothSeen *o, const Moth *m, int p, int look) { o->x = m->x; o->y = m->y; o->pose = p; o->look = look; return 1; }
static int wings(int c) { return c % 7 < 4 ? POSE_up : POSE_down; }
static void pushed(Moth *m, int left, int *turn) {      // what the pen did to it, on top of where it would be; left: refreshes to the moon
	int x, y;
	*turn = 0;
	if (!m->goX && !m->goY && !m->pushX && !m->pushY && !m->loop) return;
	m->goX = (m->goX * 222 - m->pushX * 9) / 256; m->goY = (m->goY * 222 - m->pushY * 9) / 256; m->pushX = within(m->pushX + m->goX, 90 * One); m->pushY = within(m->pushY + m->goY, 90 * One);
	if (long_(m->pushX, m->pushY) < One && long_(m->goX, m->goY) < One) m->pushX = m->pushY = m->goX = m->goY = 0;
	x = m->pushX; y = m->pushY;
	if (m->loop) {
		const int c = 20 - m->loop--;
		if (m->turns) { const int a = c * 256 / 20 * m->turns; x += m->wide * (wave(a) >> 2); y -= m->wide * ((256 - wave(a + 64)) >> 2); }
		else if (c < 16) *turn = m->away > 0 ? c / 4 & 3 : (4 - (c / 4 & 3)) & 3;
	}
	if (left < 16) { x = x * (left > 0 ? left : 0) / 16; y = y * (left > 0 ? left : 0) / 16; }
	if (m->y > (Low + 8) * One) { x = m->x + x; y = m->y + y; m->x = x < 34 * One ? 34 * One : x > 222 * One ? 222 * One : x; m->y = y < (Low + 16) * One ? (Low + 16) * One : y > (Low + 176) * One ? (Low + 176) * One : y; }
	else { m->x += x; m->y += y; }
}
static void fading(Moth *m) {      // from where it was
	if (m->fade > 0) { const int f = --m->fade, d = m->fades, e = f * f * (3 * d - 2 * f) / d, w = d * d; m->x += (m->fromX - m->x) / 16 * e / w * 16; m->y += (m->fromY - m->y) / 16 * e / w * 16; }
}

int mothStep(Moth *m, const MothKnows *k, MothSeen *o) {
	const Start *const s = k->s; int turn = 0, r;
	o->x = o->y = 0; o->pose = POSE_sleep; o->tilt = o->look = o->up = o->arms = o->turn = 0; o->size = 0; o->dark = k->t < 4;
	if (m->dustAt && ++m->dustAt > 18) m->dustAt = 0;
	if (m->mode == Scene) {
		if (k->t < 0) {
			m->x = (k->seatX + m->aside) * One; m->y = (k->seatY - 15) * One; m->seen = k->seatY > Low + 20;
			if (!m->answer && !m->mine) return 0;
			r = asleep(m, k, o); if (r >= 0) return r;
		} else if (k->t >= s->wake[3] && (k->byHand || m->aside)) { if (k->t < s->wake[3] + 2) { m->x = s->x[0] + m->aside * One; m->y = s->y[0]; } flies(m, k, m->aside ? Coming : 0); }
		else if (k->t >= 4 && m->mine && m->held == 1) { flies(m, k, 0); cry(m); dart(m, m->x / One - m->penX, m->y / One - m->penY); }      // tapped in the scene's own flight, or while it wakes
		else if (k->t >= s->wake[3] && k->flies >= BIG && m->seen && m->downAt && m->still > 9 && !k->taken && long_(m->x / One - m->penX, m->y / One - m->penY) < 130) flies(m, k, 0);
		else return 0;
	}
	m->clock++;
	if (k->t >= 0 && (m->mode == Sits || m->mode == Goes || m->mode == Hovers) && k->t >= 6) flies(m, k, Coming);       // light, and not by it: straight into it
	switch (m->mode) {
	case Sits:
		if (k->taken) m->clock = 8;
		if (m->clock > 14) { route(m, k->left >= Long + 18 + Plunge + 13); break; }
		o->look = m->penX > k->seatX + m->aside + 8 ? 3 : m->penX < k->seatX + m->aside - 8 ? -3 : 0; return sits(o, POSE_look, m->clock < 5 ? 3 : 0);
	case Hovers: {      // near the knob: until it may try again, or somebody else has pulled
		const int s1 = m->fromX < 173 * One ? -1 : 1; m->x = (173 + 50 * s1) * One + wave(m->clock * 5) / 2 * 3; m->y = 300 * One + wave(m->clock * 9 + 40) * 2; fading(m); pushed(m, BIG, &turn); m->late = k->taken;
		if (m->clock > 20 && !k->taken && k->t < 0) { route(m, 0); break; }
		o->turn = turn; return stands(o, m, turn ? POSE_duck : wings(m->clock), -s1); }
	}
	switch (m->mode) {
	case Goes:
		if (k->taken) { comes(m, 16); enter(m, Hovers); m->late = 1; return stands(o, m, POSE_look, 1); }
		along(m);
		if (m->clock >= m->key[m->keys - 1].at) { enter(m, Hangs); m->tugs = 0; }
		return stands(o, m, m->clock < 4 && m->mode == Goes ? POSE_duck : m->clock >= m->key[m->keys - 1].at - 3 ? POSE_up : wings(m->clock), m->x > 173 * One ? -1 : 1);
	case Hangs: {
		const signed char *way = parts[m->tugs].way; const int count = parts[m->tugs].count, c = m->clock < count ? m->clock : count - 1, want = way[c], climbs = m->tugs && want < 5 && c < 9, falls = m->tugs && !climbs && c && want > way[c - 1], up = !m->tugs && c >= 8;
		m->x = k->knobX * One; m->y = (k->knobY + Under) * One;
		if (k->taken) { dart(m, m->away ? 30 * m->away : 30, 20); comes(m, 16); enter(m, Hovers); m->late = 1; return stands(o, m, POSE_look, 1); }
		if (k->t >= 0 && m->clock >= count - 2) { m->fromX = m->x; m->fromY = m->y; enter(m, Thrown); }
		else if (k->t < 0 && (m->clock >= count || (!m->tugs && m->clock >= 9 && k->left < 18 + Plunge)) && m->tugs < 3) { const int now = m->tugs + 1; m->clock = 0; m->tugs = now < 3 && k->left > parts[now].count + Plunge ? now : 3; }
		else if (k->t < 0 && m->tugs == 3 && m->clock > count + 8) { m->tugs = 2; m->clock = 0; }           // it was not enough: once more
		o->arms = climbs ? 3 : falls || m->tugs == 3 ? 9 : 7; o->up = up ? 3 : 0;
		return stands(o, m, climbs ? POSE_up : falls || (m->tugs == 3 && !climbs) ? POSE_down : up ? POSE_look : POSE_duck, 0); }
	case Thrown: {      // the knob has flung it off: one turn over, then it catches itself
		const int f = m->clock, g = f < Falls ? f : Falls, s1 = k->knobX > 128 ? -1 : 1; 
		m->x = m->fromX + 112 * s1 * g + 30 * s1 * (f - g); m->y = m->fromY - 470 * g + 11 * g * g + 50 * (f - g) - 5 * (f - g) * (f - g); if (m->y < (Low + 24) * One) m->y = (Low + 24) * One;
		pushed(m, BIG, &turn);
		if (f >= Falls + 11) flies(m, k, Coming);
		o->turn = f < Falls ? (s1 < 0 ? f / Turn & 3 : (4 - (f / Turn & 3)) & 3) : turn; return stands(o, m, o->turn || f < Falls ? POSE_duck : f < Falls + 5 ? POSE_look : wings(f), 0); }
	}
	// ---- in the air, the light is on. As long as the menu is not ready, it does not go behind the moon but stays about where one can reach it
	{ int j = m->j >> 8, z, stay = s->behind < 23 ? s->behind - 1 : 22; const int end = s->count - 1;
	if (m->stage < 2) {
		if (j >= stay && k->flies >= BIG) { if (!m->stage) { m->stage = 1; m->clock = 0; comes(m, 40); } }
		else if (m->stage) { comes(m, 24); m->stage = 2; m->clock = 0; m->j = (s->count > Home + stay ? s->count - Home : stay) * 256; j = m->j >> 8; }
	}
	if (m->stage == 1) {      // it stays about; a pen held still in the air it takes for a light: once round
		const int a = m->clock * 2; if (m->size && !(m->clock & 3)) m->size--; z = m->size; j = stay; m->x = 126 * One + wave(a) * 20; m->y = (Low + 62) * One + wave(2 * a + 30) * 7;
		if (!m->mine && !k->taken && m->downAt && m->still > 9 && !m->asked && long_(m->x / One - m->penX, m->y / One - m->penY) < 130) { m->asked = 1; m->late = 56; comes(m, 14); }
		if (m->late > 0) { const int b = (56 - m->late) * 256 / 40 + 64; m->late--; if (!m->downAt) m->late = 0; else { m->x = m->penX * One + wave(b) * 8; m->y = m->penY * One + wave(b + 64) * 5; } if (!m->late) comes(m, 20); }
	} else { z = s->z[j]; m->x = s->x[j]; m->y = s->y[j]; if (m->stage == 2 && z > m->clock / 5) z = m->clock / 5; m->size = z; m->j += 256; if (m->j > end * 256) m->j = end * 256; }
	fading(m); pushed(m, m->stage == 1 ? BIG : end - j, &turn);
	m->seen = m->y > (Low + 4) * One; o->size = z; o->up = m->clock; o->arms = j;
	if (turn && !z) { o->turn = turn; o->arms = o->up = 0; return stands(o, m, POSE_duck, 0); }
	o->x = m->x; o->y = m->y; return 3; }
}
