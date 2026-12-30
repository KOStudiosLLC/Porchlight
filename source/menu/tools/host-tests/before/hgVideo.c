// The Home display backend (Stage 2): the menu's display hardware in RAM, and
// the frames made from it (study sections 4b and 13; homeGuestVideo.h says
// what the menu's code sees).
//
// The menu draws its two screens exactly as it does outside Home: into VRAM,
// palette and OAM windows and display registers, which in a guest are the RAM
// copies below. Once per frame the backend renders the virtual engine that
// drives the screen present() shows (homeGuestAbi.h section 6: the paused
// game's engine A screen) into one 256x192 frame and presents it, and, with
// ABI 2.3's present2() (section 6b), the other engine to the other screen
// (without it that screen keeps the game's picture, dimmed):
//   - the bitmap backgrounds the menu uses (a 16-bit direct-colour BG3,
//     identity transform), behind
//   - its sprites (normal, 4 or 8 bits per pixel, 1D tile mapping: the top
//     screen's status bar, clock and notices), in OAM order and priority;
//   - a screen the menu has not turned on (display off, forced blank) is
//     never presented; the menu's own brightness fades are not applied.
// Not rendered yet (Stage 4 of the study; the pixel-parity test comes with
// them): the 3D layer (the bottom screen's carousel), 8-bit and tiled
// backgrounds, affine sprites, windows and colour effects.
#include <calico/types.h>
#include <string.h>
#include "homeGuestAbi.h"
#include "homeGuestRuntime.h"
#include "common/homeGuestVideo.h"

volatile HgVirtualVideo __hg_vv;
u16 __hg_palette[1024] __attribute__((aligned(32)));
u16 __hg_oam[1024] __attribute__((aligned(32)));
u16 __hg_bg_main[HG_BG_MAIN_BYTES / 2] __attribute__((aligned(32)));
u16 __hg_bg_sub[HG_BG_SUB_BYTES / 2] __attribute__((aligned(32)));
u16 __hg_obj_main[HG_OBJ_BYTES / 2] __attribute__((aligned(32)));
u16 __hg_obj_sub[HG_OBJ_BYTES / 2] __attribute__((aligned(32)));

static u16 s_frame[256 * 192] __attribute__((aligned(32)));
static u16 s_frameOther[256 * 192] __attribute__((aligned(32)));   // present2()'s (ABI 2.3)
static u32 s_rendered, s_published, s_publishedOther;

void hgCopy32(const void *src, void *dst, u32 bytes)
{
	const u32 *s = (const u32 *)src;
	u32 *d = (u32 *)dst;
	for (u32 n = bytes / 4; n; n--)
		*d++ = *s++;
}

void hgCopy16(const void *src, void *dst, u32 bytes)
{
	const u16 *s = (const u16 *)src;
	u16 *d = (u16 *)dst;
	for (u32 n = bytes / 2; n; n--)
		*d++ = *s++;
}

void hgFill32(u32 value, void *dst, u32 bytes)
{
	u32 *d = (u32 *)dst;
	for (u32 n = bytes / 4; n; n--)
		*d++ = value;
}

void hgFill16(u16 value, void *dst, u32 bytes)
{
	u16 *d = (u16 *)dst;
	for (u32 n = bytes / 2; n; n--)
		*d++ = value;
}

// bgGetGfxPtr(): a bitmap layer's pixels start at its map base (16 KiB units)
// in the engine's BG VRAM.
u16 *hgBgGfxPtr(int id)
{
	const bool sub = id >= 4;
	const u16 cnt = sub ? __hg_vv.bgcntSub[id & 3] : __hg_vv.bgcnt[id & 3];
	return (sub ? __hg_bg_sub : __hg_bg_main) + 0x2000u * ((cnt >> 8) & 31u);
}

// ---------------------------------------------------------------------------
// One engine, rendered
// ---------------------------------------------------------------------------
typedef struct Engine {
	u32 dispcnt;
	const volatile u16 *bgcnt;
	const u16 *bg;                 // BG VRAM
	u32 bgBytes;
	const u16 *obj;                // OBJ VRAM
	const u16 *oam;
	const u16 *bgPal, *objPal;
	u16 bright;
} Engine;

