#pragma once
#ifndef __DSIMENUPP_THEME_TEXTURES__
#define __DSIMENUPP_THEME_TEXTURES__
#include <gl2d.h>
#include "../objectUnderSwitch.h"
#include "common/singleton.h"
#include "FontGraphic.h"
#include "Texture.h"
#include <memory>
#include <string>
#include <algorithm>
#include <vector>

#define BG_BUFFER_PIXELCOUNT 256 * 192

extern bool boxArtColorDeband;

using std::unique_ptr;
using std::min;
using std::vector;

namespace StageCompose { struct Damage; struct Covered; }

class ThemeTextures
{

public:
	ThemeTextures();
	~ThemeTextures() = default;   // (not virtual: nobody ever takes it down, and its table kept 4 KB of that in Home)

	// The plain colour nearest to each screen's own background (upper, lower), for the moments without a picture.
	u16 mainColour() const;                 // after loadDSiTheme(), before anything is drawn: themeColour.h; 0: no memory
	static bool mainColourAdd(struct ThemeColour &c, const Texture &picture);
	bool ground(u16 two[2]) const;
	bool levelLook(u32 three[3]) const;   // the level display's colours (hudPillArt.h Look), once a picture of it was made
	static void topLayer();
	u16 packedGround[2] = {0, 0};   // of backgrounds that are not kept as plain colours (.grf): taken when they are unpacked anyway; and of the top one, which is dropped once it lies in _topBorderBuffer

public:
	void loadHBTheme();
	void loadSaturnTheme();
	void loadDSiTheme();
	void load3DSTheme();

	void reloadPalDialogBox();

private:
	void loadTopBorderBuffer();
    const u16 *objectTopBorder();
	// Control text + its backdrop-derived keyline, shared by the shoulder
	// words and the page counter.
	void blitControlText(int posX, int posY, int width, int height, u16 ink, bool shaded);
	void loadVolumeTextures();
	void loadBatteryTextures();
	void loadUITextures();

public:
	void loadIconGBTexture();
	void loadIconGBATexture();
	void loadIconGGTexture();
	void loadIconMDTexture();
	void loadIconNESTexture();
	void loadIconSGTexture();
	void loadIconSMSTexture();
	void loadIconSNESTexture();
	void loadIconPLGTexture();
	void loadIconA26Texture();
	void loadIconCOLTexture();
	void loadIconM5Texture();
	void loadIconINTTexture();
	void loadIconPCETexture();
	void loadIconWSTexture();
	void loadIconNGPTexture();
	void loadIconCPCTexture();
	void loadIconVIDTexture();
	void loadIconIMGTexture();
	void loadIconMSXTexture();
	void loadIconMINITexture();
	void loadIconHBTexture();
	void loadIconUnknownTexture();
	void loadPlainTop();             // the wallpaper without the photo, on which cases and folders stand: while the theme is loaded, from its copy

	static unsigned short *beginBgSubModify();
	static void commitBgSubModify();
	static void commitBgSubModifyAsync();

	static unsigned short *beginBgMainModify();
	static unsigned short *bgMainAsRead();      // the same rows without reading them again: only for one who has read them and knows by d2BaseStamp() that nobody wrote since
	static void commitBgMainModify();
	static void commitBgMainModifyAsync();

	// Optical alignment of the status-bar icons: the row an icon should be
	// drawn at so its INK lands on the text baseline, or the theme's own value
	// when the author chose one. Every layout and draw site must use these -
	// if the occupants rect and the draw disagree, the reserved cell is wrong.
	int statusIconY(const Texture *t, int configured, bool authored);
	int statusIconVolumeY(int level);
	int statusIconBatteryY(const Texture *t);
	// stageBackdrop: repaint with the navigation stage's photo-free backdrop
	// (objectTopBorder) and hand the photo window to the stage, so later strip
	// and status redraws keep that backdrop. Otherwise the theme background,
	// whose photo window always holds the photo or its padding.
	void drawTopBg(bool stageBackdrop = false);
    // Main-loop only; no SD I/O or hardware ownership changes. forRestore: see
    // the definition - composes now, for the top screen about to be handed back.
    // The pill's VBlank side is hudStatusVBlank() (navHudLayer.h).
    void prepareStatusBar(bool overPreview, bool forRestore = false);

	// Paint a full 256x192 ABGR1555 image over the top screen. Used by the
	// per-title preview; keeps the colour de-band second field in step so the
	// image does not shimmer when de-banding is on.
	void drawTopImage(const unsigned short *src);

	// --- Spin-free top-screen commit, used by the per-title preview ---------
	// commitBgSubModify() busy-waits for REG_VCOUNT == 191 before its DMA. An
	// iteration that lands just after scanline 191 therefore burns almost a
	// whole frame, and bgOperations then waits for the NEXT vblank - two to
	// three frames per commit, with keys polled only once per iteration. That
	// is what made the d-pad feel unresponsive while a preview was loading.
	//
	// Instead: build the image in the shadow buffer over as many frames as you
	// need, call queueBgSubCommit() only when it is COMPLETE, and let the
	// VBlank IRQ issue the DMA at the top of vblank. Nothing reaches VRAM until
	// the image is whole, and the transfer can never start mid-scanout.
	unsigned short *bgSubShadow();
	static const unsigned short *bgSubStands();   // to be read only
	void stageBoxReady(const unsigned char *alpha, int presence, const s16 *solidLeft = nullptr, const s16 *solidRight = nullptr);   // the composite just queued is a box that can leave from there: topBoxReady
	void stageObjectReady(const unsigned char *alpha, int x0, int y0, int x1, int y1, int solid);   // the same for a folder or a program, all of it in this rectangle of the arena
	void stageClaim();   // the row's list has let go of the picture (boxArtWidth 0) without touching it: whoever stands on the stage still has it
	void stageFolderReady(const s16 *left, const s16 *right, const s16 *solidLeft, const s16 *solidRight);   // the same for the folder that draws itself (navFolderPop.h): row by row from where to where it covers, and covers wholly
	static void stageMoved() { stageChanged(); }  // the VBlank handler changed the stage by itself
	static void queueBgSubCommit();
	static void cancelBgSubCommit();

