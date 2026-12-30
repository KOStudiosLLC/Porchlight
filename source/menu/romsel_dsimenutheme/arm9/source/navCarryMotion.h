#pragma once
// The carry's motion: how a tile is lifted out of the row, how the row slides
// under it while it is carried, and how it comes back down. Pure, integer and
// host-tested (tools/host-tests/nav_carry_motion_test.py); graphics.cpp draws
// it as a function of its age, fileBrowse.cpp starts it and waits for it.
//
// History. Until 2026-09-23 the lower was a 12-frame ease-out and the row
// snapped from the carry's spacing (76) to the resting one (58) in one frame.
// lane/carry-polish made the lower a throw under gravity (arriving at 19 px a
// frame) with the row shoved 9 px on the contact frame. On the owner's DSi
// (v59e35) the carry still "feels flat": things teleport rather than move.
// Measured in the rig (ds/cloud-lead-20260923/carry-motion/): the lift moved
// every neighbour 27 px in one frame and threw the tile 27 px up in its first
// frame; every step slid the row 26 px in its first frame (NavMotion::follow);
// the fall stopped from 19 px a frame to nothing.
//
// Now every movement of the carry is one GLIDE: it starts from rest and speeds
// up by at most a few px a frame, and it brakes along the curve it can still
// stop on, so it never overshoots and never stops dead. The row's opening and
// closing ride the tile's own glide, so the neighbours part as it rises and
// close in as it comes down, and the lifted tile leans a little into a step.
// Only the landing's contact is a separate beat: the tile sinks up to 2 px into
// its seat on the family's spring (NavObject::wobble) and comes back to rest.
// Nothing is scaled or squeezed: every piece of this is where a tile is
// PLACED, never how it is drawn.
#include <cstdint>
#include "navWobble.h"   // NavObject::wobble: the family's spring (the seat's dip)

namespace NavCarryMotion {

// ---- The two layouts of the row, in screen px, by slot distance d from the
// selected slot (d = 0 is the carried entry, lifted or seated). The lifted
// layout leaves a gap one carry-pitch wide under the tile; the resting one is
// the row's own: 58 apart, and on the DSi theme 7 more either side of the
// selection (`spread`; the 3DS theme has none).
constexpr int SelectedX = 96;
constexpr int CarryPitch = 76, RestPitch = 58, RestSpread = 7;
constexpr int carryX(int d) {
	return d < 0 ? SelectedX + CarryPitch / 2 + d * CarryPitch
	     : d > 0 ? SelectedX - CarryPitch / 2 + d * CarryPitch : SelectedX;
}
constexpr int restX(int d, int spread = RestSpread) { return SelectedX + d * RestPitch + (d < 0 ? -spread : d > 0 ? spread : 0); }
// How far a tile has to go between the two layouts (carry minus rest).
// On the DSi theme the neighbours travel 27 px, the next ones 9 px and the ones
// after that 9 px the other way: whole thirds of 27.
constexpr int closeTravel(int d, int spread = RestSpread) { return carryX(d) - restX(d, spread); }
constexpr int CloseFull = 27;   // the DSi neighbours' travel: the unit `close` counts in

// ---- The glide (Q8 px, per tick). Speed wanted = the smaller of Gain/256 of
// the distance left and the speed it can still brake from (sqrt(2*Brake*left));
// the speed changes toward it by at most Accel a tick (twice that to slow down).
struct GlideShape { int gain, accel, brake; };
constexpr GlideShape LiftShape{96, 768, 512};    // 82 px up in 15 ticks, at most 14 px a tick
constexpr GlideShape LandShape{128, 896, 640};   // 82 px down in 12 ticks, at most 15 px a tick
constexpr GlideShape StepShape{96, 768, 512};    // a carry step's 76 px in 14 ticks; retargets from where it is

struct Glide { int x = 0, v = 0; };   // Q8 px and Q8 px/tick

// Integer square root (floor), deterministic on every compiler.
inline uint32_t isqrt(uint32_t n) {
	uint32_t r = 0, bit = 1u << 30;
	while (bit > n) bit >>= 2;
	while (bit) {
		if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; } else r >>= 1;
		bit >>= 2;
	}
	return r;
}

