#include "../navTransition.h"
#include "iconHandler.h"
#include "../keptRoom.h"
#include "draw2d.h"
#include "iconPalette.h"
#include "ThemeTextures.h"
#include "common/twlmenusettings.h"
#include "common/logging.h"
#include <gl2d.h>
#include <ctype.h>
#include <nds.h>
#include <stdio.h>
#include <sys/stat.h>
#include <cstring>
#include <algorithm>

bool initialized;

static int _iconTexID[NDS_ICON_BANK_COUNT];
alignas(4) static u16 _paletteCache[NDS_ICON_BANK_COUNT][16];
static u8 KEPT(_tileCache)[NDS_ICON_BANK_COUNT][4096] KEPT_ROOM(u8[NDS_ICON_BANK_COUNT][4096]);
static int _snapshotTexID[NDS_ICON_SNAPSHOT_POOLS][NDS_ICON_BANK_COUNT];
static bool _snapshotLoaded[NDS_ICON_SNAPSHOT_POOLS][NDS_ICON_BANK_COUNT];
#ifndef HG_PAINTED
static glImage shadeImage{};
static u8 shadeTiles[512] __attribute__((aligned(4)));
static int shadeOf = -1, shadeColour = -1;
static int _snapshotShade[NDS_ICON_SNAPSHOT_POOLS];      // the shadow under a row's raised icon goes with that row: there is one live one
static bool _shadeCopied[NDS_ICON_SNAPSHOT_POOLS];
#endif

void snapshotIconTextures(int pool) {
    if (pool < 0 || pool >= NDS_ICON_SNAPSHOT_POOLS) return;
    memset(_snapshotLoaded[pool], 0, sizeof(_snapshotLoaded[pool]));
#ifndef HG_PAINTED
    _shadeCopied[pool] = false;
#endif
}

void remapSnapshotIcon(glImage &image, int pool) {
    if (pool < 0 || pool >= NDS_ICON_SNAPSHOT_POOLS) return;
#ifndef HG_PAINTED
    if (image.textureID == shadeImage.textureID) {
        if (!_shadeCopied[pool]) {
            u16 flat[16]; for (u16 &c : flat) c = shadeColour;
            d2TexImage(_snapshotShade[pool], 32, 32, shadeTiles);
            d2TexPalette(_snapshotShade[pool], 16, flat);
            _shadeCopied[pool] = true;
        }
        image.textureID = _snapshotShade[pool];
        return;
    }
#endif
    for (int bank = 0; bank < NDS_ICON_BANK_COUNT; ++bank) {
        if (image.textureID != _iconTexID[bank]) continue;
        if (!_snapshotLoaded[pool][bank]) {
#ifdef HG_PAINTED
            glBindTexture(0, _snapshotTexID[pool][bank]);
            glTexImage2D(0, 0, GL_RGB16, TEXTURE_SIZE_32, TEXTURE_SIZE_32, 0,
                         TEXGEN_OFF | GL_TEXTURE_COLOR0_TRANSPARENT,
                         _tileCache[bank] + std::clamp(image.v_off, 0, 224) * 16);
            glColorSubTableEXT(0, 0, 16, 0, 0, _paletteCache[bank]);
#else
            d2TexImage(_snapshotTexID[pool][bank], 32, 32, _tileCache[bank] + std::clamp(image.v_off, 0, 224) * 16);
            d2TexPalette(_snapshotTexID[pool][bank], 16, _paletteCache[bank]);
#endif
            _snapshotLoaded[pool][bank] = true;
        }
        image.textureID = _snapshotTexID[pool][bank];
        image.v_off = 0;
        return;
    }
}

glImage _ndsIcon[NDS_ICON_BANK_COUNT][TWL_ICON_FRAMES];

static u8 clearTiles[(32 * 256) / 2] = {0};
static u16 blackPalette[16 * 8] = {0};

