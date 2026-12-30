#include <strings.h>
#include <cerrno>
#include "navLibrary.h"
#include "navGames.h"
#include "navTransition.h"
#include "navHistory.h"
#include "navGameKey.h"
/*-----------------------------------------------------------------
 Copyright (C) 2005 - 2013
		Michael "Chishm" Chisholm
		Dave "WinterMute" Murphy
		Claudio "sverx"
		Michael "mtheall" Theall

 This program is free software; you can redistribute it and/or
 modify it under the terms of the GNU General Public License
 as published by the Free Software Foundation; either version 2
 of the License, or (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

------------------------------------------------------------------*/
#include "common/homeGuestFixed.h"
#include "slotOrder.h"
#include "iconTitle.h"
#include "argvFile.h"
#include "pngSize.h"
#include "dsiMenuIcon.h"
#include "navCatalogue.h"
#include "slotRecord.h"
#include "navFolderIconCache.h"
#include "navFolderPreview.h"
#include "navGameTitle.h"
#include "navHomebrewTitle.h"
#include "common/twlmenusettings.h"
#include "common/bootstrapsettings.h"
#include "common/systemdetails.h"
#include <gl2d.h>
#include "common/stringtool.h"
#include "common/savesFolder.h"
#include "common/tonccpy.h"
#include "fileBrowse.h"
#include "graphics/fontHandler.h"
#include "graphics/launchCard.h"
#include "graphics/iconHandler.h"
#include "common/lodepng.h"
#include <memory>
#include <new>
#include "common/logging.h"
#include "graphics/paletteEffects.h"
#include "graphics/queueControl.h"
#include "graphics/ThemeConfig.h"
#include "graphics/ThemeTextures.h"
#include "language.h"
#include "navBackArrowArt.h"
#if !defined(HOME_GUEST) || HOME_WRITES
#include "navLiftHint.h"
#include "navInput.h"
#include "graphics/navFooterStrip.h"
#endif
#include "navTransition.h"
#include "ndsheaderbanner.h"
#include "bannerAnimationPolicy.h"
#include "navLetters.h"
#include "navFolderContents.h"
#include "myDSiMode.h"
#include <ctype.h>
#include <nds.h>
#include <nds/arm9/dldi.h>
#include <stdio.h>
#include <sys/stat.h>
#include <vector>

#define ICON_POS_X 112
#define ICON_POS_Y 96

extern bool showdialogbox;
extern bool dbox_showIcon;
extern bool startMenu;
// Artificial per-step card latency for emulator rigs (main.cpp, NAV_IO_DELAY_US).
// 0 by default, in which case it compares and returns.
extern void navIoDelay(void);

extern int currentBg;

extern int movingApp;

#define TITLE_CACHE_SIZE 0x80

static bool infoFound[41] = {false};
static const char16_t *cachedTitle[41];

std::string navFileOpsTitle(int slot) {
	return slot >= 0 && slot <= 40 && infoFound[slot] ? NavGameTitle::body(cachedTitle[slot]) : std::string();
}
// Another game on this page reads the same: only the file names tell them apart.
bool titleTwice(int slot) {
	if (slot < 0 || slot > 40 || !infoFound[slot] || !cachedTitle[slot]) return false;
	for (int i = 0; i < 40; ++i)
		if (i != slot && infoFound[i] && cachedTitle[i] && cachedTitle[i][0] == cachedTitle[slot][0] && !navSlotFile(i).empty()
		    && NavGameTitle::body(cachedTitle[i]) == NavGameTitle::body(cachedTitle[slot])) return true;
	return false;
}
std::string navGameMaker(int slot) {
	return slot >= 0 && slot <= 40 && infoFound[slot] ? NavGameTitle::maker(cachedTitle[slot]) : std::string();
}
NavHomebrewTitle::Said navHomebrewSaid(int slot) {
	return NavHomebrewTitle::read(slot >= 0 && slot <= 40 && infoFound[slot] ? cachedTitle[slot] : nullptr);
}
std::string navFileOpsTitleLine(int slot) {
	return slot >= 0 && slot <= 40 && cachedTitle[slot] ? NavGameTitle::firstLine(cachedTitle[slot]) : std::string();
}
static const char16_t *blankTitle = u"";
static NavFolderIconCache folderIcons;

static u32 arm9StartSig[4];

u8 tilesModified[(32 * 256) / 2] = {0};

#include "graphics/iconPalette.h"
#include "graphics/draw2d.h"
static PendingIcon pendingIcons[NDS_ICON_BANK_COUNT] = {};

// Whose picture a slot holds. Six slots serve forty tiles, and a new page, folder or order gives every
// tile a new entry: a slot's picture belongs to ONE tile of ONE listing. Every load names it (the listing's
// number, counted by iconNewListing() from fileBrowse.cpp navPageReset(), and the tile's), drawIcon() names the tile it draws,
// and the drawing shows a tile's icon only while its slot holds a picture loaded for that tile, or one that
// stands in for any tile (the theme's "?" and the empty picture, whoever they were loaded for): an empty tile
// until then, never the entry that had the slot before (draw2d.h, d2TexOwner). 0, no check: the carried
// entry's own slot, which serves nothing else.
#ifndef HG_PAINTED
static u32 iconListing = 0;
void iconNewListing() { ++iconListing; }
static inline u32 iconOwner(int num) { return num >= 0 && num < 40 ? (iconListing << 6 | u32(num)) + 2 : 0; }   // never 0 or D2OwnerStandIn
static u32 iconLoadOwner = 0;        // the tile the loads below are for; set by iconUpdate() and iconPlaceholder()
static bool iconLoadOwnerSet = false;
struct IconOwnerScope {              // the outermost call names the tile (iconUpdate() calls itself for a shortcut's target)
	const bool outer;
	explicit IconOwnerScope(int num) : outer(!iconLoadOwnerSet) { if (outer) { iconLoadOwner = iconOwner(num); iconLoadOwnerSet = true; } }
	~IconOwnerScope() { if (outer) { iconLoadOwner = 0; iconLoadOwnerSet = false; } }
};
#define ICON_OWNER_SCOPE(num) IconOwnerScope iconOwnerScope(num)
struct IconStandInScope {            // the "?" and the empty picture: right under any tile until its own arrives
	const u32 was;
	IconStandInScope() : was(iconLoadOwner) { if (was) iconLoadOwner = D2OwnerStandIn; }
	~IconStandInScope() { iconLoadOwner = was; }
};
#define ICON_STAND_IN IconStandInScope iconStandInScope
#else
#define ICON_OWNER_SCOPE(num)
#define ICON_STAND_IN
#endif

static void convertIconTilesToRaw(u8 *tilesSrc, u8 *tilesNew, bool twl) {
	int PY = 32;
	if (twl)
		PY = 32 * 8;
	const int PX = 16;
	const int TILE_SIZE_Y = 8;
	const int TILE_SIZE_X = 4;
	int index = 0;
	for (int tileY = 0; tileY < PY / TILE_SIZE_Y; ++tileY) {
		for (int tileX = 0; tileX < PX / TILE_SIZE_X; ++tileX)
			for (int pY = 0; pY < TILE_SIZE_Y; ++pY)
				for (int pX = 0; pX < TILE_SIZE_X; ++pX) // TILE_SIZE/2 since one u8 equals two pixels (4 bit depth)
					tilesNew[pX + tileX * TILE_SIZE_X + PX * (pY + tileY * TILE_SIZE_Y)] = tilesSrc[index++];
	}
}

/**
 * Queue the icon update.
 */
void deferLoadIcon(u8 *tilesSrc, u16 *palSrc, int num, bool twl) {
	if (BAD_ICON_IDX(num)) return;
	// Convert outside the IRQ; retain values, not pointers into a banner that
	// the next selection can overwrite before the upload window arrives.
	convertIconTilesToRaw(tilesSrc, tilesModified, twl);
	const int saved = enterCriticalSection();
	PendingIcon &pending = pendingIcons[num];
	memcpy(pending.tiles, tilesModified, twl ? 4096 : 512);
	memcpy(pending.palette, palSrc, sizeof(pending.palette));
	pending.twl = twl;
#ifndef HG_PAINTED
	pending.owner = iconLoadOwner;
#endif
	pending.ready = true;
	leaveCriticalSection(saved);
}

/**
 * This is called in graphics/vblank handler to process
 * any deferred updates.
 */
void execDeferredIconUpdates() {
	for (int num = 0; num < NDS_ICON_BANK_COUNT; ++num) {
		PendingIcon &pending = pendingIcons[num];
		if (!pending.ready) continue;
		// The whole queue, every pass. The 3D chip's drawing let an upload start
		// only in lines 192..201 (its texture memory had to be back before line
		// 214) and all six fitted. A load here takes three to five lines (the
		// slot's cut pieces are redrawn), so that window passed two a frame, and
		// a row drawn in between showed the rest of its tiles with the pictures
		// of the listing before. Nothing here is mapped away from the screen:
		// no window. graphics.cpp calls d2TexApplyNow() after the queue.
#if !defined(HG_PAINTED) && defined(D2_OWNER_CONTROL)
		if (REG_VCOUNT < 192 || REG_VCOUNT >= 202) break;   // test build: the window as it was
#endif
		glLoadIconFor(pending.owner, num, pending.palette, pending.tiles, pending.twl ? TWL_TEX_HEIGHT : 32);
		pending.ready = false;
	}
}

// While the carry's row is held (graphics.cpp navCarryRowHold: a drop being
// renumbered, or a finished file operation publishing its row in place) the
// 3D picture on screen keeps being rendered from the icon banks as they are.
// An icon cleared or replaced from the theme's own art straight into a bank
// then showed in that held picture on another tile's place: a black tile for
// 2-3 frames beside a folder made by a drop (rig, v59e41 candidate and its
// merge with lane/carry-step2). Held, those uploads wait in the same queue as a
// game's own icon and go up with them when the hold ends.
bool navCarryRowHeld();
static struct { u16 *palette; u8 *pixels; } iconAside;   // systemIcon(): not into a bank
static void iconUploadRaw(int num, const u16 *palSrc, const u8 *raw, int height) {
	if (iconAside.pixels) {
		if (palSrc) memcpy(iconAside.palette, palSrc, 32);
		if (raw) memcpy(iconAside.pixels, raw, 512);
		return;
	}
	if (BAD_ICON_IDX(num)) return;
	if (!navCarryRowHeld()) { glLoadIconFor(iconLoadOwner, num, palSrc, raw, height); return; }
	static const u16 noPalette[16] = {};
	const int saved = enterCriticalSection();
	PendingIcon &pending = pendingIcons[num];
	const int bytes = height == TWL_TEX_HEIGHT ? 4096 : 512;
	if (raw) memcpy(pending.tiles, raw, bytes);
	else memset(pending.tiles, 0, bytes);
	memcpy(pending.palette, palSrc ? palSrc : noPalette, sizeof(pending.palette));
	pending.twl = height == TWL_TEX_HEIGHT;
#ifndef HG_PAINTED
	pending.owner = iconLoadOwner;
#endif
	pending.ready = true;
	leaveCriticalSection(saved);
}