	// Band-limited sibling of queueBgSubCommit(). Marks rows [y0, y0+h) rather
	// than the whole screen, so the VBlank IRQ pushes 115 x 512 bytes instead of
	// 98304 - and, with de-band on, copies the same band between the two fields
	// instead of 96KB. That is what buys back the headroom for committing a box
	// art swap on every cursor step rather than once per preview release.
	// dualFields: the caller has already written _bgSubBuffer2 for these rows
	// (a real de-band pair). When false the band is copied from field A, which
	// is what every full-screen draw wants.
	static void queueBgSubCommitRows(int y0, int h, bool dualFields);
	// The same, for columns [x0, x1) of those rows only (widened to whole
	// eight-pixel groups): what the case's composite changed. With de-band on,
	// the VBlank then copies just those columns of the two fields
	// (lane/renderer-speed); a full band and a rect queued together send their
	// bounding box.
	static void queueBgSubCommitRect(int y0, int h, int x0, int x1, bool dualFields);
	static bool bgSubDeferred();
#ifdef HOME_GUEST_HW
#ifdef HOME_GUEST_HW
	static bool caseStageMayLate();              // interrupts off: could it?
	static bool caseStageLate();                 // the case's picture missed its blank by a little: it goes now. true: it is gone
#endif
	static bool stageHalfDrawn();                // the first thread is at it: no picture to be shown yet
#endif

	// 17d. The sequence number of the commit currently waiting to go out, the
	// last sequence the VBlank IRQ actually sent, and the vblank it sent it in.
	// A caller that queues a band and then reads bgSubCommitSeqPending() holds a
	// ticket it can wait on without having to be anywhere in particular in the
	// loop when the ISR redeems it.
	static u32 bgSubCommitSeqPending();
	static u32 bgSubCommitSeqDone();
	static u32 bgSubCommitVb();

	// Bracket a composition that writes the shadow buffer in place. A commit
	// queued by somebody else - restoreTopScreen's full-screen one, or the
	// clear that runs just before the draw - would otherwise be sent by the
	// VBlank IRQ halfway through, which is a torn frame by definition.
	// beginCompose() takes the pending band away and hands it back; endCompose()
	// unions it with what was composed and queues the lot.
	// from: whoever draws only the rows from there on leaves what waits above them to the blank.
	static u32 beginCompose(int from = 0);
	static void endCompose(u32 saved, int y0, int h, bool dualFields);
	static void endComposeRect(u32 saved, int y0, int h, int x0, int x1, bool dualFields);

	// Commit just the box-art rect. The two writers that put GENUINELY
	// DIFFERENT pixels in the two de-band fields - drawBoxArt and
	// drawOverBoxArt's photo branch - must come through here rather than
	// queueBgSubCommit(), which copies field A over field B for the whole
	// screen and would throw the second field, and the temporal dither with
	// it, away.
	static void commitArtRect(int y0, int h);

	// True when a commit is queued but has not reached VRAM yet.
	static bool bgSubCommitQueued();

	// Push the marked band on alternate vblanks instead of every one. The
	// fallback for ISR_TOTAL running over its 4.0ms p95 budget: the commit still
	// lands well inside moveCursor's 9-vblank slide, and it is LOGGED rather
	// than applied silently.
	static void setBgSubCommitAlternate(bool on);
	static bool bgSubCommitAlternate();

