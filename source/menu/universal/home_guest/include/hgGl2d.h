// A software gl2d: libnds' gl2d and the videoGL texture calls it rests on,
// drawn by the CPU into a 3D layer exactly as the DS 3D engine draws what
// gl2d submits, for the subset gl2d uses (study section 4b, Stage 3 WP4).
//
// The Home guest may not touch the 3D engine (the paused game's, wall W1). In
// a guest build the menu's gl2d calls (glSprite, glBoxFilled, glLoadTileSet,
// glTexImage2D, ...) are these functions (romsel_dsimenutheme/arm9/source/
// homeGuest/guestVideoStubs.cpp names them), and its inline videoGL setters
// (glColor, glClearColor, glEnable, GFX_FLUSH = 0, ...) write the virtual 3D
// registers below (common/homeGuestVideo.h redirects the GFX_* and MATRIX_*
// register names). The Home display backend (hgVideo.c, hgCompose.c) takes
// the 3D layer line by line as BG0 of the menu's main engine.
//
// What is drawn, and how (every rule from libnds 2.0's gl2d.o and videoGL.o,
// disassembled, and from the DS geometry and rendering engines as the rig's
// melonDS models them; tools/home-guest/display-parity checks it pixel for
// pixel against the real engine):
//   - gl2d's orthographic projection (glBegin2D's SetOrtho, its fixed-point
//     divisions), gl2d's vertex order, texture coordinates (flips use width-1,
//     as gl2d does) and depth (one step per primitive);
//   - the geometry engine's clipping against the view volume, viewport
//     transform, W normalisation and Z; the rendering engine's polygon Y-sort,
//     edge walking and fill rules, linear attribute interpolation, texture
//     lookup (4-, 16- and 256-colour palettes, direct colour; clamp, repeat
//     and flip), colour 0 transparency, vertex-colour modulation, the depth
//     test, and the rear plane (clear colour, alpha and depth);
//   - the frame boundary is the flush: GFX_FLUSH latches a request, and the
//     polygon list swaps at the next frame composed (or at the next command
//     after it, as the geometry engine stalls until the VBlank swap); the
//     swapped list is drawn every frame until the next flush, with the
//     textures as they are then (as the hardware reads texture VRAM live).
//     Three polygon lists: the one being recorded, the last one a flush
//     closed, the one the compositor draws. The gl2d calls may run in an
//     interrupt (the menu's VBlank handler draws there) while the compositor
//     runs outside it; the other way round is not supported (a compositor in
//     an interrupt could take a list while a polygon is being recorded).
// Not in the subset (counted in HgGlStats.unsupported and not drawn):
// translucent polygons (polygon alpha 1-30, A3I5/A5I3 textures), wireframe,
// shadows, perspective (unequal W) and per-vertex depth, compressed textures,
// strips. Not applied: anti-aliasing, edge marking, fog, toon/highlight
// (gl2d's glBegin2D turns AA and edge marking off; the menu uses none).
#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// The virtual 3D registers (0x04000060 and 0x04000320-0x040006A3). A guest
// build's GFX_*/MATRIX_* names are these fields (homeGuestVideo.h); what the
// software engine reads is named, everything else is kept and ignored.
typedef struct HgGx3dRegs {
	uint16_t disp3dcnt;       // GFX_CONTROL (DISP3DCNT): bit 0 textures, 2 alpha test, 3 blending, 4 AA, 5 edge marking
	uint16_t clearDepth;      // GFX_CLEAR_DEPTH
	uint32_t clearColor;      // GFX_CLEAR_COLOR: RGB15, bit 15 fog, bits 16-20 alpha, 24-29 polygon ID
	uint16_t clrImageOffset;  // GFX_CLRIMAGE_OFFSET
	uint16_t alphaTest;       // GFX_ALPHA_TEST
	uint32_t color;           // GFX_COLOR: the vertex colour (RGB15)
	uint32_t polyFormat;      // GFX_POLY_FORMAT: latched at each polygon's BEGIN
	uint32_t texFormat;       // GFX_TEX_FORMAT (TEXIMAGE_PARAM)
	uint32_t palFormat;       // GFX_PAL_FORMAT (PLTT_BASE)
	uint32_t flush;           // GFX_FLUSH: a write requests the swap (HG_GX_NO_FLUSH: none pending)
	uint32_t viewport;        // GFX_VIEWPORT
	uint32_t status;          // GFX_STATUS (reads 0: never busy)
	uint32_t sink;            // every other 32-bit command or parameter register
	int32_t  sinkS32;         // the signed ones (MATRIX_LOAD4x4, GFX_BOX_TEST, ...)
	uint16_t sink16;          // the 16-bit ones (GFX_CUTOFF_DEPTH, RAM usage counters)
	uint16_t toonTable[32];
	uint16_t edgeTable[8];
	uint8_t  fogTable[32];
	int32_t  posResult[4];    // POINT_RESULT, GFX_POS_RESULT
	int16_t  vecResult[4];    // VECTOR_RESULT, GFX_VEC_RESULT
	int32_t  clipRead[16];    // MATRIX_READ_CLIP
	int32_t  vecRead[9];      // MATRIX_READ_VECTOR
} HgGx3dRegs;
#define HG_GX_NO_FLUSH 0xFFFFFFFFu
extern volatile HgGx3dRegs __hg_3d;

