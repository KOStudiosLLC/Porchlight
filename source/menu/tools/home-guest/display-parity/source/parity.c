// Home display parity ROM: the software gl2d and compositor the Home guest
// uses (universal/home_guest/runtime/hgGl2d.c, hgCompose.c, compiled here as
// they are) against the DS's own engines, pixel for pixel.
//
// Engine A is set up like the menu's bottom screen (MODE_5_3D: BG0 the 3D
// layer, BG2 an 8-bit bitmap at map base 6, BG3 a 16-bit bitmap, OBJ 1D;
// textures in bank A, palettes in bank E). For each scene the ROM
//   1. programs the 2D layers and draws the scene's gl2d list with the REAL
//      libnds gl2d, flushes, and captures engine A's output the frame the list
//      is shown (DISPCAPCNT: source A = BG+3D+OBJ, before master brightness,
//      256x192, into bank C);
//   2. copies engine A's 2D state (BG and OBJ VRAM, palettes, OAM, its
//      registers) into RAM and draws the same list with the software gl2d,
//      then composes that state with hgComposeFrame();
//   3. compares every pixel (15 bits) and reports PASS or FAIL with the first
//      mismatches (x, y, hardware value, software value) on the other screen
//      and as no$gba debug prints ("PARITY ...", which the rig logs).
// Then it times the software path on a menu-like frame (the carousel scene)
// at the CPU's highest clock: the 3D layer alone, the main engine's whole
// composition with it, and a top-screen-like composition (BG3 and sprites).
//
// It needs nothing but itself: every texture, bitmap and sprite is made here.
#include <nds.h>
#include <gl2d.h>
#include <stdio.h>
#include <string.h>
#include "hgGl2d.h"
#include "hgCompose.h"
#include "scenes.h"

#ifndef PARITY_TRACE
#define PARITY_TRACE 0
#endif

// ---------------------------------------------------------------------------
// The two gl2d backends
// ---------------------------------------------------------------------------
static void rColor(u16 c) { glColor(c); }
static void rFlush(u32 m) { glFlush(m); }
static void rSprite(int x, int y, int f, const Img *i) { glSprite(x, y, f, (const glImage *)i); }
static int rLoadTileSet(Img *s, int tw, int th, int bw, int bh, int type, int sx, int sy, int param, int pw,
                        const u16 *pal, const u8 *tex)
{
	return glLoadTileSet((glImage *)s, tw, th, bw, bh, (GL_TEXTURE_TYPE_ENUM)type, sx, sy, param, pw, pal, tex);
}
static int rTexImage2D(int type, int sx, int sy, int param, const void *tex)
{
	return glTexImage2D(0, 0, (GL_TEXTURE_TYPE_ENUM)type, sx, sy, 0, param, tex);
}
static void rColorTable(u16 w, const u16 *t) { glColorTableEXT(0, 0, w, 0, 0, t); }
static void rColorSubTable(int start, int count, const u16 *d) { glColorSubTableEXT(0, start, count, 0, 0, d); }
static void rClearColor(u8 r, u8 g, u8 b, u8 a) { glClearColor(r, g, b, a); }
static void rDisable(int bits) { glDisable(bits); }
static void rEnable(int bits) { glEnable(bits); }

static const Gfx kReal = {
	"hardware", glScreen2D, glBegin2D, glEnd2D, rSprite, glBoxFilled, glBox, rColor, rFlush, rLoadTileSet,
	glBindTexture, glGenTextures, glDeleteTextures, rTexImage2D, rColorTable, rColorSubTable, rClearColor,
	rEnable, rDisable,
};