// One tick of a glide toward `target` (Q8). Snaps exactly onto the target once
// it is within half a pixel and slower than a pixel a tick.
inline void glide(Glide &g, int target, const GlideShape &s) {
	const int left = target - g.x;
	const int far = left < 0 ? -left : left;
	int want = int((int64_t(far) * s.gain) >> 8);
	const int64_t room = 2 * int64_t(s.brake) * far;   // Q16: under 2^31 for any row position
	const int brakeable = int(isqrt(uint32_t(room > 0x7fffffff ? 0x7fffffff : room)));
	if (brakeable < want) want = brakeable;
	if (left < 0) want = -want;
	const int dv = want - g.v;
	const int limit = (g.v == 0 || (g.v > 0) == (dv > 0)) ? s.accel : 2 * s.accel;
	g.v += dv > limit ? limit : dv < -limit ? -limit : dv;
	g.x += g.v;
	const int off = target - g.x;
	if (off > -128 && off < 128 && g.v > -256 && g.v < 256) { g.x = target; g.v = 0; }
}

// ---- The contact (Q8 px).
constexpr int DipKick     = 420;       // the seat's spring is kicked this hard on contact: ~2 px, back up with no rebound drawn
constexpr int SpringLimit = 8 * 256;   // the spring's clamp; no landing gets near it
constexpr int MaxTicks    = 64;        // hard bound on the simulation (a landing is ~20)

// The lifted tile's lean into a carry step, whole px in the direction of
// travel, from the row's glide speed (Q8 px/tick): up to 3 px at full speed.
inline int leanPx(int rowVel) {
	const int l = rowVel >= 0 ? (rowVel + 512) / 1024 : -((-rowVel + 512) / 1024);
	return l > 3 ? 3 : l < -3 ? -3 : l;
}

struct Pose {
	int lift = 0;      // px the carried tile is above its seat (up positive)
	int dip = 0;       // px it is pressed into its seat by the landing (down positive; the spring may take it 1 px up)
	int close = 0;     // how far the row is toward the carry's layout, in px of the neighbours' travel (0 rest .. CloseFull carry)
	bool landed = false;   // landing: the tile is down
	bool still = false;    // nothing will move from here on
};

// Round Q8 to whole px, halves away from zero (so a spring's +x and -x draw alike).
constexpr int px(int q8) { return q8 >= 0 ? (q8 + 128) >> 8 : -((-q8 + 128) >> 8); }

// Where a tile d slots from the carried one is drawn, relative to where the row
// rests it (add to restX(d)). d = 0 is the carried tile itself: it only rises and drops.
inline int rowOffset(int d, const Pose &p, int spread = RestSpread) {
	if (d == 0) return 0;
	const int travel = closeTravel(d, spread) * p.close;
	return travel >= 0 ? (travel + CloseFull / 2) / CloseFull : -((-travel + CloseFull / 2) / CloseFull);
}
// The carried tile's height over its seat (up positive), glide and dip together.
inline int tileRise(const Pose &p) { return p.lift - p.dip; }

namespace detail {
// How far the row is toward the carry's layout when the tile is `yq8` up out
// of `height`: the row parts and closes with the tile.
inline int openFor(int yq8, int height) {
	if (height <= 0 || yq8 <= 0) return 0;
	const int h = height * 256;
	return yq8 >= h ? CloseFull : (yq8 * CloseFull + h / 2) / h;   // < 2^20: plain int, no 64-bit divide in the VBlank handler
}
struct Sim {   // the landing
	Glide g;
	int height;
	int dip = 0, dipVel = 0;       // the seat's spring, Q8 px down
	bool landed = false;
	explicit Sim(int h) : height(h) { g.x = h * 256; }
	void tick() {
		if (!landed) {
			glide(g, 0, LandShape);
			if (g.x != 0) return;
			// Contact. The tick it lands, it is in the seat and the row has
			// closed around it; its weight goes into the seat.
			landed = true;
			dipVel = DipKick;
		}
		NavObject::wobble(dip, dipVel, SpringLimit);
	}
	Pose pose() const {
		Pose p;
		p.lift = px(g.x);
		p.dip = px(dip);
		p.close = openFor(g.x, height);
		p.landed = landed;
		return p;
	}
	bool drawnAtRest() const { return landed && px(dip) == 0; }
	bool exactlyAtRest() const { return landed && dip == 0 && dipVel == 0; }
};
struct Rise {   // the lift
	Glide g;
	int height;
	explicit Rise(int h) : height(h) {}
	void tick() { glide(g, height * 256, LiftShape); }
	Pose pose() const {
		Pose p;
		p.lift = px(g.x);
		p.close = openFor(g.x, height);
		return p;
	}
	bool drawnAtRest() const { return g.x == height * 256; }
	bool exactlyAtRest() const { return g.x == height * 256 && g.v == 0; }
};
template <class S> inline int stillFromT(int height) {
	S s(height);
	int last = 0;   // last tick drawn away from rest
	for (int t = 1; t <= MaxTicks; ++t) {
		s.tick();
		if (!s.drawnAtRest()) last = t;
		if (s.exactlyAtRest()) break;
	}
	return last + 1;
}
}  // namespace detail

