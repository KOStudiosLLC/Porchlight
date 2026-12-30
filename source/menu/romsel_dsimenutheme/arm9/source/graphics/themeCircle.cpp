#include "themeCircle.h"
#ifndef HOME_GUEST
#include <algorithm>
#include <nds.h>
#include <calico/arm/common.h>
#include "common/systemdetails.h"
#include "launchCard.h"
#include "ndma.h"
#include "themeCircleMotion.h"
using namespace ThemeCircleMotion;

namespace {
enum : u8 { Off, Closing, Shut, Opening };
volatile u8 phase = Off;
volatile bool opens = false, above = false;              // the lower screen is ready, and the upper one
alignas(32) Line lines[2][2][Lines];                    // [which][engine]: the ones on the screens, and the next
int now = 0;
bool made = false;                                      // the next picture's lines are there
int step, age, radius, light;                           // of the phase; how far the theme is seen; the ring's light, of 16
u16 theirs[2];                                          // the engines' own first colours
u16 shown[2], from[2], to;                              // on their way to `to`
int turned, turns;
bool known, mixed = false;                              // it is the new theme's colour; the engines lighten the ring
u16 mixWas[2];
constexpr u32 Windows = DISPLAY_WIN0_ON | DISPLAY_WIN1_ON;
enum { WinH = 0x40, Mix = 0x50, Light = 0x54 };
#define ENGINE16(e, at) (*reinterpret_cast<vu16 *>(0x04000000 + 0x1000 * (e) + (at)))
#define ENGINE32(e, at) (*reinterpret_cast<vu32 *>(0x04000000 + 0x1000 * (e) + (at)))
#define FIRST(e) (((e) ? BG_PALETTE_SUB : BG_PALETTE)[0])

// The first line by hand, the others by a channel of its own at each line's end (as launchCard.cpp's, and never beside it).
void linesStart(int e, const Line *table) {
	vu32 *const n = reinterpret_cast<vu32 *>(0x4004104 + 0x1C * e);
	const u32 *const w = reinterpret_cast<const u32 *>(table);
	n[6] = 0;
	for (int i = 0; i < 3; ++i) ENGINE32(e, WinH + 4 * i) = w[i];
	n[0] = u32(w + 3); n[1] = 0x04000000 + 0x1000 * e + WinH; n[2] = (Lines - 1) * 3; n[3] = 3; n[4] = 0;
	n[6] = BIT(31) | 7 << 24 | BIT(12);
}
void linesStop() { for (int e = 0; e < 2; ++e) *reinterpret_cast<vu32 *>(0x4004104 + 0x1C * e + 0x18) = 0; }
__attribute__((target("arm"), optimize("O2"))) void cutOut(int inner, int outer, u32 in, u32 ring) {
	Line (*const at)[Lines] = lines[now ^ 1];
	for (int e = 0; e < 2; ++e) for (int y = 0; y < Lines; ++y) {
		const int far = away(e, y);
		at[e][y] = line(half(inner, far), half(outer, far), in, ring, 0);
	}
	armDCacheFlush(at, sizeof(lines[0]));
	made = true;
}
void mix(bool on) {
	if (on != mixed) for (int e = 0; e < 2; ++e) {
		if (on) mixWas[e] = ENGINE16(e, Mix);
		ENGINE16(e, Mix) = on ? BLEND_FADE_WHITE | 0x3F : mixWas[e];
		if (!on) ENGINE16(e, Light) = 0;
	}
	mixed = on;
	if (on) for (int e = 0; e < 2; ++e) ENGINE16(e, Light) = light;
}
void ends() {
	linesStop();
	REG_DISPCNT &= ~Windows; REG_DISPCNT_SUB &= ~Windows;
	mix(false);
	for (int e = 0; e < 2; ++e) FIRST(e) = theirs[e];
	phase = Off; opens = made = false;
}
void turnTo(u16 colour, int steps) { from[0] = shown[0]; from[1] = shown[1]; to = colour & 0x7FFF; turned = 0; turns = steps; }
// What is seen of the theme in the inner circle; the mixing stays the page's own while it closes, for the page behind a sheet is dimmed by it.
constexpr u32 Page = 0x3F, Unmixed = 0x1F, Lit = 0x3F, Ground = 0x20;
}

bool themeCircleCan() { return isDSiMode() && ndmaEnabled() && !launchCardOn() && !launchCardMoves(); }
bool themeCircleOn() { return phase != Off; }
bool themeCircleKnows() { return known; }
void themeCircleOver() { const int irq = enterCriticalSection(); if (phase != Off) ends(); leaveCriticalSection(irq); }
bool themeCircleCloses(u16 colour, bool its) {
	if (!themeCircleCan()) return false;
	const int irq = enterCriticalSection();
	if (phase == Off) {
		radius = Far;
		for (int e = 0; e < 2; ++e) shown[e] = theirs[e] = FIRST(e);
		shown[1] = colour & 0x7FFF;                     // above nothing is mixed with it, and it is not seen before the circle is there
	}
	known = its; opens = above = false;
	turnTo(colour, GroundSteps);
	if (phase != Shut) { phase = Closing; step = closeFrom(radius); radius = Close[step++]; cutOut(radius, 0, Page, 0); }
	leaveCriticalSection(irq);
	return true;
}
void themeCircleColour(u16 colour) {
	if (phase == Off || known || !colour) return;
	const int irq = enterCriticalSection();
	known = true;
	turnTo(colour, TurnSteps);
	leaveCriticalSection(irq);
}
void themeCircleShut() { for (int i = 0; i < 60 && phase == Closing; ++i) swiWaitForVBlank(); }
void themeCircleOpens(bool both) { if (both) above = true; opens = true; }
u16 themeCircleFirst(int engine, u16 colour) {
	if (phase == Off) return colour;
	theirs[engine] = colour;
	return shown[engine];
}

void themeCircleVBlank() {
	if (phase == Off) return;
	if (launchCardOn() || (phase == Opening && step == OpenSteps)) { ends(); return; }   // its last circle is wider than the screens
	if (turned < turns) { ++turned; for (int e = 0; e < 2; ++e) shown[e] = between(from[e], to, turned, turns); }
	for (int e = 0; e < 2; ++e) FIRST(e) = shown[e];
	if (made) { now ^= 1; made = false; }
	mix(phase != Closing);
	for (int e = 0; e < 2; ++e) linesStart(e, lines[now][e]);
	REG_DISPCNT |= Windows; REG_DISPCNT_SUB |= Windows;
}
void themeCircleVBlankLast() {
	if (phase == Off || made) return;
	if (phase == Closing) {
		if (step < CloseSteps) { radius = Close[step++]; cutOut(radius, 0, Page, 0); return; }
		phase = Shut; age = light = 0;                          // the last one is on the screens
	}
	if (phase == Shut) {
		if (!opens || turned < turns || light) {
			const int out = ringOut(age++);
			light = opens ? std::max(0, light - 2) : ringLight(age - 1);     // the last ring goes before the theme comes
			cutOut(std::max(0, out - RingWide), light ? out : 0, 0, Ground);
			return;
		}
		phase = Opening; step = 0; light = 8;
	}
	if (!above && Open[step] + Rim > TileY + Between) return;     // it stands in the gap between the screens
	radius = Open[step++];
	cutOut(radius, radius + Rim, Unmixed, Lit);
}
#endif