	// Paint a box art that is already in the exact pixel format drawBoxArt()
	// would have produced - see navCatalogue.h. fieldB is the colour de-band
	// second field and may be NULL when de-banding is off, in which case the
	// de-banded pair is collapsed back to the plain image. No card I/O, no
	// lodepng, no allocation, no VCOUNT spin: about 1.5ms and one band commit.
	bool drawBoxArtFromCatalogue(const unsigned short *fieldA, const unsigned short *fieldB, int w, int h);
	// `changed`, when given: the only parts of the arena that can differ from
	// what the last composite composed (stageCompose.h Damage); empty = none.
	bool drawGameCase(const u16 *pixels, const u8 *alpha, int presence = 0, int stageOffset = 0, const StageCompose::Damage *changed = nullptr);
	// The case drawn straight onto the stage (stageBands.h). caseStageOpen says whether the stage is ready for it (what
	// drawGameCase asks before it rewrites only what changed, and no picture of the stage still waiting to be sent) and
	// what to draw on; caseStageClose sends it, or, with `drop`, nothing.
	struct CaseStage { u16 *first, *second; const u16 *back0, *back1, *colours; StageCompose::Covered *covered; bool again; u32 serial; };   // again: the stage and the arena are as the last such picture left them; serial: changes with the backdrop's picture
	// Drawn on by someone else meanwhile, the stage is taken back (CASE_BODY): only the rows they touched when none of the
	// case lies there, else the whole of it (`again` is false then). Not at once after stageChanged() unless `whole`.
	// mine: what waits to be sent is this drawing's own (deferBgSub).
	bool caseStageOpen(CaseStage &s, bool whole = false, bool mine = false);
	// For a picture that was finished only after this refresh's interrupt (navFolderLets.h): it still goes out in this refresh, as long as
	// the screen has not come to its first row. -> it did.
	bool bgSubCommitLate();
#ifdef HOME_GUEST_HW
	bool bgSubStraight();                                       // its rows may go onto the screen themselves, behind the beam: nothing of the stage waits to be sent, and nobody holds it back
#endif
	bool caseStageBusy(bool whole = false) const;   // it will open: only the last picture is still waiting for its refresh
	bool caseStageOurs(bool whole) const, caseStageWaits() const;
	const u16 *stageGround();                                   // what is behind the stage, 256 a row from its upper left corner
	// The colour of the tile's word (Play, Open) where the theme puts no frame under it, so that it stands on what lies behind the row; 0: it has its frame.
	inline u16 bareWord() const { return _bareWord; }
	void caseStageClose(int rowFirst, int rowLast, int colFirst, int colEnd, bool drop);
	// The new case's way to the stage. With one of the console's colour tables on it gets a page beside the stage instead, over the
	// same backdrop, and draws there in its own colours; bodyStageShow brings what it drew over, the case's own dots (`own0` to
	// `own1`, the screen's columns, a pair a row) through the table. Without a table it is caseStageOpen and nothing more.
	bool bodyStageOpen(CaseStage &s, bool whole, bool mine = false);
	bool bodyStageTinted() const;
	void bodyStageShow(int rowFirst, int rowLast, int colFirst, int colEnd, const s16 *own0, const s16 *own1);
	// Set for one drawGameCase(): something that stands on the stage behind the arena's picture, laid down between the
	// backdrop and it (the open case, wider than the arena, while a card starts a game). The stage's rows of 256 dots.
	static inline void (*behindArena)(u16 *rows, u16 *second) = nullptr;
	// The rows under the stage (L, the page, R), which an opened folder passes on its way down: goes up whenever anybody but
	// a caseStageClose draws them anew. stripOpen: the stage's corner whatever stands on it, for giving those rows back.
	static u32 stripSerial;
	bool stripOpen(u16 *&first, u16 *&second);
	// Object scene: composite only [x0,x1)x[y0,y1) of the arena over the cached
	// case backdrop and queue only those rows. Requires the backdrop to be ready
	// and a full drawGameCase(...,4096) call earlier in the same presentation;
	// returns false when the caller must use drawGameCase instead.
	bool drawObjectRect(const u16 *pixels, const u8 *alpha, int x0, int y0, int x1, int y1);
	// The same composite with the object placed (dx, dy) whole pixels away:
	// screen-stage rect [x0,x1)x[y0,y1) shows the arena's pixel (x-dx, y-dy).
	// Back's charge tremble re-places the last picture this way instead of
	// rendering it again (navObjectMotion.h, CHARGE).
	bool drawObjectRectShifted(const u16 *pixels, const u8 *alpha, int x0, int y0, int x1, int y1, int dx, int dy);
	// The same, from a (bw x bh) window of the arena kept elsewhere: its top-left
	// is arena (ox, oy) and it has `stride` pixels a row (Back's charge rattle
	// keeps its pre-rendered poses this way).
	bool drawObjectRectFrom(const u16 *pixels, const u8 *alpha, int stride, int ox, int oy, int bw, int bh,
	                        int x0, int y0, int x1, int y1, int dx, int dy);
	// The stage from edge to edge, not only where the arena lies: its rows [y0, y1), columns [x0, x1) of the screen, each laid by `line` (256 dots
	// and their coverage, which is 0 when it comes) over the backdrop. False: not now, as above.
	typedef void StageLine(int y, u16 *dots, u8 *alpha);
	// `straight`: who knows more of a row than its coverage lays it itself, over what the stage has, and says so (`laid`; else `line` does). `dots`: 256 near the processor, for its use.
	struct StageRow { int y; u16 *row; const u16 *back; u16 *dots; bool laid; };
	typedef void StageStraight(StageRow &is);
	bool drawStageLines(int x0, int y0, int x1, int y1, StageLine *line, StageStraight *straight = nullptr);
	// For who puts the rows on the screen itself, ahead of its line, and into the picture kept of it (navPrintRow.h): the stage's rows and its backdrop. False: something else has them now. Before
	// the first of them stageTaken.
	bool stageRows(u16 *&rows, const u16 *&back) const;
	static void stageTaken() { stageChanged(); }
#if OBJECT_UNDER
	// For an object that lays backdrop and shadow itself (objectUnder.h): the stage, when drawObjectRect would draw on it.
	// What waits to be sent is held until objectStageClose, which sends it with the rectangle given (rows of the stage,
	// columns of the screen).
	// Without `s` it only asks. again: nobody has drawn on the stage since the last objectStageClose.
	struct ObjectStage { u16 *first; const u16 *back, *colours; u32 waiting; bool again; };
	bool objectStageOpen(ObjectStage *s);
	void objectStageClose(const ObjectStage &s, int x0, int y0, int x1, int y1);
#endif
	void resetGameCaseBackdrop();
	bool gameCaseBackdropReady() const;
#ifndef HOME_GUEST
	void gameCaseBackdropAhead();   // some rows of it, while a clip has the upper screen
#endif
	// The scene that ends the held game (navEnding.h), and what is deleted (navBurst.h), lay their frames on the stage itself: the picture of the top
	// screen, and the backdrop for the stage's rows and for the rows below them, all indexed by whole screen rows.
	// False while the backdrop is being made or the screen is someone else's. stageSend: the rectangle it rewrote.
	bool stageOpen(u16 *&screen, const u16 *&stage, const u16 *&below, bool plain = false);   // plain: the theme's own picture, a cover without a case lies on it
	void stageSend(int x0, int y0, int x1, int y1);
	// Something other than the case's own composite drew on (or may have drawn
	// on) the top screen's stage rows, 20..171: the case's next composite lays
	// the whole stage down again instead of rewriting only what changed
	// (stageCompose.h). Every writer of those rows calls one of these.
	static bool _caseStageStraight;   // ... and it was drawn straight onto the stage
	static bool _caseStageHeld;   // the stage holds exactly the case's last composite over the backdrop
#if NAV_BURST
	// The stage's rows in the buffer hold a picture nobody is to see yet: of a case still in the air (gameCase.cpp, caseComes).
	// What waits above and below it, the status bar and the help line, goes out meanwhile, and the stage's own rows stay on the
	// screen as they are (flushBgSubCommit), until somebody sends rows of the stage again.
	static inline volatile bool _stageUnseen = false;
	static constexpr int StageEdge = 25;   // the status bar's rows end above it: its last ones can be the stage's first
	static inline volatile bool _stageShut = false;   // ... and nobody opens it but who shut it (navBurst.cpp)
	static void stageUnseen();
	static bool stageShut() { return _stageShut; }
	static void stageShuts() { _stageShut = true; stageUnseen(); }
	void stageShow();     // open again, with all that was drawn meanwhile
	static void stageSent(int y0, int y1) { if (!_stageShut && y0 < 20 + 152 && y1 > StageEdge) _stageUnseen = false; }
#else
	static void stageUnseen() {}
	static constexpr bool stageShut() { return false; }
	static void stageSent(int, int) {}
#endif
	static bool _stageBare;       // ... or the theme's picture and nothing else, while the backdrop is still being made
	static inline u8 _caseTaken[2] = {0, 152}; static inline bool _caseStageAnew = false;   // not held: the stage's rows others drew on; laid down anew, all of it is to be sent
#if OBJECT_UNDER
	static bool _objectStageHeld;   // ... or an object's last picture (objectStageClose)
	static void stageChanged() { _stageBare = _caseStageHeld = _objectStageHeld = false; _caseTaken[0] = 0; _caseTaken[1] = 152; }
#else
	static void stageChanged() { _stageBare = _caseStageHeld = false; _caseTaken[0] = 0; _caseTaken[1] = 152; }
#endif
	static void stageRowsChanged(int y0, int y1) {
		if (y1 > 20 + 152) ++stripSerial;
		if (y0 >= 20 + 152 || y1 <= 20) return;
		_stageBare = false;
		const u8 a = y0 > 20 ? y0 - 20 : 0, b = y1 < 20 + 152 ? y1 - 20 : 152;
		if (_caseStageHeld || a < _caseTaken[0]) _caseTaken[0] = a;
		if (_caseStageHeld || b > _caseTaken[1]) _caseTaken[1] = b;
#if OBJECT_UNDER
		_caseStageHeld = _objectStageHeld = false;
#else
		_caseStageHeld = false;
#endif
	}
	void caseComposeNote();
	void backdropRows(int rows);
	bool _flatArtWritten = false;
	// True when the last successful cover draw wrote flat pixels onto the top
	// screen; false when the game case took the art as its front instead and
	// nothing flat was written. The object scene's flat-art takeover (instant
	// cut) is only right in the first case.
	bool flatArtWritten() const { return _flatArtWritten; }
	bool flatArt(int &w, int &h) const;   // the cover that lies there without a case: its size, in the middle of the screen
	void flatArtGone();                   // it burst (navBurst.cpp)
	void drawGameCaseControls(bool visible);

