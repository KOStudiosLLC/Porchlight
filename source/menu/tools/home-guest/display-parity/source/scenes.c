// The parity ROM's scenes (scenes.h). Every picture is made here, from fixed
// seeds, so the ROM needs nothing but itself.
#include <string.h>
#include "scenes.h"

// ---------------------------------------------------------------------------
// Pictures
// ---------------------------------------------------------------------------
static u32 s_seed;
static u32 rnd(void)
{
	s_seed = s_seed * 1664525u + 1013904223u;
	return s_seed >> 8;
}

static u16 colour(u32 k)
{
	s_seed = k * 2654435761u + 12345u;
	return (u16)(rnd() & 0x7FFF);
}

// 4 bits a texel, low nibble first; about zeroPct% of them colour 0.
static void tex4(u8 *dst, int w, int h, u32 seed, int zeroPct)
{
	s_seed = seed;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x += 2) {
			u32 a = rnd() % 100 < (u32)zeroPct ? 0 : 1 + rnd() % 15;
			u32 b = rnd() % 100 < (u32)zeroPct ? 0 : 1 + rnd() % 15;
			// stripes and a border make shifts and flips visible
			if (x == 0) a = 1 + (y & 7);
			if (y == 0) a = 15, b = 14;
			dst[(y * w + x) / 2] = (u8)(a | (b << 4));
		}
}

static void pal16(u16 *pal, u32 seed)
{
	for (int i = 0; i < 16; i++)
		pal[i] = colour(seed * 31 + (u32)i);
}

// ---------------------------------------------------------------------------
// Textures
// ---------------------------------------------------------------------------
#define PARAM (TEXGEN_OFF | GL_TEXTURE_COLOR0_TRANSPARENT)
static u8 s_buf[256 * 256];          // one texture's texels at a time
static u16 s_pal[256];

static int sizeOf(int n) { int s = 0; while ((8 << s) < n) s++; return s; }

static int load4(const Gfx *g, Img *img, int tw, int th, int bw, int bh, u32 seed, int zero, int param)
{
	tex4(s_buf, bw, bh, seed, zero);
	pal16(s_pal, seed);
	return g->loadTileSet(img, tw, th, bw, bh, GL_RGB16, sizeOf(bw), sizeOf(bh), param, 16, s_pal, s_buf);
}

void scenesLoadTextures(const Gfx *g, TexSet *t)
{
	load4(g, t->t8, 8, 8, 8, 8, 11, 20, PARAM);
	load4(g, t->t16, 16, 16, 16, 16, 12, 20, PARAM);
	load4(g, t->t32, 32, 32, 32, 32, 13, 20, PARAM);
	load4(g, t->t64, 64, 64, 64, 64, 14, 20, PARAM);
	load4(g, t->t128, 128, 128, 128, 128, 15, 15, PARAM);
	t->dialogId = load4(g, t->dialog, 16, 16, 256, 256, 16, 10, PARAM);
	load4(g, t->box, 64, 64, 64, 256, 17, 25, PARAM);
	for (int i = 0; i < 3; i++)
		t->iconId[i] = load4(g, t->icon[i], 32, 32, 32, 256, 18 + (u32)i, 30, PARAM);
	load4(g, t->brace, 16, 128, 16, 128, 21, 40, PARAM);
	load4(g, t->arrow, 32, 32, 32, 128, 22, 40, PARAM);
	load4(g, t->start, 32, 80, 32, 256, 23, 60, PARAM);
	load4(g, t->sel, 64, 16, 64, 64, 24, 50, PARAM);
	load4(g, t->bubble, 11, 8, 16, 8, 25, 20, PARAM);
	load4(g, t->opaque0, 32, 32, 32, 32, 26, 30, TEXGEN_OFF);
	load4(g, t->wrap, 32, 32, 32, 32, 27, 20, PARAM | GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T);
	load4(g, t->wrapFlip, 32, 32, 32, 32, 28, 20,
	      PARAM | GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T | GL_TEXTURE_FLIP_S | GL_TEXTURE_FLIP_T);
	// 256 colours, 64x64
	s_seed = 29;
	for (int i = 0; i < 64 * 64; i++)
		s_buf[i] = (u8)(rnd() % 7 == 0 ? 0 : rnd() & 0xFF);
	for (int i = 0; i < 256; i++)
		s_pal[i] = colour(2900 + (u32)i);
	g->loadTileSet(t->rgb256, 64, 64, 64, 64, GL_RGB256, TEXTURE_SIZE_64, TEXTURE_SIZE_64, PARAM, 256, s_pal, s_buf);
	// direct colour with alpha (bit 15), and direct colour forced opaque
	u16 *d = (u16 *)s_buf;
	s_seed = 30;
	for (int i = 0; i < 32 * 32; i++)
		d[i] = (u16)((rnd() & 0x7FFF) | ((rnd() % 5) ? 0x8000 : 0));
	g->loadTileSet(t->rgba, 32, 32, 32, 32, GL_RGBA, TEXTURE_SIZE_32, TEXTURE_SIZE_32, PARAM, 0, NULL, s_buf);
	g->loadTileSet(t->rgb, 32, 32, 32, 32, GL_RGB, TEXTURE_SIZE_32, TEXTURE_SIZE_32, PARAM, 0, NULL, s_buf);
	// 4 colours, 32x32
	s_seed = 31;
	for (int i = 0; i < 32 * 32 / 4; i++)
		s_buf[i] = (u8)rnd();
	for (int i = 0; i < 4; i++)
		s_pal[i] = colour(3100 + (u32)i);
	g->loadTileSet(t->rgb4, 32, 32, 32, 32, GL_RGB4, TEXTURE_SIZE_32, TEXTURE_SIZE_32, PARAM, 4, s_pal, s_buf);
}

