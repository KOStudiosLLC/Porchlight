// The parity ROM's scenes: each is the same gl2d draw list for the real engine
// and the software one (through Gfx), plus the 2D layers around it.
#pragma once
#include <nds.h>
#include <gl2d.h>

#ifndef PARITY_MUTATION
#define PARITY_MUTATION "none"
#endif

// gl2d's glImage (and the software HgGlImage): the same layout.
typedef struct Img { int width, height, u_off, v_off, textureID; } Img;

typedef struct Gfx {
	const char *name;
	void (*screen2D)(void);
	void (*begin2D)(void);
	void (*end2D)(void);
	void (*sprite)(int x, int y, int flip, const Img *img);
	void (*boxFilled)(int x1, int y1, int x2, int y2, int color);
	void (*box)(int x1, int y1, int x2, int y2, int color);
	void (*color)(u16 rgb15);
	void (*flush)(u32 mode);
	int (*loadTileSet)(Img *sprite, int tw, int th, int bw, int bh, int type, int sx, int sy, int param, int pw,
	                   const u16 *pal, const u8 *tex);
	void (*bindTexture)(int target, int name);
	int (*genTextures)(int n, int *names);
	int (*deleteTextures)(int n, int *names);
	int (*texImage2D)(int type, int sx, int sy, int param, const void *tex);
	void (*colorTable)(u16 width, const u16 *table);
	void (*colorSubTable)(int start, int count, const u16 *data);
	void (*clearColor)(u8 r, u8 g, u8 b, u8 a);
	void (*enable)(int bits);
	void (*disable)(int bits);
} Gfx;

// The textures, loaded once on each side.
typedef struct TexSet {
	Img t8[1], t16[1], t32[1], t64[1], t128[1];
	Img dialog[256];       // 256x256, 16x16 tiles (the dialog box)
	Img box[4];            // 64x256, 64x64 tiles (boxfull)
	Img icon[3][8];        // 32x256, 32x32 frames (game icons)
	Img brace[1];          // 16x128
	Img arrow[4];          // 32x128, 32x32 (button arrows)
	Img start[3];          // 32x256, 32x80 (start border)
	Img sel[4];            // 64x64, 64x16 (the selection's action label)
	Img bubble[1];         // 16x8 texture, 11x8 sprite (the bubble tip)
	Img rgb256[1], rgba[1], rgb[1], rgb4[1];
	Img opaque0[1];        // 32x32 without colour-0 transparency
	Img wrap[1], wrapFlip[1];
	int dialogId, iconId[3];
} TexSet;

typedef struct Regs2D {
	u32 dispcnt;
	u16 bgcnt[4];
	s16 pa[2], pb[2], pc[2], pd[2];
	s32 x[2], y[2];
	u16 bldcnt, bldalpha, bldy;
} Regs2D;

typedef struct Scene {
	const char *name;
	int steps;                                            // frames compared
	void (*setup2D)(void);                                // BG and OBJ content (step 0)
	void (*regs)(Regs2D *r, int step);                    // registers for each step (after the defaults)
	void (*draw3D)(const Gfx *g, const TexSet *t, int step);
	bool redraw;                                          // draw the list again at every step
	void (*between)(const Gfx *g, const TexSet *t, int step);   // before a step's frame (both sides)
} Scene;

int sceneCount(void);
const Scene *sceneGet(int n);
int sceneFind(const char *name);
void scenesLoadTextures(const Gfx *g, TexSet *t);
void scenesDefault2D(void);
void sceneRegsDefault(Regs2D *r);
u16 *sceneBg3(void);
u8 *sceneBg2(void);
