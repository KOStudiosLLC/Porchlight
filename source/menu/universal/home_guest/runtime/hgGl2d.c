// A software gl2d for the Home guest: hgGl2d.h says what and why.
//
// Three parts, each written from what the hardware path does:
//   1. libnds 2.0's videoGL texture calls (videoGL.o, disassembled): texture
//      names, texel and palette memory (here RAM, allocated first-fit), the
//      TEXIMAGE_PARAM / PLTT_BASE words they program.
//   2. gl2d (gl2d.o, disassembled) over a small geometry engine: gl2d's
//      orthographic clip matrix, its vertices, texture coordinates and depth;
//      clipping, the viewport transform, W normalisation and Z as the DS
//      geometry engine does them (the rig's melonDS, GPU3D.cpp).
//   3. The rendering engine, one line at a time (melonDS GPU3D_Soft.cpp's
//      model of the hardware): polygon Y-sort, edge slopes and fill rules,
//      linear interpolation, texture lookup, modulation, the depth test and
//      the rear plane, for opaque polygons.
// Every rule here is checked against the real engine by the parity ROM
// (tools/home-guest/display-parity), which compiles this file as it is.
// Guest hello draws its own frames: none of this is linked into it.
#if !defined(HOME_GUEST) || defined(HOME_GUEST_MENU)
#include <stdint.h>
#include <string.h>
#include "hgGl2d.h"

#if defined(ARM9) && !defined(HG_HOST_TEST)
#include <calico/arm/common.h>
#define HG_IRQ_LOCK()      u32 hgIrqSaved_ = armIrqLockByPsr()
#define HG_IRQ_UNLOCK()    armIrqUnlockByPsr(hgIrqSaved_)
#define HG_ARM_CODE        __attribute__((target("arm")))
#else
#define HG_IRQ_LOCK()      ((void)0)
#define HG_IRQ_UNLOCK()    ((void)0)
#define HG_ARM_CODE
#endif

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;

volatile HgGx3dRegs __hg_3d = { .clearDepth = 0x7FFF, .flush = HG_GX_NO_FLUSH };
static HgGlStats s_stats;
// Texel or palette memory changed since the last hgGl3dTakeChanges() (the Home
// presenter composes the 3D layer again only when something it draws changed).
static volatile u8 s_texTouched;

// ===========================================================================
// Exact small divisions (the rasterizer's): floor(n / d) for 0 <= n < 2^32,
// 1 <= d <= 512, by a reciprocal and one correction step.
// ===========================================================================
static u32 s_recip[513];
static s32 s_recip18[257];          // (1 << 18) / n, the slope reciprocal
static bool s_tablesReady;

static void tablesInit(void)
{
	if (s_tablesReady)
		return;
	s_recip[0] = 0;
	s_recip[1] = 0xFFFFFFFFu;
	for (u32 d = 2; d <= 512; d++)
		s_recip[d] = (u32)(0x100000000ull / d);
	s_recip18[0] = 0;
	for (s32 n = 1; n <= 256; n++)
		s_recip18[n] = (1 << 18) / n;
	s_tablesReady = true;
}

static inline u32 udivq(u32 n, u32 d, u32 *rem)
{
	if (d > 512) {                       // not reached by the subset; kept exact
		*rem = n % d;
		return n / d;
	}
	u32 q = (u32)(((u64)n * s_recip[d]) >> 32);
	u32 r = n - q * d;
	if (d == 1) { q = n; r = 0; }
	else if (r >= d) { q++; r -= d; }
	*rem = r;
	return q;
}

// melonDS' Slope: (1 << 18) / ylen, C division (truncation toward zero).
static inline s32 recip18(s32 ylen)
{
	if (ylen > 0 && ylen <= 256)
		return s_recip18[ylen];
	if (ylen < 0 && ylen >= -256)
		return -s_recip18[-ylen];
	return (1 << 18) / ylen;
}

// ===========================================================================
// 1. Texture and palette memory, names (libnds videoGL.o)
// ===========================================================================
static u8 s_texMem[HG_GL_TEX_BYTES] __attribute__((aligned(32)));
static u16 s_palMem[HG_GL_PAL_BYTES / 2] __attribute__((aligned(32)));

typedef struct HgBlock { u32 off, size; } HgBlock;
typedef struct HgArena { HgBlock b[HG_GL_MAX_NAMES]; int n; u32 used, high; } HgArena;
static HgArena s_texArena, s_palArena;

// First fit, blocks kept in address order. Returns offset + 1, 0 when full.
static u32 arenaAlloc(HgArena *a, u32 bytes, u32 size, u32 align)
{
	if (!size || a->n >= HG_GL_MAX_NAMES)
		return 0;
	u32 at = 0;
	int i;
	for (i = 0; i <= a->n; i++) {
		at = (at + align - 1) & ~(align - 1);
		const u32 end = i < a->n ? a->b[i].off : bytes;
		if (at <= end && size <= end - at)
			break;
		if (i < a->n)
			at = a->b[i].off + a->b[i].size;
	}
	if (i > a->n)
		return 0;
	memmove(&a->b[i + 1], &a->b[i], (size_t)(a->n - i) * sizeof(HgBlock));
	a->b[i].off = at;
	a->b[i].size = size;
	a->n++;
	a->used += size;
	if (a->used > a->high)
		a->high = a->used;
	return at + 1;
}

static void arenaFree(HgArena *a, u32 handle)
{
	if (!handle)
		return;
	for (int i = 0; i < a->n; i++) {
		if (a->b[i].off != handle - 1)
			continue;
		a->used -= a->b[i].size;
		memmove(&a->b[i], &a->b[i + 1], (size_t)(a->n - i - 1) * sizeof(HgBlock));
		a->n--;
		return;
	}
}

typedef struct HgTex { u32 texFormat, texSize, block; u16 palIndex; u8 live; } HgTex;
typedef struct HgPal { u32 block; u16 addr, palSize; u32 refs; u8 live; } HgPal;
static HgTex s_tex[HG_GL_MAX_NAMES];
static HgPal s_pal[HG_GL_MAX_NAMES];
static int s_texCount = 1, s_palCount = 1;          // the next fresh name
static int s_texFree[HG_GL_MAX_NAMES], s_texFreeN;   // deleted names, reused last-in first-out
static int s_palFree[HG_GL_MAX_NAMES], s_palFreeN;
static int s_activeTex, s_activePal;
static u32 s_curClearColor;                          // libnds' glCurClearColor
static int s_gl2dTexture;                            // gl2d's gCurrentTexture
static s16 s_gl2dDepth;                              // gl2d's g_depth

static HgTex *texRecord(int name)
{
	return (name > 0 && name < HG_GL_MAX_NAMES && s_tex[name].live) ? &s_tex[name] : NULL;
}

static void noteNames(void)
{
	u32 live = 0;
	for (int i = 1; i < HG_GL_MAX_NAMES; i++)
		live += s_tex[i].live;
	if (live > s_stats.texNamesHigh)
		s_stats.texNamesHigh = live;
}

// removePaletteFromTexture
static void removePalette(HgTex *t)
{
	HgPal *p = &s_pal[t->palIndex];
	if (p->refs && --p->refs == 0) {
		if (s_palFreeN < HG_GL_MAX_NAMES)
			s_palFree[s_palFreeN++] = t->palIndex;
		arenaFree(&s_palArena, p->block);
		p->live = 0;
		p->block = 0;
		if (s_activePal == t->palIndex) {
			s_activePal = 0;
			__hg_3d.palFormat = 0;
		}
	}
	t->palIndex = 0;
}

void hgGlResetTextures(void)
{
	s_texTouched = 1;
	s_activeTex = s_activePal = 0;
	s_texFreeN = s_palFreeN = 0;
	s_texCount = s_palCount = 1;
	memset(s_tex, 0, sizeof(s_tex));
	memset(s_pal, 0, sizeof(s_pal));
	s_texArena.n = s_palArena.n = 0;
	s_texArena.used = s_palArena.used = 0;
}

int hgGlGenTextures(int n, int *names)
{
	if (n + s_texCount - s_texFreeN >= HG_GL_MAX_NAMES)
		return 0;
	for (int i = 0; i < n; i++) {
		int name = s_texFreeN ? s_texFree[--s_texFreeN] : s_texCount++;
		memset(&s_tex[name], 0, sizeof(HgTex));
		s_tex[name].live = 1;
		names[i] = name;
	}
	noteNames();
	return 1;
}

int hgGlDeleteTextures(int n, int *names)
{
	for (int i = 0; i < n; i++) {
		const int name = names[i];
		if (!name)
			continue;
		if ((u32)name >= 2048u || s_texFreeN == 2048)
			return 0;
		if (name < HG_GL_MAX_NAMES && s_texFreeN < HG_GL_MAX_NAMES)
			s_texFree[s_texFreeN++] = name;   // libnds keeps the name even when it had no texture
		HgTex *t = texRecord(name);
		if (t) {
			s_texTouched = 1;
			arenaFree(&s_texArena, t->block);
			if (t->palIndex)
				removePalette(t);
			memset(t, 0, sizeof(HgTex));
		}
		if (s_activeTex == name) {
			__hg_3d.texFormat = 0;
			s_activeTex = 0;
		}
		names[i] = 0;
	}
	return 1;
}

void hgGlBindTexture(int target, int name)
{
	(void)target;
	if (s_activeTex == name)
		return;
	HgTex *t = (name > 0 && name < HG_GL_MAX_NAMES && s_tex[name].live) ? &s_tex[name] : NULL;
	if (t) {
		__hg_3d.texFormat = t->texFormat;
		s_activeTex = name;
		if (t->palIndex) {
			__hg_3d.palFormat = s_pal[t->palIndex].addr;
			s_activePal = t->palIndex;
		} else {
			s_activePal = 0;
			__hg_3d.palFormat = 0;
		}
	} else {
		s_activeTex = 0;
		s_activePal = 0;
		__hg_3d.palFormat = 0;
		__hg_3d.texFormat = 0;
	}
}