// Both "still" ticks depend on the height alone (82 or 64 px), and the VBlank
// handler asks for them every frame of a lift or a landing, so each keeps its
// last answer: height and tick packed in one word, written in one store, so an
// interrupt that lands mid-way reads either the old pair or the new one.
template <class S> inline int stillMemo(volatile int &memo, int height) {
	const int m = memo;
	if (height > 0 && (m >> 8) == height) return m & 0xff;
	const int v = detail::stillFromT<S>(height);
	memo = (height << 8) | v;
	return v;
}

// The first tick from which every drawn value of the landing is at rest for good.
inline int stillFrom(int height) { static volatile int memo = 0; return stillMemo<detail::Sim>(memo, height); }

// The landing's pose `age` ticks after the lower started (age 0: still where
// the carry held it). height: px the tile was lifted (the carry's liftTop).
inline Pose landing(uint32_t age, int height) {
	if (age >= uint32_t(stillFrom(height))) {
		// Past the last drawn movement: exactly at rest, however the springs'
		// sub-pixel tails would round.
		Pose p;
		p.landed = true;
		p.still = true;
		return p;
	}
	detail::Sim s(height);
	for (uint32_t t = 0; t < age; ++t) s.tick();
	return s.pose();
}

// The lift: the first tick from which the tile is up and the row open for good.
inline int liftStillFrom(int height) { static volatile int memo = 0; return stillMemo<detail::Rise>(memo, height); }

// The lift's pose `age` ticks after it started (age 0: seated, the row at rest).
inline Pose lifting(uint32_t age, int height) {
	if (age >= uint32_t(liftStillFrom(height))) {
		Pose p;
		p.lift = height;
		p.close = CloseFull;
		p.still = true;
		return p;
	}
	detail::Rise s(height);
	for (uint32_t t = 0; t < age; ++t) s.tick();
	return s.pose();
}