static Engine engine(bool sub)
{
	Engine e;
	e.dispcnt = sub ? __hg_vv.dispcntSub : __hg_vv.dispcnt;
	e.bgcnt = sub ? __hg_vv.bgcntSub : __hg_vv.bgcnt;
	e.bg = sub ? __hg_bg_sub : __hg_bg_main;
	e.bgBytes = sub ? HG_BG_SUB_BYTES : HG_BG_MAIN_BYTES;
	e.obj = sub ? __hg_obj_sub : __hg_obj_main;
	e.oam = sub ? __hg_oam + 512 : __hg_oam;
	e.bgPal = sub ? __hg_palette + 512 : __hg_palette;
	e.objPal = sub ? __hg_palette + 768 : __hg_palette + 256;
	e.bright = sub ? __hg_vv.masterBrightSub : __hg_vv.masterBright;
	return e;
}

// BG3 as a 16-bit bitmap (modes 3-5, BG3CNT bit 7 and bit 2 set), identity
// transform: what the menu's videoSetup() makes of both engines' BG3.
static bool bitmapBg3(const Engine *e, const u16 **pixels)
{
	const u32 mode = e->dispcnt & 7u;
	if (!(e->dispcnt & (1u << 11)) || mode < 3 || mode > 5)
		return false;
	const u16 cnt = e->bgcnt[3];
	if (!(cnt & 0x80) || !(cnt & 0x04))
		return false;
	const u32 base = ((cnt >> 8) & 31u) * 0x4000u;
	if (base + 256u * 192u * 2u > e->bgBytes)
		return false;
	*pixels = e->bg + base / 2u;
	return true;
}