// Bits per texel by GL_TEXTURE_TYPE_ENUM (videoGL.o's .rodata): the class a
// texture keeps its memory in when it is loaded again at the same size.
static const u8 kTexelBits[9] = { 0, 8, 2, 4, 8, 3, 8, 16, 16 };

int hgGlTexImage2D(int target, int empty1, int type, int sizeX, int sizeY, int empty2, int param, const void *texture)
{
	(void)target; (void)empty1; (void)empty2;
	if (!s_activeTex || type < 0 || type > 8 || sizeX < 0 || sizeX > 7 || sizeY < 0 || sizeY > 7)
		return 0;
	u32 size = 1u << (sizeX + sizeY + 6);          // texels
	switch (type) {
	case 2: case 5: size >>= 2; break;             // 2 bits (compressed: 2 bits + its index data)
	case 3: size >>= 1; break;
	case 7: case 8: size <<= 1; break;
	case 0: size = 0; break;
	default: break;                                // 1, 4, 6: a byte each
	}
	if (!size && type != 0)
		return 0;
	HgTex *t = texRecord(s_activeTex);
	if (!t)
		return 0;
	const u32 fmt = (u32)(type == 8 ? 7 : type) << 26;
	const u32 sizes = ((u32)sizeX << 20) | ((u32)sizeY << 23);
	if (!(t->texSize == size && t->block && kTexelBits[(t->texFormat >> 26) & 7] == kTexelBits[type])) {
		arenaFree(&s_texArena, t->block);
		t->block = 0;
		t->texSize = size;
		if (type == 0 || type == 5) {              // no texture; compressed textures are not in the subset
			t->texFormat = 0;
			if (type == 5)
				s_stats.unsupported++;
			return 0;
		}
		t->block = arenaAlloc(&s_texArena, HG_GL_TEX_BYTES, size, 8);
		if (!t->block) {
			t->texFormat = 0;
			s_stats.allocFailures++;
			return 0;
		}
	}
	t->texSize = size;
	const u32 oldFormat = t->texFormat;
	t->texFormat = ((((t->block - 1) >> 3) & 0xFFFF) | sizes | fmt) & 0x1FF0FFFF;
	t->texFormat |= (u32)param;
	if (t->texFormat != oldFormat)
		s_texTouched = 1;
	__hg_3d.texFormat = t->texFormat;
	if (texture) {
		u8 *dst = s_texMem + (t->block - 1);
		if (type == 8) {
			const u16 *src = (const u16 *)texture;
			for (u32 i = 0; i < size / 2; i++) {
				const u16 v = src[i] | 0x8000;
				if (((u16 *)dst)[i] != v) {
					((u16 *)dst)[i] = v;
					s_texTouched = 1;
				}
			}
		} else if (memcmp(dst, texture, size)) {
			memcpy(dst, texture, size);
			s_texTouched = 1;
		}
	}
	if (s_texArena.high > s_stats.texBytesHigh)
		s_stats.texBytesHigh = s_texArena.high;
	return 1;
}

void hgGlColorTableEXT(int target, int empty1, u16 width, int empty2, int empty3, const u16 *table)
{
	(void)target; (void)empty1; (void)empty2; (void)empty3;
	if (!s_activeTex)
		return;
	HgTex *t = texRecord(s_activeTex);
	if (!t)
		return;
	if (t->palIndex)
		removePalette(t);
	if (!width)
		return;
	const u32 format = (t->texFormat >> 26) & 7;
	const u32 shift = (format == 2 || (format == 0 && width <= 4)) ? 3 : 4;
	const u32 block = arenaAlloc(&s_palArena, HG_GL_PAL_BYTES, (u32)width * 2, 1u << shift);
	if (!block) {
		s_activePal = 0;
		__hg_3d.palFormat = 0;
		s_stats.allocFailures++;
		return;
	}
	int index;
	if (s_palFreeN)
		index = s_palFree[--s_palFreeN];
	else if (s_palCount < HG_GL_MAX_NAMES)
		index = s_palCount++;
	else {
		arenaFree(&s_palArena, block);
		s_activePal = 0;
		__hg_3d.palFormat = 0;
		s_stats.allocFailures++;
		return;
	}
	HgPal *p = &s_pal[index];
	p->block = block;
	p->addr = (u16)((block - 1) >> shift);
	p->palSize = (u16)(width * 2);
	p->refs = 1;
	p->live = 1;
	t->palIndex = (u16)index;
	__hg_3d.palFormat = p->addr;
	s_activePal = index;
	s_texTouched = 1;
	if (table)
		memcpy((u8 *)s_palMem + (block - 1), table, (size_t)width * 2);
	if (s_palArena.high > s_stats.palBytesHigh)
		s_stats.palBytesHigh = s_palArena.high;
}

void hgGlColorSubTableEXT(int target, int start, int count, int empty1, int empty2, const u16 *data)
{
	(void)target; (void)empty1; (void)empty2;
	if (count <= 0 || !s_activePal)
		return;
	const HgPal *p = &s_pal[s_activePal];
	if (!p->live || start < 0 || start + count > p->palSize / 2)
		return;
	u8 *dst = (u8 *)s_palMem + (p->block - 1) + start * 2;
	if (memcmp(dst, data, (size_t)count * 2)) {   // the menu reloads unchanged icon palettes every second
		memcpy(dst, data, (size_t)count * 2);
		s_texTouched = 1;
	}
}

// ===========================================================================
// 2. The geometry engine, for what gl2d submits
// ===========================================================================
typedef struct HgVtx {      // a stored vertex: after clipping and the viewport transform
	s16 x, y;               // FinalPosition (x 0-511, y 0-255)
	s16 s, t;               // texture coordinates (12.4)
	u32 rgb;                // FinalColor, 10 bits each (0, or colour * 16 + 15)
} HgVtx;
#define HG_VR(v) ((s32)((v)->rgb & 0x3FF))
#define HG_VG(v) ((s32)(((v)->rgb >> 10) & 0x3FF))
#define HG_VB(v) ((s32)(((v)->rgb >> 20) & 0x3FF))

typedef struct HgPoly {
	u32 attr;               // polygon attributes (latched at BEGIN)
	u32 texParam, texPal;
	u32 z;                  // FinalZ (the subset: equal at every vertex)
	u16 w;                  // FinalW, normalised (equal at every vertex)
	u16 v0;                 // first vertex in the list
	u8 nverts, vtop, vbot, facing;
	u8 ytop, ybot, degenerate, sprite;
} HgPoly;

typedef struct HgList {
	HgPoly poly[HG_GL_MAX_POLYS];
	HgVtx vtx[HG_GL_MAX_VERTS];
	u16 npoly, nvtx;
	u32 flushAttr;          // the flush that closed this list (bit 0 manual sort, bit 1 W-buffer)
	u32 serial;
} HgList;

// Three lists: the one the geometry side records into, the last one a flush
// closed, and the one the compositor draws. The geometry side (which may run in
// an interrupt) touches only the first two; the compositor takes the closed one
// at a frame start. A flush the compositor has not taken yet is replaced by the
// next one (a frame skipped), never mixed with it.
static HgList s_lists[3];
static HgList *s_rec = &s_lists[0], *s_done = &s_lists[1], *s_show = &s_lists[2];
static u32 s_serial, s_shownSerial;
static u32 s_flushAttr;     // FlushAttributes: the last flush's parameter

typedef struct HgVertex {   // a vertex in the geometry engine (melonDS' Vertex)
	s32 pos[4];
	s32 color[3];
	s32 tex[2];
	u32 fx, fy;             // FinalPosition
	bool clipped;
} HgVertex;

static s32 s_clip[16];      // the clip matrix: gl2d's orthographic projection (modelview identity)
static bool s_in2D;         // between glBegin2D and glEnd2D (else the clip matrix is not gl2d's)
static u32 s_polyMode, s_polyAttr;
static s16 s_rawS, s_rawT;
static s16 s_vx, s_vy, s_vz;
static HgVertex s_temp[4];
static int s_vnum;

static void takeFlush(void)
{
	const u32 f = __hg_3d.flush;
	if (f == HG_GX_NO_FLUSH)
		return;
	HG_IRQ_LOCK();
	__hg_3d.flush = HG_GX_NO_FLUSH;
	s_flushAttr = f & 3;
	s_rec->flushAttr = f & 3;
	s_rec->serial = ++s_serial;
	HgList *t = s_done;
	s_done = s_rec;
	s_rec = t;
	s_rec->npoly = s_rec->nvtx = 0;
	s_stats.swaps++;
	HG_IRQ_UNLOCK();
}

// glOrthof32(0, 256, 192, 0, -4096, 4096) as gl2d's SetOrtho sends it: every
// entry through the 64/32-bit divider (truncating), multiplied into an
// identity projection; the modelview is identity (glBegin2D).
static s32 divf32(s32 num, s32 den) { return (s32)(((s64)num << 12) / den); }
static void setOrtho(void)
{
	const s32 left = 0, right = 256, bottom = 192, top = 0, zNear = -(1 << 12), zFar = 1 << 12;
	memset(s_clip, 0, sizeof(s_clip));
	s_clip[0] = divf32(2 << 12, right - left);
	s_clip[5] = divf32(2 << 12, top - bottom);
	s_clip[10] = divf32(-(2 << 12), zFar - zNear);
	s_clip[12] = -divf32(right + left, right - left);
	s_clip[13] = -divf32(top + bottom, top - bottom);
	s_clip[14] = -divf32(zFar + zNear, zFar - zNear);
	s_clip[15] = 1 << 12;
}