bool iconUploadPending(int num) {
	return !BAD_ICON_IDX(num) && pendingIcons[num].ready;
}

//(u8(*tilesSrc)[(32 * 32) / 2], u16(*palSrc)[16])
void loadIcon(u8 *tilesSrc, u16 *palSrc, int num, bool twl) {
	// A held outgoing row is still visible even while currentBg is reset for the new directory.
	// So is the row under a carried entry (currentBg 2): the carry's loop answers a
	// press the moment it comes, mid-frame, and a texture bank remapped then is
	// one the 3D engine is drawing from (fileBrowse.cpp, carryRun).
	if (currentBg == 1 || movingApp != -1 || navTransitionHolding() || navCarryRowHeld()) {
		deferLoadIcon(tilesSrc, palSrc, num, twl);
	} else {
		convertIconTilesToRaw(tilesSrc, tilesModified, twl);
		glLoadIconFor(iconLoadOwner, num, (u16 *)palSrc, (u8 *)tilesModified, twl ? TWL_TEX_HEIGHT : 32);
	}
}

static inline void loadUnkIcon(int num) { ICON_STAND_IN; iconUploadRaw(num, tex().iconUnknownTexture()->palette(), tex().iconUnknownTexture()->bytes(), 32); }
static inline void loadGBAIcon(int num) { iconUploadRaw(num, tex().iconGBATexture()->palette(), tex().iconGBATexture()->bytes(), 32); }
static inline void loadGBIcon(int num) { iconUploadRaw(num, tex().iconGBTexture()->palette(), tex().iconGBTexture()->bytes(), 32); }
static inline void loadGBCIcon(int num) { const u8 *gb = tex().iconGBTexture()->bytes(); iconUploadRaw(num, tex().iconGBTexture()->palette(), gb && tex().iconGBTexture()->texHeight() >= 64 ? gb+(32*16) : gb, 32); }
static inline void loadNESIcon(int num) { iconUploadRaw(num, tex().iconNESTexture()->palette(), tex().iconNESTexture()->bytes(), 32); }
static inline void loadSGIcon(int num) { iconUploadRaw(num, tex().iconSGTexture()->palette(), tex().iconSGTexture()->bytes(), 32); }
static inline void loadSMSIcon(int num) { iconUploadRaw(num, tex().iconSMSTexture()->palette(), tex().iconSMSTexture()->bytes(), 32); }
static inline void loadGGIcon(int num) { iconUploadRaw(num, tex().iconGGTexture()->palette(), tex().iconGGTexture()->bytes(), 32); }
static inline void loadMDIcon(int num) { iconUploadRaw(num, tex().iconMDTexture()->palette(), tex().iconMDTexture()->bytes(), 32); }
static inline void loadSNESIcon(int num) { iconUploadRaw(num, tex().iconSNESTexture()->palette(), tex().iconSNESTexture()->bytes(), 32); }
static inline void loadPLGIcon(int num) { iconUploadRaw(num, tex().iconPLGTexture()->palette(), tex().iconPLGTexture()->bytes(), 32); }
static inline void loadA26Icon(int num) { iconUploadRaw(num, tex().iconA26Texture()->palette(), tex().iconA26Texture()->bytes(), 32); }
static inline void loadCOLIcon(int num) { iconUploadRaw(num, tex().iconCOLTexture()->palette(), tex().iconCOLTexture()->bytes(), 32); }
static inline void loadM5Icon(int num) { iconUploadRaw(num, tex().iconM5Texture()->palette(), tex().iconM5Texture()->bytes(), 32); }
static inline void loadINTIcon(int num) { iconUploadRaw(num, tex().iconINTTexture()->palette(), tex().iconINTTexture()->bytes(), 32); }
static inline void loadPCEIcon(int num) { iconUploadRaw(num, tex().iconPCETexture()->palette(), tex().iconPCETexture()->bytes(), 32); }
static inline void loadWSIcon(int num) { iconUploadRaw(num, tex().iconWSTexture()->palette(), tex().iconWSTexture()->bytes(), 32); }
static inline void loadNGPIcon(int num) { iconUploadRaw(num, tex().iconNGPTexture()->palette(), tex().iconNGPTexture()->bytes(), 32); }
static inline void loadCPCIcon(int num) { iconUploadRaw(num, tex().iconCPCTexture()->palette(), tex().iconCPCTexture()->bytes(), 32); }
static inline void loadVIDIcon(int num) { iconUploadRaw(num, tex().iconVIDTexture()->palette(), tex().iconVIDTexture()->bytes(), 32); }
static inline void loadIMGIcon(int num) { iconUploadRaw(num, tex().iconIMGTexture()->palette(), tex().iconIMGTexture()->bytes(), 32); }
static inline void loadMSXIcon(int num) { iconUploadRaw(num, tex().iconMSXTexture()->palette(), tex().iconMSXTexture()->bytes(), 32); }
static inline void loadMINIcon(int num) { iconUploadRaw(num, tex().iconMINITexture()->palette(), tex().iconMINITexture()->bytes(), 32); }
static inline void loadHBIcon(int num) { iconUploadRaw(num, tex().iconHBTexture()->palette(), tex().iconHBTexture()->bytes(), 32); }

static inline void clearIcon(int num) {
	ICON_STAND_IN;
	if (!navCarryRowHeld()) { glClearIconFor(iconLoadOwner, num); return; }
	iconUploadRaw(num, nullptr, nullptr, TWL_TEX_HEIGHT);   // cleared, in its window: every frame of the bank
}

void convertIconPalette(sNDSBannerSlot* ndsBanner) {
	effectColorModePalette(ndsBanner->palette, 16);

	if (ms().animateDsiIcons && ndsBanner->version == NDS_BANNER_VER_DSi) {
		for (int i = 0; i < 8; i++) {
			effectColorModePalette(ndsBanner->dsi_palette[i], 16);
		}
	}
}

void drawIcon(int Xpos, int Ypos, int num) {
	if (num == -1) { // Moving app icon
		navTransitionSprite(Xpos, Ypos, bannerFlip[40], &getIcon(6)[bnriconframenumY[40]]);
		if (bnriconPalLine[40] != bnriconPalLoaded[40]) {
			bnriconPalLoaded[40] = -1; // defer loading the palette
		}
	} else {
#ifndef HG_PAINTED
		d2Expect(iconOwner(num));   // shown only while the slot holds this tile's picture
#endif
		navTransitionSprite(Xpos, Ypos, bannerFlip[num], &getIcon(num % 6)[bnriconframenumY[num]]);
		if (num == CURPOS) launchCardPiece(1, Xpos, Ypos, bannerFlip[num], &getIcon(num % 6)[bnriconframenumY[num]]);
#ifndef HG_PAINTED
		d2Expect(0);
#endif
		if (bnriconPalLine[num] != bnriconPalLoaded[num]) {
			bnriconPalLoaded[num] = -1; // defer loading the palette
		}
	}
}

void loadDeferredIconPalettes() {
	for (int i = 0; i < 41; i++) {
		if (bnriconPalLoaded[i] == -1) {
#if defined(HG_PAINTED) || defined(D2_OWNER_CONTROL)
			if (REG_VCOUNT < 192 || REG_VCOUNT >= 202) return;   // the 3D chip's window; none in the menu's drawing (execDeferredIconUpdates)
#endif
#ifndef HG_PAINTED
			// The slot may have gone to another tile since this one was drawn: its colours stay as they are. (A still
			// icon after a colour-animated one kept that one's colours.) This tile's own next load brings its line.
			if (i < 40 && iconBankOwner(i % 6) != iconOwner(i)) { bnriconPalLoaded[i] = bnriconPalLine[i]; continue; }
#endif
			glLoadPalette(i < 40 ? i % 6 : 6, bnriconTile[i].dsi_palette[bnriconPalLine[i]]);
			bnriconPalLoaded[i] = bnriconPalLine[i];
		}
	}
}

void clearTitle(int num) {
	cachedTitle[num] = blankTitle;
}

// The parent return mark is DATA, not code. It used to be constructed here
// from a 25x21 ASCII mask plus a neighbour rule that derived outline, bevel and
// highlight from which neighbours happened to be filled; a neighbour rule
// counts grid steps, so the bevel narrowed on every diagonal and the mask could
// not hold an anti-aliased tone at all. Both the mask and the five hand-written
// RGB15 palette entries are gone. Everything the tile shows now comes out of
// navBackArrowArt.h, which is generated - see that file's header for the
// generator and its parameters. Nothing below decides anything about the
// artwork; it only copies bytes into the banner slot the tile already owns.
//
// The owner approved the quieter track-following idle on 2026-09-19.
// Keep the existing ANIMATE_DSI_ICONS setting authoritative: when disabled,
// frame zero is the same approved still and stale banner state is cleared.
#define NAV_BACK_ARROW_IDLE 1

static void loadParentReturnArt(sNDSBannerSlot &banner, int num) {
	// The still picture. This is what a console with ANIMATE_DSI_ICONS off
	// shows, and it is bitmap 0 of the loop, so the two can never disagree.
	tonccpy(banner.icon, navBackArrowFrames[0], sizeof(banner.icon));
	tonccpy(banner.palette, navBackArrowPalette, sizeof(banner.palette));

	if (!NAV_BACK_ARROW_IDLE || !ms().animateDsiIcons) {
		// Say it rather than inherit it: iconUpdate() picks the still icon or
		// the 8-frame one off this flag, and a stale true from whatever last
		// occupied this slot would send it to a dsi_icon that was just zeroed.
		bnriconisDSi[num] = false;
		clearBannerSequence(num);
		return;
	}

	// The idle loop, fed through the DSi animated-icon path the menu already
	// has: up to 8 bitmaps, 8 palette lines and a 64-step sequence, played by
	// playBannerSequence() from graphics.cpp's per-VBlank pass. No animation
	// code is added or changed anywhere - this only fills the fields that path
	// already reads. Unused bitmap slots repeat bitmap 0 rather than being left
	// blank, so a mis-index can only ever show artwork, never a hole; the
	// stations only translate the mark, so one palette line serves them all.
	for (int f = 0; f < 8; ++f) {
		tonccpy(banner.dsi_icon[f],
			navBackArrowFrames[f < NAV_BACK_ARROW_FRAME_COUNT ? f : 0],
			NAV_BACK_ARROW_FRAME_BYTES);
	}
	for (int p = 0; p < 8; ++p)
		tonccpy(banner.dsi_palette[p], navBackArrowPalette, sizeof(banner.palette));
	tonccpy(banner.dsi_seq, navBackArrowSequence, sizeof(banner.dsi_seq));
	grabBannerSequence(num);
}


