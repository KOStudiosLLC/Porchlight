#include "../quickSwapPage.h"
#include "../porchlight/porchLamp.h"
#include "navAhead.h"
#include "navFx.h"
#include "navFooter.h"
// Modern-toolchain note: io_dldi_data/dldiGetInternal() declarations
// (dldiInternal.h) - see that header's own comment.
#include "common/pictureGround.h"
#include "themeColour.h"
#include "themePackIo.h"
#include "../themeLive.h"
#include "../keptRoom.h"
#include "common/homePageSettings.h"
#include "common/dldiInternal.h"
#include "navigationMatte.h"
#include "common/navHooks.h"
#include "../navReveal.h"
#include "fontHandler.h"
#include "date.h"
#include "navigationShade.h"
#include "pagerContrast.h"
#include "pagerChevron.h"
#include "pagerLayout.h"
#include "navFolderShell.h"
#include "navFolderCardsArt.h"
#include "navActionLabel.h"
#include "photoWindow.h"
#include "../navLibrary.h"
#include "../navSelectSheetView.h"
#include "topBox.h"
#include "../coldPages.h"
#include "clipFade.h"
#include "launchCard.h"
#include "../gameCase.h"
#include "../gameCover.h"
#include "../gameCaseRaster.h"
#include "../gameCaseBackdrop.h"
#include "../stageCompose.h"
#include "../objectUnder.h"
#include "../navCatalogue.h"
#include "../navHistory.h"
#include "../gamePreview.h"
#include "common/homeGuestFixed.h"
#ifdef HOME_GUEST_HW
#include "homeGuestRuntime.h"
#include "../homeGuest/menuHome.h"
#endif
#ifdef HOME_GUEST
#include "common/homeBoxArtPixels.h"
#endif
#include "../navRing.h"
#include "../homePaper.h"
#include "ThemeTextures.h"
#include "navStepTogether.h"
#include "barMarks.h"
#include "cubesRead.h"
#include "topSprites.h"
#include "scrollMeasure.h"
#include "draw2d.h"
#include "common/powerTapReply.h"   // MENU_POWER_TAP_REPLY
#include "navSpriteBudget.h"
#include "../navHudLayer.h"
#include "../navHudPlace.h"
#include "../navStatusLayout.h"
#include "../navHudNotice.h"
#include "common/hudPillArt.h"   // the level pill's pixels: one design, the menu and Settings both draw it
#include "navStatusInk.h"
#include "navFooterBar.h"
#include "ThemeConfig.h"

#include <nds.h>
#include <nds/arm9/dldi.h>
#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "common/logging.h"
#include "myDSiMode.h"

#include "paletteEffects.h"
#include "themefilenames.h"
#include "tool/colortool.h"
// Graphic files
#include "../include/startborderpal.h"

// #include "common/ColorLut.h"
#include "color.h"
#include "errorScreen.h"
#include "fileBrowse.h"
#include "fileCopy.h"
#include "common/lzss.h"
#include "common/tonccpy.h"
#include "wholeCopy.h"
#include "common/lodepng.h"
#include "coverLoad.h"
#include "language.h"
#include "ndsheaderbanner.h"
#include "ndma.h"
#include "navTrace.h"
#include "navFolderSwitch.h"
#if NAV_FOLDER_POP
namespace NavFolderPop { enum class Line : uint8_t { Free, Laid, Later }; Line under(uint16_t *screen, const uint16_t *line, int rows); bool lineOpens(const uint16_t *first, const uint16_t *second); void lineCloses(uint16_t *first, uint16_t *second); void lineSent(); void lineDrawn(); bool byItself(); }   // navFolderPop.h
#endif
#include <cstdio>


extern bool useTwlCfg;

//extern bool widescreenEffects;

extern u16* colorTable;
extern bool invertedColors;
extern bool noWhiteFade;
extern u32 rotatingCubesLoaded;
extern bool rocketVideo_playVideo;
extern u8 *rotatingCubesLocation;

// #include <nds/arm9/decompress.h>
extern bool showColon;

extern "C" {
volatile u32 navVolumeHudComposes=0, navVolumeHudComposeMaxUs=0, navVolumeHudTicks=0;
}
// (Kept above the HUD layer's block: the HUD tests compile that block on its own.)
namespace {
// What the case's last composite left on the stage, row by row (stageCompose.h).
// Its `valid` is ThemeTextures::_caseStageHeld, which every stage writer clears.
StageCompose::Covered caseCovered;
static_assert(StageCompose::StageRow == 20 && GameCaseRaster::Height == 152, "stageRowsChanged() tests the stage's rows 20..171");
}
bool ThemeTextures::_caseStageHeld = false;
bool ThemeTextures::_stageBare = false;
#if OBJECT_UNDER
bool ThemeTextures::_objectStageHeld = false;
#endif
bool ThemeTextures::_caseStageStraight = false;
u32 ThemeTextures::stripSerial = 1;
// The top screen's sprites belong to the HUD layer (navHudLayer.h): it owns bank
// I, OAM 0-7, the display-sprite flag and the VBlank commit, and places the
// pieces below from the HUD core's lanes. This file composes their pictures in
// the main loop and hands them to the VBlank (hudStatusVBlank, hudVolumeVBlank).
namespace {
// The volume HUD: one 32x64 bitmap sprite (OAM 4). Composed in the main loop,
// handed to the VBlank double-buffered.
constexpr int VolHudW = 32, VolHudH = 64, VolHudGfx = NAV_SPRITE_VOLUME_BYTE/2;   // VolHudGfx: u16 offset into sprite memory
// Both are places in the one division of the top screen's sprite layer
// (navSpriteBudget.h), which checks that no two users overlap.
static_assert(VolHudW * VolHudH * 2 == NAV_SPRITE_VOLUME_BYTES, "the volume HUD: one 32x64 16-bit bitmap, bank I 8-12 KB");
alignas(32) u16 volHudFrames[2][VolHudW*VolHudH] = {};
volatile int volHudReady = -1;            // a freshly composed picture for the VBlank, or -1
// The menu's status bar is back: 1 at the next VBlank, 2 once the restored screen
// has landed. The VBlank then posts HUD_EV_BAR 1 (hudCore.h rule 7), never over a
// preview still showing.
volatile uint8_t barLandRequest = 0;
// Bumped whenever the top screen's bar area is repainted from the theme, so the
// baked bar is laid back down over it (see prepareStatusBar).
unsigned barBgVersion = 0;
// What the HUD core has been told: whether the menu's bar is up.
bool barTold=true;
u16 barNamePalette[4] = {};
bool barNamePaletteValid = false;
unsigned barPaletteVersion = 0;
// Macro mode's volume indicator, in the main screen's bar: transient, edge-driven
// by the raw I2C volume byte (the only signal the hardware exposes), so an idle
// screen costs one comparison per frame and no draw. Same Motion/VisibilityPolicy
// vocabulary as navReveal.h. (The top screen's pill is the HUD core's level lane.)
NavReveal::Motion volumeReveal;
NavReveal::VisibilityPolicy volumePolicy;
bool volumePolicySeeded=false;
StatusLayout::Grid statusGrid; // measured once on the main loop; IRQ redraws use these same positions
int volumeLastDrawLevel=-99, volumeLastDrawReveal=0, volumeLastDrawY=-99;   // what is ON SCREEN now (see drawVolumeHudBg)

}

alignas(32) static u16 KEPT(_bgMainBuffer)[256 * 192] KEPT_ROOM(u16[256 * 192]);      // both screens' pictures: keptRoom.h
// Set once a complete image is sitting in _bgSubBuffer; the VBlank IRQ sends
// it to VRAM and clears it. File-static because beginBgSubModify() is static.
static bool _bgSubCommitPending = false;
// The row band the pending commit covers, [y0, y1). A full-screen commit is
// simply 0..192. Unioned, so a band and a full commit queued in the same frame
// send the full screen rather than losing one of them.
static int _bgSubCommitY0 = 0;
static int _bgSubCommitY1 = 192;
// ...and its columns, [x0, x1), in whole eight-pixel groups: 0..256 for
// every writer but the case's composite (queueBgSubCommitRect).
static int _bgSubCommitX0 = 0;
static int _bgSubCommitX1 = 256;
// Commit on every other vblank instead of every one. Off by default; turned on
// only by the ISR_TOTAL guard, and logged when it is.
static bool _bgSubCommitAlternate = false;
// A full-screen commit is somebody putting the WHOLE top screen back - which in
// practice is restoreTopScreen()'s S7 batch, and the transition matrix says that
// lands in one vblank. The alternate-vblank fallback is for the per-cursor-step
// BAND; it must never hold S7.
static bool _bgSubCommitUrgent = false;
// While a batch is open, bands accumulate but NOTHING is marked pending, so the
// VBlank IRQ cannot send a screen that is half composed - the clear having run
// and the draw not yet. deferBgSub(false) is what publishes it.
static bool _bgSubBatchDirty = false;
// True while the 8-bit video preview owns VRAM bank C - see ThemeTextures.h.
static bool _bgSubLocked = false;
// graphics.cpp:404 owns it, and it is already incremented by the time the ISR
// reaches flushBgSubCommit(), so the number stamped below is the vblank the
// band actually went out in.
extern volatile u32 vblankCount;

// See deferBgSub() in the header.
static bool _bgSubDeferred = false;
// Both screens stand still (bgHold): every draw goes into the one batch, whoever opens and closes one of his own meanwhile.
static bool _bgHeld = false;
static volatile bool _bgHoldEnds = false;
// 17d. Every commit that becomes pending gets a sequence number; the ISR
// records the last one it actually sent and the vblank it sent it in. That is
// what makes `move -> pixels` a number nobody can move: the instant swap notes
// the sequence it queued, and the span closes against the vblank the ISR
// stamped, not against wherever in the browse loop somebody put a marker.
// Written in the ISR, read in the main loop, so both are volatile; a u32
// store is atomic on the ARM9 and neither side needs the other to be exact.
static u32 _bgSubCommitSeq = 0;           // next sequence to hand out
static u32 _bgSubCommitSeqPending = 0;    // the sequence of the pending commit
static volatile u32 _bgSubCommitSeqDone = 0;
static volatile u32 _bgSubCommitVb = 0;
#if QUICK_SWAP
bool quickSwapWhole();      // quickSwapPage.cpp: another game's picture has the whole upper screen, and the status line waits
#else
static constexpr bool quickSwapWhole() { return false; }
#endif
alignas(32) static u16 KEPT(_bgSubBuffer)[256 * 192] KEPT_ROOM(u16[256 * 192]);   // word-aligned rows: flushBgSubCommit copies them with armCopyMem32
static u16* _photoBuffer = NULL;
#ifdef HOME_GUEST
alignas(4) static u16 _topBorderBuffer[256 * 192] = {0};
#else      // from the heap, once: the menu's program and its zeroed data have 3.5 MB at most (the linker's check), and they are full
static u16 *const _topBorderBuffer = new u16[256 * 192]();
#endif
static u16* _bgSubBuffer2 = (u16*)_bgSubBuffer;
static u16* _photoBuffer2 = (u16*)_photoBuffer;
// DSi mode double-frame buffers
//static u16* _frameBuffer[2] = {(u16*)0x02F80000, (u16*)0x02F98000};
static u16* _frameBufferBot[2] = {NULL};

static bool topBorderBufferLoaded = false;
static std::unique_ptr<u16[]> objectBorderBuffer;
static bool objectBorderRaw = false;                       // it is as the file has it: objectTopBorder() finishes it
static bool objectPhotoHidden = false;
static int statusBackdropLight = 155;
static int clockLead = -1;                                // how far the clock's first figure starts in
static bool clockInkReady = false, nameInkReady = false;   // navStatusInk.h: decided once for a theme's picture
static NavStatusInk clockInk, nameInk;
static bool clockLettersOwn = false;                       // the theme brings the clock's letters
static u16 nameLevels[4];                                  // the name's colours as the theme (or the console) gives them
static int navigationBackdropLight = 0;
bool boxArtColorDeband = false;

static u8* boxArtCache = NULL;	// Size: 0x1B8000
static bool boxArtFound[40] = {false};
uint boxArtWidth = 0, boxArtHeight = 0;

ThemeTextures::ThemeTextures()
    : bubbleTexID(0), bipsTexID(0), scrollwindowTexID(0), buttonarrowTexID(0),
      movingarrowTexID(0), launchdotTexID(0), startTexID(0), startbrdTexID(0), settingsTexID(0), manualTexID(0),
      boxfullTexID(0), boxemptyTexID(0), folderTexID(0), cornerButtonTexID(0), smallCartTexID(0), progressTexID(0),
      dialogboxTexID(0), wirelessiconTexID(0), _cachedBatteryLevel(-1), _profileNameLoaded(false) {
	// Overallocation, but thats fine,
	// 0: Top, 1: Bottom, 2: Bottom Bubble, 3: Moving, 4: MovingLeft, 5: MovingRight
	_backgroundTextures.reserve(6);
}

void ThemeTextures::loadBubbleImage(const Texture &tex, int sprW, int sprH) {
	_bubbleImage = std::move(loadTexture(&bubbleTexID, tex, 1, sprW, sprH, GL_RGB16));
}

void ThemeTextures::loadProgressImage(const Texture &tex) {
	// todo: 9 palette
	_progressImage = std::move(loadTexture(&progressTexID, tex, (16 / 16) * (128 / 16), 16, 16, GL_RGB16));
}

// The words of sheets and dialogs on the theme's own sheet: a theme that never had pages on it may have an ink too close to it.
// Called when the sheet is read and when the font's colours are; the later of the two finds both.
void ThemeTextures::dialogInk() {
	if (!NAV_STATUS_INK || ms().theme != TWLSettings::EThemeDSi || !selectPaperTexture()) return;
	u16 *const p = (u16 *)BG_PALETTE + 4 * (int)FontPalette::dialog;
	const u16 paper = navSheetPaper();
	if (!p[3] && !p[2] && !p[1]) return;            // the font's colours are not there yet
	NavInkGround g = {};
	nav_ink_ground_add(&g, paper);
	const u16 ink = nav_ink_for(p[3], &g, NAV_STATUS_CONTRAST);
	// These words are set in the menu's own letters, with soft edges: their two steps must lie between the sheet and the ink, the
	// first one nearer to the sheet. A theme's steps may be made for its own letters (a black outline, a light rim): speckles here.
	const int a = nav_ink_light(paper), b = nav_ink_light(p[1]), c = nav_ink_light(p[2]), d = nav_ink_light(ink);
	const bool even = a < d ? a <= b && b <= c && c <= d : a >= b && b >= c && c >= d;
	if (even && ink == (p[3] & 0x7FFF)) return;
	p[1] = nav_footer_ramp(paper, ink, 1); p[2] = nav_footer_ramp(paper, ink, 2); p[3] = ink;
}

// A sheet reaches the foot of the screen, below the lower edge of its picture. Plain paper is carried on by a box of its colour
// (navFooterDrawPanel). Woven paper, and a sheet that ends higher up in something else (a drawn window's own foot), goes on in the
// picture itself: what stands above the edge, turned over, so that there is no seam.
// The lower edge the theme drew for its sheet hangs on below that, where it is seen when the sheet is drawn up (navSelectSheet.h) or on
// its way: the last eight rows of it, or all that stands below the paper (a torn edge, a window's bar).
static bool sheetToTheFoot(const Texture &tex, u16 paper, bool &woven) {
	woven = false;
	constexpr int Low = 167, Foot = 191, Wide = 192;
	d2PanelFoot(tex.bytes(), 0);
	if (ms().theme != TWLSettings::EThemeDSi || tex.texWidth() != 256 || tex.texHeight() <= Foot || !tex.paletteLength() || tex.paletteLength() > 16) return false;
	u8 *dots = const_cast<u8 *>(tex.bytes());
	const auto other = [&](int y) {   // dots of a row that are not the paper's colour
		int n = 0;
		for (int x = 32; x < 32 + Wide; ++x) n += (tex.palette()[dots[(y * 256 + x) / 2] >> (x & 1) * 4 & 15] & 0x7FFF) != paper;
		return n;
	};
	int body = 0;
	for (int y = 100; y < 140; ++y) body += other(y);
	body /= 40;
	woven = body >= Wide / 8;
	// Two rows together: paper may be made of lines.
	int edge = Low;
	while (edge > 140 && std::abs((other(edge) + other(edge - 1)) / 2 - body) > Wide * 2 / 5) --edge;
	int last = Foot;
	while (last > 140 && !(dots[last * 128 + 64] & 15)) --last;
	if (last == 140) return false;
	const bool goesOn = edge > 140 && edge <= last && (edge < Low || woven);   // a sheet that ends above the edge has nothing to carry on
	int first = last - 7;
	if (goesOn) {
		first = edge + 1;
		if (edge == Low) {   // the pattern goes on: down to the first row with a colour that it does not have
			const auto colours = [&](int y) { u32 seen = 0; for (int i = 0; i < 128; ++i) seen |= 1 << (dots[y * 128 + i] & 15) | 1 << (dots[y * 128 + i] >> 4); return seen; };
			u32 own = 0;
			for (int y = 100; y < 140; ++y) own |= colours(y);
			while (first < last - 7 && !(colours(first) & ~own)) ++first;
		}
	}
	const int rows = std::min(24, (last + 8 - first) / 8 * 8);
	d2PanelFoot(dots + (last - rows + 1) * 128, rows);
	if (!goesOn) return false;
	// The row at the seam twice, so that whole tiles stand turned over and need no room of their own (draw2d.cpp); once in paper made of lines.
	const int turn = 2 * edge + (woven && std::abs(other(edge) - other(edge - 1)) <= Wide / 2);
	for (int y = edge + 1; y <= Foot; ++y) memcpy(dots + y * 128, dots + (turn - y) * 128, 128);
	return true;
}

void ThemeTextures::loadDialogboxImage(const Texture &tex) {
	navSheetPaperRead();
	_sheetGoesOn = sheetToTheFoot(tex, navSheetPaper(), _sheetWoven);
	_dialogboxImage = std::move(loadTexture(&dialogboxTexID, tex, (256 / 16) * (256 / 16), 16, 16, GL_RGB16));
	d2PanelPrepare(dialogboxTexID);   // the panel is one plain layer, not 192 pieces
	dialogInk();
}

void ThemeTextures::loadBipsImage(const Texture &tex) {
	_bipsImage = std::move(loadTexture(&bipsTexID, tex, (8 / 8) * (32 / 8), 8, 8, GL_RGB16));
	_barMarksImage.reset();
	if (barMarksTexID) d2DeleteTexture(&barMarksTexID);
	if (!ms().macroMode || ms().theme != TWLSettings::EThemeDSi || tex.texWidth() != 8 || tex.texHeight() < 24 || !tex.paletteLength() || tex.paletteLength() > 16) return;
	auto pixels = std::make_unique<u8[]>(BarMarks::Wide * BarMarks::High / 2);
	BarMarks::make(pixels.get(), (const u8 *)tex.bytes());
	_barMarksImage = std::make_unique<glImage[]>(BarMarks::High / 8);
	barMarksTexID = d2LoadTileSet(_barMarksImage.get(), BarMarks::Wide, 8, BarMarks::Wide, BarMarks::High, GL_RGB16, TEXTURE_SIZE_32, TEXTURE_SIZE_128,
		TEXGEN_OFF | GL_TEXTURE_COLOR0_TRANSPARENT, tex.paletteLength(), (u16 *)tex.palette(), pixels.get());
	if (!barMarksTexID) _barMarksImage.reset();
}

void ThemeTextures::loadScrollwindowImage(const Texture &tex) {
	_scrollwindowImage = std::move(loadTexture(&scrollwindowTexID, tex, (32 / 16) * (32 / 16), 32, 32, GL_RGB16));
}

void ThemeTextures::loadButtonarrowImage(const Texture &tex) {
	_buttonarrowImage = std::move(loadTexture(&buttonarrowTexID, tex, (32 / 32) * (128 / 32), 32, 32, GL_RGB16));
}

void ThemeTextures::loadMovingarrowImage(const Texture &tex) {
	_movingarrowImage = std::move(loadTexture(&movingarrowTexID, tex, (32 / 32) * (32 / 32), 32, 32, GL_RGB16));
}

void ThemeTextures::loadLaunchdotImage(const Texture &tex) {
	_launchdotImage = std::move(loadTexture(&launchdotTexID, tex, (16 / 16) * (96 / 16), 16, 16, GL_RGB16));
}

SELDOM void ThemeTextures::loadStartImage(const Texture &tex) {
    _contextualStartLoaded=false;
    if (ms().theme!=TWLSettings::EThemeDSi || !smallFont() || (!tex.paletteLength() || tex.paletteLength()>16)) {
        _startImage=std::move(loadTexture(&startTexID,tex,32,64,16,GL_RGB16));
        return;
    }
    // The word is anti-aliased against the button it lands on, so build the
    // palette from that button. The ink still comes from the theme's START
    // artwork - its letter-core colour - but the anti-alias levels are now real
    // interpolations toward the start-border gradient under each row, instead
    // of one more colour picked out of the same artwork by pixel-count
    // popularity, a count that has no relationship to anti-alias level and none
    // to what is underneath. navActionLabel.h holds the mapping, and the host
    // test under host-label-proof/ compiles that same header.
    // A theme whose START picture is empty can have a palette of one colour: then no colour of the picture is meant (what was read there was
    // whatever the memory held, orange in the menu and green in Home), and the word has the colour of the theme's own large text.
    const unsigned core=nav_label_ink_index(tex.bytes(),tex.texWidth(),tex.texHeight(),tex.paletteLength());
    u16 ink=(core<tex.paletteLength() ? tex.palette()[core] : tc().fontPaletteTitlebox4())&0x7FFF;
    u16 rowBg[NAV_LABEL_TILE_H];
    const Texture *border=_startBorderTexture.get();
    nav_label_row_backdrop(rowBg,
        border?border->bytes():nullptr, border?border->palette():nullptr,
        border?(int)border->texWidth():0, border?(int)border->texHeight():0,
        tc().startBorderRenderY(), tc().startTextRenderY(),
        nav_label_farthest(tex.palette(),tex.paletteLength(),ink));
    bool wordless=false; _bareWord=0;
    // A theme whose frame does not reach down to the word has it on the wallpaper: then that is what it is read on.
    if (NAV_STATUS_INK && !ms().macroMode && tc().startTextRenderY()>=0 && tc().startTextRenderY()<=176) {
        int covered=0;
        if (border && border->texWidth()==32) for (int y=3;y<13;++y) for (int x=8;x<32;++x) {
            const int ty=tc().startTextRenderY()+y-tc().startBorderRenderY();
            covered+=ty>=0 && ty<std::min(int(border->texHeight()),int(tc().startBorderSpriteH())) && nav_label_pixel4(border->bytes(),16,x,ty);
        }
        if (covered<120 && _backgroundTextures.size()>3) {
            NavInkGround ground={};
            u16 under[NAV_LABEL_TILE_H];
            _backgroundTextures[1].copy(_bgMainBuffer,false);    // the row's own wallpaper; nothing is shown from here before the theme is loaded
            for (int y=0;y<NAV_LABEL_TILE_H;++y) {
                const u16 *row=_bgMainBuffer+(tc().startTextRenderY()+y)*256;
                unsigned r=0,g=0,b=0;
                for (int x=104;x<152;++x) { const u16 c=row[x]; r+=c&31; g+=c>>5&31; b+=c>>10&31; if (y>=3 && y<13) nav_ink_ground_add(&ground,c); }
                under[y]=u16(r/48|(g/48)<<5|(b/48)<<10);
            }
            _backgroundTextures[3].copy(_bgMainBuffer,false);    // as loadBackgrounds() left it
            const u16 now=nav_ink_for(ink,&ground,30);
            if (now!=ink) { ink=now; memcpy(rowBg,under,sizeof(rowBg)); }    // what could be read stays as it was, its edges too
        }
        // The theme's frame has its own drawing in a part of the word's place (an arrow, its lower corners): no word on top of it.
        wordless=covered>0 && covered<120;
        if (!covered) _bareWord=ink|0x8000;
    }
    u16 labelPal[NAV_LABEL_PALETTE_LEN];
    nav_label_palette(labelPal, tex.palette()[0], ink, rowBg);
    auto pixels=std::make_unique<u8[]>(4096);
    memset(pixels.get(),0,4096);
    extern FontGraphic *largeFont;
    // One type size for all three words. Choosing per word made "Details" set
    // smaller than "Open" on the same button.
    int widest=0;
    if(largeFont) for(int action=1;action<=3;++action) {
        const int w=largeFont->calcWidth(navLibraryActionLabel(static_cast<NavSelectionAction>(action)));
        if(w>widest) widest=w;
    }
    FontGraphic *font=largeFont && largeFont->height()<=16 && widest<=60 ? largeFont : smallFont();
    int inner=0, outer=0;       // the font's letters have a line all round
    bool asked=false;
    // Tile zero is unused by the normal three actions: Home's, and the menu's for the picture of Home's page (homePageStill).
    const std::string resume = "Resume";
    for(int action=0;action<=5;++action) {   // "Restore" and "Delete": a game in "Deleted" (navUndo.h)
        const auto &label=action ? navLibraryActionLabel(static_cast<NavSelectionAction>(action)) : resume;
        memset(FontGraphic::textBuf[1],0,sizeof(FontGraphic::pageBuf[1]));
        FontGraphic *const its=action>3 && font->calcWidth(label)>62 ? smallFont() : font;
        if (!wordless) its->print(std::max(0,(64-its->calcWidth(label))/2),std::max(0,(16-its->height())/2),true,label,Alignment::left,FontPalette::regular);
        if (NAV_STATUS_INK && !wordless && !asked && !label.empty()) {
            asked=true;
            if (nav_ink_closed(FontGraphic::textBuf[1],256,64,16,&inner,&outer)) {
                const u16 own[4]={0,tc().fontPaletteTitlebox2(),tc().fontPaletteTitlebox3(),tc().fontPaletteTitlebox4()};
                const unsigned light=nav_ink_light(ink);        // the theme's own line, if the ink can be read on it
                nav_label_line(labelPal,nav_ink_contrast(light,nav_ink_light(own[outer]))>=NAV_STATUS_CONTRAST ? own[outer] : nav_ink_contrast(light,0)>=nav_ink_contrast(light,10000) ? 0 : 0x7FFF);
            }
        }
        for(int y=0;y<16;++y) for(int x=0;x<64;++x) {
            unsigned p=FontGraphic::textBuf[1][y*256+x]&3;
            if (inner) p=nav_label_closed(p,inner,outer);
            if(p) nav_folder_write(pixels.get(),32,x,y+action*16,nav_label_index(p,y));
        }
    }
    memset(FontGraphic::textBuf[1],0,sizeof(FontGraphic::pageBuf[1]));
    if(startTexID) d2DeleteTexture(&startTexID);
    _startImage=std::make_unique<glImage[]>(8);
    startTexID=d2LoadTileSet(_startImage.get(),64,16,64,128,GL_RGB16,
        TEXTURE_SIZE_64,TEXTURE_SIZE_128,TEXGEN_OFF|GL_TEXTURE_COLOR0_TRANSPARENT,
        NAV_LABEL_PALETTE_LEN,labelPal,pixels.get());
    _contextualStartLoaded=startTexID!=0;
}

void ThemeTextures::loadStartbrdImage(const Texture &tex, int sprH) {
	_startbrdImage = std::move(loadTexture(&startbrdTexID, tex, 3, tc().startBorderSpriteW(), sprH, GL_RGB16));
    _folderStartbrdImage.reset();
    // How far the frame is open around the middle of a tile (its left half; the right one is the same turned round). -1: nothing there.
    _frameOpen={-1,-1,-1,-1};
    if (const int middle=tc().titleboxRenderY()+28-tc().startBorderRenderY(); tex.texWidth()==32 && tex.paletteLength() && tex.paletteLength()<=16 && middle>0 && middle<sprH && int(tex.texHeight())>=sprH) {
        auto drawn=[&](int x,int y) { return (tex.bytes()[(y*32+x)/2]>>(x&1)*4&15)!=0; };
        const int down=tc().startBorderRenderY()-tc().titleboxRenderY();
        for (int x=31; x>=0 && _frameOpen.left<0; --x) if (drawn(x,middle)) { _frameOpen.left=x+1; _frameOpen.right=63-x; }
        for (int y=middle; y>=0 && _frameOpen.top<0; --y) if (drawn(31,y)) _frameOpen.top=std::max(0,y+1+down);
        for (int y=middle; y<sprH && _frameOpen.bottom<0; ++y) if (drawn(31,y)) _frameOpen.bottom=std::min(64,y+down);
        // A frame that reaches in over the picture (two hands, an arrow) is no opening to pass through: the tile's own face counts.
        if (_frameOpen.left>17 || (_frameOpen.right>=0 && _frameOpen.right<47)) _frameOpen.left=_frameOpen.right=-1;
        if (_frameOpen.top>13 || (_frameOpen.bottom>=0 && _frameOpen.bottom<43)) _frameOpen.top=_frameOpen.bottom=-1;
    }
    if (ms().theme==TWLSettings::EThemeDSi && tex.texWidth()==32 && tex.texHeight()==256 && sprH>=32 && tex.paletteLength()>0 && tex.paletteLength()<=16) {
        auto pixels=std::make_unique<u8[]>(8192);
        memset(pixels.get(),0,8192);
        for (int frame=0;frame<256/sprH;++frame)
            nav_folder_from_focus(pixels.get()+frame*sprH*32,tex.bytes()+frame*sprH*16,sprH);
        if (folderStartbrdTexID) d2DeleteTexture(&folderStartbrdTexID);
        _folderStartbrdImage=std::make_unique<glImage[]>(256/sprH);
        folderStartbrdTexID=d2LoadTileSet(_folderStartbrdImage.get(),64,sprH,64,256,GL_RGB16,
            TEXTURE_SIZE_64,TEXTURE_SIZE_256,TEXGEN_OFF|GL_TEXTURE_COLOR0_TRANSPARENT,
            tex.paletteLength(),(u16*)tex.palette(),pixels.get());
        if (!folderStartbrdTexID) _folderStartbrdImage.reset();
    }
}
void ThemeTextures::loadSettingsImage(const Texture &tex) {
	_settingsImage = std::move(loadTexture(&settingsTexID, tex, (64 / 16) * (128 / 64), 64, 64, GL_RGB16));
}

void ThemeTextures::loadManualImage(const Texture &tex) {
	_manualImage = std::move(loadTexture(&manualTexID, tex, (32 / 32) * (32 / 32), 32, 32, GL_RGB16));
}

// What a tile leaves when it is away. The theme's frame may close round it: then its place is a pit in the frame's commonest colour,
// darker towards the top. Or it is a few ornaments: then nothing is left there but the theme's picture.
void ThemeTextures::pitMake(const Texture &box) {
	_pits = 0;
	const Texture *f = _startBorderTexture.get();
	const int across = 0, down = tc().titleboxRenderY() - tc().startBorderRenderY(), high = tc().startBorderSpriteH();
	if (!f || f->texWidth() != 32 || !f->paletteLength() || f->paletteLength() > 16 || int(f->texHeight()) < high) return;
	auto dot = [](const Texture &t, int x, int y) { return t.bytes()[(y * int(t.texWidth()) + x) / 2] >> (x & 1) * 4 & 15; };
	auto framed = [&](int x, int y) { x += across; y += down; return x >= 0 && x < 64 && y >= 0 && y < high && dot(*f, x < 32 ? x : 63 - x, y); };
	auto open = [&](int x, int y) { return x >= 0 && x < 64 && y >= 0 && y < 64 && dot(box, x, y) && !framed(x, y); };
	constexpr int MidX = 32, MidY = 28;
	int l = MidX, r = MidX, top = MidY, foot = MidY;
	while (open(l - 1, MidY)) --l;
	while (open(r + 1, MidY)) ++r;
	while (open(MidX, top - 1)) --top;
	while (open(MidX, foot + 1)) ++foot;
	if (!open(MidX, MidY) || !framed(l - 1, MidY) || !framed(r + 1, MidY) || !framed(MidX, top - 1) || !framed(MidX, foot + 1)) return;
	int many[16] = {}, most = 1;
	for (int y = 0; y < high; ++y) for (int x = 0; x < 32; ++x) ++many[dot(*f, x, y)];
	for (int c = 2; c < 16; ++c) if (many[c] > many[most]) most = c;
	const u32 rb = f->palette()[most] & 0x7C1F, g = f->palette()[most] & 0x03E0;
	for (int y = top; y <= foot; ++y) {
		int a = MidX, b = MidX;
		while (open(a - 1, y)) --a;
		while (open(b + 1, y)) ++b;
		const int dark = 26 + (y - top) * 6 / (foot - top + 1);
		const u16 colour = ((rb * dark >> 5) & 0x7C1F) | ((g * dark >> 5) & 0x03E0);
		if (_pits && ((_pit[_pits - 1].x0 == a && _pit[_pits - 1].x1 == b && _pit[_pits - 1].colour == colour) || _pits == MaxPits)) _pit[_pits - 1].y1 = y;
		else _pit[_pits++] = {int8_t(a), int8_t(b), int8_t(y), int8_t(y), colour};
	}
}

void ThemeTextures::loadBoxfullImage(const Texture &tex) {
    _folderShellLoaded=false;
    if (tex.texWidth()==64 && tex.texHeight()>=64 && tex.paletteLength()) {
        const u16 face=((const u16*)tex.palette())[tex.bytes()[(28*64+32)/2]&15];
        _tileShade=RGB15((face&31)*2/3,(face>>5&31)*2/3,(face>>10&31)*2/3);
        // A tile that is open in the middle has no colour there, only the one that stands for "nothing": the shade falls on the wallpaper.
        if (!(tex.bytes()[(28*64+32)/2]&15)) _tileShade=0;
        // The tile's own face: as far out from the place of a picture (16..47, 12..43) as the colour stays about the same along all of that side.
        auto like=[&](int x,int y) {
            const int i=tex.bytes()[(y*64+x)/2]>>(x&1)*4&15; const u16 c=((const u16*)tex.palette())[i];
            return i && std::abs((c&31)-(face&31))<=5 && std::abs((c>>5&31)-(face>>5&31))<=5 && std::abs((c>>10&31)-(face>>10&31))<=5;
        };
        auto side=[&](int from,int step,bool column) {
            int at=from;
            for (int n=0; n<12; ++n, at+=step) for (int k=column ? 12 : 16; k<(column ? 44 : 48); ++k) if (!(column ? like(at+step,k) : like(k,at+step))) return at;
            return at;
        };
        // A theme whose tile lies under its frame dot for dot, wherever it has any: the frame is the tile, and a second one standing
        // under it would show beside it as soon as the frame moves.
        _frameIsTile=false;
        if (const Texture *f=_startBorderTexture.get(); f && f->texWidth()==32 && f->paletteLength() && f->paletteLength()<=16 && int(f->texHeight())>=tc().startBorderSpriteH()) {
            const int down=tc().titleboxRenderY()-tc().startBorderRenderY();
            _frameIsTile=true;
            for (int y=0; y<64 && _frameIsTile; ++y) for (int x=0; x<64; ++x) {
                if (!(tex.bytes()[(y*64+x)/2]>>(x&1)*4&15)) continue;
                const int fx=x<32 ? x : 63-x, fy=y+down;
                if (fy<0 || fy>=tc().startBorderSpriteH() || !(f->bytes()[(fy*32+fx)/2]>>(fx&1)*4&15)) { _frameIsTile=false; break; }
            }
        }
        pitMake(tex);
        // The frame's opening, where it lies on the tile. A small tile ends before its frame does: a picture passing over it ends with it.
        auto onTile=[&](int at,bool column) { return at>=0 && at<64 && (tex.bytes()[(column ? 28*64+at : at*64+32)/2]>>(column ? at&1 : 0)*4&15); };
        const bool open=!onTile(32,true);
        _tileFace.left=_frameOpen.left>=0 && (open || onTile(_frameOpen.left,true)) ? _frameOpen.left : side(16,-1,true);
        _tileFace.right=_frameOpen.right>=0 && (open || onTile(_frameOpen.right-1,true)) ? _frameOpen.right : side(47,1,true)+1;
        _tileFace.top=_frameOpen.top>=0 && (open || onTile(_frameOpen.top,false)) ? _frameOpen.top : side(12,-1,false);
        _tileFace.bottom=_frameOpen.bottom>=0 && (open || onTile(_frameOpen.bottom-1,false)) ? _frameOpen.bottom : side(43,1,false)+1;
    }
    if (ms().theme!=TWLSettings::EThemeDSi || tex.texWidth()!=64 || tex.texHeight()!=128 || (!tex.paletteLength() || tex.paletteLength()>16) || !_folderStartbrdImage) {
        _boxfullImage=std::move(loadTexture(&boxfullTexID,tex,16,64,64,GL_RGB16));
        return;
    }
    auto pixels=std::make_unique<u8[]>(8192);
    memset(pixels.get(),0,8192);
    memcpy(pixels.get(),tex.texture(),4096);
    nav_folder_from_tile(pixels.get()+4096,tex.bytes());
    nav_folder_depth(pixels.get()+4096,tex.palette(),tex.paletteLength());
    // Frame 3 is left blank. It used to carry the same shell with a "no icon"
    // mark pressed into the area an icon would cover; the owner never liked it
    // ("nothing else is embossed - what is it supposed to represent?"), so a
    // folder with nothing of its own is now simply the plain shell, frame 2,
    // and what goes on top of it is the first item's own picture on a stack of
    // cards. The tileset still has to be 64x256 for the three frames above it,
    // so leaving this one clear costs nothing.
    if (boxfullTexID) d2DeleteTexture(&boxfullTexID);
    _boxfullImage=std::make_unique<glImage[]>(4);
    boxfullTexID=d2LoadTileSet(_boxfullImage.get(),64,64,64,256,GL_RGB16,
        TEXTURE_SIZE_64,TEXTURE_SIZE_256,TEXGEN_OFF|GL_TEXTURE_COLOR0_TRANSPARENT,
        tex.paletteLength(),(u16*)tex.palette(),pixels.get());
    _folderShellLoaded=boxfullTexID!=0;
    if (_folderShellLoaded) loadFolderCardsImage();
}

// The stack of cards behind a folder tile's preview icon: ONE 32x32 sprite,
// four bits a pixel, drawn up to three times (navFolderCardsArt.h says where).
// 512 bytes of texture memory and 32 of palette, once per theme - not per tile
// and not per folder. The two colours are named here rather than baked into the
// art so the cards carry no hue of their own: the outline is the theme's own
// text ink (FontPalette4, 0xA108 on all three shipped DSi skins), the paper is
// white.
void ThemeTextures::loadFolderCardsImage() {
    _folderCardsLoaded=false;
    alignas(4) u16 palette[16]={};
    palette[NAV_CARD_INK]=tc().fontPalette4();
    palette[NAV_CARD_PAPER]=0xFFFF;
    if (folderCardsTexID) d2DeleteTexture(&folderCardsTexID);
    _folderCardsImage=std::make_unique<glImage[]>(1);
    folderCardsTexID=d2LoadTileSetKept(_folderCardsImage.get(),NAV_CARD_W,NAV_CARD_H,NAV_CARD_W,NAV_CARD_H,GL_RGB16,
        TEXTURE_SIZE_32,TEXTURE_SIZE_32,TEXGEN_OFF|GL_TEXTURE_COLOR0_TRANSPARENT,
        16,palette,(const u8*)nav_card_pixels);
    _folderCardsLoaded=folderCardsTexID!=0;
}