// ---------------------------------------------------------------------------
// 2D layers
// ---------------------------------------------------------------------------
// BG3: a 16-bit picture; holes (bit 15 clear) every `holes` pixels show the backdrop.
static void bg3Picture(u32 seed, int holes)
{
	u16 *p = sceneBg3();
	s_seed = seed;
	for (int y = 0; y < 256; y++)
		for (int x = 0; x < 256; x++) {
			u16 c = (u16)(((x >> 3) & 31) | (((y >> 3) & 31) << 5) | ((((x + y) >> 4) & 31) << 10));
			c ^= (u16)(rnd() & 0x0421);
			if (holes && (rnd() % (u32)holes) == 0)
				p[y * 256 + x] = c;
			else
				p[y * 256 + x] = c | 0x8000;
		}
}

// BG2: the text layer's 8-bit pixels (mostly 0) and BG palette entries 1-255.
static void bg2Text(u32 seed, int density)
{
	u8 *p = sceneBg2();
	s_seed = seed;
	for (int y = 0; y < 192; y += 12)
		for (int x = 4; x < 250; x += 7) {
			if ((int)(rnd() % 100) >= density)
				continue;
			const u8 ink = (u8)(1 + rnd() % 255);
			for (int yy = 0; yy < 9; yy++)
				for (int xx = 0; xx < 5; xx++)
					if (rnd() & 1)
						p[(y + yy) * 256 + x + xx] = (rnd() & 3) ? ink : (u8)(1 + rnd() % 255);
		}
	for (int i = 1; i < 256; i++)
		BG_PALETTE[i] = colour(500 + (u32)i);
	BG_PALETTE[0] = RGB15(3, 9, 14);                     // the backdrop
}

// A sprite: tiles at tile number `tile` (128-byte units), 4bpp or 8bpp.
static void objSprite(int index, int x, int y, u16 shape, u16 size, int w, int h, bool bpp8, int tile, int pal,
                      int prio, u16 flip, bool semi, u32 seed)
{
	u16 *gfx = (u16 *)SPRITE_GFX + tile * 64;
	const int bytes = w * h / (bpp8 ? 1 : 2);
	s_seed = seed;
	for (int i = 0; i < bytes / 2; i++) {
		u16 v = (u16)rnd();
		if (rnd() % 5 == 0) v &= bpp8 ? 0xFF00 : 0xFF0F;
		gfx[i] = v;
	}
	OAM[index * 4] = (u16)((y & 0xFF) | shape | (bpp8 ? ATTR0_COLOR_256 : 0) | (semi ? ATTR0_TYPE_BLENDED : 0));
	OAM[index * 4 + 1] = (u16)((x & 0x1FF) | size | flip);
	OAM[index * 4 + 2] = (u16)(tile | ATTR2_PRIORITY(prio) | ATTR2_PALETTE(pal));
}

static void objPalettes(void)
{
	for (int i = 0; i < 256; i++)
		SPRITE_PALETTE[i] = colour(900 + (u32)i);
}

void scenesDefault2D(void)
{
	bg3Picture(1, 13);
	BG_PALETTE[0] = RGB15(3, 9, 14);
}

// ---------------------------------------------------------------------------
// Scenes
// ---------------------------------------------------------------------------
static void begin(const Gfx *g) { g->begin2D(); }
static void end(const Gfx *g) { g->end2D(); }