#ifndef HG_PAINTED
const glImage *iconShade(int num, u16 colour) {
	if (BAD_ICON_IDX(num)) return nullptr;
	if (shadeOf != num || shadeColour != colour) {
		const int oldIME = enterCriticalSection();
		memcpy(shadeTiles, _tileCache[num], sizeof(shadeTiles));
		u16 flat[16]; for (u16 &c : flat) c = colour;
		d2TexSource(shadeImage.textureID, 32, 32, shadeTiles);
		d2TexPalette(shadeImage.textureID, 16, flat);
		shadeOf = num; shadeColour = colour;
		leaveCriticalSection(oldIME);
	}
	return shadeImage.textureID ? &shadeImage : nullptr;
}
#endif

/**
 * Gets the current icon stored at the specified index.
 * If the index is out of bounds or the icon manager is not
 * initialized, returns null.
 */
const glImage *getIcon(int num) {
	if (BAD_ICON_IDX(num) || !initialized)
		return NULL;
	return _ndsIcon[num];
}

/**
 * Copied glLoadTileSet directly from gl2d.c
 *
 * With the added feature of specifitying the preallocated textureID.
 * The texture ID is intended to have already been initialized, as well
 * as palette already set.
 *
 * Do not call this directly, instead, use only loadIcon.
 */
void glLoadTileSetIntoSlot(int num, int tile_wid, int tile_hei, int bmp_wid, int bmp_hei, GL_TEXTURE_TYPE_ENUM type,
			   int sizeX, int sizeY, int param, int pallette_width, const u16 *_palette,
			   const uint8 *_texture, bool init) {
	int textureID;
	glImage *sprite;

	switch (num) {
	default:
		if (BAD_ICON_IDX(num))
			return;
		textureID = _iconTexID[num];
		sprite = _ndsIcon[num];
		break;
	}

#ifdef HG_PAINTED
	glBindTexture(0, textureID);
	glTexImage2D(0, 0, type, sizeX, sizeY, 0, param, _texture);
	glColorTableEXT(0, 0, pallette_width, 0, 0, _palette);
#else
	// The bank's own cache is the texture's pixels: no second copy (draw2d.h).
	(void)type; (void)param;
	d2TexSource(textureID, 8 << sizeX, 8 << sizeY, _texture);
	d2TexPalette(textureID, pallette_width, _palette);
#endif

	int i = 0;
	int x, y;

	// init sprites texture coords and texture ID
	for (y = 0; y < (bmp_hei / tile_hei); y++) {
		for (x = 0; x < (bmp_wid / tile_wid); x++) {
			sprite[i].width = tile_wid;
			sprite[i].height = tile_hei;
			sprite[i].u_off = x * tile_wid;
			sprite[i].v_off = y * tile_hei;
			sprite[i].textureID = textureID;
			i++;
		}
	}
}

static inline GL_TEXTURE_SIZE_ENUM tex_height(int texHeight) {
	switch (texHeight) {
	case 8:
		return TEXTURE_SIZE_8;
	case 16:
		return TEXTURE_SIZE_16;
	case 32:
		return TEXTURE_SIZE_32;
	case 64:
		return TEXTURE_SIZE_64;
	case 128:
		return TEXTURE_SIZE_128;
	case 256:
		return TEXTURE_SIZE_256;
	case 512:
		return TEXTURE_SIZE_512;
	case 1024:
		return TEXTURE_SIZE_1024;
	default:
		return TEXTURE_SIZE_8;
	}
}

/**
 * Initializes an icon into one of 6 existing banks, overwritting
 * the previous data.
 * num must be in the range [0, 5], OR ONE OF
 * GBA_ICON, GBC_ICON, or NES_ICON
 *
 * If init is true, then the palettes will be copied into
 * texture memory before being bound with
 * glColorTableEXT.
 *
 * Otherwise, they will be replacing the existing palette
 * using glColorTableSubEXT at the same memory location.
 */