static void sSprite(int x, int y, int f, const Img *i) { hgGlSprite(x, y, f, (const HgGlImage *)i); }
static int sLoadTileSet(Img *s, int tw, int th, int bw, int bh, int type, int sx, int sy, int param, int pw,
                        const u16 *pal, const u8 *tex)
{
	return hgGlLoadTileSet((HgGlImage *)s, tw, th, bw, bh, type, sx, sy, param, pw, pal, tex);
}
static int sTexImage2D(int type, int sx, int sy, int param, const void *tex)
{
	return hgGlTexImage2D(0, 0, type, sx, sy, 0, param, tex);
}
static void sColorTable(u16 w, const u16 *t) { hgGlColorTableEXT(0, 0, w, 0, 0, t); }
static void sColorSubTable(int start, int count, const u16 *d) { hgGlColorSubTableEXT(0, start, count, 0, 0, d); }

static const Gfx kSoft = {
	"software", hgGlScreen2D, hgGlBegin2D, hgGlEnd2D, sSprite, hgGlBoxFilled, hgGlBox, hgGlColor, hgGlFlush,
	sLoadTileSet, hgGlBindTexture, hgGlGenTextures, hgGlDeleteTextures, sTexImage2D, sColorTable, sColorSubTable,
	hgGlClearColor, hgGlEnable, hgGlDisable,
};

_Static_assert(sizeof(glImage) == sizeof(HgGlImage), "glImage layout");
_Static_assert(sizeof(Img) == sizeof(HgGlImage), "Img layout");

// ---------------------------------------------------------------------------
// Engine A's 2D state: written to the hardware, mirrored for the software
// ---------------------------------------------------------------------------
#define BG_BYTES   0x28000u      // banks D and B from 0x06000000: BG3 at base 0, BG2 at base 6
#define OBJ_BYTES  0x4000u       // bank G
static u8 s_bgMirror[BG_BYTES] __attribute__((aligned(32)));
static u8 s_objMirror[OBJ_BYTES] __attribute__((aligned(32)));
static u16 s_bgPal[256], s_objPal[256], s_oam[512];
static u16 s_capture[256 * 192] __attribute__((aligned(32)));
static u16 s_soft[256 * 192] __attribute__((aligned(32)));

static Regs2D s_regs;

static void applyRegs(const Regs2D *r)
{
	REG_DISPCNT = r->dispcnt;
	REG_BG0CNT = r->bgcnt[0];
	REG_BG1CNT = r->bgcnt[1];
	REG_BG2CNT = r->bgcnt[2];
	REG_BG3CNT = r->bgcnt[3];
	REG_BG2PA = r->pa[0]; REG_BG2PB = r->pb[0]; REG_BG2PC = r->pc[0]; REG_BG2PD = r->pd[0];
	REG_BG2X = r->x[0]; REG_BG2Y = r->y[0];
	REG_BG3PA = r->pa[1]; REG_BG3PB = r->pb[1]; REG_BG3PC = r->pc[1]; REG_BG3PD = r->pd[1];
	REG_BG3X = r->x[1]; REG_BG3Y = r->y[1];
	REG_BLDCNT = r->bldcnt;
	REG_BLDALPHA = r->bldalpha;
	REG_BLDY = r->bldy;
	REG_BG0HOFS = 0;
	REG_BG0VOFS = 0;
}

void sceneRegsDefault(Regs2D *r)
{
	memset(r, 0, sizeof(*r));
	// the menu's bottom screen (ThemeTextures::videoSetup): MODE_5_3D, BG3 and
	// BG2 bitmaps, BG0 3D, OBJ 1D (navFx: SpriteMapping_1D_128)
	r->dispcnt = MODE_5_3D | DISPLAY_BG3_ACTIVE | DISPLAY_BG2_ACTIVE | DISPLAY_SPR_ACTIVE | DISPLAY_SPR_1D |
	             DISPLAY_SPR_1D_SIZE_128;
	r->bgcnt[0] = 1;                                                     // 3D: priority 1
	r->bgcnt[2] = BG_BMP8_256x256 | BG_BMP_BASE(6) | 0;                  // text layer: priority 0
	r->bgcnt[3] = BG_BMP16_256x256 | BG_BMP_BASE(0) | 3;                 // background: priority 3
	for (int i = 0; i < 2; i++) {
		r->pa[i] = 0x100;
		r->pd[i] = 0x100;
	}
	r->bldcnt = BLEND_SRC_BG3 | BLEND_FADE_BLACK;
}