// 1. flips
static void flips3D(const Gfx *g, const TexSet *t, int step)
{
	(void)step;
	begin(g);
	const int f[4] = { GL_FLIP_NONE, GL_FLIP_H, GL_FLIP_V, GL_FLIP_H | GL_FLIP_V };
	for (int i = 0; i < 4; i++) {
		g->sprite(4 + i * 36, 4, f[i], t->t32);
		g->sprite(4 + i * 66, 40, f[i], t->t64);
		g->sprite(4 + i * 20, 110, f[i], t->t16);
		g->sprite(90 + i * 12, 110, f[i], t->t8);
		// an odd-sized piece of a larger texture
		Img piece = { 24, 40, 8, 16, t->t128[0].textureID };
		g->sprite(150 + i * 26, 106, f[i], &piece);
		Img strip = { 57, 3, 5, 100, t->t128[0].textureID };
		g->sprite(4 + i * 60, 170, f[i], &strip);
		g->sprite(10 + i * 40, 178, f[i], &t->icon[i % 3][i]);
	}
	end(g);
}

// 2. texture sizes
static void sizes3D(const Gfx *g, const TexSet *t, int step)
{
	begin(g);
	if (step == 0) {
		g->sprite(0, 0, GL_FLIP_NONE, t->t8);
		g->sprite(10, 0, GL_FLIP_NONE, t->t16);
		g->sprite(30, 0, GL_FLIP_NONE, t->t32);
		g->sprite(64, 0, GL_FLIP_NONE, t->t64);
		g->sprite(128, 0, GL_FLIP_NONE, t->t128);
		for (int i = 0; i < 4; i++)
			g->sprite(i * 64, 128, GL_FLIP_NONE, &t->box[i]);
		g->sprite(0, 64, GL_FLIP_NONE, t->brace);
		for (int i = 0; i < 3; i++)
			g->sprite(20 + i * 34, 70, GL_FLIP_NONE, &t->start[i]);
		g->sprite(20, 36, GL_FLIP_NONE, t->bubble);
	} else {
		Img whole = { 256, 256, 0, 0, t->dialogId };
		g->sprite(0, -20, GL_FLIP_NONE, &whole);
		Img iconStrip = { 32, 256, 0, 0, t->iconId[1] };
		g->sprite(200, -40, GL_FLIP_H, &iconStrip);
	}
	end(g);
}

// 3. sprites partly off each edge, and exactly off it
static void edges3D(const Gfx *g, const TexSet *t, int step)
{
	begin(g);
	if (step == 0) {
		g->sprite(-10, 20, GL_FLIP_NONE, t->t32);
		g->sprite(240, 30, GL_FLIP_NONE, t->t32);
		g->sprite(60, -12, GL_FLIP_NONE, t->t32);
		g->sprite(100, 180, GL_FLIP_NONE, t->t32);
		g->sprite(-20, -20, GL_FLIP_H, t->t64);
		g->sprite(230, 170, GL_FLIP_V, t->t64);
		g->sprite(-30, 150, GL_FLIP_H | GL_FLIP_V, t->t64);
		g->sprite(250, -50, GL_FLIP_NONE, t->t128);
		g->sprite(-1, 90, GL_FLIP_NONE, t->t16);
		g->sprite(255, 90, GL_FLIP_NONE, t->t16);
		g->sprite(120, -15, GL_FLIP_V, t->t16);
		g->sprite(140, 191, GL_FLIP_V, t->t16);
	} else if (step == 1) {
		// exactly off each edge: the rasterizer's single-column and single-row cases
		g->sprite(-32, 40, GL_FLIP_NONE, t->t32);
		g->sprite(256, 60, GL_FLIP_NONE, t->t32);
		g->sprite(80, -32, GL_FLIP_NONE, t->t32);
		g->sprite(120, 192, GL_FLIP_NONE, t->t32);
		g->sprite(-32, -32, GL_FLIP_NONE, t->t32);
		g->sprite(-64, 100, GL_FLIP_H, t->t64);
		g->sprite(200, -64, GL_FLIP_V, t->t64);
		g->sprite(-100, 120, GL_FLIP_NONE, t->t64);
		g->sprite(300, 20, GL_FLIP_NONE, t->t64);
		g->sprite(60, 400, GL_FLIP_NONE, t->t64);
		g->sprite(160, 100, GL_FLIP_NONE, t->t32);
	} else {
		// a whole-screen texture moved over each corner
		Img whole = { 256, 256, 0, 0, t->dialogId };
		g->sprite(-37, -41, GL_FLIP_NONE, &whole);
		g->sprite(100, 90, GL_FLIP_H | GL_FLIP_V, &whole);
	}
	end(g);
}