void ThemeTextures::loadBoxemptyImage(const Texture &tex) {
	//_boxemptyImage = std::move(loadTexture(&boxemptyTexID, tex, (64 / 16) * (64 / 16), 64, 64, (ms().theme==4 ? GL_RGB256 : GL_RGB16)));
	_boxemptyImage = std::move(loadTexture(&boxemptyTexID, tex, (64 / 16) * (64 / 16), 64, 64, GL_RGB16));
}

void ThemeTextures::loadFolderImage(const Texture &tex) {
    _folderImage = std::move(loadTexture(&folderTexID,tex,16,64,64,GL_RGB16));
}

void ThemeTextures::loadCornerButtonImage(const Texture &tex, int arraysize, int sprW, int sprH) {
	_cornerButtonImage = std::move(loadTexture(&cornerButtonTexID, tex, arraysize, sprW, sprH, GL_RGB16));
}

void ThemeTextures::loadSmallCartImage(const Texture &tex) {
	_smallCartImage = std::move(loadTexture(&smallCartTexID, tex, (32 / 16) * (256 / 32), 32, 32, GL_RGB16));
}

void ThemeTextures::loadWirelessIcons(const Texture &tex) {
	_wirelessIcons = std::move(loadTexture(&wirelessiconTexID, tex, (32 / 32) * (64 / 32), 32, 32, GL_RGB16));
}

inline GL_TEXTURE_SIZE_ENUM get_tex_size(int texSize) {
	if (texSize <= 8)
		return TEXTURE_SIZE_8;
	if (texSize <= 16)
		return TEXTURE_SIZE_16;
	if (texSize <= 32)
		return TEXTURE_SIZE_32;
	if (texSize <= 64)
		return TEXTURE_SIZE_64;
	if (texSize <= 128)
		return TEXTURE_SIZE_128;
	if (texSize <= 256)
		return TEXTURE_SIZE_256;
	if (texSize <= 512)
		return TEXTURE_SIZE_512;
	return TEXTURE_SIZE_1024;
}

inline const unsigned short *apply_personal_theme(const unsigned short *palette) {
	return palette + (getFavoriteColor() * 16);
}

unique_ptr<glImage[]> ThemeTextures::loadTexture(int *textureId, const Texture &texture, unsigned int arraySize,
						 int sprW, int sprH, GL_TEXTURE_TYPE_ENUM texType) {

	// We need to delete the texture since the resource held by the unique pointer will be
	// immediately dropped when we assign it to the pointer.

	u32 texW = texture.texWidth();
	u32 texH = texture.texHeight();
	u8 paletteLength = texture.paletteLength();

	if (*textureId != 0) {
		nocashMessage("Existing texture found!?");
		d2DeleteTexture(textureId);
	}

	// One for every sprite of the picture, whatever its size, and at least as many as anyone asks for: those that it
	// does not have stay empty, and nothing is drawn for them.
	constexpr u32 Least = 16, Most = 512;
	if (sprW < 1 || sprH < 1) sprW = sprH = 16;
	const u32 across = texW / sprW, down = std::min(texH / sprH, across ? std::max<u32>(1, Most / across) : 0);
	unique_ptr<glImage[]> texturePtr = std::make_unique<glImage[]>(std::max<u32>({across * down, arraySize, Least}));

	// Load the texture here.
	// Kept: every Texture this is called with is a member loaded once and held for the menu's life.
	*textureId = d2LoadTileSetKept(texturePtr.get(),   // pointer to glImage array
				   sprW,	       // sprite width
				   sprH,	       // sprite height
				   texW,	       // bitmap width
				   down * sprH,	       // bitmap height
				   texType,	   // texture type for glTexImage2D() in videoGL.h
				   get_tex_size(texW), // sizeX for glTexImage2D() in videoGL.h
				   get_tex_size(texH), // sizeY for glTexImage2D() in videoGL.h
				   TEXGEN_OFF | GL_TEXTURE_COLOR0_TRANSPARENT, // param for glTexImage2D() in videoGL.h
				   paletteLength,	    // Length of the palette to use (16 colors)
				   (u16 *)texture.palette(), // Load our 16 color tiles palette
				   (u8 *)texture.texture()   // image data generated by GRIT
	);
	return texturePtr;
}

void ThemeTextures::reloadPalDialogBox() {
	if (ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL) return;
#ifdef HG_PAINTED
	glBindTexture(0, dialogboxTexID);
	glColorSubTableEXT(0, 0, _dialogBoxTexture->paletteLength(), 0, 0, _dialogBoxTexture->palette());
	if (ms().theme != TWLSettings::ETheme3DS) {
		glBindTexture(0, cornerButtonTexID);
		glColorSubTableEXT(0, 0, 16, 0, 0, _cornerButtonTexture->palette());
	}
#else
	d2TexPalette(dialogboxTexID, _dialogBoxTexture->paletteLength(), _dialogBoxTexture->palette());
	if (ms().theme != TWLSettings::ETheme3DS) d2TexPalette(cornerButtonTexID, 16, _cornerButtonTexture->palette());
#endif
}

// How light a background is, 0..31, by the same 192 dots of it ground() asks. A format that has to be unpacked goes through `room`.
static int lightOf(const Texture &t, u16 *room) {
	const u16 *dots = t.texture();
	if (!dots) return 31;
	if (t.type() != TextureType::Bmp && t.type() != TextureType::Png) { t.copy(room, false); dots = room; }
	else if (t.texLength() < 256 * 192) return 31;
	u32 sum = 0;
	for (int at = 256 * 8 + 8; at < 256 * 192; at += at % 256 == 248 ? 256 * 15 + 16 : 16)
		sum += (dots[at] & 31) * 2 + (dots[at] >> 5 & 31) * 5 + (dots[at] >> 10 & 31);
	return sum / (192 * 8);
}

static u16 groundOf(const u16 *picture) { return pictureGround(picture, (colorTable ? colorTable[0x7C1F] : 0x7C1F) & 0x7FFF); }

SELDOM void ThemeTextures::loadBackgrounds() {
	// 0: Top, 1: Bottom, 2: Bottom Bubble, 3: Moving, 4: MovingLeft, 5: MovingRight

	if (ms().showPhoto && tc().renderPhoto()) {
		_backgroundTextures.emplace_back(TFN_BG_TOPPHOTOBG, TFN_BG_TOPBG, ms().theme == TWLSettings::EThemeDSi ? TFN_FALLBACK_BG_TOPPHOTOBG : TFN_FALLBACK_BG_TOPBG, Texture::Fit::Screen);
	} else {
		_backgroundTextures.emplace_back(TFN_BG_TOPBG, TFN_FALLBACK_BG_TOPBG, Texture::Fit::Screen);
	}
		
	
	if (ms().theme == TWLSettings::ETheme3DS && !sys().isRegularDS()) {
		_backgroundTextures.emplace_back(TFN_BG_BOTTOMBG, TFN_FALLBACK_BG_BOTTOMBG, Texture::Fit::Screen);
		_backgroundTextures.emplace_back(TFN_BG_BOTTOMBUBBLEBG, TFN_FALLBACK_BG_BOTTOMBUBBLEBG, Texture::Fit::Screen);
		return;
	}

	if (ms().theme == TWLSettings::ETheme3DS && sys().isRegularDS()) {
		_backgroundTextures.emplace_back(TFN_BG_BOTTOMBG_DS, TFN_FALLBACK_BG_BOTTOMBG_DS, Texture::Fit::Screen);
		_backgroundTextures.emplace_back(TFN_BG_BOTTOMBUBBLEBG_DS, TFN_FALLBACK_BG_BOTTOMBUBBLEBG_DS, Texture::Fit::Screen);
		return;
	}
	// DSi Theme
	if (ms().macroMode) {
		_backgroundTextures.emplace_back(TFN_BG_BOTTOMBG_MACRO, TFN_BG_BOTTOMBG, TFN_FALLBACK_BG_BOTTOMBG, Texture::Fit::Screen);
		_backgroundTextures.emplace_back(TFN_BG_BOTTOMBUBBLEBG_MACRO, TFN_BG_BOTTOMBUBBLEBG, TFN_FALLBACK_BG_BOTTOMBUBBLEBG_MACRO, Texture::Fit::Screen);
		if (ms().theme == TWLSettings::EThemeDSi) _backgroundTextures.emplace_back(TFN_BG_BOTTOMMOVINGBG_MACRO, TFN_BG_BOTTOMMOVINGBG, TFN_FALLBACK_BG_BOTTOMMOVINGBG, Texture::Fit::Screen);
	} else {
		_backgroundTextures.emplace_back(TFN_BG_BOTTOMBG, TFN_FALLBACK_BG_BOTTOMBG, Texture::Fit::Screen);
		_backgroundTextures.emplace_back(TFN_BG_BOTTOMBUBBLEBG, TFN_FALLBACK_BG_BOTTOMBUBBLEBG, Texture::Fit::Screen);
		if (ms().theme == TWLSettings::EThemeDSi) _backgroundTextures.emplace_back(TFN_BG_BOTTOMMOVINGBG, TFN_FALLBACK_BG_BOTTOMMOVINGBG, Texture::Fit::Screen);
	}
	
    if (ms().theme == TWLSettings::EThemeDSi && !ms().macroMode) {
        tc().groundIsDark(lightOf(_backgroundTextures[0], _bgMainBuffer) + lightOf(_backgroundTextures[1], _bgMainBuffer) < 27);
        _backgroundTextures[3].copy(_bgMainBuffer, false); // carry's own bottom background
        packedGround[1] = groundOf(_bgMainBuffer);         // the same ground as the row's, but for the bubble's place
        navFxTheme(_bgMainBuffer);
    }
}

#ifndef HOME_GUEST
// Another theme in the running menu (themeLive.cpp): everything that was made from this one goes, as if none had been loaded yet.
// Nothing may draw meanwhile (graphicsTexturesRest): a picture's store may point into the dots that are freed here.
static void pagersForget();
void ThemeTextures::releaseAll() {
	for (int *id : {
	      &bubbleTexID, &bipsTexID, &scrollwindowTexID, &buttonarrowTexID, &movingarrowTexID, &launchdotTexID,
	      &startTexID, &startbrdTexID, &settingsTexID, &manualTexID, &boxfullTexID, &folderCardsTexID,
	      &boxemptyTexID, &folderTexID, &cornerButtonTexID, &smallCartTexID, &progressTexID, &dialogboxTexID,
	      &wirelessiconTexID, &folderStartbrdTexID})
		if (*id) d2DeleteTexture(id);
	for (unique_ptr<glImage[]> *image : {
	      &_progressImage, &_dialogboxImage, &_bipsImage, &_scrollwindowImage, &_buttonarrowImage, &_movingarrowImage,
	      &_launchdotImage, &_startImage, &_startbrdImage, &_settingsImage, &_manualImage, &_boxfullImage,
	      &_folderCardsImage, &_boxemptyImage, &_folderImage, &_folderStartbrdImage, &_cornerButtonImage, &_smallCartImage,
	      &_wirelessIcons, &_bubbleImage})
		image->reset();
	for (unique_ptr<Texture> *texture : {
	      &_bipsTexture, &_boxTexture, &_bubbleTexture, &_buttonArrowTexture, &_cornerButtonTexture, &_dialogBoxTexture,
	      &_folderTexture, &_launchDotTexture, &_movingArrowTexture, &_progressTexture, &_scrollWindowTexture, &_smallCartTexture,
	      &_startBorderTexture, &_startTextTexture, &_wirelessIconsTexture, &_settingsIconTexture, &_manualIconTexture, &_boxFullTexture,
	      &_boxEmptyTexture, &_iconGBTexture, &_iconGBATexture, &_iconGBAModeTexture, &_iconGGTexture, &_iconMDTexture,
	      &_iconNESTexture, &_iconSGTexture, &_iconSMSTexture, &_iconSNESTexture, &_iconPLGTexture, &_iconA26Texture,
	      &_iconCOLTexture, &_iconM5Texture, &_iconINTTexture, &_iconPCETexture, &_iconWSTexture, &_iconNGPTexture,
	      &_iconCPCTexture, &_iconVIDTexture, &_iconIMGTexture, &_iconMSXTexture, &_iconMINITexture, &_iconHBTexture,
	      &_iconUnknownTexture, &_volume0Texture, &_volume1Texture, &_volume2Texture, &_volume3Texture, &_volume4Texture,
	      &_battery0Texture, &_battery1Texture, &_battery2Texture, &_battery3Texture, &_battery4Texture, &_batterychargeTexture,
	      &_batterychargeblinkTexture, &_batteryfullTexture, &_batteryfullDSTexture, &_batterylowTexture, &_leftShoulderTexture, &_rightShoulderTexture,
	      &_leftShoulderGreyedTexture, &_rightShoulderGreyedTexture})
		texture->reset();
	_backgroundTextures.clear();
	_dateTimeFont.reset();
	_usernameFont.reset();
	_contextualStartLoaded = _folderShellLoaded = _folderCardsLoaded = false;
	_tileShade = 0; _tileFace = {8, 4, 56, 52}; _frameOpen = {-1, -1, -1, -1}; _pits = 0;
	_frameIsTile = _sheetGoesOn = _sheetWoven = false;
	_topKept = topBorderBufferLoaded = objectPhotoHidden = false;
	objectBorderBuffer.reset();
	clockInkReady = nameInkReady = clockLettersOwn = false;
	clockLead = -1;
	statusBackdropLight = 155; navigationBackdropLight = 0;
	_cachedBatteryLevel = -1; _profileNameLoaded = false;
	_previousDateWidth = _previousTimeWidth = 0;
	pagersForget();
	resetGameCaseBackdrop();
}
#endif

#ifndef HOME_GUEST
bool ThemeTextures::mainColourAdd(ThemeColour &c, const Texture &picture) {
	u16 *const dots = static_cast<u16 *>(themePackTry(BG_BUFFER_PIXELCOUNT * sizeof(u16)));   // nothing gives way for it
	if (!dots) return false;
	toncset(dots, 0, BG_BUFFER_PIXELCOUNT * sizeof(u16));               // a smaller picture says as much as it has
	picture.copy(dots, false);
	c.add(dots, (colorTable ? colorTable[0x7C1F] : 0x7C1F) & 0x7FFF);
	free(dots);
	return true;
}
u16 ThemeTextures::mainColour() const {
	ThemeColour c;
	return _backgroundTextures.size() >= 2 && mainColourAdd(c, _backgroundTextures[0]) && mainColourAdd(c, _backgroundTextures[1]) ? c.colour() : 0;
}
#endif

bool ThemeTextures::ground(u16 two[2]) const {
	for (int i = 0; i < 2; ++i) {
		if (_backgroundTextures.size() < 2) return false;
		const Texture &t = _backgroundTextures[i];
		if ((i == 0 && _topKept) || (t.type() != TextureType::Bmp && t.type() != TextureType::Png)) two[i] = packedGround[i];
		else if (t.texture() && t.texLength() >= 256 * 192) two[i] = groundOf(t.texture());
		else return false;
		if (!(two[i] & 0x8000)) return false;
	}
	return true;
}

SELDOM void ThemeTextures::loadHBTheme() {	
	logPrint("tex().loadHBTheme()\n");

	// iprintf("tex().loadBackgrounds()\n");
	loadBackgrounds();
	// iprintf("tex().loadUITextures()\n");
	loadUITextures();

	// iprintf("tex().loadVolumeTextures()\n");
	loadVolumeTextures();
	// iprintf("tex().loadBatteryTextures()\n");
	loadBatteryTextures();

	_boxFullTexture = std::make_unique<Texture>(TFN_GRF_BOX_FULL, TFN_FALLBACK_GRF_BOX_FULL, Texture::Fit::Sheet);
	_boxEmptyTexture = std::make_unique<Texture>(TFN_GRF_BOX_EMPTY, TFN_FALLBACK_GRF_BOX_EMPTY, Texture::Fit::Sheet);
	_cornerButtonTexture = std::make_unique<Texture>(TFN_GRF_CORNERBUTTON, TFN_FALLBACK_GRF_CORNERBUTTON, Texture::Fit::Sheet);

	_folderTexture = std::make_unique<Texture>(TFN_GRF_FOLDER, TFN_FALLBACK_GRF_FOLDER, Texture::Fit::Sheet);
	_progressTexture = std::make_unique<Texture>(TFN_GRF_PROGRESS, TFN_FALLBACK_GRF_PROGRESS, Texture::Fit::Sheet);

	_progressTexture = std::make_unique<Texture>(TFN_GRF_PROGRESS, TFN_FALLBACK_GRF_PROGRESS, Texture::Fit::Sheet);
	_smallCartTexture = std::make_unique<Texture>(TFN_GRF_SMALL_CART, TFN_FALLBACK_GRF_SMALL_CART, Texture::Fit::Sheet);
	_wirelessIconsTexture = std::make_unique<Texture>(TFN_GRF_WIRELESSICONS, TFN_FALLBACK_GRF_WIRELESSICONS, Texture::Fit::Sheet);
	_settingsIconTexture = std::make_unique<Texture>(TFN_GRF_ICON_SETTINGS, TFN_FALLBACK_GRF_ICON_SETTINGS, Texture::Fit::Sheet);
	_manualIconTexture = std::make_unique<Texture>(TFN_GRF_ICON_MANUAL, TFN_FALLBACK_GRF_ICON_MANUAL, Texture::Fit::Sheet);

	
	// iprintf("tex().loadSettingsImage(*_settingsIconTexture)\n");
	loadSettingsImage(*_settingsIconTexture);

	// iprintf("tex().loadBoxfullImage(*_boxFullTexture)\n");
	loadBoxfullImage(*_boxFullTexture);
	// iprintf("tex().loadBoxEmptyImage(*_boxFullTexture)\n");
	loadBoxemptyImage(*_boxEmptyTexture);

	// iprintf("tex().loadManualImage(*_manualIconTexture)\n");
	loadManualImage(*_manualIconTexture);
	// iprintf("tex().loadCornerButtonImage(*_cornerButtonTexture, (32 / 16) * (32 / 32), 32, 32)\n");
	loadCornerButtonImage(*_cornerButtonTexture, (32 / 16) * (32 / 32), 32, 32);
	// iprintf("tex().loadSmallCartImage(*_smallCartTexture)\n");
	loadSmallCartImage(*_smallCartTexture);
	// iprintf("tex().loadFolderImage(*_folderTexture)\n");
	loadFolderImage(*_folderTexture);
	
	// iprintf("tex().loadProgressImage(*_progressTexture)\n");
	loadProgressImage(*_progressTexture);
	// iprintf("tex().loadWirelessIcons(*_wirelessIconsTexture)\n");
	loadWirelessIcons(*_wirelessIconsTexture);
	
}

SELDOM void ThemeTextures::loadSaturnTheme() {	
	logPrint("tex().loadSaturnTheme()\n");

	loadBackgrounds();
	loadUITextures();

	loadVolumeTextures();
	loadBatteryTextures();

	_boxFullTexture = std::make_unique<Texture>(TFN_GRF_BOX_FULL, TFN_FALLBACK_GRF_BOX_FULL, Texture::Fit::Sheet);
	_boxEmptyTexture = std::make_unique<Texture>(TFN_GRF_BOX_EMPTY, TFN_FALLBACK_GRF_BOX_EMPTY, Texture::Fit::Sheet);
	_cornerButtonTexture = std::make_unique<Texture>(TFN_GRF_CORNERBUTTON, TFN_FALLBACK_GRF_CORNERBUTTON, Texture::Fit::Sheet);

	_folderTexture = std::make_unique<Texture>(TFN_GRF_FOLDER, TFN_FALLBACK_GRF_FOLDER, Texture::Fit::Sheet);

	_progressTexture = std::make_unique<Texture>(TFN_GRF_PROGRESS, TFN_FALLBACK_GRF_PROGRESS, Texture::Fit::Sheet);
	_smallCartTexture = std::make_unique<Texture>(TFN_GRF_SMALL_CART, TFN_FALLBACK_GRF_SMALL_CART, Texture::Fit::Sheet);
	_wirelessIconsTexture = std::make_unique<Texture>(TFN_GRF_WIRELESSICONS, TFN_FALLBACK_GRF_WIRELESSICONS, Texture::Fit::Sheet);
	_settingsIconTexture = std::make_unique<Texture>(TFN_GRF_ICON_SETTINGS, TFN_FALLBACK_GRF_ICON_SETTINGS, Texture::Fit::Sheet);
	_manualIconTexture = std::make_unique<Texture>(TFN_GRF_ICON_MANUAL, TFN_FALLBACK_GRF_ICON_MANUAL, Texture::Fit::Sheet);

	loadSettingsImage(*_settingsIconTexture);

	loadBoxfullImage(*_boxFullTexture);
	loadBoxemptyImage(*_boxEmptyTexture);

	loadManualImage(*_manualIconTexture);
	loadCornerButtonImage(*_cornerButtonTexture, (32 / 16) * (32 / 32), 32, 32);
	loadSmallCartImage(*_smallCartTexture);
	loadFolderImage(*_folderTexture);

	loadProgressImage(*_progressTexture);
	loadWirelessIcons(*_wirelessIconsTexture);
}

SELDOM void ThemeTextures::load3DSTheme() {
	logPrint("tex().load3DSTheme()\n");

	loadBackgrounds();
	loadUITextures();

	loadVolumeTextures();
	loadBatteryTextures();

	_bubbleTexture = std::make_unique<Texture>(TFN_GRF_BUBBLE, TFN_FALLBACK_GRF_BUBBLE, Texture::Fit::Sheet);
	_settingsIconTexture = std::make_unique<Texture>(TFN_GRF_ICON_SETTINGS, TFN_FALLBACK_GRF_ICON_SETTINGS, Texture::Fit::Sheet);

	_boxFullTexture = std::make_unique<Texture>(TFN_GRF_BOX_FULL, TFN_FALLBACK_GRF_BOX_FULL, Texture::Fit::Sheet);
	_boxEmptyTexture = std::make_unique<Texture>(TFN_GRF_BOX_EMPTY, TFN_FALLBACK_GRF_BOX_EMPTY, Texture::Fit::Sheet);
	_folderTexture = std::make_unique<Texture>(TFN_GRF_FOLDER, TFN_FALLBACK_GRF_FOLDER, Texture::Fit::Sheet);
	_progressTexture = std::make_unique<Texture>(TFN_GRF_PROGRESS, TFN_FALLBACK_GRF_PROGRESS, Texture::Fit::Sheet);

	_smallCartTexture = std::make_unique<Texture>(TFN_GRF_SMALL_CART, TFN_FALLBACK_GRF_SMALL_CART, Texture::Fit::Sheet);
	_wirelessIconsTexture = std::make_unique<Texture>(TFN_GRF_WIRELESSICONS, TFN_FALLBACK_GRF_WIRELESSICONS, Texture::Fit::Sheet);
	_startBorderTexture = std::make_unique<Texture>(TFN_GRF_CURSOR, TFN_FALLBACK_GRF_CURSOR, Texture::Fit::Sheet);
	_dialogBoxTexture = std::make_unique<Texture>(TFN_GRF_DIALOGBOX, TFN_FALLBACK_GRF_DIALOGBOX, Texture::Fit::Page);

	applyUserPaletteToAllGrfTextures();

	loadBubbleImage(*_bubbleTexture, tc().bubbleTipSpriteW(), tc().bubbleTipSpriteH());
	loadSettingsImage(*_settingsIconTexture);

	loadBoxfullImage(*_boxFullTexture);
	loadBoxemptyImage(*_boxEmptyTexture);
	loadFolderImage(*_folderTexture);

	loadSmallCartImage(*_smallCartTexture);
	loadStartbrdImage(*_startBorderTexture, tc().startBorderSpriteH());
	loadDialogboxImage(*_dialogBoxTexture);
	loadProgressImage(*_progressTexture);
	loadWirelessIcons(*_wirelessIconsTexture);
}

SELDOM void ThemeTextures::loadDSiTheme() {	
	logPrint("tex().loadDSiTheme()\n");

	//iprintf("loadBackgrounds()\n");
	loadBackgrounds();
	//iprintf("loadUITextures()\n");
	loadUITextures();

	//iprintf("loadVolumeTextures()\n");
	loadVolumeTextures();
	//iprintf("loadBatteryTextures()\n");
	loadBatteryTextures();

	_bipsTexture = std::make_unique<Texture>(TFN_GRF_BIPS, TFN_FALLBACK_GRF_BIPS, Texture::Fit::Sheet);
	_boxTexture = std::make_unique<Texture>(TFN_GRF_BOX, TFN_FALLBACK_GRF_BOX, Texture::Fit::Sheet);
	_bubbleTexture = std::make_unique<Texture>(TFN_GRF_BUBBLE, TFN_FALLBACK_GRF_BUBBLE, Texture::Fit::Sheet);
	_buttonArrowTexture = std::make_unique<Texture>(TFN_GRF_BUTTON_ARROW, TFN_FALLBACK_GRF_BUTTON_ARROW, Texture::Fit::Sheet);
	_cornerButtonTexture = std::make_unique<Texture>(TFN_GRF_CORNERBUTTON, TFN_FALLBACK_GRF_CORNERBUTTON, Texture::Fit::Sheet);

	_dialogBoxTexture = std::make_unique<Texture>(TFN_GRF_DIALOGBOX, TFN_FALLBACK_GRF_DIALOGBOX, Texture::Fit::Page);

	_folderTexture = std::make_unique<Texture>(TFN_GRF_FOLDER, TFN_FALLBACK_GRF_FOLDER, Texture::Fit::Sheet);
	_launchDotTexture = std::make_unique<Texture>(TFN_GRF_LAUNCH_DOT, TFN_FALLBACK_GRF_LAUNCH_DOT, Texture::Fit::Sheet);
	_movingArrowTexture = std::make_unique<Texture>(TFN_GRF_MOVING_ARROW, TFN_FALLBACK_GRF_MOVING_ARROW, Texture::Fit::Sheet);

	_progressTexture = std::make_unique<Texture>(TFN_GRF_PROGRESS, TFN_FALLBACK_GRF_PROGRESS, Texture::Fit::Sheet);
	_scrollWindowTexture = std::make_unique<Texture>(TFN_GRF_SCROLL_WINDOW, TFN_FALLBACK_GRF_SCROLL_WINDOW, Texture::Fit::Sheet);
	_smallCartTexture = std::make_unique<Texture>(TFN_GRF_SMALL_CART, TFN_FALLBACK_GRF_SMALL_CART, Texture::Fit::Sheet);
	_startBorderTexture = std::make_unique<Texture>(TFN_GRF_START_BORDER, TFN_FALLBACK_GRF_START_BORDER, Texture::Fit::Sheet);
	_startTextTexture = std::make_unique<Texture>(TFN_GRF_START_TEXT, TFN_FALLBACK_GRF_START_TEXT, Texture::Fit::Sheet);
	_wirelessIconsTexture = std::make_unique<Texture>(TFN_GRF_WIRELESSICONS, TFN_FALLBACK_GRF_WIRELESSICONS, Texture::Fit::Sheet);
	_settingsIconTexture = std::make_unique<Texture>(TFN_GRF_ICON_SETTINGS, TFN_FALLBACK_GRF_ICON_SETTINGS, Texture::Fit::Sheet);
	_manualIconTexture = std::make_unique<Texture>(TFN_GRF_ICON_MANUAL, TFN_FALLBACK_GRF_ICON_MANUAL, Texture::Fit::Sheet);

	// Apply the DSi palette shifts
	applyUserPaletteToAllGrfTextures();
#ifndef HOME_GUEST
	themeLiveUnseen();                  // until here all of it is in main memory; from here on it goes to the screens'
#endif

	//iprintf("loadBipsImage(*_bipsTexture)\n");
	loadBipsImage(*_bipsTexture);

	//iprintf("loadBubbleImage(*_bubbleTexture, tc().bubbleTipSpriteW(), tc().bubbleTipSpriteH())\n");
	loadBubbleImage(*_bubbleTexture, tc().bubbleTipSpriteW(), tc().bubbleTipSpriteH());
	//iprintf("loadScrollwindowImage(*_scrollWindowTexture)\n");
	loadScrollwindowImage(*_scrollWindowTexture);
	//iprintf("loadSettingsImage(*_settingsIconTexture)\n");
	loadSettingsImage(*_settingsIconTexture);

	//iprintf("loadStartImage(*_startTextTexture)\n");
	loadStartImage(*_startTextTexture);
#ifdef HOME_GUEST
	// The background of a carry: Home lifts nothing (fileBrowse.cpp, carryRun). The effects' colours and START's word have been
	// taken from it by now; the picture itself (96 KB) is never shown there.
	if (_backgroundTextures.size() > 3) _backgroundTextures[3].drop();
#endif
	//iprintf("loadStartbrdImage(*_startBorderTexture, tc().startBorderSpriteH())\n");
	loadStartbrdImage(*_startBorderTexture, tc().startBorderSpriteH());

	//iprintf("loadButtonarrowImage(*_buttonArrowTexture)\n");
	loadButtonarrowImage(*_buttonArrowTexture);
	//iprintf("loadMovingarrowImage(*_movingArrowTexture)\n");
	loadMovingarrowImage(*_movingArrowTexture);
	//iprintf("loadLaunchdotImage(*_launchDotTexture)\n");
	loadLaunchdotImage(*_launchDotTexture);
	//iprintf("loadDialogboxImage(*_dialogBoxTexture)\n");
	loadDialogboxImage(*_dialogBoxTexture);

	// careful here, it's boxTexture, not boxFulltexture.
	//iprintf("loadBoxfullImage(*_boxTexture)\n");
	loadBoxfullImage(*_boxTexture);

	//iprintf("loadManualImage(*_manualIconTexture)\n");
	loadManualImage(*_manualIconTexture);
	//iprintf("loadCornerButtonImage(*_cornerButtonTexture, (32 / 16) * (32 / 32), 32, 32)\n");
	loadCornerButtonImage(*_cornerButtonTexture, (32 / 16) * (32 / 32), 32, 32);
	//iprintf("loadSmallCartImage(*_smallCartTexture)\n");
	loadSmallCartImage(*_smallCartTexture);
	//iprintf("loadFolderImage(*_folderTexture)\n");
	loadFolderImage(*_folderTexture);

	//iprintf("loadProgressImage(*_progressTexture)\n");
	loadProgressImage(*_progressTexture);
	//iprintf("loadWirelessIcons(*_wirelessIconsTexture)\n");
	loadWirelessIcons(*_wirelessIconsTexture);
}

SELDOM void ThemeTextures::loadVolumeTextures() {
	if (dsiFeatures() && !sys().i2cBricked()) {
		_volume0Texture = std::make_unique<Texture>(TFN_VOLUME0, TFN_FALLBACK_VOLUME0, Texture::Fit::Dots);
		_volume1Texture = std::make_unique<Texture>(TFN_VOLUME1, TFN_FALLBACK_VOLUME1, Texture::Fit::Dots);
		_volume2Texture = std::make_unique<Texture>(TFN_VOLUME2, TFN_FALLBACK_VOLUME2, Texture::Fit::Dots);
		_volume3Texture = std::make_unique<Texture>(TFN_VOLUME3, TFN_FALLBACK_VOLUME3, Texture::Fit::Dots);
		_volume4Texture = std::make_unique<Texture>(TFN_VOLUME4, TFN_FALLBACK_VOLUME4, Texture::Fit::Dots);
	}
}

SELDOM void ThemeTextures::loadBatteryTextures() {
	if (dsiFeatures() && !sys().i2cBricked()) {
		_batterychargeTexture = std::make_unique<Texture>(TFN_BATTERY_CHARGE, TFN_FALLBACK_BATTERY_CHARGE, Texture::Fit::Dots);
		_batterychargeblinkTexture = std::make_unique<Texture>(TFN_BATTERY_CHARGE_BLINK, TFN_FALLBACK_BATTERY_CHARGE_BLINK, Texture::Fit::Dots);
		_battery0Texture = std::make_unique<Texture>(TFN_BATTERY0, TFN_FALLBACK_BATTERY0, Texture::Fit::Dots);
		if (ms().consoleModel < 2 && ms().powerLedColor && tc().purpleBatteryAvailable()) {
			_battery1Texture = std::make_unique<Texture>(TFN_BATTERY1_PURPLE, TFN_FALLBACK_BATTERY1_PURPLE, Texture::Fit::Dots);
			_battery2Texture = std::make_unique<Texture>(TFN_BATTERY2_PURPLE, TFN_FALLBACK_BATTERY2_PURPLE, Texture::Fit::Dots);
			_battery3Texture = std::make_unique<Texture>(TFN_BATTERY3_PURPLE, TFN_FALLBACK_BATTERY3_PURPLE, Texture::Fit::Dots);
			_battery4Texture = std::make_unique<Texture>(TFN_BATTERY4_PURPLE, TFN_FALLBACK_BATTERY4_PURPLE, Texture::Fit::Dots);
		} else {
			_battery1Texture = std::make_unique<Texture>(TFN_BATTERY1, TFN_FALLBACK_BATTERY1, Texture::Fit::Dots);
			_battery2Texture = std::make_unique<Texture>(TFN_BATTERY2, TFN_FALLBACK_BATTERY2, Texture::Fit::Dots);
			_battery3Texture = std::make_unique<Texture>(TFN_BATTERY3, TFN_FALLBACK_BATTERY3, Texture::Fit::Dots);
			_battery4Texture = std::make_unique<Texture>(TFN_BATTERY4, TFN_FALLBACK_BATTERY4, Texture::Fit::Dots);
		}
	} else {
		if (sys().hasRegulableBacklight()) {
			_batterychargeTexture = std::make_unique<Texture>(TFN_BATTERY_CHARGE, TFN_FALLBACK_BATTERY_CHARGE, Texture::Fit::Dots);
			_batterychargeblinkTexture = std::make_unique<Texture>(TFN_BATTERY_CHARGE_BLINK, TFN_FALLBACK_BATTERY_CHARGE_BLINK, Texture::Fit::Dots);
		}
		_batteryfullTexture = std::make_unique<Texture>(TFN_BATTERY_FULL, TFN_FALLBACK_BATTERY_FULL, Texture::Fit::Dots);
		_batteryfullDSTexture = std::make_unique<Texture>(TFN_BATTERY_FULLDS, TFN_FALLBACK_BATTERY_FULLDS, Texture::Fit::Dots);
		_batterylowTexture = std::make_unique<Texture>(TFN_BATTERY_LOW, TFN_FALLBACK_BATTERY_LOW, Texture::Fit::Dots);
	}
}

SELDOM void ThemeTextures::loadUITextures() {
    statusGrid=StatusLayout::Grid{};
	clockLettersOwn = access((TFN_FONT_DATE_TIME).c_str(), F_OK) == 0;
	_dateTimeFont = std::make_unique<FontGraphic>((clockLettersOwn ? TFN_FONT_DATE_TIME : TFN_FALLBACK_FONT_DATE_TIME).c_str(), false);
	if (clockLettersOwn && !_dateTimeFont->whole()) {   // the theme's file is no font: the menu's own
		clockLettersOwn = false;
		_dateTimeFont = std::make_unique<FontGraphic>(TFN_FALLBACK_FONT_DATE_TIME, false);
	}
	if (access((TFN_FONT_USERNAME).c_str(), F_OK) == 0) {
		_usernameFont = std::make_unique<FontGraphic>((TFN_FONT_USERNAME).c_str(), false);
		if (!_usernameFont->whole()) _usernameFont.reset();
	}

	if (ms().theme != TWLSettings::EThemeHBL) {
		if (ms().showPhoto && tc().renderPhoto()) {
			_leftShoulderTexture = std::make_unique<Texture>(TFN_UI_LSHOULDER_PHOTO, TFN_UI_LSHOULDER, TFN_FALLBACK_UI_LSHOULDER, Texture::Fit::Dots);
			_rightShoulderTexture = std::make_unique<Texture>(TFN_UI_RSHOULDER_PHOTO, TFN_UI_RSHOULDER, TFN_FALLBACK_UI_RSHOULDER, Texture::Fit::Dots);
			_leftShoulderGreyedTexture = std::make_unique<Texture>(TFN_UI_LSHOULDER_PHOTO_GREYED, TFN_UI_LSHOULDER_GREYED, TFN_FALLBACK_UI_LSHOULDER_GREYED, Texture::Fit::Dots);
			_rightShoulderGreyedTexture = std::make_unique<Texture>(TFN_UI_RSHOULDER_PHOTO_GREYED, TFN_UI_RSHOULDER_GREYED, TFN_FALLBACK_UI_RSHOULDER_GREYED, Texture::Fit::Dots);
		} else {
			_leftShoulderTexture = std::make_unique<Texture>(TFN_UI_LSHOULDER, TFN_FALLBACK_UI_LSHOULDER, Texture::Fit::Dots);
			_rightShoulderTexture = std::make_unique<Texture>(TFN_UI_RSHOULDER, TFN_FALLBACK_UI_RSHOULDER, Texture::Fit::Dots);
			_leftShoulderGreyedTexture = std::make_unique<Texture>(TFN_UI_LSHOULDER_GREYED, TFN_FALLBACK_UI_LSHOULDER_GREYED, Texture::Fit::Dots);
			_rightShoulderGreyedTexture = std::make_unique<Texture>(TFN_UI_RSHOULDER_GREYED, TFN_FALLBACK_UI_RSHOULDER_GREYED, Texture::Fit::Dots);
		}
	}
}

