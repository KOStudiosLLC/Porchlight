// way.c : one 16-bit number makes a whole start: temper, seat, dream, waking, and the moth's way in depth: up into the light, round the lamp's shade,
// behind it, out smaller on the other side, a figure over the garden, up to the moon. It gets smaller only where nobody sees it: behind the lamp and in the hinge.
// The way is put down as one guide line and smoothed in one piece by three running means. Whole numbers only: every machine makes the same points.
#include "porch.h"
typedef int64_t s64;
#define FX(v) ((s32)((v) * 4096.0 + ((v) < 0 ? -0.5 : 0.5)))	// constants only
#define MAX 420
#include "wayDice.h"
static s32 U(s32 a, s32 b) { return a + (s32)(((s64)(b - a) * (s32)(roll() >> 8)) >> 24); }
static s32 G(s32 a) { return U(-a, a); }
static s32 mul(s32 a, s32 b) { return (s32)(((s64)a * b) >> 12); }
static s32 low2(s32 a, s32 b) { return a < b ? a : b; }
static s32 high2(s32 a, s32 b) { return a > b ? a : b; }
static s32 absolute(s32 a) { return a < 0 ? -a : a; }
static u32 root(u32 v) {
	u32 r = 0, b = 1u << 30;
	while (b > v) b >>= 2;
	for (; b; b >>= 2) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; }
	return r;
}
static u32 length(s32 x, s32 y) {	// up to 1000 dots * 4096
	int k = 0;
	x = absolute(x); y = absolute(y);
	while ((x | y) >= 32768) { x >>= 1; y >>= 1; k++; }
	return root((u32)(x * x) + (u32)(y * y)) << k;
}
typedef struct { s32 x, y; } Pt;
static Pt P[80];
static int np;
static void put(s32 x, s32 y) { P[np].x = x; P[np++].y = y; }
static Pt a_[MAX], b_[MAX];
static s32 s_[MAX], turn_[MAX], shape_[MAX], cap_[MAX], e_[MAX], v_[MAX], T_[MAX];

static int even(int *at) {		// the guide as points four dots apart; at: for each corner its point
	s32 s = 0, next = 0; int i, n = 0;
	at[0] = 0;
	for (i = 1; i < np; i++) {
		s32 dx = P[i].x - P[i - 1].x, dy = P[i].y - P[i - 1].y, l = (s32)length(dx, dy);
		while (l && next <= s + l && n < MAX - 8) { s32 f = (s32)(((s64)(next - s) << 12) / l); a_[n].x = P[i - 1].x + mul(dx, f); a_[n++].y = P[i - 1].y + mul(dy, f); next += FX(4); }
		s += l; at[i] = (s + FX(2)) / FX(4);
	}
	return n;
}
static int mean(const Pt *in, Pt *out, int n, int m) {	// a running mean; the ends are held
	int h = m / 2, total = n + 2 * h - m + 1, i; s32 x = 0, y = 0;		// 700 dots * 4096 * 15 has room
	for (i = 0; i < m; i++) { int k = i - h; k = k < 0 ? 0 : k >= n ? n - 1 : k; x += in[k].x; y += in[k].y; }
	for (i = 0; i < total; i++) {
		int k = i - h, q = i + m - h; k = k < 0 ? 0 : k >= n ? n - 1 : k; q = q < 0 ? 0 : q >= n ? n - 1 : q;
		out[i].x = x / m; out[i].y = y / m; x += in[q].x - in[k].x; y += in[q].y - in[k].y;
	}
	return total;
}
static void mean5(const s32 *in, s32 *out, int n) {
	int i, k;
	for (i = 0; i < n; i++) { s32 v = 0; for (k = i - 2; k <= i + 2; k++) v += in[k < 0 ? 0 : k >= n ? n - 1 : k]; out[i] = v / 5; }
}
static s32 between(s32 x, const s32 *xs, const s32 *ys, int n) {
	int i;
	if (x <= xs[0]) return ys[0];
	for (i = 1; i < n; i++) if (x < xs[i]) return ys[i - 1] + (s32)((s64)(ys[i] - ys[i - 1]) * (x - xs[i - 1]) / (xs[i] - xs[i - 1]));
	return ys[n - 1];
}