#ifdef HOME_GUEST
// The guest can read the library but cannot edit it. Cache only completed
// static banners for this pause. Keep full paths, never a slot or basename.
// Restore into the slot itself so eviction cannot invalidate visible text.
namespace {
struct HomeBanner {
	std::string path;
	u32 size;
	NavRomFacts facts;
	u16 version, icon[256], palette[16];
	char16_t title[128];
};
HomeBanner homeBanners[64];
unsigned nextHomeBanner;
NavRomFacts lastHomeFacts;
int lastHomeSlot = -1;
}
bool homeRestoreBanner(int slot, const std::string &path, u32 size) {
	lastHomeSlot = -1;
	if (slot < 0 || slot >= 40 || !size || path.empty()) return false;
	for (const auto &b : homeBanners) {
		if (b.size != size || b.path != path) continue;
		clearBannerSequence(slot);
		customIcon[slot] = 0;
		bnriconisDSi[slot] = false;
		navApplyRomFacts(slot, b.facts);
		auto &dst = bnriconTile[slot];
		memset(&dst, 0, sizeof(dst));
		dst.version = b.version;
		memcpy(dst.icon, b.icon, sizeof(b.icon));
		memcpy(dst.palette, b.palette, sizeof(b.palette));
		memcpy(dst.titles[0], b.title, sizeof(b.title));
		navSetCachedTitle(slot, (const char16_t *)dst.titles[0]);
		return true;
	}
	return false;
}
void homeRememberBanner(int slot, const std::string &path, u32 size) {
	if (slot != lastHomeSlot || slot < 0 || slot >= 40 || !size || path.empty() ||
	    customIcon[slot] || !isValid[slot] || isCutShort[slot] || !infoFound[slot] || !cachedTitle[slot]) return;
	auto &b = homeBanners[nextHomeBanner++ % 64];
	const auto &src = bnriconTile[slot];
	b.path = path;
	b.size = size;
	b.facts = lastHomeFacts;
	b.version = src.version;
	memcpy(b.icon, src.icon, sizeof(b.icon));
	memcpy(b.palette, src.palette, sizeof(b.palette));
	memcpy(b.title, cachedTitle[slot], sizeof(b.title));
}
#endif

// A 32 x 32 picture beside the folders or games, as a banner's icon. False: too large, or no picture.
static bool pngIcon(const char *path, sNDSBannerSlot &banner) {
	std::vector<unsigned char> image;
	uint imageWidth = 0, imageHeight = 0;
	if (!pngFits(path, 32, 32, 64 * 1024) || lodepng::decode(image, imageWidth, imageHeight, path) || !imageWidth || imageWidth > 32 || imageHeight > 32) return false;
	// if smaller than 32x32, center it
	int xOfs = (32 - imageWidth) / 2;
	int yOfs = (32 - imageHeight) / 2;

	uint colorCount = 1;
	for (uint i = 0; i < image.size()/4; i++) {
		// calculate byte and nibble position of pixel in tiled banner icon
		uint x = xOfs + (i%imageWidth), y = yOfs + (i/imageWidth);
		uint tileX = x/8, tileY = y/8;
		uint offX = x%8, offY = y%8;
		uint pos = tileX*32 + tileY*128 + offX/2 + offY*4;
		bool nibble = offX%2;
		// clear pixel (using transparent palette slot)
		banner.icon[pos] &= nibble? 0x0f : 0xf0;
		// read color
		if (image[i*4+3] == 255) {
			// convert to bgr565
			const u16 green = (image[i*4+1]>>2)<<5;
			u16 color = image[i*4]>>3 | (image[i*4+2]>>3)<<10;
			if (green & BIT(5)) {
				color |= BIT(15);
			}
			for (int g = 6; g <= 10; g++) {
				if (green & BIT(g)) {
					color |= BIT(g-1);
				}
			}
			// find color in palette
			bool found = false;
			for (uint palIdx = 1; palIdx < colorCount; palIdx++) {
				if (banner.palette[palIdx] == color) {
					banner.icon[pos] |= nibble? palIdx<<4 : palIdx;
					found = true;
					break;
				}
			}
			// add color to palette if room available
			if (!found && colorCount < 16) {
				banner.icon[pos] |= nibble? colorCount<<4 : colorCount;
				banner.palette[colorCount++] = color;
			}
		}
	}
	convertIconPalette(&banner);
	return true;
}

// The whole record of the file being read, for the time of getGameInfo() alone.
alignas(32) static sNDSBannerExt bannerRead;
// What the slot keeps of it (sNDSBannerSlot).
static void keepBanner(int num, int language) {
	sNDSBannerSlot &slot = bnriconTile[num];
	slot.version = bannerRead.version;
	memcpy(slot.icon, bannerRead.icon, sizeof(slot.icon));
	memcpy(slot.palette, bannerRead.palette, sizeof(slot.palette));
	memcpy(slot.titles[0], bannerRead.titles[language], sizeof(slot.titles[0]));
	slot.titles[0][sizeof(slot.titles[0]) / sizeof(slot.titles[0][0]) - 1] = 0;   // a title can fill its place to the last letter
	memcpy(slot.dsi_icon, bannerRead.dsi_icon, sizeof(slot.dsi_icon));
	memcpy(slot.dsi_palette, bannerRead.dsi_palette, sizeof(slot.dsi_palette));
	memcpy(slot.dsi_seq, bannerRead.dsi_seq, sizeof(slot.dsi_seq));
}
static int bannerLanguage() {
	return NavGameTitle::language(bannerRead.version, ms().getGameLanguage(), ms().getTitleLanguage(), [](int i) {
		return bannerRead.titles[i][0] == 0 || (bannerRead.titles[i][0] == 0x20 && bannerRead.titles[i][1] == 0);
	});
}