void ThemeTextures::loadIconGBTexture() {
	if (_iconGBTexture) return;

	_iconGBTexture = std::make_unique<Texture>(TFN_GRF_ICON_GB, TFN_FALLBACK_GRF_ICON_GB, Texture::Fit::Icon);
	if (_iconGBTexture && tc().iconGBUserPalette()) {
		_iconGBTexture->applyUserPaletteFile(TFN_PALETTE_ICON_GB, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconGBTexture\n");
}
void ThemeTextures::loadIconGBATexture() {
	if (_iconGBATexture) return;

	_iconGBATexture = std::make_unique<Texture>(TFN_GRF_ICON_GBA, TFN_FALLBACK_GRF_ICON_GBA, Texture::Fit::Icon);
	if (_iconGBATexture && tc().iconGBAUserPalette()) {
		_iconGBATexture->applyUserPaletteFile(TFN_PALETTE_ICON_GBA, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconGBATexture\n");
	/* _iconGBAModeTexture = std::make_unique<Texture>(TFN_GRF_ICON_GBAMODE, TFN_FALLBACK_GRF_ICON_GBAMODE, Texture::Fit::Icon);
	if (_iconGBAModeTexture && tc().iconGBAModeUserPalette()) {
		_iconGBAModeTexture->applyUserPaletteFile(TFN_PALETTE_ICON_GBAMODE, effectDSiArrowButtonPalettes);
	} */
}
void ThemeTextures::loadIconGGTexture() {
	if (_iconGGTexture) return;

	_iconGGTexture = std::make_unique<Texture>(TFN_GRF_ICON_GG, TFN_FALLBACK_GRF_ICON_GG, Texture::Fit::Icon);
	if (_iconGGTexture && tc().iconGGUserPalette()) {
		_iconGGTexture->applyUserPaletteFile(TFN_PALETTE_ICON_GG, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconGGTexture\n");
}
void ThemeTextures::loadIconMDTexture() {
	if (_iconMDTexture) return;

	_iconMDTexture = std::make_unique<Texture>(TFN_GRF_ICON_MD, TFN_FALLBACK_GRF_ICON_MD, Texture::Fit::Icon);
	if (_iconMDTexture && tc().iconMDUserPalette()) {
		_iconMDTexture->applyUserPaletteFile(TFN_PALETTE_ICON_MD, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconMDTexture\n");
}
void ThemeTextures::loadIconNESTexture() {
	if (_iconNESTexture) return;

	_iconNESTexture = std::make_unique<Texture>(TFN_GRF_ICON_NES, TFN_FALLBACK_GRF_ICON_NES, Texture::Fit::Icon);
	if (_iconNESTexture && tc().iconNESUserPalette()) {
		_iconNESTexture->applyUserPaletteFile(TFN_PALETTE_ICON_NES, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconNESTexture\n");
}
void ThemeTextures::loadIconSGTexture() {
	if (_iconSGTexture) return;

	_iconSGTexture = std::make_unique<Texture>(TFN_GRF_ICON_SG, TFN_FALLBACK_GRF_ICON_SG, Texture::Fit::Icon);
	if (_iconSGTexture && tc().iconSGUserPalette()) {
		_iconSGTexture->applyUserPaletteFile(TFN_PALETTE_ICON_SG, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconSGTexture\n");
}
void ThemeTextures::loadIconSMSTexture() {
	if (_iconSMSTexture) return;

	_iconSMSTexture = std::make_unique<Texture>(TFN_GRF_ICON_SMS, TFN_FALLBACK_GRF_ICON_SMS, Texture::Fit::Icon);
	if (_iconSMSTexture && tc().iconSMSUserPalette()) {
		_iconSMSTexture->applyUserPaletteFile(TFN_PALETTE_ICON_SMS, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconSMSTexture\n");
}
void ThemeTextures::loadIconSNESTexture() {
	if (_iconSNESTexture) return;

	_iconSNESTexture = std::make_unique<Texture>(TFN_GRF_ICON_SNES, TFN_FALLBACK_GRF_ICON_SNES, Texture::Fit::Icon);
	if (_iconSNESTexture && tc().iconSNESUserPalette()) {
		_iconSNESTexture->applyUserPaletteFile(TFN_PALETTE_ICON_SNES, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconSNESTexture\n");
}
void ThemeTextures::loadIconPLGTexture() {
	if (_iconPLGTexture) return;

	_iconPLGTexture = std::make_unique<Texture>(TFN_GRF_ICON_PLG, TFN_FALLBACK_GRF_ICON_PLG, Texture::Fit::Icon);
	if (_iconPLGTexture && tc().iconPLGUserPalette()) {
		_iconPLGTexture->applyUserPaletteFile(TFN_PALETTE_ICON_PLG, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconPLGTexture\n");
}
void ThemeTextures::loadIconA26Texture() {
	if (_iconA26Texture) return;

	_iconA26Texture = std::make_unique<Texture>(TFN_GRF_ICON_A26, TFN_FALLBACK_GRF_ICON_A26, Texture::Fit::Icon);
	if (_iconA26Texture && tc().iconA26UserPalette()) {
		_iconA26Texture->applyUserPaletteFile(TFN_PALETTE_ICON_A26, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconA26Texture\n");
}
void ThemeTextures::loadIconCOLTexture() {
	if (_iconCOLTexture) return;

	_iconCOLTexture = std::make_unique<Texture>(TFN_GRF_ICON_COL, TFN_FALLBACK_GRF_ICON_COL, Texture::Fit::Icon);
	if (_iconCOLTexture && tc().iconCOLUserPalette()) {
		_iconCOLTexture->applyUserPaletteFile(TFN_PALETTE_ICON_COL, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconCOLTexture\n");
}
void ThemeTextures::loadIconM5Texture() {
	if (_iconM5Texture) return;

	_iconM5Texture = std::make_unique<Texture>(TFN_GRF_ICON_M5, TFN_FALLBACK_GRF_ICON_M5, Texture::Fit::Icon);
	if (_iconM5Texture && tc().iconM5UserPalette()) {
		_iconM5Texture->applyUserPaletteFile(TFN_PALETTE_ICON_M5, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconM5Texture\n");
}
void ThemeTextures::loadIconINTTexture() {
	if (_iconINTTexture) return;

	_iconINTTexture = std::make_unique<Texture>(TFN_GRF_ICON_INT, TFN_FALLBACK_GRF_ICON_INT, Texture::Fit::Icon);
	if (_iconINTTexture && tc().iconINTUserPalette()) {
		_iconINTTexture->applyUserPaletteFile(TFN_PALETTE_ICON_INT, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconINTTexture\n");
}
void ThemeTextures::loadIconPCETexture() {
	if (_iconPCETexture) return;

	_iconPCETexture = std::make_unique<Texture>(TFN_GRF_ICON_PCE, TFN_FALLBACK_GRF_ICON_PCE, Texture::Fit::Icon);
	if (_iconPCETexture && tc().iconPCEUserPalette()) {
		_iconPCETexture->applyUserPaletteFile(TFN_PALETTE_ICON_PCE, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconPCETexture\n");
}
void ThemeTextures::loadIconWSTexture() {
	if (_iconWSTexture) return;

	_iconWSTexture = std::make_unique<Texture>(TFN_GRF_ICON_WS, TFN_FALLBACK_GRF_ICON_WS, Texture::Fit::Icon);
	if (_iconWSTexture && tc().iconWSUserPalette()) {
		_iconWSTexture->applyUserPaletteFile(TFN_PALETTE_ICON_WS, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconWSTexture\n");
}
void ThemeTextures::loadIconNGPTexture() {
	if (_iconNGPTexture) return;

	_iconNGPTexture = std::make_unique<Texture>(TFN_GRF_ICON_NGP, TFN_FALLBACK_GRF_ICON_NGP, Texture::Fit::Icon);
	if (_iconNGPTexture && tc().iconNGPUserPalette()) {
		_iconNGPTexture->applyUserPaletteFile(TFN_PALETTE_ICON_NGP, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconNGPTexture\n");
}
void ThemeTextures::loadIconCPCTexture() {
	if (_iconCPCTexture) return;

	_iconCPCTexture = std::make_unique<Texture>(TFN_GRF_ICON_CPC, TFN_FALLBACK_GRF_ICON_CPC, Texture::Fit::Icon);
	if (_iconCPCTexture && tc().iconCPCUserPalette()) {
		_iconCPCTexture->applyUserPaletteFile(TFN_PALETTE_ICON_CPC, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconCPCTexture\n");
}
void ThemeTextures::loadIconVIDTexture() {
	if (_iconVIDTexture) return;

	_iconVIDTexture = std::make_unique<Texture>(TFN_GRF_ICON_VID, TFN_FALLBACK_GRF_ICON_VID, Texture::Fit::Icon);
	if (_iconVIDTexture && tc().iconVIDUserPalette()) {
		_iconVIDTexture->applyUserPaletteFile(TFN_PALETTE_ICON_VID, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconVIDTexture\n");
}
void ThemeTextures::loadIconIMGTexture() {
	if (_iconIMGTexture) return;

	_iconIMGTexture = std::make_unique<Texture>(TFN_GRF_ICON_IMG, TFN_FALLBACK_GRF_ICON_IMG, Texture::Fit::Icon);
	if (_iconIMGTexture && tc().iconIMGUserPalette()) {
		_iconIMGTexture->applyUserPaletteFile(TFN_PALETTE_ICON_IMG, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconIMGTexture\n");
}
void ThemeTextures::loadIconMSXTexture() {
	if (_iconMSXTexture) return;

	_iconMSXTexture = std::make_unique<Texture>(TFN_GRF_ICON_MSX, TFN_FALLBACK_GRF_ICON_MSX, Texture::Fit::Icon);
	if (_iconMSXTexture && tc().iconMSXUserPalette()) {
		_iconMSXTexture->applyUserPaletteFile(TFN_PALETTE_ICON_MSX, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconMSXTexture\n");
}
void ThemeTextures::loadIconMINITexture() {
	if (_iconMINITexture) return;

	_iconMINITexture = std::make_unique<Texture>(TFN_GRF_ICON_MINI, TFN_FALLBACK_GRF_ICON_MINI, Texture::Fit::Icon);
	if (_iconMINITexture && tc().iconMINIUserPalette()) {
		_iconMINITexture->applyUserPaletteFile(TFN_PALETTE_ICON_MINI, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconMINITexture\n");
}
void ThemeTextures::loadIconHBTexture() {
	if (_iconHBTexture) return;

	_iconHBTexture = std::make_unique<Texture>(TFN_GRF_ICON_HB, TFN_FALLBACK_GRF_ICON_HB, Texture::Fit::Icon);
	if (_iconHBTexture && tc().iconHBUserPalette()) {
		_iconHBTexture->applyUserPaletteFile(TFN_PALETTE_ICON_HB, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconHBTexture\n");
}
void ThemeTextures::loadIconUnknownTexture() {
	if (_iconUnknownTexture) return;

	_iconUnknownTexture = std::make_unique<Texture>(TFN_GRF_ICON_UNK, TFN_FALLBACK_GRF_ICON_UNK, Texture::Fit::Icon);
	if (_iconUnknownTexture && tc().iconUnknownUserPalette()) {
		_iconUnknownTexture->applyUserPaletteFile(TFN_PALETTE_ICON_UNK, effectDSiArrowButtonPalettes);
	}
	logPrint("Loaded iconUnknownTexture\n");
}
static volatile int pagerRode = -1;   // the view whose page line pagerRide() put up and nobody has drawn over
u16 *ThemeTextures::beginBgSubModify() {
	pagerRode = -1;
	stageChanged();   // whoever modifies the screen may draw on the stage: the case's next composite is a full one
	// While batching, the buffer is being composed across several draws, so
	// pulling VRAM back over it would undo the ones already done.
	if (_bgSubDeferred)
		return _bgSubBuffer;

	// The caller is about to rewrite the shadow buffer, so any commit queued
	// for the next vblank is stale - drop it. This also keeps the VBlank IRQ
	// from starting a channel-2 DMA while a main-loop commitBgSubModify() is
	// running one on the same channel.
	// A band that was composed but has NOT reached VRAM yet means the shadow is
	// newer than VRAM for those rows, and reading VRAM back over them throws
	// away an image nobody has seen. That is exactly what happened to the box
	// art swap: moving off a preview resets the volume and battery caches, so
	// the very next bgOperations() redrew them, and this read-back discarded
	// the cover that moveCursor had just composed - every single time.
	//
	// So: read back everything EXCEPT the pending band, and drop the pending
	// flag anyway. The caller's own commit sends the whole screen, so the band
	// goes out with it, and there is still never a queued IRQ commit alive
	// while a main-loop DMA is running on the same channel.
	const bool hadPending = _bgSubCommitPending;
	const int keepY0 = hadPending ? _bgSubCommitY0 : 0;
	const int keepY1 = hadPending ? _bgSubCommitY1 : 0;
	_bgSubCommitPending = false;
	_bgSubCommitUrgent = false;
	_bgSubBatchDirty = false;
	_bgSubCommitY0 = 0;
	_bgSubCommitY1 = 192;
	_bgSubCommitX0 = 0;
	_bgSubCommitX1 = 256;

	if (ms().macroMode)
		return _bgSubBuffer;

	u16* bgLoc = BG_GFX_SUB;
	if (boxArtColorDeband) {
		bgLoc = _frameBufferBot[0];
	}
	// The DMAs below write memory under the cache: nothing of the shadow may be
	// left in it (dirty, to be written back over the DMA's pixels later, or
	// clean, to be read instead of them). Band commits no longer flush the
	// shadow when de-band is on (queueBgSubCommitRect).
	DC_FlushRange(_bgSubBuffer, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	if (boxArtColorDeband) DC_FlushRange(_bgSubBuffer2, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
#ifdef HOME_GUEST_HW
#endif
	const int spans[2][2] = {{0, keepY0}, {keepY1, 192}};
	for (int i = 0; i < 2; i++) {
		const int y0 = spans[i][0], y1 = spans[i][1];
		if (y1 <= y0) continue;
		const u32 bytes = (u32)(y1 - y0) * 256 * sizeof(u16);
		// DMA0 latches sheet scroll at hardware VBlank, even during a late IRQ.
#ifdef HOME_GUEST_HW
		topGet(_bgSubBuffer + y0 * 256, y0, y1 - y0); (void)bytes; (void)bgLoc;
#else
		dmaCopyWords(3, bgLoc + y0 * 256, _bgSubBuffer + y0 * 256, bytes);
#endif
		if (boxArtColorDeband) {
			dmaCopyWords(3, _frameBufferBot[1] + y0 * 256, _bgSubBuffer2 + y0 * 256, bytes);
		}
	}
	return _bgSubBuffer;
}

void ThemeTextures::deferBgSub(bool deferred) {
	if (deferred || _bgHeld) { _bgSubDeferred = true; return; }
	if (_bgSubBatchDirty) {
		// Keep the IRQ excluded from this image until the complete batch is
		// DMA-visible. Each intermediate draw already updated the CPU shadows;
		// flushing the same full screen after every element only repeats work.
		const u32 bytes = (_bgSubCommitY1 - _bgSubCommitY0) * 256 * sizeof(u16);
		DC_FlushRange(_bgSubBuffer + _bgSubCommitY0 * 256, bytes);
		if (boxArtColorDeband)
			DC_FlushRange(_bgSubBuffer2 + _bgSubCommitY0 * 256, bytes);
		_bgSubBatchDirty = false;
		_bgSubCommitPending = true;   // publish the whole batch, once
	}
	_bgSubDeferred = false;
}

#ifndef HOME_GUEST
bool ThemeTextures::bgHold(bool still) {
	for (int i = 0; i < 4 && (_bgSubLocked || _bgSubCommitPending); ++i) swiWaitForVBlank();   // a clip that was let go gives the screen back in the next one
	if (_bgHeld || _bgSubDeferred || _bgSubLocked || ms().macroMode) return false;
	beginBgSubModify();                 // the shadow is what stands on the screen
	if (still && !d2StillTake()) return false;
	_bgHeld = _bgSubDeferred = true;
	return true;
}
void ThemeTextures::bgRelease() {
	if (!_bgHeld) return;
	const int irq = enterCriticalSection();
	_bgHeld = false;
	queueBgSubCommitRows(0, 192, true);
	_bgSubCommitUrgent = true;
	deferBgSub(false);
	_bgHoldEnds = true;
	leaveCriticalSection(irq);
	for (int i = 0; i < 60 && _bgHoldEnds; ++i) swiWaitForVBlank();
	if (_bgHoldEnds) { _bgHoldEnds = false; d2StillGo(); }
	d2StillEnd();
}
bool ThemeTextures::bgHeld() { return _bgHeld; }
#endif

void ThemeTextures::lockBgSub(bool locked) {
	_bgSubLocked = locked;
	pagerRode = -1;
	stageChanged();
	if (locked) { _bgSubCommitPending = false; _bgSubCommitUrgent = false; _bgSubBatchDirty = false; _bgSubCommitY0 = 0; _bgSubCommitY1 = 192; _bgSubCommitX0 = 0; _bgSubCommitX1 = 256; }
}

bool ThemeTextures::bgSubLocked() { return _bgSubLocked; }

void ThemeTextures::cancelBgSubCommit() {
	_bgSubCommitPending = false;
	_bgSubCommitUrgent = false;
	_bgSubBatchDirty = false;
	_bgSubCommitY0 = 0;
	_bgSubCommitY1 = 192;
	_bgSubCommitX0 = 0;
	_bgSubCommitX1 = 256;
}

void ThemeTextures::commitBgSubModify() {
	if (ms().macroMode || _bgSubLocked)
		return;
	if (_bgHeld) { queueBgSubCommitRows(0, 192, true); return; }   // both fields as they were drawn
	if (_bgSubDeferred) { queueBgSubCommit(); return; }

	u16* bgLoc = BG_GFX_SUB;
	if (boxArtColorDeband) {
		bgLoc = _frameBufferBot[0];
	}
	DC_FlushRange(_bgSubBuffer, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	if (boxArtColorDeband) {
		DC_FlushRange(_bgSubBuffer2, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	}
	while (REG_VCOUNT != 191); // Fix screen tearing
#ifdef HOME_GUEST_HW
	topPut(_bgSubBuffer, 0, 192); (void)bgLoc;
#else
	dmaCopyWords(2, _bgSubBuffer, bgLoc, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
#endif
	if (boxArtColorDeband) {
		dmaCopyWords(2, _bgSubBuffer2, _frameBufferBot[1], sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	}
}

void ThemeTextures::commitBgSubModifyAsync() {
	if (ms().macroMode || _bgSubLocked)
		return;
	if (_bgHeld) { queueBgSubCommitRows(0, 192, true); return; }   // both fields as they were drawn
	if (_bgSubDeferred) { queueBgSubCommit(); return; }

	u16* bgLoc = BG_GFX_SUB;
	if (boxArtColorDeband) {
		bgLoc = _frameBufferBot[0];
	}
	DC_FlushRange(_bgSubBuffer, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	if (boxArtColorDeband && ndmaEnabled()) {
		DC_FlushRange(_bgSubBuffer2, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	}
	while (REG_VCOUNT != 191); // Fix screen tearing
#ifdef HOME_GUEST_HW
	topPut(_bgSubBuffer, 0, 192); (void)bgLoc;
#else
	dmaCopyWordsAsynch(2, _bgSubBuffer, bgLoc, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
#endif
	if (boxArtColorDeband) {
#ifndef HOME_GUEST   // a guest has no second field and never the DSi's own block transfers
		if (ndmaEnabled()) {
			ndmaCopyWordsAsynch(2, _bgSubBuffer2, _frameBufferBot[1], sizeof(u16) * BG_BUFFER_PIXELCOUNT);
		} else
#endif
		{
			tonccpy(_frameBufferBot[1], _bgSubBuffer2, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
		}
	}
}

u16 *ThemeTextures::beginBgMainModify() {
#ifdef HG_PAINTED
	u16* bgLoc = BG_GFX;
	dmaCopyWords(3, bgLoc, _bgMainBuffer, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
#else
	d2BaseRead(_bgMainBuffer);
#endif
	/*if (ndmaEnabled()) {
		dmaCopyWords(0, _frameBuffer[1], _bgMainBuffer, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	}*/
	return _bgMainBuffer;
}

u16 *ThemeTextures::bgMainAsRead() { return _bgMainBuffer; }

void ThemeTextures::commitBgMainModify() {
#ifdef HG_PAINTED
	u16* bgLoc = BG_GFX;
	DC_FlushRange(_bgMainBuffer, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	dmaCopyWords(2, _bgMainBuffer, bgLoc, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
#else
	d2BaseWrite(_bgMainBuffer);
#endif
	/*if (ndmaEnabled()) {
		dmaCopyWords(2, _bgMainBuffer, _frameBuffer[1], sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	}*/
}

void ThemeTextures::commitBgMainModifyAsync() {
#ifdef HG_PAINTED
	u16* bgLoc = BG_GFX;
	DC_FlushRange(_bgMainBuffer, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	dmaCopyWordsAsynch(2, _bgMainBuffer, bgLoc, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
#else
	d2BaseWrite(_bgMainBuffer);
#endif
	/*if (boxArtColorDeband) {
		ndmaCopyWordsAsynch(2, _bgMainBuffer, _frameBuffer[1], sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	}*/
}

static void shadeTopBorder(u16 *buffer) {
	if (ms().theme == TWLSettings::EThemeDSi && !ms().macroMode) {
		unsigned light = 0;
		for (int y = 0; y < 24; ++y) {
			const u8 rowOpacity = 64*(24-y)*(24-y)/(24*24);
			nav_shadow_row(buffer+y*256,256,rowOpacity,0,y);
			if (y < 20) for (int x = 0; x < 256; ++x) {
			const u16 c = buffer[y*256+x];
			light += 3*(c&31)+6*((c>>5)&31)+((c>>10)&31);
			}
		}
		statusBackdropLight = light/(256*20);
		// An edge vignette shades the existing art all the way to the bezel.
		// No independent plate, sampled fill, or abrupt lower fade-out.
		const unsigned footerOpacity = nav_footer_opacity(buffer);
		unsigned footerLight = 0;
		for (int y = 146; y < 192; ++y) {
			const int t = (y-146)*256/45;
			const int opacity = footerOpacity*((t*t*(768-2*t)) >> 16)/256;
			nav_shadow_row(buffer+y*256,256,(u8)opacity,0,y);
			if (y >= 172) for (int x = 0; x < 256; ++x) {
                const u16 c = buffer[y*256+x];
                footerLight += 3*(c&31)+6*((c>>5)&31)+((c>>10)&31);
            }
		}
		navigationBackdropLight = footerLight/(256*20);
	}
}

// A skin's photo background leaves its photo window as an unpainted key colour
// (stock: magenta) for the photo to cover. Everything that repaints the top
// screen from _topBorderBuffer - the whole-screen restore when a game preview
// gives the screen back, the page strip on every redraw (its rows 172-191 cross
// the window's last eight rows), the status icons' transparent pixels - used to
// publish that key: the magenta panel and strip seen leaving a running preview
// with B (V59r, V59r2) and under "No photo." on a fresh card. So the buffer
// itself never holds the key: the window carries the resident photo on opaque
// padding, exactly as loadPhoto() puts it on screen, and photoChanged() keeps
// it in step. The photo is drawn unshaded on screen, so it goes in after the
// shading.
static void fillTopBorderPhotoWindow() {
	if (ms().macroMode || !ms().showPhoto || !tc().renderPhoto()) return;
	extern uint photoWidth, photoHeight;
	photo_window_fill(_topBorderBuffer, _photoBuffer, photoWidth, photoHeight);
}

// A theme whose plain top picture carries the photo window's key itself (it has
// no top_photo of its own): without a photo there, the window is the padding.
static void clearPhotoWindowKey(u16 *buffer) {
	if (!ms().macroMode) photo_window_clear_key(buffer, colorTable ? colorTable[0x7C1F] | BIT(15) : 0xFC1F);
}

void ThemeTextures::loadTopBorderBuffer() {
	if (topBorderBufferLoaded) return;
	_backgroundTextures[ms().macroMode].copy(_topBorderBuffer, false);
	const Texture &top = _backgroundTextures[0];   // the picture as it is read: its colour before anything is painted into it
	if (!ms().macroMode && ((top.type() != TextureType::Bmp && top.type() != TextureType::Png) || top.texLength() >= 256 * 192))
		packedGround[0] = groundOf(_topBorderBuffer);
	clearPhotoWindowKey(_topBorderBuffer);
	shadeTopBorder(_topBorderBuffer);
	clockInkReady = nameInkReady = false;
	clockLead = -1;
	fillTopBorderPhotoWindow();
	topBorderBufferLoaded = true;
	// From here on every reader of the top background takes this buffer: the picture as it was read (96 KB) has no reader left
	// but ground(), and its answer is kept (packedGround).
	if (ms().theme == TWLSettings::EThemeDSi && !ms().macroMode) {
		_topKept = true;
		_backgroundTextures[0].drop();
	}
}

void ThemeTextures::photoChanged() {
	if (topBorderBufferLoaded) fillTopBorderPhotoWindow();
}

bool ThemeTextures::photoWindowShowsPhoto() { return !objectPhotoHidden; }

// The photo window is a different theme asset, not an object backdrop. Keep
// its unpainted key colour and the user's photo out of the entire object stage.
void ThemeTextures::loadPlainTop() {
    if (objectBorderBuffer || !ms().showPhoto || !tc().renderPhoto()) return;
    objectBorderBuffer.reset(new (std::nothrow) u16[BG_BUFFER_PIXELCOUNT]());   // black, where the card does not give the picture
    if (!objectBorderBuffer) return;
    Texture background(TFN_BG_TOPBG, TFN_FALLBACK_BG_TOPBG, Texture::Fit::Screen);
    background.copy(objectBorderBuffer.get(), false);
    objectBorderRaw = true;
}
const u16 *ThemeTextures::objectTopBorder() {
    loadTopBorderBuffer();
    if (!ms().showPhoto || !tc().renderPhoto()) return _topBorderBuffer;
    if (!objectBorderBuffer || objectBorderRaw) {
        loadPlainTop();
        if (!objectBorderBuffer) {
            navLogNote("object: no memory for photo-free backdrop");
            return _topBorderBuffer;
        }
        objectBorderRaw = false;
        clearPhotoWindowKey(objectBorderBuffer.get());
        shadeTopBorder(objectBorderBuffer.get());
    }
    return objectBorderBuffer.get();
}

static u16 statusTextColor(int pixel, const u16 *palette) {
	const u16 primary = palette[(pixel & ~3)+3];
	const int light = 3*(primary&31)+6*((primary>>5)&31)+((primary>>10)&31);
	if (ms().theme == TWLSettings::EThemeDSi && !ms().macroMode && (pixel & 3) == 3 && abs(light-statusBackdropLight) < 100)
		return statusBackdropLight < 155 ? RGB15(30,30,31)|BIT(15) : RGB15(3,4,5)|BIT(15);
	return palette[pixel];
}

// Measure the font box from fixed capitals/digits, never the current name's
// ascenders/descenders. Horizontal clock extents use a fixed digit skeleton.
static StatusLayout::Box statusFontBox(FontGraphic *font,std::u16string_view probe) {
    memset(FontGraphic::textBuf[1],0,256*font->height());
    font->print(0,0,true,probe,Alignment::left,FontPalette::name);
    int l=256,r=-1,t=24,b=-1;const int width=std::min(256,font->calcWidth(probe));
    for(int y=0;y<font->height();++y)for(int x=0;x<width;++x)
        if(FontGraphic::textBuf[1][y*256+x]){l=std::min(l,x);r=std::max(r,x);t=std::min(t,y);b=std::max(b,y);}
    if(r<l)return {0,0,0,0};
    return {l,t,r-l+1,b-t+1};
}
static std::u16string statusClockSkeleton(std::string_view text) {
    auto s=FontGraphic::utf8to16(text);
    for(auto &c:s)if((c>=u'0'&&c<=u'9')||c==u' ')c=u'8';
    return s;
}
// Round 4: digit positions belong to cells, never to the run's outer ink.
// Preserve each glyph's pixels and centre its ink in the widest digit advance.
// Punctuation keeps its own advance, including the colon's hidden phase.
static int statusClockDigitAdvance(FontGraphic *font) {
    int cell=0;
    for(char16_t c=u'0';c<=u'9';++c)cell=std::max(cell,font->calcWidth(std::u16string_view(&c,1)));
    return cell;
}
static int statusClockWidth(FontGraphic *font,std::u16string_view text) {
    const int digit=statusClockDigitAdvance(font);int width=0;
    for(char16_t c:text)width+=((c>=u'0'&&c<=u'9')||c==u' ')?digit:font->calcWidth(std::u16string_view(&c,1));
    return width;
}
// Centred in its cell, a figure whose letter has an empty column at the left can start one dot before the word; the font does
// not draw a letter that starts off its page, so the first figure was missing. The whole word starts that much further in,
// the same for every figure, so nothing moves when the minute changes.
static int statusClockLead(FontGraphic *font) {
    if(clockLead>=0)return clockLead;
    const int digit=statusClockDigitAdvance(font);int lead=0;
    for(char16_t c=u'0';c<=u'9';++c){int left=0;const int ink=font->calcInkWidth(std::u16string_view(&c,1),&left);lead=std::max(lead,left-(digit-ink)/2);}
    return clockLead=lead;
}
static int statusClockPrint(FontGraphic *font,std::u16string_view text,FontPalette palette) {
    const int digit=statusClockDigitAdvance(font);int x=statusClockLead(font);
    for(char16_t c:text){
        const std::u16string_view glyph(&c,1);
        const int cell=((c>=u'0'&&c<=u'9')||c==u' ')?digit:font->calcWidth(glyph);
        if(c!=u' ' && (c!=u':' || showColon)){
            int left=0;const int ink=font->calcInkWidth(glyph,&left);
            font->print(x+(cell-ink)/2-left,0,true,glyph,Alignment::left,palette);
        }
        x+=cell;
    }
    return x;
}
static StatusLayout::Box statusClockBox(FontGraphic *font,std::string_view text) {
    const auto skeleton=statusClockSkeleton(text);
    auto box=statusFontBox(font,skeleton);
    box.left=0;box.width=statusClockWidth(font,skeleton);
    return box;
}
static bool statusOwnPlace() {
    auto away=[](int at,int usual,int most){return abs(at-usual)>most;};
    const int d=tc().dateRenderX(),t=tc().timeRenderX(),b=tc().batteryRenderX(),y=tc().timeRenderY(),by=tc().batteryRenderY();
    if(!NAV_STATUS_INK || d<0 || d>240 || t<0 || t>240 || b<19 || b>248 || y<0 || y>12 || by<0 || by>12)return false;
    return away(d,162,16) || away(t,200,16) || away(b,235,10);
}
// A theme that puts the name off the screen does not show it.
static bool statusNameShown() {
    return !NAV_STATUS_INK || (tc().usernameRenderY()>-8 && tc().usernameRenderY()<SCREEN_HEIGHT && tc().usernameRenderXDS()<SCREEN_WIDTH);
}
// The ink of the clock (date and time together) and of the name, from the picture
// they really stand on. The word to be drawn is in textBuf[1].
static void statusGroundAdd(NavInkGround &g,int x0,int y0,int w,int h) {
    for(int y=std::max(0,y0);y<std::min(24,y0+h);++y)for(int x=std::max(0,x0);x<std::min(256,x0+w);++x)nav_ink_ground_add(&g,_topBorderBuffer[y*256+x]);
}
static const NavStatusInk &statusClockInk(int width,int height) {
    if(clockInkReady)return clockInk;
    NavInkGround g={};
    statusGroundAdd(g,statusGrid.dateX,statusGrid.clockY+statusGrid.date.top,statusGrid.date.width,statusGrid.date.height);
    statusGroundAdd(g,statusGrid.timeX,statusGrid.clockY+statusGrid.time.top,statusGrid.time.width,statusGrid.time.height);
    int inner=0,outer=0;nav_ink_closed(FontGraphic::textBuf[1],256,width,height,&inner,&outer);
    clockInk=nav_status_ink(BG_PALETTE+4*(int)FontPalette::dateTime,inner,outer,!tc().useAlphaBlend(),clockLettersOwn,&g);clockInkReady=true;
    return clockInk;
}
static const NavStatusInk &statusNameInk(int width,int height) {
    if(nameInkReady)return nameInk;
    NavInkGround g={};
    statusGroundAdd(g,statusGrid.nameX,statusGrid.nameY+statusGrid.name.top,width,statusGrid.name.height);
    int inner=0,outer=0;nav_ink_closed(FontGraphic::textBuf[1],256,width,height,&inner,&outer);
    nameInk=nav_status_ink(nameLevels,inner,outer,!tc().usernameEdgeAlpha() || !tc().useAlphaBlend(),0,&g);nameInkReady=true;
    return nameInk;
}
static void statusMeasureGrid(FontGraphic *name,FontGraphic *clock,const Texture *battery,
                              std::u16string_view profile,std::string_view date,std::string_view time) {
    if(statusGrid.ready)return;
    statusGrid.name=statusFontBox(name,u"H0");
    const auto nameInk=statusFontBox(name,profile);statusGrid.name.left=nameInk.left;
    statusGrid.date=statusClockBox(clock,date);
    statusGrid.time=statusClockBox(clock,time);
    statusGrid.dateTimeGap=StatusLayout::clockGap(clock->calcWidth(u" "));
    int l=256,r=-1,t=24,b=-1;
    for(unsigned y=0;y<battery->texHeight();++y)for(unsigned x=0;x<battery->texWidth();++x)
        if(battery->texture()[y*battery->texWidth()+x]&BIT(15)){l=std::min(l,int(x));r=std::max(r,int(x));t=std::min(t,int(y));b=std::max(b,int(y));}
    statusGrid.battery={l,t,r-l+1,b-t+1};statusGrid.place(navHookBarWidth());
    // A theme that puts clock and battery in a place of its own (a plate painted
    // into its picture) has them there. The menu's own grid is for the themes
    // that leave them where every theme has them, give or take a few dots.
    if(statusOwnPlace()) {
        statusGrid.dateX=tc().dateRenderX();statusGrid.timeX=tc().timeRenderX();statusGrid.clockY=tc().timeRenderY();
        statusGrid.batteryX=tc().batteryRenderX()+l;statusGrid.batteryY=std::max(0,tc().batteryRenderY()+t);
        const int item=navHookBarWidth();   // something of a hook's own (common/navHooks.h), usually nothing
        statusGrid.itemX=item?statusGrid.batteryX-StatusLayout::GroupGap-item:statusGrid.batteryX;
        // No room for it beside the battery: at the left, where the name would be, or not at all.
        if(item && statusGrid.itemX<std::max(statusGrid.dateX+statusGrid.date.width,statusGrid.timeX+statusGrid.time.width)+2)
            statusGrid.itemX=!statusNameShown() && std::min(statusGrid.dateX,statusGrid.timeX)>=StatusLayout::Margin+item+2 ? StatusLayout::Margin : -1;
    }
}

void ThemeTextures::prepareStatusBar(bool overPreview,bool forRestore) {
    using NavReveal::Rect;
    extern FontGraphic *compactFont;
    static u32 lastFrame = ~0u;
    // forRestore: restoreTopScreen() is handing the top screen back from a
    // preview. The band has to be composed NOW, while that composite is still
    // deferred, or it can only be composed by the next main-loop pass and
    // reaches the screen a frame or more after the rest of the top screen. So
    // the once-per-vblank guard may not stop it.
    if(!forRestore && lastFrame==vblankCount) return;
    lastFrame=vblankCount;
    const bool supported=ms().theme==TWLSettings::EThemeDSi && !ms().macroMode;
    // What the HUD core must know (navHudLayer.h): whether the menu owns the top
    // screen with its bar - also in the composite a restore hands back.
    static unsigned generation=~0u;
    if(generation!=hudLayerGeneration()) {generation=hudLayerGeneration();barTold=true;barLandRequest=0;}
    const bool inBar=!overPreview || forRestore;
    if(inBar && !barTold) {barTold=true;barLandRequest=forRestore ? 2 : 1;hudLayerPending(HudPendStatus);}
    if(!inBar && barTold) {barTold=false;barLandRequest=0;HudEvent e;hudLayerPost(*hudEvState(&e,HUD_EV_BAR,0));}
    if(!barNamePaletteValid || !compactFont || !dateTimeFont()) return;
    loadTopBorderBuffer();
    const bool dsi=dsiFeatures() && !sys().i2cBricked();
    // The speaker is not in the bar any more (it is its own HUD), so the name takes
    // the position the theme itself gives a console with no volume icon.
    int profileX=dsi && ms().macroMode ? tc().usernameRenderX() : tc().usernameRenderXDS();
    char16_t name[11]={};
    tonccpy(name,useTwlCfg ? (s16*)HG_RELOC(0x02000448) : PersonalData->name,10*sizeof(char16_t));
    std::u16string profile(name);
    if(supported && !statusNameShown())profile.clear();
    std::string date=getDate(),time=retTime();
    if(!time.empty() && time[0]==' ') time[0]='0';
    if(time.size()>2) time[2]=':';
    int battery=getBatteryLevel();   // (the volume glyph is not part of the bar: it is its own HUD)
    if(battery==0 && showColon) --battery; else if(battery==7 && showColon) ++battery;
    const Texture *bat=batteryTexture(battery,dsi,sys().isRegularDS());
    if(supported && !statusNameShown())profileX=StatusLayout::Margin;    // its column may be off the screen as well
    if(profileX<0 || profileX>255 || tc().batteryRenderX()<19 || tc().batteryRenderX()>256 ||
       tc().timeRenderX()<0 || tc().timeRenderX()>256 || tc().dateRenderX()<0 || tc().dateRenderX()>256) {
        navHookBarPrepare(0,0,0,0);return;
    }
    if(supported && bat)statusMeasureGrid(usernameFont(),dateTimeFont(),batteryTexture(4,dsi,sys().isRegularDS()),profile,date,time);
    if(supported)profileX=statusGrid.nameX;
    const int profileY=supported?statusGrid.nameY:tc().usernameRenderY();
    const int itemX=supported?statusGrid.itemX:tc().batteryRenderX()-19;
    const Rect occupants[]={
        {supported?statusGrid.dateX-statusGrid.date.left:tc().dateRenderX(),supported?statusGrid.clockY:tc().dateRenderY(),supported?statusGrid.date.width:dateTimeFont()->calcWidth(date.c_str()),dateTimeFont()->height()},
        {supported?statusGrid.timeX-statusGrid.time.left:tc().timeRenderX(),supported?statusGrid.clockY:tc().timeRenderY(),supported?statusGrid.time.width:dateTimeFont()->calcWidth(time.c_str()),dateTimeFont()->height()},
        {supported?statusGrid.batteryX:tc().batteryRenderX(),supported?statusGrid.batteryY:statusIconBatteryY(bat),supported?statusGrid.battery.width:int(bat->texWidth()),supported?StatusLayout::even(statusGrid.battery.height):int(bat->texHeight())}
    };
    // Validate before adding user-configured coordinates (including INT_MAX),
    // then calculate the band height. Asset dimensions are bounded here too.
    int height=25;
    if(profileY>=0 && usernameFont()->height()<=24 && profileY<=24-usernameFont()->height())
        height=std::max(18,profileY+usernameFont()->height());
    for(const auto &r:occupants) {
        if(r.x<0 || r.y<0 || r.w<0 || r.w>256 || r.h<0 || r.h>24 || r.x>256-r.w || r.y>24-r.h) {height=25;break;}
        height=std::max(height,r.y+r.h);
    }
    const Rect cell=slot({profileX,profileY,usernameFont()->calcWidth(profile),usernameFont()->height()},occupants,height);
    constexpr int LeastRoom=19;   // less than this left of the clock: a theme whose bar we do not lay down
    if(cell.w<LeastRoom || height>24 || compactFontHeight()>height) {
        static bool reported=false;
        if(!reported){navLogNote("status bar: no room for the name in this theme; left as the theme draws it");reported=true;}
        return;
    }
    // A hook's own items (common/navHooks.h) are laid out every pass; they go down with the bar below.
    navHookBarPrepare(supported?statusGrid.dateX:std::min(occupants[0].x,occupants[1].x),profileX+usernameFont()->calcWidth(profile),itemX,
        supported && inBar);
#if PORCH_UPDATES && !defined(HOME_GUEST)
    porchLampPrepare(supported?statusGrid.dateX:std::min(occupants[0].x,occupants[1].x),profileX+usernameFont()->calcWidth(profile),itemX,supported && inBar);   // the lamp of an update that waits
#endif
    // While the menu owns the top screen - and in the composite that hands it back
    // from a preview - the WHOLE bar is baked into the screen's own pixels (rows
    // [0,height)): one bar by construction, so no second copy can ever appear,
    // slide or bounce. A preview takes the whole screen, bar included.
    const int sx=std::max(cell.x,cell.x+cell.w-55);   // clear of the name: the bar's own backdrop
    const u16 bg=_topBorderBuffer[(height/2)*256+sx];
    const u16 ink=nav_footer_ink(tc().fontPaletteTitlebox4(),bg)|BIT(15);
    hudNoticePrepare(bg,ink);
    if(!inBar) return;
    // Text and icon onto any surface: px(x,y) returns the pixel to blend into.
    auto textOn=[&](auto &&px,int W,int H,FontGraphic *font,std::u16string_view value,int x,int y,int right,FontPalette pal,int alpha,bool nameText,int clipLeft,int clipTop=0,int clipBottom=1<<30) {
        memset(FontGraphic::textBuf[1],0,256*font->height());
        const bool clockText=supported && font==dateTimeFont();
        const int width=clockText?statusClockPrint(font,value,pal):font->calcWidth(value);
        if(!clockText)font->print(0,0,true,value,Alignment::left,pal);
        const int top=std::max(0,clipTop), bottom=std::min(H,clipBottom);
        if(NAV_STATUS_INK && supported && alpha>=256 && width>0 && (nameText || clockText)) {
            const NavStatusInk &k=nameText ? statusNameInk(width,font->height()) : statusClockInk(width,font->height());
            const int o=k.outline,fh=font->height();
            for(int py=-o;py<fh+o;++py)for(int qx=-o;qx<width+o && x+qx<right+o;++qx) {
                if(nav_status_empty(&k,FontGraphic::textBuf[1],256,qx,py)) continue;
                if(x+qx<clipLeft || x+qx>=W || y+py<top || y+py>=bottom) continue;
                u16 &d=px(x+qx,y+py); d=nav_status_dot(&k,FontGraphic::textBuf[1],256,width,fh,qx,py,d&0x7FFF)|BIT(15);
            }
            return;
        }
        for(int py=0;py<font->height();++py)for(int qx=0;qx<width && x+qx<right;++qx) {
            if(x+qx<clipLeft || x+qx>=W || y+py<top || y+py>=bottom) continue;
            const int idx=FontGraphic::textBuf[1][py*256+qx];
            if(!idx) continue;
            const u16 c=nameText ? barNamePalette[idx%4] : statusTextColor(idx,BG_PALETTE);
            const int edge=nameText && !tc().usernameEdgeAlpha() ? 255 : (idx%4)<2 ? 128 : 224;
            u16 &d=px(x+qx,y+py); d=themealphablend(c,d,edge*alpha/256)|BIT(15);
        }
    };
    {
        if(!supported && !forRestore) return;   // the plain bar is already down
        // Lay the bar down again only when something it shows has changed.
        uint32_t key=2166136261u;
        auto mix=[&](uint32_t v){key=(key^v)*16777619u;};
        mix(showColon);
        mix(uint32_t(battery+99));mix(barPaletteVersion);mix(barBgVersion);mix(uint32_t(height));mix(uint32_t(cell.x*256+cell.w));
        for(char ch:date) mix(uint8_t(ch));
        for(char ch:time) mix(uint8_t(ch));
        for(char16_t ch:profile) mix(ch);
        static uint32_t lastBarKey=0; static bool lastBarKeyValid=false;
        // A hook's own items are part of these pixels too, so they are on screen
        // exactly when the name, clock and battery are, and blend with them into
        // and out of a preview. `bar` keeps the bar without them; a change of the
        // items alone lays them down again over it, with
        // no text work.
#if PORCH_UPDATES && !defined(HOME_GUEST)
        const uint32_t itemsKey=supported ? navHookBarKey()*257+porchLampKey() : 0;
#else
        const uint32_t itemsKey=supported ? navHookBarKey() : 0;
#endif
        static uint32_t lastItemsKey=0;
        static u16 *const bar=new u16[256*24];   // once, from the heap: what Home keeps beside it is full to the last bytes, and so are the menu's 3.5 MB
        auto layDown=[&](bool queue) {
            for(int yy=0;yy<height;++yy) tonccpy(_bgSubBuffer+yy*256,bar+yy*256,256*sizeof(u16));
            if(supported) navHookBarDraw(_bgSubBuffer,height);
#if PORCH_UPDATES && !defined(HOME_GUEST)
            if(supported) porchLampDraw(_bgSubBuffer,height);
#endif
            lastItemsKey=itemsKey;
            if(queue) {queueBgSubCommitRows(0,height,false);if(supported) navHookBarQueued();}
        };
        if(!forRestore && lastBarKeyValid && key==lastBarKey) {
            if(itemsKey!=lastItemsKey && !_bgSubLocked) layDown(true);
            return;
        }
        // An 8-bit preview page is not ours to write; try again next frame.
        if(!forRestore && _bgSubLocked) {lastBarKeyValid=false;return;}
        auto at=[&](int x,int y)->u16& {return bar[y*256+x];};
        for(int yy=0;yy<height;++yy)for(int x=0;x<256;++x) bar[yy*256+x]=_topBorderBuffer[yy*256+x]|BIT(15);
        if(bat) {
            const int bx=occupants[2].x,by=occupants[2].y;
            for(int py=0;py<occupants[2].h;++py)for(int qx=0;qx<occupants[2].w;++qx) {
                const int sy=supported?statusGrid.batterySourceY(py):py,sx=supported?statusGrid.battery.left+qx:qx;
                const u16 c=(sx<int(bat->texWidth())&&sy<int(bat->texHeight()))?bat->texture()[sy*bat->texWidth()+sx]:0;
                const int dx=bx+qx,dy=by+py;
                if((c&BIT(15)) && dx>=0 && dx<256 && dy>=0 && dy<height) at(dx,dy)=c;
            }
        }
        textOn(at,256,height,dateTimeFont(),FontGraphic::utf8to16(date),occupants[0].x,occupants[0].y,occupants[0].x+occupants[0].w,FontPalette::dateTime,256,false,0);
        textOn(at,256,height,dateTimeFont(),FontGraphic::utf8to16(time),occupants[1].x,occupants[1].y,occupants[1].x+occupants[1].w,FontPalette::dateTime,256,false,0);
        // Keep the real profile and its palette. Ellipsis only when the measured
        // string actually does not fit its room.
        const int nameRight=cell.x+cell.w;
        std::u16string shown=profile;
        if(usernameFont()->calcWidth(shown)>nameRight-profileX) {
            while(!shown.empty() && usernameFont()->calcWidth(shown+u"...")>nameRight-profileX) shown.pop_back();
            shown+=u"...";
        }
        textOn(at,256,height,usernameFont(),shown,profileX,profileY,nameRight,FontPalette::name,256,true,0);
        // Down into the screen's own pixels. From the menu the band goes out at the
        // next vblank on its own; the restore's composite carries it with the rest.
        layDown(!forRestore);
        lastBarKey=key;lastBarKeyValid=!forRestore;   // after a restore, lay it down again once the menu is back
    }
}

// VBlank, from the HUD layer (navHudLayer.h): the menu's bar landing.
int hudStatusVBlank() {
    int r=0;
    // A bar composed for a restore waits for the restore itself: the queued
    // top-screen composite, and for a video preview the 8-bit handoff that
    // publishes it. This runs AFTER flushBgSubCommit() and gamePreviewVBlank()
    // in the same ISR, so in the vblank that lands the restored screen every
    // condition here is already clear.
    // Deliberately NOT gamePreviewOwnsTopScreen(): that is also true once the
    // NEXT preview has taken the screen, and a landing held on it would never be
    // released. Everything tested here always clears when the restore lands.
    const uint8_t land=barLandRequest;
    if(land) {
        if(land==2 && (gamePreviewRestorePending() || _bgSubCommitPending || _bgSubDeferred)) r|=HudHookWait;
        else {barLandRequest=0;r|=HudHookLand;}
    }
    return r;
}

// Defined further down this file, beside the pager strip it was written for -
// and inside an anonymous namespace, so this declaration has to join the SAME
// anonymous namespace or it names a different (external) symbol and fails to link.
namespace { PagerBand pagerInkBand(int rows, int wide); }

// ---- Optical alignment of the status-bar icons (owner policy, 2026-09-20)
//
// Measured on hardware: the two TEXT elements share a baseline at row 14, which
// is correct, but the icons hang below it by DIFFERENT amounts - volume by 2px,
// battery by 1px - so they disagree with the text and with each other. The cause
// is not only the configured Y: the artwork carries differing transparent
// padding (volume's ink starts 1px into its texture, battery's at 0), so equal
// Y values still draw at unequal heights.
//
// Policy: snap an icon to the text baseline ONLY where the theme left its
// RenderY at the built-in default. An explicitly authored value is respected
// untouched (tc().volumeRenderYAuthored() / batteryRenderYAuthored(), captured
// at first read because the defaulting GetInt writes the default back).
static int statusIconInkBottom(const Texture *t) {
	if (!t) return -1;
	const u16 *px = t->texture();
	if (!px) return -1;
	int bottom = -1;
	for (uint y = 0; y < t->texHeight(); ++y)
		for (uint x = 0; x < t->texWidth(); ++x)
			if (px[y * t->texWidth() + x] & BIT(15)) { bottom = int(y); break; }
	return bottom;
}
// The row the status text stands on. Anchored on the CLOCK, not the username:
// the clock is drawn on every console and theme, while the username X differs by
// console and its font can fall back. Printed as plain text, exactly as
// drawDateTime prints it, so the half-ink baseline rule sees the same pixels.
static int statusTextBaseline(FontGraphic *font) {
	if (!font) return -1;
	const std::u16string probe = FontGraphic::utf8to16("12:12");
	toncset16(FontGraphic::textBuf[1], 0, SCREEN_WIDTH * font->height());
	font->print(0, 0, true, probe, Alignment::left, FontPalette::overlay, false, false);
	const PagerBand band = pagerInkBand(font->height(), font->calcWidth(probe));
	return band.baseline;
}
// corrected = baseline - the icon's own last inked row, so what is DRAWN lands on
// the text's baseline whatever padding the artwork carries. Falls back to the
// theme's value whenever the author chose one, the texture has no ink, or the
// font is unavailable.
int ThemeTextures::statusIconY(const Texture *t, int configured, bool authored) {
	if (authored) return configured;
	const int bottom = statusIconInkBottom(t);
	if (bottom < 0) return configured;
	const int baseline = tc().timeRenderY() + statusTextBaseline(dateTimeFont());
	if (baseline < 0) return configured;
	return std::clamp(baseline - bottom, 0, 24 - int(t->texHeight()));
}
int ThemeTextures::statusIconVolumeY(int level) {
	const Texture *t = volumeTexture(level);
	return statusIconY(t, tc().volumeRenderY(), tc().volumeRenderYAuthored());
}
int ThemeTextures::statusIconBatteryY(const Texture *t) {
	return statusIconY(t, tc().batteryRenderY(), tc().batteryRenderYAuthored());
}

void ThemeTextures::drawTopBg(bool stageBackdrop) {
	pagerRode = -1;
	++barBgVersion;   // the bar area is about to be repainted from the theme: lay the bar back down after
	beginBgSubModify();

	if (ms().theme == TWLSettings::EThemeDSi && !ms().macroMode) {
		loadTopBorderBuffer();
		// The stage's backdrop has no photo window at all. Hand the window to
		// the stage too, so the page strip and status redraws that follow
		// (drawShoulders, drawGameCase) keep this backdrop rather than the
		// photo's.
		if (stageBackdrop) objectPhotoHidden = true;
		wholeCopy(_bgSubBuffer,stageBackdrop ? objectTopBorder() : _topBorderBuffer,sizeof(_bgSubBuffer));
	} else _backgroundTextures[0].copy(_bgSubBuffer, false);

	if (boxArtColorDeband) {
		wholeCopy((u8*)_bgSubBuffer2, (u8*)_bgSubBuffer, 0x18000);
	}
	commitBgSubModify();
}

void ThemeTextures::drawTopImage(const unsigned short *src) {
	if (ms().macroMode || !src) return;

	// No beginBgSubModify() here on purpose: it DMAs 96KB of VRAM into
	// _bgSubBuffer that the very next line overwrites in full. A picture that
	// still waits for its blank is let go first: the blank came in the middle of
	// this copy and sent half of each (B on a start: the clip's upper part gone,
	// its lower one there).
	cancelBgSubCommit();
	stageChanged();
	wholeCopy((u8 *)_bgSubBuffer, (u8 *)src, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	queueBgSubCommit();
}

// The top-screen shadow buffer, for callers that build a full 256x192 image
// themselves. The contract is strict: you may write this across as many frames
// as you like, but you must only call queueBgSubCommit() once the image is
// COMPLETE. Nothing is sent to VRAM until you do, so a half-built frame is
// simply never displayed.
unsigned short *ThemeTextures::bgSubShadow() { pagerRode = -1; stageChanged(); return _bgSubBuffer; }
const unsigned short *ThemeTextures::bgSubStands() { return _bgSubBuffer; }

// Flush the shadow buffer out of cache and mark it ready. No VCOUNT spin: the
// DMA is issued from flushBgSubCommit() once we are already inside vblank.
void ThemeTextures::queueBgSubCommit() {
	if (ms().macroMode) return;
	stageSent(0, 192);

	if (boxArtColorDeband) {
		wholeCopy((u8 *)_bgSubBuffer2, (u8 *)_bgSubBuffer, 0x18000);
		if (!_bgSubDeferred) DC_FlushRange(_bgSubBuffer2, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	}
	if (!_bgSubDeferred) DC_FlushRange(_bgSubBuffer, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
	// A full-screen commit swallows any band already queued.
	_bgSubCommitY0 = 0;
	_bgSubCommitY1 = 192;
	_bgSubCommitX0 = 0;
	_bgSubCommitX1 = 256;
	_bgSubCommitUrgent = true;
	// Same rule as the band: newly armed takes a new sequence, merged rides the
	// one already waiting. Without it the NAV_INSTANT_IMAGE path - which draws
	// frame 0 full-screen rather than a 115-row band - left the ticket at
	// whatever the last band used, so it read as already done and
	// `move -> pixels` recorded a fabricated 0.00 vb.
	if (!_bgSubCommitPending && !_bgSubBatchDirty) _bgSubCommitSeqPending = ++_bgSubCommitSeq;
	if (_bgSubDeferred) _bgSubBatchDirty = true;
	else _bgSubCommitPending = true;
}

// See the header. Marks only rows [y0, y0+h). Unions with anything already
// queued, so a band can never lose a full-screen commit that was waiting.
void ThemeTextures::queueBgSubCommitRows(int y0, int h, bool dualFields) {
	queueBgSubCommitRect(y0, h, 0, 256, dualFields);
}

void ThemeTextures::queueBgSubCommitRect(int y0, int h, int x0, int x1, bool dualFields) {
	if (ms().macroMode) return;
	if (h <= 0) return;
	if (y0 < 0) { h += y0; y0 = 0; }
	if (y0 >= 192) return;
	if (y0 + h > 192) h = 192 - y0;
	if (h <= 0) return;
	// Whole eight-pixel groups: 16-byte runs the VBlank copies a word at a time.
	x0 = std::max(0, x0) & ~7;
	x1 = std::min(256, (x1 + 7) & ~7);
	if (x0 >= x1) return;
	// A band that reaches the stage's rows was drawn there by someone: the
	// case's next composite lays the whole stage down again. (The case's own
	// composite claims the stage back after queueing its band.)
	stageRowsChanged(y0, y0 + h); stageSent(y0, y0 + h);

	if (boxArtColorDeband) {
		if (!dualFields) {
			if (x0 == 0 && x1 == 256) wholeCopy((u8 *)(_bgSubBuffer2 + y0 * 256), (u8 *)(_bgSubBuffer + y0 * 256), (u32)h * 256 * sizeof(u16));
			else for (int y = y0; y < y0 + h; ++y) tonccpy(_bgSubBuffer2 + y * 256 + x0, _bgSubBuffer + y * 256 + x0, (x1 - x0) * sizeof(u16));
		}
		// No flush: with de-band on the VBlank copies these rows with the CPU
		// (flushBgSubCommit), through the cache, and every DMA that reads or
		// writes the shadow flushes it first (commitBgSubModify*,
		// beginBgSubModify, restoreBoxArtRectPixels). Flushing each band
		// here cost every composite a pass over its whole rows.
	} else if (!_bgSubDeferred) DC_FlushRange(_bgSubBuffer + y0 * 256, (u32)h * 256 * sizeof(u16));

	// In one piece: at a refresh in between what waits is sent, and what flies by itself (navFolderToss.h) queues its next picture.
	// The rows written here would take its place, and it would never be sent.
	const int irq = enterCriticalSection();
	if (_bgSubCommitPending || _bgSubBatchDirty) {
		if (y0 < _bgSubCommitY0) _bgSubCommitY0 = y0;
		if (y0 + h > _bgSubCommitY1) _bgSubCommitY1 = y0 + h;
		if (x0 < _bgSubCommitX0) _bgSubCommitX0 = x0;
		if (x1 > _bgSubCommitX1) _bgSubCommitX1 = x1;
	} else {
		_bgSubCommitY0 = y0;
		_bgSubCommitY1 = y0 + h;
		_bgSubCommitX0 = x0;
		_bgSubCommitX1 = x1;
	}
	// The sequence belongs to the commit, not to the call: a band merged into an
	// already-pending commit rides the sequence that is already waiting, and only
	// a commit that is newly armed takes a new one. So a caller that queues and
	// then asks is always told the sequence that will carry ITS pixels.
	if (!_bgSubCommitPending && !_bgSubBatchDirty) _bgSubCommitSeqPending = ++_bgSubCommitSeq;
	if (_bgSubDeferred) _bgSubBatchDirty = true;
	else _bgSubCommitPending = true;
	leaveCriticalSection(irq);
}

u32 ThemeTextures::bgSubCommitSeqPending() { return _bgSubCommitSeqPending; }
u32 ThemeTextures::bgSubCommitSeqDone() { return _bgSubCommitSeqDone; }
u32 ThemeTextures::bgSubCommitVb() { return _bgSubCommitVb; }

bool ThemeTextures::bgSubDeferred() { return _bgSubDeferred; }

// A pending band is (y0 | y1<<8 | (x0/8)<<16 | (x1/8)<<22 | 1<<28, and 1<<29
// when urgent); 0 means nothing was queued.
#ifdef HOME_GUEST_HW
static volatile bool stageDrawn = false;
bool ThemeTextures::stageHalfDrawn() { return stageDrawn || _bgSubDeferred; }
#endif
u32 ThemeTextures::beginCompose(int from) {
#ifdef HOME_GUEST_HW
	stageDrawn = true;
#endif
	const int irq = enterCriticalSection();   // in one piece, as in queueBgSubCommitRect
	if (!_bgSubCommitPending || _bgSubCommitY1 <= from) { leaveCriticalSection(irq); return 0; }
	const bool above = _bgSubCommitY0 < from;
	const u32 saved = (u32)(above ? from : _bgSubCommitY0) | ((u32)_bgSubCommitY1 << 8) | ((u32)(_bgSubCommitX0 >> 3) << 16)
	                  | ((u32)(_bgSubCommitX1 >> 3) << 22) | (1u << 28) | (_bgSubCommitUrgent ? (1u << 29) : 0u);
	if (above && from) { _bgSubCommitY1 = from; leaveCriticalSection(irq); return saved; }
	_bgSubCommitUrgent = false;
	_bgSubCommitPending = false;
	_bgSubCommitY0 = 0;
	_bgSubCommitY1 = 192;
	_bgSubCommitX0 = 0;
	_bgSubCommitX1 = 256;
	leaveCriticalSection(irq);
	return saved;
}

void ThemeTextures::endCompose(u32 saved, int y0, int h, bool dualFields) {
	endComposeRect(saved, y0, h, 0, 256, dualFields);
}

void ThemeTextures::endComposeRect(u32 saved, int y0, int h, int x0, int x1, bool dualFields) {
#ifdef HOME_GUEST_HW
	stageDrawn = false;
#endif
	queueBgSubCommitRect(y0, h, x0, x1, dualFields);
	if (!(saved & (1u << 28))) return;
	const int sy0 = (int)(saved & 0xFF);
	const int sy1 = (int)((saved >> 8) & 0xFF);
	const int sx0 = (int)((saved >> 16) & 0x3F) << 3;
	const int sx1 = (int)((saved >> 22) & 0x3F) << 3;
	// The band that was already queued has NOT been sent, so it still has to
	// go. Union it back in; the wider commit costs a DMA, a lost one costs a
	// frame nobody ever sees. (While batching, the new band is in the batch
	// and not pending yet: it is a union all the same.)
	const int irq = enterCriticalSection();   // in one piece, as in queueBgSubCommitRect
	if (_bgSubCommitPending || _bgSubBatchDirty) {
		if (sy0 < _bgSubCommitY0) _bgSubCommitY0 = sy0;
		if (sy1 > _bgSubCommitY1) _bgSubCommitY1 = sy1;
		if (sx0 < _bgSubCommitX0) _bgSubCommitX0 = sx0;
		if (sx1 > _bgSubCommitX1) _bgSubCommitX1 = sx1;
	} else {
		_bgSubCommitY0 = sy0;
		_bgSubCommitY1 = sy1;
		_bgSubCommitX0 = sx0;
		_bgSubCommitX1 = sx1;
		_bgSubCommitPending = true;
	}
	if (saved & (1u << 29)) _bgSubCommitUrgent = true;   // S7 stays urgent
	leaveCriticalSection(irq);
}

void ThemeTextures::commitArtRect(int y0, int h) {
	if (_bgSubDeferred) {
		// dualFields: the caller wrote _bgSubBuffer2 itself, so the band must
		// NOT be refilled from field A.
		queueBgSubCommitRows(y0, h, boxArtColorDeband);
	} else {
		commitBgSubModify();
	}
}
bool ThemeTextures::bgSubCommitQueued() { return _bgSubCommitPending; }
void ThemeTextures::setBgSubCommitAlternate(bool on) { _bgSubCommitAlternate = on; }
bool ThemeTextures::bgSubCommitAlternate() { return _bgSubCommitAlternate; }

// Called from the VBlank IRQ handler, and from nowhere else, so the transfer
// always begins at the top of vblank (scanline 192), with no VCOUNT spin.
// RAM-to-RAM copies use the ARM9 cache; legacy DMA was much slower here and
// held the IRQ across frame boundaries. Flush destinations before the field
// display DMA reads them. Direct VRAM uploads still use DMA channel 2.
// All transfers finish before the main loop can rewrite the shadow image.
void ThemeTextures::bgSubCommitWholePicture() {
	_bgSubCommitY0 = 0; _bgSubCommitY1 = 192; _bgSubCommitX0 = 0; _bgSubCommitX1 = 256;
}

#if QUICK_SWAP && !defined(HOME_GUEST)
bool quickSwapHolds();      // quickSwapPage.cpp
#endif
static u8 _bgSubCommitChannel = 2;   // the interrupt's; what goes late has its own, for the menu may be in the middle of a copy
void ThemeTextures::flushBgSubCommit() {
	if (!_bgSubCommitPending) return;
#if QUICK_SWAP
#ifndef HOME_GUEST
	if (quickSwapHolds()) return;      // the choice has this screen, and the row's own picture is being made behind it
#endif
	if (quickSwapWhole()) return;      // a game's whole picture stands there: the clock's line comes when Home's has its place again
#endif
	// An 8-bit preview keeps ownership until its complete 16-bit replacement
	// is ready. Retain that queued replacement for the atomic mode handoff.
	if (_bgSubLocked || _bgSubDeferred) return;
	if (navStepTogether.holds() && _bgSubCommitY1 > 20 && !_bgSubCommitUrgent) return;   // a step's box goes with its name
	// The box went by itself in this refresh or lately (topBoxEarly) and the menu has not heard of it: a picture that still
	// has it stays where it is.
	if (topBoxOut() && _bgSubCommitY0 < 172 && _bgSubCommitY1 > 20) {
		if (_bgSubCommitY0 < 20 || _bgSubCommitY1 > 172) return;
		_bgSubCommitSeqDone = _bgSubCommitSeqPending; _bgSubCommitVb = vblankCount;
		_bgSubCommitPending = _bgSubCommitUrgent = false;
		_bgSubCommitY0 = 0; _bgSubCommitY1 = 192; _bgSubCommitX0 = 0; _bgSubCommitX1 = 256;
		return;
	}
	if (clipFadeDue()) return;   // the stage goes whole under the clip that leaves
	if (launchCardHoldsStage()) return;   // the same for a start's card
	if (topBoxDue()) return;   // the picture without the box, while the box is still to be taken from the screen
	// The ISR_TOTAL fallback: hold the band for one more vblank rather than
	// dropping de-band or the commit. Still lands inside moveCursor's 9-vblank
	// slide, so nothing on screen is ever late by more than a frame.
	if (_bgSubCommitAlternate && !_bgSubCommitUrgent && !gameManualTurns()) {   // a turning page is never held: its leaf below goes on in every refresh
		static bool skip = false;
		skip = !skip;
		// HELD, not sent: still pending, goes out next vblank. The stamps below
		// must NOT be written here. They used to be, and the effect was that
		// `move -> pixels` read 1 when the truth was 2 - and only under the load
		// that turns this valve on, which is precisely when the number matters.
		// An instrument that is right until it is needed is worse than none.
		if (skip) return;
	}
#ifndef HOME_GUEST
	if (_bgHoldEnds) {                  // the bottom screen changes in the same blank, and first: this copy is longer than what is left of it
		if (REG_VCOUNT < 192 || REG_VCOUNT > 225) return;
		_bgHoldEnds = false;
		d2StillGo();
	}
#endif
	// Past here the commit is OVER, whether it is sent below or dropped by
	// macroMode / _bgSubLocked. BOTH must stamp: a span waiting on a dropped
	// band would otherwise wait for ever and then be closed by some later
	// commit, which is a fabricated number rather than a missing one.
	_bgSubCommitSeqDone = _bgSubCommitSeqPending;
	_bgSubCommitVb = vblankCount;
	_bgSubCommitPending = false;
	_bgSubCommitUrgent = false;
	if (ms().macroMode || _bgSubLocked) { _bgSubCommitY0 = 0; _bgSubCommitY1 = 192; _bgSubCommitX0 = 0; _bgSubCommitX1 = 256; return; }


#if !NAV_BURST
	const int y0 = _bgSubCommitY0;
	const int rows = _bgSubCommitY1 - y0;
#else
	int y0 = _bgSubCommitY0, rows = _bgSubCommitY1 - y0, below = 0;
	if ((_stageUnseen || topBoxHolds()) && y0 < 20 + 152 && y0 + rows > StageEdge) {   // what waits above the stage, then what waits below it
		below = std::max(0, y0 + rows - (20 + 152)); rows = StageEdge - y0;
	}
#endif
	const int x0 = _bgSubCommitX0, x1 = _bgSubCommitX1;
	_bgSubCommitY0 = 0;
	_bgSubCommitY1 = 192;
	_bgSubCommitX0 = 0;
	_bgSubCommitX1 = 256;
#if NAV_BURST
	if (rows <= 0) { y0 = 20 + 152; rows = below; below = 0; }
part:
#endif
	if (rows <= 0 || x0 >= x1) return;
	[[maybe_unused]] const u32 words = (u32)rows * 256 * sizeof(u16);

	u16 *bgLoc = boxArtColorDeband ? _frameBufferBot[0] : BG_GFX_SUB;
	// The rows are whole 512-byte lines of word-aligned buffers, so Calico's
	// eight-words-a-go copy (ITCM, LDM/STM) takes them: the same bytes as
	// tonccpy's word loop, in well under half the time in this handler, which
	// runs every VBlank (lane/renderer-speed). A band from the case's
	// composite names its columns too (queueBgSubCommitRect): only those go,
	// row by row, in 16-byte groups.
	const bool leaf = gameManualTurns();
	if (boxArtColorDeband) {
		if (leaf) for (int y = y0, end; y < y0 + rows; y = end) {
			// Both fields go through memory and reach the screen after everything else here, far behind the line it is at. A turning
			// page goes there by itself first, beside its leaf on the other screen as below; what comes late is the same picture.
			end = std::min(y + 16, y0 + rows); gameManualBeside(end);
			for (int r = y; r < end; ++r) armCopyMem32(BG_GFX_SUB + r * 256 + x0, _bgSubBuffer + r * 256 + x0, (u32)(x1 - x0) * sizeof(u16));
		}
		if (x0 == 0 && x1 == 256) {
			armCopyMem32(bgLoc + y0 * 256, _bgSubBuffer + y0 * 256, words);
			// Preserve the second field, including callers that supplied a
			// distinct de-banded image rather than a duplicate of field A.
			armCopyMem32(_frameBufferBot[1] + y0 * 256, _bgSubBuffer2 + y0 * 256, words);
		} else {
			const u32 bytes = (u32)(x1 - x0) * sizeof(u16);
			for (int y = y0; y < y0 + rows; ++y) {
				const int at = y * 256 + x0;
				armCopyMem32(bgLoc + at, _bgSubBuffer + at, bytes);
				armCopyMem32(_frameBufferBot[1] + at, _bgSubBuffer2 + at, bytes);
			}
		}
		DC_FlushRange(bgLoc + y0 * 256, words);
		DC_FlushRange(_frameBufferBot[1] + y0 * 256, words);
		// While a start's card is under way the two do not take turns on the screen (graphics.cpp): what is new goes there itself.
		if (launchCardOn()) for (int r = y0; r < y0 + rows; ++r) armCopyMem32(BG_GFX_SUB + r * 256 + x0, _bgSubBuffer + r * 256 + x0, (u32)(x1 - x0) * sizeof(u16));
	} else {
#ifdef HOME_GUEST_HW
#endif
		// While a manual's page turns the leaf on the other screen goes in step with this copy, each strip ahead of the line both are at.
		for (int y = y0, end; y < y0 + rows; y = end) {
			end = leaf ? std::min(y + 16, y0 + rows) : y0 + rows;
			if (leaf) gameManualBeside(end);
#ifdef HOME_GUEST_HW
			topPut(_bgSubBuffer + y * 256, y, end - y, x0, x1);
#else
			// Only its columns, where that is less: nothing else can use the memory meanwhile.
			if (x1 - x0 > 192) dmaCopyWords(_bgSubCommitChannel, _bgSubBuffer + y * 256, bgLoc + y * 256, (end - y) * 256 * sizeof(u16));
			else for (int r = y; r < end; ++r) dmaCopyWords(_bgSubCommitChannel, _bgSubBuffer + r * 256 + x0, bgLoc + r * 256 + x0, (x1 - x0) * sizeof(u16));
#endif
		}
	}
#if NAV_BURST
	if (below) { y0 = 20 + 152; rows = below; below = 0; goto part; }
#endif
}

#ifdef HOME_GUEST_HW
bool ThemeTextures::bgSubStraight() {
	const int irq = enterCriticalSection();
	const bool can = (!_bgSubCommitPending || _bgSubCommitY1 <= 20) && !boxArtColorDeband && !_bgSubLocked && !_bgSubDeferred && !_bgSubCommitAlternate && !_caseStageAnew && !_stageUnseen && !ms().macroMode
		&& !navStepTogether.holds() && !topBoxOut() && !topBoxBusy() && !topBoxDue() && !clipFadeDue() && !launchCardHoldsStage() && !gameManualTurns()
#if QUICK_SWAP
		&& !quickSwapWhole()
#endif
		&& homeBlankStands();
	leaveCriticalSection(irq);
	return can;
}
#endif
bool ThemeTextures::bgSubCommitLate() {
#if !defined(HOME_GUEST) || defined(HOME_GUEST_HW)
	if (boxArtColorDeband) return false;
	const int irq = enterCriticalSection();
	// A row goes in less than half the time that the screen takes for one: once it is ahead it stays ahead.
	// A box on its own layer waits for the picture without it and comes only with the interrupt: that picture goes with it, too.
	const int line = REG_VCOUNT; bool can = _bgSubCommitPending && !topBoxBusy() && (line >= 192 ? line < 262 : line + 4 < _bgSubCommitY0);
#ifdef HOME_GUEST_HW
	can = can && homeBlankStands();                            // (the screens are Home's in this refresh)
#endif
	if (can) { _bgSubCommitChannel = 1; flushBgSubCommit(); _bgSubCommitChannel = 2; }
	const bool sent = can && !_bgSubCommitPending;
	leaveCriticalSection(irq);
	return sent;
#else
	return false;
#endif
}

namespace {
bool pagerOwnsStrip();
constexpr int PagerAt = NAV_BAR_TOP * 256, PagerBytes = (NAV_BAR_BOTTOM + 1 - NAV_BAR_TOP) * 256 * sizeof(u16);
struct PagerKept { u16 px[PagerBytes / sizeof(u16)]; unsigned key; bool photoHidden, either; };   // either: with the photo's window or without, the strip is the same
PagerKept *pagerKept[2] = {};
}
#ifndef HOME_GUEST
static void pagersForget() { for (PagerKept *k : pagerKept) if (k) k->key = 0; }
#endif
unsigned ThemeTextures::pagerKey(bool left, bool right) {
	unsigned key = 5381;
	for (const char c : navPageLabel()) key = key * 33 + (u8)c;
	return key << 3 | right << 2 | left << 1 | 1;
}
void ThemeTextures::pagerKeep(int view, unsigned key) {
#ifdef NAV_AHEAD
	PagerKept *&k = pagerKept[view];
	if (k) k->key = 0;
	if (boxArtColorDeband || ms().macroMode || ms().theme != TWLSettings::EThemeDSi || !pagerOwnsStrip()) return;
	if (!k) { k = new (std::nothrow) PagerKept; if (!k) return; k->key = 0; }
	memcpy(k->px, _bgSubBuffer + PagerAt, PagerBytes);
	k->photoHidden = objectPhotoHidden;
	const u16 *const bare = objectTopBorder();
	k->either = bare == _topBorderBuffer || !memcmp(bare + PagerAt, _topBorderBuffer + PagerAt, PagerBytes);
	asm volatile("" ::: "memory");
	k->key = key;
#endif
}
void ThemeTextures::pagerRide(int view) {
	pagerRode = -1;
	const PagerKept *k = pagerKept[view];
	if (!k || !k->key || boxArtColorDeband || _bgSubLocked || _bgSubDeferred || clipFadeDue() || gamePreviewOwnsTopScreen() || (!k->either && k->photoHidden != objectPhotoHidden)) return;
#if NAV_FOLDER_POP
	const NavFolderPop::Line folder = NavFolderPop::under(_bgSubBuffer + PagerAt, k->px, PagerBytes / 512);
	if (folder == NavFolderPop::Line::Later) return;   // drawShoulders() does it then
	if (folder == NavFolderPop::Line::Free)
#endif
	armCopyMem32(_bgSubBuffer + PagerAt, k->px, PagerBytes);
	DC_FlushRange(_bgSubBuffer + PagerAt, PagerBytes);
#ifdef HOME_GUEST_HW
	topPut(_bgSubBuffer + PagerAt, NAV_BAR_TOP, NAV_BAR_BOTTOM + 1 - NAV_BAR_TOP);   // there the picture is twelve sprites (topSprites.h): in the layer's memory nobody saw it
#else
	armCopyMem32(BG_GFX_SUB + PagerAt, _bgSubBuffer + PagerAt, PagerBytes);
#endif
	++stripSerial;
	pagerRode = view;
}
bool ThemeTextures::pagerStands(int view, unsigned key) { return pagerRode == view && pagerKept[view] && pagerKept[view]->key == key; }

void ThemeTextures::copyBottomBg(int index, u16 *destination) {

	// clamp index
	if (index < 1)
		index = 1;
	if (index > 3)
		index = 3;
	if (index > 2 && ms().theme == TWLSettings::ETheme3DS)
		index = 2;
#ifdef HOME_GUEST
	if (index == 3) index = 1;   // dropped (loadDSiTheme)
#endif

	_backgroundTextures[index].copy(destination, false);
	if (ms().theme == TWLSettings::EThemeDSi && !ms().macroMode) {
		// The stock themes write the menu's name on this paper, where the title box covers it as soon as the page stands: it looked out while the menu
		// faded in, and from behind Quick Swap's prints. Paper that is the same two rows above and below that place goes on through it; a theme with a
		// picture there, and the paper with the box on it, are left alone.
		const auto same = [&](int y) { return !memcmp(destination + 30 * 256, destination + y * 256, 1024); };
		if (same(66) && same(100)) for (int y = 32; y < 66; y += 2) armCopyMem32(destination + y * 256, destination + 30 * 256, 1024);
		// The theme's own bar, without the old scroll bar's dots, and its mean:
		// the footer's ink has to be chosen from it (navFooterInk.h says why
		// theme.ini cannot be trusted for a surface no theme author ever saw).
		static u16 ink;                                      // the first picture drawn is the one at rest (bottomBgLoad)
		const u16 barMean = nav_footer_bar(destination, tc().fontPaletteTitlebox4(), index != 1, &ink);
		const int slot = 4 * (int)FontPalette::navFooter;
		// No BIT(15): these are BG palette entries, written exactly the way
		// fontInit() writes the other 28, so a theme whose own ink already
		// clears the floor keeps a byte-identical colour - which is what makes
		// a pastel theme's footer, keycap included, unchanged.
		BG_PALETTE[slot + 0] = 0;
		BG_PALETTE[slot + 1] = nav_footer_ramp(barMean, ink, 1);
		BG_PALETTE[slot + 2] = nav_footer_ramp(barMean, ink, 2);
		BG_PALETTE[slot + 3] = ink;
	}

}

// The main-screen background commit the VBlank handler issues for a draw the
// main thread made (drawBottomBg with deferCommit). One flag: the draw sets it
// after the shadow is complete and flushed, the handler clears it and copies.
static volatile bool _bgMainCommitPending = false;

void ThemeTextures::drawBottomBg(int index, bool deferCommit) {
    copyBottomBg(index, _bgMainBuffer);
    if (!deferCommit) { commitBgMainModify(); return; }
    DC_FlushRange(_bgMainBuffer, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
    _bgMainCommitPending = true;
}

bool ThemeTextures::bgMainCommitQueued() { return _bgMainCommitPending; }

void ThemeTextures::flushBgMainCommit() {
	if (!_bgMainCommitPending) return;
	_bgMainCommitPending = false;
	// The same synchronous channel-2 copy commitBgMainModify() made from the
	// handler's tail before; the shadow was flushed by the writer.
#ifdef HG_PAINTED
	dmaCopyWords(2, _bgMainBuffer, BG_GFX, sizeof(u16) * BG_BUFFER_PIXELCOUNT);
#else
	d2BaseWrite(_bgMainBuffer);
#endif
}

extern bool messagePage, messagePageDark();   // graphics.cpp
void ThemeTextures::clearTopScreen() {
	messagePage = true;
	beginBgSubModify();
	const u16 plain = messagePageDark() ? 0 : 0x7FFF, val = (colorTable ? colorTable[plain] : plain) | BIT(15);
	for (int i = 0; i < BG_BUFFER_PIXELCOUNT; i++) {
		_bgSubBuffer[i] = val;
		if (boxArtColorDeband) {
			_bgSubBuffer2[i] = val;
		}
	}
	commitBgSubModify();
}

void ThemeTextures::drawProfileName(const u16 *paletteOverride) {
	if (_profileNameLoaded || ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL) return;

	// These are the only two reads of a live sub palette as a COLOUR SOURCE in
	// the menu: everything else on the top screen is either palette-indexed
	// (the clock, the date and the hint strip, which recolour themselves the
	// moment the palette comes back) or carries its own colours. The name is
	// baked once and cached, so reading the wrong palette here is permanent.
	const u16 *statusPalette = paletteOverride ? paletteOverride : clipFadeText() ? clipFadeText() : BG_PALETTE_SUB;
    for(int i=0;i<4;++i) barNamePalette[i]=statusTextColor(4*(int)FontPalette::name+i,statusPalette);
    for(int i=0;i<4;++i) nameLevels[i]=statusPalette[4*(int)FontPalette::name+i];
    barNamePaletteValid=true; ++barPaletteVersion; ++barBgVersion;   // it redraws the full name over the baked bar

	loadTopBorderBuffer();
	stageChanged();   // once, at start-up

	// Load username
	// The DSi position leaves room for the speaker; the speaker is its own HUD now
	// (macro mode aside), so the name takes the theme's no-volume position.
	int xPos = ((dsiFeatures() && !sys().i2cBricked() && ms().macroMode) ? tc().usernameRenderX() : tc().usernameRenderXDS());
	int yPos = tc().usernameRenderY();
	char16_t username[11] = {0};
	tonccpy(username, useTwlCfg ? (s16 *)HG_RELOC(0x02000448) : PersonalData->name, 10 * sizeof(char16_t));

    if(ms().theme==TWLSettings::EThemeDSi && !ms().macroMode){
        statusMeasureGrid(usernameFont(),dateTimeFont(),batteryTexture(4,dsiFeatures()&&!sys().i2cBricked(),sys().isRegularDS()),std::u16string_view(username),getDate(),retTime());
        xPos=statusGrid.nameX;yPos=statusGrid.nameY;
        if(!statusNameShown()) {_profileNameLoaded=true;return;}
    }
	toncset16(FontGraphic::textBuf[1], 0, 256 * usernameFont()->height());
	usernameFont()->print(0, 0, true, username, Alignment::left, FontPalette::name);
	int width = usernameFont()->calcWidth(username);
	const bool aligned = ms().theme == TWLSettings::EThemeDSi && !ms().macroMode && statusGrid.ready;
	const NavStatusInk *own = NAV_STATUS_INK && aligned && width > 0 ? &statusNameInk(width, usernameFont()->height()) : nullptr;
	if (own && own->moved) for (int i = 1; i < 4; ++i) barNamePalette[i] = own->level[i] | BIT(15);
	const int ring = own ? own->outline : 0;

	// Copy to background
	for (int y = -ring; y < (int)usernameFont()->height() + ring && yPos + y < SCREEN_HEIGHT; y++) {
		if (yPos + y < 0) continue;
		for (int x = -ring; x < width + ring && xPos + x < SCREEN_WIDTH; x++) {
			if (xPos + x < 0) continue;
			u16 bg = _topBorderBuffer[(yPos + y) * 256 + (xPos + x)];
			u16 val = 0;
			const int px = own ? 0 : FontGraphic::textBuf[1][y * 256 + x];
			if (own) {
				val = nav_status_dot(own, FontGraphic::textBuf[1], 256, width, usernameFont()->height(), x, y, bg & 0x7FFF) | BIT(15);
			} else if (tc().usernameEdgeAlpha()) {
				val = px ? themealphablend(statusTextColor(px,statusPalette), bg, (px % 4) < 2 ? 128 : 224) : bg;
			} else {
				val = px ? (statusTextColor(px,statusPalette) | BIT(15)) : bg;
			}

			if (ms().macroMode) {
				_bgMainBuffer[(yPos + y) * 256 + (xPos + x)] = val;
			} else {
				_bgSubBuffer[(yPos + y) * 256 + (xPos + x)] = val;
				if (boxArtColorDeband) {
					_bgSubBuffer2[(yPos + y) * 256 + (xPos + x)] = val;
				}
			}
		}
	}

	ms().macroMode ? commitBgMainModify() : commitBgSubModify();
	_profileNameLoaded = true;
}


ITCM_CODE void ThemeTextures::resetProfileName() {
	_profileNameLoaded = false;
}

void ThemeTextures::loadBoxArtToMem(const char *filename, int num) {
	if (num < 0 || num > 39) {
		return;
	}

	extern off_t getFileSize(const char *fileName);
	off_t filesize = getFileSize(filename);

	if (filesize == 0 || filesize > 0xB000) {
		boxArtFound[num] = false;
		//filename = "nitro:/graphics/boxart_unknown.bmp";
		//file = fopen(filename, "rb");
		return;
	}

	FILE *file = boxArtCache ? fopen(filename, "rb") : nullptr;
	boxArtFound[num] = file != nullptr;
	if (!file) return;
	fread(boxArtCache+(num*0xB000), 1, 0xB000, file);
	fclose(file);
}

// Scratch for the two de-band fields. One lazy allocation for the life of the
// menu instead of `new u16[256*192]` twice per cursor move: 192KB of malloc and
// free on every step of a held scroll is both a cost and a fragmentation hazard
// for the catalogue's pools. Never freed, exactly as gamePreview.cpp's frame
// cache is never freed, and for the same reason.
#ifndef HOME_GUEST
static u16 *boxArtScratch = NULL;
static u16 *boxArtScratch2 = NULL;
#endif

void ThemeTextures::reserveBoxArtScratch() {
#ifndef HOME_GUEST
	if (ms().macroMode || !ms().showBoxArt) return;
	if (!boxArtScratch) boxArtScratch = new (std::nothrow) u16[256 * 192];
	if (boxArtColorDeband && !boxArtScratch2) boxArtScratch2 = new (std::nothrow) u16[256 * 192];
#endif
}

const unsigned char *ThemeTextures::boxArtInMem(int num) const {
	return (num >= 0 && num < 40 && boxArtFound[num] && boxArtCache) ? (const unsigned char *)boxArtCache + num * 0xB000 : nullptr;
}

// A cover draw: a decoded picture onto the top screen, or to
// the game case as its front. The browse loop comes here with a picture that was
// read and decoded without stopping the menu (coverLoad.h); in Home its caller
// holds the GameCaseCoverScope. keepListing: the live listing index to keep the
// converted cover under in the ring's cover spaces (navRingArtKeep), or -1.
bool ThemeTextures::drawBoxArtImage(CoverPixels &image, uint imageWidth, uint imageHeight, int keepListing) {
	uint imageXpos, imageYpos;
#ifndef HOME_GUEST
	bool alternatePixel = false;
#endif
	if (imageWidth > 256 || imageHeight > 192) return false;
#ifdef HOME_GUEST
	if (!imageWidth || !imageHeight) return false;
#endif

	if (ms().theme == TWLSettings::ETheme3DS && rocketVideo_playVideo) {
		rocketVideo_playVideo = false;
#ifndef HOME_GUEST   // a guest starts no block transfer (its copies are plain and done when they return)
		while (dmaBusy(1)); // Wait for frame to finish rendering
#endif
		drawOverRotatingCubes(); // Clear top screen cubes for 3DS theme
	}

	if (ms().theme == TWLSettings::ETheme3DS) {
		extern uint photoWidth, photoHeight;
		tex().drawOverBoxArt(photoWidth, photoHeight);
	}

	boxArtWidth = imageWidth;
	boxArtHeight = imageHeight;

#ifdef HOME_GUEST
	// Home's one-field conversion owns only this cover's pixels, after the
	// decoder's temporary buffers have gone. The case copies them before
	// returning; flat art is copied below. Neither consumer retains this loan.
	std::unique_ptr<u16[]> coverPixels(new (std::nothrow) u16[imageWidth * imageHeight]);
	if (!coverPixels) return false;
	u16 *bmpImageBuffer = coverPixels.get();
	u16 *bmpImageBuffer2 = nullptr;
#else
	if (!boxArtScratch) boxArtScratch = new (std::nothrow) u16[256 * 192];
	if (!boxArtScratch) return false;
	if (boxArtColorDeband && !boxArtScratch2) boxArtScratch2 = new (std::nothrow) u16[256 * 192];
	if (boxArtColorDeband && !boxArtScratch2) return false;
#endif

	beginBgSubModify();

#ifndef HOME_GUEST
	u16* bmpImageBuffer = boxArtScratch;
	u16* bmpImageBuffer2 = boxArtColorDeband ? boxArtScratch2 : NULL;
#endif

	imageXpos = (256-boxArtWidth)/2;
	imageYpos = (192-boxArtHeight)/2;

#ifndef HOME_GUEST
	int photoXstart = imageXpos;
	int photoXend = imageXpos+boxArtWidth;
	int photoX = photoXstart;
	int photoY = imageYpos;
#endif

	navSpanBegin(NavSpanArtConvert);

#ifdef HOME_GUEST
	if (!homeBoxArtPixels(image.data(), image.size(), imageWidth, imageHeight,
	                     _bgSubBuffer, 256 * 192, colorTable,
	                     bmpImageBuffer, imageWidth * imageHeight)) {
		navSpanEnd(NavSpanArtConvert);
		return false;
	}
#else
	for (uint i=0;i<image.size()/4;i++) {
		u8 pixelAdjustInfo = 0;
		if (boxArtColorDeband) {
			if (alternatePixel) {
				if (image[(i*4)] >= 0x4 && image[(i*4)] < 0xFC) {
					image[(i*4)] += 0x4;
					pixelAdjustInfo |= BIT(0);
				}
				if (image[(i*4)+1] >= 0x4 && image[(i*4)+1] < 0xFC) {
					image[(i*4)+1] += 0x4;
					pixelAdjustInfo |= BIT(1);
				}
				if (image[(i*4)+2] >= 0x4 && image[(i*4)+2] < 0xFC) {
					image[(i*4)+2] += 0x4;
					pixelAdjustInfo |= BIT(2);
				}
				if (image[(i*4)+3] >= 0x4 && image[(i*4)+3] < 0xFC) {
					image[(i*4)+3] += 0x4;
					pixelAdjustInfo |= BIT(3);
				}
			}
		}
		u16 color = image[i*4]>>3 | (image[(i*4)+1]>>3)<<5 | (image[(i*4)+2]>>3)<<10 | BIT(15);
		if (colorTable) {
			color = colorTable[color % 0x8000] | BIT(15);
		}
		if (image[(i*4)+3] == 255) {
			bmpImageBuffer[i] = color;
		} else {
			bmpImageBuffer[i] = alphablend(color, _bgSubBuffer[(photoY*256)+photoX], image[(i*4)+3]);
		}
		if (boxArtColorDeband) {
			if (alternatePixel) {
				if (pixelAdjustInfo & BIT(0)) {
					image[(i*4)] -= 0x4;
				}
				if (pixelAdjustInfo & BIT(1)) {
					image[(i*4)+1] -= 0x4;
				}
				if (pixelAdjustInfo & BIT(2)) {
					image[(i*4)+2] -= 0x4;
				}
				if (pixelAdjustInfo & BIT(3)) {
					image[(i*4)+3] -= 0x4;
				}
			} else {
				if (image[(i*4)] >= 0x4 && image[(i*4)] < 0xFC) {
					image[(i*4)] += 0x4;
				}
				if (image[(i*4)+1] >= 0x4 && image[(i*4)+1] < 0xFC) {
					image[(i*4)+1] += 0x4;
				}
				if (image[(i*4)+2] >= 0x4 && image[(i*4)+2] < 0xFC) {
					image[(i*4)+2] += 0x4;
				}
				if (image[(i*4)+3] >= 0x4 && image[(i*4)+3] < 0xFC) {
					image[(i*4)+3] += 0x4;
				}
			}
			color = image[i*4]>>3 | (image[(i*4)+1]>>3)<<5 | (image[(i*4)+2]>>3)<<10 | BIT(15);
			if (colorTable) {
				color = colorTable[color % 0x8000] | BIT(15);
			}
			if (image[(i*4)+3] == 255) {
				bmpImageBuffer2[i] = color;
			} else {
				bmpImageBuffer2[i] = alphablend(color, _bgSubBuffer2[(photoY*256)+photoX], image[(i*4)+3]);
			}
			if ((i % boxArtWidth) == boxArtWidth-1) alternatePixel = !alternatePixel;
			alternatePixel = !alternatePixel;
		}
		photoX++;
		if (photoX == photoXend) {
			photoX = photoXstart;
			photoY++;
		}
	}
#endif

	if (gameCaseFront(bmpImageBuffer, boxArtColorDeband ? bmpImageBuffer2 : nullptr, boxArtWidth, boxArtHeight)) {
		if (keepListing >= 0) navRingArtKeep(keepListing, bmpImageBuffer, boxArtColorDeband ? bmpImageBuffer2 : nullptr, (int)boxArtWidth, (int)boxArtHeight);
		_flatArtWritten = false; navSpanEnd(NavSpanArtConvert); return true;
	}
	_flatArtWritten = true;
	// A kept record is painted through the colour table again (drawBoxArtFromCatalogue),
	// so a cover that already went through one is not kept as flat pixels.
	if (keepListing >= 0 && !colorTable) navRingArtKeep(keepListing, bmpImageBuffer, boxArtColorDeband ? bmpImageBuffer2 : nullptr, (int)boxArtWidth, (int)boxArtHeight);

	u16 *src = bmpImageBuffer;
	u16 *src2 = bmpImageBuffer2;
	for (uint y = 0; y < boxArtHeight; y++) {
		for (uint x = 0; x < boxArtWidth; x++) {
			_bgSubBuffer[(y+imageYpos) * 256 + imageXpos + x] = *(src++);
			if (boxArtColorDeband) {
				_bgSubBuffer2[(y+imageYpos) * 256 + imageXpos + x] = *(src2++);
			}
		}
	}
	navSpanEnd(NavSpanArtConvert);
	// The two de-band fields above are genuinely different images - that IS the
	// dither - so this must not be a queueBgSubCommit(), which would copy field
	// A over field B for the whole screen.
	navSpanBegin(NavSpanArtCommit);
	commitArtRect((int)imageYpos, (int)boxArtHeight);
	navSpanEnd(NavSpanArtCommit);

	return true;
}

#define MAX_PHOTO_WIDTH 208
#define MAX_PHOTO_HEIGHT 156
#define PHOTO_OFFSET 24
// The pixel work of drawOverBoxArt(), with no begin/commit of its own, so the
// catalogue swap can restore the outgoing art's rect and paint the incoming one
// into the same band and send both out with a single commit.
void ThemeTextures::restoreBoxArtRectPixels(uint photoWidth, uint photoHeight, bool withPhoto) {
	stageChanged();
	uint boxArtX = (SCREEN_WIDTH - boxArtWidth) / 2;
	uint boxArtY = (SCREEN_HEIGHT - boxArtHeight) / 2;
	if (!withPhoto || !ms().showPhoto || !tc().renderPhoto() || boxArtWidth > MAX_PHOTO_WIDTH || boxArtHeight > MAX_PHOTO_HEIGHT) {
		loadTopBorderBuffer();
        const u16 *background = withPhoto ? _topBorderBuffer : objectTopBorder();
		for (uint y = 0; y < boxArtHeight; y++) {
			uint offset = boxArtX + (boxArtY + y) * SCREEN_WIDTH;
			tonccpy(_bgSubBuffer + offset, background + offset, sizeof(u16) * boxArtWidth);
			if (boxArtColorDeband) {
				tonccpy(_bgSubBuffer2 + offset, background + offset, sizeof(u16) * boxArtWidth);
			}
		}
	}
	
	if (withPhoto && ms().showPhoto && tc().renderPhoto()) {
		// fill black within boxart and photo bounds
		uint blackX = boxArtX > PHOTO_OFFSET ? boxArtX : PHOTO_OFFSET;
		uint blackY = boxArtY > PHOTO_OFFSET ? boxArtY : PHOTO_OFFSET;
		uint blackWidth = boxArtWidth < MAX_PHOTO_WIDTH ? boxArtWidth : MAX_PHOTO_WIDTH;
		uint blackHeight = boxArtHeight < MAX_PHOTO_HEIGHT ? boxArtHeight : MAX_PHOTO_HEIGHT;
		// The DMA fills memory under the cache (see beginBgSubModify).
		DC_FlushRange(_bgSubBuffer + blackY * SCREEN_WIDTH, blackHeight * SCREEN_WIDTH * sizeof(u16));
		if (boxArtColorDeband) DC_FlushRange(_bgSubBuffer2 + blackY * SCREEN_WIDTH, blackHeight * SCREEN_WIDTH * sizeof(u16));
		for (uint y = 0; y < blackHeight; y++) {
			uint offset = blackX + (blackY + y) * SCREEN_WIDTH;
			dmaFillHalfWords(0x8000, _bgSubBuffer + offset, sizeof(u16) * blackWidth);
			if (boxArtColorDeband) {
				dmaFillHalfWords(0x8000, _bgSubBuffer2 + offset, sizeof(u16) * blackWidth);
			}
		}
		// draw photo within boxart bounds
		uint photoX = PHOTO_OFFSET + (MAX_PHOTO_WIDTH - photoWidth) / 2;
		uint photoY = PHOTO_OFFSET + (MAX_PHOTO_HEIGHT - photoHeight) / 2;
		uint xOffset = boxArtX > photoX ? boxArtX - photoX : 0;
		uint yOffset = boxArtY > photoY ? boxArtY - photoY : 0;
		uint copyWidth = boxArtWidth < photoWidth ? boxArtWidth : photoWidth;
		uint copyHeight = boxArtHeight < photoHeight ? boxArtHeight : photoHeight;
		for (uint y = 0; y < copyHeight; y++) {
			uint offset = photoX + xOffset + (photoY + yOffset + y) * SCREEN_WIDTH;
			tonccpy(_bgSubBuffer + offset, _photoBuffer + xOffset + (yOffset + y) * photoWidth, sizeof(u16) * copyWidth);
			if (boxArtColorDeband) {
				tonccpy(_bgSubBuffer2 + offset, _photoBuffer2 + xOffset + (yOffset + y) * photoWidth, sizeof(u16) * copyWidth);
			}
		}
	}
}

// Redraw background and photo over the boxart bounds
void ThemeTextures::drawOverBoxArt(uint photoWidth, uint photoHeight) {
	if (boxArtWidth == 0 || boxArtHeight == 0) return;
	// Only a clear that puts the photo back hands the window back to it. An
	// empty clear changes no pixels, so it must not change the owner either:
	// after a preview returned the screen to the stage, it made the next page
	// strip redraw paint the photo's rows under the stage (ports d4ef9ced3).
	// And where the stage has the window (box art on: an object, a case, or the
	// empty stage a preview left), a clear leaves the stage empty. It used to
	// put the theme's photo up for the six frames until the parent folder came:
	// "No photo." on a new card, on every B out of a folder with a clip playing.
	const bool stage = objectPhotoHidden && ms().showBoxArt != 0 && ms().theme == TWLSettings::EThemeDSi;
	objectPhotoHidden = stage;
	const int y0 = (int)((SCREEN_HEIGHT - boxArtHeight) / 2);
	const int h = (int)boxArtHeight;
	beginBgSubModify();
	restoreBoxArtRectPixels(photoWidth, photoHeight, !stage);
	// The photo branch above writes a DIFFERENT second field (_photoBuffer2),
	// so this cannot go through queueBgSubCommit().
	commitArtRect(y0, h);
}

// Paint a box art that is already in drawBoxArt()'s exact output format.
//
// The whole point of the catalogue: no card I/O, no lodepng, no allocation, no
// access(), no VCOUNT spin. Two strided copies and one band commit, so it is
// safe to call on EVERY step of a held scroll from inside moveCursor().
//
// The band is rows 38..152 for this library's 128x115 art. The top-screen
// furniture that writes VRAM directly rather than the shadow buffer - the clock
// and date (drawDateTime, rows 5..17) and the shoulder labels (rows 172..191) -
// all sit outside it, which is why a band commit cannot erase them.
bool ThemeTextures::drawBoxArtFromCatalogue(const unsigned short *fieldA, const unsigned short *fieldB, int w, int h) {
	if (ms().macroMode || _bgSubLocked) return false;
	if (!fieldA || w <= 0 || h <= 0 || w > 256 || h > 192) return false;
	if (gameCaseFront(fieldA, fieldB, w, h)) { _flatArtWritten = false; return true; }
	_flatArtWritten = true;
	stageChanged();

	// restoreTopScreen() queues a full-screen commit on its way out of a
	// preview, and moveCursor composes the next cover straight afterwards. Left
	// pending, the IRQ would send the screen with the old cover restored and
	// the new one half written.
	const u32 navCompose = beginCompose();

	extern uint photoWidth, photoHeight;

	// The band has to cover the OUTGOING art as well, or a smaller new cover
	// would leave the edges of the old one on screen.
	int bandY0 = (192 - h) / 2;
	int bandY1 = bandY0 + h;
	if (boxArtWidth != 0 && boxArtHeight != 0) {
		const int oldY0 = (192 - (int)boxArtHeight) / 2;
		const int oldY1 = oldY0 + (int)boxArtHeight;
		if (oldY0 < bandY0) bandY0 = oldY0;
		if (oldY1 > bandY1) bandY1 = oldY1;
		// Put the theme background (or the photo) back under the outgoing art.
		restoreBoxArtRectPixels(photoWidth, photoHeight);
	}

	boxArtWidth = (uint)w;
	boxArtHeight = (uint)h;
	const int x0 = (256 - w) / 2;
	const int y0 = (192 - h) / 2;

	const bool twoFields = (fieldB != NULL) && boxArtColorDeband;
	bool oneFieldToBoth = false;
	if (twoFields) {
		for (int y = 0; y < h; y++) {
			u16 *dstA = _bgSubBuffer + (y0 + y) * 256 + x0;
			u16 *dstB = _bgSubBuffer2 + (y0 + y) * 256 + x0;
			const u16 *srcA = fieldA + y * w;
			const u16 *srcB = fieldB + y * w;
			if (colorTable) {
				for (int x = 0; x < w; x++) {
					dstA[x] = colorTable[srcA[x] % 0x8000] | BIT(15);
					dstB[x] = colorTable[srcB[x] % 0x8000] | BIT(15);
				}
			} else {
				tonccpy(dstA, srcA, sizeof(u16) * w);
				tonccpy(dstB, srcB, sizeof(u16) * w);
			}
		}
	} else if (boxArtColorDeband) {
		// De-banding is on but the pool only carries one field (--one-field).
		// Write it to BOTH, rather than letting queueBgSubCommitRows copy the
		// band from field A: the restore above may have put a genuinely
		// different second field down for the photo, and a blanket copy would
		// throw that away.
		for (int y = 0; y < h; y++) {
			u16 *dstA = _bgSubBuffer + (y0 + y) * 256 + x0;
			u16 *dstB = _bgSubBuffer2 + (y0 + y) * 256 + x0;
			const u16 *srcA = fieldA + y * w;
			for (int x = 0; x < w; x++) {
				u16 v = srcA[x];
				if (colorTable) v = colorTable[v % 0x8000] | BIT(15);
				dstA[x] = v;
				dstB[x] = v;
			}
		}
		oneFieldToBoth = true;
	} else {
		// De-banding is off. The record holds the de-banded PAIR, and the plain
		// image is the half of each field that was not bumped: field A is plain
		// on the even cells of the checkerboard drawBoxArt walks, field B on the
		// odd ones. Reconstructing it exactly is one select per pixel; storing a
		// third field would have cost another 11MB on the card.
		for (int y = 0; y < h; y++) {
			u16 *dstA = _bgSubBuffer + (y0 + y) * 256 + x0;
			const u16 *srcA = fieldA + y * w;
			const u16 *srcB = fieldB ? fieldB + y * w : NULL;
			for (int x = 0; x < w; x++) {
				// drawBoxArt's alternatePixel(i) is (i + i/w) & 1, and i/w is
				// just y - writing it as a divide put an __aeabi_idiv call on
				// every one of the 14,720 pixels.
				const bool alt = ((y * w + x + y) & 1) != 0;
				u16 v = (alt && srcB) ? srcB[x] : srcA[x];
				if (colorTable) v = colorTable[v % 0x8000] | BIT(15);
				dstA[x] = v;
			}
		}
	}

	endCompose(navCompose, bandY0, bandY1 - bandY0, twoFields || oneFieldToBoth);
	return true;
}

bool ThemeTextures::drawTopImageFromIndices(const unsigned char *indices, const unsigned short *pal) {
	if (ms().macroMode || _bgSubLocked || !indices || !pal) return false;
	u16 lut[256];
	for (int i = 0; i < 256; i++) {
		u16 c = (u16)(pal[i] | BIT(15));
		if (colorTable) c = (u16)(colorTable[c % 0x8000] | BIT(15));
		lut[i] = c;
	}
	stageChanged();
	for (int i = 0; i < BG_BUFFER_PIXELCOUNT; i++) _bgSubBuffer[i] = lut[indices[i]];
	// The whole screen changed, so the outgoing art rect no longer means
	// anything: the next swap must not try to restore under it.
	boxArtWidth = boxArtHeight = 0;
	queueBgSubCommit();
	return true;
}

// Redraw background over the rotating cubes bounds
void ThemeTextures::drawOverRotatingCubes() {
	// if (!rotatingCubesLoaded) return;

	extern u8 rocketVideo_height;
	extern int rocketVideo_videoYpos;

	beginBgSubModify();
	for (uint y = 0; y < rocketVideo_height; y++) {
		uint offset = (rocketVideo_videoYpos + y) * SCREEN_WIDTH;
		tonccpy(_bgSubBuffer + offset, _topBorderBuffer + offset, sizeof(u16) * SCREEN_WIDTH);
	}
	commitBgSubModify();
}

// ---- Volume HUD
//
// Macro mode's: a transient level indicator in the main screen's bar, in place
// of the persistent speaker icon (the top screen's pill is further down, placed
// by the HUD layer). The DSi
// volume buttons are hardware I2C controls the menu never scans, so a change in
// the raw volume byte between polls IS the button press. VisibilityPolicy arms
// for 100 frames on each change (holding the button keeps re-arming it), and
// Motion eases the glyph in and out over 10 frames. An idle screen costs one I2C
// read and one comparison a frame, and draws nothing.
//
// The rule every path below follows: volumeLastDraw* records what is ON THE
// SCREEN, and the glyph is only ever taken off by being painted over. The first
// cut of this HUD drew each fade step and then simply stopped drawing once the
// reveal reached 0, trusting the last step to have been faint enough to vanish.
// It was not reliable, for three separate reasons, each of which left a speaker
// icon on the status bar that nothing would ever remove:
//   - the menu loop regularly stalls for several frames, so Motion jumps from
//     (say) 32 straight to 0 and the faint steps are never drawn;
//   - the tick does not run while a preview owns the top screen, so a fade that
//     was under way when a preview came up was frozen part-way, and leaving the
//     preview repainted that stale reveal into the restored screen;
//   - on a theme with UseAlphaBlend=0, themealphablend() ignores alpha, so every
//     fade step was the glyph at full strength and the icon, once shown by the
//     first volume press, stayed for good.
// So: a reveal of 0 PAINTS the background over whatever was shown, a level
// change erases the old glyph before drawing the new one (statusIconVolumeY
// follows each level's own ink, so the two need not coincide), and a theme that
// cannot blend gets a clean cut instead of a fade.
namespace {
// What the HUD should show this frame: policy + motion, quantised for themes that
// cannot blend. Safe to call more than once in a frame: VisibilityPolicy and
// Motion both return the same answer for the same inputs and the same vblank.
int volumeHudShown(int level) {
	const unsigned raw = sys().volumeStatus();
	// level+1 so that mute (level 0) is still a real status and can show.
	const unsigned status = level < 0 ? 0u : unsigned(level + 1);
	if (!volumePolicySeeded) {
		// Seed from the first read, or frame 0 reads as a change and the menu
		// boots with a 100-frame volume flash.
		volumePolicy.previous = status;
		volumePolicy.previousGesture = raw;
		volumePolicySeeded = true;
	}
	++navVolumeHudTicks;
	const bool visible = volumePolicy.wantsVisible(status, /*overPreview=*/true, vblankCount, raw);
	const int reveal = volumeReveal.tick(visible ? 256 : 0, vblankCount);
	return tc().useAlphaBlend() ? reveal : (reveal > 0 ? 256 : 0);
}
// The screen under the HUD was just repainted from the theme background, so no
// glyph is on it any more.
void volumeHudForgetShown() { volumeLastDrawLevel = volumeLastDrawY = -99; volumeLastDrawReveal = 0; }
}

// The ONE writer of the volume rect. reveal 0 writes the background alone, which
// is how the glyph is taken off; reveal 256 is the old full-strength blit byte
// for byte (alphablend at 255 returns the glyph exactly, alpha bit included).
// No begin/commit here: every caller owns its own batch. Clipped to the screen,
// because the position comes from the theme's own config.
ITCM_CODE void ThemeTextures::paintVolumeRect(int level, int y, int reveal, bool mainScreen) {
	const Texture *tex = volumeTexture(level);
	if (!tex) return;
	const u16 *src = tex->texture();
	const int x0 = tc().volumeRenderX();
	for (uint ty = 0; ty < tex->texHeight(); ty++) {
		const int row = y + int(ty);
		for (uint tx = 0; tx < tex->texWidth(); tx++) {
			const u16 glyph = *(src++);
			const int col = x0 + int(tx);
			if (row < 0 || row >= SCREEN_HEIGHT || col < 0 || col >= SCREEN_WIDTH) continue;
			const int at = row * 256 + col;
			const u16 bg = _topBorderBuffer[at];
			const u16 val = (reveal > 0 && (glyph & BIT(15))) ? themealphablend(glyph, bg, reveal * 255 / 256) : bg;
			if (mainScreen) {
				_bgMainBuffer[at] = val;
			} else {
				_bgSubBuffer[at] = val;
				if (boxArtColorDeband) _bgSubBuffer2[at] = val;
			}
		}
	}
}

// ---- The volume HUD (top screen). The owner, 2026-09-22: the speaker in the
// status bar "still takes up that spot in the status bar"; "it should be more
// similar to something you see on iOS where it comes in animated / motion moves
// from the left side of the screen... and changes the volume with a nice custom
// UI... and then disappears after a while of inactive volume changes... and stays
// as long as you keep adjusting the volume". So: a slim pill that slides in from
// the LEFT edge - the DSi's own volume buttons are on that side - below the bar,
// in the bar's own colour, with a track that fills (the name's accent colour)
// across all 32 hardware volume steps and the theme's own speaker glyph at its
// foot. A sprite: it never touches the bar, and it shows over a preview too.
static hudPill::Look levelIs = {};   // the colours of the last picture made; body 0: none yet
namespace {
// The HUD's own speaker, authored on a 13x8 grid. The owner, 2026-09-22, of the
// theme's level glyph at the foot of the pill: "trying to communicate like how
// much volume it has still, which is redundant given... the pink bar filling up
// and down", and at mid volume it "looks like it's half filled". So the ICON says
// WHAT (a speaker, no level); the BAR says HOW MUCH; the waves only say that it
// is CHANGING and which way - one ripple out per step up, one in per step down -
// and are gone when you stop. Mute is the one state the icon itself carries.
//   '#' cone (ink)   '1' '2' '3' the three waves (accent, only while stepping)   'x' mute (ink)
// The art itself - grid, body, rim, track, fill, sun/speaker/mute glyphs and
// waves - lives in common/hudPillArt.h: the one pill design the menu and the
// Settings app both draw (DECISIONS row 118: pills behave identically
// everywhere). The pixels are the candidate's (the status bar lane's sun glyph,
// 91c5b8291). fillQ8 is the level on the VOLUME scale x 256 (the caller scales
// a brightness lane: fill*31/4), so hudPill::compose divides by HUD_VOLUME_MAX
// exactly as this file always did. The Settings lane's settings_hud_test.py
// compares this call's frames with the Settings adapter's pixel for pixel.
// ripple: 0 none, else a phase 1..12 of the current step's ripple; dir +1 out, -1 in
void composeVolumeHud(u16 *f, int fillQ8, bool mute, int ripple, int dir, bool brightness) {
    hudPill::compose(f, fillQ8, mute, brightness ? HUD_LEVEL_BRIGHTNESS : HUD_LEVEL_VOLUME,
                     ripple, dir, levelIs, true, HUD_VOLUME_MAX);   // (as over a running game: a theme that keeps its letters flat has no say in it)
}
}

// For Settings over Home, and for the loader (home_close.h HOME_LEVELS_KEY): all six, as three words.
bool ThemeTextures::levelLook(u32 three[3]) const {
	static_assert(sizeof(levelIs) == 12);
	if (!levelIs.body) return false;
	memcpy(three, &levelIs, sizeof(levelIs));
	return true;
}

// Per-frame (main loop). Top screen: the volume pill's picture. The HUD layer
// places it from the core's level lane (spec 4.4: in over 10 frames from the
// press, held 90 frames after the last one, out over 8), so this only draws what
// it shows: the level's fill gliding to each step on the core's spring (the
// file's own wobble()) and one ripple per step. Macro mode keeps its bar indicator.
#ifdef HOME_GUEST
static constexpr bool late = false;
void ThemeTextures::drawVolumeHud() {
#else
static u32 volumeHudPass = 0; static volatile bool volumeHudInPass = false;   // the main loop's last pass, and whether it is in one
void ThemeTextures::drawVolumeHud() {
	volumeHudInPass = true; drawVolumeHudPicture(false);
	volumeHudPass = vblankCount; volumeHudInPass = false;
}
// The same from the interrupt (graphics.cpp) while the main loop makes no pass - it reads the card, or a committed launch has ended it: the
// pill goes on moving there, and its bar would stand still. Nothing is read, allocated or posted for it: drawVolumeHudPicture is made twice, and
// the interrupt's has no way there (tools/host-tests/irq_stack_guard.py).
void ThemeTextures::drawVolumeHudLate() {
	if (volumeHudInPass || vblankCount - volumeHudPass <= 2 || ms().macroMode || !topBorderBufferLoaded) return;
	if (hudLayerLaneBusy(HUD_LANE_LEVEL) && !hudLayerPredicts()) drawVolumeHudPicture(true);
}
__attribute__((always_inline)) inline void ThemeTextures::drawVolumeHudPicture(const bool late) {
#endif
#ifdef HOME_GUEST
	// The theme may be another one since the game under Home started: the supervisor gives the game's display these as Home is left.
	if (levelIs.body) const_cast<HomeGuestBoot *>(hgBoot())->levels = (u32)&levelIs;
#endif
	if (late || !ms().macroMode) {
		if (!dsiFeatures() || sys().i2cBricked()) return;
		const int raw = sys().volumeStatus();
		if (raw < 0 || raw > 31) return;
		++navVolumeHudTicks;
		static unsigned generation = ~0u;
		if (generation != hudLayerGeneration()) {
			if (late) return;
			// The core starts with no level: it gets this one quietly, so the first
			// press glides and ripples from it instead of arriving on it.
			generation = hudLayerGeneration();
			HudEvent e;
			hudEvLevel(&e, HUD_EV_VOLUME, raw, HUD_VOLUME_MAX, 0)->flags = HUD_EVF_QUIET;
			hudLayerPost(e);
		}
		// The picture the next VBlank shows: the level lane as it will stand then,
		// or, at rest, the live level - so a press finds its picture already there.
		HudLaneFrame lane = {};
		const bool live = hudLayerLaneBusy(HUD_LANE_LEVEL) && hudLayerNext(HUD_LANE_LEVEL, lane) && (lane.key == HUD_LEVEL_VOLUME || lane.key == HUD_LEVEL_BRIGHTNESS);
		const bool brightness = live && lane.key == HUD_LEVEL_BRIGHTNESS;
        const int fillQ8 = live ? (brightness ? int(lane.fill)*31/4 : int(lane.fill)) : raw * 256;
		const bool mute = !brightness && (live ? int(lane.value) : raw) == 0;
		// One wave's journey per step (composeVolumeHud: a wave every 4 frames),
		// phases 2-12 from the step's frame, as the pill has always drawn them.
		const int ripple = live && lane.stepAge <= 10 ? lane.stepAge + 2 : 0;
		const int rippleDir = lane.stepDir < 0 ? -1 : 1;
		// Recompose only when the picture changes: the level, or the glyph it picks.
		static int lastFill = -1, lastRipple = -1, lastDir = 0; static bool lastMute = false, lastBrightness = false;
		static unsigned lastPalette = ~0u, lastGeneration = ~0u, lastReads = ~0u; static int writeFrame = 0;
		if (fillQ8 == lastFill && ripple == lastRipple && (!ripple || rippleDir == lastDir) && mute == lastMute && brightness == lastBrightness &&
		    barPaletteVersion == lastPalette && generation == lastGeneration && navThemeReads == lastReads) return;
		if (late && !levelIs.body) return;
		lastBrightness = brightness; lastFill = fillQ8; lastRipple = ripple; lastDir = rippleDir; lastMute = mute; lastPalette = barPaletteVersion; lastGeneration = generation; lastReads = navThemeReads;
		const u32 start = navTicks();
		if (!late) {
			// The theme's own: its bar, the ink that reads on it, and for the level its colour for what is chosen (navThemeMark). Over a running game it is the same three (levelLook).
			loadTopBorderBuffer();
			const u16 bar = _topBorderBuffer[10 * 256 + 128], ink = nav_footer_ink(tc().fontPaletteTitlebox4(), bar);
			levelIs = hudPill::look(bar, ink, hudPill::fillOn(navThemeMark(bar, ink), bar, ink));
		}
		composeVolumeHud(volHudFrames[writeFrame], fillQ8, mute, ripple, rippleDir, brightness);
		asm volatile("" ::: "memory");
		volHudReady = writeFrame; writeFrame ^= 1;
		hudLayerPending(HudPendVolume);
		++navVolumeHudComposes;
		const u32 us = navTicks() - start;
		if (us > navVolumeHudComposeMaxUs) navVolumeHudComposeMaxUs = us;
		return;
	}
	drawVolumeHudBg();
}

// VBlank, from the HUD layer (navHudLayer.h): the volume pill's newest picture
// into bank I. The layer places it.
bool hudVolumeVBlank() {
	const int f = volHudReady;
	if (f < 0) return false;
	tonccpy(SPRITE_GFX_SUB + VolHudGfx, volHudFrames[f], sizeof(volHudFrames[0]));
	volHudReady = -1;
	return true;
}

#if MENU_POWER_TAP_REPLY
u16 ThemeTextures::bottomBackdropCorner() const { return _bgMainBuffer[0]; }
// The stage the objects stand on, for the reply's colours - without making it:
// in photo mode the photo-free copy exists once an object has been drawn, and
// until then the plain top background (already in memory) stands in. A reply
// never allocates or reads the card.
const u16 *ThemeTextures::replyStageBackground() {
    if (objectBorderBuffer && !objectBorderRaw) return objectBorderBuffer.get();
    loadTopBorderBuffer();
    return _topBorderBuffer;
}
#endif

// Macro mode: the bar indicator on the main screen, as it was.
ITCM_CODE void ThemeTextures::drawVolumeHudBg() {
	if (ms().macroMode && ms().theme == TWLSettings::EThemeSaturn) return;
	if (!dsiFeatures() || sys().i2cBricked()) return;

	const int level = getVolumeLevel();
	const int shown = volumeHudShown(level);
	const int drawY = statusIconVolumeY(level);
	if (level == volumeLastDrawLevel && shown == volumeLastDrawReveal && drawY == volumeLastDrawY) return;

	const bool wasShown = volumeLastDrawReveal > 0;
	if (wasShown || shown > 0) {
		// One batch, so erasing the old glyph and drawing the new one reach the
		// screen together and nothing flickers in between. The commit is a
		// full-screen DMA, which is why the dedup above matters: it runs on the
		// frames of a gesture and never while idle.
		const u32 start = navTicks();
		const bool main = ms().macroMode;
		if (main) beginBgMainModify(); else beginBgSubModify();
		loadTopBorderBuffer();
		if (wasShown) paintVolumeRect(volumeLastDrawLevel, volumeLastDrawY, 0, main);
		if (shown > 0) paintVolumeRect(level, drawY, shown, main);
		if (main) commitBgMainModify(); else commitBgSubModify();
		const u32 us = navTicks() - start;
		++navVolumeHudComposes;
		if (us > navVolumeHudComposeMaxUs) navVolumeHudComposeMaxUs = us;
	}
	volumeLastDrawLevel = level; volumeLastDrawReveal = shown; volumeLastDrawY = drawY;
}

// Macro mode's bottomBgLoad(): the main screen, status bar included, has just
// been repainted, so nothing of the HUD is on it. Forget it and tick, which
// puts the glyph back if the HUD is still up.
ITCM_CODE void ThemeTextures::drawVolumeHudMacro() {
	volumeHudForgetShown();
	drawVolumeHudBg();
}

// gamePreview's restoreTopScreen(): drawTopBg() has just repainted the whole top
// screen inside a deferred composite that the caller will queue as one commit.
// Paint the HUD back into that same composite, at the reveal it has NOW - the
// tick does not run while a preview owns the screen, so volumeReveal.position
// can be many frames stale by then, and repainting it put back a glyph the fade
// had already finished with. No begin/commit: the caller owns the batch.
ITCM_CODE void ThemeTextures::drawVolumeHudInComposite() {
	// Nothing to paint back: on the top screen the HUD is a sprite, which a
	// repaint of the screen underneath does not touch.
}

ITCM_CODE int ThemeTextures::getVolumeLevel(void) {
	if (!dsiFeatures() || sys().i2cBricked())
		return -1;
	
	u8 volumeLevel = sys().volumeStatus();
	if (volumeLevel == 0)
		return 0;
	if (volumeLevel > 0x00 && volumeLevel < 0x07)
		return 1;
	if (volumeLevel >= 0x07 && volumeLevel < 0x11)
		return 2;
	if (volumeLevel >= 0x11 && volumeLevel < 0x1C)
		return 3;
	if (volumeLevel >= 0x1C && volumeLevel < 0x20)
		return 4;
	return -1;
}

// ---- The lid (HUD spec 4.6, customSleep in main.cpp) -----------------------------
// A pill up when the lid closed used to come back on opening - lit with the page,
// frozen at its last pose - and only then slide away, because its hold had run
// out in the dark: a restart of something already seen. Now it goes at black, in
// the one frame nobody can see, and nothing about it survives the sleep. The top
// screen's pills are the HUD layer's (navHudLayer.h): its core takes every one
// down at black and lets nothing enter until the page is lit again.
void ThemeTextures::lidHudBlack() {
	volumePolicy.eventActive = false;
	volumeReveal = {};
	if (ms().macroMode) drawVolumeHudBg();   // reveal 0 paints the bar's own pixels back over the glyph
	// The volume pill over a preview. The bar stays.
	hudLayerLidBlack();
}

void ThemeTextures::lidHudWake() {
	// The level the hardware has NOW is the baseline: a volume press made with the
	// lid shut changed the sound and shows nothing, and the next press after
	// opening shows as any press does.
	const int raw = dsiFeatures() && !sys().i2cBricked() ? int(sys().volumeStatus()) : -1;
	hudLayerLidWake(raw >= 0 && raw <= 31 ? raw : -1);   // the lid is open and the page lit, for the layer too
	if (raw < 0 || raw > 31) return;
	volumePolicy.previousGesture = unsigned(raw);
	if (ms().macroMode) {
		const int level = getVolumeLevel();   // the macro bar's policy counts levels, not steps
		volumePolicy.previous = level < 0 ? 0u : unsigned(level + 1);
	} else {
		volumePolicy.previous = unsigned(raw + 1);
	}
	volumePolicy.eventActive = false;
	volumePolicySeeded = true;
}

ITCM_CODE int ThemeTextures::getBatteryLevel(void) {
	const u8 batteryLevel = sys().batteryStatus();
	if (batteryLevel & BIT(7))
		return 7;
	if (batteryLevel == 0xF)
		return 4;
	if (batteryLevel == 0xB)
		return 3;
	if (batteryLevel == 0x7)
		return 2;
	if (batteryLevel == 0x3 || batteryLevel == 0x1)
		return 1;
	return 0;
}

void ThemeTextures::drawBatteryImage(int batteryLevel, bool drawDSiMode, bool isRegularDS) {
	// The icon's own pixels only, written the way the clock beside it writes
	// its own (drawDateTime): into the shadow, the published de-band fields and
	// VRAM, so the two change on the same frame. It used to go the stock way -
	// beginBgSubModify() read all 96 KB of VRAM back into the shadow,
	// commitBgSubModify() spun on VCOUNT and DMA'd the whole screen - and while
	// the console charges the icon changes with the clock's colon, once a
	// second: a 60-100 ms stall every second, in every view (lane/renderer-speed,
	// emulator). Inside a deferred composite, or while a preview owns VRAM, only
	// the shadow is written and the band goes out with the next commit.
	const Texture *tex = batteryTexture(batteryLevel, drawDSiMode, isRegularDS);
    // Where (lane/status-bar): the status grid's battery cell on the DSi
    // theme - the cell the bar compositor (prepareStatusBar) bakes the icon
    // into, read from the same source rows - else where the theme puts it.
    const bool aligned=ms().theme==TWLSettings::EThemeDSi && !ms().macroMode;
    const int bx=aligned?statusGrid.batteryX:tc().batteryRenderX(),by=aligned?statusGrid.batteryY:statusIconBatteryY(tex);
    const int w=aligned?statusGrid.battery.width:int(tex->texWidth()),h=aligned?StatusLayout::even(statusGrid.battery.height):int(tex->texHeight());
	const bool direct = !_bgSubDeferred && !_bgSubLocked && !clipFadeDue() && !launchCardHoldsStage() && !quickSwapWhole() && !ms().macroMode;
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        if(by+y<0||by+y>=SCREEN_HEIGHT||bx+x<0||bx+x>=SCREEN_WIDTH)continue;   // a theme may hide it beside the screen
        const int sx=aligned?statusGrid.battery.left+x:x,sy=aligned?statusGrid.batterySourceY(y):y;
        u16 val=(sx<int(tex->texWidth())&&sy<int(tex->texHeight()))?tex->texture()[sy*tex->texWidth()+sx]:0;
        if(!(val&BIT(15)))val=_topBorderBuffer[(by+y)*256+bx+x];
        const int at=(by+y)*256+bx+x;
        _bgSubBuffer[at]=val;
        if(boxArtColorDeband)_bgSubBuffer2[at]=val;
        if(direct){
#ifdef HOME_GUEST_HW
            if (!quickSwapUp()) topPixel(at,val);
#else
            BG_GFX_SUB[at]=val;
#endif
            if(boxArtColorDeband){_frameBufferBot[0][at]=val;_frameBufferBot[1][at]=val;}
        }
    }
	// Only the icon's own box goes out: at the next VBlank when the shadow was
	// all that could be written, else now.
	const int top = std::clamp(by, 0, int(SCREEN_HEIGHT)), rows = std::clamp(by + h, 0, int(SCREEN_HEIGHT)) - top;
	const int left = std::clamp(bx, 0, int(SCREEN_WIDTH)), right = std::clamp(bx + w, 0, int(SCREEN_WIDTH));
	if (rows <= 0 || right <= left) return;
	if (!direct) queueBgSubCommitRect(top, rows, left, right, true);
	else stageRowsChanged(top, top + rows);   // (a theme that puts it over the case's stage)
	if (direct && boxArtColorDeband) {
		// The VBlank's field DMA reads these rows from memory, not the cache.
		DC_FlushRange(_frameBufferBot[0] + top * 256, rows * 256 * sizeof(u16));
		DC_FlushRange(_frameBufferBot[1] + top * 256, rows * 256 * sizeof(u16));
	}
}

void ThemeTextures::drawBatteryImageMacro(int batteryLevel, bool drawDSiMode, bool isRegularDS) {
	// Start loading
	beginBgMainModify();
	const Texture *tex = batteryTexture(batteryLevel, drawDSiMode, isRegularDS);
	const u16 *src = tex->texture();
	const int batteryTop = statusIconBatteryY(tex), batteryLeft = tc().batteryRenderX();
	for (int y = batteryTop; y < batteryTop + (int)tex->texHeight(); y++) {
		for (int x = batteryLeft; x < batteryLeft + (int)tex->texWidth(); x++) {
			u16 val = *(src++);
			if (y < 0 || y >= SCREEN_HEIGHT || x < 0 || x >= SCREEN_WIDTH) continue;
			if (!(val & BIT(15))) // If transparent, restore background image
					val = _topBorderBuffer[y * 256 + x];

			_bgMainBuffer[y * 256 + x] = val;
		}
	}
	commitBgMainModify();
}

void ThemeTextures::drawBatteryImageCached() {
	if (ms().macroMode && ms().theme == TWLSettings::EThemeSaturn) return;

	int batteryLevel = getBatteryLevel();
	if (batteryLevel == 0 && showColon)	batteryLevel--;
	else if (batteryLevel == 7 && showColon)	batteryLevel++;
	if (_cachedBatteryLevel != batteryLevel) {
		_cachedBatteryLevel = batteryLevel;
		loadTopBorderBuffer();
		ms().macroMode ? drawBatteryImageMacro(batteryLevel, dsiFeatures() && !sys().i2cBricked(), sys().isRegularDS()) : drawBatteryImage(batteryLevel, dsiFeatures() && !sys().i2cBricked(), sys().isRegularDS());
	}
}

ITCM_CODE void ThemeTextures::resetCachedBatteryLevel() {
	_cachedBatteryLevel = -1;
}

// The control ink, its keyline and the measurement that chooses them all live in
// pagerContrast.h, which the host proof compiles too - so what the log reports
// and what the console draws are one expression, not two that have to be kept in
// step by hand. `light` is the backdrop lightness the caller measured:
// blitControlText() hands in navigationBackdropLight, the whole 20-row band,
// exactly as before; the pager hands in the lightness of the backdrop under the
// cluster it is about to draw, which is the only thing that pixel can see.
static inline u16 navControlKeyline(int light) { return nav_control_keyline(light); }

namespace {

// ---------------------------------------------------------------- the pager
// Two families of skin reach drawShoulders(). Most of them - the pastel theme and
// Persona among them - paint "Previous" and "Next" into ui/Lshoulder.png and
// ui/Rshoulder.png themselves and leave ShoulderL/RTextY at ThemeConfig's
// off-screen 257, so the menu's text loop never runs and the art is the whole
// side. Those skins keep exactly the behaviour they have always had: their
// artwork is theirs, and a skin we cannot see is not one to draw over.
//
// The rest - the stock skins, and any skin that ships a keycap and asks the
// menu for the word - set ShoulderL/RTextY on screen. Only those get the
// mirrored layout below, because only there do we own both words and can make
// the two sides match.
bool pagerMenuDrawsWords() {
	// The DSi menu draws its own page strip - both marks and both words - on
	// every DSi skin, and reads nothing from the skin to do it. That is the
	// point: the L and R marks are now the same authored tabs the rest of the
	// menu uses (navButtonMarks.h), so the strip no longer depends on a skin
	// shipping keycap art, nor on that art being the version without the words
	// "Previous" and "Next" painted into it. A skin that ships the old art is
	// simply not asked for it any more, and a skin that ships none is no longer
	// a blank strip. The other themes this binary serves - 3DS, Saturn, GBC -
	// keep the behaviour they have always had, including their own art.
	if (ms().theme == TWLSettings::EThemeDSi && !ms().macroMode)
		return true;
	return tc().shoulderLTextY() < SCREEN_HEIGHT && tc().shoulderRTextY() < SCREEN_HEIGHT;
}

// True when the menu, not the skin, owns every pixel of this strip.
bool pagerOwnsStrip() {
	return ms().theme == TWLSettings::EThemeDSi && !ms().macroMode;
}

// The geometry itself lives in pagerLayout.h, which the host proof compiles
// verbatim, so the numbers that ship are the numbers that were checked.
int pagerInset() {
	return pagerInsetFrom(tc().shoulderLTextX(), tc().shoulderRTextX());
}

typedef PagerInkBox PagerInk;

// The optical band of whatever was last printed into textBuf[1]: the top ink
// row down to the BASELINE, where the baseline is the last row still carrying
// at least half the ink of the busiest row. Descenders are a few columns wide
// and fall below that line; cap, digit and x-height rows do not. No font
// tables, no per-theme number - and measured over every shipped translation of
// both pager words plus "Page N / M" at every digit width it returns the same
// band centre, so every text element in the strip shares one baseline.
PagerBand pagerInkBand(int rows, int wide) {
	PagerBand band = {0, 0};
	if (wide > SCREEN_WIDTH) wide = SCREEN_WIDTH;
	int best = 0, top = -1;
	for (int y = 0; y < rows; ++y) {
		int n = 0;
		for (int x = 0; x < wide; ++x)
			if (FontGraphic::textBuf[1][y * SCREEN_WIDTH + x]) ++n;
		if (n && top < 0) top = y;
		if (n > best) best = n;
	}
	if (top < 0) return band;
	band.top = top;
	band.baseline = top;
	for (int y = top; y < rows; ++y) {
		int n = 0;
		for (int x = 0; x < wide; ++x)
			if (FontGraphic::textBuf[1][y * SCREEN_WIDTH + x]) ++n;
		if (n * 2 >= best) band.baseline = y;
	}
	return band;
}

// The keycap MARK inside its plate - the disc or letter the skin drew, not the
// bar it sits on. It is the minority side of the sprite's own luma range, so a
// dark disc on a light plate and a light disc on a dark plate both come out,
// and the split is the midpoint of the range THIS sprite occupies rather than
// any number we picked. It has to be measured rather than taken from the matte
// pass, because a plate drawn as a gradient has no single matte colour and
// survives the knockout whole - the stock DSi skin's does.
struct PagerMarkCache { const Texture *texture; int top, bottom; };
PagerMarkCache pagerMarks[4] = {{nullptr,0,0},{nullptr,0,0},{nullptr,0,0},{nullptr,0,0}};

void pagerMarkRows(const Texture *texture, unsigned slot, int &top, int &bottom) {
	PagerMarkCache &cached = pagerMarks[slot];
	if (cached.texture != texture) {
		const u16 *pixels = texture->texture();
		const int w = (int)texture->texWidth(), h = (int)texture->texHeight();
		cached.texture = texture;
		cached.top = 0;
		cached.bottom = h - 1;
		int lo = 0x7FFFFFFF, hi = -1;
		for (int i = 0; i < w * h; ++i) {
			const u16 c = pixels[i];
			if (!(c & BIT(15))) continue;
			const int l = 3 * (c & 31) + 6 * ((c >> 5) & 31) + ((c >> 10) & 31);
			if (l < lo) lo = l;
			if (l > hi) hi = l;
		}
		if (hi >= lo) {
			const int mid = (lo + hi) / 2;
			int darkCount = 0, lightCount = 0;
			int darkTop = h, darkBottom = -1, lightTop = h, lightBottom = -1;
			for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
				const u16 c = pixels[y * w + x];
				if (!(c & BIT(15))) continue;
				const int l = 3 * (c & 31) + 6 * ((c >> 5) & 31) + ((c >> 10) & 31);
				if (l < mid) {
					++darkCount;
					if (y < darkTop) darkTop = y;
					if (y > darkBottom) darkBottom = y;
				} else {
					++lightCount;
					if (y < lightTop) lightTop = y;
					if (y > lightBottom) lightBottom = y;
				}
			}
			if (darkBottom >= 0 && (lightBottom < 0 || darkCount <= lightCount)) {
				cached.top = darkTop; cached.bottom = darkBottom;
			} else if (lightBottom >= 0) {
				cached.top = lightTop; cached.bottom = lightBottom;
			}
		}
	}
	top = cached.top;
	bottom = cached.bottom;
}

// The ink box of whatever was last printed into textBuf[1]. calcWidth()
// measures the ADVANCE box, which carries a blank column on each side; centring
// "Page N / M" on it is what left the old label up to a pixel off centre while
// the titles below it were centred on their ink.
PagerInk pagerInkBox(int rows, int wide) {
	int x0 = SCREEN_WIDTH, x1 = -1, y0 = rows, y1 = -1;
	if (wide > SCREEN_WIDTH) wide = SCREEN_WIDTH;
	for (int y = 0; y < rows; ++y) {
		for (int x = 0; x < wide; ++x) {
			if (!FontGraphic::textBuf[1][y * SCREEN_WIDTH + x]) continue;
			if (x < x0) x0 = x;
			if (x > x1) x1 = x;
			if (y < y0) y0 = y;
			if (y > y1) y1 = y;
		}
	}
	if (x1 < 0) { PagerInk none = {0, 0, 0, 0}; return none; }
	PagerInk ink = {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
	return ink;
}

// Printing a word, measuring it and throwing it away is not free, and
// drawShoulders() runs on every redraw of the list. The measurement only
// changes when the font or the language changes, so it is taken once.
struct PagerWords {
	const FontGraphic *font;
	const char *prev, *next;
	size_t prevLen, nextLen;
	bool words;             // both words, or the chevron alone on both sides
	PagerInk prevInk, nextInk;
	PagerBand prevBand, nextBand;
	int sideWidth;          // chevron + gap + word, in visible-ink pixels
	bool valid;
};
PagerWords pagerWords = {nullptr, nullptr, nullptr, 0, 0, false, {0, 0, 0, 0}, {0, 0, 0, 0},
                         {0, 0}, {0, 0}, 0, false};

// MEASURE WHAT IS ACTUALLY DRAWN. The `true` at the end of print() is the
// control-text path: the system font when it carries the whole string, this
// font anti-aliased when it does not (navSystemFont.h). The strip is printed
// into textBuf[1] exactly as it will be stamped and measured there, so
// pagerInkBox() / pagerInkBand() below measure the pixels pagerStamp() is
// about to lay down, whichever font drew them, and the proof measures the
// same ones. controlHeight() is the rows the system font can reach on this
// font's frame, its descenders included.
PagerInk pagerMeasure(FontGraphic *font, const std::u16string &text) {
	const int rows = font->controlHeight();
	toncset16(FontGraphic::textBuf[1], 0, SCREEN_WIDTH * rows);
	font->print(0, 0, true, text, Alignment::left, FontPalette::overlay, false, true);
	return pagerInkBox(rows, font->calcWidth(text, true));
}

// print once, measure both the ink box and the optical band
PagerInk pagerMeasureBand(FontGraphic *font, const std::u16string &text, PagerBand &band) {
	const int rows = font->controlHeight();
	toncset16(FontGraphic::textBuf[1], 0, SCREEN_WIDTH * rows);
	font->print(0, 0, true, text, Alignment::left, FontPalette::overlay, false, true);
	const int wide = font->calcWidth(text, true);
	band = pagerInkBand(rows, wide);
	return pagerInkBox(rows, wide);
}

const PagerWords &pagerLayout(FontGraphic *font) {
	if (pagerWords.valid && pagerWords.font == font
	    && pagerWords.prev == STR_PAGER_PREV.c_str() && pagerWords.next == STR_PAGER_NEXT.c_str()
	    && pagerWords.prevLen == STR_PAGER_PREV.size() && pagerWords.nextLen == STR_PAGER_NEXT.size())
		return pagerWords;

	pagerWords.font = font;
	pagerWords.prev = STR_PAGER_PREV.c_str();
	pagerWords.next = STR_PAGER_NEXT.c_str();
	pagerWords.prevLen = STR_PAGER_PREV.size();
	pagerWords.nextLen = STR_PAGER_NEXT.size();
	pagerWords.prevInk = pagerMeasureBand(font, FontGraphic::utf8to16(STR_PAGER_PREV),
	                                      pagerWords.prevBand);
	pagerWords.nextInk = pagerMeasureBand(font, FontGraphic::utf8to16(STR_PAGER_NEXT),
	                                      pagerWords.nextBand);

	// The rule that holds in every language without per-language tuning: the
	// two words either measure the same, or neither is drawn. Nothing is ever
	// squashed to make them match. Most translations of "previous" are far
	// longer than their "next", so most languages get the chevron alone - and
	// a chevron pair is still a balanced, readable pager.
	pagerWords.words = pagerWordsMatch(pagerWords.prevInk.w, pagerWords.nextInk.w);
	pagerWords.sideWidth = pagerSideWidth(pagerWords.prevInk.w, pagerWords.nextInk.w);
	pagerWords.valid = true;
	return pagerWords;
}

// The clear space the page label has to fit in: between the two side blocks,
// symmetric about x=128 because the side blocks are.
// The figure without rasterising anything. pageCounterFits() is reached
// from navPageOnBottom() and can land while text is being composed, so it must
// not touch textBuf. Advance widths are never narrower than the ink, so this
// is the conservative side of the exact answer: a label this says fits always
// fits when it is drawn.
int pagerLabelHalfWidthEstimate(FontGraphic *font) {
	if (!pagerMenuDrawsWords()) return -1;
	const int prev = font->calcWidth(FontGraphic::utf8to16(STR_PAGER_PREV), true);
	const int next = font->calcWidth(FontGraphic::utf8to16(STR_PAGER_NEXT), true);
	// The strip the menu owns is narrower at the ends than the chevron strip was
	// - the tab starts 2 from the screen edge where the chevron started 18 - so
	// it has to be asked its own question. Asking the chevron's would say the
	// page label has eight fewer pixels a side than it really has, and send the
	// counter down to the bottom bar in languages where it would have fitted.
	if (pagerOwnsStrip()) {
		const int gap = navMarkWordGap(font->calcWidth(u" ", true));
		return pagerLabelHalf(NAV_PAGER_EDGE, pagerOwnedSideWidth(prev, next, gap));
	}
	return pagerLabelHalf(pagerInset(), pagerSideWidth(prev, next));
}

// The legacy strip's chevron is artwork on the font's 0..3 levels, drawn at
// one ink level: its level 2 and 3 pixels. It has no level-1 pixel at all, so
// that is every pixel it has - exactly the mask the old per-glyph threshold
// rule decided for it, without the rule.
bool pagerChevronInk(int x, int y) {
	return pagerChevron[y][x] >= 2;
}

// The adaptive ink and keyline are pagerContrast.h's, which the host proof
// compiles as well. Only the screen's own clip bounds are supplied here.
void pagerScanBox(const u16 *dst, int x0, int y0, int w, int h, PagerScan &s) {
	pager_scan_box(dst, SCREEN_WIDTH, SCREEN_WIDTH, SCREEN_HEIGHT, x0, y0, w, h, &s);
}

// One element - a word, the page label, or a chevron - onto the
// backdrop, with V54's one-pixel keyline around it where the measurement asked
// for one.
//
// WHY THE KEYLINE IS NOT MEASURED. It is generated here, from the mask, and is
// never written into textBuf[1] - so pagerInkBox() and pagerInkBand(), which
// read textBuf[1], cannot see it. That is deliberate rather than incidental.
// The keyline is a 1px 4-connected dilation of the element's own ink, so it
// grows every element's drawn extent by exactly one pixel on all four sides,
// identically: the distance from the number to each cluster is unchanged, the
// number's ink still straddles x=128, and each element's ink centre is where it
// was. Feeding it into the band rule instead would move the baseline - the
// dilation adds rows unevenly, so "the last row carrying half the ink of the
// busiest row" would land somewhere else - and the strip would sit off its own
// axis. The line is a contrast guard, not a letterform: the eye reads the
// glyph's centre, and the glyph is what is measured.
inline bool pagerInkNear(const PagerInk &src, int x, int y) {
	static const int dx[4] = {-1, 1, 0, 0}, dy[4] = {0, 0, -1, 1};
	for (int k = 0; k < 4; ++k) {
		const int nx = x + dx[k], ny = y + dy[k];
		if (nx < 0 || nx >= src.w || ny < 0 || ny >= src.h) continue;
		if (FontGraphic::textBuf[1][(src.y + ny) * SCREEN_WIDTH + src.x + nx]) return true;
	}
	return false;
}

void pagerStamp(u16 *dst, u16 *deband, const PagerInk &src, int dstX, int dstY,
                const PagerVerdict &v, int contrast) {
	const u16 ink = v.ink, keyline = v.keyline;
	// One pixel wider only when this cluster asked for the outline; with it off
	// the rect is the ink box exactly, and nothing but ink is written - not even
	// inside a counter, where a 4-neighbour test would otherwise find ink.
	const int edge = v.outline ? 1 : 0;
	for (int y = -edge; y < src.h + edge; ++y) {
		const int py = dstY + y;
		if (py < 0 || py >= SCREEN_HEIGHT) continue;
		for (int x = -edge; x < src.w + edge; ++x) {
			const int px = dstX + x;
			if (px < 0 || px >= SCREEN_WIDTH) continue;
			const bool inside = (x >= 0 && x < src.w && y >= 0 && y < src.h);
			const int level = inside
				? FontGraphic::textBuf[1][(src.y + y) * SCREEN_WIDTH + src.x + x] : 0;
			u16 val;
			if (level & NAV_TEXT_FACE) {
				// A mark's FACE - its enclosed interior (navButtonMarks.h),
				// flagged apart from any glyph level (FontGraphic.h). The face
				// exists only to stop the keyline leaving backdrop-coloured
				// specks inside a ring or a tab, so it is painted only when
				// this cluster asked for a keyline at all. With no keyline the
				// mark is simply hollow and the bar shows through it, which is
				// what a hollow mark should look like.
				if (!edge) continue;
				val = themealphablend(keyline, dst[py * SCREEN_WIDTH + px], (u8)contrast);
			} else if (level) {
				// The system font is all level 3. Levels 1 and 2 are a word
				// the system font does not carry, drawn anti-aliased in the
				// theme's font, blended the way every other anti-aliased word
				// on this screen is.
				int alpha = (level % 4) == 3 ? 255 : (level % 4) == 2 ? 224 : 128;
				alpha = alpha * contrast / 255;
				val = themealphablend(ink, dst[py * SCREEN_WIDTH + px], (u8)alpha);
			} else {
				if (!edge || !pagerInkNear(src, x, y)) continue;
				// The dead side's keyline takes the dead side's contrast, so a
				// quietened word is not given a full-strength outline. At 255
				// this is the opaque line blitControlText writes.
				val = themealphablend(keyline, dst[py * SCREEN_WIDTH + px], (u8)contrast);
			}
			dst[py * SCREEN_WIDTH + px] = val;
			if (deband) deband[py * SCREEN_WIDTH + px] = val;
		}
	}
}

void pagerStampChevron(u16 *dst, u16 *deband, int dstX, int dstY, bool pointLeft,
                       const PagerVerdict &v, int contrast) {
	const u16 ink = v.ink, keyline = v.keyline;
	const int edge = v.outline ? 1 : 0;
	for (int y = -edge; y < PAGER_CHEVRON_H + edge; ++y) {
		const int py = dstY + y;
		if (py < 0 || py >= SCREEN_HEIGHT) continue;
		for (int x = -edge; x < PAGER_CHEVRON_W + edge; ++x) {
			const int px = dstX + x;
			if (px < 0 || px >= SCREEN_WIDTH) continue;
			const bool inside = (x >= 0 && x < PAGER_CHEVRON_W && y >= 0 && y < PAGER_CHEVRON_H);
			u16 val;
			if (inside && pagerChevronInk(pointLeft ? x : PAGER_CHEVRON_W - 1 - x, y)) {
				// One ink level, so the only weight left is the side's own
				// contrast - exactly what a word in the system font carries.
				val = themealphablend(ink, dst[py * SCREEN_WIDTH + px], (u8)contrast);
			} else {
				if (!edge) continue;
				bool touching = false;
				static const int kx[4] = {-1, 1, 0, 0}, ky[4] = {0, 0, -1, 1};
				for (int k = 0; k < 4 && !touching; ++k) {
					const int nx = x + kx[k], ny = y + ky[k];
					if (nx < 0 || nx >= PAGER_CHEVRON_W || ny < 0 || ny >= PAGER_CHEVRON_H) continue;
					touching = pagerChevronInk(pointLeft ? nx : PAGER_CHEVRON_W - 1 - nx, ny);
				}
				if (!touching) continue;
				val = themealphablend(keyline, dst[py * SCREEN_WIDTH + px], (u8)contrast);
			}
			dst[py * SCREEN_WIDTH + px] = val;
			if (deband) deband[py * SCREEN_WIDTH + px] = val;
		}
	}
}
}

bool ThemeTextures::pageCounterFits() {
	if (!smallFont() || !_leftShoulderTexture || !_rightShoulderTexture) return false;
	const std::string page = navPageLabel();
	if (page.empty()) return false;
	// The advance box is never narrower than the ink, so testing it keeps this
	// conservative: a label that fits by this test always fits when drawn.
	const int wide = smallFont()->calcWidth(FontGraphic::utf8to16(page), true);
	const int half = pagerLabelHalfWidthEstimate(smallFont());
	if (half >= 0) return wide <= 2 * half;
	// Skins whose art carries the words keep the old measurement: the clear
	// space really is the gap between the two shoulder graphics.
	const int left = std::max(0, tc().shoulderLRenderX() + (int)_leftShoulderTexture->texWidth() + 4);
	const int right = std::min(256, tc().shoulderRRenderX() - 4);
	return wide <= right - left;
}

namespace {
struct NavigationMatteCache {
	const Texture *texture = nullptr;
	std::unique_ptr<u8[]> mask;
};
NavigationMatteCache navigationMattes[4];
const u8 *navigationMatte(const Texture *texture, unsigned slot) {
	auto &cached = navigationMattes[slot];
	if (cached.texture == texture) return cached.mask.get();
	cached.texture = texture;
	cached.mask.reset();
	const int w = texture->texWidth(), h = texture->texHeight();
	if (w < 1 || w > 256 || h < 1 || h > 192) return nullptr;
	auto matte = [](const Texture *texture,u16 &color) {
		const u16 *pixels = texture->texture();
		const int w = texture->texWidth(), count = w*texture->texHeight();
		if (!count) return false;
		const u16 corners[] = {pixels[0],pixels[w-1],pixels[count-w],pixels[count-1]};
		int most = count/4;
		bool found = false;
		for (u16 candidate : corners) {
		if (!(candidate & BIT(15))) continue;
		int cornersMatched = 0, matches = 0;
		for (u16 corner : corners) cornersMatched += corner == candidate;
		if (cornersMatched < 2) continue;
		for (int i = 0; i < count; ++i) matches += pixels[i] == candidate;
		if (matches > most) { most = matches; color = candidate; found = true; }
		}
		return found;
	};
	u16 color;
	if (!matte(texture,color)) return nullptr;
	std::unique_ptr<u8[]> mask(new (std::nothrow) u8[w*h]);
	std::unique_ptr<u16[]> queue(new (std::nothrow) u16[w*h]);
	if (!mask || !queue) return nullptr;
	nav_outer_matte(texture->texture(),w,h,color,mask.get(),queue.get());
	cached.mask = std::move(mask);
	return cached.mask.get();
}
}

// One block of control text onto the top-screen backdrop, with the same
// one-pixel keyline drawGameCaseControls gives the hint strip.  System-font text
// has no anti-aliased edge to soften it against artwork, so the keyline is what
// keeps "Previous", "Next" and "Page n / m" readable over a bright cover - and
// like the ink, its colour comes from the BACKDROP, never from the ink itself.
// The rect is walked one pixel wider than the glyph box so the keyline is not
// clipped off the outside edge of a word.
void ThemeTextures::blitControlText(int posX, int posY, int width, int height, u16 ink, bool shaded) {
	stageRowsChanged(posY - 1, posY + height + 1);
	// The legacy word blocks keep the whole band's lightness, exactly as before.
	const u16 keyline = navControlKeyline(navigationBackdropLight);
	for (int y = -1; y <= height; y++) {
		if (posY + y < 0 || posY + y >= SCREEN_HEIGHT) continue;
		for (int x = -1; x <= width; x++) {
			if (posX + x < 0 || posX + x >= SCREEN_WIDTH) continue;
			const int dst = (posY + y) * SCREEN_WIDTH + (posX + x);
			const bool inside = (x >= 0 && x < width && y >= 0 && y < height);
			const int px = inside ? FontGraphic::textBuf[1][y * SCREEN_WIDTH + x] : 0;
			u16 val = _bgSubBuffer[dst];
			if (px) {
				val = themealphablend(shaded ? ink : BG_PALETTE[px], val,
					(px % 4) == 3 ? 255 : ((px % 4) < 2 ? 128 : 224));
			} else {
				bool touching = false;
				for (int k = 0; k < 4 && !touching; k++) {
					const int nx = x + (k == 0 ? -1 : k == 1 ? 1 : 0);
					const int ny = y + (k == 2 ? -1 : k == 3 ? 1 : 0);
					if (nx < 0 || nx >= width || ny < 0 || ny >= height) continue;
					touching = FontGraphic::textBuf[1][ny * SCREEN_WIDTH + nx] != 0;
				}
				if (!touching) continue;
				val = keyline;
			}
			_bgSubBuffer[dst] = val;
			if (boxArtColorDeband) _bgSubBuffer2[dst] = val;
		}
	}
}

void ThemeTextures::drawShoulders(bool LShoulderActive, bool RShoulderActive, bool composingRestore) {
	if (!composingRestore && gamePreviewOwnsTopScreen()) return;

	const Texture *rightTex = RShoulderActive ? _rightShoulderTexture.get() : _rightShoulderGreyedTexture.get();
	const Texture *leftTex = LShoulderActive ? _leftShoulderTexture.get() : _leftShoulderGreyedTexture.get();
	// Blind review (v58d-v57q-blind-review-20260918, v57q should-fix): both
	// shoulder textures and the small font are dereferenced below without a
	// check, and the per-cluster backdrop scan leans on the same region. A read
	// through NULL aborts on this toolchain - which is exactly how the
	// fresh-install nitroFS defect showed up - so a skin that fails to supply
	// its shoulder art would take the menu down instead of drawing nothing.
	// Pre-existing since before v57q; guarded here because the new code makes
	// the path busier. Before beginBgSubModify(), so the early exit leaves no
	// half-started edit behind.
	if (!leftTex || !rightTex || !smallFont()) return;

	// The strip is the menu's own from edge to edge: nothing of it is read back, and it alone goes out, with the next blank.
	// (Any other: the whole screen read back, drawn on and sent, the end of the picture waited for: most of a refresh.)
	const bool stripOnly = !composingRestore && pagerOwnsStrip() && !_bgSubLocked;
	pagerRode = -1;
#if NAV_FOLDER_POP
	const bool folder = stripOnly && NavFolderPop::lineOpens(_bgSubBuffer + NAV_BAR_TOP * 256, boxArtColorDeband ? _bgSubBuffer2 + NAV_BAR_TOP * 256 : nullptr);   // (first: from here on a folder that moves by itself leaves these rows alone)
	const u32 waiting = stripOnly ? beginCompose(NavFolderPop::byItself() ? NAV_BAR_TOP : 0) : 0;   // it is not held up by them
#else
	const u32 waiting = stripOnly ? beginCompose() : 0;
#endif
	if (!stripOnly) beginBgSubModify();

	const u16 *rightSrc = rightTex->texture();
	const u16 *leftSrc = leftTex->texture();

	// Restore the shaded theme backdrop, then preserve each graphic's original
	// colours and enclosed details over it. Masks are cached, never rebuilt
	// during scrolling or animation.
	const bool shadedNavigation = ms().theme == TWLSettings::EThemeDSi && !ms().macroMode;
	if (shadedNavigation) loadTopBorderBuffer();
    const u16 *background = objectPhotoHidden ? objectTopBorder() : _topBorderBuffer;
	const u16 ink = (navigationBackdropLight < 155 ? RGB15(30,30,31) : RGB15(3,4,5)) | BIT(15);
	const u8 *leftMask = shadedNavigation ? navigationMatte(leftTex,LShoulderActive ? 0 : 1) : nullptr;
	const u8 *rightMask = shadedNavigation ? navigationMatte(rightTex,RShoulderActive ? 2 : 3) : nullptr;
	// The menu draws the whole strip itself, so the band it draws into is the
	// band it owns - all 20 rows - rather than whatever rows a skin's keycap art
	// happened to cover. Otherwise a skin with short art would leave the rows
	// above and below it carrying the previous frame's pixels.
	const bool ownsStrip = pagerOwnsStrip();
	if (shadedNavigation) {
		loadTopBorderBuffer();
		const int top = ownsStrip ? NAV_BAR_TOP
			: std::max(0,std::min(tc().shoulderLRenderY(),tc().shoulderRRenderY()));
		const int bottom = ownsStrip ? NAV_BAR_BOTTOM + 1
			: std::min(192,std::max(tc().shoulderLRenderY()+(int)leftTex->texHeight(),tc().shoulderRRenderY()+(int)rightTex->texHeight()));
		for (int y = top; y < bottom; ++y) for (int x = 0; x < 256; ++x) {
			_bgSubBuffer[y*256+x] = background[y*256+x];
			if (boxArtColorDeband) _bgSubBuffer2[y*256+x] = background[y*256+x];
		}
	}

	// THE SKIN'S KEYCAP ART IS NOT DRAWN ON THE DSi THEME AT ALL any more - not
	// the plain pictures, not the ui/*_photo ones a skin ships for when photos
	// are on, not the greyed pair. The menu draws its own L and R tabs below, so
	// the strip cannot depend on which version of a skin's shoulder pictures
	// happens to be installed: a card carrying the older art, with the words
	// "Previous" and "Next" painted into the pictures, now draws exactly the
	// same strip as one carrying the newer art.
	//
	// The other themes keep what they had. Neither direction can page means the
	// keycaps are controls that do nothing, and the bottom bar already sprites a
	// page arrow only for a direction that can page (graphics.cpp:959-962).
	const bool pagerHidesKeycaps = ownsStrip
		|| (pagerMenuDrawsWords() && !LShoulderActive && !RShoulderActive
		    && ms().theme == TWLSettings::EThemeDSi && !ms().macroMode);

	// Draw R Shoulder
	if (!pagerHidesKeycaps) for (int y = tc().shoulderRRenderY(); y < tc().shoulderRRenderY() + (int)rightTex->texHeight(); y++) {
		for (int x = tc().shoulderRRenderX(); x < tc().shoulderRRenderX() + (int)rightTex->texWidth(); x++) {
			u16 val = *(rightSrc++);
			if (y < 0 || y >= SCREEN_HEIGHT || x < 0 || x >= SCREEN_WIDTH) continue;
			if (rightMask && !rightMask[(y-tc().shoulderRRenderY())*rightTex->texWidth()+x-tc().shoulderRRenderX()]) continue;
			if (val >> 15) { // Do not render transparent pixel
				_bgSubBuffer[y * 256 + x] = val;
				if (boxArtColorDeband) {
					_bgSubBuffer2[y * 256 + x] = val;
				}
			}
		}
	}
	// The legacy per-side word. Skins that bake the word into their art leave
	// ShoulderRTextY off screen, so this has always been a no-op for them; the
	// mirrored pager below replaces it for the skins that do use it.
	if (!pagerMenuDrawsWords()) {
		const int rows = smallFont()->controlHeight();
		toncset16(FontGraphic::textBuf[1], 0, SCREEN_WIDTH * rows);
		smallFont()->print(0, 0, true, STR_NEXT, Alignment::left, RShoulderActive ? FontPalette::overlay : FontPalette::disabled, false, true);
		const int width = smallFont()->calcWidth(STR_NEXT, true);
		// Copy text to background
		const int align = tc().shoulderRTextAlign();
		const int posX = tc().shoulderRTextX() - (align < 0 ? width : align == 0 ? width/2 : 0), posY = tc().shoulderRTextY();
		blitControlText(posX, posY, width, rows, ink, shadedNavigation);
	}

	// Draw L Shoulder
	if (!pagerHidesKeycaps) for (int y = tc().shoulderLRenderY(); y < tc().shoulderLRenderY() + (int)leftTex->texHeight(); y++) {
		for (int x = tc().shoulderLRenderX(); x < tc().shoulderLRenderX() + (int)leftTex->texWidth(); x++) {
			u16 val = *(leftSrc++);
			if (y < 0 || y >= SCREEN_HEIGHT || x < 0 || x >= SCREEN_WIDTH) continue;
			if (leftMask && !leftMask[(y-tc().shoulderLRenderY())*leftTex->texWidth()+x-tc().shoulderLRenderX()]) continue;
			if (val >> 15) { // Do not render transparent pixel
				_bgSubBuffer[y * 256 + x] = val;
				if (boxArtColorDeband) {
					_bgSubBuffer2[y * 256 + x] = val;
				}
			}
		}
	}
	if (!pagerMenuDrawsWords()) {
		const int rows = smallFont()->controlHeight();
		toncset16(FontGraphic::textBuf[1], 0, SCREEN_WIDTH * rows);
		smallFont()->print(0, 0, true, STR_PREV, Alignment::left, LShoulderActive ? FontPalette::overlay : FontPalette::disabled, false, true);
		const int width = smallFont()->calcWidth(STR_PREV, true);
		// Copy text to background
		const int align = tc().shoulderLTextAlign();
		const int posX = tc().shoulderLTextX() - (align < 0 ? width : align == 0 ? width/2 : 0), posY = tc().shoulderLTextY();
		blitControlText(posX, posY, width, rows, ink, shadedNavigation);
	}

	// The page counter belongs between Previous and Next whenever that space
	// is available. The backdrop pass above clears the old digits/view label.
	if (ms().theme == TWLSettings::EThemeDSi && !ms().macroMode) {
		FontGraphic *counterFont = smallFont();
		u16 *deband = boxArtColorDeband ? _bgSubBuffer2 : nullptr;
		// Legacy themes bake the labels into the shoulder textures and disable
		// text with an off-screen Y (257). Use the actual visible button band.
		const int bandTop = std::max(0, std::min(tc().shoulderLRenderY(), tc().shoulderRRenderY()));
		const int bandBottom = std::min(192, std::max(tc().shoulderLRenderY() + (int)leftTex->texHeight(),
			tc().shoulderRRenderY() + (int)rightTex->texHeight()));
		const int y0 = bandTop + (bandBottom - bandTop - counterFont->height()) / 2;
		const auto page = navPageLabel();
		const bool mirrored = pagerMenuDrawsWords();

		// The two sides, built from the same parts and laid out from each
		// screen edge inwards, so the space either side of the page label is
		// the same whatever the words measure. A direction that cannot page is
		// drawn in the same ink at reduced contrast - never a second colour -
		// and when neither can page, which is every folder of 40 items or
		// fewer, nothing is drawn at all. That matches what the bottom bar
		// already does: graphics.cpp only sprites a page arrow for a direction
		// that can actually page.
		if (mirrored && (LShoulderActive || RShoulderActive)) {
			const PagerWords &lay = pagerLayout(counterFont);
			const int pageWidth = page.empty() ? 0
				: counterFont->calcWidth(FontGraphic::utf8to16(page), true);
			PagerBand labelBand = {0, 0};
			const PagerInk label = page.empty() ? lay.prevInk
				: pagerMeasureBand(counterFont, FontGraphic::utf8to16(page), labelBand);
			if (page.empty()) labelBand = lay.prevBand;

			PagerPlan plan;
			if (ownsStrip) {
				// ONE AXIS FOR EVERY BAR IN THE MENU: row 181, shared with the
				// bottom bar and with the hint strip that replaces this strip
				// when the details page opens. It used to be 183, taken off
				// whatever height a skin happened to hang its keycap art at,
				// which is why this strip sat a pixel and a half below the one
				// that succeeds it. The words are placed from the font's own
				// cap-height centre rather than from their measured ink, so a
				// translation with no capital in it keeps the same baseline.
				plan = pagerOwnedPlan(navMarkWordGap(counterFont->calcWidth(u" ", true)),
					navBarTextY(counterFont->capCentreRow()),
					lay.prevInk, lay.nextInk, label, pageWidth);
			} else {
				// One optical axis for the strip, taken off the keycap MARK on each
				// side. ShoulderL/RTextY says only whether the menu draws the words;
				// where they sit follows the art, because the skin owns the art.
				int lTop = 0, lBottom = 0, rTop = 0, rBottom = 0;
				pagerMarkRows(leftTex, LShoulderActive ? 0 : 1, lTop, lBottom);
				pagerMarkRows(rightTex, RShoulderActive ? 2 : 3, rTop, rBottom);
				const int axis2 = pagerAxis2(
					pagerMarkAxis2(tc().shoulderLRenderY(), lTop, lBottom),
					pagerMarkAxis2(tc().shoulderRRenderY(), rTop, rBottom));
				plan = pagerPlan(pagerInset(), axis2,
					lay.prevInk, lay.prevBand, lay.nextInk, lay.nextBand,
					label, labelBand, pageWidth);
			}
			const int liveL = LShoulderActive ? 255 : PAGER_DISABLED_CONTRAST;
			const int liveR = RShoulderActive ? 255 : PAGER_DISABLED_CONTRAST;

			// THREE clusters - the left mark and word, the page label, the right
			// mark and word - each decided off the backdrop under itself, all
			// before the first stamp, because a stamp changes what the next one
			// would measure. Left and right normally agree, which is what keeps
			// the two sides a mirror of each other; the label is free to differ,
			// and on the stock white skin it must, because the plates at the ends
			// and the band in the middle are nothing like each other.
			//
			// The ink follows the same rule: a direction that cannot page is
			// still the SAME colour as its live twin at reduced contrast, and
			// themealphablend() blends it against the destination, so a dead side
			// quietens toward its own local backdrop and not toward a global one.
			//
			// On the strip the menu owns, the mark is the authored L or R tab,
			// printed as a glyph exactly as every other mark in the menu is, so
			// the same measure-then-stamp path draws it and no second kind of
			// artwork exists on this strip at all.
			PagerInk tabL = {0, 0, 0, 0}, tabR = {0, 0, 0, 0};
			if (ownsStrip) {
				tabL = pagerMeasure(counterFont, u"\uE004");
				tabR = pagerMeasure(counterFont, u"\uE005");
			}
			PagerScan sL = pager_scan_new(), sR = pager_scan_new(), sC = pager_scan_new();
			if (ownsStrip) {
				pagerScanBox(_bgSubBuffer, plan.chevronLX, plan.chevronY + tabL.y,
				             tabL.w, tabL.h, sL);
				pagerScanBox(_bgSubBuffer, plan.chevronRX, plan.chevronY + tabR.y,
				             tabR.w, tabR.h, sR);
			} else {
				pagerScanBox(_bgSubBuffer, plan.chevronLX, plan.chevronY,
				             PAGER_CHEVRON_W, PAGER_CHEVRON_H, sL);
				pagerScanBox(_bgSubBuffer, plan.chevronRX, plan.chevronY,
				             PAGER_CHEVRON_W, PAGER_CHEVRON_H, sR);
			}
			if (plan.words) {
				pagerScanBox(_bgSubBuffer, plan.wordLX, plan.wordY + lay.prevInk.y,
				             lay.prevInk.w, lay.prevInk.h, sL);
				pagerScanBox(_bgSubBuffer, plan.wordRX, plan.wordY + lay.nextInk.y,
				             lay.nextInk.w, lay.nextInk.h, sR);
			}
			const bool labelDrawn = !page.empty() && plan.labelFits;
			if (labelDrawn)
				pagerScanBox(_bgSubBuffer, plan.labelInkX, plan.labelY + label.y,
				             label.w, label.h, sC);
			const PagerVerdict vL = pager_decide(&sL, navigationBackdropLight);
			const PagerVerdict vR = pager_decide(&sR, navigationBackdropLight);
			const PagerVerdict vC = pager_decide(&sC, navigationBackdropLight);

			if (ownsStrip) {
				// Re-measured because the page label was rasterised over textBuf
				// between the measurement above and here.
				tabL = pagerMeasure(counterFont, u"\uE004");
				pagerStamp(_bgSubBuffer, deband, tabL, plan.chevronLX, plan.chevronY + tabL.y, vL, liveL);
				tabR = pagerMeasure(counterFont, u"\uE005");
				pagerStamp(_bgSubBuffer, deband, tabR, plan.chevronRX, plan.chevronY + tabR.y, vR, liveR);
			} else {
				pagerStampChevron(_bgSubBuffer, deband, plan.chevronLX, plan.chevronY, true, vL, liveL);
				pagerStampChevron(_bgSubBuffer, deband, plan.chevronRX, plan.chevronY, false, vR, liveR);
			}

			if (plan.words) {
				const PagerInk prev = pagerMeasure(counterFont, FontGraphic::utf8to16(STR_PAGER_PREV));
				pagerStamp(_bgSubBuffer, deband, prev, plan.wordLX, plan.wordY + prev.y, vL, liveL);
				const PagerInk next = pagerMeasure(counterFont, FontGraphic::utf8to16(STR_PAGER_NEXT));
				pagerStamp(_bgSubBuffer, deband, next, plan.wordRX, plan.wordY + next.y, vR, liveR);
			}

			// The label has to be re-measured whenever something has been printed
			// over textBuf since it was measured. On the legacy path with
			// plan.words false - German, Russian - nothing has, and `label` is
			// still that measurement, so a second rasterisation would be the
			// first one repeated; v57p found that and skipped it. On the strip
			// the menu owns, the two tabs ARE rasterised in between, so the skip
			// does not apply there and the label has to be measured again or it
			// would be stamped from the R tab's pixels. The advance-box fits test
			// is the one pageCounterFits() uses, so the label is never drawn here
			// and on the bottom bar at the same time.
			if (labelDrawn) {
				const PagerInk again = (plan.words || ownsStrip)
					? pagerMeasure(counterFont, FontGraphic::utf8to16(page)) : label;
				pagerStamp(_bgSubBuffer, deband, again, plan.labelInkX, plan.labelY + again.y, vC, 255);
			}
		} else if (!page.empty() && !mirrored) {
			// Skins that carry the words in their art keep the layout they
			// have always had.
			const int left = std::max(0, tc().shoulderLRenderX() + (int)leftTex->texWidth() + 4);
			const int right = std::min(256, tc().shoulderRRenderX() - 4);
			const int pageWidth = counterFont->calcWidth(FontGraphic::utf8to16(page), true);
			if (pageWidth <= right - left) {
				const PagerInk label = pagerMeasure(counterFont, FontGraphic::utf8to16(page));
				const int x0 = left + (right - left - pageWidth) / 2;
				if (label.w > 0) {
					PagerScan sC = pager_scan_new();
					pagerScanBox(_bgSubBuffer, x0 + label.x, y0 + label.y, label.w, label.h, sC);
					const PagerVerdict vC = pager_decide(&sC, navigationBackdropLight);
					pagerStamp(_bgSubBuffer, deband, label, x0 + label.x, y0 + label.y, vC, 255);
				}
			}
		}
	}
	if (stripOnly) {
		pagerKeep(navLibraryRecent(), pagerKey(LShoulderActive, RShoulderActive));
#if NAV_FOLDER_POP
		if (folder) NavFolderPop::lineCloses(_bgSubBuffer + NAV_BAR_TOP * 256, boxArtColorDeband ? _bgSubBuffer2 + NAV_BAR_TOP * 256 : nullptr);
#endif
		endCompose(waiting, NAV_BAR_TOP, NAV_BAR_BOTTOM + 1 - NAV_BAR_TOP, boxArtColorDeband);
#if NAV_FOLDER_POP
		if (folder) NavFolderPop::lineSent(); else NavFolderPop::lineDrawn();
#endif
	}
	else commitBgSubModify();
}

bool ThemeTextures::drawDateTime(const char *str, int posX, int posY, bool isDate, bool shadowOnly) {
    const bool aligned=ms().theme==TWLSettings::EThemeDSi && !ms().macroMode;
    char fixedClock[16];
    if(aligned){
        posX=isDate?statusGrid.dateX-statusGrid.date.left:statusGrid.timeX-statusGrid.time.left;posY=statusGrid.clockY;
        if(!isDate){unsigned n=0;while(str[n]&&n<sizeof(fixedClock)-1){fixedClock[n]=str[n];++n;}fixedClock[n]=0;if(n>2)fixedClock[2]=':';str=fixedClock;}
    }
	// Writes BG_GFX_SUB a pixel at a time; must not run over the 8-bit pages.
	// A shadow-only draw never touches VRAM, so the lock does not apply to it.
	// Nor over a clip that is on its way out: the stage is not there before clipFadeDue() says so, and until then the
	// clock's pixels stood as specks in the clip's sky.
	if ((_bgSubLocked || clipFadeDue() || launchCardHoldsStage() || quickSwapWhole()) && !shadowOnly) return false;
	shadowOnly = shadowOnly || _bgHeld;
#ifdef HOME_GUEST_HW
	const bool choice = quickSwapUp();        // its picture has the screen: the minute stood over the game that comes back
#endif
	loadTopBorderBuffer();

	toncset16(FontGraphic::textBuf[1], 0, 256 * dateTimeFont()->height());
    const int runWidth=aligned?statusClockPrint(dateTimeFont(),FontGraphic::utf8to16(str),FontPalette::dateTime):dateTimeFont()->calcWidth(str);
    if(!aligned)dateTimeFont()->print(0,0,true,str,Alignment::left,FontPalette::dateTime);
	int width = std::max(runWidth, isDate ? _previousDateWidth : _previousTimeWidth);
	const NavStatusInk *own = NAV_STATUS_INK && aligned && statusGrid.ready ? &statusClockInk(runWidth, dateTimeFont()->height()) : nullptr;
	const int ring = own ? own->outline : 0;
	stageRowsChanged(posY - ring, posY + dateTimeFont()->height() + ring);

	// Copy to background
	for (int y = -ring; y < (int)dateTimeFont()->height() + ring && posY + y < SCREEN_HEIGHT; y++) {
		if (posY + y < 0) continue;
		for (int x = -ring; x < width + ring && posX + x < SCREEN_WIDTH; x++) {
			if (posX + x < 0) continue;
			u16 bg = _topBorderBuffer[(posY + y) * 256 + (posX + x)];
			const int px = own ? 0 : FontGraphic::textBuf[1][y * 256 + x];
			u16 val = own ? (u16)(nav_status_dot(own, FontGraphic::textBuf[1], 256, runWidth, dateTimeFont()->height(), x, y, bg & 0x7FFF) | BIT(15)) : px ? themealphablend(statusTextColor(px,BG_PALETTE), bg, (px % 4) < 2 ? 128 : 224) : bg;

			const int at = (posY + y) * 256 + (posX + x);
#ifdef HOME_GUEST_HW
			if (!shadowOnly && !choice) topPixel(at, val);
#else
			if (!shadowOnly) BG_GFX_SUB[at] = val;
#endif
			// ...and into the shadow the pending commit will DMA over the top
			// of it. Writing live VRAM alone meant that any caller which drew
			// the clock as part of a composite - gamePreview's status bar is
			// the one the owner sees - had it erased moments later by
			// flushBgSubCommit(), and it only came back on a LATER frame when
			// the string changed and the direct write happened to land after
			// the DMA. That is the status bar that shows the name, volume and
			// battery at once and "pops in" the clock afterwards, and never at
			// all if the next preview arrives first. Stamping the shadow too
			// costs one store per pixel of text and makes the clock part of
			// whatever composite is in flight instead of a race against it.
			_bgSubBuffer[at] = val;
			if (_bgSubBuffer2 != _bgSubBuffer) _bgSubBuffer2[at] = val;
			if (boxArtColorDeband && !shadowOnly) {
				_frameBufferBot[0][at] = val;
				_frameBufferBot[1][at] = val;
			}
		}
	}

	if (isDate) {
		_previousDateWidth = runWidth;
	} else {
		_previousTimeWidth = runWidth;
	}
	return true;
}

void ThemeTextures::drawDateTimeMacro(const char *str, int posX, int posY, bool isDate) {
	if (ms().theme == TWLSettings::EThemeSaturn) return;

	loadTopBorderBuffer();

	toncset16(FontGraphic::textBuf[1], 0, 256 * dateTimeFont()->height());
	dateTimeFont()->print(0, 0, true, str, Alignment::left, FontPalette::dateTime);
	int width = std::max(dateTimeFont()->calcWidth(str), isDate ? _previousDateWidth : _previousTimeWidth);

	// Copy to background
	for (int y = 0; y < dateTimeFont()->height() && posY + y < SCREEN_HEIGHT; y++) {
		if (posY + y < 0) continue;
		for (int x = 0; x < width && posX + x < SCREEN_WIDTH; x++) {
			if (posX + x < 0) continue;
			int px = FontGraphic::textBuf[1][y * 256 + x];
			u16 bg = _topBorderBuffer[(posY + y) * 256 + (posX + x)];
			u16 val = px ? themealphablend(BG_PALETTE[px], bg, (px % 4) < 2 ? 128 : 224) : bg;

#ifdef HG_PAINTED
			BG_GFX[(posY + y) * 256 + (posX + x)] = val;
#else
			d2BasePixel(posX + x, posY + y, val);
#endif
		}
	}

	if (isDate) {
		_previousDateWidth = dateTimeFont()->calcWidth(str);
	} else {
		_previousTimeWidth = dateTimeFont()->calcWidth(str);
	}
}

__attribute__((optimize("Os"))) void ThemeTextures::applyUserPaletteToAllGrfTextures() {   // (nineteen files at most, once a theme: it waits for the card)
	if (_bipsTexture && tc().bipsUserPalette())
		_bipsTexture->applyUserPaletteFile(TFN_PALETTE_BIPS, effectDSiArrowButtonPalettes);
	if (_boxTexture && tc().boxUserPalette())
		_boxTexture->applyUserPaletteFile(TFN_PALETTE_BOX, effectDSiArrowButtonPalettes);
	if (_bubbleTexture && tc().bubbleUserPalette())
		_bubbleTexture->applyUserPaletteFile(TFN_PALETTE_BUBBLE, effectDSiArrowButtonPalettes);
	if (_buttonArrowTexture && tc().buttonArrowUserPalette())
		_buttonArrowTexture->applyUserPaletteFile(TFN_PALETTE_BUTTON_ARROW, effectDSiArrowButtonPalettes);
	if (_cornerButtonTexture && tc().cornerButtonUserPalette())
		_cornerButtonTexture->applyUserPaletteFile(TFN_PALETTE_CORNERBUTTON, effectDSiArrowButtonPalettes);
	if (_dialogBoxTexture && tc().dialogBoxUserPalette())
		_dialogBoxTexture->applyUserPaletteFile(TFN_PALETTE_DIALOGBOX, effectDSiArrowButtonPalettes);
	if (_folderTexture && tc().folderUserPalette())
		_folderTexture->applyUserPaletteFile(TFN_PALETTE_FOLDER, effectDSiArrowButtonPalettes);
	if (_launchDotTexture && tc().launchDotsUserPalette())
		_launchDotTexture->applyUserPaletteFile(TFN_PALETTE_LAUNCH_DOT, effectDSiArrowButtonPalettes);
	if (_movingArrowTexture && tc().movingArrowUserPalette())
		_movingArrowTexture->applyUserPaletteFile(TFN_PALETTE_MOVING_ARROW, effectDSiArrowButtonPalettes);
	if (_progressTexture && tc().progressUserPalette())
		_progressTexture->applyUserPaletteFile(TFN_PALETTE_PROGRESS, effectDSiArrowButtonPalettes);
	if (_scrollWindowTexture && tc().scrollWindowUserPalette())
		_scrollWindowTexture->applyUserPaletteFile(TFN_PALETTE_SCROLL_WINDOW, effectDSiArrowButtonPalettes);
	if (_smallCartTexture && tc().smallCartUserPalette())
		_smallCartTexture->applyUserPaletteFile(TFN_PALETTE_SMALL_CART, effectDSiArrowButtonPalettes);
	if (_startBorderTexture && (tc().startBorderUserPalette() || tc().cursorUserPalette())) // same texture variable, different images in dsi/3ds themes
		_startBorderTexture->applyUserPaletteFile(TFN_PALETTE_START_BORDER, effectDSiStartBorderPalettes);
	if (_startTextTexture && tc().startTextUserPalette())
		_startTextTexture->applyUserPaletteFile(TFN_PALETTE_START_TEXT, effectDSiStartTextPalettes);
	if (_wirelessIconsTexture && tc().wirelessIconsUserPalette())
		_wirelessIconsTexture->applyUserPaletteFile(TFN_PALETTE_WIRELESSICONS, effectDSiArrowButtonPalettes);
	
	if (_boxEmptyTexture && tc().boxUserPalette())
		_boxEmptyTexture->applyUserPaletteFile(TFN_PALETTE_BOX_EMPTY, effectDSiArrowButtonPalettes);
	if (_boxFullTexture && tc().boxUserPalette())
		_boxFullTexture->applyUserPaletteFile(TFN_PALETTE_BOX_EMPTY, effectDSiArrowButtonPalettes);

	if (_manualIconTexture && tc().iconManualUserPalette())
		_manualIconTexture->applyUserPaletteFile(TFN_PALETTE_ICON_MANUAL, effectDSiArrowButtonPalettes);
	if (_settingsIconTexture && tc().iconSettingsUserPalette())
		_settingsIconTexture->applyUserPaletteFile(TFN_PALETTE_ICON_SETTINGS, effectDSiArrowButtonPalettes);
}

u16 *ThemeTextures::bgSubBuffer2() { return _bgSubBuffer2; }
u16 *ThemeTextures::photoBuffer() { return _photoBuffer; }
u16 *ThemeTextures::photoBuffer2() { return _photoBuffer2; }
//u16 *ThemeTextures::frameBuffer(bool secondBuffer) { return _frameBuffer[secondBuffer]; }
u16 *ThemeTextures::frameBufferBot(bool secondBuffer) { return _frameBufferBot[secondBuffer]; }

#ifndef HOME_GUEST
void loadRotatingCubes() {
	std::string cubes = TFN_RVID_CUBES;
	FILE *videoFrameFile = fopen(cubes.c_str(), "rb");

	if (videoFrameFile) {
		bool doRead = false;
		if (dsiFeatures()) {
			doRead = true;
		} else if (HG_GUEST_VALUE(sys().isRegularDS() && (io_dldi_data->disc.features & FEATURE_SLOT_NDS), false)) {
			sysSetCartOwner(BUS_OWNER_ARM9); // Allow arm9 to access GBA ROM (or in this case, the DS Memory
							 // Expansion Pak)
			if (*(u16*)(0x020000C0) == 0) {
				*(vu16*)(0x08240000) = 1;
			}
			if ((*(u16*)(0x020000C0) != 0 && *(u16*)(0x020000C0) != 0x5A45) || *(vu16*)(0x08240000) == 1) {
				// Set to load video into DS Memory Expansion Pak
				rotatingCubesLocation = (u8*)0x09000000;
				doRead = true;
			}
		}

		if (doRead) {
			extern int rocketVideo_videoFrames;   // the last one's number
			extern u8 rocketVideo_fps, rocketVideo_height;
			CubesFilm film;
			if (!cubesRead(videoFrameFile, rotatingCubesLocation, 0x700000, colorTable, film)) {
				fclose(videoFrameFile);
				return;
			}
			rocketVideo_videoFrames = film.frames - 1;
			rocketVideo_fps = film.fps;
			rocketVideo_height = film.height;

			rotatingCubesLoaded = true;
			rocketVideo_playVideo = true;
		}
		fclose(videoFrameFile);
	}
}
#endif
void ThemeTextures::unloadRotatingCubes() {
#ifndef HOME_GUEST   // (it never had them: videoSetup)
	if (dsiFeatures() && !ms().macroMode && ms().theme == TWLSettings::ETheme3DS && ms().consoleModel == 0) {
		toncset32(rotatingCubesLocation, 0, 0x700000/sizeof(u32)); // Clear video before freeing
		delete[] rotatingCubesLocation;
	}
#endif
}
void ThemeTextures::unloadPhotoBuffer() {
	if (!_photoBuffer) {
		return;
	}

	delete[] _photoBuffer;
	if (boxArtColorDeband) {
		delete[] _photoBuffer2;
	}

	_photoBuffer = NULL;
	_photoBuffer2 = NULL;
}
void ThemeTextures::reloadPhotoBuffer() {
	resetGameCaseBackdrop();
	_photoBuffer = new u16[208 * 156];
	if (boxArtColorDeband) {
		_photoBuffer2 = new u16[208 * 156];
	}

	extern void reloadPhoto();
	reloadPhoto();
}
#if !defined(HG_PAINTED) && !defined(HOME_GUEST_HW)
void ThemeTextures::topLayer() {
	int bg3Sub = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
	bgSetPriority(bg3Sub, 3);
}
#endif
void ThemeTextures::videoSetup() {
	logPrint("tex().videoSetup()\n");
	//////////////////////////////////////////////////////////
#ifndef HG_PAINTED
	// The bottom screen is drawn without the 3D chip and without a rotation
	// layer (draw2d.h): mode 0, sprites and two plain layers.
	d2VideoBanks();
#if QUICK_SWAP && !defined(HOME_GUEST)
	d2BaseHome(_bgMainBuffer);
#endif
#ifdef HOME_GUEST_HW
	d2BaseHome(_bgMainBuffer);
	// No layer of the second engine: its picture is sprites (topSprites.h). Block C is under the
	// bottom's tile layers in this build (draw2d.cpp), block D the second engine's sprite memory.
	if (!topPhotoStands()) videoSetModeSub(MODE_0_2D);   // with the photo standing the word is already this one with the sprites on
	d2MeasureScroll();     // before any of Home's own writes to the main layers' scroll words (draw2d.cpp)
#else
	videoSetModeSub(MODE_5_2D | DISPLAY_BG3_ACTIVE);   // BG2: topBox.h
#ifdef START_PICTURE
	d2BaseWaits(_bgMainBuffer);
#endif
#ifndef HOME_GUEST
	homePaperCover();
#endif
#ifdef START_PICTURE
	if (!startPictureUp)
#endif
	vramSetBankC(VRAM_C_SUB_BG_0x06200000);
#endif
	navFxInit();
	navFooterInit();   // the bottom bar's footer has its share of the sprites (navSpriteBudget.h)
#if !defined(HOME_GUEST_HW) && !QUICK_SWAP  // a hardware visit has no layer on the second engine: block H stays unmapped. With quick swap it is the store of the lower screen's copies (draw2d.cpp StoreAt)
#ifdef START_PICTURE
	if (!startPictureUp)
#endif
	vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE);
#endif
	hudLayerInit();    // bank I: the top screen's sprites (navHudLayer.h)
	lcdMainOnBottom();
	d2VideoLayers();
#ifdef HOME_GUEST_HW
	// No bgInitSub: the library's layer code holds rotation words of both engines, which a hardware
	// visit never writes, so it is not in this image at all. The picture's twelve sprites instead.
	topSpritesSetup();
#else
#ifdef START_PICTURE
	if (!startPictureUp)     // the library writes the registers themselves
#endif
	topLayer();
#endif
#else
	videoSetMode(MODE_5_3D | DISPLAY_BG3_ACTIVE);
	videoSetModeSub(MODE_3_2D | DISPLAY_BG3_ACTIVE);

	// Initialize gl2d
	glScreen2D();
	// Make gl2d render on transparent stage. (Home guest: these inline setters
	// write the software gl2d's virtual 3D registers, homeGuestVideo.h.)
	glClearColor(31, 31, 31, 0);
	glDisable(GL_CLEAR_BMP);

	// Clear the GL texture state
	glResetTextures();

	// Set up enough texture memory for our textures
	// Bank A is just 128kb and we are using 194 kb of
	// sprites
	vramSetBankA(VRAM_A_TEXTURE);
	vramSetBankB(VRAM_B_MAIN_BG_0x06020000);
	vramSetBankC(VRAM_C_SUB_BG_0x06200000);
	vramSetBankD(VRAM_D_MAIN_BG_0x06000000);
	vramSetBankE(VRAM_E_TEX_PALETTE);
	vramSetBankF(VRAM_F_TEX_PALETTE_SLOT4);
	vramSetBankG(VRAM_G_MAIN_SPRITE);
	navFxInit();
	navFooterInit();   // the bottom bar's footer shares bank G (navSpriteBudget.h)
	vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE);
	// Bank I is the top screen's sprite memory for the menu's whole life, owned by
	// the HUD layer (navHudLayer.h): nothing uses it as OBJ extended palettes (the
	// menu has no 256-colour sprites), and the launch quiesce gives it back so.
	hudLayerInit();


	//	vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE); // Not sure this does anything...
	lcdMainOnBottom();

	int bg3Main = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
	bgSetPriority(bg3Main, 3);

	int bg2Main = bgInit(2, BgType_Bmp8, BgSize_B8_256x256, 6, 0);
	nocashMessage(std::to_string(bg2Main).c_str());
	bgSetPriority(bg2Main, 0);

	int bg3Sub = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
	bgSetPriority(bg3Sub, 3);

	bgSetPriority(0, 1); // Set 3D to below text
#endif

	/*if (widescreenEffects) {
		// Add black bars to left and right sides
		s16 c = cosLerp(0) >> 4;
		REG_BG3PA_SUB = ( c * 315)>>8;
		REG_BG3X_SUB = -29 << 8;
	}*/

	char currentSettingPath[40];
	sprintf(currentSettingPath, "%s:/_nds/colorLut/currentSetting.txt", (sys().isRunFromSD() ? "sd" : "fat"));

	const char *pendingFilter = HG_GUEST_VALUE(nullptr, HomePageSettings::filter());
	if (pendingFilter ? *pendingFilter != 0 : access(currentSettingPath, F_OK) == 0) {
		char lutName[256] = {0};
		if (pendingFilter) {
			snprintf(lutName, sizeof lutName, "%s", pendingFilter);
		} else if (FILE *file = fopen(currentSettingPath, "rb")) {
			fread(lutName, 1, sizeof lutName - 1, file);
			fclose(file);
		}
		char colorTablePath[sizeof lutName + 32];
		snprintf(colorTablePath, sizeof colorTablePath, "%s:/_nds/colorLut/%s.lut", (sys().isRunFromSD() ? "sd" : "fat"), lutName);

		if (getFileSize(colorTablePath) == 0x10000) {
			colorTable = new u16[0x10000/sizeof(u16)];

			FILE* file = fopen(colorTablePath, "rb");
			fread(colorTable, 1, 0x10000, file);
			fclose(file);

			const u16 color0 = colorTable[0] | BIT(15);
			const u16 color7FFF = colorTable[0x7FFF] | BIT(15);

			invertedColors =
			  (color0 >= 0xF000 && color0 <= 0xFFFF
			&& color7FFF >= 0x8000 && color7FFF <= 0x8FFF);
			if (!invertedColors) noWhiteFade = (color7FFF < 0xF000);
		}
	}

#ifdef HG_PAINTED
	REG_BLDCNT = BLEND_SRC_BG3 | (invertedColors ? BLEND_FADE_WHITE : BLEND_FADE_BLACK);
#else
	d2BaseFadeTo(invertedColors ? 0x7FFF : 0);
#endif

#ifndef HOME_GUEST   // Home stands beside a paused game: no room for the 3DS look's film (7 MB) or a store of all covers (1.8 MB). It shows the theme's picture and reads each cover from the card
	if (dsiFeatures() && !ms().macroMode && ms().theme != TWLSettings::EThemeHBL) {
		if (ms().consoleModel > 0) {
			rotatingCubesLocation = (u8*)0x0D700000;
			boxArtCache = (u8*)0x0D540000;
		} else {
			if (ms().theme == TWLSettings::ETheme3DS) {
				rotatingCubesLocation = new u8[0x700000];
			}
			if (ms().showBoxArt == 2) {
				boxArtCache = new u8[0x1B8000];
			}
		}
	}

	if (ms().theme == TWLSettings::ETheme3DS && !ms().macroMode) {
		loadRotatingCubes();
	}
#endif

	_photoBuffer = new u16[208 * 156];

	boxArtColorDeband = (ms().boxArtColorDeband && !ms().macroMode && (sys().isRegularDS() ? sys().dsDebugRam() : ndmaEnabled()) && !rotatingCubesLoaded && ms().theme != TWLSettings::EThemeHBL);

	if (boxArtColorDeband) {
		_bgSubBuffer2 = new u16[256 * 192];
		_photoBuffer2 = new u16[208 * 156];
		_frameBufferBot[0] = new u16[256 * 192];
		_frameBufferBot[1] = new u16[256 * 192];
	}
}


namespace {
std::unique_ptr<u16[]> caseBackdrop;
int caseBackdropRows = 0;
u32 caseBackdropSerial = 0;
bool caseBackdropUnavailable = false;
int caseStageOffset = 0;
u32 caseComposeCount = 0, caseComposeUs[3] = {};
u32 caseRecomposeCount = 0, caseRecomposeRows = 0;   // navTrace: composites that only rewrote what changed, and the rows they sent
}
void ThemeTextures::resetGameCaseBackdrop() { caseBackdropRows = 0; ++caseBackdropSerial; stageChanged(); }
// The backdrop's next rows, out of the theme's picture itself: the stage is not touched.
void ThemeTextures::backdropRows(int rows) {
    using namespace GameCaseRaster;
    const int endRow = std::min(Height, caseBackdropRows + rows);
    const u16 *const src = objectTopBorder() + 20 * 256;
    for (int field = 0; field < (boxArtColorDeband ? 2 : 1); ++field) {
        u16 *const dst = caseBackdrop.get() + field * 256 * Height;
        for (int y = caseBackdropRows; y < endRow; ++y) for (int x = 0; x < 256; ++x) dst[y * 256 + x] = GameCaseBackdrop::pixel(x, y, src[y * 256 + x], field);
    }
    caseBackdropRows = endRow;
}
#ifndef HOME_GUEST
// While a clip has the upper screen: some rows a tick, about a millisecond. Whoever steps away from it finds the stage ready then; made only
// at that step it kept the screen empty for 20 refreshes.
void ThemeTextures::gameCaseBackdropAhead() {
    if (gameCaseBackdropReady()) return;
    if (!caseBackdrop) { caseBackdrop.reset(new (std::nothrow) u16[256 * GameCaseRaster::Height * 2]); return; }   // (no room now: the first case asks again)
    backdropRows(4);
}
#endif
#if NAV_BURST
void ThemeTextures::stageBoxReady(const u8 *alpha, int presence, const s16 *solidLeft, const s16 *solidRight) {
    const bool can = !boxArtColorDeband && !caseStageOffset && caseBackdrop && caseBackdropRows == GameCaseRaster::Height;
    topBoxReady(_bgSubCommitSeqPending, alpha, {can ? caseBackdrop.get() : nullptr, objectTopBorder() + 20 * 256, std::clamp(presence * 32 / 4096, 0, 32), presence,
                                                caseCovered.x0, caseCovered.x1, 0, 0, 0, 0, 31, false, solidLeft, solidRight});
}
void ThemeTextures::stageObjectReady(const u8 *alpha, int x0, int y0, int x1, int y1, int solid) {
    const bool can = !boxArtColorDeband && !caseStageOffset && caseBackdrop && caseBackdropRows == GameCaseRaster::Height;
    topBoxReady(_bgSubCommitSeqPending, alpha, {can ? caseBackdrop.get() : nullptr, objectTopBorder() + 20 * 256, 32, 4096, nullptr, nullptr, x0, y0, x1, y1, solid, true});
}
void ThemeTextures::stageFolderReady(const s16 *left, const s16 *right, const s16 *solidLeft, const s16 *solidRight) {
    const bool can = !boxArtColorDeband && !caseStageOffset && caseBackdrop && caseBackdropRows == GameCaseRaster::Height;
    topBoxReady(_bgSubCommitSeqPending, nullptr, {can ? caseBackdrop.get() : nullptr, objectTopBorder() + 20 * 256, 32, 4096, left, right, 0, 0, 0, 0, 31, true, solidLeft, solidRight, true});
}
#else
void ThemeTextures::stageFolderReady(const s16 *, const s16 *, const s16 *, const s16 *) {}
void ThemeTextures::stageBoxReady(const u8 *, int, const s16 *, const s16 *) {}
void ThemeTextures::stageObjectReady(const u8 *, int, int, int, int, int) {}
#endif
bool ThemeTextures::flatArt(int &w, int &h) const {
    if (!_flatArtWritten || !boxArtWidth || !boxArtHeight || boxArtColorDeband || (ms().showPhoto && tc().renderPhoto())) return false;
    w = boxArtWidth; h = boxArtHeight; return true;
}
void ThemeTextures::flatArtGone() { if (_flatArtWritten) { _flatArtWritten = false; boxArtWidth = boxArtHeight = 0; } }
bool ThemeTextures::stageOpen(u16 *&screen, const u16 *&stage, const u16 *&below, bool plain) {
    if (ms().macroMode || _bgSubLocked) return false;
    if (plain) { screen = _bgSubBuffer; stage = below = objectTopBorder(); return !boxArtColorDeband; }
    if (!gameCaseBackdropReady()) return false;
#ifndef HOME_GUEST
    if (boxArtColorDeband || caseStageOffset || !caseBackdrop) return false;
#endif
    screen = _bgSubBuffer; below = objectTopBorder(); stage = caseBackdrop ? caseBackdrop.get() - 20 * 256 : below;
    return true;
}
void ThemeTextures::stageSend(int x0, int y0, int x1, int y1) {
    if (x0 >= x1 || y0 >= y1) return;
#ifdef HOME_GUEST_HW
#endif
    const u32 saved = beginCompose(); endComposeRect(saved, y0, y1 - y0, x0, x1, false);
}
const u16 *ThemeTextures::stageGround() { return objectTopBorder() + 20 * 256 + 32; }   // (always the theme's own picture: what is chosen by it must not hang on whether the lit one was ready)
bool ThemeTextures::gameCaseBackdropReady() const { return caseBackdropRows == GameCaseRaster::Height || caseBackdropUnavailable; }

// StageCompose::fadeStage, from ITCM: while the case arrives or leaves it
// writes every stage pixel of both fields, every frame.
ITCM_CODE __attribute__((target("arm"), noinline)) static void fadeStageItcm(u16 *first, u16 *second, const u16 *back0, const u16 *back1,
                                                                            const u16 *theme, int amount, int count) {
    StageCompose::fadeStage(first, second, back0, back1, theme, amount, count);
}

// A band that waits to be sent and lies wholly outside the stage's rows (the strip with L and R) goes out meanwhile.
void ThemeTextures::stageClaim() { if (_caseStageHeld && !boxArtWidth && !boxArtHeight) { boxArtWidth = 256; boxArtHeight = GameCaseRaster::Height; } }
#if CASE_BODY && !defined(HOME_GUEST)
#define CASE_TINT 1
namespace { std::unique_ptr<u16[]> casePage; bool casePageIs = false; }   // casePageIs: it holds what the stage shows, before the table
#else
#define CASE_TINT 0   // Home has no memory for a page more
#endif
bool ThemeTextures::caseStageOurs(bool whole) const {
    if (ms().macroMode || _bgSubLocked || caseStageOffset || !caseBackdrop || !gameCaseBackdropReady()
        || boxArtWidth != 256 || boxArtHeight != (uint)GameCaseRaster::Height || (!objectPhotoHidden && ms().showPhoto && tc().renderPhoto())) return false;
    return _caseStageHeld || (CASE_BODY && !behindArena && (!colorTable || (whole && CASE_TINT)) && (whole || _caseTaken[0] || _caseTaken[1] != GameCaseRaster::Height));
}
// Under a clip or a picture that waits for its box nothing goes to the screen: the box is drawn there all the same (clipFade.cpp takes both from this copy).
bool ThemeTextures::caseStageWaits() const { return !_bgHeld && !HG_GUEST_VALUE(false, clipFadeWaits() && clipFadeDue()) && (_bgSubCommitPending || _bgSubBatchDirty) && _bgSubCommitY0 < 20 + GameCaseRaster::Height && _bgSubCommitY1 > 20; }
bool ThemeTextures::caseStageBusy(bool whole) const { return caseStageWaits() && caseStageOurs(whole); }
#ifdef HOME_GUEST_HW
// The case is drawn where the blank takes it from, so its next picture begins when this one is gone. Drawn a millisecond too late it
// waited for one blank more, and turned every three refreshes where the menu's turns every two. It goes now, as if the handler of
// that blank had come late: the last one has stood for its two, and the beam is above its first row. The copy makes four rows and
// more while the beam makes one, so it stays behind.
bool ThemeTextures::caseStageMayLate() {
	constexpr int Spare = 8;                             // lines
	bool gone = _bgSubCommitPending && _caseStageHeld && _bgSubCommitY0 >= 20 && vblankCount - _bgSubCommitVb >= 2 && homeBlankStands();
	if (gone) {
		const int line = REG_VCOUNT, since = line >= 192 ? line - 192 : line + 71;
		gone = since + Spare < 71 + _bgSubCommitY0;
	}
	return gone;
}
bool ThemeTextures::caseStageLate() {
	const int irq = enterCriticalSection();
	bool gone = caseStageMayLate();
	if (gone) { flushBgSubCommit(); gone = !_bgSubCommitPending; }
	leaveCriticalSection(irq);
	return gone;
}
#endif
bool ThemeTextures::caseStageOpen(CaseStage &s, bool whole, bool mine) {
    if ((!mine && caseStageWaits()) || !caseStageOurs(whole)) return false;
#if OBJECT_UNDER
    _objectStageHeld = false;   // (also when it is dropped, and nothing is sent that would say so)
#endif
    constexpr int size = 256 * GameCaseRaster::Height, corner = StageCompose::StageColumn;
#if CASE_BODY
    if (!_caseStageHeld) {
        int from = _caseTaken[0], to = _caseTaken[1]; bool clear = _caseStageStraight;
        for (int y = from; y < to; ++y) clear = clear && caseCovered.x0[y] >= caseCovered.x1[y];
        if (!clear) { from = 0; to = GameCaseRaster::Height; _caseStageStraight = false; _caseStageAnew = true; }
        for (int field = 0; field < (boxArtColorDeband ? 2 : 1); ++field)
            wholeCopy((field ? _bgSubBuffer2 : _bgSubBuffer) + (20 + from) * 256, caseBackdrop.get() + field * size + from * 256, size_t(to - from) * 512);
        if (clear) queueBgSubCommitRect(20 + from, to - from, 0, 256, boxArtColorDeband);   // (it says that the stage was drawn on)
        _caseStageHeld = true;
    }
#endif
    s = {_bgSubBuffer + 20 * 256 + corner, boxArtColorDeband ? _bgSubBuffer2 + 20 * 256 + corner : nullptr,
         caseBackdrop.get() + corner, caseBackdrop.get() + size + corner, colorTable, &caseCovered, _caseStageStraight, caseBackdropSerial};
    return true;
}
#if NAV_BURST
void ThemeTextures::stageUnseen() {
    if ((_bgSubCommitPending || _bgSubBatchDirty) && _bgSubCommitY0 < 20 + GameCaseRaster::Height && _bgSubCommitY1 > StageEdge) _caseStageAnew = true;   // rows of it still waited: all of it goes, when it goes
    _stageUnseen = true;
}
void ThemeTextures::stageShow() { _stageShut = false; const u32 saved = beginCompose(); endComposeRect(saved, 20, GameCaseRaster::Height, 0, 256, false); }
#endif
void ThemeTextures::caseStageClose(int rowFirst, int rowLast, int colFirst, int colEnd, bool drop) {
    const u32 strip = stripSerial;
#if !defined(HOME_GUEST) || TOP_BOX_SOFT
    if (drop) stageUnseen();
#endif
    if (!drop && _caseStageAnew) queueBgSubCommitRect(20, GameCaseRaster::Height, 0, 256, boxArtColorDeband);
    else if (!drop) queueBgSubCommitRect(20 + rowFirst, rowLast - rowFirst + 1, StageCompose::StageColumn + colFirst, StageCompose::StageColumn + colEnd, boxArtColorDeband);
    if (!drop) _caseStageAnew = false;
    _caseStageHeld = _caseStageStraight = true; stripSerial = strip;   // (it draws on that strip itself: nobody has drawn it anew)
}
bool ThemeTextures::bodyStageOpen(CaseStage &s, bool whole, bool mine) {
    [[maybe_unused]] const bool held = _caseStageHeld; [[maybe_unused]] const int from = _caseTaken[0], to = _caseTaken[1];
    if (!caseStageOpen(s, whole, mine)) return false;
#if CASE_TINT
    if (!s.colours) return true;
    constexpr int size = 256 * GameCaseRaster::Height, corner = StageCompose::StageColumn; const int fields = boxArtColorDeband ? 2 : 1;
    s.colours = nullptr;
    if (!casePage) { casePage.reset(new (std::nothrow) u16[size * fields]); casePageIs = false; }
    if (!casePage) return true;                                // no room: its own colours on the stage, as they are
    if (!casePageIs && s.again) {                              // what stands on the stage was not drawn here: all of it goes
        for (int f = 0; f < fields; ++f) wholeCopy((f ? _bgSubBuffer2 : _bgSubBuffer) + 20 * 256, caseBackdrop.get() + f * size, size * 2);
        s.again = false; _caseStageAnew = true;
    }
    const int y0 = !s.again ? 0 : held ? 0 : from, y1 = !s.again ? int(GameCaseRaster::Height) : held ? 0 : to;
    for (int f = 0; f < fields && y0 < y1; ++f) wholeCopy(casePage.get() + f * size + y0 * 256, caseBackdrop.get() + f * size + y0 * 256, size_t(y1 - y0) * 512);
    casePageIs = true;
    s.first = casePage.get() + corner; s.second = fields > 1 ? casePage.get() + size + corner : nullptr;
#endif
    return true;
}
bool ThemeTextures::bodyStageTinted() const {
#if CASE_TINT
    return colorTable && casePage && casePageIs;
#else
    return false;
#endif
}
__attribute__((target("arm"))) void ThemeTextures::bodyStageShow(int rowFirst, int rowLast, int colFirst, int colEnd, const s16 *own0, const s16 *own1) {
#if CASE_TINT
    if (!bodyStageTinted()) return;
    const u16 *const table = colorTable; const int a = std::max(0, StageCompose::StageColumn + colFirst), b = std::min(256, StageCompose::StageColumn + colEnd);
    for (int f = 0; f < (boxArtColorDeband ? 2 : 1); ++f) for (int y = rowFirst; y <= rowLast; ++y) {
        const u16 *const from = casePage.get() + (f * GameCaseRaster::Height + y) * 256; u16 *const to = (f ? _bgSubBuffer2 : _bgSubBuffer) + (20 + y) * 256;
        const int l = std::clamp<int>(own0[y], a, b), r = std::clamp<int>(own1[y], l, b);
        for (int x = a; x < l; ++x) to[x] = from[x];
        for (int x = l; x < r; ++x) to[x] = table[from[x] & 0x7FFF] | 0x8000;
        for (int x = r; x < b; ++x) to[x] = from[x];
    }
#endif
}
bool ThemeTextures::stripOpen(u16 *&first, u16 *&second) {
    if (ms().macroMode || _bgSubLocked) return false;
    constexpr int corner = 20 * 256 + StageCompose::StageColumn; first = _bgSubBuffer + corner; second = boxArtColorDeband ? _bgSubBuffer2 + corner : nullptr; return true;
}

__attribute__((target("arm"))) bool ThemeTextures::drawGameCase(const u16 *pixels, const u8 *alpha, int presence, int stageOffset, const StageCompose::Damage *changed) {
    _caseStageStraight = false;                                // (the arena holds a picture again)
    if (ms().macroMode || _bgSubLocked) return false;
#ifdef HOME_GUEST_HW
#endif
    using namespace GameCaseRaster;
    const bool traceCompose = navTrace();
    const u32 composeStart = traceCompose ? navTicks() : 0;
    const bool hidePhoto = !objectPhotoHidden && ms().showPhoto && tc().renderPhoto();
    stageOffset=std::clamp(stageOffset,0,20);
    // The stage still holds the last composite over the backdrop (nothing else
    // has drawn on it since: stageChanged()), and this one is the same kind -
    // the case wholly present, on its own rows, the backdrop down: rewrite only
    // what the last one covered or this one covers, and send only those rows
    // (stageCompose.h). The pixels are the full composite's below, byte for byte.
    if (_caseStageHeld && presence == 4096 && !stageOffset && !caseStageOffset && !hidePhoto
        && caseBackdrop && gameCaseBackdropReady() && boxArtWidth == 256 && boxArtHeight == (uint)Height) {
        constexpr int size = 256 * Height;
        const u32 saved = beginCompose();
        const u32 backdropEnd = traceCompose ? navTicks() : 0;
        int first, last, colFirst, colEnd;
        u16 *const stage0 = _bgSubBuffer + 20 * 256, *const stage1 = boxArtColorDeband ? _bgSubBuffer2 + 20 * 256 : nullptr;
        if (changed && !changed->all)   // only these parts of the arena changed (the open tray's halo, the piece in hand...)
            StageCompose::recomposeDamage(stage0, stage1, caseBackdrop.get(), caseBackdrop.get() + size, pixels, alpha, colorTable, caseCovered, *changed, first, last, colFirst, colEnd);
        else StageCompose::recompose(stage0, stage1, caseBackdrop.get(), caseBackdrop.get() + size, pixels, alpha, colorTable, caseCovered, first, last, colFirst, colEnd, changed ? changed->covered : nullptr);
        const u32 overlayEnd = traceCompose ? navTicks() : 0;
        // Only the rows and the columns this composite rewrote go out (the
        // stage's columns start at 32).
        endComposeRect(saved, 20 + first, last - first + 1, StageCompose::StageColumn + colFirst, StageCompose::StageColumn + colEnd, boxArtColorDeband);
        _caseStageHeld = true;   // the band just queued is this composite's own
        if (traceCompose) {
            caseComposeUs[0] += navTicksToUs(backdropEnd - composeStart);
            caseComposeUs[1] += navTicksToUs(overlayEnd - backdropEnd);
            caseComposeUs[2] += navTicksToUs(navTicks() - overlayEnd);
            ++caseRecomposeCount; caseRecomposeRows += u32(std::max(0, last - first + 1));
            caseComposeNote();
        }
        return true;
    }
    // The backdrop is still being made and the stage stands empty since the last call: only its next rows, and nothing goes to the screen. (With
    // the picture put down and sent every time, eight slices of 5 ms took 20 refreshes.)
    if (_stageBare && caseBackdrop && !gameCaseBackdropReady() && !stageOffset && !caseStageOffset && !hidePhoto && !behindArena
        && boxArtWidth == 256 && boxArtHeight == (uint)Height && StageCompose::empty(alpha)) {
        backdropRows(Height / 4);
        if (!gameCaseBackdropReady()) return true;
    }
    stageChanged(); _caseStageAnew = false;
    const u32 saved = beginCompose();
    extern uint photoWidth, photoHeight;
    int y0 = 20, y1 = 172;
    const u16 *background = objectTopBorder();
    if(stageOffset || caseStageOffset || hidePhoto) {
        // During launch the vacated control strip becomes the slot area.
        // Restore it each frame so cancelling cannot leave a lip/trail behind.
        tonccpy(_bgSubBuffer+172*256,background+172*256,20*256*sizeof(u16));
        if(boxArtColorDeband) tonccpy(_bgSubBuffer2+172*256,background+172*256,20*256*sizeof(u16));
        y1=192;
    }
    caseStageOffset=stageOffset;
    objectPhotoHidden=true;
    if (boxArtWidth && boxArtHeight && (boxArtWidth != 256 || boxArtHeight != Height)) {
        y0 = std::min(y0, (192 - (int)boxArtHeight) / 2);
        y1 = std::max(y1, (192 + (int)boxArtHeight) / 2);
        restoreBoxArtRectPixels(photoWidth, photoHeight, false);
    }
    boxArtWidth = 256; boxArtHeight = Height;
    // Fading (the case arriving or leaving, its backdrop ready already): the
    // fade below writes every stage pixel from the theme's picture itself
    // (StageCompose::fadeStage), so the picture is not put down first. A
    // backdrop still being built reads the picture from the stage: put down.
    const bool fading = presence > 0 && presence < 4096 && caseBackdrop && gameCaseBackdropReady();
    if (fading) stageChanged();   // what restoreBoxArtRectPixels() would have said
    else if (presence < 4096 || !caseBackdrop || !gameCaseBackdropReady())
        restoreBoxArtRectPixels(photoWidth, photoHeight, false);
    {
        constexpr int size = 256 * Height;
#ifdef HOME_GUEST
        // One refusal is not for the whole visit: asked for again two seconds later.
        static u32 refusedAt;
        if (caseBackdropUnavailable && !caseBackdrop && u32(vblankCount) - refusedAt > 120) { caseBackdropUnavailable = false; caseBackdropRows = 0; }
#endif
        if (!caseBackdrop && !caseBackdropUnavailable) {
#ifdef HOME_GUEST
            refusedAt = u32(vblankCount);
            // Home fixes colour debanding off before loading the theme.
            // Only field zero is generated or consumed in that session.
            caseBackdrop.reset(new (std::nothrow) u16[size]);
#else
            caseBackdrop.reset(new (std::nothrow) u16[size * 2]);
#endif
            if (!caseBackdrop) { caseBackdropUnavailable = true; navLogNote("case: insufficient backdrop memory; using original theme"); }
        }
        if (caseBackdrop && !gameCaseBackdropReady()) {
#ifdef HOME_GUEST_HW
            const int endRow = homeMenuPreparing() ? Height : std::min(Height, caseBackdropRows + Height / 8);   // (before the page is up there are no frames to keep)
#else
            const int endRow = std::min(Height, caseBackdropRows + Height / 8);   // eight frames, about 5 ms each: the box waits for it
#endif
            backdropRows(endRow - caseBackdropRows);
        }
        if (presence > 0 && caseBackdrop && gameCaseBackdropReady()) {
            if (presence < 4096) {
                // Each field's backdrop presence/4096 of the way over the
                // theme's picture (the one restoreBoxArtRectPixels puts down),
                // read from the picture itself. A backdrop that became ready
                // on this very call had the picture put down above anyway:
                // the same pixels.
                const int amount = std::clamp(presence * 32 / 4096, 0, 32);
                fadeStageItcm(_bgSubBuffer + 20 * 256, boxArtColorDeband ? _bgSubBuffer2 + 20 * 256 : nullptr,
                              caseBackdrop.get(), caseBackdrop.get() + size, objectTopBorder() + 20 * 256, amount, size);
            } else for (int field = 0; field < (boxArtColorDeband ? 2 : 1); ++field) {
                u16 *dst = (field ? _bgSubBuffer2 : _bgSubBuffer) + 20 * 256;
                const u16 *src = caseBackdrop.get() + field * size;
                tonccpy(dst, src, size * sizeof(u16));   // presence 4096: the backdrop itself
            }
        }
    }
    if (behindArena) { behindArena(_bgSubBuffer + 20 * 256, boxArtColorDeband ? _bgSubBuffer2 + 20 * 256 : nullptr); behindArena = nullptr; }
    const u32 backdropEnd = traceCompose ? navTicks() : 0;
    // Every covered arena pixel over the stage, each row's coverage remembered
    // for the composite that follows (stageCompose.h).
    StageCompose::overlay(_bgSubBuffer + (20 + stageOffset) * 256, boxArtColorDeband ? _bgSubBuffer2 + (20 + stageOffset) * 256 : nullptr,
                          pixels, alpha, colorTable, caseCovered);
    const u32 overlayEnd = traceCompose ? navTicks() : 0;
    endCompose(saved, y0, y1 - y0, boxArtColorDeband);
    if (hidePhoto) {
        extern bool showLshoulder, showRshoulder;
        drawShoulders(showLshoulder, showRshoulder);   // the strip below the stage only
    }
    // The stage now holds exactly this composite over the backdrop: the next,
    // if it is of the same kind, need only rewrite what changes.
    _caseStageHeld = presence == 4096 && !stageOffset && caseBackdrop && gameCaseBackdropReady();
    _stageBare = !stageOffset && caseBackdrop && !gameCaseBackdropReady() && StageCompose::empty(alpha);
    if (traceCompose) {
        const u32 publishEnd = navTicks();
        // Wall-clock segments include IRQ time. Backdrop includes initial
        // restoration/generation; publish flushes/queues, not the later DMA.
        caseComposeUs[0] += navTicksToUs(backdropEnd - composeStart);
        caseComposeUs[1] += navTicksToUs(overlayEnd - backdropEnd);
        caseComposeUs[2] += navTicksToUs(publishEnd - overlayEnd);
        caseComposeNote();
    }
    return true;
}

// One line per 300 case composites. `partial` of them only rewrote what
// changed (stageCompose.h), sending `rows` rows on average instead of 152.
void ThemeTextures::caseComposeNote() {
    if (++caseComposeCount < 300) return;
    char note[200];
    snprintf(note,sizeof(note),"case: compose backdrop=%luus overlay=%luus publish=%luus frames=300 partial=%lu rows=%lu irq=included",
        (unsigned long)(caseComposeUs[0]/300),(unsigned long)(caseComposeUs[1]/300),(unsigned long)(caseComposeUs[2]/300),
        (unsigned long)caseRecomposeCount,(unsigned long)(caseRecomposeCount ? caseRecomposeRows/caseRecomposeCount : 0));
    navLogNote(note); // RAM log queue; card flush remains in navLogService.
    caseComposeCount = caseComposeUs[0] = caseComposeUs[1] = caseComposeUs[2] = 0;
    caseRecomposeCount = caseRecomposeRows = 0;
}

__attribute__((target("arm"))) bool ThemeTextures::drawObjectRect(const u16 *pixels, const u8 *alpha, int x0, int y0, int x1, int y1) {
    if (ms().macroMode || _bgSubLocked) return false;
    using namespace GameCaseRaster;
    if (!caseBackdrop || !gameCaseBackdropReady() || caseStageOffset) return false;
    if (boxArtWidth != 256 || boxArtHeight != (uint)Height) return false; // stage not established by drawGameCase
    x0 = std::clamp(x0, 0, Width); x1 = std::clamp(x1, 0, Width); y0 = std::clamp(y0, 0, Height); y1 = std::clamp(y1, 0, Height);
    if (x0 >= x1 || y0 >= y1) return true;
    stageChanged();   // the objects' own composite: the case's next one is a full one
    const u32 saved = beginCompose();
    constexpr int size = 256 * Height;
    const bool dual = boxArtColorDeband;
    // One pass per row: each pixel is either the cached backdrop (alpha 0), the
    // object pixel stored to both fields at once (alpha 31, most pixels), or a
    // blend against each field's own backdrop (soft shadow, entrance fade);
    // four pixels of all-backdrop or all-object a word pair at a time
    // (StageCompose::composeRow, the case composite's own row).
    for (int y = y0; y < y1; ++y) {
        u16 *row0 = _bgSubBuffer + (20 + y) * 256 + 32, *row1 = dual ? _bgSubBuffer2 + (20 + y) * 256 + 32 : nullptr;
        const u16 *back0 = caseBackdrop.get() + y * 256 + 32, *back1 = dual ? caseBackdrop.get() + size + y * 256 + 32 : nullptr;
        StageCompose::composeRow(row0, row1, back0, back1, pixels + y * Width, alpha + y * Width, x0, x1, colorTable);
    }
    endCompose(saved, 20 + y0, y1 - y0, boxArtColorDeband);
    return true;
}

#if OBJECT_UNDER
bool ThemeTextures::objectStageOpen(ObjectStage *s) {
    if (ms().macroMode || _bgSubLocked || boxArtColorDeband || !caseBackdrop || !gameCaseBackdropReady() || caseStageOffset
        || boxArtWidth != 256 || boxArtHeight != (uint)GameCaseRaster::Height) return false;
    if (!s) return true;
    const bool again = _objectStageHeld; stageChanged();
    *s = {_bgSubBuffer + 20 * 256, caseBackdrop.get(), colorTable, beginCompose(), again};
    return true;
}
void ThemeTextures::objectStageClose(const ObjectStage &s, int x0, int y0, int x1, int y1) {
    endComposeRect(s.waiting, 20 + y0, std::max(0, y1 - y0), x0, x1, false); _objectStageHeld = true;
}
#endif

__attribute__((target("arm"))) bool ThemeTextures::drawObjectRectShifted(const u16 *pixels, const u8 *alpha, int x0, int y0, int x1, int y1, int dx, int dy) {
    if (!dx && !dy) return drawObjectRect(pixels, alpha, x0, y0, x1, y1);
    return drawObjectRectFrom(pixels, alpha, GameCaseRaster::Width, 0, 0, GameCaseRaster::Width, GameCaseRaster::Height, x0, y0, x1, y1, dx, dy);
}

bool ThemeTextures::stageRows(u16 *&rows, const u16 *&back) const {
    if (ms().macroMode || _bgSubLocked || _bgSubDeferred || _bgHeld || boxArtColorDeband || colorTable || !caseBackdrop || !gameCaseBackdropReady() || caseStageOffset || boxArtWidth != 256 || boxArtHeight != (uint)GameCaseRaster::Height
        || quickSwapWhole() || clipFadeDue() || launchCardHoldsStage() || topBoxOut() || topBoxDue()) return false;
#ifdef HOME_GUEST_HW
    if (topSpritesHeld()) return false;
#endif
    rows = _bgSubBuffer + 20 * 256; back = caseBackdrop.get(); return true;
}
bool ThemeTextures::drawStageLines(int x0, int y0, int x1, int y1, StageLine *line, StageStraight *straight) {
    constexpr int Rows = GameCaseRaster::Height, size = 256 * Rows;
    if (ms().macroMode || _bgSubLocked || !caseBackdrop || !gameCaseBackdropReady() || caseStageOffset || boxArtWidth != 256 || boxArtHeight != (uint)Rows) return false;
    x0 = std::max(x0, 0) & ~3; x1 = std::min((x1 + 3) & ~3, 256); y0 = std::max(y0, 0); y1 = std::min(y1, Rows);
    if (x0 >= x1 || y0 >= y1) return true;
    stageChanged();
    const u32 saved = beginCompose();
    const bool dual = boxArtColorDeband;
    alignas(4) u16 dots[256]; alignas(4) u8 cover[256];
    for (int y = y0; y < y1; ++y) {
        u16 *const row = _bgSubBuffer + (20 + y) * 256; const u16 *const back = caseBackdrop.get() + y * 256;
        if (straight && !dual && !colorTable) { StageRow is{y, row, back, dots, false}; straight(is); if (is.laid) continue; }
        memset(cover, 0, sizeof cover); line(y, dots, cover);
        StageCompose::composeRow(row, dual ? _bgSubBuffer2 + (20 + y) * 256 : nullptr, back, dual ? back + size : nullptr, dots, cover, x0, x1, colorTable);
    }
    endComposeRect(saved, 20 + y0, y1 - y0, x0, x1, dual);
    return true;
}

__attribute__((target("arm"))) bool ThemeTextures::drawObjectRectFrom(const u16 *pixels, const u8 *alpha, int stride, int ox, int oy, int bw, int bh,
                                                                      int x0, int y0, int x1, int y1, int dx, int dy) {
    if (ms().macroMode || _bgSubLocked) return false;
    using namespace GameCaseRaster;
    if (!caseBackdrop || !gameCaseBackdropReady() || caseStageOffset) return false;
    if (boxArtWidth != 256 || boxArtHeight != (uint)Height) return false; // stage not established by drawGameCase
    x0 = std::clamp(x0, 0, Width); x1 = std::clamp(x1, 0, Width); y0 = std::clamp(y0, 0, Height); y1 = std::clamp(y1, 0, Height);
    if (x0 >= x1 || y0 >= y1) return true;
    stageChanged();
    const u32 saved = beginCompose();
    constexpr int size = 256 * Height;
    const bool dual = boxArtColorDeband;
    // drawObjectRect's own per-pixel rule. The source is a (bw x bh) window of
    // the arena whose top-left is arena (ox, oy), `stride` pixels a row, and it
    // is placed (dx, dy) over: stage pixel (x, y) shows arena (x-dx, y-dy).
    // Outside the window counts as alpha 0, so the backdrop shows there.
    for (int y = y0; y < y1; ++y) {
        u16 *row0 = _bgSubBuffer + (20 + y) * 256 + 32, *row1 = dual ? _bgSubBuffer2 + (20 + y) * 256 + 32 : nullptr;
        const u16 *back0 = caseBackdrop.get() + y * 256 + 32, *back1 = dual ? caseBackdrop.get() + size + y * 256 + 32 : nullptr;
        const int sy = y - dy - oy;
        const bool rowIn = sy >= 0 && sy < bh;
        const u16 *srcRow = pixels + (rowIn ? sy : 0) * stride; const u8 *alphaRow = alpha + (rowIn ? sy : 0) * stride;
#if OBJECT_UNDER
        {   // the same rule, a row at a time (stageCompose.h): beside the window the backdrop, within it the mixer
            const int in = rowIn ? std::clamp(ox + dx, x0, x1) : x1, out = rowIn ? std::clamp(ox + dx + bw, in, x1) : x1;
            memcpy(row0 + x0, back0 + x0, (in - x0) * 2); memcpy(row0 + out, back0 + out, (x1 - out) * 2);
            if (dual) { memcpy(row1 + x0, back1 + x0, (in - x0) * 2); memcpy(row1 + out, back1 + out, (x1 - out) * 2); }
            StageCompose::composeRow(row0, row1, back0, back1, srcRow - ox - dx, alphaRow - ox - dx, in, out, colorTable);
            continue;
        }
#endif
        for (int x = x0; x < x1; ++x) {
            const int sx = x - dx - ox;
            const int a = (rowIn && sx >= 0 && sx < bw) ? alphaRow[sx] : 0;
            if (!a) { row0[x] = back0[x]; if (dual) row1[x] = back1[x]; continue; }
            u16 c = srcRow[sx]; if (colorTable) c = colorTable[c & 0x7FFF] | 0x8000;
            if (a == 31) { row0[x] = c; if (dual) row1[x] = c; continue; }
            constexpr u32 mask = 0x03E07C1F;
            const u32 fg = (c | (u32(c) << 16)) & mask;
            const u32 b0 = (back0[x] | (u32(back0[x]) << 16)) & mask, m0 = ((fg * a + b0 * (32 - a)) >> 5) & mask;
            row0[x] = u16(0x8000 | m0 | (m0 >> 16));
            if (dual) { const u32 b1 = (back1[x] | (u32(back1[x]) << 16)) & mask, m1 = ((fg * a + b1 * (32 - a)) >> 5) & mask; row1[x] = u16(0x8000 | m1 | (m1 >> 16)); }
        }
    }
    endCompose(saved, 20 + y0, y1 - y0, boxArtColorDeband);
    return true;
}

void ThemeTextures::drawGameCaseControls(bool visible) {
    if (ms().macroMode || _bgSubLocked) return;
    const u32 saved = beginCompose();
    const u16 *background = objectTopBorder();
    objectPhotoHidden = true;
    // These labels sit on arbitrary top-screen artwork, not the title panel
    // their palette was authored for. Both the ink and its one-pixel keyline
    // come from the BACKDROP, never from the ink itself - the same rule
    // drawShoulders uses for the page strip a few rows away. A keyline exists
    // to separate the mark from what is behind it, so choosing it from the
    // glyph guarantees glyph-to-keyline contrast and says nothing at all about
    // keyline-to-background contrast: on a light band that produced a black
    // outline around mid-luma theme ink, and the eye read the outline as the
    // letterform. Light band -> dark ink, light keyline; dark band -> light
    // ink, dark keyline.
    //
    // WHEN THE KEYLINE IS DRAWN AT ALL. It used to be drawn round every pixel
    // of ink, always. Over a cover that is what keeps the strip readable; over
    // the calm band this theme lays under it, it is a near-white halo round
    // every letter - measured on the owner's skin, 489 halo pixels against 268
    // of ink, more outline than letterform - and it is why this strip read soft
    // beside a bottom bar that has no halo at all.
    //
    // So the strip now asks the question the page strip a few rows away has
    // been asking since v57q (pagerContrast.h): is the backdrop under this text
    // busy ALONG the line, or close enough to the ink to swallow it? Either one
    // earns the outline; neither means the text is safe bare, and bare is what
    // matches the bottom bar. Run against the hint strip's own words, that rule
    // answers "no outline" on this skin and on the stock one (busy 4..6 against
    // a threshold of 8) and "outline" on Persona's artwork (busy 9..22), which
    // is the difference the eye was reporting.
    //
    // PER CLUSTER, not per strip. The strip is a row of separate groups with
    // clear space between them, and a group over a cover and a group over flat
    // paint are two different problems - the same reason the page strip decides
    // its two ends and its middle apart. Columns carrying ink are gathered into
    // clusters, a run of clear columns ends one, and each cluster is measured
    // against the backdrop under itself.
    //
    // The INK, though, is one colour for the whole strip, exactly as before.
    // This is one line of type, and a strip whose first word is dark and whose
    // third is white would read as broken however well each word contrasted.
    //
    // FACES. A pixel carrying NAV_TEXT_FACE (FontGraphic.h) is not ink - it is
    // a mark's enclosed interior (navButtonMarks.h) or the inside of the SELECT
    // key, marked so that the keyline colour reaches the middle of a ring, a
    // tab or a D-pad instead of leaving backdrop-coloured specks in it. The
    // words are the system font, all level 3; a word it does not carry is the
    // theme's font anti-aliased, and its levels 1 and 2 are blended as such.
    const bool lightBackdrop = navigationBackdropLight >= PAGER_LUMA_MID;
    const u16 hintInk = (lightBackdrop ? RGB15(3, 4, 5) : RGB15(30, 30, 31)) | BIT(15);
    const u16 hintKeyline = (lightBackdrop ? RGB15(30, 30, 31) : RGB15(1, 1, 2)) | BIT(15);

    // One byte per column: 0 = no ink here, 1 = ink, cluster wants no outline,
    // 2 = ink, cluster asked for one.
    u8 columnOutline[SCREEN_WIDTH];
    for (int x = 0; x < SCREEN_WIDTH; ++x) columnOutline[x] = 0;
    if (visible) {
        // A run of clear columns at least as wide as the mark-to-word gap ends
        // a cluster, so a mark and its own word stay one cluster and two groups
        // never become one.
        const int split = 6;
        int x = 0;
        while (x < SCREEN_WIDTH) {
            int top = SCREEN_HEIGHT, bottom = -1, first = -1, last = -1, cx = x;
            while (cx < SCREEN_WIDTH) {
                int rowTop = SCREEN_HEIGHT, rowBottom = -1;
                for (int y = NAV_BAR_TOP; y <= NAV_BAR_BOTTOM; ++y)
                    if (FontGraphic::textBuf[1][y * SCREEN_WIDTH + cx]) {
                        if (y < rowTop) rowTop = y;
                        rowBottom = y;
                    }
                if (rowBottom >= 0) {
                    if (rowTop < top) top = rowTop;
                    if (rowBottom > bottom) bottom = rowBottom;
                    if (first < 0) first = cx;
                    last = cx;
                } else if (last >= 0 && cx - last >= split) {
                    break;
                }
                ++cx;
            }
            if (last < 0) break;
            // The backdrop UNDER THE INK, as pagerContrast.h says to measure it -
            // from this cluster's first inked column, not from wherever the last
            // cluster happened to end, which would fold the clear space between
            // two groups into the sample.
            //
            // Measured on `background`, the SAME buffer this loop then paints.
            // That is the photo-free object backdrop whenever the object stage
            // has hidden the photo, so the keyline verdict is taken from the
            // picture the words actually sit on rather than from a photo that
            // is no longer drawn behind them.
            PagerScan scan = pager_scan_new();
            pager_scan_box(background, SCREEN_WIDTH, SCREEN_WIDTH, SCREEN_HEIGHT,
                           first, top, last - first + 1, bottom - top + 1, &scan);
            const PagerVerdict v = pager_decide(&scan, navigationBackdropLight);
            for (int c = first; c <= last; ++c) columnOutline[c] = v.outline ? 2 : 1;
            x = last + 1;
        }
    }
    for (int y = NAV_BAR_TOP; y <= NAV_BAR_BOTTOM; ++y) for (int x = 0; x < SCREEN_WIDTH; ++x) {
        const int offset = y * SCREEN_WIDTH + x;
        u16 color = background[offset];
        const int pixel = visible ? FontGraphic::textBuf[1][offset] : 0;
        if (pixel & NAV_TEXT_FACE) {
            // A face: painted only where this cluster is drawing a keyline at
            // all, for the reason given in pagerStamp(). Without one the mark is
            // simply hollow and the bar shows through it, which is what a hollow
            // mark should look like.
            if (columnOutline[x] == 2) color = hintKeyline;
        } else if (pixel) {
            color = themealphablend(hintInk, color, (pixel % 4) == 3 ? 255 : (pixel % 4) == 2 ? 224 : 128);
        } else if (visible) {
            const int neighbors[] = {x ? offset - 1 : offset, x < SCREEN_WIDTH - 1 ? offset + 1 : offset,
                                     y > NAV_BAR_TOP ? offset - SCREEN_WIDTH : offset,
                                     y < NAV_BAR_BOTTOM ? offset + SCREEN_WIDTH : offset};
            for (int neighbor : neighbors) {
                if (!FontGraphic::textBuf[1][neighbor]) continue;
                // The outline belongs to the cluster the INK is in, so a keyline
                // never appears beside a cluster that asked for none.
                const int inkX = neighbor % SCREEN_WIDTH;
                if (columnOutline[inkX] == 2) { color = hintKeyline; break; }
            }
        }
        _bgSubBuffer[offset] = color;
        if (boxArtColorDeband) _bgSubBuffer2[offset] = color;
    }
    endCompose(saved, NAV_BAR_TOP, NAV_BAR_BOTTOM - NAV_BAR_TOP + 1, boxArtColorDeband);
}
