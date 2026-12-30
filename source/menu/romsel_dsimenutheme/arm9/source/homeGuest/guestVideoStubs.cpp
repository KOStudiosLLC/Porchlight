// Home guest (Stage 2): libnds' display functions the menu calls, over the
// guest's RAM display hardware (common/homeGuestVideo.h, universal/home_guest/
// runtime/hgVideo.c) instead of the paused game's.
//
// These replace the libnds9 members gl2d.o, videoGL.o, videoGL_base.o,
// sprite.o, background.o and console.o in a guest link: their code programs
// the 3D engine (the paused game's, wall W1), the OBJ and BG registers (W2)
// and VRAM. gl2d and the videoGL texture calls are the software gl2d's
// (universal/home_guest/runtime/hgGl2d.c): the same arguments and results,
// drawn by the CPU into the 3D layer the Home display backend composes as the
// bottom screen's BG0 (Stage 3).
#if defined(HOME_GUEST) && !defined(HOME_GUEST_HELLO)
#include <nds.h>
#include <gl2d.h>
#include <stddef.h>
#include "homeGuestRuntime.h"
#include "hgGl2d.h"

static_assert(sizeof(glImage) == sizeof(HgGlImage) && offsetof(glImage, width) == offsetof(HgGlImage, width) &&
              offsetof(glImage, height) == offsetof(HgGlImage, height) &&
              offsetof(glImage, u_off) == offsetof(HgGlImage, u_off) &&
              offsetof(glImage, v_off) == offsetof(HgGlImage, v_off) &&
              offsetof(glImage, textureID) == offsetof(HgGlImage, textureID),
              "gl2d's glImage is the software gl2d's HgGlImage");

