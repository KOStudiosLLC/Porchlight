// One 2D engine composed into a frame: hgCompose.h says what and why.
//
// Two paths with one result. The general path is the 2D engine's own order,
// a line at a time: the backdrop, then for each priority from 3 to 0 the
// enabled BGs from BG3 to BG0 and the sprites of that priority, each pixel
// pushing the one it covers down to the second-target slot; then the colour
// effect on the top pixel with the one below it, in the engine's 6-bit
// arithmetic (melonDS ColorComposite). The painter path is the same order
// written straight into the line in 15 bits, for frames whose effects never
// look at the pixel below (no second-target bit in BLDCNT: brightness
// changes and nothing else) - the menu's two engines. The parity ROM checks
// both against the real engine.
// Guest hello draws its own frames: none of this is linked into it.
#if !defined(HOME_GUEST) || defined(HOME_GUEST_MENU)
#include <string.h>
#include "hgCompose.h"
#include "hgGl2d.h"

#if defined(ARM9) && !defined(HG_HOST_TEST)
#define HG_ARM_CODE __attribute__((target("arm")))
#else
#define HG_ARM_CODE
#endif

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int16_t s16;
typedef int32_t s32;

uint32_t hgComposeLastPath;

// ---------------------------------------------------------------------------
// Sprites: the frame's drawable OAM entries, in the engine's drawing order
// (priority 3 to 0, then OAM index 127 to 0: the last written wins).
// ---------------------------------------------------------------------------
typedef struct HgSprite {
	const u8 *gfx;          // its first tile
	s16 x;                  // -256..255
	u8 y, w, h;             // y as OAM holds it (lines wrap at 256)
	u8 prio, bpp8, hflip, vflip, semi, pal;
} HgSprite;

static HgSprite s_spr[128];
static int s_nSpr;
static u32 s_obj[256];      // colour | 0x8000 | priority << 16 | flag << 24 (0 = no sprite pixel)