	// Take drawBoxArt's two 192KB scratch buffers now rather than on the first
	// cover it has to decode. They are lazy, they are never freed, and they are
	// allocated AFTER navInit() probes the heap - so without this the probe
	// reports 384KB that is already spoken for and the tier chooser spends it
	// twice. Called once, before the probe.
	static void reserveBoxArtScratch();

	// The pixel work of drawOverBoxArt(), with no begin/commit of its own, so
	// the clear and the new art can share one band commit.
	void restoreBoxArtRectPixels(uint photoWidth, uint photoHeight, bool withPhoto = true);

	// Expand a 256x192 8-bit paletted image into the top screen. Used only by
	// NAV_INSTANT_IMAGE = 1, where the video's title frame is the instant image
	// instead of the box art: 49,152 palette lookups and a full-screen commit,
	// against the band-limited swap's two strided copies.
	bool drawTopImageFromIndices(const unsigned char *indices, const unsigned short *pal);

	// While the per-title video preview owns the top screen, BG3 is an 8-bit
	// paletted bitmap and VRAM bank C holds two index pages. EVERY routine that
	// writes 16-bit pixels to the sub screen must stand down, or its data is
	// displayed as palette indices - which looks like the image doubled into
	// vertical stripes in the wrong colours. Gating it here, at the choke
	// points, rather than at each of the callers, is what makes that safe.
	// Batch mode: while set, beginBgSubModify() skips its VRAM read-back and
	// commitBgSubModify() only marks the buffer dirty instead of spinning on
	// VCOUNT and pushing 96KB. Several draws can then be composed into one
	// image and sent out by a single vblank DMA - which is what lets the whole
	// top screen come back in one frame instead of one frame per widget.
	static void deferBgSub(bool deferred);
#ifndef HOME_GUEST
	// Both screens keep the picture they show, from bgHold() to bgRelease(), whatever is loaded and drawn meanwhile, and change in one
	// refresh. Main thread, everything at rest. False: they do not, all of it shows as it is drawn.
	static bool bgHold(bool still = true);   // still: the lower one too; without it something else covers it (themeCircle.h)
	static void bgRelease();
	static bool bgHeld();
#endif

