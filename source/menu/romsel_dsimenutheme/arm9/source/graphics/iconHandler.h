#include <gl2d.h>

#pragma once

#define NDS_ICON_BANK_COUNT 7
#define TWL_ICON_FRAMES 8
#define TWL_TEX_HEIGHT 256

// Checks if the icon is a bad index
#define BAD_ICON_IDX(i) (i < 0 || i > (NDS_ICON_BANK_COUNT - 1))

/**
 * Gets the current icon stored at the specified index.
 * If the index is out of bounds or the icon manager is not
 * initialized, returns null.
 */
const glImage* getIcon(int num);

/**
 * Allocates and initializes the VRAM locations for
 * icons. Must be called before the icon manager is used.
 */
void iconManagerInit();

/**
 * Loads an icon into one of 6 existing banks, overwritting 
 * the previous data.
 * num must be in the range [0, 5] else this function
 * does nothing.
 * 
 * If init is true, then the palettes will be copied into
 * texture memory before being bound with
 * glColorTableEXT. 
 * 
 * Otherwise, they will be replacing the existing palette
 * using glColorTableSubEXT at the same memory location.
 * 
 * texHeight must be a power of two, or bad things will happen.
 */
void glLoadIcon(int num, const u16 *palette, const u8 *tiles, int texHeight = 32);
// The same, for a named tile. owner: the tile this picture belongs to (iconTitle.cpp, iconOwner());
// 0: nobody's. A tile's sprite is shown only while its slot holds a picture loaded for that tile
// (draw2d.h, d2TexOwner). The guest's drawing has no such check: there these are the plain calls.
#ifndef HG_PAINTED
void glLoadIconFor(u32 owner, int num, const u16 *palette, const u8 *tiles, int texHeight = 32);
u32 iconBankOwner(int num);   // the owner of the last load of this bank
// The outline of the picture in a bank, in one colour: the shadow under a lifted icon (navTileLift.h). Made again
// only when the bank or the colour has changed; costs nothing else.
const glImage *iconShade(int num, u16 colour);
void glClearIconFor(u32 owner, int num);
#else
#define glLoadIconFor(owner, ...) glLoadIcon(__VA_ARGS__)
#define glClearIconFor(owner, num) glClearIcon(num)
#endif

/**
 * Loads an icon's palette into one of 6 existing banks,
 * overwritting the previous data.
 * num must be in the range [0, 5] else this function
 * does nothing.
 */
void glLoadPalette(int num, const u16 *palette);


/**
 * Clears an icon in the bank.
 */
void glClearIcon(int num);

/**
 * Reloads the palette of the icon in the 
 * numth slot, if it has been corrupted.
 */
void glReloadIconPalette(int num);

/**
 * Reloads the palette of all the icons in a slot, if
 * they have been corrupted.
 */
void reloadIconPalettes();
// Preserve the visible frame of each reusable icon bank during navigation.
// Two pools: a reversed row slide keeps both frozen rows on screen, so the
// copy taken for one must never overwrite the copy the other still shows.
// The menu has a third: tiles still on their way out when the row takes yet another order keep their pictures.
#ifdef HOME_GUEST
#define NDS_ICON_SNAPSHOT_POOLS 2
#else
#define NDS_ICON_SNAPSHOT_POOLS 3
#endif
void snapshotIconTextures(int pool);
void remapSnapshotIcon(glImage &image, int pool);