void getGameInfo(bool isDir, const char *name, int num, bool fromArgv, bool iconKnownAbsent) {
	const bool skipIconProbes = iconKnownAbsent;
	// Rig only, 0 by default: stand in for the card latency of the probes and
	// reads below, which an emulator does not have. One page entry on the DSi
	// measured ~16.4 ms mean (the `info entry` span), so NAV_IO_DELAY_US =
	// 16400 reproduces a hardware-like page fill. See RESULT.md. Placed before
	// the resets so the recursive .argv call below pays it once per real entry
	// too, exactly as the card would. A folder whose probes are skipped reads
	// nothing, so it pays nothing.
	if (!skipIconProbes) navIoDelay();
	if (num == -1)
		num = 40;

	// The recursive .argv metadata read keeps the sidecar banner selected by
	// its outer call. Every actual replacement starts with an empty slot.
	if (!fromArgv || customIcon[num] != 2)
		clearBannerSequence(num);
	bnrWirelessIcon[num] = 0;
	toncset(gameTid[num], 0, 4);
	isValid[num] = false;
	isCutShort[num] = false;
	isTwlm[num] = false;
	isUnlaunch[num] = false;
	isDSiWare[num] = false;
	isHomebrew[num] = true;
	isModernHomebrew[num] = true;
	requiresRamDisk[num] = false;
	requiresDonorRom[num] = false;
	if (!fromArgv) {
		bnriconisDSi[num] = false;
		customIcon[num] = 0;
		infoFound[num] = false;
	}
	if (isDir && strcmp(name, "..") == 0) {
		// Parent is a navigation action, never a user category. Put its baked
		// return mark in the existing icon slot and skip filesystem probes for
		// it. This branch returns before every convertIconPalette() call site in
		// this function, which is what keeps the mark's own ramp out of the
		// colour-mode LUT - that has to stay true if this branch is ever moved.
		sNDSBannerSlot &banner = bnriconTile[num];
		toncset(&banner, 0, sizeof(banner));
		if (navLibraryEnabled()) customIcon[num] = 0;   // a plain folder tile (navBackTile), no mark
		else { loadParentReturnArt(banner, num); customIcon[num] = 1; }
		clearTitle(num);
		return;
	}

	if (isDir && NavGames::grouping() != 1 && navLetterIs(name)) {
		auto &banner = bnriconTile[num];
		toncset(&banner, 0, sizeof(banner));
		navLetterPicture(name, banner.icon, banner.palette);
		effectColorModePalette(banner.palette, 16);
		customIcon[num] = 1;
	} else if (ms().showCustomIcons && customIcon[num] < 2 && (!fromArgv || customIcon[num] <= 0)) {
		sNDSBannerSlot &banner = bnriconTile[num];
		bool argvHadPng = customIcon[num] == 1;
		u8 iconCopy[512];
		u16 paletteCopy[16];
		if (argvHadPng) { // custom png icon from argv
			// copy the icon and palette before they get overwritten
			memcpy(iconCopy, banner.icon, sizeof(iconCopy));
			memcpy(paletteCopy, banner.palette, sizeof(paletteCopy));
		}
		toncset(&banner, 0, sizeof(banner));
		bool customIconGood = false;

		// First try banner bin
		snprintf(customIconPath, sizeof(customIconPath), "%s:/_nds/TWiLightMenu/icons/%s.bin", sys().isRunFromSD() ? "sd" : "fat", name);
		const std::string folderIconKey = isDir ? customIconPath : "";
		int cachedKind=0;
		if (isDir && folderIcons.load(folderIconKey.c_str(),cachedKind,banner.icon,banner.palette)) {
			customIcon[num]=cachedKind;
			customIconGood=cachedKind>0;
		} else {
		// skipIconProbes: both access() calls below are known to fail, so they
		// are answered without the card; the branches they select still run.
		if (!skipIconProbes && access(customIconPath, F_OK) == 0) {
			customIcon[num] = 2; // custom icon is a banner bin
			FILE *file = fopen(customIconPath, "rb");
			if (file) {
				toncset(&bannerRead, 0, sizeof(bannerRead));
				size_t read = fread(&bannerRead, 1, sizeof(bannerRead), file);
				fclose(file);
				keepBanner(num, read >= NDS_BANNER_SIZE_ORIGINAL ? bannerLanguage() : 0);

				// restore png icon
				if (argvHadPng) {
					memcpy(banner.icon, iconCopy, sizeof(iconCopy));
					memcpy(banner.palette, paletteCopy, sizeof(paletteCopy));
				}

				if (read >= NDS_BANNER_SIZE_ORIGINAL) {
					customIconGood = true;

					if (!argvHadPng && ms().animateDsiIcons && read == NDS_BANNER_SIZE_DSi) {
						u16 crc16 = swiCRC16(0xFFFF, bannerRead.dsi_icon, 0x1180);
						if (bannerRead.crc[3] == crc16 && sidecarBannerChangesImage(banner.dsi_seq)) {
							grabBannerSequence(num);
						}
					}

					cachedTitle[num] = (char16_t*)&banner.titles[0];
					infoFound[num] = true;
					convertIconPalette(&banner);
				}
			}
		} else if (customIcon[num] == 0) {
			// If no banner bin, try png
			snprintf(customIconPath, sizeof(customIconPath), "%s:/_nds/TWiLightMenu/icons/%s.png", sys().isRunFromSD() ? "sd" : "fat", name);
			customIcon[num] = !skipIconProbes && (access(customIconPath, F_OK) == 0);
			if (customIcon[num]) {
				customIconGood = pngIcon(customIconPath, banner);
			}
		}

			if (customIcon[num] && !customIconGood)
				customIcon[num] = -1; // display as unknown
			if (isDir) folderIcons.save(folderIconKey.c_str(),customIcon[num],banner.icon,banner.palette);
			}
	}

	if (isDir) {
        if (NavGames::grouping() == 1 && customIcon[num] <= 0 && navLetterIs(name)) {
            auto &banner = bnriconTile[num];
            if (navLetterPicture(name, banner.icon, banner.palette)) {
                effectColorModePalette(banner.palette, 16);
                customIcon[num] = 1;
            }
        }
		clearTitle(num);
		if (customIcon[num] != 2)
			clearBannerSequence(num); // banner sequence
	} else if (extension(name, {".argv"})) {
		// the .nds file it starts
		const std::string program = argvProgramOf(name);
		struct stat st;
		if (extension(program, {".nds", ".dsi", ".ids", ".srl", ".app"}) && stat(program.c_str(), &st) == 0 && !S_ISDIR(st.st_mode)) {
			getGameInfo(false, program.c_str(), num, true);
		} else {
			clearTitle(num);
			if (customIcon[num] != 2)
				clearBannerSequence(num);
		}
	} else if (extension(name, {".gbc"})) {
		// this is a gbc file!
		FILE *fp;

		// open file for reading info
		fp = fopen(name, "rb");
		if (!fp) {
			return;
		}

		fseek(fp, 0x13F, SEEK_SET);
		fread(gameTid[num], 1, 4, fp);

		fclose(fp);
	} else if (extension(name, {".agb", ".gba", ".mb"})) {
		// this is a gba file!
		FILE *fp;

		// open file for reading info
		fp = fopen(name, "rb");
		if (!fp) {
			return;
		}

		fseek(fp, 0xAC, SEEK_SET);
		fread(gameTid[num], 1, 4, fp);

		fclose(fp);
	} else if (extension(name, {".nds", ".dsi", ".ids", ".srl", ".app"})) {
		// this is an nds/app file!
		FILE *fp;

		// open file for reading info
		fp = fopen(name, "rb");
		if (!fp) {
			clearTitle(num);
			if (customIcon[num] != 2)
				clearBannerSequence(num); // banner sequence
			return;
		}

		sNDSHeaderExt ndsHeader = {};

		if (!fread(&ndsHeader, sizeof(ndsHeader), 1, fp)) {
			// try again, but using regular header size
			fseek(fp, 0, SEEK_SET);
			if (!fread(&ndsHeader, 0x160, 1, fp)) {
				isCutShort[num] = true;
				if (customIcon[num] == 0) customIcon[num] = -1;
				clearTitle(num);
				if (customIcon[num] != 2)
					clearBannerSequence(num);
				fclose(fp);
				return;
			}
		}

		// Every decision below is made from the header and the four signature
		// words, and from nothing else, so it is shared verbatim with the
		// catalogue path - see navApplyRomFacts() at the end of this file.
		NavRomFacts navFacts;
		memset(&navFacts, 0, sizeof(navFacts));
		tonccpy(navFacts.gameCode, ndsHeader.gameCode, 4);
		tonccpy(navFacts.gameTitle, ndsHeader.gameTitle, 12);
		navFacts.unitCode = ndsHeader.unitCode;
		navFacts.romversion = ndsHeader.romversion;
		navFacts.headerCRC16 = ndsHeader.headerCRC16;
		navFacts.a7mbk6 = ndsHeader.a7mbk6;
		navFacts.arm9destination = ndsHeader.arm9destination;
		navFacts.arm9executeAddress = ndsHeader.arm9executeAddress;
		navFacts.arm9binarySize = ndsHeader.arm9binarySize;
		navFacts.arm7binarySize = ndsHeader.arm7binarySize;
		navFacts.arm7executeAddress = ndsHeader.arm7executeAddress;
		navFacts.arm7destination = ndsHeader.arm7destination;
		navFacts.arm7idestination = ndsHeader.arm7idestination;
		navFacts.accessControl = ndsHeader.accessControl;
		navFacts.dsi_flags = ndsHeader.dsi_flags;

		fseek(fp, ndsHeader.arm9romOffset + ((strncmp(navFacts.gameCode, "BIG", 3) == 0) ? 0x02000800 : ndsHeader.arm9executeAddress) - ndsHeader.arm9destination, SEEK_SET);
		// "Battle/Combat of Giants: Mutant Insects" (TID: BIG) has code that is run before the actual SDK boot code
		fread(arm9StartSig, sizeof(u32), 4, fp);
		tonccpy(navFacts.sig, arm9StartSig, sizeof(navFacts.sig));
		navApplyRomFacts(num, navFacts);
		{
			// A copy that was interrupted. Without its two programs the game cannot
			// start at all; with them but not all its data it is said, not refused:
			// the header's word on that is not proof that it will not run.
			struct stat st;
			const u64 size = fstat(fileno(fp), &st) == 0 ? (u64)st.st_size : ~0ull;
			const u64 programs = std::max((u64)ndsHeader.arm9romOffset + ndsHeader.arm9binarySize, (u64)ndsHeader.arm7romOffset + ndsHeader.arm7binarySize);
			if (programs > size) {
				isValid[num] = false;
				bnrWirelessIcon[num] = 0;   // out of a header that is rubbish
			}
			isCutShort[num] = programs > size || (!isHomebrew[num] && ndsHeader.romSize > size) || !isValid[num];   // no program at all: a download that never filled its file
		}

		if (customIcon[num] == 2) { // custom banner bin
			// we're done early, close the file
			fclose(fp);
			return;
		}

		sNDSBannerExt &ndsBanner = bannerRead;
		sNDSBannerSlot &slot = bnriconTile[num];

		u8 iconCopy[512];
		u16 paletteCopy[16];
		if (customIcon[num] == 1) { // custom png icon
			// copy the icon and palette before they get overwritten
			memcpy(iconCopy, slot.icon, sizeof(iconCopy));
			memcpy(paletteCopy, slot.palette, sizeof(paletteCopy));
		}

		if (ndsHeader.bannerOffset == 0) {
			fclose(fp);

			// If no custom icon, display as unknown
			if (customIcon[num] == 0)
				customIcon[num] = -1;

			return;
		}
		toncset(&ndsBanner, 0, sizeof(ndsBanner));
		// A place that is none leaves the file where it was, and the next bytes would be read for a picture.
		if (fseek(fp, ndsHeader.bannerOffset, SEEK_SET) != 0 || !fread(&ndsBanner, sizeof(ndsBanner), 1, fp)) {
			// try again, but using regular banner size
			if (fseek(fp, ndsHeader.bannerOffset, SEEK_SET) != 0 || !fread(&ndsBanner, NDS_BANNER_SIZE_ORIGINAL, 1, fp)) {
				fclose(fp);

				// If no custom icon, display as unknown
				if (customIcon[num] == 0)
					customIcon[num] = -1;

				return;
			}
		}

		// close file!
		fclose(fp);

		if (ndsHeader.dsi_tid2 == 0x00030017) { // the console's own menu: its banner is the system kit's sample
			tonccpy(ndsBanner.icon, dsiMenuTiles, sizeof(dsiMenuTiles));
			tonccpy(ndsBanner.palette, dsiMenuPalette, sizeof(dsiMenuPalette));
			ndsBanner.version = NDS_BANNER_VER_ORIGINAL;
			for (auto &title : ndsBanner.titles) tonccpy(title, u"Nintendo DSi Menu", sizeof(u"Nintendo DSi Menu"));
		}

		const int currentLang = bannerLanguage();
		keepBanner(num, currentLang);
		cachedTitle[num] = (char16_t*)&slot.titles[0];

		infoFound[num] = true;

		// restore png icon
		if (customIcon[num] == 1) {
			memcpy(slot.icon, iconCopy, sizeof(iconCopy));
			memcpy(slot.palette, paletteCopy, sizeof(paletteCopy));
			return;
		}

		if (ndsHeader.dsi_flags & BIT(2)) {
			{
				std::string filename = name;

				extern int getSaveNo (std::string filename);
				getSaveNo(filename);

				extern void RemoveTrailingSlashes(std::string &path);
				std::string romFolderNoSlash = ms().romfolder[ms().secondaryDevice];
				RemoveTrailingSlashes(romFolderNoSlash);

				std::string typeToReplace = filename.substr(filename.rfind('.'));

				std::string bnrPath = romFolderNoSlash + "/saves/" + filename;
				if (ms().saveLocation == TWLSettings::ETWLMFolder) {
					std::string twlmSavesFolder = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/saves" : "fat:/_nds/TWiLightMenu/saves";
					bnrPath = twlmSavesFolder + "/" + nameInSavesFolder(romFolderNoSlash, filename);
				} else if (ms().saveLocation == TWLSettings::EGamesFolder) {
					bnrPath = romFolderNoSlash + "/" + filename;
				}
				extern std::string getBnrExtension(void);
				bnrPath = replaceAll(bnrPath, typeToReplace, getBnrExtension());

				logPrint("Banner save path: %s\n", bnrPath.c_str());
				fp = fopen(bnrPath.c_str(), "rb");
			}

			if (fp) {
				logPrint("Banner save found!\n");

				u16 ver = 0;
				u16 crc16 = 0;
				fread(&ver, sizeof(u16), 1, fp);
				fseek(fp, 8, SEEK_SET);
				fread(&crc16, sizeof(u16), 1, fp);
				if (ver == NDS_BANNER_VER_DSi && crc16 != 0) {
					logPrint("Banner save is valid.\n");

					ndsBanner.crc[3] = crc16;

					fseek(fp, 0x20, SEEK_SET);
					fread(ndsBanner.dsi_icon, 1, 0x1180, fp);

					tonccpy(ndsBanner.icon, ndsBanner.dsi_icon, 512);
					tonccpy(ndsBanner.palette, ndsBanner.dsi_palette, 16*sizeof(u16));
					keepBanner(num, currentLang);
				} else {
					logPrint("Banner save is invalid.\n");
				}
				fclose(fp);
			} else {
				logPrint("Banner save not found!\n");
			}
		}

		// banner sequence
		if (ms().animateDsiIcons && ndsBanner.version == NDS_BANNER_VER_DSi) {
			const u16 crc16 = swiCRC16(0xFFFF, ndsBanner.dsi_icon, 0x1180);
			convertIconPalette(&slot);
			if (ndsBanner.crc[3] == crc16) { // Check if CRC16 is valid
				grabBannerSequence(num);
			} else {
				clearBannerSequence(num);
			}
		} else {
			clearBannerSequence(num);
			convertIconPalette(&slot);
#ifdef HOME_GUEST
			if (!fromArgv && !(navFacts.dsi_flags & BIT(2)) && ndsBanner.version != NDS_BANNER_VER_DSi) {
				lastHomeFacts = navFacts;
				lastHomeSlot = num;
			}
#endif
		}
	}
}