// melonDS ClipSegment / ClipAgainstPlane / ClipPolygon (attributes on).
HG_ARM_CODE
static void clipSegment(int comp, s32 plane, HgVertex *out, const HgVertex *vin, const HgVertex *vout)
{
	const s64 fnum = (s64)vin->pos[3] - (s64)plane * vin->pos[comp];
	const s32 fden = (s32)(fnum - ((s64)vout->pos[3] - (s64)plane * vout->pos[comp]));
	for (int c = 0; c < 4; c++)
		if (c != comp)
			out->pos[c] = (s32)(vin->pos[c] + ((s64)(vout->pos[c] - vin->pos[c]) * fnum) / fden);
	out->pos[comp] = plane * out->pos[3];
	for (int c = 0; c < 3; c++)
		out->color[c] = (s32)(vin->color[c] + ((s64)(vout->color[c] - vin->color[c]) * fnum) / fden);
	for (int c = 0; c < 2; c++)
		out->tex[c] = (s32)(vin->tex[c] + ((s64)(vout->tex[c] - vin->tex[c]) * fnum) / fden);
	out->clipped = true;
}

HG_ARM_CODE
static int clipAgainstPlane(int comp, HgVertex *v, int n, u32 attr)
{
	HgVertex temp[10];
	int c = 0;
	for (int i = 0; i < n; i++) {
		const int prev = i ? i - 1 : n - 1, next = i + 1 < n ? i + 1 : 0;
		const HgVertex vtx = v[i];
		if (vtx.pos[comp] > vtx.pos[3]) {
			if (comp == 2 && !(attr & (1u << 12)))
				return 0;
			if (v[prev].pos[comp] <= v[prev].pos[3])
				clipSegment(comp, 1, &temp[c++], &vtx, &v[prev]);
			if (v[next].pos[comp] <= v[next].pos[3])
				clipSegment(comp, 1, &temp[c++], &vtx, &v[next]);
		} else {
			temp[c++] = vtx;
		}
	}
	n = c;
	c = 0;
	for (int i = 0; i < n; i++) {
		const int prev = i ? i - 1 : n - 1, next = i + 1 < n ? i + 1 : 0;
		const HgVertex vtx = temp[i];
		if (vtx.pos[comp] < -vtx.pos[3]) {
			if (temp[prev].pos[comp] >= -temp[prev].pos[3])
				clipSegment(comp, -1, &v[c++], &vtx, &temp[prev]);
			if (temp[next].pos[comp] >= -temp[next].pos[3])
				clipSegment(comp, -1, &v[c++], &vtx, &temp[next]);
		} else {
			v[c++] = vtx;
		}
	}
	for (int i = 0; i < c; i++)
		for (int k = 0; k < 3; k++)
			v[i].color[k] = (v[i].color[k] & ~0xFFF) + 0xFFF;
	return c;
}

// melonDS SubmitPolygon, for separate triangles and quads.
HG_ARM_CODE
static void submitPolygon(void)
{
	const int n0 = s_polyMode & 1 ? 4 : 3;
	const HgVertex *v0 = &s_temp[0], *v1 = &s_temp[1], *v2 = &s_temp[2];
	s64 nx = ((s64)(v0->pos[1] - v1->pos[1]) * (v2->pos[3] - v1->pos[3])) -
	         ((s64)(v0->pos[3] - v1->pos[3]) * (v2->pos[1] - v1->pos[1]));
	s64 ny = ((s64)(v0->pos[3] - v1->pos[3]) * (v2->pos[0] - v1->pos[0])) -
	         ((s64)(v0->pos[0] - v1->pos[0]) * (v2->pos[3] - v1->pos[3]));
	s64 nz = ((s64)(v0->pos[0] - v1->pos[0]) * (v2->pos[1] - v1->pos[1])) -
	         ((s64)(v0->pos[1] - v1->pos[1]) * (v2->pos[0] - v1->pos[0]));
	while ((((nx >> 31) ^ (nx >> 63)) != 0) || (((ny >> 31) ^ (ny >> 63)) != 0) || (((nz >> 31) ^ (nz >> 63)) != 0)) {
		nx >>= 4;
		ny >>= 4;
		nz >>= 4;
	}
	const s64 dot = ((s64)v1->pos[0] * nx) + ((s64)v1->pos[1] * ny) + ((s64)v1->pos[3] * nz);
	const bool facing = dot <= 0;
	if (dot < 0 && !(s_polyAttr & (1u << 7)))
		return;
	if (dot > 0 && !(s_polyAttr & (1u << 6)))
		return;

	HgVertex v[10];
	for (int i = 0; i < n0; i++)
		v[i] = s_temp[i];
	// clipping changes nothing when every vertex is inside the view volume
	bool inside = true;
	for (int i = 0; i < n0 && inside; i++)
		for (int c = 0; c < 3; c++)
			if (v[i].pos[c] > v[i].pos[3] || v[i].pos[c] < -v[i].pos[3])
				inside = false;
	int n = n0;
	if (!inside) {
		n = clipAgainstPlane(2, v, n0, s_polyAttr);
		if (n)
			n = clipAgainstPlane(1, v, n, s_polyAttr);
		if (n)
			n = clipAgainstPlane(0, v, n, s_polyAttr);
		if (!n)
			return;
	}
	HgList *L = s_rec;
	if (L->npoly >= HG_GL_MAX_POLYS || L->nvtx + n > HG_GL_MAX_VERTS) {
		s_stats.overflows++;
		return;
	}

	// viewport transform (the 32-bit divider path)
	const u32 vp = __hg_3d.viewport;
	const u32 vx0 = vp & 0xFF, vy0 = (191 - ((vp >> 8) & 0xFF)) & 0xFF;
	const u32 vx1 = (vp >> 16) & 0xFF, vy1 = (191 - (vp >> 24)) & 0xFF;
	const u32 vw = (vx1 - vx0 + 1) & 0x1FF, vh = (vy0 - vy1 + 1) & 0xFF;
	u32 lastDen = 0, recip = 0;             // one reciprocal serves every vertex with the same W
	for (int i = 0; i < n; i++) {
		HgVertex *x = &v[i];
		x->pos[3] &= 0x00FFFFFF;
		u32 px, py;
		const u32 w = (u32)x->pos[3];
		if (w == 0) {
			px = py = 0;
		} else {
			px = (u32)x->pos[0] + w;
			py = (u32)(-x->pos[1]) + w;
			u32 den = w;
			if (w > 0xFFFF) {
				px >>= 1;
				py >>= 1;
				den >>= 1;
			}
			den <<= 1;
			if (den != lastDen) {
				lastDen = den;
				recip = (u32)(0xFFFFFFFFull / den);
			}
			// (the 32-bit divider's quotients, exactly: a reciprocal and one step)
			const u32 nx = px * vw, ny = py * vh;
			u32 qx = (u32)(((u64)nx * recip) >> 32), qy = (u32)(((u64)ny * recip) >> 32);
			while (nx - qx * den >= den) qx++;
			while (ny - qy * den >= den) qy++;
			px = qx + vx0;
			py = qy + vy1;
		}
		x->fx = px & 0x1FF;
		x->fy = py & 0xFF;
	}
	if (!(s_polyAttr & (1u << 13))) {
		// zero-dot W check: the cutoff depth is the reset value (0xFFFFFF), so
		// every vertex is in front of it and no polygon is removed here.
	}

	const u32 texfmt = (__hg_3d.texFormat >> 26) & 7;
	const u32 polyalpha = (s_polyAttr >> 16) & 0x1F;
	const bool translucent = (texfmt == 1 || texfmt == 6) || (polyalpha > 0 && polyalpha < 31);
	const bool shadow = (s_polyAttr & 0x30) == 0x30;
	HgPoly *p = &L->poly[L->npoly];
	HgVtx *out = &L->vtx[L->nvtx];
	p->attr = s_polyAttr;
	p->texParam = __hg_3d.texFormat;
	p->texPal = __hg_3d.palFormat & 0x1FFF;
	p->facing = facing;
	p->nverts = (u8)n;
	p->v0 = L->nvtx;
	bool unsupported = translucent || shadow || polyalpha == 0 || texfmt == 5;
	p->degenerate = 0;

	u32 vtop = 0, vbot = 0;
	s32 ytop = 192, ybot = 0, xbot = 0;
	u32 wsize = 0;
	for (int i = 0; i < n; i++) {
		const HgVertex *x = &v[i];
		if ((s32)x->fy < ytop) {
			ytop = (s32)x->fy;
			vtop = (u32)i;
		}
		if ((s32)x->fy > ybot || ((s32)x->fy == ybot && (s32)x->fx > xbot)) {
			xbot = (s32)x->fx;
			ybot = (s32)x->fy;
			vbot = (u32)i;
		}
		const u32 w = (u32)x->pos[3];
		if (w == 0)
			p->degenerate = 1;
		while ((w >> wsize) && wsize < 32)
			wsize += 4;
	}
	if (ybot > 192)
		p->degenerate = 1;
	p->vtop = (u8)vtop;
	p->vbot = (u8)vbot;
	p->ytop = (u8)ytop;
	p->ybot = (u8)ybot;

	for (int i = 0; i < n; i++) {
		const HgVertex *x = &v[i];
		s32 w, wshifted;
		if (wsize < 16) {
			w = x->pos[3] << (16 - wsize);
			wshifted = w >> (16 - wsize);
		} else {
			w = x->pos[3] >> (wsize - 16);
			wshifted = w << (wsize - 16);
		}
		s32 z;
		if (s_flushAttr & 2)
			z = wshifted;
		else if (x->pos[3] && x->pos[3] <= 0x4000 && !(x->pos[3] & (x->pos[3] - 1)))
			z = (x->pos[2] * (0x4000 / x->pos[3]) + 0x3FFF) * 0x200;   // an exact quotient: W divides 0x4000
		else if (x->pos[3])
			z = (s32)((((s64)x->pos[2] * 0x4000) / x->pos[3]) + 0x3FFF) * 0x200;
		else
			z = 0x7FFE00;
		if (z < 0)
			z = 0;
		else if (z > 0xFFFFFF)
			z = 0xFFFFFF;
		if (i == 0) {
			p->z = (u32)z;
			p->w = (u16)w;
		} else if ((u32)z != p->z || (u16)w != p->w) {
			unsupported = true;             // per-vertex depth or perspective
		}
		out[i].x = (s16)x->fx;
		out[i].y = (s16)x->fy;
		out[i].s = (s16)x->tex[0];
		out[i].t = (s16)x->tex[1];
		out[i].rgb = 0;
		for (int c = 0; c < 3; c++) {
			u32 fc = (u32)(x->color[c] >> 12);
			if (fc)
				fc = (fc << 4) + 0xF;
			out[i].rgb |= (fc & 0x3FF) << (10 * c);
		}
	}
	if (p->w & 0x7F)
		unsupported = true;                 // the interpolators' linear mode needs W's low bits clear
	if (unsupported) {
		p->degenerate = 1;
		s_stats.unsupported++;
	}
	// Recognise only unclipped, one-to-one, upright 4-bit sprites.
	// Other geometry, depth testing and flips retain the full rasterizer.
	p->sprite = 0;
	if (!p->degenerate && n == 4 && texfmt == 3 && out[0].x == out[1].x &&
	    out[2].x == out[3].x && out[0].y == out[3].y && out[1].y == out[2].y &&
	    out[0].x < out[3].x && out[3].x <= 256 && out[0].y < out[1].y &&
	    out[0].rgb == out[1].rgb && out[0].rgb == out[2].rgb && out[0].rgb == out[3].rgb &&
	    out[0].s == out[1].s && out[2].s == out[3].s && out[0].t == out[3].t &&
	    out[1].t == out[2].t && out[0].s >= 0 && out[0].t >= 0 &&
	    out[3].s - out[0].s == (out[3].x - out[0].x) * 16 &&
	    out[1].t - out[0].t == (out[1].y - out[0].y) * 16) {
		const u32 width = 8u << ((p->texParam >> 20) & 7);
		const u32 height = 8u << ((p->texParam >> 23) & 7);
		p->sprite = (u32)out[3].s <= width * 16 && (u32)out[1].t <= height * 16 &&
		            ((p->texParam & 65535) << 3) + width * height / 2 <= HG_GL_TEX_BYTES;
	}
	L->npoly++;
	L->nvtx += (u16)n;
	if (L->npoly > s_stats.polysHigh)
		s_stats.polysHigh = L->npoly;
	if (L->nvtx > s_stats.vertsHigh)
		s_stats.vertsHigh = L->nvtx;
}