	static void lockBgSub(bool locked);
	static bool bgSubLocked();
	static void flushBgSubCommit();
	// A hardware visit, as the preview clip gives the top screen back: the clip's pages lay where the
	// picture's blocks are, so the commit that follows writes every row, whatever range it was queued with.
	static void bgSubCommitWholePicture();

	// The name is BAKED: its pixels are resolved against the sub palette at
	// draw time and then cached, so it can never correct itself afterwards.
	// A caller that knows the live sub palette is temporarily somebody else's
	// (the gameplay preview owns it until the VBlank handler hands it back)
	// passes the palette that WILL be live instead of letting this read the
	// hardware. NULL means "the hardware palette is already the right one".
	void drawProfileName(const u16 *paletteOverride = NULL);
	void resetProfileName();
	// Draws background BG into the main-screen shadow. With deferCommit the
	// VRAM copy is left to flushBgMainCommit(), which the VBlank handler runs
	// at the top of the blank: the picture changes on the same frame it did
	// when the handler drew the background itself, and the draw (a 96 KB copy
	// or a BIOS decompression) now runs on the main thread.
	void drawBottomBg(int bg, bool deferCommit = false);
	static void flushBgMainCommit();
	static bool bgMainCommitQueued();
	void copyBottomBg(int bg, u16 *destination);

	void loadBoxArtToMem(const char *filename, int num);
	bool drawBoxArtImage(struct CoverPixels &image, uint imageWidth, uint imageHeight, int keepListing);
	// The cover file of slot `num` as loadBoxArtToMem() left it in memory (0xB000 bytes), or null.
	const unsigned char *boxArtInMem(int num) const;
	void drawOverBoxArt(uint photoWidth, uint photoHeight);
	void drawOverRotatingCubes();

	// Per-frame: the volume pill's picture (the HUD layer, navHudLayer.h, places it
	// and its VBlank side is hudVolumeVBlank()); macro mode: the bar indicator.
	void drawVolumeHud();
	void drawVolumeHudLate();  // the pill's picture out of the VBlank handler, while the main loop makes no pass
	// For the POWER-tap reply (navPowerReply.cpp; MENU_POWER_TAP_REPLY builds
	// only): the bottom background's top-left pixel is Home's backdrop.
	u16 bottomBackdropCorner() const;
	const u16 *replyStageBackground();   // objectTopBorder(): the stage the objects stand on
	void drawVolumeHudMacro(); // macro bottomBgLoad(): the screen was repainted - forget and re-tick
	void drawVolumeHudInComposite(); // paint into an open deferred composite (no commit)
	// The lid (HUD spec 4.6). At black: every transient on the top screen - the
	// volume pill - is taken down at once and
	// forgets itself. On opening, before the page lights: the level the hardware
	// has now (changed or not while shut) is the new baseline, so nothing enters
	// because of anything before or during the sleep.
	void lidHudBlack();
	void lidHudWake();

	void drawBatteryImage(int batteryLevel, bool drawDSiMode, bool isRegularDS);
	void drawBatteryImageMacro(int batteryLevel, bool drawDSiMode, bool isRegularDS);
	void drawBatteryImageCached();
	void resetCachedBatteryLevel();

	void drawShoulders(bool LShoulderActive, bool RShoulderActive, bool composingRestore = false);
	// Recent and Browse each keep their page line as it was last drawn. An up/down press puts the other's on the screen in its
	// own refresh (pagerRide, the VBlank handler); the browse loop, which comes to it later, then finds it standing (pagerStands).
	// key: what it says, never 0.
	void pagerKeep(int view, unsigned key);
	static unsigned pagerKey(bool left, bool right);
	void pagerRide(int view);
	bool pagerStands(int view, unsigned key);
	bool pageCounterFits();
	// Returns false when it drew NOTHING (the sub background is locked). The
	// caller must keep its reload flag set in that case: this used to return
	// void, the caller cleared the flag regardless, and a clock update dropped
	// during a lock was simply lost - for a second in the time's case and for
	// a whole day in the date's.
	// shadowOnly: write ONLY the top-screen shadow that a queued composite will
	// publish, never VRAM - for restoreTopScreen(), where VRAM may still be a
	// video preview's 8-bit page and must not be touched.
	bool drawDateTime(const char* date, int posX, int posY, bool isDate, bool shadowOnly = false);
	void drawDateTimeMacro(const char* date, int posX, int posY, bool isDate);

	void clearTopScreen();
	void unloadRotatingCubes();
	void unloadPhotoBuffer();
	void reloadPhotoBuffer();
	// The photo buffer holds a new photo (or none): keep the theme background's
	// photo window in step with it. Main loop only.
	void photoChanged();
	// True while the top screen's photo window shows the photo - not an object,
	// a game case or the navigation stage's own backdrop.
	static bool photoWindowShowsPhoto();
	static void videoSetup();
	void releaseAll();   // another theme comes (themeLive.h)
private:
	void applyUserPaletteToAllGrfTextures();

