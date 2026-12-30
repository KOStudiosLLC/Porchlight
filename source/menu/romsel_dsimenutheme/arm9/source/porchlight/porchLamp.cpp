// porchLamp.cpp - see porchLamp.h. Painted for this, dot by dot, at its own size; the same in every theme, with an edge of its own for any paper.
#include <nds/ndstypes.h>
#include "porchLamp.h"

namespace {
constexpr int W = 15, H = 12, Gap = 6;
constexpr char kLetters[] = "kGgrWdYyLl*";
constexpr u16 kColours[] = {0x9485, 0xA6FE, 0x91B6, 0x98DB, 0xEB7F, 0x9472, 0xBB7F, 0x9A7D, 0xE7DF, 0xBF7F, 0x96BE};
constexpr char kLamp[H][W + 1] = {
	"......kkk......",
	".....kGGgk.....",
	"....kkkkkkk....",
	"...krWrrrrdk...",
	"..krWrrrrrrdk..",
	".krWrrrrrrrddk.",
	".krrrrrrrrrddk.",
	"kYYYYYYYYYyyyyk",
	".kkkkkkkkkkkkk.",
	".*..kLLLLlk..*.",
	"..*..kLLlk..*..",
	"......kkk......",
};
bool lit; int at = -1;          // its left edge in the bar; -1: not there
}

void porchLamp(bool on) { lit = on; }
bool porchLampIs(void) { return lit; }
// Every pass, before the bar is looked at. No room between the name and the date: no lamp; Settings says the same.
void porchLampPrepare(int dateLeft, int profileRight, int, int shown) {
	const int x = dateLeft - Gap - W;
	at = lit && shown && x >= profileRight + Gap ? x : -1;
}
uint32_t porchLampKey(void) { return (uint32_t)(at + 1); }
void porchLampDraw(uint16_t *rows, int height) {
	const int top = 4;      // the axis of clock and battery (navStatusLayout.h)
	if (at < 0 || height < top + H) return;
	for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) for (int c = 0; kLetters[c]; c++) if (kLamp[y][x] == kLetters[c]) rows[(top + y) * 256 + at + x] = kColours[c];
}