// 8-bit VRAM writes are not possible: the scenes build BG2 in RAM.
static u8 s_bg2[256 * 256];
u16 *sceneBg3(void) { return (u16 *)BG_BMP_RAM(0); }
u8 *sceneBg2(void) { return s_bg2; }

static void commitBg2(void)
{
	u16 *dst = (u16 *)BG_BMP_RAM(6);
	for (int i = 0; i < 256 * 256 / 2; i++)
		dst[i] = (u16)(s_bg2[i * 2] | (s_bg2[i * 2 + 1] << 8));
}

static void reset2D(void)
{
	// hide every sprite, clear palettes, BG3 and BG2
	for (int i = 0; i < 128; i++) {
		OAM[i * 4] = ATTR0_DISABLED;
		OAM[i * 4 + 1] = 0;
		OAM[i * 4 + 2] = 0;
	}
	memset(s_bg2, 0, sizeof(s_bg2));
	u16 *bg3 = sceneBg3();
	for (int i = 0; i < 256 * 256; i++)
		bg3[i] = 0;
	for (int i = 0; i < 256; i++) {
		BG_PALETTE[i] = 0;
		SPRITE_PALETTE[i] = 0;
	}
}

static void snapshot2D(HgEngineView *v)
{
	const u16 *bg = (const u16 *)0x06000000;
	for (u32 i = 0; i < BG_BYTES / 2; i++)
		((u16 *)s_bgMirror)[i] = bg[i];
	const u16 *obj = (const u16 *)SPRITE_GFX;
	for (u32 i = 0; i < OBJ_BYTES / 2; i++)
		((u16 *)s_objMirror)[i] = obj[i];
	for (int i = 0; i < 256; i++) {
		s_bgPal[i] = BG_PALETTE[i];
		s_objPal[i] = SPRITE_PALETTE[i];
	}
	for (int i = 0; i < 512; i++)
		s_oam[i] = OAM[i];
	memset(v, 0, sizeof(*v));
	v->dispcnt = REG_DISPCNT;
	for (int i = 0; i < 4; i++)
		v->bgcnt[i] = s_regs.bgcnt[i];
	for (int i = 0; i < 2; i++) {
		v->bgpa[i] = s_regs.pa[i];
		v->bgpb[i] = s_regs.pb[i];
		v->bgpc[i] = s_regs.pc[i];
		v->bgpd[i] = s_regs.pd[i];
		v->bgx[i] = (s_regs.x[i] << 4) >> 4;     // 28-bit signed
		v->bgy[i] = (s_regs.y[i] << 4) >> 4;
	}
	v->bldcnt = s_regs.bldcnt;
	v->bldalpha = s_regs.bldalpha;
	v->bldy = s_regs.bldy;
	v->bgVram = s_bgMirror;
	v->bgVramBytes = BG_BYTES;
	v->objVram = s_objMirror;
	v->objVramBytes = OBJ_BYTES;
	v->oam = s_oam;
	v->bgPal = s_bgPal;
	v->objPal = s_objPal;
	v->engineA = true;
}

// ---------------------------------------------------------------------------
// Capture and compare
// ---------------------------------------------------------------------------
static void captureNextFrame(void)
{
	// called in a VBlank: the frame that starts next is captured whole
	REG_DISPCAPCNT = DCAP_ENABLE | DCAP_MODE(0) | DCAP_SRC_A(0) | DCAP_SIZE(3) | DCAP_OFFSET(0) | DCAP_BANK(2);
	swiWaitForVBlank();
	while (REG_DISPCAPCNT & DCAP_ENABLE)
		;
	const u16 *cap = (const u16 *)VRAM_C;
	for (int i = 0; i < 256 * 192; i++)
		s_capture[i] = cap[i];
}

typedef struct Mismatch { u8 x, y; u16 hw, sw; } Mismatch;
static Mismatch s_first[4];