	void loadBubbleImage(const Texture& tex, int sprW, int sprH);
	void loadProgressImage(const Texture& tex);
	void loadDialogboxImage(const Texture& tex);
	void loadBipsImage(const Texture& tex);
	void loadScrollwindowImage(const Texture& tex);
	void loadButtonarrowImage(const Texture& tex);
	void loadMovingarrowImage(const Texture& tex);
	void loadLaunchdotImage(const Texture& tex);
	void loadStartImage(const Texture& tex);
	void loadStartbrdImage(const Texture& tex, int sprH);
	void loadSettingsImage(const Texture& tex);
	void loadManualImage(const Texture& tex);
	void loadBoxfullImage(const Texture& tex);
	void loadFolderCardsImage();
	void loadBoxemptyImage(const Texture& tex);
	void loadFolderImage(const Texture& tex);
	void loadCornerButtonImage(const Texture& tex, int arraysize,
											int sprW, int sprH);
	void loadSmallCartImage(const Texture& tex);
	void loadWirelessIcons(const Texture& tex);

	void loadBackgrounds();

	static int getVolumeLevel();
	static int getBatteryLevel();

private:

	/**
	 * Allocates space for and loads a glTexture into memory, returning a
	 * unique_ptr to the glImage array, and sets textureId to the ID of the
	 * loaded texture.
	 *
	 * arraySize is the size of the glImage array.
	 */
	unique_ptr<glImage[]> loadTexture(
						int *textureId, const Texture& texture,
						unsigned int arraySize,
						int sprW, int sprH, GL_TEXTURE_TYPE_ENUM texType);

public:
#if NAV_SELECT_SHEET
	const Texture *selectCornerTexture() const { return _cornerButtonTexture.get(); }
	const Texture *selectCartTexture() const { return _smallCartTexture.get(); }
	const Texture *selectManualTexture() const { return _manualIconTexture.get(); }
	const Texture *selectBorderTexture() const { return _startBorderTexture.get(); }
	const Texture *selectPaperTexture() const { return _dialogBoxTexture.get(); }
#endif
	const glImage *bubbleImage() { return _bubbleImage.get(); }
	const glImage *progressImage() { return _progressImage.get(); }
	const glImage *dialogboxImage() { return _dialogboxImage.get(); }
	const glImage *bipsImage() { return _bipsImage.get(); }
	const glImage *barMarksImage() { return _barMarksImage.get(); }   // several marks in one (barMarks.h), only in one-screen mode; or null
	const glImage *scrollwindowImage() { return _scrollwindowImage.get(); }
	const glImage *buttonarrowImage() { return _buttonarrowImage.get(); }
	const glImage *movingArrowImage() { return _movingarrowImage.get(); }
	const glImage *launchdotImage() { return _launchdotImage.get(); }
	const glImage *startImage() { return _startImage.get(); }
	const glImage *startbrdImage() { return _startbrdImage.get(); }
	const glImage *settingsImage() { return _settingsImage.get(); }
	const glImage *manualImage() { return _manualImage.get(); }
	const glImage *boxfullImage() { return _boxfullImage.get(); }
	// The colour of a shadow lying on a tile: the middle of its face, a third darker.
	u16 tileShade() const { return _tileShade; }
	// Where a tile shows what lies on it, in dots of the 64x64 tile: the opening of the theme's frame, or, where that has none, the tile's own face.
	struct TileFace { int8_t left, top, right, bottom; };
	const TileFace &tileFace() const { return _tileFace; }
	bool frameIsTile() const { return _frameIsTile; }
	struct Pit { int8_t x0, x1, y0, y1; u16 colour; };          // of the box's dots, ends included
	const Pit *emptyPlace(int &count) const { count = _pits; return _pit; }
	bool sheetGoesOn() const { return _sheetGoesOn; }   // the sheet's picture itself reaches the foot of the screen
	bool sheetWoven() const { return _sheetWoven; }     // its paper is a pattern
	void dialogInk();
	const glImage *boxemptyImage() { return _boxemptyImage.get(); }
	const glImage *folderImage() { return _folderImage.get(); }
	const glImage *selectionActionImage(int action) { return _contextualStartLoaded && action>=0 && action<6 ? &_startImage[action] : nullptr; }
	// Every seated folder tile is this one picture now, with or without an icon
	// on it: frame 2, the plain shell. Frame 3 used to be the same shell with a
	// pressed-in mark for "no icon assigned" and is no longer drawn at all.
	const glImage *folderShellImage() { return _folderShellLoaded ? &_boxfullImage[2] : boxfullImage(); }
	// True only when a derived shell actually exists to draw folders with.
	bool folderShellSeated() const { return _folderShellLoaded; }
	// One card of the stack behind a folder tile's preview icon, or null when
	// this theme has no derived shell to draw it on.
	const glImage *folderCardImage() { return _folderCardsLoaded ? _folderCardsImage.get() : nullptr; }
	const glImage *folderFocusImage(int frame) { return _folderShellLoaded && _folderStartbrdImage ? &_folderStartbrdImage[frame] : nullptr; }
	const glImage *cornerButtonImage() { return _cornerButtonImage.get(); }
	const glImage *smallCartImage() { return _smallCartImage.get(); }
	const glImage *wirelessIcons() { return _wirelessIcons.get(); }