enum { Sleepy, Eager, Startled, Curious };
enum { Dip, Hide, Low };                          // over the garden
enum { FromRight, FromLeft, Round };              // to the moon
static const u8 WAKES[4][4][2] = { { { 6, 8 }, { 12, 15 }, { 18, 20 }, { 21, 23 } }, { { 3, 4 }, { 6, 8 }, { 13, 14 }, { 16, 18 } }, { { 2, 3 }, { 3, 5 }, { 0, 0 }, { 16, 17 } }, { { 4, 6 }, { 8, 10 }, { 16, 18 }, { 18, 21 } } };
static int kind[4], mark[6];                      // marks: at its best height, behind the lamp, behind its middle, in the hinge, in the hinge again, near the moon
static void at_(s32 x, s32 dx, s32 y, s32 dy) { x += G(dx); y += G(dy); put(x, y); }
#define AT(x, dx, y, dy) at_(FX(x), FX(dx), FX(y), FX(dy))
static void guide(s32 hx, s32 hy) {
	s32 e, f; np = 0; put(hx, hy); put(hx, hy);
	if (kind[0] == NearLeft) {
		put(hx + U(FX(2), FX(20)), FX(278) + G(FX(7))); AT(60, 14, 224, 0); mark[0] = np; AT(29, 2.5, 160, 8); mark[1] = np; AT(62, 6, 112, 7); AT(122, 8, 100, 5); mark[2] = np - 1;
		AT(192, 5, 104, 8); AT(222, 4, 140, 8); AT(200, 6, 186, 0);
	} else if (kind[0] == NearRight) {
		e = hx + mul(FX(202) - hx, FX(.45)); put(e, FX(274) + G(FX(7))); AT(212, 6, 222, 0); mark[0] = np; AT(230, 2, 158, 7); mark[1] = np; AT(196, 5, 110, 6); AT(128, 8, 102, 5); mark[2] = np - 1;
		AT(62, 6, 108, 7); AT(33, 4, 152, 8);
	}
	if (kind[3]) mark[1] = -1;
	if (kind[0] == NearLeft) {
		e = U(FX(180), FX(190)); f = FX(268) + G(FX(4)); mark[3] = np; put(e, FX(214));
		if (kind[1] == Dip) { put(e, f); put((e + FX(239)) / 2, f + U(FX(26), FX(34))); put(FX(239), f + G(FX(6))); }
		else { put(e, f + FX(16)); put((e + FX(239)) / 2, FX(332) + G(FX(4))); put(FX(239), f + FX(14)); }
	} else {
		AT(48, 8, 214, 0); mark[3] = np - 1;
		if (kind[1] == Low) { AT(98, 12, 272, 6); AT(172, 14, 290, 7); AT(230, 4, 264, 7); }
		else { AT(92, 10, 280, 6); AT(158, 10, 326, 5); AT(224, 5, 284, 7); }
	}
	if (kind[2] == FromRight) { AT(240, 4, 210, 0); mark[4] = np - 1; AT(241, 4, 124, 10); mark[5] = np - 1; }
	else if (kind[2] == FromLeft) { AT(228, 5, 210, 0); mark[4] = np - 1; AT(212, 4, 124, 10); mark[5] = np - 1; }
	else { AT(238, 4, 210, 0); mark[4] = np - 1; AT(247, 1, 124, 6); mark[5] = np - 1; AT(250, 1, 66, 4); AT(236, 3, 30, 3); }
	put(FX(226), FX(54)); put(FX(226), FX(54));
}
#define GAIN(i) ((s32)(((s64)((i) + 1 < n ? s_[(i) + 1] - s_[i] : FX(4)) * 1992294) >> 12))	// 2 * 0.95 * 2^20 for every dot
static void timing(int n, s32 pace) {	// never quicker than the bend allows, never gaining or losing much in one refresh. T_ in refreshes * 65536
	int i;
	for (i = 0; i < n; i++) { s32 v = low2(mul(pace, shape_[i]), cap_[i]) >> 2; e_[i] = v * v; }
	for (i = 1; i < n; i++) e_[i] = low2(e_[i], e_[i - 1] + GAIN(i - 1));
	for (i = n - 2; i >= 0; i--) e_[i] = low2(e_[i], e_[i + 1] + GAIN(i));
	for (i = 0; i < n; i++) e_[i] = (s32)root((u32)e_[i]);
	mean5(e_, v_, n); T_[0] = 0;
	for (i = 1; i < n; i++) T_[i] = T_[i - 1] + (s32)(((u32)(s_[i] - s_[i - 1]) << 15) / (u32)high2(1, v_[i] + v_[i - 1]));
}
static int nearest(int from, int to, int n, s32 y) { int i, b = low2(high2(from, 0), n - 1); for (i = b; i < to && i < n; i++) if (absolute(b_[i].y - y) < absolute(b_[b].y - y)) b = i; return b; }