static u32 compareFrames(void)
{
	u32 bad = 0;
	for (int y = 0; y < 192; y++) {
		for (int x = 0; x < 256; x++) {
			const u16 hw = s_capture[y * 256 + x] & 0x7FFF, sw = s_soft[y * 256 + x] & 0x7FFF;
			if (hw == sw)
				continue;
			if (bad < 4) {
				s_first[bad].x = (u8)x;
				s_first[bad].y = (u8)y;
				s_first[bad].hw = hw;
				s_first[bad].sw = sw;
			}
			bad++;
		}
	}
	return bad;
}

// ---------------------------------------------------------------------------
// Report
// ---------------------------------------------------------------------------
static PrintConsole s_console;

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
	// in main RAM, not on the stack (DTCM): the debugger reads it over the bus
	static char buf[320];
	va_list ap;
	va_start(ap, fmt);
	const int n = vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
	va_end(ap);
	const int end = n < 0 ? 0 : n > (int)sizeof(buf) - 2 ? (int)sizeof(buf) - 2 : n;
	buf[end] = '\n';
	buf[end + 1] = 0;
	DC_FlushRange(buf, sizeof(buf));
	nocashMessage(buf);
}

static void consoleLine(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void consoleLine(const char *fmt, ...)
{
	char buf[64];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	printf("%s\n", buf);
}

// ---------------------------------------------------------------------------
// Timing in scanlines (63.5 us each, at any CPU clock): VBlanks counted by an
// interrupt handler, times 263, plus VCOUNT. (TIMER0-3 are Calico's.)
// ---------------------------------------------------------------------------
static volatile u32 s_vblanks;
static void onVBlank(void) { s_vblanks++; }

static u32 lineNow(void)
{
	for (;;) {
		const u32 f = s_vblanks, v = REG_VCOUNT, f2 = s_vblanks;
		if (f == f2)
			return f * 263u + (v >= 192 ? v - 192 : v + 71);   // lines since the first VBlank line
	}
}
static u32 s_t0;
static void clockStart(void) { s_t0 = lineNow(); }
static u32 clockRead(void) { return lineNow() - s_t0; }

// ---------------------------------------------------------------------------
// hgVideo.c's renderer before the compositor (9600a575a), for the speed
// reference: BG3 16-bit identity, then sprites in OAM order.
// ---------------------------------------------------------------------------
static void legacyTopRender(const HgEngineView *e, u16 *out)
{
	static const u8 kW[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
	static const u8 kH[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};
	const u16 backdrop = e->bgPal[0] | 0x8000;
	const u16 cnt = e->bgcnt[3];
	const u16 *bmp = (const u16 *)(e->bgVram + ((cnt >> 8) & 31u) * 0x4000u);
	for (u32 y = 0; y < 192; y++) {
		const u16 *src = bmp + y * 256;
		u16 *dst = out + y * 256;
		for (u32 x = 0; x < 256; x++) {
			const u16 c = src[x];
			dst[x] = (c & 0x8000) ? c : backdrop;
		}
	}
	const u32 shift = 5u + ((e->dispcnt >> 20) & 3u);
	for (int i = 127; i >= 0; i--) {
		const u16 a0 = e->oam[i * 4], a1 = e->oam[i * 4 + 1], a2 = e->oam[i * 4 + 2];
		if ((a0 & 0x0300) == 0x0200 || (a0 & 0x0100) || ((a0 >> 10) & 3u) == 3)
			continue;
		const u32 shape = (a0 >> 14) & 3u, size = (a1 >> 14) & 3u;
		if (shape == 3)
			continue;
		const int w = kW[shape][size], h = kH[shape][size];
		int x = a1 & 0x1FF, y = a0 & 0xFF;
		if (x >= 256) x -= 512;
		if (y >= 192) y -= 256;
		const bool hflip = a1 & 0x1000, vflip = a1 & 0x2000, bpp8 = a0 & 0x2000;
		const u32 tile = a2 & 0x3FF, pal = (a2 >> 12) & 15u;
		const u8 *gfx = e->objVram + (tile << shift);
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
				if (row + (bpp8 ? 8u : 4u) > e->objVram + e->objVramBytes)
					continue;
				const u32 idx = bpp8 ? row[tx & 7] : (row[(tx & 7) >> 1] >> ((tx & 1) * 4)) & 15u;
				if (!idx)
					continue;
				out[sy * 256 + sx] = e->objPal[bpp8 ? idx : pal * 16u + idx] | 0x8000;
			}
		}
	}
}