static void gxBegin(u32 mode)
{
	takeFlush();                            // the geometry engine waits for the swap
	s_polyMode = mode;
	s_polyAttr = __hg_3d.polyFormat;
	s_vnum = 0;
}

static inline void gxTexCoord(s32 u, s32 v)
{
	// TEXCOORD = (v << 20) | ((u << 4) & 0xFFFF): two signed 12.4 halves
	s_rawS = (s16)((u32)u << 4);
	s_rawT = (s16)((u32)v << 4);
}

HG_ARM_CODE
static void gxVertex(void)
{
	if (s_polyMode > 1) {                   // strips: not in the subset
		s_stats.unsupported++;
		return;
	}
	HgVertex *x = &s_temp[s_vnum];
	const s64 vx = s_vx, vy = s_vy, vz = s_vz, vw = 0x1000;
	for (int c = 0; c < 4; c++)
		x->pos[c] = (s32)((vx * s_clip[c] + vy * s_clip[4 + c] + vz * s_clip[8 + c] + vw * s_clip[12 + c]) >> 12);
	const u32 col = __hg_3d.color;
	x->color[0] = (s32)(((col & 0x1F) << 12) + 0xFFF);
	x->color[1] = (s32)((((col >> 5) & 0x1F) << 12) + 0xFFF);
	x->color[2] = (s32)((((col >> 10) & 0x1F) << 12) + 0xFFF);
	// TEXGEN_OFF, or TEXCOORD source with gl2d's identity texture matrix: raw
	x->tex[0] = s_rawS;
	x->tex[1] = s_rawT;
	if ((__hg_3d.texFormat >> 30) >= 2)
		s_stats.unsupported++;
	x->clipped = false;
	if (++s_vnum == (s_polyMode & 1 ? 4 : 3)) {
		s_vnum = 0;
		if (s_in2D)
			submitPolygon();
		else
			s_stats.unsupported++;          // gl2d outside glBegin2D/glEnd2D: not its projection
	}
}

static inline void gxVertex16(s32 x, s32 y, s32 z)
{
	s_vx = (s16)x;
	s_vy = (s16)y;
	s_vz = (s16)z;
	gxVertex();
}

static inline void gxVertexXY(s32 x, s32 y)
{
	s_vx = (s16)x;
	s_vy = (s16)y;
	gxVertex();
}

// ---------------------------------------------------------------------------
// gl2d (gl2d.o) and the inline videoGL setters
// ---------------------------------------------------------------------------
void hgGlColor(u16 rgb15) { __hg_3d.color = rgb15; }
void hgGlEnable(int bits) { __hg_3d.disp3dcnt |= (u16)bits; }
void hgGlDisable(int bits) { __hg_3d.disp3dcnt &= (u16)~bits; }
void hgGlFlush(u32 mode) { __hg_3d.flush = mode; }
u32 hgGlCurClearColor(void) { return s_curClearColor; }

void hgGlClearColor(u8 red, u8 green, u8 blue, u8 alpha)
{
	s_curClearColor = (s_curClearColor & 0xFFE08000) | (0x7FFF & (red | green << 5 | blue << 10)) | ((alpha & 0x1F) << 16);
	__hg_3d.clearColor = s_curClearColor;
}

// glScreen2D: glInit's register state, then gl2d's (AA on, an opaque black
// rear plane with polygon ID 63, full-screen viewport). The perspective and
// the materials it sets are never used by gl2d's drawing.
void hgGlScreen2D(void)
{
	tablesInit();
	__hg_3d.flush = 0;                      // glInit: glFlush(0)
	__hg_3d.disp3dcnt = 0;
	s_curClearColor = 0x1F0000;
	s_curClearColor &= 0xC0FFFFFF;
	__hg_3d.clearDepth = 0x7FFF;
	__hg_3d.texFormat = 0;
	__hg_3d.polyFormat = 0;
	__hg_3d.disp3dcnt |= 1;                 // GL_TEXTURE_2D
	__hg_3d.disp3dcnt |= 0x10;              // GL_ANTIALIAS
	s_curClearColor = (s_curClearColor & 0xFFE08000) | 0x1F0000;   // glClearColor(0, 0, 0, 31)
	s_curClearColor |= 0x3F000000;                                 // glClearPolyID(63)
	__hg_3d.clearColor = s_curClearColor;
	__hg_3d.clearDepth = 0x7FFF;
	__hg_3d.viewport = 0xBFFF0000;          // glViewport(0, 0, 255, 191)
	__hg_3d.polyFormat = 0x001F0080;        // POLY_ALPHA(31) | POLY_CULL_BACK
	s_in2D = false;
}

void hgGlBegin2D(void)
{
	tablesInit();
	__hg_3d.disp3dcnt |= 8;                 // GL_BLEND
	__hg_3d.disp3dcnt |= 1;                 // GL_TEXTURE_2D
	__hg_3d.disp3dcnt &= (u16)~0x10;        // GL_ANTIALIAS off
	__hg_3d.disp3dcnt &= (u16)~0x20;        // GL_OUTLINE off
	__hg_3d.color = 0x7FFF;
	__hg_3d.polyFormat = 0x001F00C0;        // POLY_ALPHA(31) | POLY_CULL_NONE
	setOrtho();
	s_in2D = true;
	s_gl2dTexture = 0;
	s_gl2dDepth = 0;
}

void hgGlEnd2D(void)
{
	s_in2D = false;                         // the matrices go back to glScreen2D's projection
}

void hgGlSprite(int x, int y, int flipmode, const HgGlImage *spr)
{
	const int x1 = x, y1 = y, x2 = x + spr->width, y2 = y + spr->height;
	const int u1 = spr->u_off + ((flipmode & 4) ? spr->width - 1 : 0);
	const int u2 = spr->u_off + ((flipmode & 4) ? 0 : spr->width);
	const int v1 = spr->v_off + ((flipmode & 2) ? spr->height - 1 : 0);
	const int v2 = spr->v_off + ((flipmode & 2) ? 0 : spr->height);
	if (spr->textureID != s_gl2dTexture) {
		hgGlBindTexture(1, spr->textureID);
		s_gl2dTexture = spr->textureID;
	}
	gxBegin(1);
	gxTexCoord(u1, v1); gxVertex16(x1, y1, s_gl2dDepth);
	gxTexCoord(u1, v2); gxVertexXY(x1, y2);
	gxTexCoord(u2, v2); gxVertexXY(x2, y2);
	gxTexCoord(u2, v1); gxVertexXY(x2, y1);
	s_gl2dDepth++;
}