// 4. overlapping sprites
static void overlap3D(const Gfx *g, const TexSet *t, int step)
{
	(void)step;
	begin(g);
	for (int i = 0; i < 12; i++)
		g->sprite(20 + i * 14, 20 + (i % 3) * 12, i & 1 ? GL_FLIP_H : GL_FLIP_NONE, t->t64);
	for (int i = 0; i < 6; i++)
		g->sprite(40 + i * 8, 110 + i * 6, GL_FLIP_NONE, &t->icon[i % 3][i]);
	g->sprite(150, 100, GL_FLIP_NONE, &t->box[0]);
	g->sprite(166, 112, GL_FLIP_NONE, &t->icon[0][0]);
	g->sprite(150, 100, GL_FLIP_NONE, &t->start[0]);
	g->sprite(182, 100, GL_FLIP_H, &t->start[0]);
	end(g);
}

// 5. boxes
static void boxes3D(const Gfx *g, const TexSet *t, int step)
{
	begin(g);
	if (step == 0) {
		g->boxFilled(10, 10, 60, 40, RGB15(31, 0, 0));
		g->boxFilled(40, 30, 90, 70, RGB15(0, 31, 0));
		g->boxFilled(19, 157, 19 + 192, 162, RGB15(23, 23, 23));      // the progress bar's back
		g->boxFilled(19, 157, 19 + 70, 162, RGB15(5, 20, 31));
		g->boxFilled(237, 140, 237 - 192, 145, RGB15(6, 6, 6));        // right to left
		g->boxFilled(237, 140, 237 - 40, 145, RGB15(31, 20, 0));
		g->boxFilled(100, 100, 100, 100, RGB15(31, 31, 31));           // one pixel
		g->boxFilled(110, 100, 111, 120, RGB15(1, 1, 1));
		g->boxFilled(-5, 80, 3, 90, RGB15(12, 0, 25));
		g->boxFilled(250, 5, 300, 20, RGB15(25, 12, 0));
		g->boxFilled(120, 185, 140, 210, RGB15(0, 0, 31));
		g->sprite(150, 20, GL_FLIP_NONE, t->t32);                      // a sprite after a box (texture rebound)
		g->boxFilled(160, 30, 170, 40, RGB15(31, 31, 0));
	} else {
		g->boxFilled(0, 0, 256, 192, RGB15(31, 31, 31));               // the menu's white screen
		for (int i = 0; i < 8; i++)
			g->box(8 + i * 30, 8 + i * 20, 30 + i * 30, 30 + i * 22, (u16)colour(40 + (u32)i));
		g->box(-4, 100, 20, 120, RGB15(31, 0, 31));
		g->box(240, 170, 270, 200, RGB15(0, 31, 31));
	}
	end(g);
}

// 6. vertex colour tints
static void tints3D(const Gfx *g, const TexSet *t, int step)
{
	(void)step;
	begin(g);
	const u16 c[8] = { RGB15(31, 31, 31), RGB15(16, 16, 16), RGB15(0, 31, 0), RGB15(5, 10, 20),
	                   RGB15(31, 0, 15), RGB15(1, 1, 1), RGB15(0, 0, 0), RGB15(24, 28, 30) };
	for (int i = 0; i < 8; i++) {
		g->color(c[i]);
		g->sprite(4 + (i % 4) * 64, (i / 4) * 64, GL_FLIP_NONE, t->t64);
		g->sprite(20 + i * 28, 140, GL_FLIP_NONE, &t->icon[i % 3][0]);
	}
	g->color(RGB15(18, 18, 18));
	g->sprite(20, 172, GL_FLIP_NONE, t->rgb256);
	g->boxFilled(200, 172, 250, 190, RGB15(20, 5, 5));    // a box sets its own colour and resets it
	g->sprite(100, 172, GL_FLIP_NONE, t->t16);
	end(g);
}

// 7. palette changes between frames
static void palette3D(const Gfx *g, const TexSet *t, int step)
{
	(void)step;
	begin(g);
	for (int i = 0; i < 3; i++)
		for (int f = 0; f < 4; f++)
			g->sprite(10 + f * 40, 10 + i * 40, GL_FLIP_NONE, &t->icon[i][f]);
	g->sprite(180, 10, GL_FLIP_NONE, &t->dialog[17]);
	g->sprite(180, 40, GL_FLIP_NONE, t->rgb256);
	end(g);
}

static void paletteBetween(const Gfx *g, const TexSet *t, int step)
{
	u16 p[16];
	for (int i = 0; i < 16; i++)
		p[i] = colour(7000 + (u32)(step * 16 + i));
	// an animated icon's palette (iconHandler: glColorSubTableEXT on the bound texture)
	g->bindTexture(0, t->iconId[step % 3]);
	g->colorSubTable(0, 16, p);
	g->bindTexture(0, t->dialogId);
	g->colorSubTable(3, 5, p + 8);
	g->bindTexture(0, 0);
}