void iconPlaceholder(bool isDir, int num) {
	ICON_OWNER_SCOPE(num);
	const int spriteIdx = num == -1 ? 6 : num % 6;
	if (isDir) clearIcon(spriteIdx); else loadUnkIcon(spriteIdx);
}

// The theme's icon for a file that is not a DS ROM (bnrRomType, navListing.h
// rowIconType()): the row's own icons, also lent to a folder tile whose picture
// is such a file. Returns false for a type it has no icon for.
static bool loadSystemIcon(int romType, int sprite) {
	if (romType == 10) {
		tex().loadIconA26Texture();
		loadA26Icon(sprite);
	} else if (romType == 21) {
		tex().loadIconMSXTexture();
		loadMSXIcon(sprite);
	} else if (romType == 13) {
		tex().loadIconCOLTexture();
		loadCOLIcon(sprite);
	} else if (romType == 14) {
		tex().loadIconM5Texture();
		loadM5Icon(sprite);
	} else if (romType == 12) {
		tex().loadIconINTTexture();
		loadINTIcon(sprite);
	} else if (romType == 9) {
		tex().loadIconPLGTexture();
		loadPLGIcon(sprite);
	} else if (romType == 19) {
		tex().loadIconVIDTexture();
		loadVIDIcon(sprite);
	} else if (romType == 20) {
		tex().loadIconIMGTexture();
		loadIMGIcon(sprite);
	} else if (romType == 1) {
		tex().loadIconGBATexture();
		loadGBAIcon(sprite);
	} else if (romType == 2) {
		tex().loadIconGBTexture();
		loadGBIcon(sprite);
	} else if (romType == 3) {
		tex().loadIconGBTexture();
		loadGBCIcon(sprite);
	} else if (romType == 4) {
		tex().loadIconNESTexture();
		loadNESIcon(sprite);
	} else if (romType == 15) {
		tex().loadIconSGTexture();
		loadSGIcon(sprite);
	} else if (romType == 5) {
		tex().loadIconSMSTexture();
		loadSMSIcon(sprite);
	} else if (romType == 6) {
		tex().loadIconGGTexture();
		loadGGIcon(sprite);
	} else if (romType == 7) {
		tex().loadIconMDTexture();
		loadMDIcon(sprite);
	} else if (romType == 8) {
		tex().loadIconSNESTexture();
		loadSNESIcon(sprite);
	} else if (romType == 11) {
		tex().loadIconPCETexture();
		loadPCEIcon(sprite);
	} else if (romType == 16) {
		tex().loadIconWSTexture();
		loadWSIcon(sprite);
	} else if (romType == 17) {
		tex().loadIconNGPTexture();
		loadNGPIcon(sprite);
	} else if (romType == 18) {
		tex().loadIconCPCTexture();
		loadCPCIcon(sprite);
	} else if (romType == 22) {
		tex().loadIconMINITexture();
		loadMINIcon(sprite);
	} else if (romType == 23) {
		tex().loadIconHBTexture();
		loadHBIcon(sprite);
	} else {
		return false;
	}
	return true;
}

// The same icon as a banner has one: 16 colours and 4 x 4 tiles.
static bool iconAsBanner(int romType, u16 *palette, u8 *tiles) {
	u8 rows[512] = {};
	iconAside = {palette, rows};
	bool known = true;
	if (romType < 0) loadUnkIcon(0); else known = loadSystemIcon(romType, 0);
	iconAside = {};
	for (int i = 0; i < 512; ++i) tiles[(i >> 7) * 128 + (i >> 2 & 3) * 32 + (i >> 4 & 7) * 4 + (i & 3)] = rows[i];
	return known;
}
bool systemIcon(int romType, u16 *palette, u8 *tiles) { return iconAsBanner(romType, palette, tiles); }
bool unknownIcon(u16 *palette, u8 *tiles) { return tex().iconUnknownTexture() && iconAsBanner(-1, palette, tiles); }

bool iconMissing(int slot) {
	if (slot < 0 || slot > 40 || bnrRomType[slot] != 0 || customIcon[slot] > 0 || bnriconisDSi[slot]) return false;
	if (customIcon[slot] < 0) return true;
	const sNDSBannerSlot &of = bnriconTile[slot];
	int first = 0;   // a picture of one colour, or none, is a blank tile
	for (const u8 two : of.icon) for (const int c : {two & 15, two >> 4}) if (c) {
		if (!first) first = c;
		else if (of.palette[c] != of.palette[first]) return false;
	}
	return true;
}

void iconUpdate(bool isDir, const char *name, int num) {
	ICON_OWNER_SCOPE(num);
	logPrint("iconUpdate: ");

	int spriteIdx = num == -1 ? 6 : num % 6;
	if (num == -1)
		num = 40;

	const bool isNds = (bnrRomType[num] == 0);

	if (customIcon[num] > 0 || (customIcon[num] && !isDir && isNds)) {
		sNDSBannerSlot &ndsBanner = bnriconTile[num];
		if (customIcon[num] == -1) {
			logPrint(isDir ? "Custom icon invalid!" : "Banner not found or custom icon invalid!");
			loadUnkIcon(spriteIdx);
		} else if (bnriconisDSi[num]) {
			logPrint("Custom icon found!");
			loadIcon(ndsBanner.dsi_icon[0], ndsBanner.dsi_palette[bnriconPalLine[num]], spriteIdx, true);
			bnriconPalLoaded[num] = bnriconPalLine[num];
		} else {
			logPrint("Custom icon found!");
			loadIcon(ndsBanner.icon, ndsBanner.palette, spriteIdx, false);
		}
	} else if (isDir) {
		// A folder with no picture of its own shows its first game's icon, if
		// this folder's contents are already established (answered from the
		// session cache at page fill, or read in idle slices since). The bytes
		// are in the slot's own banner, put there by navFolderTileFill() or by
		// navFolderTilePreviewService(), so this is the same upload a folder's
		// own custom picture already makes - same bank, same deferred window.
		if (NavFolderPreview::hasIcon(num) && NavFolderPreview::systemIcon(num)) {
			// the picture is a game the row draws with the theme's own icon
			logPrint("Folder preview (system icon)!");
			if (!loadSystemIcon(NavFolderPreview::systemIcon(num), spriteIdx)) clearIcon(spriteIdx);
		} else if (NavFolderPreview::hasIcon(num)) {
			logPrint("Folder preview!");
			sNDSBannerSlot &ndsBanner = bnriconTile[num];
			loadIcon(ndsBanner.icon, ndsBanner.palette, spriteIdx, false);
		} else {
			logPrint("Folder found!");
			clearIcon(spriteIdx);
		}
	} else if (extension(name, {".argv"})) {
		// the .nds file it starts
		const std::string program = argvProgramOf(name);
		struct stat st;
		if (extension(program, {".nds", ".dsi", ".ids", ".srl", ".app"}) && stat(program.c_str(), &st) == 0 && !S_ISDIR(st.st_mode)) {
			iconUpdate(false, program.c_str(), spriteIdx);
		} else {
			logPrint("Icon not found!");
			clearIcon(spriteIdx);
		}
	} else if (isNds) {
		// this is an nds/app file!
		logPrint("NDS icon found!");
		sNDSBannerSlot &ndsBanner = bnriconTile[num];
		if (bnriconisDSi[num]) {
			loadIcon(ndsBanner.dsi_icon[0], ndsBanner.dsi_palette[bnriconPalLine[num]], spriteIdx, true);
			bnriconPalLoaded[num] = bnriconPalLine[num];
		} else if (iconMissing(num)) {
			loadUnkIcon(spriteIdx);
		} else {
			loadIcon(ndsBanner.icon, ndsBanner.palette, spriteIdx, false);
		}
	} else if (!loadSystemIcon(bnrRomType[num], spriteIdx)) {
		loadUnkIcon(spriteIdx);
	}
	logPrint("\n");
}