#ifndef HG_PAINTED
static u32 loadOwner = 0;   // of the load in progress (set with interrupts off)
#endif
void glLoadIcon(int num, const u16 *_palette, const u8 *_tiles, int texHeight, bool init) {
    const int uploadLine=REG_VCOUNT;
    // A texture whose file was not found has no pixels, and a non-paletted
    // one has no palette: draw a clear icon rather than read through NULL.
    if (!_tiles) _tiles = clearTiles;
    if (!_palette) _palette = blackPalette;
    // VBlank also binds textures and uploads palettes. Publish the pixels,
    // cached snapshot and sprite descriptors as one interrupt-safe update.
    const int oldIME = enterCriticalSection();
    if (!BAD_ICON_IDX(num)) memcpy(_tileCache[num], _tiles, std::min(4096, texHeight * 16));
#ifndef HG_PAINTED
    if (shadeOf == num) shadeOf = -1;
#endif
	if (BAD_ICON_IDX(num)) { leaveCriticalSection(oldIME); return; }
	// Halfword-safe copy into the word-aligned cache; GL then reads the cache,
	// never the caller's possibly 2-aligned buffer.
	iconCopyPalette(_paletteCache[num], _palette);
#ifndef HG_PAINTED
	d2TexOwner(_iconTexID[num], loadOwner);   // takes effect with the dots, in one step
#endif

	glLoadTileSetIntoSlot(num,
			      32,		     // sprite width
			      32,		     // sprite height
			      32,		     // bitmap image width
			      texHeight,	     // bitmap image height
			      GL_RGB16,		     // texture type for glTexImage2D() in videoGL.h
			      TEXTURE_SIZE_32,       // sizeX for glTexImage2D() in videoGL.h
			      // FEATURE: NAV_ICON_BANK_FIXED_SIZE. Every bank keeps the
			      // 32x256 allocation iconManagerInit() made, whatever the
			      // icon's own height. glTexImage2D() frees and reallocates a
			      // texture whose size changes, so a 32-high icon replacing a
			      // 256-high one (a cleared bank, an animated DSi icon) moved
			      // the texture: a row drawn the frame before still pointed at
			      // the old place and showed its old pixels for one frame.
			      // The sprites (bmp_hei above) still cover only this icon's
			      // own frames; rows past texHeight are never sampled.
			      tex_height(TWL_TEX_HEIGHT), // sizeY: fixed, never moves
			      TEXGEN_OFF | GL_TEXTURE_COLOR0_TRANSPARENT,
			      16,		 // Length of the palette to use (16 colors)
			      _paletteCache[num], // Image palette (word-aligned cache)
			      _tileCache[num],   // the bank's own 4096-byte cache: a whole 32x256 image
			      init);
    leaveCriticalSection(oldIME);
    if (!init) navTransitionIconUpload(uploadLine,REG_VCOUNT);
}

void glLoadPalette(int num, const u16 *_palette) {
	const int oldIME = enterCriticalSection();
	if (!BAD_ICON_IDX(num)) iconCopyPalette(_paletteCache[num], _palette ? _palette : blackPalette);

	glReloadIconPalette(num);
	leaveCriticalSection(oldIME);
}

/**
 * Reloads the palette in the given slot from
 * the palette cache.
 */
void glReloadIconPalette(int num) {

	int textureID;
	const u16 *cachedPalette;
	switch (num) {
	default:
		if (BAD_ICON_IDX(num))
			return;
		textureID = _iconTexID[num];
		cachedPalette = _paletteCache[num];
		break;
	}
	
	// The active binding and palette allocator are shared with the VBlank ISR.
	const int oldIME = enterCriticalSection();
#ifdef HG_PAINTED
	glBindTexture(0, textureID);
	glColorTableEXT(0, 0, 16, 0, 0, cachedPalette);
#else
	d2TexPalette(textureID, 16, cachedPalette);
#endif
	leaveCriticalSection(oldIME);
}

/**
 * Reloads all the palettes in the palette cache if
 * they have been corrupted.
 */
void reloadIconPalettes() {
	for (int i = 0; i < NDS_ICON_BANK_COUNT; i++) {
		glReloadIconPalette(i);
	}
}
/**
 * Loads an icon into one of 6 existing banks, overwritting
 * the previous data.
 * num must be in the range [0, 5], or else this function
 * does nothing.
 *
 * If init is true, then the palettes will be copied into
 * texture memory before being bound with
 * glColorTableEXT.
 *
 * Otherwise, they will be replacing the existing palette
 * using glColorTableSubEXT at the same memory location.
 */