	// Resident theme tiles the top-screen object scene re-uses as-is (no copies).
	const Texture *boxTexture() const { return _boxTexture.get(); }
	const Texture *bubbleTexture() const { return _bubbleTexture.get(); }
	const Texture *lowerPicture(int i) const { return i < int(_backgroundTextures.size()) ? &_backgroundTextures[i] : nullptr; }   // 1 the wallpaper, 2 with the title box
	const Texture *iconGBTexture() { return _iconGBTexture.get(); }
	const Texture *iconGBATexture() { return _iconGBATexture.get(); }
	const Texture *iconGBAModeTexture() { return _iconGBAModeTexture.get(); }
	const Texture *iconGGTexture() { return _iconGGTexture.get(); }
	const Texture *iconMDTexture() { return _iconMDTexture.get(); }
	const Texture *iconNESTexture() { return _iconNESTexture.get(); }
	const Texture *iconSGTexture() { return _iconSGTexture.get(); }
	const Texture *iconSMSTexture() { return _iconSMSTexture.get(); }
	const Texture *iconSNESTexture() { return _iconSNESTexture.get(); }
	const Texture *iconPLGTexture() { return _iconPLGTexture.get(); }
	const Texture *iconA26Texture() { return _iconA26Texture.get(); }
	const Texture *iconCOLTexture() { return _iconCOLTexture.get(); }
	const Texture *iconM5Texture() { return _iconM5Texture.get(); }
	const Texture *iconINTTexture() { return _iconINTTexture.get(); }
	const Texture *iconPCETexture() { return _iconPCETexture.get(); }
	const Texture *iconWSTexture() { return _iconWSTexture.get(); }
	const Texture *iconNGPTexture() { return _iconNGPTexture.get(); }
	const Texture *iconCPCTexture() { return _iconCPCTexture.get(); }
	const Texture *iconVIDTexture() { return _iconVIDTexture.get(); }
	const Texture *iconIMGTexture() { return _iconIMGTexture.get(); }
	const Texture *iconMSXTexture() { return _iconMSXTexture.get(); }
	const Texture *iconMINITexture() { return _iconMINITexture.get(); }
	const Texture *iconHBTexture() { return _iconHBTexture.get(); }
	const Texture *iconUnknownTexture() { return _iconUnknownTexture.get(); }

	const Texture *leftShoulderTexture() { return _leftShoulderTexture.get(); }
	const Texture *rightShoulderTexture() { return _rightShoulderTexture.get(); }
	const Texture *leftShoulderGreyedTexture() { return _leftShoulderGreyedTexture.get(); }
	const Texture *rightShoulderGreyedTexture() { return _rightShoulderGreyedTexture.get(); }

	FontGraphic *dateTimeFont() { return _dateTimeFont.get(); }
	FontGraphic *usernameFont() { extern FontGraphic *smallFont; return _usernameFont ? _usernameFont.get() : smallFont; }
	FontGraphic *smallFont() { extern FontGraphic *smallFont; return smallFont; }

	static u16* bgSubBuffer2();
	static u16* photoBuffer();
	static u16* photoBuffer2();
	static u16* frameBuffer(bool secondBuffer);
	static u16* frameBufferBot(bool secondBuffer);

	const Texture *volumeTexture(int texture) {
		switch(texture) {
			case 4:
				return _volume4Texture.get();
			case 3:
				return _volume3Texture.get();
			case 2:
				return _volume2Texture.get();
			case 1:
				return _volume1Texture.get();
			case 0:
			default:
				return _volume0Texture.get();
		}
	}


	const Texture *batteryTexture(int texture, bool dsiMode, bool regularDS) {
		if (dsiMode) {
			switch(texture) {
				case 8:
					return _batterychargeblinkTexture.get();
				case 7:
					return _batterychargeTexture.get();
				case 4:
				default:
					return _battery4Texture.get();
				case 3:
					return _battery3Texture.get();
				case 2:
					return _battery2Texture.get();
				case 1:
				case 0:
					return _battery1Texture.get();
				case -1:
					return _battery0Texture.get();
			}
		} else {
			switch (texture) {
				case 8:
					return _batterychargeblinkTexture.get();
				case 7:
					return _batterychargeTexture.get();
				default:
					return regularDS ? _batteryfullDSTexture.get() : _batteryfullTexture.get();
				case 1:
				case 0:
					return _batterylowTexture.get();
			}
		}
	}

private:
	vector<Texture> _backgroundTextures;
	bool _topKept = false;   // the top one's dots lie in _topBorderBuffer alone; what ground() says of it is packedGround[0]

	unique_ptr<glImage[]> _progressImage;
	unique_ptr<glImage[]> _dialogboxImage;
	unique_ptr<glImage[]> _bipsImage;
	unique_ptr<glImage[]> _barMarksImage;
	unique_ptr<glImage[]> _scrollwindowImage;
	unique_ptr<glImage[]> _buttonarrowImage;
	unique_ptr<glImage[]> _movingarrowImage;
	unique_ptr<glImage[]> _launchdotImage;
	unique_ptr<glImage[]> _startImage;
	unique_ptr<glImage[]> _startbrdImage;
	unique_ptr<glImage[]> _settingsImage;
	unique_ptr<glImage[]> _manualImage;
	unique_ptr<glImage[]> _boxfullImage;
	u16 _tileShade = 0;
	TileFace _tileFace = {8, 4, 56, 52}, _frameOpen = {-1, -1, -1, -1};
	bool _frameIsTile = false, _sheetGoesOn = false, _sheetWoven = false;
	unique_ptr<glImage[]> _folderCardsImage;
	static constexpr int MaxPits = 16;
	Pit _pit[MaxPits];
	int _pits = 0;
	void pitMake(const Texture &box);
	unique_ptr<glImage[]> _boxemptyImage;
	unique_ptr<glImage[]> _folderImage;
	bool _contextualStartLoaded = false;
	bool _folderShellLoaded = false;
	bool _folderCardsLoaded = false;
	unique_ptr<glImage[]> _folderStartbrdImage;
	int folderStartbrdTexID = 0;
	unique_ptr<glImage[]> _cornerButtonImage;
	unique_ptr<glImage[]> _smallCartImage;
	unique_ptr<glImage[]> _wirelessIcons;
	unique_ptr<glImage[]> _bubbleImage;