static int titleSlot = -1;   // the tile whose title is being written, for its place in the line over it
static std::u16string titleHint;   // said in the title's small line instead of the maker, by titleUpdate() below
#if !defined(HOME_GUEST) || HOME_WRITES   // where X lifts
extern volatile u32 vblankCount;
static NavLiftHint liftHint;
// X lifts here, and nobody has used it yet: the registry's word, as on the bar.
static bool liftUnknown() {
#if QUICK_SWAP && !defined(HOME_GUEST)
    extern bool navTileWaits(int);
    if (navTileWaits(-1)) return false;
#endif
	if (ms().liftKnown || ms().theme != TWLSettings::EThemeDSi || ms().macroMode) return false;
	unsigned rows = 0;
	const NavArb::Row *table = navArbiterTable(rows);
	return NavFooter::rowAction(NavArb::KX, navArbiterContext(), navArbiterConditionBits(), table, rows) == NavArb::ActLift;
}
bool navLiftHintDue(bool lifts) { return lifts && liftHint.due(vblankCount, liftUnknown()); }
#endif
#ifndef HOME_GUEST
static NavStartNote startNote;
bool navStartNoteShows() { return ms().theme == TWLSettings::EThemeDSi && !ms().macroMode && ms().filenameDisplay != 1; }
void navStartNoteFor(std::string_view path) { startNote.starts(path); }
void navStartFailed(NavStartWhy why) { startNote.failed(why); }
bool navStartNoteKeep() {
	ms().startNote = startNote.written();
	return !ms().startNote.empty() && ms().saveSettings();
}
void navStartNoteBack() {
	if (ms().startNote.empty()) return;
	startNote.read(ms().startNote);
	ms().startNote.clear();
	extern void navDeferPreferencesSave();
	navDeferPreferencesSave();
}
// What the title box says instead of the game's name, and under it, small, why or what to do. Nothing where one would just press A again.
static bool startNoteWords(NavStartWhy why, const std::string *&head, const std::string *&line) {
	static const std::string none;
	switch (why) {
		case NavStartWhy::Full: head = &STR_NOTE_FULL; line = &STR_NOTE_FULL_WHY; return true;
		case NavStartWhy::SaveUnread: head = &STR_NOTE_UNREAD; line = &none; return true;
		case NavStartWhy::SaveUnmade: head = &STR_NOTE_UNMADE; line = &STR_NOTE_UNMADE_WHY; return true;
		case NavStartWhy::CardCheck: head = &STR_NOTE_CHECK; line = &STR_NOTE_CHECK_WHY; return true;
		case NavStartWhy::Gone: head = &STR_NOTE_GONE; line = &STR_NOTE_GONE_WHY; return true;
		case NavStartWhy::PartMissing: head = &STR_NOTE_PART; line = &STR_NOTE_PART_WHY; return true;
		case NavStartWhy::Cheats: head = &STR_SAY_CHEATS; line = &STR_SAY_CHEATS_WHY; return true;
		case NavStartWhy::Failed: head = &STR_NOTE_FAILED; line = &none; return true;
		default: return false;
	}
}
#endif
#ifdef WIDE_TILES
NavRowTitle navRowTitle, navRowTitleAhead;
#endif
void writeBannerText(std::string_view name, std::string_view text) { writeBannerText(FontGraphic::utf8to16(name), FontGraphic::utf8to16(text)); }
void writeBannerText(std::string_view name, std::u16string text) { writeBannerText(FontGraphic::utf8to16(name), text); }
int navFolderLabelTop() { return std::max(4, tc().titleboxTextY() - 22); }

// `maker`: the text is a game's banner, or laid out as one, so its last line is
// the maker's and stands apart, smaller, under the title.
void writeBannerText(std::u16string name, std::u16string text, bool maker) {
    const bool folderHint = text == name + u" ›";
	if (ms().filenameDisplay == 2) {
		text = name;
	}
	const bool nameAndTextMatch = (name == text);

	std::u16string credit;
	if (maker && ms().theme == TWLSettings::EThemeDSi && !ms().macroMode && ms().filenameDisplay == 0)
		credit = NavGameTitle::takeMaker(text);

	// Split to lines since DS game titles have manual line breaks
	std::vector<std::u16string> lines;
	size_t newline = text.find('\n');
	while (newline != text.npos) {
		lines.push_back(text.substr(0, newline));
		text = text.substr(newline + 1);
		newline = text.find('\n');
	}
	lines.push_back(text.data());
	
	// Insert line breaks if lines are too long
	for (uint i = 0; i < lines.size(); i++) {
		int width = tc().titleboxTextLarge() ? calcLargeFontWidth(lines[i]) : calcSmallFontWidth(lines[i]);
		if (width > tc().titleboxTextW() && lines[i].length() > 1) {   // one letter is as short as it gets
			int mid = lines[i].length() / 2;
			bool foundSpace = false;
			for (uint j = 0; j < lines[i].length() / 2; j++) {
				if (lines[i][mid + j] == ' ') {
					lines.insert(lines.begin() + i, lines[i].substr(0, mid + j));
					lines[i + 1] = lines[i + 1].substr(mid + j + 1);
					i--;
					foundSpace = true;
					break;
				} else if (lines[i][mid - j] == ' ') {
					lines.insert(lines.begin() + i, lines[i].substr(0, mid - j));
					lines[i + 1] = lines[i + 1].substr(mid - j + 1);
					i--;
					foundSpace = true;
					break;
				}
			}
			if (!foundSpace) {
				lines.insert(lines.begin() + i, lines[i].substr(0, mid));
				lines[i + 1] = lines[i + 1].substr(mid);
				i--;
			}
		}
	}

	// Reserve a separate row INSIDE the title panel for folder context.
	// Nothing is drawn in the tight gap between START and the bottom strip.
	if (ms().theme == TWLSettings::EThemeDSi && !ms().macroMode && ms().filenameDisplay != 1) {
		const int breadcrumbY = navFolderLabelTop();
		navDrawFolderLabel(breadcrumbY, tc().titleboxTextW(), titleSlot);

        const int width = std::min(224, tc().titleboxTextW());
        // Banner line breaks were authored for a different layout. Reflow the
        // title after separating its publisher, then fit the whole block.
        std::u16string remaining;
        for (const auto &line : lines) { if (!remaining.empty()) remaining += u' '; remaining += line; }
        lines.clear();
        const int contentTop = breadcrumbY + compactFontHeight() + 4;
        const int contentBottom = std::min(tc().titleboxRenderY() - 11, tc().titleboxTextY() + 40);
        const int creditGap = credit.empty() ? 0 : 2;
        const bool creditSmall = !credit.empty() && !compactFontCovers(credit);   // a maker in kanji, say
        const int creditHeight = credit.empty() ? 0 : creditSmall ? smallFontHeight() : compactFontHeight();
        const bool large = tc().titleboxTextLarge();
        const int lineHeight = large ? largeFontHeight() : smallFontHeight();
        const int maxLines = std::max(1, std::min(2, (contentBottom - contentTop - creditHeight - creditGap) / lineHeight));
        auto measure = [large](std::u16string_view line) { return large ? calcLargeFontWidth(line) : calcSmallFontWidth(line); };
        while (!remaining.empty() && (int)lines.size() < maxLines) {
            size_t end = 0, space = 0;
            while (end < remaining.size() && measure(remaining.substr(0,end+1)) <= width) {
                if (remaining[end] == u' ') space = end;
                ++end;
            }
            if (end < remaining.size() && space) end = space;
            if (!end) end = 1;
            auto line = remaining.substr(0,end); remaining.erase(0,end);
            while (!remaining.empty() && remaining.front() == u' ') remaining.erase(0,1);
            if ((int)lines.size() + 1 == maxLines && !remaining.empty()) {
                while (!line.empty() && measure(line + u"…") > width) line.pop_back();
                line += u"…";
            }
            lines.push_back(line);
        }
        const int titleHeight = (int)lines.size() * lineHeight;
        const int blockHeight = titleHeight + creditGap + creditHeight;
        const int y = contentTop + std::max(0, (contentBottom - contentTop - blockHeight) / 2);
#ifdef WIDE_TILES
        NavRowTitle &stands = FontGraphic::ahead() ? navRowTitleAhead : navRowTitle;      // a neighbour's title is written beforehand, and nobody is shown it
        stands.lines = std::min<int>(2, lines.size()); for (int i = 0; i < 2; ++i) stands.text[i] = i < stands.lines ? lines[i] : std::u16string();
        stands.top = y; stands.high = lineHeight; stands.large = large; stands.maker.clear(); stands.makerTop = stands.makerHigh = 0;
#endif
        for (size_t i = 0; i < lines.size(); ++i) {
            if (folderHint && !lines[i].empty() && lines[i].back() == u'›') {
                // This heading uses the theme face, not the compact breadcrumb
                // face. Its chevron ink sits below the letters' optical centre.
                const auto label = lines[i].substr(0, lines[i].size() - 1);
                const int x = 128 - measure(lines[i]) / 2;
                const int labelY = y + i * lineHeight;
                if (large) {
                    printLarge(false,x,labelY,label,Alignment::left,FontPalette::titlebox);
                    printLarge(false,x+measure(label),labelY-2,u"›",Alignment::left,FontPalette::titlebox);
                } else {
                    printSmall(false,x,labelY,label,Alignment::left,FontPalette::titlebox);
                    printSmall(false,x+measure(label),labelY-1,u"›",Alignment::left,FontPalette::titlebox);
                }
            } else if (large) printLarge(false,0,y + i * lineHeight,lines[i],Alignment::center,FontPalette::titlebox);
            else printSmall(false,0,y + i * lineHeight,lines[i],Alignment::center,FontPalette::titlebox);
        }
        if (!titleHint.empty()) {
            // The title stays where it is, with a maker under it or without one.
            const bool small = !compactFontCovers(titleHint);
            const int height = small ? smallFontHeight() : compactFontHeight();
            const int lineY = std::min(y + titleHeight + 2, tc().titleboxRenderY() - 11 - height);
            auto hintWidth = [small](std::u16string_view line) { return small ? calcSmallFontWidth(line) : calcCompactFontWidth(line); };
            if (hintWidth(titleHint) > width) { while (!titleHint.empty() && hintWidth(titleHint + u"…") > width) titleHint.pop_back(); titleHint += u"…"; }
#ifdef WIDE_TILES
            stands.maker = titleHint; stands.makerTop = lineY; stands.makerHigh = height;
#endif
            if (small) printSmall(false,0,lineY,titleHint,Alignment::center,FontPalette::titlebox);
            else printCompact(false,0,lineY,titleHint,Alignment::center,FontPalette::titlebox);
        } else if (!credit.empty()) {
            auto creditWidth = [creditSmall](std::u16string_view line) { return creditSmall ? calcSmallFontWidth(line) : calcCompactFontWidth(line); };
            if (creditWidth(credit) > width) {
                while (!credit.empty() && creditWidth(credit + u"…") > width) credit.pop_back();
                credit += u"…";
            }
#ifdef WIDE_TILES
            stands.maker = credit; stands.makerTop = y + titleHeight + creditGap; stands.makerHigh = creditHeight;
#endif
            if (creditSmall) printSmall(false,0,y + titleHeight + creditGap,credit,Alignment::center,FontPalette::titlebox);
            else printCompact(false,0,y + titleHeight + creditGap,credit,Alignment::center,FontPalette::titlebox);
        }
		return;
	}

	// Trim to the max lines if too big
	if ((int)lines.size() > tc().titleboxMaxLines())
		lines.resize(tc().titleboxMaxLines());

	// Re-combine to a single string
	std::u16string out;
	for (auto line : lines) {
		out += line + u'\n';
	}
	if (tc().titleboxTextLarge() && !ms().macroMode && ((ms().filenameDisplay == 0) || nameAndTextMatch)) {
		printLarge(false, 0, tc().titleboxTextY() - (((lines.size() - 1) * largeFontHeight()) / 2), out, Alignment::center, FontPalette::titlebox);
	} else if (tc().titleboxTextLarge() && (ms().filenameDisplay == 1) && !ms().macroMode && !nameAndTextMatch) {
		printSmall(false, 8, tc().titleboxTextY() - (smallFontHeight() * 1.5), name, Alignment::left, FontPalette::titlebox);
		printSmall(false, 0, (tc().titleboxTextY() + (smallFontHeight() / 1.5)) - (((lines.size() - 1) * smallFontHeight()) / 2), out, Alignment::center, FontPalette::titlebox);
	} else {
		printSmall(false, 0, tc().titleboxTextY() - (((lines.size() - 1) * smallFontHeight()) / 2), out, Alignment::center, FontPalette::titlebox);
	}
}