// gl2d's image record (the same layout as libnds' glImage).
typedef struct HgGlImage {
	int width, height, u_off, v_off, textureID;
} HgGlImage;

// libnds gl2d.h / videoGL.h, the same arguments and results (hg-prefixed, so a
// normal build can link them beside the real ones: the parity ROM does).
void hgGlScreen2D(void);
void hgGlBegin2D(void);
void hgGlEnd2D(void);
void hgGlSprite(int x, int y, int flipmode, const HgGlImage *spr);
void hgGlBoxFilled(int x1, int y1, int x2, int y2, int color);
void hgGlBox(int x1, int y1, int x2, int y2, int color);
int hgGlLoadTileSet(HgGlImage *sprite, int tile_wid, int tile_hei, int bmp_wid, int bmp_hei, int type,
                    int sizeX, int sizeY, int param, int pallette_width, const uint16_t *palette,
                    const uint8_t *texture);
void hgGlResetTextures(void);
int hgGlGenTextures(int n, int *names);
int hgGlDeleteTextures(int n, int *names);
void hgGlBindTexture(int target, int name);
int hgGlTexImage2D(int target, int empty1, int type, int sizeX, int sizeY, int empty2, int param,
                   const void *texture);
void hgGlColorTableEXT(int target, int empty1, uint16_t width, int empty2, int empty3, const uint16_t *table);
void hgGlColorSubTableEXT(int target, int start, int count, int empty1, int empty2, const uint16_t *data);
// The inline videoGL setters, for callers without the redirected registers
// (the parity ROM's software side); a guest build's own inline calls write
// __hg_3d directly.
void hgGlColor(uint16_t rgb15);
void hgGlClearColor(uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha);
void hgGlEnable(int bits);
void hgGlDisable(int bits);
void hgGlFlush(uint32_t mode);
uint32_t hgGlCurClearColor(void);   // gl2d's shadow of the clear colour (libnds' glCurClearColor)

// The 3D layer, for the compositor. hgGl3dFrameBegin() performs a pending
// swap and prepares the frame; then hgGl3dLine(y, line) for y = 0..191 in
// order gives each line as the 2D engine receives it: bits 0-5 red, 8-13
// green, 16-21 blue (6 bits each), 24-28 alpha (0: no 3D pixel).
// hgGl3dFrameBegin returns false when the frame has no 3D pixel at all (no
// polygon and a transparent rear plane).
bool hgGl3dFrameBegin(void);
void hgGl3dDamage(int *first, int *end);
void hgGl3dLine(int y, uint32_t *line);
// The painter form, for the compositor's painter path: when every polygon of
// the frame is nearer than all drawn before it (gl2d's case: one depth step per
// primitive, one glBegin2D a frame), hgGl3dPaintable() is true and
// hgGl3dPaintLine(y, row, fade6) writes line y's 3D pixels straight into a
// 15-bit row (bit 15 set), each 6-bit channel through fade6 (a brightness
// effect: 64 entries, 5-bit results) or halved (NULL); other pixels are left as
// they are. The same picture as hgGl3dLine, in submission order with no depth
// line. Lines in order, as hgGl3dLine; use one or the other in a frame.
bool hgGl3dPaintable(void);
void hgGl3dPaintLine(int y, uint16_t *row, const uint8_t *fade6);
// For a compositor that draws only what changed (the Home presenter, hgVideo.c):
// true when a flush closed a list the compositor has not drawn yet, or texel or
// palette memory changed since the last call (a texture the drawn list uses may
// look different; an upload of the same bytes is not a change). Clears the
// latter; the former clears when hgGl3dFrameBegin() takes the list.
bool hgGl3dTakeChanges(void);

typedef struct HgGlStats {
	uint32_t texBytesUsed, texBytesHigh;    // texel memory in use now, most ever (HG_GL_TEX_BYTES)
	uint32_t palBytesUsed, palBytesHigh;    // palette memory (HG_GL_PAL_BYTES)
	uint32_t texNamesHigh;                  // most texture names in use
	uint32_t polysHigh, vertsHigh;          // most polygons and vertices in one list
	uint32_t overflows;                     // polygons dropped: a full list (the hardware drops them too)
	uint32_t unsupported;                   // polygons outside the subset (not drawn)
	uint32_t allocFailures;                 // glTexImage2D / glColorTableEXT refused: memory full
	uint32_t swaps;                         // flushes taken
} HgGlStats;
void hgGlGetStats(HgGlStats *out);

#define HG_GL_TEX_BYTES   0x20000u   // texel memory: the menu's texture VRAM (bank A, 128 KiB)
#define HG_GL_PAL_BYTES   0x4000u    // palette memory (16 KiB: 512 sixteen-colour palettes)
#define HG_GL_MAX_NAMES   512        // texture names (libnds allows 2048)
#define HG_GL_MAX_POLYS   384        // polygons per list (the hardware: 2048)
#define HG_GL_MAX_VERTS   1536       // vertices per list (the hardware: 6144)

#ifdef __cplusplus
}
#endif
