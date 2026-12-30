// Guest hello's pictures (helloScene.h). Integer only, no console headers.
#include "helloScene.h"
#include <string.h>

namespace helloScene {

const uint8_t *font;

namespace {

// Ease-out (1 - (1 - t)^2.4, t = (f + 1) / 14) in 1/4096ths: the first
// presented frame already moves (16% of the way), then it settles.
const uint16_t kEase[kMotionFrames] = {667, 1267, 1800, 2269, 2677, 3027, 3320, 3560, 3750, 3893, 3994, 4058, 4089, 4096};

constexpr int kFadeFrames = 4;   // the layout fades in over the motion's last frames

const uint16_t kEdge = rgb(19, 20, 24);
const uint16_t kShadow = rgb(1, 1, 4);
const uint16_t kTitleInk = rgb(29, 29, 31);
const uint16_t kLineInk = rgb(15, 16, 20);
const uint16_t kBoxOff = rgb(6, 7, 12), kBoxOn = rgb(31, 26, 4), kBoxInk = rgb(29, 29, 31);

constexpr int kTitleY = 110, kLineY = 130, kStatusAY = 141, kStatusBY = 152, kPromptY = 163;
constexpr int kBoxY = 175, kBoxW = 16, kBoxGap = 3;
constexpr int kBoxX0 = (kW - kKeyCount * (kBoxW + kBoxGap) + kBoxGap) / 2;
const char *const kKeyLabels[kKeyCount] = {"A", "B", "X", "Y", "L", "R", "S", "E", "U", "D", "<", ">"};

// The Home backdrop: deep blue, a little lighter at the bottom.
uint16_t backdrop(int y)
{
	return rgb(3 + (5 * y) / kH, 4 + (5 * y) / kH, 10 + (7 * y) / kH);
}

// a + (b - a) * n / 16, per channel.
uint16_t mix(uint16_t a, uint16_t b, int n)
{
	int r = (a & 31) + (((b & 31) - (a & 31)) * n) / 16;
	int g = ((a >> 5) & 31) + ((((b >> 5) & 31) - ((a >> 5) & 31)) * n) / 16;
	int bl = ((a >> 10) & 31) + ((((b >> 10) & 31) - ((a >> 10) & 31)) * n) / 16;
	return rgb(r, g, bl);
}

void fillRect(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
{
	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > kW) w = kW - x;
	if (y + h > kH) h = kH - y;
	for (int j = y; j < y + h; j++) {
		uint16_t *d = fb + j * kW + x;
		for (int i = 0; i < w; i++)
			d[i] = c;
	}
}

// The backdrop everywhere outside r (r itself is about to be covered).
void backdropOutside(uint16_t *fb, Rect r)
{
	for (int y = 0; y < kH; y++) {
		uint16_t c = backdrop(y);
		uint16_t *d = fb + y * kW;
		if (y < r.y || y >= r.y + r.h) {
			for (int x = 0; x < kW; x++)
				d[x] = c;
		} else {
			for (int x = 0; x < r.x; x++)
				d[x] = c;
			for (int x = r.x + r.w; x < kW; x++)
				d[x] = c;
		}
	}
}

// The picture scaled into r (nearest sample, pixel centres), dimmed.
void blitPicture(uint16_t *fb, Rect r, const uint16_t *pic, void (*waitRow)(int))
{
	const uint32_t stepX = ((uint32_t)kW << 16) / (uint32_t)r.w;
	const uint32_t stepY = ((uint32_t)kH << 16) / (uint32_t)r.h;
	uint32_t sy = stepY / 2;
	for (int y = r.y; y < r.y + r.h; y++, sy += stepY) {
		if (waitRow)
			waitRow((int)(sy >> 16));
		const uint16_t *src = pic + (sy >> 16) * kW;
		uint16_t *d = fb + y * kW + r.x;
		uint32_t sx = stepX / 2;
		for (int x = 0; x < r.w; x++, sx += stepX)
			d[x] = dim(src[sx >> 16]);
	}
}

// The picture at exactly half size: each pixel the rounded mean of a 2x2 block.
void blitHalf(uint16_t *fb, Rect r, const uint16_t *pic, void (*waitRow)(int))
{
	for (int y = 0; y < r.h; y++) {
		if (waitRow)
			waitRow(2 * y + 1);
		const uint16_t *s0 = pic + (2 * y) * kW, *s1 = s0 + kW;
		uint16_t *d = fb + (r.y + y) * kW + r.x;
		for (int x = 0; x < r.w; x++) {
			uint32_t a = s0[2 * x], b = s0[2 * x + 1], c = s1[2 * x], e = s1[2 * x + 1];
			uint32_t rb = (a & 0x7C1F) + (b & 0x7C1F) + (c & 0x7C1F) + (e & 0x7C1F) + 0x0802;
			uint32_t g = (a & 0x03E0) + (b & 0x03E0) + (c & 0x03E0) + (e & 0x03E0) + 0x0040;
			d[x] = dim((uint16_t)(((rb >> 2) & 0x7C1F) | ((g >> 2) & 0x03E0)));
		}
	}
}

// With neither picture nor banner: the surface with the pause mark, scaled with
// its rectangle.
void surface(uint16_t *fb, Rect r);

void panel(uint16_t *fb, Rect r)
{
	surface(fb, r);
	int barW = r.w * 12 / kW, barH = r.h * 48 / kH, gap = r.w * 12 / kW;
	if (barW < 2) barW = 2;
	if (gap < 2) gap = 2;
	int x = r.x + (r.w - 2 * barW - gap) / 2, y = r.y + (r.h - barH) / 2;
	fillRect(fb, x, y, barW, barH, rgb(19, 20, 24));
	fillRect(fb, x + barW + gap, y, barW, barH, rgb(19, 20, 24));
}

// The banner icon: 32x32, 4x4 tiles of 8x8 at 4 bits a pixel (low nibble
// first), palette entry 0 transparent. Integer scale only: pixel art is never
// resampled.
void drawIcon(uint16_t *fb, int x, int y, int scale, const uint8_t *banner)
{
	const uint8_t *tiles = banner + 0x20;
	const uint8_t *pal = banner + 0x220;
	for (int py = 0; py < 32; py++) {
		for (int px = 0; px < 32; px++) {
			const uint8_t *t = tiles + ((py >> 3) * 4 + (px >> 3)) * 32 + (py & 7) * 4 + ((px & 7) >> 1);
			int idx = (px & 1) ? (*t >> 4) : (*t & 15);
			if (idx == 0)
				continue;
			uint16_t c = (uint16_t)(pal[idx * 2] | (pal[idx * 2 + 1] << 8));
			fillRect(fb, x + px * scale, y + py * scale, scale, scale, (uint16_t)(c | 0x8000));
		}
	}
}

// The card's own surface: a soft cool gradient with a lit top edge, the same
// for every game (the game's colours come from its icon and its picture).
void surface(uint16_t *fb, Rect r)
{
	for (int y = 0; y < r.h; y++)
		fillRect(fb, r.x, r.y + y, r.w, 1, mix(rgb(11, 12, 16), rgb(7, 8, 12), (y * 16) / r.h));
	fillRect(fb, r.x, r.y, r.w, 1, rgb(14, 15, 19));
}

// The game's identity card: the surface and the icon at twice its size.
void identity(uint16_t *fb, Rect r, const uint8_t *banner)
{
	surface(fb, r);
	drawIcon(fb, r.x + (r.w - 64) / 2, r.y + (r.h - 64) / 2, 2, banner);
}

void card(uint16_t *fb, Rect r, const Content &c)
{
	fillRect(fb, r.x + 3, r.y + r.h + 1, r.w, 3, kShadow);  // shadow, below and right
	fillRect(fb, r.x + r.w + 1, r.y + 3, 3, r.h, kShadow);
	fillRect(fb, r.x - 1, r.y - 1, r.w + 2, 1, kEdge);      // the card's edge
	fillRect(fb, r.x - 1, r.y + r.h, r.w + 2, 1, kEdge);
	fillRect(fb, r.x - 1, r.y, 1, r.h, kEdge);
	fillRect(fb, r.x + r.w, r.y, 1, r.h, kEdge);
	if (c.picture) {
		if (r.w == kW / 2 && r.h == kH / 2)
			blitHalf(fb, r, c.picture, c.waitRow);
		else
			blitPicture(fb, r, c.picture, c.waitRow);
		if (c.banner) {   // the icon as a badge on the card's lower right corner
			int bx = r.x + r.w - 32 - 4, by = r.y + r.h - 32 - 4;
			fillRect(fb, bx - 1, by - 1, 34, 34, kEdge);
			fillRect(fb, bx, by, 32, 32, rgb(7, 8, 12));
			drawIcon(fb, bx, by, 1, c.banner);
		}
	} else if (c.banner) {
		identity(fb, r, c.banner);
	} else {
		panel(fb, r);
	}
}

// Text, faded in: n/16 of the way from the backdrop to the ink.
void drawText(uint16_t *fb, int x, int y, const char *s, uint16_t ink, int scale, int n)
{
	for (; *s; s++, x += 8 * scale) {
		const uint8_t *g = &font[(uint8_t)*s * 8];
		for (int row = 0; row < 8; row++) {
			uint16_t c = n >= 16 ? ink : mix(backdrop(y + row * scale), ink, n);
			for (int col = 0; col < 8; col++)
				if (g[row] & (1 << col))
					fillRect(fb, x + col * scale, y + row * scale, scale, scale, c);
		}
	}
}

void drawCentered(uint16_t *fb, int y, const char *s, uint16_t ink, int scale, int n)
{
	if (!s || !*s)
		return;
	int w = (int)strlen(s) * 8 * scale;
	drawText(fb, (kW - w) / 2, y, s, ink, scale, n);
}

void keys(uint16_t *fb, uint32_t lit, int n)
{
	int x = kBoxX0;
	for (int i = 0; i < kKeyCount; i++) {
		bool on = (lit >> i) & 1;
		fillRect(fb, x, kBoxY, kBoxW, kBoxW, n >= 16 ? (on ? kBoxOn : kBoxOff) : mix(backdrop(kBoxY), kBoxOff, n));
		drawText(fb, x + 4, kBoxY + 4, kKeyLabels[i], on ? rgb(0, 0, 0) : kBoxInk, 1, n);
		x += kBoxW + kBoxGap;
	}
}

void layoutText(uint16_t *fb, const Layout &l, int n, uint32_t lit)
{
	drawCentered(fb, kTitleY, l.title, kTitleInk, 2, n);
	drawCentered(fb, kLineY, l.line, kLineInk, 1, n);
	drawCentered(fb, kStatusAY, l.statusA, l.inkA, 1, n);
	drawCentered(fb, kStatusBY, l.statusB, l.inkB, 1, n);
	drawCentered(fb, kPromptY, l.prompt, kLineInk, 1, n);
	keys(fb, lit, n);
}

} // namespace

uint16_t dim(uint16_t c)
{
	uint32_t v = c & 0x7FFF;
	uint32_t sub = ((((v & 0x7C1F) * 6) >> 4) & 0x7C1F) | ((((v & 0x03E0) * 6) >> 4) & 0x03E0);
	return (uint16_t)((v - sub) | 0x8000);
}

Rect motionRect(int f)
{
	if (f < 0)
		f = 0;
	if (f >= kMotionFrames)
		f = kMotionFrames - 1;
	int p = kEase[f];
	auto lerp = [p](int a, int b) { return a + (((b - a) * p + 2048) >> 12); };
	int x0 = lerp(0, kCard.x), y0 = lerp(0, kCard.y);
	int x1 = lerp(kW, kCard.x + kCard.w), y1 = lerp(kH, kCard.y + kCard.h);
	return Rect{x0, y0, x1 - x0, y1 - y0};
}

void drawMotion(uint16_t *fb, int f, const Content &content, const Layout &layout)
{
	Rect r = motionRect(f);
	backdropOutside(fb, r);
	card(fb, r, content);
	int fade = f - (kMotionFrames - kFadeFrames) + 1;  // 1..4 over the last four frames
	if (fade > 0)
		layoutText(fb, layout, fade * 16 / (kFadeFrames + 1), 0);  // 3, 6, 9, 12 of 16; the rest is 16
}

void drawRest(uint16_t *fb, const Content &content, const Layout &layout, uint32_t keysLit)
{
	backdropOutside(fb, kCard);
	card(fb, kCard, content);
	layoutText(fb, layout, 16, keysLit);
}

void drawKeys(uint16_t *fb, uint32_t keysLit)
{
	keys(fb, keysLit, 16);
}

} // namespace helloScene