void hgGlBoxFilled(int x1, int y1, int x2, int y2, int color)
{
	hgGlBindTexture(0, 0);
	__hg_3d.color = (u16)color;
	gxBegin(1);
	gxVertex16(x1, y1, s_gl2dDepth);
	gxVertexXY(x1, y2 + 1);
	gxVertexXY(x2 + 1, y2 + 1);
	gxVertexXY(x2 + 1, y1);
	__hg_3d.color = 0x7FFF;
	s_gl2dDepth++;
	s_gl2dTexture = 0;
}

// glBox: four lines, each a degenerate triangle, one depth.
void hgGlBox(int x1, int y1, int x2, int y2, int color)
{
	hgGlBindTexture(0, 0);
	__hg_3d.color = (u16)color;
	gxBegin(0);
	gxVertex16(x1, y1, s_gl2dDepth);
	gxVertexXY(x2 + 1, y1); gxVertexXY(x2 + 1, y1);
	gxVertexXY(x2 + 1, y1); gxVertexXY(x2 + 1, y2 + 1); gxVertexXY(x2 + 1, y2 + 1);
	gxVertexXY(x2 + 2, y2 + 1); gxVertexXY(x1, y2 + 1); gxVertexXY(x1, y2 + 1);
	gxVertexXY(x1, y2 + 1); gxVertexXY(x1, y1); gxVertexXY(x1, y1);
	__hg_3d.color = 0x7FFF;
	s_gl2dDepth++;
	s_gl2dTexture = 0;
}

int hgGlLoadTileSet(HgGlImage *sprite, int tile_wid, int tile_hei, int bmp_wid, int bmp_hei, int type, int sizeX,
                    int sizeY, int param, int pallette_width, const u16 *palette, const u8 *texture)
{
	int textureID = 0;
	hgGlGenTextures(1, &textureID);
	hgGlBindTexture(0, textureID);
	hgGlTexImage2D(0, 0, type, sizeX, sizeY, 0, param, texture);
	hgGlColorTableEXT(0, 0, (u16)pallette_width, 0, 0, palette);
	int i = 0;
	const int rows = tile_hei ? bmp_hei / tile_hei : 0, cols = tile_wid ? bmp_wid / tile_wid : 0;
	for (int y = 0; y < rows; y++) {
		for (int x = 0; x < cols; x++) {
			sprite[i].width = tile_wid;
			sprite[i].height = tile_hei;
			sprite[i].u_off = x * tile_wid;
			sprite[i].v_off = y * tile_hei;
			sprite[i].textureID = textureID;
			i++;
		}
	}
	return textureID;
}

void hgGlGetStats(HgGlStats *out)
{
	s_stats.texBytesUsed = s_texArena.used;
	s_stats.texBytesHigh = s_texArena.high;
	s_stats.palBytesUsed = s_palArena.used;
	s_stats.palBytesHigh = s_palArena.high;
	*out = s_stats;
}

// ===========================================================================
// 3. The rendering engine, a line at a time
// ===========================================================================
typedef struct HgSlope {    // melonDS' Slope and its Y interpolator (linear mode)
	s32 x0, xmin, xmax, xlen, ylen, dx, inc;
	bool neg, xmajor;
	s32 ix, idiff;          // interpolator position (y - x0') and span (y1 - y0)
} HgSlope;

static HgList *s_frame;     // the list being drawn this frame
static u16 s_order[HG_GL_MAX_POLYS];      // draw order (the Y-sort)
static u16 s_rank[HG_GL_MAX_POLYS];
static s16 s_bucket[193], s_bucketNext[HG_GL_MAX_POLYS];
static u16 s_active[HG_GL_MAX_POLYS];
static int s_nActive, s_nextY;
static u32 s_clear32, s_clearDepth;
static u16 s_disp;
static u8 s_alphaRef;
static bool s_any;
static u32 s_depth[256];    // (z << 1) | back-facing opaque pixel

HG_ARM_CODE
static void slopeSetup(HgSlope *s, int side, s32 x0, s32 x1, s32 y0, s32 y1, s32 y)
{
	s->x0 = x0;
	if (x1 > x0) {
		s->xmin = x0;
		s->xmax = x1 - 1;
		s->neg = false;
	} else if (x1 < x0) {
		s->xmin = x1;
		s->xmax = x0 - 1;
		s->neg = true;
	} else {
		s->xmin = x0;
		s->xmax = x0;
		s->neg = false;
	}
	s->xlen = s->xmax + 1 - s->xmin;
	s->ylen = y1 - y0;
	if (s->ylen == 0)
		s->inc = 0;
	else if (s->ylen == s->xlen && s->xlen != 1)
		s->inc = 0x40000;
	else {
		s->inc = (x1 - x0) * recip18(s->ylen);
		if (s->inc < 0)
			s->inc = -s->inc;
	}
	s->xmajor = s->inc > 0x40000;
	s32 dx;
	if (side) {
		if (s->xmajor) dx = s->neg ? (0x20000 + 0x40000) : (s->inc - 0x20000);
		else if (s->inc != 0) dx = s->neg ? 0x40000 : 0;
		else dx = 0;
	} else {
		if (s->xmajor) dx = s->neg ? ((s->inc - 0x20000) + 0x40000) : 0x20000;
		else if (s->inc != 0) dx = s->neg ? 0x40000 : 0;
		else dx = 0;
	}
	s->dx = dx + (y - y0) * s->inc;
	const int off = (s->inc >= 0x40000) && (side ^ s->neg);
	s->idiff = y1 - y0;
	s->ix = y - (y0 - off);
}

static inline s32 slopeX(const HgSlope *s)
{
	s32 r = s->neg ? s->x0 - (s->dx >> 18) : s->x0 + (s->dx >> 18);
	if (r < s->xmin) r = s->xmin;
	else if (r > s->xmax) r = s->xmax;
	return r;
}

// Interpolator::Interpolate in linear mode, at position x of xdiff.
static inline s32 interpLinear(s32 a0, s32 a1, s32 x, s32 xdiff)
{
	u32 rem;
	if (xdiff == 0 || a0 == a1)
		return a0;
	if (a0 < a1)
		return a0 + (s32)udivq((u32)(a1 - a0) * (u32)x, (u32)xdiff, &rem);
	return a1 + (s32)udivq((u32)(a0 - a1) * (u32)(xdiff - x), (u32)xdiff, &rem);
}

// An attribute along a span, stepped a pixel at a time: exactly
// interpLinear(a0, a1, k, xdiff) for k = k0, k0 + 1, ...
typedef struct HgStep { s32 val, base, q, r, dq, dr, d; s8 dir; } HgStep;

static inline void stepInit(HgStep *st, s32 a0, s32 a1, s32 xdiff, s32 k0)
{
	u32 rem;
	if (xdiff == 0 || a0 == a1) {
		st->dir = 0;
		st->val = a0;
		st->base = st->q = st->r = st->dq = st->dr = st->d = 0;
		return;
	}
	u32 D, m;
	if (a0 < a1) {
		D = (u32)(a1 - a0);
		st->base = a0;
		m = (u32)k0;
		st->dir = 1;
	} else {
		D = (u32)(a0 - a1);
		st->base = a1;
		m = (u32)(xdiff - k0);
		st->dir = -1;
	}
	st->d = xdiff;
	st->dq = (s32)udivq(D, (u32)xdiff, &rem);
	st->dr = (s32)rem;
	st->q = (s32)udivq(D * m, (u32)xdiff, &rem);
	st->r = (s32)rem;
	st->val = st->base + st->q;
}

static inline void stepNext(HgStep *st)
{
	if (st->dir > 0) {
		st->q += st->dq;
		st->r += st->dr;
		if (st->r >= st->d) {
			st->r -= st->d;
			st->q++;
		}
		st->val = st->base + st->q;
	} else if (st->dir < 0) {
		st->q -= st->dq;
		st->r -= st->dr;
		if (st->r < 0) {
			st->r += st->d;
			st->q--;
		}
		st->val = st->base + st->q;
	}
}

// TextureLookup: colour (RGB15) and alpha (0 or 31; the subset has no
// translucent formats).
static inline u32 texLookup(u32 texparam, u32 texpal, s32 s, s32 t, u32 *alpha)
{
	u32 vram = (texparam & 0xFFFF) << 3;
	const s32 width = 8 << ((texparam >> 20) & 7), height = 8 << ((texparam >> 23) & 7);
	s = (s16)s >> 4;
	t = (s16)t >> 4;
	if (texparam & (1u << 16)) {
		if (texparam & (1u << 18))
			s = (s & width) ? (width - 1) - (s & (width - 1)) : (s & (width - 1));
		else
			s &= width - 1;
	} else {
		if (s < 0) s = 0;
		else if (s >= width) s = width - 1;
	}
	if (texparam & (1u << 17)) {
		if (texparam & (1u << 19))
			t = (t & height) ? (height - 1) - (t & (height - 1)) : (t & (height - 1));
		else
			t &= height - 1;
	} else {
		if (t < 0) t = 0;
		else if (t >= height) t = height - 1;
	}
	const u32 alpha0 = (texparam & (1u << 29)) ? 0 : 31;
	const u8 *tex = s_texMem;
	const u8 *pal = (const u8 *)s_palMem;
	const u32 tmask = HG_GL_TEX_BYTES - 1, pmask = HG_GL_PAL_BYTES - 1;
	u32 px;
	switch ((texparam >> 26) & 7) {
	case 2:
		vram += (u32)((t * width) + s) >> 2;
		px = (tex[vram & tmask] >> ((s & 3) << 1)) & 3;
		*alpha = px ? 31 : alpha0;
		return *(const u16 *)(pal + (((texpal << 3) + (px << 1)) & pmask));
	case 3:
		vram += (u32)((t * width) + s) >> 1;
		px = tex[vram & tmask];
		px = (s & 1) ? px >> 4 : px & 0xF;
		*alpha = px ? 31 : alpha0;
		return *(const u16 *)(pal + (((texpal << 4) + (px << 1)) & pmask));
	case 4:
		vram += (u32)((t * width) + s);
		px = tex[vram & tmask];
		*alpha = px ? 31 : alpha0;
		return *(const u16 *)(pal + (((texpal << 4) + (px << 1)) & pmask));
	case 7:
		vram += (u32)((t * width) + s) << 1;
		px = *(const u16 *)(tex + (vram & tmask & ~1u));
		*alpha = (px & 0x8000) ? 31 : 0;
		return px;
	default:
		*alpha = 0;
		return 0;
	}
}