static inline void writeDialogTitle(std::u16string text) {
	int lines = 0;
	for (auto c : text) {
		if (c == '\n') {
			lines++;
		}
	}

	printLarge(false, ms().rtl() ? 256 - 70 : 70, 31 - (lines * largeFontHeight() / 2), text, ms().rtl() ? Alignment::right : Alignment::left, FontPalette::dialog);
}
static inline void writeDialogTitleFolder(std::u16string text) {
	int lines = 0;
	for (auto c : text) {
		if (c == '\n') {
			lines++;
		}
	}

	printLarge(false, 0, tc().titleboxTextY() - (lines * largeFontHeight() / 2), text, Alignment::center, FontPalette::dialog);
}

static inline std::u16string splitLongDialogTitle(std::string_view text) {
	std::vector<std::u16string> lines;
	lines.push_back(FontGraphic::utf8to16(text));

	for (uint i = 0; i < lines.size(); i++) {
		int width = calcLargeFontWidth(lines[i]);
		if (width > 256 - 78 && lines[i].length() > 1) {
			int mid = lines[i].length() / 2;
			bool foundSpace = false;
			for (uint j = 0; j < lines[i].length() / 2; j++) {
				if (lines[i][mid + j] == ' ') {
					lines.insert(lines.begin() + i, lines[i].substr(0, mid + j));
					lines[i + 1] = lines[i + 1].substr(mid + j + 1);
					i--;
					foundSpace = true;
					break;
				} else if (lines[i][mid - j] == ' ') {
					lines.insert(lines.begin() + i, lines[i].substr(0, mid - j));
					lines[i + 1] = lines[i + 1].substr(mid - j + 1);
					i--;
					foundSpace = true;
					break;
				}
			}
			if (!foundSpace) {
				lines.insert(lines.begin() + i, lines[i].substr(0, mid));
				lines[i + 1] = lines[i + 1].substr(mid);
				i--;
			}
		}
	}

	std::u16string out;
	for (auto line : lines) {
		out += line + u'\n';
	}
	out.erase(out.end()-1);
	return out;
}

const std::string *titleOfPage;
void titlePageRow() { if (!titleOfPage) return; clearText(false); titleUpdate(false, *titleOfPage, CURPOS, true); updateText(false); }

void titleUpdate(bool isDir, std::string_view name, int num, bool ofRow) {
	titleSlot = num;
	struct Done { ~Done() { titleSlot = -1; titleHint.clear(); } } done;
	const bool theme_showdialogbox = !ofRow && (showdialogbox || (ms().theme == TWLSettings::EThemeSaturn && currentBg == 1) || (ms().theme == TWLSettings::EThemeHBL && dbox_showIcon));
#ifndef HOME_GUEST
	if (const std::string *head, *line; !isDir && !theme_showdialogbox && startNote.any() && navStartNoteShows() && startNoteWords(startNote.of(navSlotPath(num)), head, line)) {
		if (num == CURPOS) liftHint.title(name, vblankCount, false, false);
		titleHint = FontGraphic::utf8to16(*line);
		writeBannerText(FontGraphic::utf8to16(*head), FontGraphic::utf8to16(*head));
		return;
	}
#endif
#if !defined(HOME_GUEST) || HOME_WRITES
	// Not where the small line says something of its own: a cut file, a file name that tells two alike apart, the way back.
	if (num == CURPOS && !theme_showdialogbox && liftHint.title(name, vblankCount, !(isDir ? name == ".." : isCutShort[num] || titleTwice(num)), liftUnknown()))
		titleHint = FontGraphic::utf8to16(STR_HINT_LIFT);
#endif
	if (isDir) {
		if (theme_showdialogbox) {
			writeDialogTitleFolder(splitLongDialogTitle(name == ".." ? navParentFolderLabel() : NavGames::shownInRow(std::string(name))));
		} else {
			const std::string label = name == ".." ? navParentFolderLabel() : NavGames::shownInRow(std::string(name));
			if (name == ".." && navLibraryEnabled()) {
				// A new card opens in roms/nds: there it says how games get onto it.
				std::string at = ms().romfolder[ms().secondaryDevice];
				while (!at.empty() && at.back() == '/') at.pop_back();
				const size_t colon = at.find(':');
				const std::u16string back = u"Back to " + FontGraphic::utf8to16(label);
				if (!navOnlyBackHere()) writeBannerText(back, back);
				else if (colon != at.npos && !strcasecmp(at.c_str() + colon, ":/roms/nds")) writeBannerText(u"No games yet", u"No games yet", true);
				else writeBannerText(u"This folder is empty", u"Nothing in here yet\n" + back, true);
			}
			else writeBannerText(label, FontGraphic::utf8to16(label));
		}
	} else {
		// A banner without a word in it is no title: the file's name stands in,
		// as it does for a file with no banner.
		const bool titled = infoFound[num] && !NavGameTitle::body(cachedTitle[num]).empty();
		const std::string_view stem = name.substr(0, name.rfind('.'));
		if (theme_showdialogbox) {
			titled ? writeDialogTitle(cachedTitle[num]) : writeDialogTitle(splitLongDialogTitle(stem));
		} else if (isCutShort[num] && ms().filenameDisplay == 0) {
			writeBannerText(FontGraphic::utf8to16(stem), FontGraphic::utf8to16((titled ? NavGameTitle::body(cachedTitle[num]) : std::string(stem)) + "\nIncomplete file. Copy it again."), true);
		} else if (titled && ms().filenameDisplay == 0 && titleTwice(num)) {
			writeBannerText(FontGraphic::utf8to16(name), FontGraphic::utf8to16(NavGameTitle::body(cachedTitle[num]) + "\n" + std::string(stem)), true);
		} else if (titled) {
			writeBannerText(FontGraphic::utf8to16(name), cachedTitle[num], true);
		} else {
			writeBannerText(ms().filenameDisplay == 0 ? stem : name, ms().filenameDisplay == 0 ? stem : name);
		}
	}
}