void glLoadIcon(int num, const u16 *palette, const u8 *tiles, int texHeight) {
	glLoadIcon(num, palette, tiles, texHeight, false);
}
#ifndef HG_PAINTED
// The owner and the dots go in as one step: no VBlank handler between them.
static u32 iconBankOwners[NDS_ICON_BANK_COUNT] = {};   // the tile whose picture each bank was last given
u32 iconBankOwner(int num) { return BAD_ICON_IDX(num) ? 0 : iconBankOwners[num]; }
void glLoadIconFor(u32 owner, int num, const u16 *palette, const u8 *tiles, int texHeight) {
	const int oldIME = enterCriticalSection();
	if (!BAD_ICON_IDX(num)) iconBankOwners[num] = owner;
	loadOwner = owner;
	glLoadIcon(num, palette, tiles, texHeight, false);
	loadOwner = 0;
	leaveCriticalSection(oldIME);
}
void glClearIconFor(u32 owner, int num) {
	const int oldIME = enterCriticalSection();
	if (!BAD_ICON_IDX(num)) iconBankOwners[num] = owner;
	loadOwner = owner;
	glClearIcon(num);
	loadOwner = 0;
	leaveCriticalSection(oldIME);
}
#endif

/**
 * Clears an icon from the bank.
 */
void glClearIcon(int num) { glLoadIcon(num, blackPalette, clearTiles, 256, true); }

/**
 * Allocates and initializes the VRAM locations for
 * icons. Must be called before the icon manager is used.
 */
void iconManagerInit() {
	logPrint("iconManagerInit()\n");

	tex().loadIconUnknownTexture();

	// Allocate texture memory for 6 textures.
#ifdef HG_PAINTED
	glGenTextures(NDS_ICON_BANK_COUNT, _iconTexID);
#else
	for (int i = 0; i < NDS_ICON_BANK_COUNT; i++) _iconTexID[i] = d2GenTexture();
	shadeImage.width = shadeImage.height = 32; shadeImage.textureID = d2GenTexture(); shadeOf = -1;
#endif

	// Initialize empty data for the 6 textures.
	for (int i = 0; i < NDS_ICON_BANK_COUNT; i++) {
		// Todo: Check if this is too much VRAM for NDS icons.
		glLoadIcon(i, tex().iconUnknownTexture()->palette(), tex().iconUnknownTexture()->bytes(),
			   TWL_TEX_HEIGHT, true);
	}

	// Reserve the bounded transition copies at startup. The later VBlank
	// upload reuses these slots and palettes without allocating in the IRQ.
	for (int pool = 0; pool < NDS_ICON_SNAPSHOT_POOLS; ++pool) {
#ifdef HG_PAINTED
		glGenTextures(NDS_ICON_BANK_COUNT, _snapshotTexID[pool]);
		for (int i = 0; i < NDS_ICON_BANK_COUNT; ++i) {
			glBindTexture(0, _snapshotTexID[pool][i]);
			glTexImage2D(0, 0, GL_RGB16, TEXTURE_SIZE_32, TEXTURE_SIZE_32, 0,
			             TEXGEN_OFF | GL_TEXTURE_COLOR0_TRANSPARENT, clearTiles);
			glColorTableEXT(0, 0, 16, 0, 0, blackPalette);
		}
#else
		for (int i = 0; i < NDS_ICON_BANK_COUNT; ++i) {
			_snapshotTexID[pool][i] = d2GenTexture();
			d2TexImage(_snapshotTexID[pool][i], 32, 32, clearTiles);
			d2TexPalette(_snapshotTexID[pool][i], 16, blackPalette);
		}
		_snapshotShade[pool] = d2GenTexture();
		d2TexImage(_snapshotShade[pool], 32, 32, clearTiles);
		d2TexPalette(_snapshotShade[pool], 16, blackPalette);
#endif
	}

	// set initialized.
	initialized = true;
}