static const u8 kObjW[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
static const u8 kObjH[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};

static void spritesPrepare(const HgEngineView *e)
{
	s_nSpr = 0;
	// no OBJ layer, or 2D mapping (the menu uses 1D; today's backend drew none either)
	if (!(e->dispcnt & (1u << 12)) || !(e->dispcnt & (1u << 4)))
		return;
	const u32 shift = 5u + ((e->dispcnt >> 20) & 3u);
	for (int prio = 3; prio >= 0; prio--) {
		for (int i = 127; i >= 0; i--) {
			const u16 a0 = e->oam[i * 4], a1 = e->oam[i * 4 + 1], a2 = e->oam[i * 4 + 2];
			if (((a2 >> 10) & 3) != (u32)prio)
				continue;
			if (a0 & 0x0100)
				continue;                   // affine (not composed, as today)
			if (a0 & 0x0200)
				continue;                   // hidden
			const u32 mode = (a0 >> 10) & 3u;
			if (mode >= 2)
				continue;                   // window and bitmap sprites (not composed, as today)
			const u32 shape = (a0 >> 14) & 3u, size = (a1 >> 14) & 3u;
			if (shape == 3)
				continue;
			HgSprite *s = &s_spr[s_nSpr];
			s->w = kObjW[shape][size];
			s->h = kObjH[shape][size];
			s32 x = a1 & 0x1FF;
			if (x >= 256)
				x -= 512;
			if (x <= -(s32)s->w)
				continue;
			s->x = (s16)x;
			s->y = (u8)(a0 & 0xFF);
			s->bpp8 = (a0 & 0x2000) != 0;
			s->hflip = (a1 & 0x1000) != 0;
			s->vflip = (a1 & 0x2000) != 0;
			s->semi = mode == 1;
			s->pal = (u8)(a2 >> 12);
			s->prio = (u8)prio;
			s->gfx = e->objVram + ((u32)(a2 & 0x3FF) << shift);
			s_nSpr++;
		}
	}
}

// The OBJ line: each sprite's row, later sprites over earlier ones. True when
// any sprite pixel is on the line.
static bool spritesLine(const HgEngineView *e, int y)
{
	bool any = false;
	for (int n = 0; n < s_nSpr; n++) {
		const HgSprite *s = &s_spr[n];
		const u32 row = (u32)(y - s->y) & 0xFFu;
		if (row >= s->h)
			continue;
		if (!any) {
			memset(s_obj, 0, sizeof(s_obj));
			any = true;
		}
		const int ty = s->vflip ? s->h - 1 - (int)row : (int)row;
		const u32 tileBytes = s->bpp8 ? 64u : 32u, rowBytes = s->bpp8 ? 8u : 4u;
		const u32 attr = 0x8000u | ((u32)s->prio << 16) | ((s->semi ? 0x80u : 0x10u) << 24);
		const u16 *pal = e->objPal + (s->bpp8 ? 0 : s->pal * 16u);
		const u8 *limit = e->objVram + e->objVramBytes;
		for (int px = 0; px < s->w; px++) {
			const int sx = s->x + px;
			if (sx < 0 || sx >= 256)
				continue;
			const int tx = s->hflip ? s->w - 1 - px : px;
			const u32 t = (u32)((ty / 8) * (s->w / 8) + tx / 8);
			const u8 *r = s->gfx + t * tileBytes + (u32)(ty & 7) * rowBytes;
			if (r + rowBytes > limit)
				continue;
			u32 idx;
			if (s->bpp8)
				idx = r[tx & 7];
			else
				idx = (r[(tx & 7) >> 1] >> ((tx & 1) * 4)) & 15u;
			if (!idx)
				continue;
			s_obj[sx] = (pal[idx] & 0x7FFFu) | attr;
		}
	}
	return any;
}

// ---------------------------------------------------------------------------
// Extended bitmap BGs (BG2, BG3 in modes 3-5 with BGxCNT bit 7)
// ---------------------------------------------------------------------------
static bool bgIsBitmap(const HgEngineView *e, int bg)
{
	const u32 mode = e->dispcnt & 7u;
	if (!(e->dispcnt & (0x100u << bg)))
		return false;
	if (bg == 3)
		return mode >= 3 && mode <= 5 && (e->bgcnt[3] & 0x80);
	if (bg == 2)
		return mode == 5 && (e->bgcnt[2] & 0x80);
	return false;
}

// Calls put(x, colour15) for each opaque pixel of the line. The affine
// reference point after y lines is the register's plus y times (pb, pd).
typedef struct HgBgLine {
	const u8 *vram;
	u32 vramBytes, base, xmask, ymask, yshift, ofx, ofy;
	s32 rx, ry, pa, pc;
	bool direct, identity;
	const u16 *pal;
} HgBgLine;

HG_ARM_CODE
static void bgLineSetup(const HgEngineView *e, int bg, int y, HgBgLine *b)
{
	const u16 cnt = e->bgcnt[bg];
	switch (cnt & 0xC000) {
	case 0x0000: b->xmask = 0x07FFF; b->ymask = 0x07FFF; b->yshift = 7; break;
	case 0x4000: b->xmask = 0x0FFFF; b->ymask = 0x0FFFF; b->yshift = 8; break;
	case 0x8000: b->xmask = 0x1FFFF; b->ymask = 0x0FFFF; b->yshift = 9; break;
	default:     b->xmask = 0x1FFFF; b->ymask = 0x1FFFF; b->yshift = 9; break;
	}
	b->ofx = (cnt & 0x2000) ? 0 : ~b->xmask;
	b->ofy = (cnt & 0x2000) ? 0 : ~b->ymask;
	b->base = (u32)(cnt & 0x1F00) << 6;
	const int i = bg - 2;
	b->pa = e->bgpa[i];
	b->pc = e->bgpc[i];
	b->rx = e->bgx[i] + y * e->bgpb[i];
	b->ry = e->bgy[i] + y * e->bgpd[i];
	b->identity = b->pa == 0x100 && b->pc == 0;
	b->direct = (cnt & 0x04) != 0;
	b->vram = e->bgVram;
	b->vramBytes = e->bgVramBytes;
	b->pal = e->bgPal;
}

// The colour at the line's pixel x, or -1 (transparent). Sequential x only.
static inline s32 bgPixel(HgBgLine *b)
{
	const s32 fx = b->rx, fy = b->ry;
	b->rx += b->pa;
	b->ry += b->pc;
	if ((fx & b->ofx) || (fy & b->ofy))
		return -1;
	u32 off = ((((u32)fy & b->ymask) >> 8) << b->yshift) + (((u32)fx & b->xmask) >> 8);
	if (b->direct) {
		off = b->base + (off << 1);
		if (off + 2 > b->vramBytes)
			return -1;
		const u16 c = *(const u16 *)(b->vram + off);
		return (c & 0x8000) ? (s32)(c & 0x7FFF) : -1;
	}
	off = b->base + off;
	if (off >= b->vramBytes)
		return -1;
	const u8 c = b->vram[off];
	return c ? (s32)(b->pal[c] & 0x7FFF) : -1;
}

// ---------------------------------------------------------------------------
// Colour arithmetic in the engine's 6 bits (melonDS GPU2D_Soft.h)
// ---------------------------------------------------------------------------
static inline u32 to6(u32 c)
{
	return ((c & 0x001F) << 1) | ((c & 0x03E0) << 4) | ((c & 0x7C00) << 7);
}

static inline u16 to15(u32 v)
{
	return (u16)(((v >> 1) & 0x1F) | (((v >> 9) & 0x1F) << 5) | (((v >> 17) & 0x1F) << 10) | 0x8000);
}

static inline u32 blend4(u32 v1, u32 v2, u32 eva, u32 evb)
{
	u32 r = (((v1 & 0x00003F) * eva) + ((v2 & 0x00003F) * evb) + 0x000008) >> 4;
	u32 g = ((((v1 & 0x003F00) * eva) + ((v2 & 0x003F00) * evb) + 0x000800) >> 4) & 0x007F00;
	u32 b = ((((v1 & 0x3F0000) * eva) + ((v2 & 0x3F0000) * evb) + 0x080000) >> 4) & 0x7F0000;
	if (r > 0x00003F) r = 0x00003F;
	if (g > 0x003F00) g = 0x003F00;
	if (b > 0x3F0000) b = 0x3F0000;
	return r | g | b;
}

static inline u32 blend5(u32 v1, u32 v2)
{
	const u32 eva = ((v1 >> 24) & 0x1F) + 1, evb = 32 - eva;
	if (eva == 32)
		return v1 & 0x3F3F3F;
	u32 r = (((v1 & 0x00003F) * eva) + ((v2 & 0x00003F) * evb) + 0x000010) >> 5;
	u32 g = ((((v1 & 0x003F00) * eva) + ((v2 & 0x003F00) * evb) + 0x001000) >> 5) & 0x007F00;
	u32 b = ((((v1 & 0x3F0000) * eva) + ((v2 & 0x3F0000) * evb) + 0x100000) >> 5) & 0x7F0000;
	if (r > 0x00003F) r = 0x00003F;
	if (g > 0x003F00) g = 0x003F00;
	if (b > 0x3F0000) b = 0x3F0000;
	return r | g | b;
}

static inline u32 brightUp(u32 v, u32 f)
{
	u32 rb = v & 0x3F003F, g = v & 0x003F00;
	rb += ((((0x3F003F - rb) * f) + (0x8 * 0x010001)) >> 4) & 0x3F003F;
	g += ((((0x003F00 - g) * f) + (0x8 * 0x000100)) >> 4) & 0x003F00;
	return rb | g;
}

static inline u32 brightDown(u32 v, u32 f)
{
	u32 rb = v & 0x3F003F, g = v & 0x003F00;
	rb -= (((rb * f) + (0x7 * 0x010001)) >> 4) & 0x3F003F;
	g -= (((g * f) + (0x7 * 0x000100)) >> 4) & 0x003F00;
	return rb | g;
}

typedef struct HgFx { u32 bldcnt, eva, evb, evy, effect; } HgFx;

static void fxSetup(const HgEngineView *e, HgFx *fx)
{
	fx->bldcnt = e->bldcnt;
	fx->eva = e->bldalpha & 0x1F;
	if (fx->eva > 16) fx->eva = 16;
	fx->evb = (e->bldalpha >> 8) & 0x1F;
	if (fx->evb > 16) fx->evb = 16;
	fx->evy = e->bldy & 0x1F;
	if (fx->evy > 16) fx->evy = 16;
	fx->effect = (e->bldcnt >> 6) & 3;
}

// ColorComposite: the top pixel val1 over val2 (6-bit colour | flag << 24;
// flags: BGn 1 << n, OBJ 0x10, backdrop 0x20, 3D 0x40 | alpha, a
// semi-transparent sprite 0x80).
static inline u32 composite(const HgFx *fx, u32 val1, u32 val2)
{
	u32 flag1 = val1 >> 24;
	const u32 flag2 = val2 >> 24;
	u32 target2;
	if (flag2 & 0x80) target2 = 0x1000;
	else if (flag2 & 0x40) target2 = 0x0100;
	else target2 = flag2 << 8;
	if ((flag1 & 0x80) && (fx->bldcnt & target2))
		return blend4(val1, val2, fx->eva, fx->evb);
	if ((flag1 & 0x40) && (fx->bldcnt & target2))
		return blend5(val1, val2);
	if (flag1 & 0x80) flag1 = 0x10;
	else if (flag1 & 0x40) flag1 = 0x01;
	if (fx->bldcnt & flag1) {
		switch (fx->effect) {
		case 1:
			if (fx->bldcnt & target2)
				return blend4(val1, val2, fx->eva, fx->evb);
			break;
		case 2:
			return brightUp(val1, fx->evy);
		case 3:
			return brightDown(val1, fx->evy);
		}
	}
	return val1 & 0x3F3F3F;
}

// ---------------------------------------------------------------------------
// The general path
// ---------------------------------------------------------------------------
static u32 s_top[256], s_below[256], s_3d[256];

static inline void put6(int x, u32 v)
{
	s_below[x] = s_top[x];
	s_top[x] = v;
}

static void drawBgGeneral(const HgEngineView *e, int bg, int y)
{
	HgBgLine b;
	bgLineSetup(e, bg, y, &b);
	const u32 flag = (1u << bg) << 24;
	for (int x = 0; x < 256; x++) {
		const s32 c = bgPixel(&b);
		if (c >= 0)
			put6(x, to6((u32)c) | flag);
	}
}

static void composeLineGeneral(const HgEngineView *e, const HgFx *fx, int y, bool has3d, bool objLine, u16 *out)
{
	const u32 backdrop = to6(e->bgPal[0]) | (0x20u << 24);
	for (int x = 0; x < 256; x++) {
		s_top[x] = backdrop;
		s_below[x] = 0;
	}
	for (int prio = 3; prio >= 0; prio--) {
		if (bgIsBitmap(e, 3) && (e->bgcnt[3] & 3) == (u32)prio)
			drawBgGeneral(e, 3, y);
		if (bgIsBitmap(e, 2) && (e->bgcnt[2] & 3) == (u32)prio)
			drawBgGeneral(e, 2, y);
		if (has3d && (e->bgcnt[0] & 3) == (u32)prio) {
			for (int x = 0; x < 256; x++)
				if (s_3d[x] >> 24)
					put6(x, s_3d[x] | 0x40000000u);
		}
		if (objLine) {
			for (int x = 0; x < 256; x++) {
				const u32 o = s_obj[x];
				if ((o & 0x8000) && ((o >> 16) & 3) == (u32)prio)
					put6(x, to6(o & 0x7FFF) | (o & 0xFF000000u));
			}
		}
	}
	for (int x = 0; x < 256; x++)
		out[x] = to15(composite(fx, s_top[x], s_below[x]));
}

// ---------------------------------------------------------------------------
// The painter path: no effect reads the pixel below, so each layer's pixels
// are final as they are written (a brightness change applies to the pixels of
// its first-target layers as they are painted). The line is composed in a row
// the data cache keeps, then copied out once.
// ---------------------------------------------------------------------------
typedef struct HgLut { u16 c15[32]; u8 c6[64]; bool on; } HgLut;   // per channel

static void lutSetup(HgLut *l, const HgFx *fx, bool target)
{
	l->on = target && (fx->effect == 2 || fx->effect == 3) && fx->evy;
	if (!l->on) return;
	for (u32 c = 0; c < 64; c++) {
		u32 v = fx->effect == 2 ? brightUp(c, fx->evy) : brightDown(c, fx->evy);
		l->c6[c] = (u8)((v & 0x3F) >> 1);
	}
	for (u32 c = 0; c < 32; c++)
		l->c15[c] = l->c6[c << 1];
}

static inline u16 lut15(const HgLut *l, u32 c)
{
	if (!l->on)
		return (u16)(c | 0x8000);
	return (u16)(l->c15[c & 0x1F] | (l->c15[(c >> 5) & 0x1F] << 5) | (l->c15[(c >> 10) & 0x1F] << 10) | 0x8000);
}


static u16 s_bgPal15[2][256];   // the BG palette as BG2 and BG3 paint it (8-bit bitmaps; brightness applied)
static u16 s_objPal15[256];     // the OBJ palette as painted
static int s_sprFrom[5];        // s_spr from s_sprFrom[3 - prio] to s_sprFrom[4 - prio]: that priority

// A bitmap BG's line: whole-pixel identity rows straight from VRAM, any other
// matrix a pixel at a time.
static inline void fillRow(u16 *row, u16 c)
{
	const u32 v = c | ((u32)c << 16);
	for (int x = 0; x < 256; x += 8) {
		*(u32 *)(row + x) = v;
		*(u32 *)(row + x + 2) = v;
		*(u32 *)(row + x + 4) = v;
		*(u32 *)(row + x + 6) = v;
	}
}

// fill >= 0: this is the line's first layer; the backdrop (fill) goes where
// it has no pixel.
HG_ARM_CODE
static void paintBg(const HgEngineView *e, int bg, int y, const HgLut *l, u16 *row, s32 fill)
{
	HgBgLine b;
	bgLineSetup(e, bg, y, &b);
	const u16 cnt = e->bgcnt[bg];
	const u32 width = (b.xmask >> 8) + 1, height = (b.ymask >> 8) + 1;
	if (b.identity && !((b.rx | b.ry) & 0xFF)) {
		s32 sx = b.rx >> 8, sy = b.ry >> 8;
		const bool wrap = (cnt & 0x2000) != 0;
		if (wrap) {
			sy &= (s32)(height - 1);
		} else if (sy < 0 || sy >= (s32)height) {
			if (fill >= 0)
				fillRow(row, (u16)fill);
			return;                             // the line is outside the bitmap
		}
		// columns sx .. sx + 255: in one piece when they stay inside the bitmap
		if (sx >= 0 && sx + 256 <= (s32)width) {
			const u32 at = b.base + (((u32)sy << b.yshift) + (u32)sx) * (b.direct ? 2u : 1u);
			if (at + 256u * (b.direct ? 2u : 1u) <= b.vramBytes) {
				if (b.direct) {
					const u16 *src = (const u16 *)(b.vram + at);
					if (!l->on && fill >= 0) {
						// the first layer: every pixel is written, the bitmap's or the backdrop
						const u32 bd = (u32)fill | ((u32)fill << 16);
						if (!((uintptr_t)src & 3) && !((uintptr_t)row & 3)) {
							const u32 *p = (const u32 *)src;
							u32 *q = (u32 *)row;
							for (int i = 0; i < 128; i += 8) {
								const u32 a = p[i], b = p[i+1], c = p[i+2], d = p[i+3];
								const u32 f = p[i+4], g = p[i+5], h = p[i+6], j = p[i+7];
								if ((a & b & c & d & f & g & h & j & 0x80008000u) == 0x80008000u) {
									q[i] = a; q[i+1] = b; q[i+2] = c; q[i+3] = d;
									q[i+4] = f; q[i+5] = g; q[i+6] = h; q[i+7] = j;
								} else {
									for (int k = i; k < i+8; ++k) {
										const u32 v = p[k];
										q[k] = ((v & 0x8000u) ? (v & 0xffffu) : (bd & 0xffffu)) |
										       ((v & 0x80000000u) ? (v & 0xffff0000u) : (bd & 0xffff0000u));
									}
								}
							}
						} else {
							for (int x = 0; x < 256; ++x) row[x] = src[x] & 0x8000 ? src[x] : (u16)fill;
						}
						return;
					}
					if (fill >= 0)
						fillRow(row, (u16)fill);
					if (!l->on) {
						for (int x = 0; x < 256; x += 2) {
							const u32 v = *(const u32 *)(src + x);
							if ((v & 0x80008000u) == 0x80008000u) {
								*(u32 *)(row + x) = v;
							} else {
								if (v & 0x8000u) row[x] = (u16)v;
								if (v & 0x80000000u) row[x + 1] = (u16)(v >> 16);
							}
						}
					} else {
						for (int x = 0; x < 256; x++) {
							const u16 c = src[x];
							if (c & 0x8000)
								row[x] = lut15(l, c & 0x7FFF);
						}
					}
				} else {
					const u8 *src = b.vram + at;
					const u16 *pal = s_bgPal15[bg - 2];
                    // First indexed layer, including the clip. Map transparent
                    // index zero to the backdrop and write each word once.
                    if (fill >= 0 && !((uintptr_t)row & 3)) {
                        u16 *table=s_bgPal15[bg-2];
                        const u16 zero=table[0];
                        table[0]=(u16)fill;
                        for (int x=0; x<256; x+=4) {
                            ((u32 *)row)[x/2]=table[src[x]] | ((u32)table[src[x+1]]<<16);
                            ((u32 *)row)[x/2+1]=table[src[x+2]] | ((u32)table[src[x+3]]<<16);
                        }
                        table[0]=zero;
                        return;
                    }
                    if (fill>=0) fillRow(row,(u16)fill);
					for (int x = 0; x < 256; x += 4) {
						if (!(x & 15)) {
							const u32 *p = (const u32 *)(src + x);
							if (!(p[0] | p[1] | p[2] | p[3])) { x += 12; continue; }
						}
						const u32 v = *(const u32 *)(src + x);
						if (!v)
							continue;
						if (v & 0xFF) row[x] = pal[v & 0xFF];
						if (v & 0xFF00) row[x + 1] = pal[(v >> 8) & 0xFF];
						if (v & 0xFF0000) row[x + 2] = pal[(v >> 16) & 0xFF];
						if (v >> 24) row[x + 3] = pal[v >> 24];
					}
				}
				return;
			}
		}
	}
	if (fill >= 0)
		fillRow(row, (u16)fill);
	for (int x = 0; x < 256; x++) {
		const s32 c = bgPixel(&b);
		if (c < 0)
			continue;
		row[x] = lut15(l, (u32)c);
	}
}

// The sprites of one priority straight into the row, the lower OAM index last.
HG_ARM_CODE
static void paintSprites(const HgEngineView *e, int y, int prio, u16 *row)
{
	const u8 *limit = e->objVram + e->objVramBytes;
	for (int n = s_sprFrom[3 - prio]; n < s_sprFrom[4 - prio]; n++) {
		const HgSprite *s = &s_spr[n];
		const u32 r = (u32)(y - s->y) & 0xFFu;
		if (r >= s->h)
			continue;
		const int ty = s->vflip ? s->h - 1 - (int)r : (int)r;
		const u32 tileBytes = s->bpp8 ? 64u : 32u, rowBytes = s->bpp8 ? 8u : 4u;
		const u16 *pal = s_objPal15 + (s->bpp8 ? 0 : s->pal * 16u);
		const u8 *tileRow = s->gfx + (u32)(ty / 8) * (s->w / 8) * tileBytes + (u32)(ty & 7) * rowBytes;
		int px = 0, end = s->w;
		if (s->x < 0) px = -s->x;
		if (s->x + end > 256) end = 256 - s->x;
		for (; px < end; px++) {
			const int tx = s->hflip ? s->w - 1 - px : px;
			const u8 *t = tileRow + (u32)(tx / 8) * tileBytes;
			if (t + rowBytes > limit)
				continue;
			const u32 idx = s->bpp8 ? t[tx & 7] : (t[(tx & 7) >> 1] >> ((tx & 1) * 4)) & 15u;
			if (idx)
				row[s->x + px] = pal[idx];
		}
	}
}

HG_ARM_CODE
static void composeLinePainter(const HgEngineView *e, const HgLut luts[6], int y, int has3d, bool objLine,
                               u16 backdrop, u16 *out)
{
	u16 *row = out;
	if (!objLine && has3d == 2 && bgIsBitmap(e, 3) && bgIsBitmap(e, 2) &&
	    (e->bgcnt[3] & 3) >= (e->bgcnt[0] & 3) && (e->bgcnt[0] & 3) > (e->bgcnt[2] & 3)) {
		paintBg(e, 3, y, &luts[3], row, backdrop);
		hgGl3dPaintLine(y, row, luts[0].on ? luts[0].c6 : NULL);
		paintBg(e, 2, y, &luts[2], row, -1);
		return;
	}
	s32 fill = backdrop;                    // until the first layer has filled the row
	const u8 *fade3d = luts[0].on ? luts[0].c6 : NULL;
	for (int prio = 3; prio >= 0; prio--) {
		if (bgIsBitmap(e, 3) && (e->bgcnt[3] & 3) == (u32)prio) {
			paintBg(e, 3, y, &luts[3], row, fill);
			fill = -1;
		}
		if (bgIsBitmap(e, 2) && (e->bgcnt[2] & 3) == (u32)prio) {
			paintBg(e, 2, y, &luts[2], row, fill);
			fill = -1;
		}
		if (fill >= 0 && ((has3d && (e->bgcnt[0] & 3) == (u32)prio) || objLine)) {
			fillRow(row, (u16)fill);
			fill = -1;
		}
		if (has3d && (e->bgcnt[0] & 3) == (u32)prio) {
			if (has3d == 2) {
				hgGl3dPaintLine(y, row, fade3d);
			} else {
				for (int x = 0; x < 256; x++) {
					const u32 v = s_3d[x];
					if (!(v >> 24))
						continue;
					if (fade3d)
						row[x] = (u16)(fade3d[v & 0x3F] | (fade3d[(v >> 8) & 0x3F] << 5) | (fade3d[(v >> 16) & 0x3F] << 10) | 0x8000);
					else
						row[x] = to15(v);
				}
			}
		}
		if (objLine)
			paintSprites(e, y, prio, row);
	}
	if (fill >= 0)
		fillRow(row, (u16)fill);

}

void hgComposeFrame(const HgEngineView *e, uint16_t *out)
{
	hgComposeRefresh(e, out, false, 192);
}

void hgComposeRefresh(const HgEngineView *e, uint16_t *out, bool glOnly, int rows)
{
	HgFx fx;
	fxSetup(e, &fx);
	spritesPrepare(e);
	const bool want3d = e->engineA && (e->dispcnt & (1u << 3)) && (e->dispcnt & (1u << 8));
	bool has3d = false;
	if (want3d)
		has3d = hgGl3dFrameBegin();
	const bool painter = (e->bldcnt & 0x3F00) == 0;
	hgComposeLastPath = painter ? 1 : 2;
	if (!painter) {
		for (int y = 0; y < rows; y++) {
			if (has3d)
				hgGl3dLine(y, s_3d);
			const bool objLine = s_nSpr && spritesLine(e, y);
			composeLineGeneral(e, &fx, y, has3d, objLine, out + y * 256);
		}
		return;
	}
	HgLut luts[6];
	for (int i = 0; i < 6; i++)
		lutSetup(&luts[i], &fx, (e->bldcnt >> i) & 1);
	for (int i = 0; i < 256; i++) {
		s_bgPal15[0][i] = lut15(&luts[2], e->bgPal[i] & 0x7FFF);
		s_bgPal15[1][i] = lut15(&luts[3], e->bgPal[i] & 0x7FFF);
		s_objPal15[i] = lut15(&luts[4], e->objPal[i] & 0x7FFF);
	}
	// sprites by priority: s_spr is in drawing order, priority 3 first
	for (int p = 0, n = 0; p <= 4; p++) {
		while (n < s_nSpr && 3 - s_spr[n].prio < p)
			n++;
		s_sprFrom[p] = n;
	}
	const u16 backdrop = lut15(&luts[5], e->bgPal[0] & 0x7FFF);
	const int mode3d = !has3d ? 0 : hgGl3dPaintable() ? 2 : 1;
	int first = 0, end = rows;
	if (glOnly && want3d) hgGl3dDamage(&first, &end);
	for (int y = first; y < end; y++) {
		if (mode3d == 1)
			hgGl3dLine(y, s_3d);
		composeLinePainter(e, luts, y, mode3d, s_nSpr != 0, backdrop, out + y * 256);
	}
}

#endif