// ---------------------------------------------------------------------------
// Every flag getGameInfo() derives from the ROM header and the four ARM9
// signature words, and nothing else.
//
// This is the body that used to sit inline in getGameInfo(), moved out verbatim
// so the catalogue path can run THE SAME CODE over facts that were read offline
// instead of off the card. That matters more than it looks: requiresDonorRom
// and requiresRamDisk depend on the console's runtime state (isDSiMode(),
// *(u32*)0x02FFE1A0, REG_MBK9, sys().arm7SCFGLocked(), ms().secondaryDevice,
// bs().b4dsMode, sys().dsDebugRam()), so they can never be baked into a file -
// only their inputs can. One implementation means there is nothing to drift.
//
// Slot 40 is the raised tile's, and the room a tile is read ahead in: every table has it.
// ---------------------------------------------------------------------------
void navApplyRomFacts(int num, const NavRomFacts &f) {
	if (num < 0 || num > 40) return;

	isCutShort[num] = false;   // getGameInfo() says otherwise once it knows the file's size
	isDSiWare[num] = false;
	isHomebrew[num] = true;
	isModernHomebrew[num] = true;
	requiresRamDisk[num] = false;
	requiresDonorRom[num] = 0;
	bnrWirelessIcon[num] = 0;

	tonccpy(gameTid[num], f.gameCode, 4);
	gameTid[num][4] = 0;
	isValid[num] = (f.arm9destination >= 0x02000000 && f.arm9destination < 0x03000000 && f.arm9executeAddress >= 0x02000000 && f.arm9executeAddress < 0x03000000);
	isTwlm[num] = (strcmp(gameTid[num], "SRLA") == 0);
	isUnlaunch[num] = (memcmp(f.gameTitle, "UNLAUNCH.DSI", 12) == 0);
	romVersion[num] = f.romversion;
	unitCode[num] = f.unitCode;
	headerCRC[num] = f.headerCRC16;
	a7mbk6[num] = f.a7mbk6;

	if ((f.sig[0] == 0xE3A0C301 || (f.sig[0] >= 0xEA000000 && f.sig[0] < 0xEC000000 /* If title contains cracktro or extra splash */))
	  && f.sig[1] == 0xE58CC208) {
		// Title seems to be developed with Nintendo SDK, verify
		if ((f.sig[2] >= 0xEB000000 && f.sig[2] < 0xEC000000) // SDK 2 & TWL SDK 5
		 && (f.sig[3] >= 0xE3A00000 && f.sig[3] < 0xE3A01000)) {
			isHomebrew[num] = false;
			isModernHomebrew[num] = false;
		} else
		if (f.sig[2] == 0xE1DC00B6 // SDK 3-5
		 && f.sig[3] == 0xE3500000) {
			isHomebrew[num] = false;
			isModernHomebrew[num] = false;
		} else
		if (f.sig[2] == 0xEAFFFFFF // SDK 4 (HM DS Cute)
		 && f.sig[3] == 0xE1DC00B6) {
			isHomebrew[num] = false;
			isModernHomebrew[num] = false;
		}
	} else if (strncmp(f.gameCode, "HNA", 3) == 0) {
		// Modcrypted
		isHomebrew[num] = false;
		isModernHomebrew[num] = false;
	}

	if (isHomebrew[num]) {
		if (f.sig[0] == 0xE3A00301
		 && f.sig[1] == 0xE5800208
		 && f.sig[2] == 0xE3A00013
		 && f.sig[3] == 0xE129F000) {
			// isModernHomebrew[num] = true; // Homebrew is recent (supports reading from SD without a DLDI driver)
			if (f.arm7executeAddress >= 0x037F0000 && f.arm7destination >= 0x037F0000) {
				if ((f.arm9binarySize == 0xC9F68 && f.arm7binarySize == 0x12814)	// Colors! v1.1
				|| (f.arm9binarySize == 0x1B0864 && f.arm7binarySize == 0xDB50)	// Mario Paint Composer DS v2 (Bullet Bill)
				|| (f.arm9binarySize == 0xE78FC && f.arm7binarySize == 0xF068)		// SnowBros v2.2
				|| (f.arm9binarySize == 0xD45C0 && f.arm7binarySize == 0x2B7C)		// ikuReader v0.058
				|| (f.arm9binarySize == 0x7A124 && f.arm7binarySize == 0xEED0)		// PPSEDS r11
				|| (f.arm9binarySize == 0x54620 && f.arm7binarySize == 0x1538)		// XRoar 0.24fp3
				|| (f.arm9binarySize == 0x2C9A8 && f.arm7binarySize == 0xFB98)		// NitroGrafx v0.7
				|| (f.arm9binarySize == 0x22AE4 && f.arm7binarySize == 0xA764)) {	// It's 1975 and this man is about to show you the future
					isModernHomebrew[num] = false; // Have nds-bootstrap load it (in case if it doesn't)
				}
			}
		} else if ((f.unitCode == 0) && ((memcmp(f.gameTitle, "NMP4BOOT", 8) == 0)
		 || (f.arm7executeAddress >= 0x037F0000 && f.arm7destination >= 0x037F0000))) {
			isModernHomebrew[num] = false; // Homebrew is old (requires a DLDI driver to read from SD)
		}
		if (!ms().secondaryDevice) {
			if ((f.arm9binarySize == 0x98F70 && f.arm7binarySize == 0xED94)		// jEnesisDS 0.7.4
			|| (f.arm9binarySize == 0x48950 && f.arm7binarySize == 0x74C4)			// SNEmulDS06-WIP2
			|| (f.arm9binarySize == 0xD45C0 && f.arm7binarySize == 0x2B7C)			// ikuReader v0.058
			|| (f.arm9binarySize == 0x54620 && f.arm7binarySize == 0x1538)) {		// XRoar 0.24fp3
				requiresRamDisk[num] = true;
			}
		}
	} else if (f.unitCode != 0 && (f.accessControl & BIT(4))) {
		isDSiWare[num] = true; // Is a DSiWare game
	}

	if (!isHomebrew[num]) {
		// Check if ROM needs a donor ROM
		bool dsiEnhancedMbk = (isDSiMode() && *(u32*)HG_RELOC(0x02FFE1A0) == 0x00403000 && sys().arm7SCFGLocked());
		if (isDSiMode() && (f.a7mbk6 == (dsiEnhancedMbk ? 0x080037C0 : 0x00403000) || (f.gameCode[0] == 'H' && f.arm7binarySize < 0xC000 && f.arm7idestination == 0x02E80000 && (REG_MBK9 & 0x00FFFFFF) != 0x00FFFF0F)) && sys().arm7SCFGLocked()) {
			requiresDonorRom[num] = dsiEnhancedMbk ? 51 : 52; // DSi-Enhanced ROM required on CycloDSi, or DSi-Exclusive/DSiWare ROM required on DSiWarehax
			if (f.gameCode[0] == 'H' && f.arm7binarySize < 0xC000 && f.arm7idestination == 0x02E80000) {
				requiresDonorRom[num] += 100;
			} else if (memcmp(f.gameCode, "KCX", 3) == 0 && dsiEnhancedMbk) {
				requiresDonorRom[num] = 0;
			}
		} else if (f.a7mbk6 == 0x080037C0 && ms().secondaryDevice && (!dsiFeatures() || bs().b4dsMode)
		&& (((sys().dsDebugRam() || (dsiFeatures() && bs().b4dsMode == 2)) ? (memcmp(f.gameCode, "DME", 3) == 0 || memcmp(f.gameCode, "DMF", 3) == 0 || memcmp(f.gameCode, "DMD", 3) == 0 || memcmp(f.gameCode, "DMP", 3) == 0 || memcmp(f.gameCode, "DHS", 3) == 0 || memcmp(f.gameCode, "DSY", 3) == 0) : (memcmp(f.gameCode, "DMF", 3) == 0 || memcmp(f.gameCode, "DMP", 3) == 0 || memcmp(f.gameCode, "DHS", 3) == 0))
		|| (f.gameCode[0] != 'D' && memcmp(f.gameCode, "KCX", 3) != 0 && memcmp(f.gameCode, "KAV", 3) != 0 && memcmp(f.gameCode, "KNK", 3) != 0 && memcmp(f.gameCode, "KE3", 3) != 0))) {
			requiresDonorRom[num] = 51; // SDK5 ROM required
		} else if (memcmp(f.gameCode, "AYI", 3) == 0 && f.arm7binarySize == 0x25F70) {
			requiresDonorRom[num] = 20; // SDK2.0 ROM required for Yoshi Touch & Go (Europe)
		}
	}

	bnrSysSettings[num] = (f.gameCode[0] == 0x48 && f.gameCode[1] == 0x4E && f.gameCode[2] == 0x42);

	if (f.dsi_flags & BIT(4))
		bnrWirelessIcon[num] = 1;
	else if (f.dsi_flags & BIT(3))
		bnrWirelessIcon[num] = 2;
}

// Will getGameInfo() for this FOLDER read nothing from the card? True when
// custom icons are off (it never probes), for the parent entry (it returns
// before the probes), and when folderIcons already holds this folder's verdict
// - no icon, or its converted PNG - which it does for every folder seen before
// this run except one with a .bin icon, the one kind folderIcons never keeps.
// Built from the same key getGameInfo() looks up, so the two cannot disagree.
bool navFolderInfoResident(const char *name) {
	if (!ms().showCustomIcons || !name || strcmp(name, "..") == 0 || (NavGames::grouping() != 1 && navLetterIs(name)) || navIconKnownAbsent(name)) return true;
	char key[sizeof(customIconPath)];
	snprintf(key, sizeof(key), "%s:/_nds/TWiLightMenu/icons/%s.bin", sys().isRunFromSD() ? "sd" : "fat", name);
	return folderIcons.has(key);
}

void navFolderIconsForget(void) { folderIcons.forget(); }

bool navFolderIconAhead(const char *name) {
	if (navFolderInfoResident(name)) return false;
	char key[sizeof(customIconPath)], png[sizeof(customIconPath)];
	const char *const card = sys().isRunFromSD() ? "sd" : "fat";
	snprintf(key, sizeof(key), "%s:/_nds/TWiLightMenu/icons/%s.bin", card, name);
	snprintf(png, sizeof(png), "%s:/_nds/TWiLightMenu/icons/%s.png", card, name);
	errno = 0;
	if (access(key, F_OK) == 0 || errno != ENOENT) return true;   // a banner of its own, or the card would not say: getGameInfo() sees to it
	const bool has = access(png, F_OK) == 0;
	if (!has && errno != ENOENT) return true;
	const std::unique_ptr<sNDSBannerSlot> banner(new (std::nothrow) sNDSBannerSlot);
	if (!banner) return true;
	toncset(banner.get(), 0, sizeof(*banner));
	const int kind = !has ? 0 : pngIcon(png, *banner) ? 1 : -1;
	folderIcons.save(key, kind, banner->icon, banner->palette);
	return true;
}

void slotKeep(int slot, SlotRecord &to) {
	const sNDSBannerSlot &banner = bnriconTile[slot];
	tonccpy(&to.banner, &banner, sizeof(banner));
#define X(table) memcpy(&to.table, &::table[slot], sizeof(to.table));
	SLOT_FACTS(X)
#undef X
	to.animated = bnriconisDSi[slot];
	to.titled = infoFound[slot];
	const uintptr_t room = (uintptr_t)&banner, at = (uintptr_t)cachedTitle[slot];
	const bool own = at >= room && at < room + sizeof(banner);
	to.titleAt = own ? int(at - room) : 0;
	to.title = own ? nullptr : cachedTitle[slot];
}
void slotGive(const SlotRecord &from, int slot) {
	clearBannerSequence(slot);
	sNDSBannerSlot &banner = bnriconTile[slot];
	tonccpy(&banner, &from.banner, sizeof(banner));
#define X(table) memcpy(&::table[slot], &from.table, sizeof(from.table));
	SLOT_FACTS(X)
#undef X
	cachedTitle[slot] = from.title ? from.title : (const char16_t *)((uintptr_t)&banner + from.titleAt);
	infoFound[slot] = from.titled;
	if (from.animated) grabBannerSequence(slot);
}
static bool navFolderCardIcon(const char *name, u16 *palette, u8 *tiles) {
	if (!ms().showCustomIcons || navIconKnownAbsent(name)) return false;
	navFolderIconAhead(name);
	char key[sizeof(customIconPath)];
	snprintf(key, sizeof(key), "%s:/_nds/TWiLightMenu/icons/%s.bin", sys().isRunFromSD() ? "sd" : "fat", name);
	int kind = 0;
	if (folderIcons.load(key, kind, tiles, palette)) return kind > 0;
	FILE *const file = fopen(key, "rb");   // a banner of its own, the one kind that is not kept
	if (!file) return false;
	const bool good = fseek(file, offsetof(sNDSBannerExt, icon), SEEK_SET) == 0 && fread(tiles, 1, 512, file) == 512 && fread(palette, 1, 32, file) == 32;
	fclose(file);
	if (good) effectColorModePalette(palette, 16);
	return good;
}

bool navFolderOwnIcon(const char *name, u16 *palette, u8 *tiles) {
    if (!navLetterIs(name)) return navFolderCardIcon(name, palette, tiles);
    if (NavGames::grouping() == 1 && navFolderCardIcon(name, palette, tiles)) return true;
    if (!navLetterPicture(name, tiles, palette)) return false;
    effectColorModePalette(palette, 16);
    return true;
}

// The catalogue points cachedTitle straight at its own resident string pool -
// it is a char16_t* already, so no copy - and marks the entry found, exactly as
// the banner read would have.
void navSetCachedTitle(int num, const char16_t *title) {
	if (num < 0 || num > 40) return;
	if (title) {
		cachedTitle[num] = title;
		infoFound[num] = true;
	} else {
		cachedTitle[num] = blankTitle;
		infoFound[num] = false;
	}
}

// A title read with its banner lies in that slot's banner and has moved with it (bannerSlotsInOrder); the catalogue's stay where they are.
void titleSlotsInOrder(const SlotOrder &order, const int8_t (&from)[SlotOrder::Slots]) {
	order.apply(infoFound);
	order.apply(cachedTitle);
	for (int i = 0; i < SlotOrder::Slots; ++i) {
		if (from[i] < 0 || from[i] == i) continue;
		const uintptr_t was = (uintptr_t)&bnriconTile[(int)from[i]], at = (uintptr_t)cachedTitle[i];
		if (at >= was && at < was + sizeof(sNDSBannerSlot)) cachedTitle[i] = (const char16_t *)((uintptr_t)&bnriconTile[i] + (at - was));
	}
}
