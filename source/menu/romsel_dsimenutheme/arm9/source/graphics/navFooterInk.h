#pragma once

#include <stdint.h>
#include "navStatusInk.h"

// The bottom bar's footer ink, chosen from the bar instead of from theme.ini.
//
// The footer ("SELECT Menu / A Open / D-pad Recent") is a surface this fork
// added. Upstream never printed text on the bottom bar in that position, so no
// theme author ever had a reason to tint FontPaletteTitlebox for it - and the
// eight skins upstream ships all copy the white theme's block, FontPalette4 =
// 0xA108, a dark grey. On the white bar that reads fine. On the dark skin's
// bar it is the same colour as the bar: the theme sweep measured 16.6 against
// a 60 floor, with purple at 21.9, blue at 25.3 and red at 47.6.
//
// The top screen already solved this: drawShoulders and drawGameCaseControls
// pick their ink from the backdrop. This is that rule for the bottom bar, with
// one difference - a theme that already chose a readable colour keeps it,
// exactly, so a skin that was right stays byte-identical. Only the ones that
// fail are rescued, and they are rescued the way the top screen would.
//
// Integer arithmetic only. Evaluated once per background load, never per frame.

// 60/255 of Rec.601 luma: the floor the sweep and the case-contents study
// share, so one lane's PASS means the same as another's.
#define NAV_FOOTER_CONTRAST_FLOOR 60
// The 3:6:1 midpoint the rest of this code already uses for light/dark.
#define NAV_FOOTER_LIGHT_MIDPOINT 155

// 5 bits to 8, the usual replicate-high-bits expansion.
static inline int nav_ink_expand5(int c) { return (c << 3) | (c >> 2); }

// Rec.601 luma, 0..255, integer.
static inline int nav_ink_luma601(uint16_t c) {
	const int r = nav_ink_expand5(c & 31);
	const int g = nav_ink_expand5((c >> 5) & 31);
	const int b = nav_ink_expand5((c >> 10) & 31);
	return (77 * r + 150 * g + 29 * b) >> 8;
}

// The 3:6:1 mean this codebase uses for "is this backdrop light", 0..310.
static inline int nav_ink_code_luma(uint16_t c) {
	return 3 * (c & 31) + 6 * ((c >> 5) & 31) + ((c >> 10) & 31);
}

// themeInk: the colour FontPaletteTitlebox4 would have painted.
// bar:      the bar's own colour under the footer text.
// Returns the ink the whole footer family - labels, button glyphs and the
// SELECT keycap - should be written in.
static inline uint16_t nav_footer_ink(uint16_t themeInk, uint16_t bar) {
	int d = nav_ink_luma601(themeInk) - nav_ink_luma601(bar);
	if (d < 0)
		d = -d;
	if (d >= NAV_FOOTER_CONTRAST_FLOOR)
		return themeInk;                 // the theme already chose well
	return (nav_ink_code_luma(bar) < NAV_FOOTER_LIGHT_MIDPOINT)
	       ? (uint16_t)(31 | (31 << 5) | (31 << 10))     // dark bar -> light ink
	       : (uint16_t)(3 | (4 << 5) | (5 << 10));       // light bar -> dark ink
}

// The button line's own ink: the rule above, and then as far as reading needs
// (4.5 to 1, navStatusInk.h). The floor above lets through grey on the grey bar of
// a dark theme (3.2). An ink that does better than that stays as the theme chose
// it. (The volume pill and Home's copy of it keep the rule above: they are held
// equal by tools/host-tests/hud_timeline_test.py.)
static inline uint16_t nav_bar_ink(uint16_t themeInk, uint16_t bar) {
	const uint16_t from = nav_footer_ink(themeInk, bar);
	if (!NAV_STATUS_INK) return from;
	const unsigned ground = nav_ink_light(bar);
	const int up = nav_ink_light(from) > ground;
	for (int way = 0; way < 2; ++way)               // on to the side it is on; then the other
		for (unsigned step = 0; step <= 16; ++step) {
			const uint16_t ink = step ? nav_ink_toward(from, (up != way) ? 31 : 0, step) : from;
			if (nav_ink_contrast(nav_ink_light(ink), ground) >= NAV_STATUS_CONTRAST) return ink;
		}
	return nav_ink_contrast(0, ground) >= nav_ink_contrast(10000, ground) ? 0 : 0x7FFF;
}

// The two intermediate steps of the anti-alias ramp. The system font writes
// only the ink; a word it does not carry is the theme's font, anti-aliased,
// and these are its two faint levels, blended from the bar toward the ink.
// `step` is 1 or 2.
static inline uint16_t nav_footer_ramp(uint16_t bar, uint16_t ink, int step) {
	uint16_t out = 0;
	for (int shift = 0; shift <= 10; shift += 5) {
		const int b = (bar >> shift) & 31, i = (ink >> shift) & 31;
		out |= (uint16_t)(((b * (3 - step) + i * step) / 3) << shift);
	}
	return out;
}