static inline u32 expand6(u32 c5) { return c5 ? (c5 << 1) + 1 : 0; }

// ---------------------------------------------------------------------------
// Spans. Two sinks with one result:
//   - the line (hgGl3dLine): 6-bit colour and alpha a pixel, with the depth
//     test against a depth line, polygons in the Y-sort's order - exactly the
//     rendering engine;
//   - the row (hgGl3dPaintLine, the compositor's painter path): 15-bit colour
//     written straight into the composed line. Used only when every drawn
//     polygon is nearer than every one drawn before it (gl2d's own case: one
//     depth step per primitive): then the depth test passes exactly for the
//     later polygon, so drawing in submission order, each pixel over the last,
//     gives the same picture with no depth line and no Y-sort.
// ---------------------------------------------------------------------------
typedef struct HgSink {
	u32 *line;              // the line sink, or NULL
	u16 *row;               // the row sink
	const u8 *fade6;        // row: 6-bit channel in, 5-bit out (a brightness effect), or NULL (halve)
} HgSink;

static inline u16 rowColour(const HgSink *k, u32 r, u32 g, u32 b)
{
	if (k->fade6)
		return (u16)(k->fade6[r] | (k->fade6[g] << 5) | (k->fade6[b] << 10) | 0x8000);
	return (u16)((r >> 1) | ((g >> 1) << 5) | ((b >> 1) << 10) | 0x8000);
}

// A palette's colours after modulation, as the sink writes them (0: not
// drawn), kept for the frame in a small direct-mapped cache.
typedef struct HgLut { u32 key0, key1; const u8 *fade6; u32 v[16]; } HgLut;
#define HG_LUTS 32
static HgLut s_luts[HG_LUTS];

HG_ARM_CODE
static const u32 *lutFor(const HgPoly *p, const HgSink *k, u32 vr, u32 vg, u32 vb, u32 entries)
{
	const u32 key0 = (p->texParam & 0xFC000000u) | (p->texPal & 0x1FFF) | (entries << 13);
	const u32 key1 = vr | (vg << 8) | (vb << 16) | (k->line ? 1u << 31 : 0);
	HgLut *l = &s_luts[((key0 ^ (key0 >> 13)) * 2654435761u ^ key1 * 40503u ^ (u32)(uintptr_t)k->fade6) >> 27];
	if (l->key0 == key0 && l->key1 == key1 && l->fade6 == k->fade6)
		return l->v;
	l->key0 = key0;
	l->key1 = key1;
	l->fade6 = k->fade6;
	const u32 fmt = (p->texParam >> 26) & 7;
	const u32 alpha0 = (p->texParam & (1u << 29)) ? 0 : 31;
	const u32 polyalpha = (p->attr >> 16) & 0x1F;
	const u8 *pal = (const u8 *)s_palMem;
	const u32 base = fmt == 2 ? p->texPal << 3 : p->texPal << 4;
	for (u32 i = 0; i < entries; i++) {
		const u32 tc = *(const u16 *)(pal + ((base + (i << 1)) & (HG_GL_PAL_BYTES - 1)));
		const u32 ta = i ? 31 : alpha0;
		const u32 tr6 = expand6(tc & 0x1F), tg6 = expand6((tc >> 5) & 0x1F), tb6 = expand6((tc >> 10) & 0x1F);
		const u32 r = ((tr6 + 1) * (vr + 1) - 1) >> 6, g = ((tg6 + 1) * (vg + 1) - 1) >> 6, b = ((tb6 + 1) * (vb + 1) - 1) >> 6;
		const u32 a = ((ta + 1) * (polyalpha + 1) - 1) >> 5;
		if (a <= s_alphaRef || a != 31)
			l->v[i] = 0;
		else if (k->line)
			l->v[i] = r | (g << 8) | (b << 16) | (31u << 24);
		else
			l->v[i] = rowColour(k, r, g, b);
	}
	return l->v;
}

static inline s32 clampWrap(s32 v, s32 size, u32 repeat, u32 flip)
{
	if (repeat) {
		if (flip)
			return (v & size) ? (size - 1) - (v & (size - 1)) : (v & (size - 1));
		return v & (size - 1);
	}
	return v < 0 ? 0 : v >= size ? size - 1 : v;
}

// A run of 4-bit texels one apart (forward or backward) into the row, two a
// byte; texel 0's colours are 0 in the LUT (not drawn).
HG_ARM_CODE
static void paintRun4(u16 *dst, s32 n, u32 texel, s32 step, const u32 *lut)
{
	const u8 *src = s_texMem + (texel >> 1);
	u32 v;
	if (step > 0) {
		if (texel & 1) {
			if ((v = lut[*src++ >> 4]) != 0) *dst = (u16)v;
			dst++;
			n--;
		}
		for (; n >= 8; n -= 8, dst += 8, src += 4) {
			if (!lut[0] && !(src[0] | src[1] | src[2] | src[3])) continue;
#define HG_PAIR(i) do { const u32 b = src[i]; \
			if ((v = lut[b & 15]) != 0) dst[2*i] = (u16)v; \
			if ((v = lut[b >> 4]) != 0) dst[2*i + 1] = (u16)v; } while (0)
			HG_PAIR(0); HG_PAIR(1); HG_PAIR(2); HG_PAIR(3);
#undef HG_PAIR
		}
		for (; n >= 2; n -= 2, dst += 2) {
			const u32 b = *src++;
			if ((v = lut[b & 15]) != 0) dst[0] = (u16)v;
			if ((v = lut[b >> 4]) != 0) dst[1] = (u16)v;
		}
		if (n > 0 && (v = lut[*src & 15]) != 0)
			*dst = (u16)v;
	} else {
		if (!(texel & 1)) {
			if ((v = lut[*src & 15]) != 0) *dst = (u16)v;
			dst++;
			n--;
			src--;
		}
		for (; n >= 2; n -= 2, dst += 2) {
			const u32 b = *src;
			if ((v = lut[b >> 4]) != 0) dst[0] = (u16)v;
			if ((v = lut[b & 15]) != 0) dst[1] = (u16)v;
			if (n > 2) src--;
		}
		if (n > 0 && (v = lut[*src >> 4]) != 0)
			*dst = (u16)v;
	}
}