// 8. colour 0: transparent, and opaque without GL_TEXTURE_COLOR0_TRANSPARENT
static void trans3D(const Gfx *g, const TexSet *t, int step)
{
	(void)step;
	begin(g);
	g->sprite(10, 10, GL_FLIP_NONE, t->opaque0);
	g->sprite(30, 30, GL_FLIP_NONE, t->t32);
	g->sprite(60, 10, GL_FLIP_H, t->opaque0);
	for (int i = 0; i < 4; i++)
		g->sprite(100 + i * 36, 60, GL_FLIP_NONE, &t->start[i % 3]);
	g->sprite(10, 100, GL_FLIP_NONE, t->rgba);
	g->sprite(50, 100, GL_FLIP_NONE, t->rgb);
	g->sprite(90, 100, GL_FLIP_NONE, t->rgb4);
	end(g);
}

// 9. priorities
static void prioSetup(void)
{
	bg3Picture(90, 7);
	bg2Text(91, 70);
	objPalettes();
	objSprite(0, 20, 20, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, false, 0, 2, 0, 0, false, 92);
	objSprite(1, 60, 40, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, false, 4, 3, 1, ATTR1_FLIP_X, false, 93);
	objSprite(2, 100, 60, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, true, 8, 0, 2, 0, false, 94);
	objSprite(3, 140, 80, ATTR0_WIDE, ATTR1_SIZE_32, 32, 16, false, 16, 5, 3, ATTR1_FLIP_Y, false, 95);
	objSprite(4, 30, 26, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, false, 20, 6, 0, 0, false, 96);   // OAM order among equals
}

static void prioRegs(Regs2D *r, int step)
{
	static const u8 order[4][3] = { { 0, 1, 3 }, { 1, 0, 2 }, { 2, 1, 0 }, { 2, 2, 2 } };   // BG2, 3D, BG3
	r->bgcnt[2] = (u16)((r->bgcnt[2] & ~3) | order[step][0]);
	r->bgcnt[0] = (u16)((r->bgcnt[0] & ~3) | order[step][1]);
	r->bgcnt[3] = (u16)((r->bgcnt[3] & ~3) | order[step][2]);
	r->bldcnt = 0;
}

static void prio3D(const Gfx *g, const TexSet *t, int step)
{
	(void)step;
	begin(g);
	for (int i = 0; i < 6; i++)
		g->sprite(10 + i * 40, 30 + (i % 2) * 30, GL_FLIP_NONE, t->t64);
	g->boxFilled(0, 150, 255, 170, RGB15(10, 20, 30));
	end(g);
}

// 10. brightness fades (BLDY), and which layers take them
static void fadeSetup(void)
{
	bg3Picture(100, 11);
	bg2Text(101, 50);
	objPalettes();
	objSprite(0, 180, 20, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, false, 0, 1, 0, 0, false, 102);
	objSprite(1, 200, 120, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, false, 4, 2, 2, 0, true, 103);
}

static void fadeRegs(Regs2D *r, int step)
{
	static const u16 bld[7] = {
		BLEND_SRC_BG3 | BLEND_FADE_BLACK, BLEND_SRC_BG3 | BLEND_FADE_BLACK, BLEND_SRC_BG3 | BLEND_FADE_BLACK,
		BLEND_SRC_BG3 | BLEND_FADE_WHITE, BLEND_SRC_BG0 | BLEND_SRC_BG2 | BLEND_FADE_BLACK,
		BLEND_SRC_SPRITE | BLEND_SRC_BACKDROP | BLEND_SRC_BG3 | BLEND_FADE_WHITE,
		BLEND_SRC_BG0 | BLEND_SRC_BG3 | BLEND_FADE_WHITE,
	};
	static const u8 evy[7] = { 0, 6, 16, 9, 11, 5, 20 };
	r->bldcnt = bld[step];
	r->bldy = evy[step];
}

static void fade3D(const Gfx *g, const TexSet *t, int step)
{
	(void)step;
	begin(g);
	g->sprite(10, 10, GL_FLIP_NONE, t->t128);
	g->color(RGB15(17, 23, 9));
	g->sprite(140, 60, GL_FLIP_NONE, t->t64);
	g->color(RGB15(31, 31, 31));
	g->boxFilled(20, 150, 100, 170, RGB15(31, 31, 31));
	g->boxFilled(110, 150, 170, 170, RGB15(0, 0, 0));
	end(g);
}

// 11. the 8-bit BG2 with its palette, over BG3 and 3D
static void bg2Setup(void)
{
	bg3Picture(110, 0);
	bg2Text(111, 95);
	u8 *p = sceneBg2();
	for (int x = 0; x < 256; x++) {                         // every palette entry once
		p[180 * 256 + x] = (u8)x;
		p[181 * 256 + x] = (u8)(255 - x);
	}
}