static void measure(int n, const int *at, int *m) {	// length, bend and pace of the smoothed line; where its marks are
	int i;
	s_[0] = 0; for (i = 1; i < n; i++) s_[i] = s_[i - 1] + (s32)length(b_[i].x - b_[i - 1].x, b_[i].y - b_[i - 1].y);
	for (i = 0; i < 6; i++) m[i] = mark[i] < 0 ? -1 : low2(n - 1, at[mark[i]]);
	m[3] = nearest(m[3] - 10, m[3] + 11, n, FX(214)); m[4] = nearest(m[4] - 10, m[4] + 11, n, FX(214));
	for (i = 0; i < n; i++) {			// how much it bends: radians a dot * 65536
		int p0 = high2(0, i - 2), q1 = low2(n - 1, i + 2), o0 = high2(0, i - 1), o1 = low2(n - 1, i + 1);
		s32 ax = b_[i].x - b_[p0].x, ay = b_[i].y - b_[p0].y, bx = b_[q1].x - b_[i].x, by = b_[q1].y - b_[i].y;
		s32 la = (s32)length(ax, ay), lb = (s32)length(bx, by), l0 = (s32)length(b_[o1].x - b_[o0].x, b_[o1].y - b_[o0].y); s64 z = (s64)ax * by - (s64)ay * bx;
		turn_[i] = la < 64 || lb < 64 || l0 < 64 ? 0 : absolute((s32)(((z * 65536) / ((s64)la * lb)) * 4096 / l0));
	}
	mean5(turn_, cap_, n);
	for (i = 0; i < n; i++) { s32 q = high2(cap_[i], 7); cap_[i] = low2((s32)(91268055u / (u32)q), FX(16)); }		// 0.34 / turn
	{	// dots a refresh: the further, the slower on the screen
		const s32 xs[] = { 0, s_[m[0]], (s_[m[0]] + s_[m[2]]) / 2, s_[m[2]], s_[m[3]], s_[m[4]], s_[m[5]], s_[n - 1] }, ys[] = { FX(3), FX(12), FX(12.6), FX(12), FX(9.4), FX(8), FX(7.2), FX(3.4) };
		for (i = 0; i < n; i++) shape_[i] = between(s_[i], xs, ys, 8);
	}
}