// The pixels [xa, xb) of one span: depth test (line sink), texture,
// modulation, alpha test, the opaque write (RenderPixel and the plot in
// RenderPolygonScanline). The depth line holds (z << 1) | back-facing: a
// front-facing polygon passes where its Z is less, or equal over a back-facing
// opaque pixel (DepthTest_LessThan_FrontFacing); a back-facing one where it is
// less.
HG_ARM_CODE
static void drawSpan(const HgPoly *p, const HgSink *k, s32 xa, s32 xb, s32 xstart, s32 xdiff,
                     s32 rl, s32 rr, s32 gl, s32 gr, s32 bl, s32 br, s32 sl, s32 sr, s32 tl, s32 tr)
{
	if (xa < 0)
		xa = 0;                             // (melonDS lets a skipped left edge start left of the screen)
	if (xa >= xb)
		return;
	const s32 k0 = xa - xstart;
	const bool textured = (s_disp & 1) && ((p->texParam >> 26) & 7) != 0;
	const u32 key = (p->z << 1) | (p->facing ? 0 : 1);
	u32 *const line = k->line;
	u16 *const row = k->row;
	const u32 fmt = (p->texParam >> 26) & 7;

	// the common spans: one colour along the span, and either no texture or
	// a palette texture read along one texel row
	if (rl == rr && gl == gr && bl == br && (!textured || (tl == tr && (fmt == 2 || fmt == 3)))) {
		const u32 vr = (u32)rl >> 3, vg = (u32)gl >> 3, vb = (u32)bl >> 3;
		if (!textured) {
			const u32 a = (p->attr >> 16) & 0x1F;
			if (a <= s_alphaRef || a != 31)
				return;
			if (line) {
				const u32 c = vr | (vg << 8) | (vb << 16) | (31u << 24);
				for (s32 x = xa; x < xb; x++)
					if (key < s_depth[x]) {
						line[x] = c;
						s_depth[x] = key;
					}
			} else {
				const u16 c = rowColour(k, vr, vg, vb);
				for (s32 x = xa; x < xb; x++)
					row[x] = c;
			}
			return;
		}
		const u32 tp = p->texParam;
		const s32 width = 8 << ((tp >> 20) & 7), height = 8 << ((tp >> 23) & 7);
		const s32 t = clampWrap((s16)tl >> 4, height, tp & (1u << 17), tp & (1u << 19));
		const u32 *lut = lutFor(p, k, vr, vg, vb, fmt == 2 ? 4 : 16);
		const u8 *tex = s_texMem;
		const u32 tmask = HG_GL_TEX_BYTES - 1;
		const u32 rowTexel = ((tp & 0xFFFF) << 3) * (fmt == 2 ? 4u : 2u) + (u32)(t * width);
		HgStep S;
		stepInit(&S, sl, sr, xdiff, k0);
		const u32 sRepeat = tp & (1u << 16), sFlip = tp & (1u << 18);
		// A span whose texels step by exactly one each pixel, all inside the
		// texture (unscaled sprites, flipped or not): S is monotonic, so when
		// its first and last texels are n - 1 apart and both inside, every
		// step is one texel and none is clamped or wrapped.
		const s32 count = xb - xa;
		const s32 sFirst = (s16)S.val >> 4;
		const s32 sLast = (s16)interpLinear(sl, sr, k0 + count - 1, xdiff) >> 4;
		const s32 span = sLast - sFirst;
		if (sFirst >= 0 && sFirst < width && sLast >= 0 && sLast < width && (span == count - 1 || span == 1 - count)) {
			const s32 step = span >= 0 ? 1 : -1;
			u32 texel = rowTexel + (u32)sFirst;
			const u32 lo = step > 0 ? texel : texel - (u32)(count - 1), hi = step > 0 ? texel + (u32)(count - 1) : texel;
			if (!line && fmt == 3 && lo <= hi && (hi >> 1) <= tmask) {
				paintRun4(row + xa, count, texel, step, lut);
				return;
			}
			if (fmt == 3) {
				for (s32 x = xa; x < xb; x++, texel += (u32)step) {
					const u32 v = lut[(tex[(texel >> 1) & tmask] >> ((texel & 1) << 2)) & 0xF];
					if (!v)
						continue;
					if (!line)
						row[x] = (u16)v;
					else if (key < s_depth[x]) {
						line[x] = v;
						s_depth[x] = key;
					}
				}
			} else {
				for (s32 x = xa; x < xb; x++, texel += (u32)step) {
					const u32 v = lut[(tex[(texel >> 2) & tmask] >> ((texel & 3) << 1)) & 3];
					if (!v)
						continue;
					if (!line)
						row[x] = (u16)v;
					else if (key < s_depth[x]) {
						line[x] = v;
						s_depth[x] = key;
					}
				}
			}
			return;
		}
		for (s32 x = xa; x < xb; x++) {
			const s32 s = clampWrap((s16)S.val >> 4, width, sRepeat, sFlip);
			const u32 texel = rowTexel + (u32)s;   // in texels from the start of texel memory
			u32 idx;
			if (fmt == 3)
				idx = (tex[(texel >> 1) & tmask] >> ((texel & 1) << 2)) & 0xF;
			else
				idx = (tex[(texel >> 2) & tmask] >> ((texel & 3) << 1)) & 3;
			const u32 v = lut[idx];
			if (v) {
				if (line) {
					if (key < s_depth[x]) {
						line[x] = v;
						s_depth[x] = key;
					}
				} else {
					row[x] = (u16)v;
				}
			}
			stepNext(&S);
		}
		return;
	}

	// everything else, a pixel at a time
	HgStep R, G, B, S, T;
	stepInit(&R, rl, rr, xdiff, k0);
	stepInit(&G, gl, gr, xdiff, k0);
	stepInit(&B, bl, br, xdiff, k0);
	stepInit(&S, sl, sr, xdiff, k0);
	stepInit(&T, tl, tr, xdiff, k0);
	const u32 polyalpha = (p->attr >> 16) & 0x1F;
	for (s32 x = xa; x < xb; x++) {
		if (!line || key < s_depth[x]) {
			const u32 vr = (u32)R.val >> 3, vg = (u32)G.val >> 3, vb = (u32)B.val >> 3;
			u32 r, g, b, a;
			if (textured) {
				u32 ta;
				const u32 tc = texLookup(p->texParam, p->texPal, S.val, T.val, &ta);
				const u32 tr6 = expand6(tc & 0x1F), tg6 = expand6((tc >> 5) & 0x1F), tb6 = expand6((tc >> 10) & 0x1F);
				r = ((tr6 + 1) * (vr + 1) - 1) >> 6;
				g = ((tg6 + 1) * (vg + 1) - 1) >> 6;
				b = ((tb6 + 1) * (vb + 1) - 1) >> 6;
				a = ((ta + 1) * (polyalpha + 1) - 1) >> 5;
			} else {
				r = vr;
				g = vg;
				b = vb;
				a = polyalpha;
			}
			if (a > s_alphaRef && a == 31) {    // alpha test; translucent pixels are not in the subset
				if (line) {
					line[x] = r | (g << 8) | (b << 16) | (31u << 24);
					s_depth[x] = key;
				} else {
					row[x] = rowColour(k, r, g, b);
				}
			}
		}
		stepNext(&R);
		stepNext(&G);
		stepNext(&B);
		stepNext(&S);
		stepNext(&T);
	}
}

// RenderPolygonScanline for an opaque polygon (anti-aliasing and edge marking
// off: the edge flags only matter to them).
HG_ARM_CODE
static void polyLine(const HgPoly *p, const HgVtx *V, int y, const HgSink *k)
{
	if (p->sprite && k->row && (s_disp & 1)) {
		const u32 width = 8u << ((p->texParam >> 20) & 7);
		const u32 start = ((p->texParam & 65535) << 4) +
		    ((V->t >> 4) + y - V->y) * width + (V->s >> 4);
		const u32 *lut = lutFor(p, k, HG_VR(V) >> 3, HG_VG(V) >> 3, HG_VB(V) >> 3, 16);
		paintRun4(k->row + V->x, V[3].x - V->x, start, 1, lut);
		return;
	}
	const int n = p->nverts;
	HgSlope L, R;
	int curL, nextL, curR, nextR;
	s32 xl, xr;
	if (p->ytop == p->ybot) {
		int vtop = 0, vbot = 0;
		int i = 1;
		if (V[i].x < V[vtop].x) vtop = i;
		if (V[i].x > V[vbot].x) vbot = i;
		i = n - 1;
		if (V[i].x < V[vtop].x) vtop = i;
		if (V[i].x > V[vbot].x) vbot = i;
		curL = nextL = vtop;
		curR = nextR = vbot;
		memset(&L, 0, sizeof(L));
		memset(&R, 0, sizeof(R));
		L.x0 = L.xmin = L.xmax = V[curL].x;
		R.x0 = R.xmin = R.xmax = V[curR].x;
		xl = V[curL].x;
		xr = V[curR].x;
	} else {
		curL = curR = p->vtop;
		if (p->facing) {
			nextL = curL + 1 < n ? curL + 1 : 0;
			nextR = curR - 1 >= 0 ? curR - 1 : n - 1;
		} else {
			nextL = curL - 1 >= 0 ? curL - 1 : n - 1;
			nextR = curR + 1 < n ? curR + 1 : 0;
		}
		while (y >= V[nextL].y && curL != p->vbot) {
			curL = nextL;
			if (p->facing) nextL = curL + 1 < n ? curL + 1 : 0;
			else nextL = curL - 1 >= 0 ? curL - 1 : n - 1;
		}
		while (y >= V[nextR].y && curR != p->vbot) {
			curR = nextR;
			if (p->facing) nextR = curR - 1 >= 0 ? curR - 1 : n - 1;
			else nextR = curR + 1 < n ? curR + 1 : 0;
		}
		slopeSetup(&L, 0, V[curL].x, V[nextL].x, V[curL].y, V[nextL].y, y);
		slopeSetup(&R, 1, V[curR].x, V[nextR].x, V[curR].y, V[nextR].y, y);
		xl = slopeX(&L);
		xr = slopeX(&R);
	}

	s32 xstart = xl, xend = xr;
	if (R.inc == 0 && (L.inc != 0 || xstart != xend) && xend != 0)
		xend--;

	const HgVtx *vlcur, *vlnext, *vrcur, *vrnext;
	const HgSlope *is, *ie;
	s32 ledgelen, redgelen;
	bool lfill, rfill;
	const bool lastLine = y == p->ybot - 1;
	if (xstart > xend) {
		vlcur = &V[curR]; vlnext = &V[nextR];
		vrcur = &V[curL]; vrnext = &V[nextL];
		is = &R; ie = &L;
		ledgelen = redgelen = 1;
		const s32 t = xstart; xstart = xend; xend = t;
		lfill = (R.neg || !R.xmajor) || (lastLine && R.xmajor && vlnext->x != vrnext->x);
		rfill = (!L.neg && L.xmajor) || (!(L.neg && L.xmajor) && R.inc == 0) ||
		        (lastLine && L.xmajor && vlnext->x != vrnext->x);
	} else {
		vlcur = &V[curL]; vlnext = &V[nextL];
		vrcur = &V[curR]; vrnext = &V[nextR];
		is = &L; ie = &R;
		ledgelen = 1;
		if (L.xmajor) {
			if (0 ^ L.neg) ledgelen = (L.dx >> 18) - ((L.dx - L.inc) >> 18);
			else ledgelen = ((L.dx + L.inc) >> 18) - (L.dx >> 18);
		}
		redgelen = 1;
		if (R.xmajor) {
			if (1 ^ R.neg) redgelen = (R.dx >> 18) - ((R.dx - R.inc) >> 18);
			else redgelen = ((R.dx + R.inc) >> 18) - (R.dx >> 18);
		}
		lfill = ((L.neg || !L.xmajor) || (lastLine && L.xmajor && vlnext->x != vrnext->x)) ||
		        (L.inc == R.inc && xstart + ledgelen == xend + 1);
		rfill = (!R.neg && R.xmajor) || R.inc == 0 || (lastLine && R.xmajor && vlnext->x != vrnext->x);
	}

	// attributes along Y at both ends
	const s32 rl = interpLinear(HG_VR(vlcur), HG_VR(vlnext), is->ix, is->idiff);
	const s32 gl = interpLinear(HG_VG(vlcur), HG_VG(vlnext), is->ix, is->idiff);
	const s32 bl = interpLinear(HG_VB(vlcur), HG_VB(vlnext), is->ix, is->idiff);
	const s32 sl = interpLinear(vlcur->s, vlnext->s, is->ix, is->idiff);
	const s32 tl = interpLinear(vlcur->t, vlnext->t, is->ix, is->idiff);
	const s32 rr = interpLinear(HG_VR(vrcur), HG_VR(vrnext), ie->ix, ie->idiff);
	const s32 gr = interpLinear(HG_VG(vrcur), HG_VG(vrnext), ie->ix, ie->idiff);
	const s32 br = interpLinear(HG_VB(vrcur), HG_VB(vrnext), ie->ix, ie->idiff);
	const s32 sr = interpLinear(vrcur->s, vrnext->s, ie->ix, ie->idiff);
	const s32 tr = interpLinear(vrcur->t, vrnext->t, ie->ix, ie->idiff);

	const s32 xdiff = xend + 1 - xstart;
	s32 x = xstart < 0 ? 0 : xstart;
	// part 1: left edge
	s32 xlimit = xstart + ledgelen;
	if (xlimit > xend + 1) xlimit = xend + 1;
	if (xlimit > 256) xlimit = 256;
	s32 a0 = x, a1 = x;                    // the pixels drawn so far: [a0, a1)
	if (!lfill)
		x = xlimit;
	else {
		a1 = xlimit;
		if (x < xlimit) x = xlimit;
	}
	// part 2: inside (the pixels are the same whichever part draws them)
	xlimit = xend - redgelen + 1;
	if (xlimit > xend + 1) xlimit = xend + 1;
	if (xlimit > 256) xlimit = 256;
	if (x != a1) {                          // a gap after a skipped left edge
		drawSpan(p, k, a0, a1, xstart, xdiff, rl, rr, gl, gr, bl, br, sl, sr, tl, tr);
		a0 = x;
	}
	a1 = xlimit > x ? xlimit : x;
	if (x < xlimit) x = xlimit;
	// part 3: right edge
	xlimit = xend + 1;
	if (xlimit > 256) xlimit = 256;
	if (rfill)
		a1 = xlimit > a1 ? xlimit : a1;
	drawSpan(p, k, a0, a1, xstart, xdiff, rl, rr, gl, gr, bl, br, sl, sr, tl, tr);
}