static void bg2_3D(const Gfx *g, const TexSet *t, int step)
{
	(void)step;
	begin(g);
	g->sprite(60, 40, GL_FLIP_NONE, t->t128);
	end(g);
}

// 12. alpha blending: BG2 over BG3, 3D over a second target, semi-transparent sprites
static void alphaSetup(void)
{
	bg3Picture(120, 9);
	bg2Text(121, 80);
	objPalettes();
	objSprite(0, 20, 100, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, false, 0, 1, 0, 0, true, 122);
	objSprite(1, 40, 110, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, true, 4, 0, 1, 0, true, 123);
	objSprite(2, 200, 20, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, false, 12, 4, 0, 0, false, 124);
}

static void alphaRegs(Regs2D *r, int step)
{
	static const u16 bld[4] = {
		BLEND_ALPHA | BLEND_SRC_BG2 | BLEND_DST_BG3 | BLEND_DST_BG0,
		BLEND_ALPHA | BLEND_SRC_BG2 | BLEND_SRC_SPRITE | BLEND_DST_BG3 | BLEND_DST_BACKDROP,
		BLEND_DST_BG3 | BLEND_DST_BG2,                       // no effect: the 3D layer and sprites over targets
		BLEND_ALPHA | BLEND_SRC_BG0 | BLEND_DST_BG3 | BLEND_DST_BG2,
	};
	static const u16 alpha[4] = { 9 | (7 << 8), 16 | (16 << 8), 4 | (12 << 8), 20 | (3 << 8) };
	r->bldcnt = bld[step];
	r->bldalpha = alpha[step];
}

static void alpha3D(const Gfx *g, const TexSet *t, int step)
{
	(void)step;
	begin(g);
	g->sprite(80, 20, GL_FLIP_NONE, t->t64);
	g->sprite(120, 90, GL_FLIP_NONE, t->t64);
	g->boxFilled(0, 170, 255, 180, RGB15(31, 10, 10));
	end(g);
}

// 13. the menu's carousel at rest (graphics.cpp vBlankHandler, DSi theme,
// cursor on the third tile: titleboxXpos 116, spacing 58, tiles at y 85,
// icons 16 in and 12 down, the start border at 81, the action label at 143,
// the bubble tip at 122,80, the shoulder arrows at 0,171 and 224,171)
static void carouselSetup(void)
{
	bg3Picture(130, 0);
	bg2Text(131, 30);
	objPalettes();
	objSprite(0, 118, 50, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, false, 0, 1, 0, 0, false, 132);   // a navFx sprite
}

static void carouselRegs(Regs2D *r, int step)
{
	r->bldy = step == 1 ? 6 : 0;                        // the bottom screen dimmed (fileBrowse's BLDY steps)
}

static void carousel3D(const Gfx *g, const TexSet *t, int step)
{
	const int titleboxXpos = 116, spacing = 58, cur = 2;
	begin(g);
	const int dim = step == 1 ? 20 : 31;
	g->color(RGB15(dim, dim, dim));
	g->sprite(0, 171, GL_FLIP_NONE, &t->arrow[0]);
	g->sprite(224, 171, GL_FLIP_H, &t->arrow[0]);
	g->sprite(66 - titleboxXpos, 81, GL_FLIP_NONE, t->brace);
	int boxX = 0;
	for (int pos = 0; pos <= cur + 3; pos++) {
		boxX = 96 + pos * spacing + (pos < cur ? -7 : pos > cur ? 7 : 0);
		const int iconX = boxX + 16;
		g->sprite(boxX - titleboxXpos, 85, GL_FLIP_NONE, &t->box[pos == 4 ? 1 : 0]);
		if (pos != 4)
			g->sprite(iconX - titleboxXpos, 85 + 12, pos == 3 ? GL_FLIP_H : GL_FLIP_NONE, &t->icon[pos % 3][pos]);
	}
	g->sprite(boxX + spacing + 20 - titleboxXpos, 81, GL_FLIP_H, t->brace);
	g->sprite(96, 81, GL_FLIP_NONE, &t->start[1]);
	g->sprite(96 + 32, 81, GL_FLIP_H, &t->start[1]);
	g->sprite(96, 143, GL_FLIP_NONE, &t->sel[1]);
	g->sprite(122, 80, GL_FLIP_NONE, t->bubble);
	g->color(RGB15(31, 31, 31));
	if (step == 2) {
		// the dialog box sliding up over the row (drawDbox: 16x12 tiles at dbox_Ypos)
		const int dboxY = 37;
		for (int y = 0; y < 12; y++)
			for (int x = 0; x < 16; x++)
				g->sprite(x * 16, dboxY + y * 16, GL_FLIP_NONE, &t->dialog[(y * 16 + x) & 255]);
		g->sprite(24, dboxY + 24, GL_FLIP_NONE, &t->icon[0][0]);
	}
	end(g);
}