// ---- A carried folder's cards (navFolderCardsArt.h). A folder tile with no
// picture of its own shows its first game's icon on a stack of up to two plain
// cards, each copy 2 px right of and above the one in front. Carried, the stack
// comes alive: as it is picked up the cards behind fan out (each a pixel further
// along the stack's own diagonal than the card in front, so the fan is the art's
// own stack, wider), while the row slides under it they trail the move and swing
// back through (inertia, from the row's glide speed), and at the touch-down they
// close up again one at a time, the card nearest the front first, each with the
// family's one soft overshoot. Whole pixels only: every card is placed, never
// drawn differently. Ticked once a VBlank by graphics.cpp; host-tested.
constexpr int FanCards = 2;               // navFolderCardsArt.h: at most two cards behind
constexpr int FanSpreadX = 256, FanSpreadY = 160;   // Q8 px per card of depth, held
constexpr int FanLagDiv = 1536;           // row speed (Q8 px/tick) per Q8 px of lag, per card of depth
constexpr int FanLagMax = 3 * 256;        // the most a card trails (Q8 px)
constexpr int FanRestackGap = 3;          // ticks between the cards closing up at the touch-down
struct CardFan { int x[FanCards] = {}, vx[FanCards] = {}, y[FanCards] = {}, vy[FanCards] = {}; };
inline void fanSpring(int &p, int &v, int goal) {
	v += (goal - p) / 4 - v / 3;   // NavObject::wobble's shape, toward a goal
	p += v;
	if (p - goal > -40 && p - goal < 40 && v > -24 && v < 24) { p = goal; v = 0; }
}
// held: the tile is up (lifting or carried, not landing). rowVel: the row's
// glide speed under it (Q8 px/tick, + when the row runs so the tile moves
// right). landAge: ticks since the touch-down began, -1 when not landing.
inline void fanTick(CardFan &f, bool held, int rowVel, int landAge) {
	for (int k = 0; k < FanCards; ++k) {
		const int depth = k + 1;
		bool out = held;
		if (landAge >= 0) out = landAge < FanRestackGap * k;   // one at a time, the front one first
		int lag = -rowVel * depth * 256 / FanLagDiv;   // |rowVel| < 16 px/tick: well inside int
		lag = lag > FanLagMax ? FanLagMax : lag < -FanLagMax ? -FanLagMax : lag;
		const int gx = out ? depth * FanSpreadX + (held ? lag : 0) : 0;
		const int gy = out ? -depth * FanSpreadY : 0;
		fanSpring(f.x[k], f.vx[k], gx);
		fanSpring(f.y[k], f.vy[k], gy);
	}
}
inline bool fanAtRest(const CardFan &f) {
	for (int k = 0; k < FanCards; ++k) if (f.x[k] || f.vx[k] || f.y[k] || f.vy[k]) return false;
	return true;
}
// Where card k (1 = the one just behind the front card) is drawn, relative to its
// stacked seat: whole px.
inline int fanX(const CardFan &f, int k) { return k >= 1 && k <= FanCards ? px(f.x[k - 1]) : 0; }
inline int fanY(const CardFan &f, int k) { return k >= 1 && k <= FanCards ? px(f.y[k - 1]) : 0; }

// ---- Which of the page's slots is drawn at row position `pos` while the tile
// rises or comes down (graphics.cpp): the row in the carry's own order - the
// carried entry taken out of page slot `from` (it is the raised copy, drawn at
// its `seat`), the rest closed up around the seat. With the listing already in
// that order (from == seat: a lift, a put-back, or a drop renumbered before its
// landing) it is the slot itself. It lets a drop somewhere new come down the
// moment its order is saved, drawn from the page's old tables, and be
// renumbered after it is down (fileBrowse.cpp): before 2026-09-25 the tile hung
// in the air while the page was refilled (~6 frames in the rig, more on a card).
// `from` may be off the page (the entry was carried from another one).
constexpr int blendSlot(int pos, int seat, int from) {
	if (pos == seat) return from;
	const int k = pos < seat ? pos : pos - 1;   // its place among the others
	return k >= from ? k + 1 : k;
}

// ---- Into a tile (navFolderOrder.h CarryDwell). Held still in the gap, the
// tile the carried entry last stepped over comes under it - the row glides
// half a carry pitch (HoverShift), the same glide as a step - and opens to
// receive it (TargetOpen, the family's wobble: one soft overshoot). Dropped
// there, the entry sinks behind that tile (graphics.cpp draws it first) and
// the row closes up around the tile: from the hovered row, every tile a carry
// pitch from the receiving one, to the resting row.
constexpr int HoverShift = CarryPitch / 2;
inline int rowOffsetInto(int d, const Pose &p, int spread = RestSpread) {
	if (d == 0) return 0;
	const int travel = (SelectedX + d * CarryPitch - restX(d, spread)) * p.close;
	return travel >= 0 ? (travel + CloseFull / 2) / CloseFull : -((-travel + CloseFull / 2) / CloseFull);
}
constexpr int OpenFull = 256;   // Q8 of fully open
struct TargetOpen { int x = 0, v = 0; };
inline void targetTick(TargetOpen &t, bool open) {
	const int goal = open ? OpenFull : 0;
	int e = t.x - goal;
	NavObject::wobble(e, t.v, 2 * OpenFull);
	t.x = goal + e;
	if (t.x < 0 && !open) { t.x = 0; t.v = 0; }   // shut is shut: nothing folds past closed
}
// Whole px of an opening that is `full` px when open.
inline int openPx(const TargetOpen &t, int full) { return px(t.x * full); }

}  // namespace NavCarryMotion