static bool s_painter;      // this frame's polygons may be painted in submission order

static int s_firstY, s_endY, s_damageFirst, s_damageEnd;
void hgGl3dDamage(int *first, int *end)
{
	*first = s_damageFirst;
	*end = s_damageEnd;
}

bool hgGl3dFrameBegin(void)
{
	tablesInit();
	// the compositor's frame start is the VBlank: take the newest closed list
	takeFlush();
	HG_IRQ_LOCK();
	if (s_done->serial > s_shownSerial) {
		HgList *t = s_show;
		s_show = s_done;
		s_done = t;
		s_done->serial = 0;
		s_done->npoly = s_done->nvtx = 0;
		s_shownSerial = s_show->serial;
	}
	HG_IRQ_UNLOCK();
	s_frame = s_show;
	for (int i = 0; i < HG_LUTS; i++)
		s_luts[i].key0 = s_luts[i].key1 = 0xFFFFFFFFu;   // palettes may have changed since the last frame

	// the registers the rendering engine latches at the VBlank
	s_disp = __hg_3d.disp3dcnt;
	s_alphaRef = (s_disp & 4) ? (u8)(__hg_3d.alphaTest & 0x1F) : 0;
	const u32 cc = __hg_3d.clearColor;
	const u32 ca = (cc >> 16) & 0x1F;
	s_clear32 = expand6(cc & 0x1F) | (expand6((cc >> 5) & 0x1F) << 8) | (expand6((cc >> 10) & 0x1F) << 16) | (ca << 24);
	s_clearDepth = (((u32)(__hg_3d.clearDepth & 0x7FFF) * 0x200) + 0x1FF) << 1;

	const int np = s_frame->npoly;
	// painter order when every drawn polygon is nearer than all before it
	s_painter = true;
	u32 lastZ = 0xFFFFFFFFu;
	for (int i = 0; i < np && s_painter; i++) {
		const HgPoly *p = &s_frame->poly[i];
		if (p->degenerate)
			continue;
		if (p->z >= lastZ || (p->z << 1) >= s_clearDepth)
			s_painter = false;
		lastZ = p->z;
	}
	// else the Y-sort: opaque polygons by bottom Y, then top Y, then
	// submission order (translucent ones would follow; none are drawn)
	int count[193];
	int nOrder = 0;
	static u16 byTop[HG_GL_MAX_POLYS];
	int start[193], acc = 0;
	memset(count, 0, sizeof(count));
	for (int i = 0; i < np; i++)
		if (!s_frame->poly[i].degenerate)
			count[s_frame->poly[i].ytop]++;
	for (int k = 0; k <= 192; k++) { start[k] = acc; acc += count[k]; }
	nOrder = acc;
	if (s_painter) {
		for (int i = 0, j = 0; i < np; i++)
			if (!s_frame->poly[i].degenerate)
				s_order[j++] = (u16)i;
	} else {
		for (int i = 0; i < np; i++)
			if (!s_frame->poly[i].degenerate)
				byTop[start[s_frame->poly[i].ytop]++] = (u16)i;
		memset(count, 0, sizeof(count));
		for (int j = 0; j < nOrder; j++)
			count[s_frame->poly[byTop[j]].ybot]++;
		acc = 0;
		for (int k = 0; k <= 192; k++) { start[k] = acc; acc += count[k]; }
		for (int j = 0; j < nOrder; j++)
			s_order[start[s_frame->poly[byTop[j]].ybot]++] = byTop[j];
	}
	for (int k = 0; k <= 192; k++)
		s_bucket[k] = -1;
	// A disappearing or moving polygon needs both old and new rows.
	int first = 192, end = 0;
	for (int j = nOrder - 1; j >= 0; j--) {
		const int i = s_order[j];
		if (s_frame->poly[i].ytop < first) first = s_frame->poly[i].ytop;
		const int bottom = s_frame->poly[i].ybot > s_frame->poly[i].ytop ?
		    s_frame->poly[i].ybot : s_frame->poly[i].ytop + 1;
		if (bottom > end) end = bottom > 192 ? 192 : bottom;
		s_rank[i] = (u16)j;
		const int yt = s_frame->poly[i].ytop;
		s_bucketNext[i] = s_bucket[yt];
		s_bucket[yt] = (s16)i;
	}
	s_nActive = 0;
	s_nextY = 0;
	s_damageFirst = first < s_firstY ? first : s_firstY;
	s_damageEnd = end > s_endY ? end : s_endY;
	s_firstY = first;
	s_endY = end;
	s_any = nOrder > 0 || ca != 0;
	return s_any;
}

bool hgGl3dPaintable(void) { return s_painter; }

bool hgGl3dTakeChanges(void)
{
	HG_IRQ_LOCK();
	const bool changed = __hg_3d.flush != HG_GX_NO_FLUSH || s_done->serial > s_shownSerial || s_texTouched;
	s_texTouched = 0;
	HG_IRQ_UNLOCK();
	return changed;
}

// The active list at line y: polygons in the draw order whose lines include y
// (lines the caller skipped still move it).
HG_ARM_CODE
static void activeTo(int y)
{
	for (; s_nextY <= y; s_nextY++) {
		const int yy = s_nextY;
		int k = 0;
		for (int j = 0; j < s_nActive; j++) {
			const HgPoly *p = &s_frame->poly[s_active[j]];
			if (yy < p->ybot || (yy == p->ytop && p->ybot == p->ytop))
				s_active[k++] = s_active[j];
		}
		s_nActive = k;
		for (int i = yy < 193 ? s_bucket[yy] : -1; i >= 0; i = s_bucketNext[i]) {
			int at = s_nActive++;
			while (at > 0 && s_rank[s_active[at - 1]] > s_rank[i]) {
				s_active[at] = s_active[at - 1];
				at--;
			}
			s_active[at] = (u16)i;
		}
	}
}

void hgGl3dLine(int y, u32 *line)
{
	for (int x = 0; x < 256; x++) {
		line[x] = s_clear32;
		s_depth[x] = s_clearDepth;
	}
	if (y < s_nextY || !s_frame)
		return;
	activeTo(y);
	const HgSink k = { line, NULL, NULL };
	for (int j = 0; j < s_nActive; j++) {
		const HgPoly *p = &s_frame->poly[s_active[j]];
		if (y >= p->ytop && (y < p->ybot || (y == p->ytop && p->ybot == p->ytop)))
			polyLine(p, &s_frame->vtx[p->v0], y, &k);
	}
}

HG_ARM_CODE
void hgGl3dPaintLine(int y, u16 *row, const u8 *fade6)
{
	if (y < s_nextY || !s_frame)
		return;
	const HgSink k = { NULL, row, fade6 };
	if (s_clear32 >> 24) {                  // an opaque rear plane
		const u16 c = rowColour(&k, s_clear32 & 0x3F, (s_clear32 >> 8) & 0x3F, (s_clear32 >> 16) & 0x3F);
		for (int x = 0; x < 256; x++)
			row[x] = c;
	}
	activeTo(y);
	for (int j = 0; j < s_nActive; j++) {
		const HgPoly *p = &s_frame->poly[s_active[j]];
		if (y >= p->ytop && (y < p->ybot || (y == p->ytop && p->ybot == p->ytop)))
			polyLine(p, &s_frame->vtx[p->v0], y, &k);
	}
}

#endif