extern "C" {

// ---- videoGL / gl2d ------------------------------------------------------
// glCurClearColor is libnds' shadow of the clear colour, which the inline
// glClearColor() ORs into; glScreen2D leaves it as libnds' does.
u32 glCurClearColor;

void glScreen2D(void)
{
	hgGlScreen2D();
	glCurClearColor = hgGlCurClearColor();
}
void glBegin2D(void) { hgGlBegin2D(); }
void glEnd2D(void) { hgGlEnd2D(); }
void glSprite(int x, int y, int flipmode, const glImage *spr) { hgGlSprite(x, y, flipmode, (const HgGlImage *)spr); }
void glBoxFilled(int x1, int y1, int x2, int y2, int color) { hgGlBoxFilled(x1, y1, x2, y2, color); }
void glBox(int x1, int y1, int x2, int y2, int color) { hgGlBox(x1, y1, x2, y2, color); }
void glResetTextures(void) { hgGlResetTextures(); }
void glBindTexture(int target, int name) { hgGlBindTexture(target, name); }
int glGenTextures(int n, int *names) { return hgGlGenTextures(n, names); }
int glDeleteTextures(int n, int *names) { return hgGlDeleteTextures(n, names); }
int glTexImage2D(int target, int empty1, GL_TEXTURE_TYPE_ENUM type, int sizeX, int sizeY, int empty2, int param,
                 const void *texture)
{
	return hgGlTexImage2D(target, empty1, (int)type, sizeX, sizeY, empty2, param, texture);
}
void glColorTableEXT(int target, int empty1, u16 width, int empty2, int empty3, const u16 *table)
{
	hgGlColorTableEXT(target, empty1, width, empty2, empty3, table);
}
void glColorSubTableEXT(int target, int start, int count, int empty1, int empty2, const u16 *data)
{
	hgGlColorSubTableEXT(target, start, count, empty1, empty2, data);
}
int glLoadTileSet(glImage *sprite, int tile_wid, int tile_hei, int bmp_wid, int bmp_hei, GL_TEXTURE_TYPE_ENUM type,
                  int sizeX, int sizeY, int param, int pallette_width, const u16 *palette, const u8 *texture)
{
	return hgGlLoadTileSet((HgGlImage *)sprite, tile_wid, tile_hei, bmp_wid, bmp_hei, (int)type, sizeX, sizeY, param,
	                       pallette_width, palette, texture);
}

// ---- sprites (OAM) ----------------------------------------------------------
// oamMain's shadow OAM is the virtual OAM itself, so oamUpdate() has nothing to
// copy; oamInit() sets the sprite mapping in the virtual DISPCNT exactly as
// libnds 2.0's does in the real one (its sprite.o: DISPCNT & 0x7F8FFF8F, then
// OBJ on | mapping & 0x0FFFEFF0 | the extended-palette bit). The mapping's low
// bits are libnds' tile shift, not DISPCNT bits: ORed in, SpriteMapping_1D_128's
// 2 turned the bottom screen's mode 5 into mode 7, which shows no bitmap.
OamState oamMain;

void oamInit(OamState *oam, SpriteMapping mapping, bool extPalette)
{
	oam->spriteMapping = mapping;
	oam->gfxOffsetStep = (mapping & 3) + 5;
	oam->oamMemory = (SpriteEntry *)(oam == &oamMain ? OAM : OAM_SUB);
	for (int i = 0; i < 128; i++) {
		oam->oamMemory[i].attribute[0] = ATTR0_DISABLED;
		oam->oamMemory[i].attribute[1] = 0;
		oam->oamMemory[i].attribute[2] = 0;
	}
	for (int i = 0; i < 32; i++) {            // the affine matrices: identity
		oam->oamMemory[i * 4 + 0].attribute[3] = 0x100;
		oam->oamMemory[i * 4 + 1].attribute[3] = 0;
		oam->oamMemory[i * 4 + 2].attribute[3] = 0;
		oam->oamMemory[i * 4 + 3].attribute[3] = 0x100;
	}
	const u32 flags = DISPLAY_SPR_ACTIVE | ((u32)mapping & 0x0FFFEFF0u) | (extPalette ? DISPLAY_SPR_EXT_PALETTE : 0u);
	if (oam == &oamMain)
		REG_DISPCNT = (REG_DISPCNT & 0x7F8FFF8Fu) | flags;
	else
		REG_DISPCNT_SUB = (REG_DISPCNT_SUB & 0x7F8FFF8Fu) | flags;
}

void oamUpdate(OamState *) {}

// ---- backgrounds ---------------------------------------------------------------
// What libnds 2.0's bgInit_call / bgInitSub_call (background.o) do to the
// registers, on the virtual ones: the control word (map base, in 16 KiB units
// for bitmaps; tile base; the 256-colour bit for an 8-bit text layer; the size's
// own register bits), the layer turned on in DISPCNT, and for a rotation or
// bitmap layer the identity matrix at the origin (bgUpdate after scale 1.0,
// angle 0, no scroll).
static void bgInitVirtual(bool sub, int layer, BgType type, BgSize size, int mapBase, int tileBase)
{
	const u16 cnt = (u16)(((unsigned)mapBase << 8) | ((unsigned)tileBase << 2) |
	                      (type == BgType_Text8bpp ? 0x80u : 0u) | ((unsigned)size & 0xFFFF));
	if (sub) {
		__hg_vv.bgcntSub[layer & 3] = cnt;
		__hg_vv.dispcntSub |= 1u << (8 + (layer & 3));
	} else {
		__hg_vv.bgcnt[layer & 3] = cnt;
		__hg_vv.dispcnt |= 1u << (8 + (layer & 3));
	}
	if (type == BgType_Text8bpp || type == BgType_Text4bpp)
		return;
	if (sub) {
		if ((layer & 3) == 3) {
			__hg_vv.bg3paSub = 0x100; __hg_vv.bg3pbSub = 0; __hg_vv.bg3pcSub = 0; __hg_vv.bg3pdSub = 0x100;
			__hg_vv.bg3xSub = 0; __hg_vv.bg3ySub = 0;
		}
	} else if ((layer & 3) == 2) {
		__hg_vv.bg2pa = 0x100; __hg_vv.bg2pb = 0; __hg_vv.bg2pc = 0; __hg_vv.bg2pd = 0x100;
		__hg_vv.bg2x = 0; __hg_vv.bg2y = 0;
	} else if ((layer & 3) == 3) {
		__hg_vv.bg3pa = 0x100; __hg_vv.bg3pb = 0; __hg_vv.bg3pc = 0; __hg_vv.bg3pd = 0x100;
		__hg_vv.bg3x = 0; __hg_vv.bg3y = 0;
	}
}

int bgInit_call(int layer, BgType type, BgSize size, int mapBase, int tileBase)
{
	bgInitVirtual(false, layer, type, size, mapBase, tileBase);
	return layer;
}

int bgInitSub_call(int layer, BgType type, BgSize size, int mapBase, int tileBase)
{
	bgInitVirtual(true, layer, type, size, mapBase, tileBase);
	return layer + 4;
}

// ---- the console ------------------------------------------------------------------
// The menu opens a text console only for a start-up it cannot continue (no card,
// its own files missing). In Home that screen is not the menu's to take: leave
// Home, and the game resumes (the report says where).
PrintConsole *consoleDemoInit(void)
{
	hgGuestUnreachable(0xC0);
}

} // extern "C"
#endif