// 14. two glBegin2D in one frame: equal depths, the hardware's Y-sort decides
static void ties3D(const Gfx *g, const TexSet *t, int step)
{
	(void)step;
	begin(g);
	g->sprite(20, 20, GL_FLIP_NONE, t->t64);
	g->sprite(100, 60, GL_FLIP_NONE, t->t64);
	g->sprite(160, 10, GL_FLIP_NONE, t->t64);
	end(g);
	begin(g);
	g->sprite(40, 30, GL_FLIP_H, t->t64);               // same depth as the first: under or over by the Y-sort
	g->sprite(110, 40, GL_FLIP_NONE, t->t64);
	g->sprite(150, 30, GL_FLIP_V, t->t64);
	end(g);
}

// 15. texture formats and parameters
static void formats3D(const Gfx *g, const TexSet *t, int step)
{
	begin(g);
	if (step == 0) {
		g->sprite(0, 0, GL_FLIP_NONE, t->rgb256);
		g->sprite(70, 0, GL_FLIP_H, t->rgb256);
		g->sprite(140, 0, GL_FLIP_NONE, t->rgba);
		g->sprite(180, 0, GL_FLIP_V, t->rgb);
		g->sprite(220, 0, GL_FLIP_NONE, t->rgb4);
		g->color(RGB15(20, 25, 31));
		g->sprite(0, 70, GL_FLIP_NONE, t->rgba);
		g->sprite(40, 70, GL_FLIP_NONE, t->rgb4);
		g->color(RGB15(31, 31, 31));
	} else {
		// sprites wider and taller than their texture: clamp, repeat, mirrored repeat
		Img big = { 80, 70, -20, -10, t->t32[0].textureID };
		g->sprite(0, 0, GL_FLIP_NONE, &big);
		Img bigWrap = { 80, 70, -20, -10, t->wrap[0].textureID };
		g->sprite(85, 0, GL_FLIP_NONE, &bigWrap);
		Img bigFlip = { 80, 70, -20, -10, t->wrapFlip[0].textureID };
		g->sprite(170, 0, GL_FLIP_NONE, &bigFlip);
		Img wide = { 250, 20, 5, 3, t->wrap[0].textureID };
		g->sprite(3, 100, GL_FLIP_H, &wide);
		Img tall = { 30, 60, 3, 40, t->wrapFlip[0].textureID };
		g->sprite(40, 125, GL_FLIP_V, &tall);
	}
	end(g);
}

// 16. sprites of every kind the compositor draws, and BG3 through an affine matrix
static void spritesSetup(void)
{
	bg3Picture(160, 5);
	objPalettes();
	objSprite(0, -8, 10, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, false, 0, 1, 0, 0, false, 161);
	objSprite(1, 240, 30, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, true, 4, 0, 0, ATTR1_FLIP_X, false, 162);
	objSprite(2, 100, 180, ATTR0_TALL, ATTR1_SIZE_32, 16, 32, false, 12, 2, 0, ATTR1_FLIP_Y, false, 163);
	objSprite(3, 60, 240, ATTR0_SQUARE, ATTR1_SIZE_32, 32, 32, false, 16, 3, 0, 0, false, 164);   // wraps to the top
	objSprite(4, 500, 60, ATTR0_WIDE, ATTR1_SIZE_32, 32, 16, true, 20, 0, 3, ATTR1_FLIP_X | ATTR1_FLIP_Y, false, 165);
	objSprite(5, 130, 90, ATTR0_SQUARE, (1 << 14), 16, 16, false, 24, 7, 1, 0, false, 166);
	objSprite(6, 136, 96, ATTR0_SQUARE, (3 << 14), 64, 64, false, 28, 8, 1, 0, false, 167);
}

static void spritesRegs(Regs2D *r, int step)
{
	r->bldcnt = 0;
	if (step == 1) {
		r->pa[1] = 0x80;          // BG3 magnified and moved (wraps off)
		r->pd[1] = 0xC0;
		r->pb[1] = 0x10;
		r->x[1] = 30 << 8;
		r->y[1] = -(12 << 8);
	} else if (step == 2) {
		r->bgcnt[3] |= BG_WRAP_ON;
		r->pa[1] = 0x140;
		r->pc[1] = -0x20;
		r->x[1] = -(50 << 8) + 0x40;
		r->y[1] = 100 << 8;
	}
}

static void sprites3D(const Gfx *g, const TexSet *t, int step)
{
	(void)step;
	begin(g);
	g->sprite(120, 70, GL_FLIP_NONE, t->t64);
	end(g);
}