static const u8 kObjW[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
static const u8 kObjH[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};

// Normal (not affine, not hidden) sprites, 4 or 8 bits per pixel, 1D mapping;
// lower OAM index on top, as the hardware does among equal priorities.
static void sprites(const Engine *e, u16 *out)
{
	if (!(e->dispcnt & (1u << 12)) || !(e->dispcnt & (1u << 4)))
		return;                                         // no OBJ layer, or 2D mapping (the menu uses 1D)
	const u32 shift = 5u + ((e->dispcnt >> 20) & 3u);  // 1D boundary: 32 << n bytes per tile number
	for (int i = 127; i >= 0; i--) {
		const u16 a0 = e->oam[i * 4], a1 = e->oam[i * 4 + 1], a2 = e->oam[i * 4 + 2];
		if ((a0 & 0x0300) == 0x0200 || (a0 & 0x0100))
			continue;                                   // hidden, or affine (not rendered yet)
		const u32 mode = (a0 >> 10) & 3u;
		if (mode == 3)
			continue;                                   // bitmap OBJ (not used by the menu)
		const u32 shape = (a0 >> 14) & 3u, size = (a1 >> 14) & 3u;
		if (shape == 3)
			continue;
		const int w = kObjW[shape][size], h = kObjH[shape][size];
		int x = a1 & 0x1FF, y = a0 & 0xFF;
		if (x >= 256) x -= 512;
		if (y >= 192) y -= 256;
		const bool hflip = a1 & 0x1000, vflip = a1 & 0x2000;
		const bool bpp8 = a0 & 0x2000;
		const u32 tile = a2 & 0x3FF, pal = (a2 >> 12) & 15u;
		const u8 *gfx = (const u8 *)e->obj + (tile << shift);
		const u32 tileBytes = bpp8 ? 64u : 32u;
		for (int py = 0; py < h; py++) {
			const int sy = y + py;
			if (sy < 0 || sy >= 192) continue;
			const int ty = vflip ? h - 1 - py : py;
			for (int px = 0; px < w; px++) {
				const int sx = x + px;
				if (sx < 0 || sx >= 256) continue;
				const int tx = hflip ? w - 1 - px : px;
				const u32 t = (u32)((ty / 8) * (w / 8) + tx / 8);
				const u8 *row = gfx + t * tileBytes + (u32)(ty & 7) * (bpp8 ? 8u : 4u);
				if ((const u8 *)row + (bpp8 ? 8u : 4u) > (const u8 *)e->obj + HG_OBJ_BYTES)
					continue;
				u32 idx;
				if (bpp8)
					idx = row[tx & 7];
				else
					idx = (row[(tx & 7) >> 1] >> ((tx & 1) * 4)) & 15u;
				if (!idx)
					continue;
				out[sy * 256 + sx] = e->objPal[bpp8 ? idx : pal * 16u + idx] | 0x8000;
			}
		}
	}
}

// Whether the virtual engine shows its graphics (display mode 1, not forced
// blank). A screen that would be white or blank is never presented: that is a
// foreign frame (DECISIONS rows 175, 203).
static bool showing(const Engine *e)
{
	return ((e->dispcnt >> 16) & 3u) == 1 && !(e->dispcnt & 0x80);
}

static void render(const Engine *e, u16 *out)
{
	const u16 backdrop = e->bgPal[0] | 0x8000;
	const u16 *bmp;
	if (bitmapBg3(e, &bmp)) {
		for (u32 y = 0; y < 192; y++) {
			const u16 *src = bmp + y * 256;
			u16 *dst = out + y * 256;
			for (u32 x = 0; x < 256; x++) {
				const u16 c = src[x];
				dst[x] = (c & 0x8000) ? c : backdrop;
			}
		}
	} else {
		hgFill16(backdrop, out, 256 * 192 * 2);
	}
	sprites(e, out);
}

// ---------------------------------------------------------------------------
// The frame for the present() screen
// ---------------------------------------------------------------------------
// Which of the menu's engines drives the physical screen present() shows: the
// menu puts its main engine on the bottom (lcdMainOnBottom), so its top screen
// is the sub engine; present() shows the paused game's engine A screen, the
// top one when boot->displayFlags says so.
bool hgVideoPresentsSub(void)
{
	const HomeGuestBoot *b = hgBoot();
	const bool presentOnTop = b && (b->displayFlags & HGA_DISP_ENGINE_A_TOP);
	const bool menuMainOnTop = __hg_vv.mainOnTop != 0;
	return presentOnTop != menuMainOnTop;
}

u16 *hgVideoRender(void)
{
	const Engine e = engine(hgVideoPresentsSub());
	render(&e, s_frame);
	s_rendered++;
	return s_frame;
}

// Renders and presents the menu's screen, unless it is not showing anything
// (0 then: the previous frame stays up). The menu's own fades (its
// MASTER_BRIGHT, from white at start-up) are not applied: Home's transition is
// its own; MASTER_BRIGHT A stays normal.
//
// With ABI 2.3's present2() the menu's other engine goes to the other screen
// in the same VBlank: both frames are rendered before either copy, so
// present2() starts as soon as present()'s copy ends (about 32 lines from line
// 192 at 133 MHz) and its own copy stays ahead of the beam. The other screen
// is taken over only once the menu shows something there (its engine on and
// a bitmap layer, sprites or the 3D layer enabled); until then the paused
// game's picture stays up there, dimmed.
uint32_t hgVideoPresent(void)
{
	const bool sub = hgVideoPresentsSub();
	const Engine e = engine(sub);
	if (!showing(&e))
		return 0;
	render(&e, s_frame);
	s_rendered++;
	const Engine o = engine(!sub);
	const bool other = hgOtherReady() && showing(&o) && (o.dispcnt & (0x1Fu << 8));
	if (other) {
		render(&o, s_frameOther);
		s_rendered++;
	}
	const uint32_t n = hgTopPublish(s_frame);
	if (n)
		s_published++;
	if (other && hgOtherPublish(s_frameOther))
		s_publishedOther++;
	return n;
}

uint32_t hgVideoFramesRendered(void) { return s_rendered; }
uint32_t hgVideoFramesShownOther(void) { return s_publishedOther; }