int wayTries;
static void way(Start *d, int seat) {
	static const s32 paces[4] = { FX(1.17), FX(1.27), FX(1.27), FX(1.21) };
	static const s32 home[3][2] = { { FX(88), FX(314) }, { FX(137), FX(310) }, { FX(203), FX(310) } };
	const s32 hx = home[seat][0], hy = home[seat][1]; int tries, i, k, n = 0, at[80], air = 0, off = d->wake[3], m[6];
	kinds(seat, kind);
	for (tries = 0; tries < 24; tries++) {
		s32 want = FX(1), least = FX(999), most = 0; int ok, gone = 0;
		if (tries == 14) {	// what does not fit into the time gives way to the shorter figure
			 if (kind[2] == Round) kind[2] = FromRight; if (kind[1] == Hide) kind[1] = kind[0] == NearLeft ? Dip : Low; }
		guide(hx, hy); n = even(at); n = mean(a_, b_, n, 11); n = mean(b_, a_, n, 9); n = mean(a_, b_, n, 7);
		measure(n, at, m); timing(n, FX(1));
		air = (int)(((s64)T_[n - 1] << 12) / paces[d->temper] >> 16); air = low2(high2(air, 74), low2(112 - off, WAY_LEN - 1));		// the way says how long it takes; on the moon before it has grown large
		for (k = 0; k < 7; k++) { timing(n, want); i = T_[n - 1] / air; if (absolute(i - 65536) < 1300) break; want = mul(want, low2(FX(1.6), high2(FX(.6), i >> 4))); if (want > FX(3)) break; }
		for (i = 0; i < n; i++) { least = low2(least, b_[i].x); if (i < m[3]) most = high2(most, b_[i].x); }
		ok = absolute(T_[n - 1] / air - 65536) < 4000 && want < FX(1.36) && want > FX(.68) && least > FX(26) && most < FX(231);
		(void)gone; if (ok) break;
	}
	wayTries = tries; d->count = air + 1; d->behind = 255;
	for (i = 0, k = 0; k <= air; k++) {		// one place for every refresh
		s32 to = (s32)((s64)T_[n - 1] * k / air), f, w;
		while (i < n - 2 && T_[i + 1] <= to) i++;
		w = T_[i + 1] - T_[i]; f = w > 0 ? (s32)(((s64)(to - T_[i]) << 12) / w) : 0; if (f > 4096) f = 4096;
		d->x[k] = (s16)((b_[i].x + mul(b_[i + 1].x - b_[i].x, f) + 32) >> 6); d->y[k] = (s16)((b_[i].y + mul(b_[i + 1].y - b_[i].y, f) + 32) >> 6);
		d->z[k] = i < (m[1] < 0 ? m[3] : m[2]) ? 0 : i < m[3] ? 1 : i < m[4] ? 2 : i < m[5] + 2 ? 3 : 4;
		if (d->behind == 255 && m[1] >= 0 && i >= m[1]) d->behind = k;
	}
}
static void dust(Start *d) {		// from its wings: more near by, few and small further away
	static const s8 px[4] = { -22, 20, -11, 12 }, vx[4] = { -51, 51, -29, 29 }; static const u8 more[5] = { 17, 12, 10, 7, 0 }, wide[5] = { 12, 8, 5, 3, 0 }; int k, m = 0, due = 30;
	for (k = 0; k < 4; k++, m++) { Mote *q = d->mote + m; q->x = (d->x[0] >> 2) + 16 * px[k] + whole(-48, 48); q->y = (d->y[0] >> 2) + 240; q->vx = vx[k]; q->vy = -whole(128, 230); q->at = d->wake[3] + (k > 1); q->life = whole(15, 20); q->far = 0; }
	for (k = 4; k < d->count - 7 && m < MOTES; k++) {
		const int z = d->z[k]; const s32 ax = d->x[k + 1] - d->x[k], ay = d->y[k + 1] - d->y[k]; Mote *q = d->mote + m; s32 l, e;
		due += more[z]; if (due < 100) continue;
		due -= 100 + whole(0, 30); l = high2(64, (s32)length(ax * 64, ay * 64) >> 6); e = whole(-16 * wide[z], 16 * wide[z]);
		q->x = (d->x[k] >> 2) - (ax * 16 * wide[z] + ay * e) / l; q->y = (d->y[k] >> 2) - (ay * 16 * wide[z] - ax * e) / l; q->vx = ax / 5; q->vy = ay * 3 / 25; q->at = d->wake[3] + k; q->life = whole(15, 21); q->far = z;
		if (z || k <= d->behind) m++;		// what falls behind the lamp nobody sees
	}
	d->motes = m;
}
void porchStart(Start *d, u16 seed) {
	int i;
	static const u8 LIKES[4][4] = { { 0, 4, 3, 4 }, { 1, 3, 0, 1 }, { 4, 1, 0, 4 }, { 2, 2, 1, 3 } }, LONG[5] = { 96, 18, 72, 40, 44 };
	for (i = 0; i < (int)sizeof *d; i++) ((u8 *)d)[i] = 0;
	begins(seed, &d->temper, &d->seat); for (i = 0; i < 4; i++) d->wake[i] = whole(WAKES[d->temper][i][0], WAKES[d->temper][i][1]);
	way(d, d->seat);
	d->dream = LIKES[d->temper][pick(four)]; d->when = whole(58, 204 - LONG[d->dream]); d->breath = whole(74, 97); d->breathAt = whole(0, 59);
	for (i = 0; i < 3; i++) { d->glintAt[i] = whole(0, 149); d->glint[i] = whole(150, 219); }
	d->draught[0] = U(FX(.8), FX(1.7)) >> 4; d->draught[1] = U(FX(108), FX(134)) >> 4; d->draught[2] = roll() >> 16; dust(d);
}
int wayKind(int i) { return kind[i]; }