// 17. textures loaded again: the same size into the same memory (the icon
// snapshots), another size (new memory), a new palette, a deleted name reused
typedef struct Dyn { int a, c; int aw, ah, cw, ch; } Dyn;
static Dyn s_dyn[2];
static Dyn *dynFor(const Gfx *g) { return &s_dyn[g->name[0] == 's']; }

static void upload4(const Gfx *g, int w, int h, u32 seed, bool palette)
{
	tex4(s_buf, w, h, seed, 25);
	g->texImage2D(GL_RGB16, sizeOf(w), sizeOf(h), PARAM, s_buf);
	if (palette) {
		pal16(s_pal, seed + 500);
		g->colorTable(16, s_pal);
	}
}

static void reload3D(const Gfx *g, const TexSet *t, int step)
{
	Dyn *d = dynFor(g);
	if (step == 0) {
		g->genTextures(1, &d->a);
		g->bindTexture(0, d->a);
		upload4(g, 32, 32, 41, true);
		d->aw = d->ah = 32;
		d->c = 0;
	}
	begin(g);
	const Img a = { d->aw, d->ah, 0, 0, d->a };
	for (int i = 0; i < 4; i++)
		g->sprite(10 + i * 40, 10, i == 1 ? GL_FLIP_H : i == 2 ? GL_FLIP_V : GL_FLIP_NONE, &a);
	if (d->c) {
		const Img c = { d->cw, d->ch, 0, 0, d->c };
		g->sprite(20, 80, GL_FLIP_NONE, &c);
		g->sprite(120, 80, GL_FLIP_H, &c);
	}
	g->sprite(200, 120, GL_FLIP_NONE, t->t16);
	end(g);
}

static void reloadBetween(const Gfx *g, const TexSet *t, int step)
{
	(void)t;
	Dyn *d = dynFor(g);
	if (step == 1) {
		g->bindTexture(0, d->a);
		upload4(g, 32, 32, 42, false);             // the same size: the same memory, new texels
		u16 p[6];
		for (int i = 0; i < 6; i++)
			p[i] = colour(4200 + (u32)i);
		g->colorSubTable(4, 6, p);
		g->genTextures(1, &d->c);
		g->bindTexture(0, d->c);
		upload4(g, 64, 32, 43, true);
		d->cw = 64;
		d->ch = 32;
	} else if (step == 2) {
		g->deleteTextures(1, &d->c);                // its name goes back for reuse
		g->bindTexture(0, d->a);
		upload4(g, 16, 16, 44, true);               // another size: new memory; a new palette
		d->aw = d->ah = 16;
		g->genTextures(1, &d->c);                   // takes the deleted name
		g->bindTexture(0, d->c);
		upload4(g, 32, 64, 45, true);
		d->cw = 32;
		d->ch = 64;
	}
	g->bindTexture(0, 0);
}

static const Scene kScenes[] = {
	{ "flips", 1, NULL, NULL, flips3D, false, NULL },
	{ "sizes", 2, NULL, NULL, sizes3D, true, NULL },
	{ "edges", 3, NULL, NULL, edges3D, true, NULL },
	{ "overlap", 1, NULL, NULL, overlap3D, false, NULL },
	{ "boxes", 2, NULL, NULL, boxes3D, true, NULL },
	{ "tints", 1, NULL, NULL, tints3D, false, NULL },
	{ "palette", 3, NULL, NULL, palette3D, false, paletteBetween },
	{ "transparent", 1, NULL, NULL, trans3D, false, NULL },
	{ "priorities", 4, prioSetup, prioRegs, prio3D, false, NULL },
	{ "fades", 7, fadeSetup, fadeRegs, fade3D, false, NULL },
	{ "bg2 8-bit", 1, bg2Setup, NULL, bg2_3D, false, NULL },
	{ "alpha", 4, alphaSetup, alphaRegs, alpha3D, false, NULL },
	{ "carousel", 3, carouselSetup, carouselRegs, carousel3D, true, NULL },
	{ "ties", 1, NULL, NULL, ties3D, false, NULL },
	{ "formats", 2, NULL, NULL, formats3D, true, NULL },
	{ "sprites", 3, spritesSetup, spritesRegs, sprites3D, false, NULL },
	{ "reload", 3, NULL, NULL, reload3D, true, reloadBetween },
};

int sceneCount(void) { return (int)(sizeof(kScenes) / sizeof(kScenes[0])); }
const Scene *sceneGet(int n) { return &kScenes[n]; }
int sceneFind(const char *name)
{
	for (int i = 0; i < sceneCount(); i++)
		if (!strcmp(kScenes[i].name, name))
			return i;
	return 0;
}