	unique_ptr<Texture> _bipsTexture;
	unique_ptr<Texture> _boxTexture;
	unique_ptr<Texture> _bubbleTexture;
	unique_ptr<Texture> _buttonArrowTexture;
	unique_ptr<Texture> _cornerButtonTexture;
	unique_ptr<Texture> _dialogBoxTexture;
	unique_ptr<Texture> _folderTexture;
	unique_ptr<Texture> _launchDotTexture;
	unique_ptr<Texture> _movingArrowTexture;
	unique_ptr<Texture> _progressTexture;
	unique_ptr<Texture> _scrollWindowTexture;
	unique_ptr<Texture> _smallCartTexture;
	unique_ptr<Texture> _startBorderTexture;
	unique_ptr<Texture> _startTextTexture;
	u16 _bareWord = 0;
	unique_ptr<Texture> _wirelessIconsTexture;
	unique_ptr<Texture> _settingsIconTexture;
	unique_ptr<Texture> _manualIconTexture;

	unique_ptr<Texture> _boxFullTexture;
	unique_ptr<Texture> _boxEmptyTexture;

	unique_ptr<Texture> _iconGBTexture;
	unique_ptr<Texture> _iconGBATexture;
	unique_ptr<Texture> _iconGBAModeTexture;
	unique_ptr<Texture> _iconGGTexture;
	unique_ptr<Texture> _iconMDTexture;
	unique_ptr<Texture> _iconNESTexture;
	unique_ptr<Texture> _iconSGTexture;
	unique_ptr<Texture> _iconSMSTexture;
	unique_ptr<Texture> _iconSNESTexture;
	unique_ptr<Texture> _iconPLGTexture;
	unique_ptr<Texture> _iconA26Texture;
	unique_ptr<Texture> _iconCOLTexture;
	unique_ptr<Texture> _iconM5Texture;
	unique_ptr<Texture> _iconINTTexture;
	unique_ptr<Texture> _iconPCETexture;
	unique_ptr<Texture> _iconWSTexture;
	unique_ptr<Texture> _iconNGPTexture;
	unique_ptr<Texture> _iconCPCTexture;
	unique_ptr<Texture> _iconVIDTexture;
	unique_ptr<Texture> _iconIMGTexture;
	unique_ptr<Texture> _iconMSXTexture;
	unique_ptr<Texture> _iconMINITexture;
	unique_ptr<Texture> _iconHBTexture;
	unique_ptr<Texture> _iconUnknownTexture;

	unique_ptr<Texture> _volume0Texture;
	unique_ptr<Texture> _volume1Texture;
	unique_ptr<Texture> _volume2Texture;
	unique_ptr<Texture> _volume3Texture;
	unique_ptr<Texture> _volume4Texture;

	unique_ptr<Texture> _battery0Texture;
	unique_ptr<Texture> _battery1Texture;
	unique_ptr<Texture> _battery2Texture;
	unique_ptr<Texture> _battery3Texture;
	unique_ptr<Texture> _battery4Texture;
	unique_ptr<Texture> _batterychargeTexture;
	unique_ptr<Texture> _batterychargeblinkTexture;
	unique_ptr<Texture> _batteryfullTexture;
	unique_ptr<Texture> _batteryfullDSTexture;
	unique_ptr<Texture> _batterylowTexture;

	unique_ptr<Texture> _leftShoulderTexture;
	unique_ptr<Texture> _rightShoulderTexture;
	unique_ptr<Texture> _leftShoulderGreyedTexture;
	unique_ptr<Texture> _rightShoulderGreyedTexture;

	unique_ptr<FontGraphic> _dateTimeFont;
	unique_ptr<FontGraphic> _usernameFont;

private:
	int bubbleTexID;
	int bipsTexID;
	int barMarksTexID = 0;
	int scrollwindowTexID;
	int buttonarrowTexID;
	int movingarrowTexID;
	int launchdotTexID;
	int startTexID;
	int startbrdTexID;
	int settingsTexID;
	int manualTexID;
	int boxfullTexID;
	int folderCardsTexID = 0;
	int boxemptyTexID;
	int folderTexID;
	int cornerButtonTexID;
	int smallCartTexID;

	int progressTexID;
	int dialogboxTexID;
	int wirelessiconTexID;

private:
	void paintVolumeRect(int level, int y, int reveal, bool mainScreen);   // the one writer of the volume rect (macro bar indicator)
	void drawVolumeHudPicture(bool late);
	void drawVolumeHudBg();    // macro mode's bar indicator tick
	int _cachedBatteryLevel;
	bool _profileNameLoaded;
	int _previousDateWidth = 0;
	int _previousTimeWidth = 0;
};


//   xbbbbbgggggrrrrr according to http://problemkaputt.de/gbatek.htm#dsvideobgmodescontrol


typedef singleton<ThemeTextures> themeTextures_s;
inline ThemeTextures &tex() { return themeTextures_s::instance(); }

#endif