// ---------------------------------------------------------------------------
int main(void)
{
	const bool dsi = isDSiMode();
	if (dsi)
		setCpuClock(true);
	irqSet(IRQ_VBLANK, onVBlank);
	irqEnable(IRQ_VBLANK);

	videoSetMode(MODE_5_3D);
	videoSetModeSub(MODE_0_2D);
	vramSetBankA(VRAM_A_TEXTURE);
	vramSetBankB(VRAM_B_MAIN_BG_0x06020000);
	vramSetBankC(VRAM_C_LCD);
	vramSetBankD(VRAM_D_MAIN_BG_0x06000000);
	vramSetBankE(VRAM_E_TEX_PALETTE);
	vramSetBankG(VRAM_G_MAIN_SPRITE);
	vramSetBankH(VRAM_H_SUB_BG);
	lcdMainOnBottom();
	consoleInit(&s_console, 0, BgType_Text4bpp, BgSize_T_256x256, 0, 1, false, true);
	REG_MASTER_BRIGHT = 0;
	REG_MASTER_BRIGHT_SUB = 0;

	consoleLine("Home display parity (%s)", dsi ? "DSi 133MHz" : "DS 67MHz");
	say("PARITY start: %s, %d scenes, mutation %s", dsi ? "DSi 133 MHz" : "DS 67 MHz", sceneCount(), PARITY_MUTATION);

	// gl2d set up as the menu does (ThemeTextures::videoSetup), on both sides
	const Gfx *sides[2] = { &kReal, &kSoft };
	TexSet tex[2];
	for (int s = 0; s < 2; s++) {
		const Gfx *g = sides[s];
		g->screen2D();
		g->clearColor(31, 31, 31, 0);
		g->disable(GL_CLEAR_BMP);
		if (s == 0) glResetTextures(); else hgGlResetTextures();
		scenesLoadTextures(g, &tex[s]);
	}

	int passed = 0, failed = 0;
	for (int n = 0; n < sceneCount(); n++) {
		const Scene *sc = sceneGet(n);
		for (int step = 0; step < sc->steps; step++) {
			// the 2D layers
			if (step == 0) {
				reset2D();
				if (sc->setup2D)
					sc->setup2D();
				else
					scenesDefault2D();
				commitBg2();
			}
			sceneRegsDefault(&s_regs);
			if (sc->regs)
				sc->regs(&s_regs, step);
			if (sc->between && step > 0)
				for (int s = 0; s < 2; s++)
					sc->between(sides[s], &tex[s], step);
			// the 3D list, with the real engine (shown from the next VBlank)
			const bool draws = sc->draw3D && (step == 0 || sc->redraw);
			if (PARITY_TRACE) say("trace %d.%d real draw", n + 1, step);
			if (draws) {
				sc->draw3D(&kReal, &tex[0], step);
				glFlush(0);
			}
			swiWaitForVBlank();
			applyRegs(&s_regs);
			if (PARITY_TRACE) say("trace %d.%d capture", n + 1, step);
			captureNextFrame();
			// the same with the software engine and compositor
			HgEngineView v;
			snapshot2D(&v);
			if (draws) {
				sc->draw3D(&kSoft, &tex[1], step);
				hgGlFlush(0);
			}
			if (PARITY_TRACE) say("trace %d.%d compose", n + 1, step);
			hgComposeFrame(&v, s_soft);
			if (PARITY_TRACE) say("trace %d.%d compare", n + 1, step);
			const u32 bad = compareFrames();
			if (!bad) {
				passed++;
				say("PARITY scene %d.%d %s: PASS (path %lu)", n + 1, step, sc->name, (unsigned long)hgComposeLastPath);
				consoleLine("%2d.%d %-18.18s PASS", n + 1, step, sc->name);
			} else {
				failed++;
				say("PARITY scene %d.%d %s: FAIL %lu pixels (path %lu)", n + 1, step, sc->name, (unsigned long)bad,
				    (unsigned long)hgComposeLastPath);
				consoleLine("%2d.%d %-18.18s FAIL %lu", n + 1, step, sc->name, (unsigned long)bad);
				for (u32 k = 0; k < bad && k < 4; k++) {
					say("PARITY   at %d,%d hardware %04X software %04X", s_first[k].x, s_first[k].y, s_first[k].hw,
					    s_first[k].sw);
					if (k < 2)
						consoleLine("  %3d,%3d hw %04X sw %04X", s_first[k].x, s_first[k].y, s_first[k].hw, s_first[k].sw);
				}
			}
		}
	}
	say("PARITY RESULT: %s %d passed, %d failed", failed ? "FAIL" : "PASS", passed, failed);
	consoleLine("RESULT %s: %d pass, %d fail", failed ? "FAIL" : "PASS", passed, failed);
	// the verdict at a glance, for the hardware check: green PASS, red FAIL
	BG_PALETTE_SUB[0] = failed ? RGB15(20, 0, 0) : RGB15(0, 12, 0);

	// ---- speed: the carousel scene's frame, software only --------------------
	{
		const int carousel = sceneFind("carousel");
		const Scene *sc = sceneGet(carousel);
		reset2D();
		sc->setup2D();
		commitBg2();
		sceneRegsDefault(&s_regs);
		if (sc->regs)
			sc->regs(&s_regs, 0);
		applyRegs(&s_regs);
		HgEngineView v;
		snapshot2D(&v);
		u32 best3d = ~0u, bestMain = ~0u, best2d = ~0u, bestTop = ~0u, bestDraw = ~0u, bestLegacy = ~0u;
		static u16 row[256];
		for (int rep = 0; rep < 3; rep++) {
			swiWaitForVBlank();
			clockStart();
			sc->draw3D(&kSoft, &tex[1], 0);
			hgGlFlush(0);
			u32 t = clockRead();
			if (t < bestDraw) bestDraw = t;
			// the 3D layer alone, as the painter path draws it
			swiWaitForVBlank();
			clockStart();
			hgGl3dFrameBegin();
			for (int y = 0; y < 192; y++)
				hgGl3dPaintLine(y, row, NULL);
			t = clockRead();
			if (t < best3d) best3d = t;
			// the main engine's whole composition (3D included)
			swiWaitForVBlank();
			clockStart();
			hgComposeFrame(&v, s_soft);
			t = clockRead();
			if (t < bestMain) bestMain = t;
			// the same without the 3D layer
			HgEngineView flat = v;
			flat.dispcnt &= ~(u32)DISPLAY_BG0_ACTIVE;
			swiWaitForVBlank();
			clockStart();
			hgComposeFrame(&flat, s_soft);
			t = clockRead();
			if (t < best2d) best2d = t;
			// a top-screen-like composition: BG3 bitmap and the scene's sprites
			HgEngineView top = v;
			top.engineA = false;
			top.dispcnt &= ~(u32)(DISPLAY_BG2_ACTIVE | DISPLAY_BG0_ACTIVE);
			top.bldcnt = 0;
			swiWaitForVBlank();
			clockStart();
			hgComposeFrame(&top, s_soft);
			t = clockRead();
			if (t < bestTop) bestTop = t;
			// today's top-screen renderer (hgVideo.c before the compositor), same state
			swiWaitForVBlank();
			clockStart();
			legacyTopRender(&top, s_soft);
			t = clockRead();
			if (t < bestLegacy) bestLegacy = t;
		}
		// the emulator's cost model, for reading the numbers above: a 96 KiB
		// copy, 49152 register-only loop steps, 49152 loads of a cached word
		{
			u32 tc, tl, tm;
			swiWaitForVBlank();
			clockStart();
			memcpy(s_capture, s_soft, sizeof(s_soft));
			tc = clockRead();
			swiWaitForVBlank();
			clockStart();
			volatile u32 acc = 0;
			u32 a = 1;
			for (int i = 0; i < 49152; i++)
				a = a * 3 + (u32)i;
			acc = a;
			tl = clockRead();
			swiWaitForVBlank();
			clockStart();
			static u32 small[16];
			u32 b = 0;
			for (int i = 0; i < 49152; i++)
				b += small[i & 15];
			acc += b;
			tm = clockRead();
			(void)acc;
			say("PARITY model (%s, scanlines): 96 KiB memcpy %lu; 49152 ALU loop steps %lu; 49152 cached loads %lu",
			    dsi ? "133 MHz" : "67 MHz", (unsigned long)tc, (unsigned long)tl, (unsigned long)tm);
		}
		{
			u32 tb3 = ~0u, tb32 = ~0u, tcopy = ~0u;
			for (int rep = 0; rep < 3; rep++) {
				HgEngineView only3 = v;
				only3.dispcnt &= ~(u32)(DISPLAY_BG0_ACTIVE | DISPLAY_BG2_ACTIVE | DISPLAY_SPR_ACTIVE);
				swiWaitForVBlank(); clockStart(); hgComposeFrame(&only3, s_soft); u32 t = clockRead(); if (t < tb3) tb3 = t;
				HgEngineView b32 = v;
				b32.dispcnt &= ~(u32)(DISPLAY_BG0_ACTIVE | DISPLAY_SPR_ACTIVE);
				swiWaitForVBlank(); clockStart(); hgComposeFrame(&b32, s_soft); t = clockRead(); if (t < tb32) tb32 = t;
				HgEngineView none = v;
				none.dispcnt &= ~(u32)(DISPLAY_BG0_ACTIVE | DISPLAY_BG2_ACTIVE | DISPLAY_BG3_ACTIVE | DISPLAY_SPR_ACTIVE);
				swiWaitForVBlank(); clockStart(); hgComposeFrame(&none, s_soft); t = clockRead(); if (t < tcopy) tcopy = t;
			}
			say("PARITY breakdown: backdrop+copy %lu, +BG3 %lu, +BG2 %lu", (unsigned long)tcopy, (unsigned long)tb3, (unsigned long)tb32);
		}
		say("PARITY speed (%s, scanlines): gl2d calls %lu; 3D layer %lu; main engine with 3D %lu; main without 3D %lu; "
		    "top screen %lu (today's top renderer %lu)",
		    dsi ? "133 MHz" : "67 MHz", (unsigned long)bestDraw, (unsigned long)best3d, (unsigned long)bestMain,
		    (unsigned long)best2d, (unsigned long)bestTop, (unsigned long)bestLegacy);
		consoleLine("lines: 3D %lu main %lu 2D %lu top %lu", (unsigned long)best3d, (unsigned long)bestMain,
		            (unsigned long)best2d, (unsigned long)bestTop);
		HgGlStats st;
		hgGlGetStats(&st);
		say("PARITY stats: texture bytes %lu (most %lu), palette bytes %lu (most %lu), polygons most %lu, "
		    "vertices most %lu, unsupported %lu, overflows %lu",
		    (unsigned long)st.texBytesUsed, (unsigned long)st.texBytesHigh, (unsigned long)st.palBytesUsed,
		    (unsigned long)st.palBytesHigh, (unsigned long)st.polysHigh, (unsigned long)st.vertsHigh,
		    (unsigned long)st.unsupported, (unsigned long)st.overflows);
	}
	say("PARITY done");
	for (;;)
		swiWaitForVBlank();
}
