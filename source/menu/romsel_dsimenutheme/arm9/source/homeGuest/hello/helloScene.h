// Guest hello's pictures: the entry motion and the resting card, drawn into a
// 256x192 BGR555 frame. Plain C++ with no console headers, so the same code
// renders on the host (tools/home-guest/preview_hello_scene.py) for design
// review before the rig can show it.
//
// One motion model: the paused game becomes a card. It starts as big as the
// screen on the first presented frame and eases into its place at the top of
// the Home layout. What the card shows depends on what the session has:
//  - the game's own identity, its banner icon on a card tinted from the icon
//    (the main path: most presses have no spare bank for a capture, but every
//    game has a banner);
//  - with a capture of the game's picture as well (homeGuestAbi.h 2.1's
//    boot->gameFrame, about a third of presses), the picture itself, dimmed
//    exactly as the supervisor's first-frame dim left it, with the icon as a
//    badge on its corner: the same card, richer;
//  - with neither, a paused-screen panel (a soft gradient with the pause mark).
// Never a black or flat frame. The rest of the layout (title, lines, key row)
// fades in over the last frames of the motion.
#pragma once
#include <stdint.h>

namespace helloScene {

constexpr int kW = 256;
constexpr int kH = 192;
constexpr int kMotionFrames = 14;
constexpr int kKeyCount = 12;

struct Rect {
	int x, y, w, h;
};

// The card's place at rest: exactly half the screen, so the resting thumbnail
// is a clean 2x2 box filter of the picture.
constexpr Rect kCard = {64, 8, 128, 96};

constexpr uint16_t rgb(int r, int g, int b) { return (uint16_t)(r | (g << 5) | (b << 10) | 0x8000); }

// The text around the card. Any line may be empty.
struct Layout {
	const char *title;
	const char *line;     // grey, under the title
	const char *statusA;
	uint16_t inkA;
	const char *statusB;
	uint16_t inkB;
	const char *prompt;
};

// libnds' 8x8 console font (256 glyphs, 1 bpp, bit 0 = left). The guest points
// this at default_font_bin; the host preview at the same bytes.
extern const uint8_t *font;

// The supervisor's first-frame dim (MASTER_BRIGHT down, factor 6 of 16), in
// software: each channel c - c*6/16.
uint16_t dim(uint16_t c);

// Where the picture is on motion frame f (0 = the first presented frame).
Rect motionRect(int f);

// What the card shows: picture = a 256x192 capture of the game (may be NULL);
// banner = the game's NDS banner (the icon's 4bpp tiles at +0x20, its palette
// at +0x220; may be NULL). waitRow (may be NULL): called with a picture row
// before that row is first read, so a picture still being captured can be
// followed row by row (homeGuestAbi.h 6a); it returns once the row is there.
struct Content {
	const uint16_t *picture;
	const uint8_t *banner;
	void (*waitRow)(int row);
};

// Motion frame f: backdrop, the card at motionRect(f) with its edge and
// shadow, and the layout fading in over the last four frames.
void drawMotion(uint16_t *fb, int f, const Content &content, const Layout &layout);

// The resting card; keysLit bit i lights key box i.
void drawRest(uint16_t *fb, const Content &content, const Layout &layout, uint32_t keysLit);

// Just the key row (the only part of the resting card that changes per frame).
void drawKeys(uint16_t *fb, uint32_t keysLit);

} // namespace helloScene
