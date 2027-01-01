#include "manualPack.h"
#include "gameCase.h"
#include "keptRoom.h"
#include "navArtwork.h"
#include "navBurst.h"
#include "homeEnding.h"
#include "common/powerTapReply.h"   // MENU_POWER_TAP_REPLY
#if MENU_POWER_TAP_REPLY
#include "navPowerReply.h"
#endif
#include "gameCaseAutoMotion.h"
#include "gameCaseRaster.h"
#include "gameCaseInterior.h"
#include "gameCartridgeLaunch.h"
#include "gameCaseQuickLaunch.h"
#include "gameCaseInteriorRaster.h"
#include "stageBands.h"
#include "caseStage.h"
#if CASE_BODY
#include "navSelectSheetView.h"   // navSheetChoice
#include "caseMove.h"
#include "caseSweep.h"
#include "coldPages.h"
#if !defined(HOME_GUEST) || defined(COLD_TILES)
#include "caseAhead.h"
#endif
#ifdef HOME_GUEST
bool homeMenuPausedSelection(), homeMenuHeldBox();   // homeGuest/menuHome.h
static bool homePictured() { return homeMenuPausedSelection() && !homeMenuHeldBox(); }   // a game that waits, and its picture stands for it. Without one its box does, as any other's of the row
#endif
#endif
#ifdef HOME_GUEST
bool homeEndingBack();            // homeEnding.h
#endif
#include "gameCaseItem.h"
#include "gameCaseTrayCache.h"
#include "gameCaseDrawn.h"
#include "navInput.h"
bool navTransitionActive();    // navTransition.h, which brings gl2d.h with it
bool navTransitionHolding();
unsigned navPageNow();   // fileBrowse.cpp: another number for each page read
#include "navGameKey.h"
#include "navObjectScene.h"
#include "navObjectMotion.h"   // NavObject::Look: the POWER-tap look, shared with every top-screen object
#include "graphics/launchCard.h"
#if CASE_BODY && defined(LAUNCH_CARD)
#define CASE_OLD_GONE 1   // every start goes by card (gameLaunch.cpp): the case of before, open, and the start out of it are not in the menu at all
#else
#define CASE_OLD_GONE 0
#endif
#include "graphics/navStepTogether.h"
#include "graphics/ThemeTextures.h"
#include "graphics/ThemeConfig.h"
#include "common/twlmenusettings.h"
#include "ndsheaderbanner.h"
#include "fileBrowse.h"
#include "navLibrary.h"
#include "navCatalogue.h"
#include "navTrace.h"
#include "gamePreview.h"
#include "homeRoom.h"
#include "gameSfx.h"
#include "cardRun.h"
#include "rowCovers.h"
#include "coverLoad.h"
#include "graphics/topBox.h"
#include "graphics/clipFade.h"
#ifdef HOME_GUEST_HW
#include "previewMotion.h"
#endif
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <sys/stat.h>
#include <sys/statvfs.h>
#ifdef ARM9   // the console's heap (heapFreeBytes); host harnesses build this file too
#include <malloc.h>
#include <stdarg.h>
#include <unistd.h>
extern "C" char *fake_heap_end;
#endif
// What is written in this file decides and arranges; the dots are drawn in the headers above, which are built for speed.
#if defined(__arm__) && CASE_BODY
#pragma GCC optimize ("Os")
#endif

extern volatile u32 vblankCount;
extern u16 *colorTable;
extern bool boxArtLoaded;
bool navSlotIsReady(int slot);
static bool drawnWanted();
bool navCoverBeside();
bool navBrowseWorks();
#if QUICK_SWAP && !defined(HOME_GUEST)
extern bool printTile();
#else
static constexpr bool printTile() { return false; }
#endif
namespace {
using namespace GameCaseRaster;
constexpr int FacePixels = 128 * 128, TexturePixels = FacePixels * 2 + 16 * 128;
struct Case {
    char id[NavGameIdentity::KeySize] = {};   // navGameKey()
    unsigned flags = 0;
    u16 pixels[TexturePixels];
};
#if CASE_BODY && !defined(HOME_GUEST)
// 139 KB, from working memory: the menu's fixed memory ends at a line (tools/cold-pages/memory-budget.json), and the new case's code
// and tables take as much of it as these two did. Made before main(), when all of the memory is free; Home keeps them fixed.
Case &current = *new Case(), &next = *new Case();
#else
Case current, next;
#endif
static_assert(TexturePixels == GameCaseDrawn::TexturePixels && NavGameIdentity::KeySize == GameCaseDrawn::KeySize, "a drawn box is an artwork file like any other");
char awaited[NavGameIdentity::KeySize] = {};   // the selected program's box is still being drawn; its object stands there meanwhile
alignas(4) u16 KEPT(frame)[Pixels] KEPT_ROOM(u16[Pixels]); alignas(4) u8 KEPT(alpha)[Pixels] KEPT_ROOM(u8[Pixels]);   // (keptRoom.h) coverage is scanned a word at a time (stageCompose.h); the raster writes pixel pairs
bool details = false, automatic = true, wanted = false, paintPaused = false;
u32 lastVb = 0, selectedVb = 0, motionAge = 0;
// The case's own time: every vblank its tick has seen, at most three at a time
// (the tick's own clamp, below). The halo's pulse and the aligning card's bob
// are drawn from it, like everything else here that moves: drawn from the
// absolute vblankCount they jumped to a new phase whenever the menu had not run
// for a while - a lid closed and opened (lane/lid-audit), or a long stall.
u32 caseClock = 0;
#if CASE_BODY
constexpr int CaseRestYaw = CaseMove::RestYaw;
// The case as it moves (caseMove.h). `yaw` and `zoom` below say what it does to everybody else; what others put into them
// (a look handed over, a new case) is taken up at the next refresh. `bodyPose`: this picture's.
CaseMove::Body body; int bodyYaw = CaseRestYaw; CaseBody::Pose bodyPose, bodyDrawn; int lidTaps = 0; bool lidLay = false;
void bodyAnew() { body = CaseMove::Body{}; bodyYaw = CaseRestYaw; }
#else
constexpr int CaseRestYaw = -2000;
inline void bodyAnew() {}
#endif
int scale = 0, velocity = 0, yaw = CaseRestYaw;
int zoom = 4096;
// What the player's hands are doing to whatever is on show (gameCaseHandling.h).
GameCaseHandling::Hands hands;
FILE *asset = nullptr;
char assetId[NavGameIdentity::KeySize] = {}, attemptedId[NavGameIdentity::KeySize] = {};
unsigned assetFlags = 0; size_t assetRead = 0;
// The case art streams into a staging buffer before it replaces the shown
// sleeve, so a truncated file never shows half a sleeve. 69,632 B, used only
// while an art file is open: on the heap from the open to closeAsset(), not
// in the image for the whole session (memory round 2). No memory:
// artWithoutRoom().
// On a cache line, where the file's whole sectors land too (its header is 32
// bytes): in Home the card writes them there itself, in as few requests as the
// piece asked for has clusters.
struct StagingFree { void operator()(u16 *p) const { free(p); } };
std::unique_ptr<u16[], StagingFree> staging;
#ifdef HOME_GUEST
unsigned coverReaders = 0;
bool unseen = false;   // gameCaseUnseen()
#else
constexpr bool unseen = false;
#endif
char heldShown[NavGameIdentity::KeySize] = {};   // Home: this game's box is asked for by name, whatever tile is selected (gameCaseShowHeld)
constexpr size_t StagingBytes = TexturePixels * sizeof(u16);
// Home: WHAT STANDS STAYS UNTIL THE NEXT ONE IS WHOLE. Read only once the stage was free, the next box left it bare for as long as
// the card took. Waits: nobody has named the next one yet; Reads: into `next`, which lies idle; Whole: they change places at once.
enum class Swap : u8 { No, Waits, Reads, Whole };
#ifdef HOME_GUEST
Swap swaps = Swap::No; bool swapGood = false, swapHalf = false /* it came with its front alone: frontOnly */; u32 swapVb = 0; FILE *swapFile = nullptr; size_t swapRead = 0;
void swapTo(Swap s) { if (swapFile) fclose(swapFile); swapFile = nullptr; swapRead = 0; swapGood = swapHalf = false; swaps = s; swapVb = vblankCount; }
#else
constexpr Swap swaps = Swap::No; constexpr bool swapGood = false, swapHalf = false;
inline void swapTo(Swap) {}
#endif
inline bool swapHolds() { return swaps == Swap::Waits || swaps == Swap::Reads; }
static_assert(StagingBytes % 32 == 0, "aligned_alloc takes whole lines");
u32 renderCount = 0, renderTotalUs = 0, renderMaxUs = 0;
u32 rasterTotalUs = 0;
u32 cardVb = ~0u;
GameCaseInterior::Motion interior;
GameCaseInterior::Origin caseOrigin;
GameCaseInteriorRaster::Scene renderScene;
// What only an opened case needs - Details, or a quick launch - lives in one
// heap block, not in the image (memory round 2: about 227 KB of zero-filled
// data that sat in the DS-mode image for the whole session; before 6f191d2cb
// 87 KB of it was initialised data). The block holds the case's contents
// (the manual's two faces and the Game Card label, streamed from
// caseinside/<id>.bin), the tray's plastic, the settled tray's cache and the
// lid clips' patch.
// The ordinary menu makes it where the tray's plastic was drawn when these
// buffers were static: the first painted tick that shows the case (in Browse,
// or the first tick of Details or a quick launch when the case was not shown
// before), and the plastic is drawn there in full, as it was then. So no press
// does more work than it did before; only the memory moved from the image to
// the heap. It stays for the rest of the session: Details reopened on the same
// game still finds its contents loaded. Home instead loans it only to Details
// or quick launch and reloads contents after either owner releases it. The
// complete plastic is still drawn before the first interior pose.
// If the heap refuses the block, it is
// tried again when Details opens or a quick launch starts, not every tick;
// without it the case stays closed in Details (nothing to take out) and a
// quick launch shows a plain card: never a crash.
// Home with the new case (CASE_BODY): the new inside has its own block (TrayArt), so the old tray's plastic and cache, 126 KB,
// are not part of the store there; they are made when the old tray is really drawn (a start from the row), and go with the store.
#if defined(HOME_GUEST) && CASE_BODY
#define CASE_OLD_TRAY_APART 1
#else
#define CASE_OLD_TRAY_APART 0
#endif
struct OldTray {
    u16 plastic[FacePixels];
    GameCaseTrayCache::Cache trayCache;
};
struct DetailsStore {
    u16 contents[3 * FacePixels];
#if !CASE_OLD_TRAY_APART && !CASE_OLD_GONE
    OldTray old;
#endif
#if !CASE_OLD_GONE
    GameCaseItem::ClipPatch clipPatch;
#endif
};
DetailsStore *store = nullptr;
OldTray *oldTray = nullptr;   // in the store, or apart
constexpr size_t ContentsBytes = sizeof(DetailsStore::contents);
u16 *contents = nullptr, *plastic = nullptr;   // into the store, once it exists
// The settled tray's cache, used as before; without the store nothing is
// cached, so nothing is restored and nothing saved.
struct TrayCacheRef {
    void invalidate() { if (oldTray) oldTray->trayCache.invalidate(); }
    void arenaChanged() { if (oldTray) oldTray->trayCache.arenaChanged(); }
    void drawnOver(const StageCompose::Rect &r) { if (oldTray) oldTray->trayCache.drawnOver(r); }
    void drawnOverAll() { if (oldTray) oldTray->trayCache.drawnOverAll(); }
    bool restore(const GameCaseTrayCache::Key &k, u16 *out, u8 *outAlpha) const { return oldTray && oldTray->trayCache.restore(k, out, outAlpha); }
    bool restoreDamage(const GameCaseTrayCache::Key &k, u16 *out, u8 *outAlpha, StageCompose::Damage &restored) {
        return oldTray && oldTray->trayCache.restoreDamage(k, out, outAlpha, restored);
    }
    // The tray as the picture behind a piece in hand (GameCaseTrayCache::Cache::flatten), or none.
    const u16 *flatten(const GameCaseTrayCache::Key &k, const u16 *back, u32 serial, bool &fresh) {
        auto *const c = oldTray ? &oldTray->trayCache : nullptr;
        return c && c->valid && c->key == k && c->flatten(back, StageCompose::ScreenWidth, serial, fresh) ? c->pixels : nullptr;
    }
    void save(const GameCaseTrayCache::Key &k, const u16 *in, const u8 *inAlpha) { if (oldTray) oldTray->trayCache.save(k, in, inAlpha); }
} trayCache;
bool plasticDrawn = false;   // the store's plastic: drawn once, in full
bool storeRefused = false;   // the heap said no: the tick does not ask again
#ifdef HOME_GUEST
// An early Open press belongs to this Details visit, even if its cover/sleeve
// still owns the preparation phase. Cancel, options and leaving clear it.
bool detailsOpenPending = false;
#endif
// Details is coming up around a box that already stands: it moves on, but what only the page needs (the contents' reads,
// the tray's plastic) waits for the page's first drawing, so the sheet's own entrance keeps its pace.
bool detailsComing = false;
bool pageFirst = false;   // Home's Details makes one pass before its page is drawn: nothing of the case is read in it (gameCaseBehindClip)
#if NAV_HELD_CARD
// Details of the held game: its picture stands until its box is whole, and goes as that comes in.
bool behindHeld = false, behindAny = false; u32 behindVb = 0;   // Any: no artwork file; what updateBoxArt() finds for it
#endif
void plasticFinish() {
    if (!oldTray || plasticDrawn) return;
    GameCaseInteriorRaster::casePlastic(plastic); plasticDrawn = true;
}
u32 heapFreeBytes();   // below: the console's free heap, as navTrace's resource line reads it
constexpr u32 BoxRoom = (70 + 45 + 100) * 1024;   // a box is never made out of the last of the memory: 70 KB for the pixels, 45 to draw with
// What must stay free for the preview, the readers and the open case, less the rooms the case has already.
#if CASE_BODY && !defined(HOME_GUEST)
u32 plentyLeft();   // below
#else
constexpr u32 plentyLeft() { return 768 * 1024; }
#endif
void sweepStops();   // below: the run of a cover over its box gives its 70 KB back
bool ensureStore() {
    if (store) return true;
    store = new (std::nothrow) DetailsStore;
    if (!store) {
        sweepStops();
#ifdef HOME_GUEST
        homeEndingAheadDrop();
#endif
        store = new (std::nothrow) DetailsStore;   // (it is made in one piece, and may be asked for in the middle of a run)
    }
    storeRefused = !store;
    if (!store) {
        char note[96]; snprintf(note, sizeof(note), "case: no memory for the opened case (heap free %lu B); it stays closed", (unsigned long)heapFreeBytes());
        navLogNote(note);
        return false;
    }
    contents = store->contents;
#if !CASE_OLD_TRAY_APART && !CASE_OLD_GONE
    oldTray = &store->old; plastic = oldTray->plastic;
#endif
    plasticDrawn = false;
    if (navTrace()) {
        // How close the heap came: the store is made once a session, the
        // first time the case is painted (memory round 2).
        char note[96]; snprintf(note, sizeof(note), "case: Details store %u B made; heap free after it %lu B", unsigned(sizeof(DetailsStore)), (unsigned long)heapFreeBytes());
        navLogNote(note);
    }
    return true;
}
u32 artRevision=0, contentsRevision=0;
// The exterior raster depends on the final pose and loaded sleeve, not time.
// Keep compositing it so a changed backdrop/overlay is restored immediately.
Pose cachedExteriorPose{};
u32 cachedExteriorArt = 0, cachedExteriorFlags = 0, rasterCacheHits = 0;
bool exteriorRasterValid = false;
#if CASE_BODY && (!defined(HOME_GUEST) || TOP_BOX_SOFT)
#define CASE_ROW 1   // with the row: the next case comes while the last one goes, on the layer (topBox.h)
#else
#define CASE_ROW 0
#endif
// THE ROW IN HOME WITHOUT A LAYER (topBoxSoft.h needs its processor). No covers read ahead, but the rest needs no more than Home has: the case that is left goes aside
// drawn, turning away as on the menu's layer, and the next one comes in from the other side at once, in plain paper. 0: as
// before, it shrinks, and the stage stands empty until the next cover has been read.
#ifndef CASE_ASIDE
#define CASE_ASIDE (CASE_BODY && !CASE_ROW)
#endif
#define CASE_PAPER (CASE_ROW || CASE_ASIDE)
#ifdef HOME_GUEST
#define CASE_HOME CASE_PAPER   // the row beside a game that waits
#else
#define CASE_HOME 0
#endif
#define CASE_AHEAD CASE_PAPER   // the boxes beside the selected one are read while the row rests, where its covers have none of them (rowCovers.h): a program's own. In Home too, where the room is there (AheadLeaves)
// Its covers in one file, read ahead (rowCovers.h), and the case that stands becoming the next game's in quick steps: in both.
#if CASE_ROW || (CASE_ASIDE && defined(HOME_GUEST))
#define CASE_COVERS 1
#else
#define CASE_COVERS 0
#endif
#if CASE_BODY
// THE CASE COMES. The stage is cleared (a theme's photo fades), the case is drawn once at rest and laid on the layer, and that
// brings it up over the hinge, or in from the side the row came from, a step every refresh (topBox.h). The picture it was lifted
// from has its shadow and waits in the stage's buffer (landing): it goes out as the layer has the case down, so that the two are
// one from then on. A clip still dissolving has that layer: the case climbs behind it, drawn. Home's top screen has no layer:
// it grows, as before, and its shadow gathers under it.
enum class Comes : u8 { No, Clears, Flies, Climbs, Grows } comes = Comes::No;
int shadeAge = 99, comesSide = 0;   // comesSide: the way the row went, -1 or 1; 0: up over the hinge
constexpr int ShadeWhole = 8;
bool caseShaded() { return shadeAge >= ShadeWhole; }
int clearStep = 0; bool caseLands = false;
constexpr int Climb = 8; constexpr int ClimbAt[Climb + 1] = {0, 8, 24, 43, 59, 72, 82, 89, 92};   // the sheet's edge, of 92 dots (topBox.cpp, Edge)
int climbs = Climb;                                // behind a clip: how far up it is
#if CASE_ASIDE
struct Aside {   // 0 its place, 4096 one place to the right: the layer's own steps (topBox.cpp, Row)
    static constexpr int Steps = 7; bool on = false, leaves = false, turned = false; int from = 0, to = 0, age = 0;
    int place() const { constexpr u16 Row[Steps + 1] = {0, 636, 1624, 2472, 3178, 3672, 4025, 4096}; return on ? from + (to - from) * Row[std::min(age, Steps)] / 4096 : 0; }
    void go(int start, int goal, bool away) { from = start; to = goal; age = 0; on = true; leaves = away; turned = false; }
    bool there() const { return age >= Steps; }
    bool nearly() const { return on && leaves && (turned || age >= Steps - 2); }   // the next one may come (as topBox.cpp has it)
} aside;                  // turned: sent away before it was there; the next one takes its place on the way
// A held arrow runs the tiles past, six refreshes each: the last case goes aside and none comes until the row stands (the arrow may be held on at its end).
// A picture of a case makes a pass three refreshes long instead of two, and the tiles came eight apart.
u32 steppedVb = 0;
bool rowRuns() { return navInputRuns() && vblankCount - steppedVb < 9; }
bool asideWide = false;   // the stage holds dots of it beyond the arena's columns
#endif
struct { bool on = false; u32 art; int wrote[4]; } landing;   // the stage's own picture of the case that is on the layer: drawn, not sent
#endif
#if !CASE_BODY
constexpr int shadeAge = 1, ShadeWhole = 1; constexpr bool caseShaded() { return true; }
#endif
bool lifted = false;   // the box is on its own layer, on its way out (topBox.h): here only its backdrop goes
bool lightUnseen = false;   // it flies, and the light behind it was not on the screen yet: called back now, it goes without (the light comes with the landing)
// The ground shadow is drawn into the same raster (caseGround), from the
// player's zoom and the floor line caseZoomNow() gives: both are in the key
// too, not only the pose they usually follow (7cfb3a65c's still-case cache,
// ported with the ground; DECISIONS row 169).
int cachedExteriorZoom = 0, cachedExteriorFloorZoom = 0;
// Composites the still case did not need (navTrace): the raster was the last
// one and the stage still held exactly its composite.
u32 composeCacheHits = 0;
// The POWER-tap look (navObjectLook.h), on the closed case or on the piece held
// out of it in Details. The same motion, springs and hold as the folder's.
NavObject::Look look;
// The carry's beats (navObjectCarry.h): the closed case is the thing in the
// owner's hand while its entry is carried, and answers the lift, each step and
// the set-down. Added to the closed pose beside the look; never to the tray.
NavObject::CarryBeat carryBeat;
// The case stays on show from the lift until the preview has answered for its
// game again. The key that lifts releases the preview (fileBrowse.cpp,
// releasePresentation), which forgets that this game has no preview, and with
// previews on the case is only allowed where the preview has said so
// (gamePreviewCaseFallback) - so the case was dropped on the lift's first tick
// and the carry showed its last picture, frozen (rig, 2026-09-24). Kept while
// this carry's case is the one on show; let go when the case leaves, Details
// opens, a preview takes the screen or the preview has answered again.
bool carryKept = false;
// While the row runs a game with a clip has its case too: the clip cannot come before the next step, and the stage stood bare for as
// long as the key was held. In plain paper, and nothing is read for it; where the row stops the clip comes in over it.
#if CASE_COVERS
bool rowCase = false, rowLate = false; int quickSteps = 0;   // rowLate: a clip had the screen still when it was to come
#else
constexpr bool rowCase = false;
#endif
bool across = false;   // up/down between two rows with the same game selected: its box stands, and never holds up a press or the row's own work
// Carried, the case comes round to its front and is held there
// (GameCaseAutoMotion::ComeRound: on round the way it spins, never back).
GameCaseAutoMotion::ComeRound comeRound;
// The cover art's front and back faces, ready spread into the raster's colour
// lanes (gameCaseRaster.h, lanesFor): the raster reads them instead of
// spreading every texel it samples, the same pixels in about two thirds of the
// time. Built when the art changes, before anything draws it; allocated on
// first use, and without it the art is read as before.
std::unique_ptr<u32[]> caseLanes;
u32 caseLanesRevision = 0;
bool caseLanesBuilt = false, caseLanesUnavailable = false;
void artChanged() {
    ++artRevision; trayCache.invalidate();
    GameCaseRaster::registerLanes(nullptr, nullptr, 0);   // stale until ensureCaseLanes() builds it again
    GameCaseRaster::narrowRegistry() = {};
    caseLanesBuilt = false;
}
// The heap the console has free: the allocator's own free blocks and what is
// left above its top (navTrace's resource line reads it the same way).
u32 heapFreeBytes() {
#ifdef ARM9
    const auto info = mallinfo();
    const auto top = reinterpret_cast<uintptr_t>(sbrk(0));
    const auto end = reinterpret_cast<uintptr_t>(fake_heap_end);
    return u32(info.fordblks) + (end > top ? u32(end - top) : 0);
#else
    return ~0u;   // a host harness: no console heap to spare
#endif
}
#if CASE_PAPER
bool casePlain();   // below: its sleeve is not the final one
bool caseSmall();
#endif
void ensureCaseLanes() {
#if CASE_PAPER
    if (casePlain() || (CASE_ROW && vblankCount - selectedVb < 9)) return;   // (it takes as long as the picture: not while the row runs)
#endif
    if (caseLanesBuilt && caseLanesRevision == artRevision) return;
    if (!caseLanes && !caseLanesUnavailable) {
        // Only out of plenty: 128 KB is taken for good, and the preview, the
        // cover reader and the catalogue's loans all come out of the same
        // heap later. Short of it, the art is read as before, a little slower.
        constexpr u32 Bytes = FacePixels * 2 * sizeof(u32); const u32 Leave = plentyLeft();
        if (heapFreeBytes() >= Bytes + Leave) caseLanes.reset(new (std::nothrow) u32[FacePixels * 2]);
        if (!caseLanes) {
            caseLanesUnavailable = true;
            char note[96]; snprintf(note, sizeof(note), "case: art lanes off (heap free %lu); drawing the art as before", (unsigned long)heapFreeBytes());
            navLogNote(note);
        }
    }
#if GAME_CASE_NARROW && !CASE_BODY
    // The covers' narrowed copies (narrowFor), for the case seen at an angle: 64 KB, on the same terms.
    static std::unique_ptr<u16[]> narrowed; static bool narrowedUnavailable = false;
    if (!narrowed && !narrowedUnavailable) {
        constexpr size_t Bytes = FacePixels * 2 * sizeof(u16);
        if (heapFreeBytes() >= Bytes + 256 * 1024) narrowed.reset(new (std::nothrow) u16[FacePixels * 2]);
        narrowedUnavailable = !narrowed;
    }
    static u32 narrowedRevision = 0; auto &n = GameCaseRaster::narrowRegistry();
    if (narrowed && (!n.copy[0] || narrowedRevision != artRevision)) for (int i = 0; i < 2; ++i) {
        narrowedRevision = artRevision;
        GameCaseRaster::buildNarrow(current.pixels + i * FacePixels, narrowed.get() + i * FacePixels);
        n.pixels[i] = current.pixels + i * FacePixels; n.copy[i] = narrowed.get() + i * FacePixels;
    }
#endif
    if (!caseLanes) return;
    for (int i = 0; i < FacePixels * 2; ++i) caseLanes[i] = GameCaseRaster::textureLanes(current.pixels[i]);
    caseLanesRevision = artRevision; caseLanesBuilt = true;
    GameCaseRaster::registerLanes(current.pixels, caseLanes.get(), FacePixels * 2);
}
bool sameExteriorPose(const Pose &p) {
    const Pose &q = cachedExteriorPose;
    return p.sinYaw==q.sinYaw && p.cosYaw==q.cosYaw && p.sinTilt==q.sinTilt
        && p.cosTilt==q.cosTilt && p.scale==q.scale && p.lift==q.lift && p.presence==q.presence;
}

#if CASE_OLD_GONE
struct NoLaunch : GameCartridgeLaunch::Motion { static constexpr bool active() { return false; } } cartridgeLaunch;
#else
GameCartridgeLaunch::Motion cartridgeLaunch;
#endif
unsigned contentsFlags = 0, manualPages = 0;
FILE *contentsFile = nullptr;
size_t contentsRead = 0;
char contentsId[NavGameIdentity::KeySize] = {};
bool fallbackLoading=false, fallbackAttempted=false, fallbackReady=false;
size_t fallbackRead=0;
// The piece in hand: what the player has turned and zoomed, and how the tray
// settles as it lands or leaves (gameCaseItem.h).
GameCaseItem::Held held;
GameCaseItem::Settle settle;
int closedYaw = 0;
struct ItemTrig {
    int sin(int a) const { return sinLerp(a); }
    int cos(int a) const { return cosLerp(a); }
} itemTrig;
#if CASE_OLD_GONE
constexpr bool quickLaunch=false;
bool labelAlone=false;                        // the card's label is all that is read of the contents
#else
bool quickLaunch=false, &labelAlone=quickLaunch;
#endif
GameCaseQuickLaunch::Motion quickMotion;
struct QuickSource {
    int scale,velocity,yaw,zoom;
    u32 motionAge;
    bool automatic,wanted;
} quickSource;


bool insideDrawn = false;   // the card's label is drawn, where no file has one (gameCaseDrawn.h). A manual never is: without one its place in the lid is empty
FILE *bookletFile = nullptr;   // but the program may bring its own (ownBox.h): its covers come before the label
bool bookletApart = false;   // contentsFile is a booklet's own file (contentsStep): its two covers; the label comes after them, from caseinside
bool contentsComing() { return contentsFile || insideDrawn; }
void closeContents() { if(contentsFile) fclose(contentsFile); if(bookletFile) fclose(bookletFile); contentsFile=bookletFile=nullptr; bookletApart=fallbackLoading=false; if(insideDrawn) GameCaseDrawn::shutCase(GameCaseDrawn::Whose::Menu); insideDrawn=false; }
// The case on show is the selected row's.
// The selected game's name for its case. A case that came in under the name its game gave while the row moved (navGameGuessed) is
// told here what the card says once the row rests: only its name changes, it still is plain paper.
int guessedAt = -1;
const char *selectedKey() {
    const char *const key = navGameKey(CURPOS, Kept::Case);
    if (guessedAt >= 0 && !navGameGuessed()) { if (guessedAt == CURPOS && *key && current.id[0]) strcpy(current.id, key); guessedAt = -1; }
    return key;
}
bool selectedCase() { return current.id[0] && !strcmp(current.id, GameCaseDrawn::is(current.id) ? GameCaseDrawn::keyFor(CURPOS) : selectedKey()); }
#ifdef HOME_GUEST
#if CASE_BODY
void trayArtRelease();   // below, with the new inside
#endif
// The closed exterior uses current/next/frame, never the opened-case store.
// Keep that 227 KB loan only while Details or quick launch owns it. Closing
// the reader first and clearing every interior alias lets PNGs/previews reuse
// the same heap without carrying a stale loaded-contents identity on reopen.
void releaseClosedStore() {
    if (details || quickLaunch) return;
    closeContents();
#if CASE_OLD_TRAY_APART
    delete oldTray;
#endif
#if CASE_BODY
    trayArtRelease();
#endif
    delete store; store = nullptr; oldTray = nullptr;
    contents = plastic = nullptr;
    plasticDrawn = storeRefused = false;
    contentsId[0] = 0;
    contentsFlags = manualPages = 0;
    contentsRead = fallbackRead = 0;
    fallbackLoading = fallbackAttempted = fallbackReady = false;
}
#endif
bool unknownCard=false, askedDrawn=false;   // what lies in the last third is that card; its box was a drawn one when it was asked for
// Is it a drawn box, whose card is drawn too?
bool boxDrawn() {
    // A quick start may come with no case on show, and one in plain paper (flag 8) goes by its ID until its art is there: then it
    // goes by the box that is drawn for this one, or is about to be.
    // Started right after a step its art has not been looked for yet: a program nothing is kept for by ID (homebrew) has no card but its drawn one, except with a picture beside it.
    // Homebrew never has another: where that picture is its box's front (gameCaseMadeOfBeside), the box is a drawn one all the same.
    const bool early=labelAlone && (!boxArtLoaded || isHomebrew[CURPOS]) && !*navGameKey(CURPOS,Kept::Inside) && drawnWanted() && !navCoverBeside();
    return selectedCase() && current.flags<8?GameCaseDrawn::is(current.id):GameCaseDrawn::ready(CURPOS)||gameCaseDrawnAwaited()||early;
}
void openFallbackLabel() {
    if((contentsFlags&2)||fallbackAttempted)return;
    fallbackAttempted=true;fallbackRead=0;
    // A drawn box has a drawn card. A real box without a scan of its cartridge has the unknown card (homeEnding.cpp, unknownCard, the same).
    unknownCard=false;askedDrawn=boxDrawn();
    if(askedDrawn && GameCaseDrawn::openCase(CURPOS)) {
        insideDrawn=true;
        const auto &booklet=GameCaseDrawn::booklet(GameCaseDrawn::keyFor(CURPOS));
        if(booklet && !labelAlone && (bookletFile=fopen(booklet.program.c_str(),"rb"))) {contentsFlags=1;manualPages=booklet.pages;contentsRead=0;}
        return;
    }
    contentsFile=fopen("nitro:/graphics/fallback-card-label.bin","rb");
    fallbackLoading=unknownCard=contentsFile!=nullptr;
}
void contentsStep() {
    if ((!details && !labelAlone) || asset || !store) return;
    char selectedId[NavGameIdentity::KeySize]={};
    // Nothing is kept for it by ID (homebrew): it goes by its drawn box's name, so each has its own label; "-": it has neither, and gets the plain one.
    // A changed copy may have its own box and still the original's card and manual: each is asked for by itself.
    if(labelAlone) {const char *key=navGameKey(CURPOS,Kept::Inside);if(!*key)key=GameCaseDrawn::keyFor(CURPOS);strcpy(selectedId,*key?key:"-");}
    else if(GameCaseDrawn::is(current.id)) {const char *key=navGameKey(CURPOS,Kept::Inside);strcpy(selectedId,*key?key:current.id);}
    else strcpy(selectedId,strcmp(current.id,selectedKey())?current.id:navGameKey(CURPOS,Kept::Inside));
    if(!selectedId[0]) return;
    u8 h[32];
    const auto open=[](const char *key,const char *folder,const char *end) {
        char path[100]; NavGameIdentity::keptPath(path,sizeof(path),ms().secondaryDevice?"fat":"sd",folder,key,end);
        return fopen(path,"rb");
    };
    const auto head=[&](FILE *f) {
        return fread(h,1,32,f)==32 && !memcmp(h,"TWBI",4) && h[4]==1 && h[5]<=3 && !memcmp(h+8,NavGameIdentity::keptId(selectedId),4)
            && h[12]==128 && h[13]==128 && (h[14]|unsigned(h[15])<<8)<=ManualPack::MostPages;
    };
    if (strcmp(contentsId,selectedId)) {
        ++contentsRevision;trayCache.invalidate();
        closeContents(); strcpy(contentsId,selectedId); contentsFlags=manualPages=0; contentsRead=0;
        fallbackAttempted=fallbackReady=false;
        contentsFile=open(selectedId,"caseinside",".bin"); cardVb=vblankCount;
        if(contentsFile && !head(contentsFile)) closeContents();
        if(contentsFile) {contentsFlags=h[5];manualPages=h[14]|unsigned(h[15])<<8;}
        // Its booklet, if it lies apart: in booklets/ID, with its packed pages (gameCover.cpp, manualPage). A menu from before those pages looks only in
        // caseinside and manuals and finds this game's place empty, not pages it cannot read. The card's label stays in caseinside.
        // Of a game in English the English one first, wherever it lies.
        const char *const bare=NavGameIdentity::keptId(selectedId);
        for(const char *key=selectedId;!labelAlone && !bookletApart;key=bare) {
            FILE *own=key!=selectedId && (contentsFlags&1)?nullptr:open(key,"booklets","/case.bin");
            if(!own && key!=selectedId && !(contentsFlags&1)) own=open(key,"caseinside",".bin");      // in English there is only the label: the booklet as it was made, in the older place, too
            if(own && head(own) && (h[5]&1)) {closeContents();contentsFile=own;bookletApart=true;contentsFlags=(contentsFlags&2)|1;manualPages=h[14]|unsigned(h[15])<<8;}
            else if(own) fclose(own);
            if(key==bare) break;
        }
        if(!contentsFile) {openFallbackLabel();return;}
        if(labelAlone) {
            // A quick launch needs only the authentic label, not two manual
            // faces. Keep the same bounded arena used by Details.
            if(fseek(contentsFile,32+2*FacePixels*sizeof(u16),SEEK_SET)) {closeContents();contentsFlags=0;openFallbackLabel();return;}
            contentsRead=2*FacePixels*sizeof(u16);contentsFlags&=2;
        }
        return;
    }
    if(insideDrawn) {
        ++contentsRevision;trayCache.invalidate();
        if(bookletFile) {
            const size_t covers=2*FacePixels*sizeof(u16), bytes=std::min(size_t(8192),covers-contentsRead); cardVb=vblankCount;
            const bool read=GameCaseDrawn::booklet(GameCaseDrawn::keyFor(CURPOS)).cover(bookletFile,contentsRead,reinterpret_cast<u8*>(contents)+contentsRead,bytes);
            if(read) contentsRead+=bytes; else contentsFlags=manualPages=contentsRead=0;      // it breaks off: its place stays empty
            if(!read || contentsRead==covers) {fclose(bookletFile);bookletFile=nullptr;}
            return;
        }
        if(GameCaseDrawn::inside(contents+2*FacePixels,16,GameCaseDrawn::Whose::Menu)) {insideDrawn=false;fallbackReady=true;if(contentsFlags&1)contentsRead=ContentsBytes;}
        return;
    }
    if (!contentsFile) return;
    cardVb=vblankCount;
    if(fallbackLoading) {
        // Reuse the label's existing 32KB arena; the built-in art adds no heap
        // allocation and never sets the authentic-art availability flag.
        const size_t bytes=std::min(size_t(8192),FacePixels*sizeof(u16)-fallbackRead);
        ++contentsRevision;trayCache.invalidate();
        if(fread(reinterpret_cast<u8*>(contents+2*FacePixels)+fallbackRead,1,bytes,contentsFile)!=bytes){closeContents();return;}
        fallbackRead+=bytes;
        if(fallbackRead==FacePixels*sizeof(u16)){closeContents();fallbackReady=true;}
        return;
    }
    const size_t covers=2*FacePixels*sizeof(u16), bytes=std::min(size_t(8192),(bookletApart?covers:ContentsBytes)-contentsRead);
    ++contentsRevision;trayCache.invalidate();
    const bool read=fread(reinterpret_cast<u8*>(contents)+contentsRead,1,bytes,contentsFile)==bytes;
    if(bookletApart) {
        if(read) contentsRead+=bytes; else {contentsFlags&=2;manualPages=0;contentsRead=covers;}      // it breaks off: its place stays empty
        if(contentsRead<covers) return;
        closeContents();
        if((contentsFlags&2) && (contentsFile=open(selectedId,"caseinside",".bin")) && !fseek(contentsFile,32+covers,SEEK_SET)) return;
        closeContents();contentsFlags&=1;contentsRead=ContentsBytes;openFallbackLabel();return;
    }
    if(!read) {
        contentsFlags=manualPages=0;closeContents();openFallbackLabel();return;
    }
    contentsRead+=bytes;
    if(contentsRead==ContentsBytes) {closeContents();openFallbackLabel();}
}

// The case's ground shadow, and the piece in hand's, through the one model
// every 3D object on this screen shares (stageGround.h). Set NAV_STAGE_GROUND
// to 0 and GameCaseRaster::shadow() is back exactly as it shipped - its floor
// carried by the case's scale, its two-pass blur - for a comparison on
// hardware in one line.
#ifndef NAV_STAGE_GROUND
#define NAV_STAGE_GROUND 1
#endif
// The zoom that brings the case (and the piece in hand) toward the viewer. Its
// shadow comes toward the viewer along the floor with it; nothing else moves
// the floor line (StageGround::floorRow()).
int caseZoomNow() { return quickLaunch ? 4096 : caseOrigin.captured ? caseOrigin.zoom : zoom; }
u32 groundUs = 0, groundPx = 0;   // navTrace: the ground shadow's share of a case paint
StageGround::Rect caseGround(GameCaseInteriorRaster::Scene &scene, int restScale, int restLift) {
    const u32 t0 = navTrace() ? navTicks() : 0;
    int corners[16][3]; scene.caseCorners(corners);
    const auto r = scene.groundShadow(frame, alpha, corners, 16,
        StageGround::floorRow({GameCaseInteriorRaster::CaseFloorQ8}, caseZoomNow(), GameCaseInteriorRaster::CaseCamera), restScale, restLift);
    if (navTrace()) { groundUs += navTicksToUs(navTicks() - t0); groundPx += r.empty() ? 0 : (r.x1 - r.x0) * (r.y1 - r.y0); }
    return r;
}
// The arena drawExterior's last picture can have written - its ground shadow
// and its faces - while nothing else has written the arena since: alpha is
// zero everywhere outside it, so the next exterior clears only that instead of
// all 29 KB (lane/renderer-speed). Every other writer of the arena drops it
// (exteriorAlphaHeld = false), and the next clear is a whole one.
StageGround::Rect exteriorAlpha;
bool exteriorAlphaHeld = false;
// The closed case drawn straight onto the stage (stageBands.h): the arena does not hold it then. `Now`: in this tick,
// and not sent yet. What the stage was opened with, the rectangle written, and each row's solid columns.
bool caseStraight = false, caseStraightNow = false;
ThemeTextures::CaseStage caseStage;
int caseWrote[4];
s16 caseSolidLeft[Height], caseSolidRight[Height];
// What the shadow behind it was made of, for the next picture (stageUnder.h): kept in the arena, which is free then.
static_assert(sizeof(frame) >= StageUnder::Kept::Room);
StageUnder::Kept caseUnder;
void exteriorAlphaAdd(const StageGround::Rect &r) {
    if (r.empty()) return;
    exteriorAlpha.x0 = std::min(exteriorAlpha.x0, r.x0); exteriorAlpha.y0 = std::min(exteriorAlpha.y0, r.y0);
    exteriorAlpha.x1 = std::max(exteriorAlpha.x1, r.x1); exteriorAlpha.y1 = std::max(exteriorAlpha.y1, r.y1);
}

// What of the arena this frame can differ from the frame before, for the
// composite (stageCompose.h): everything, unless the open tray came back from
// its cache - then only what the cache put back and what was drawn over it.
StageCompose::Damage arenaChangedNow;
#if CASE_BODY
// ---- the new case (caseStage.h). The moulded inside is read once a session, a piece a tick; pressed open before that, at once.
struct TrayArt { CaseInside::Art art; u16 plainLid[FacePixels]; u16 card[32 * 32]; CaseBody::OpenKept kept; u16 under[CaseStage::Screen * Height]; };   // under: the stage with the open case on it and without the piece in hand
#ifdef HOME_GUEST
static_assert(sizeof(TrayArt) <= HomeRoom::Bytes && alignof(TrayArt) <= 32);
// In the room it shares with the clips (homeRoom.h). A clip that cannot let go (a start from the row over it): beside it, as in the menu.
TrayArt *trayArtMake() { void *const room = HomeRoom::take(HomeRoom::Case); return room ? new (room) TrayArt : new (std::nothrow) TrayArt; }
void trayArtFree(TrayArt *t) { if (t && t == HomeRoom::room) { t->~TrayArt(); HomeRoom::give(HomeRoom::Case); } else delete t; }
#else
TrayArt *trayArtMake() { return new (std::nothrow) TrayArt; }
void trayArtFree(TrayArt *t) { delete t; }
#endif
TrayArt *trayArt = nullptr; bool trayArtRefused = false; FILE *trayArtFile = nullptr; size_t trayArtRead = 0;
constexpr size_t TrayArtBytes = sizeof(CaseInside::Art) + FacePixels * sizeof(u16);
static_assert(offsetof(TrayArt, plainLid) == sizeof(CaseInside::Art), "graphics/casetray.bin is read straight into both");
bool trayArtReady() { return trayArt && trayArtRead == TrayArtBytes; }
void caseLineColour();
#ifndef HOME_GUEST
static_assert(sizeof(TrayArt) + sizeof(DetailsStore) < 600 * 1024);
u32 plentyLeft() { return 768 * 1024 - (trayArt ? sizeof(TrayArt) : 0) - (store ? sizeof(DetailsStore) : 0); }
#endif
#ifdef HOME_GUEST
// On the row the closed case shows one strip of all that, its opening side: 4 KB, read once a session and kept. The rest
// (236 KB) is there only while Details or a start has it; on the row that room belongs to the clips.
u16 *trayEdge = nullptr; bool trayEdgeRefused = false;
void trayEdgeKeep(const u16 *from, FILE *file) {
    if (trayEdge || trayEdgeRefused) return;
    u16 *const strip = new (std::nothrow) u16[CaseInside::Strip]; bool whole = false;
    if (strip && from) { memcpy(strip, from, CaseInside::Strip * sizeof(u16)); whole = true; }
    else if (strip && file) whole = !fseek(file, offsetof(CaseInside::Art, edge), SEEK_SET) && fread(strip, sizeof(u16), CaseInside::Strip, file) == size_t(CaseInside::Strip);
    if (!whole) { delete[] strip; trayEdgeRefused = true; return; }   // as without the file: the side stays plain
    trayEdge = strip; CaseBody::edgeArt = strip; exteriorRasterValid = false;
}
#endif
void trayArtStep(size_t most) {
#ifdef HOME_GUEST
    if (!details && !interior.active()) {
        if (!trayEdge && !trayEdgeRefused) { FILE *f = fopen("nitro:/graphics/casetray.bin", "rb"); trayEdgeKeep(nullptr, f); if (f) fclose(f); }
        return;
    }
#endif
    if (trayArtRefused || trayArtReady()) return;
    if (!trayArt) {
#ifdef HOME_GUEST
        if (!gamePreviewGiveRoom() && most < TrayArtBytes) return;   // the clip is still on its way out: the next tick asks again
#endif
        trayArt = trayArtMake();
        if (!trayArt) { sweepStops(); trayArt = trayArtMake(); }   // (as in ensureStore)
    }
    if (!trayArtFile) {
        if (trayArt) trayArtFile = fopen("nitro:/graphics/casetray.bin", "rb");
        if (!trayArtFile) { trayArtRefused = true; trayArtFree(trayArt); trayArt = nullptr; navLogNote("case: no moulded inside (memory or file); the case opens as before"); return; }
        if (navTrace()) { char note[96]; snprintf(note, sizeof(note), "case: inside %u B made; heap free after it %lu B", unsigned(sizeof(TrayArt)), (unsigned long)heapFreeBytes()); navLogNote(note); }
    }
    const size_t bytes = std::min(most, TrayArtBytes - trayArtRead);
    if (fread(reinterpret_cast<u8 *>(trayArt) + trayArtRead, 1, bytes, trayArtFile) != bytes) { trayArtRefused = true; fclose(trayArtFile); trayArtFile = nullptr; navLogNote("case: the moulded inside could not be read; the case opens as before"); return; }
    trayArtRead += bytes; if (trayArtRead < TrayArtBytes) return;
    fclose(trayArtFile); trayArtFile = nullptr; CaseBody::inside.base = trayArt->art.base; CaseBody::inside.spine = trayArt->art.spine; CaseBody::edgeArt = trayArt->art.edge; trayArt->kept.valid = false;
#ifdef HOME_GUEST
    trayEdgeKeep(trayArt->art.edge, nullptr);
#endif
    exteriorRasterValid = false;   // the closed case has its opening side now
    caseLineColour();
}
// Which contents the lid and the bed show, so that they are laid in once.
u32 trayManualOf = ~0u, trayCardOf = ~0u, trayManualNext = ~0u; int trayManualRows = 0;
// The manual into the lid, some rows at a time: before the lid moves, while Details stands (gameCaseTick), so that it need not wait for it.
void manualLaid(const u16 *manual, u32 of, int rows) {
    if (trayManualOf == of) return;
    if (trayManualNext != of || trayManualOf != ~0u) { trayManualNext = of; trayManualRows = 0; trayManualOf = ~0u; }
    const int to = std::min(CaseInside::ManualH, trayManualRows + rows);
    CaseInside::layManual(trayArt->art, manual, trayManualRows, to); trayManualRows = to;
    if (to == CaseInside::ManualH) { trayManualOf = of; trayManualNext = ~0u; }
}
// The line round the chosen piece and the shade on the other half (0: manual, 1: card).
CaseBody::Spring caseGlow[2], caseQuiet[2], caseRaise; bool caseTrayKept = false; int caseTrayWithout = -1;
bool caseEdge = false;   // the manual reaches past the arena's first column
bool caseUnderStands = false;   // the picture under a piece in hand was drawn when the case stood quite still
// A on a piece. The whole case used to be drawn anew without it first (91 ms, nothing moved for 6 refreshes, and then the piece was
// two thirds of the way). Now the case without it comes from the kept picture, made while the case rests; the first picture after the
// press closes the line and lets the card down into its bed (Motion::press), and the piece is in the second one.
struct { int piece = -1, shade[2] = {0, 0}; } caseBed;   // what TrayArt::under shows while no piece is out: the resting case without this piece
#ifdef HOME_GUEST
// Details closes: the block goes back with the store, and is read again at the next visit.
void trayArtRelease() {
    if (trayArtFile) fclose(trayArtFile);
    trayArtFree(trayArt); trayArt = nullptr; trayArtFile = nullptr; trayArtRead = 0; trayArtRefused = false;
    CaseBody::inside = {}; CaseBody::edgeArt = trayEdge; trayManualOf = trayCardOf = trayManualNext = ~0u; caseTrayWithout = -1; caseTrayKept = caseUnderStands = false; caseUnder.valid = false;
}
#endif
#if CASE_OLD_TRAY_APART
// The old tray is about to be drawn. No room: the new inside, which is then not what is drawn, makes it.
bool oldTrayMade() {
    if (oldTray) return true;
    oldTray = new (std::nothrow) OldTray;
    if (!oldTray && trayArt) { trayArtRelease(); trayArtRefused = true; oldTray = new (std::nothrow) OldTray; }
    if (navTrace()) { char note[96]; snprintf(note, sizeof(note), "case: old tray %u B %s; heap free after it %lu B", unsigned(sizeof(OldTray)), oldTray ? "made" : "refused", (unsigned long)heapFreeBytes()); navLogNote(note); }
    if (!oldTray) return false;
    plastic = oldTray->plastic; plasticDrawn = false; plasticFinish(); return true;
}
// The lid was opened before the new inside was there; now that is what is drawn. 124 KB, which a manual opened in the same visit needs for its page turn.
void oldTrayGive() { delete oldTray; oldTray = nullptr; plastic = nullptr; plasticDrawn = false; }
#endif
bool caseWide = false;   // the stage holds the open case, beyond the arena's columns
bool caseNothingNew = false, caseTrayDrew = false; int caseTrayWrote[4];   // the open case as it stands is what this picture shows; it was drawn under a piece in this picture, and where
// The line round the chosen piece has the colour of the chosen field on the page below (one rule for both, navSelectSheetView.cpp),
// lifted where it would sink into the plastic.
void caseLineColour() { u16 fill; const u16 line = navSheetChoice(fill); CaseBody::lineColour = CaseBody::lineOf(line & 31, line >> 5 & 31, line >> 10 & 31); }
void caseChoiceTick() {   // one display frame
    const bool open = interior.view == GameCaseInterior::View::Open && interior.hinge == 4096, rests = open && !interior.extraction && !interior.waits();
    if (interior.extraction) { for (auto &g : caseGlow) g = {g.x * .5f, 0}; caseRaise = {}; return; }   // the line closes round the piece and grows again when it is back; the shade waits as it is
    for (int i = 0; i < 2; ++i) { const float on = rests && interior.selected == i && interior.selectable(i) ? 1.f : 0.f; caseGlow[i].to(on, .09f, .50f); caseQuiet[i].to(on, .09f, .50f); }
    caseRaise.to(rests && interior.selected == 1 && interior.selectable(1) ? 1.8f : 0.f, .10f, .38f);
}
unsigned coverRunsNow();   // below: how far a late cover is over the plain paper
bool coverOnWay();         // or waits to run over it
#if CASE_BODY
// It will not be sent after all: the buffer is not what the screen shows, so the next picture lays the whole stage down.
void landingForget() { if (CASE_ROW && landing.on) { landing.on = false; caseUnder.valid = false; ThemeTextures::stageMoved(); } }
#endif
const u16 *flatPaper();   // below: its front is plain paper, and nothing on it yet
CaseBody::Art caseArt() { return {current.pixels, current.flags & 2 ? current.pixels + FacePixels : nullptr, current.flags & 4 ? current.pixels + FacePixels * 2 : nullptr, caseLanesBuilt ? caseLanes.get() : nullptr, artRevision * 16 + coverRunsNow(), flatPaper()}; }
CaseStage::To caseTo(int size, int rest, int lift, int presence) {
    presence = presence * std::min(shadeAge, ShadeWhole) / ShadeWhole;   // it gathers under a case that has just landed
    return {caseStage.first, caseStage.second, caseStage.back0, caseStage.back1, *caseStage.covered, caseUnder,
            StageShadow::law(StageShadow::heightOf(size, rest, lift, GameCaseRaster::RestLift), std::clamp(presence, 0, 4096), StageShadow::Behind), caseSolidLeft, caseSolidRight};
}
// The case's way to the stage and off its page again (ThemeTextures::bodyStageOpen, which has one for the console's colour tables).
bool pieceOwn = false;   // what stands in caseSolid is the piece in hand's
bool caseBatch = false;  // the bare stage and the case on it go out as one picture
#ifdef HOME_GUEST_HW
bool casePictured = false;   // this pass drew one more picture of it, and no layer has a part in it
#endif
// Somebody drew on the stage's edge (the status icon reaches its first row): that row is laid down and queued before the case is
// drawn, and with the labels waiting below it that is the whole stage. Nothing goes out until the case stands on it (caseBatchEnds).
void caseBatchBegins() { if (!ThemeTextures::_caseStageHeld && !ThemeTextures::bgSubDeferred()) { tex().deferBgSub(true); caseBatch = true; } }
bool caseStageTaken() {
    pieceOwn = false; caseBatchBegins();
    if (tex().bodyStageOpen(caseStage, scale == 4096)) return true;
#if CASE_OLD_GONE
    // Somebody else had the stage: the theme's picture first, and the case on it before any of it is sent.
    if (ThemeTextures::bgSubLocked() || ms().macroMode || tex().caseStageBusy(scale == 4096)) return false;
    if (!ThemeTextures::bgSubDeferred()) { tex().deferBgSub(true); caseBatch = true; }
    memset(alpha, 0, sizeof(alpha)); exteriorAlpha = StageGround::Rect{}; exteriorAlphaHeld = true;
    if (tex().drawGameCase(frame, alpha, 4096) && tex().bodyStageOpen(caseStage, scale == 4096, /*mine*/true)) { exteriorAlphaHeld = false; return true; }
#endif
    return false;
}
void caseBatchEnds() { if (caseBatch) { caseBatch = false; tex().deferBgSub(false); } }
void caseShow(int y0, int y1, int x0, int x1) {   // its own dots go through the table, not the wallpaper nor the shadow on it
    if (!tex().bodyStageTinted()) return;
    s16 own0[Height], own1[Height];
    for (int y = 0; y < Height; ++y) {
        int a = CaseStage::span0[y], b = CaseStage::span1[y];
        if (pieceOwn && caseSolidLeft[y] < caseSolidRight[y]) { a = std::min(a, CaseStage::Column + caseSolidLeft[y] - 1); b = std::max(b, CaseStage::Column + caseSolidRight[y] + 1); }
        own0[y] = s16(a); own1[y] = s16(b);
    }
    tex().bodyStageShow(y0, y1, x0, x1, own0, own1);
}
void caseWroteIs(const int (&w)[4]) { memcpy(caseWrote, w, sizeof caseWrote); caseStraight = caseStraightNow = true; }
#endif
#ifdef LAUNCH_CARD
LaunchCardHand handSeen{};   // where the last picture has the card in the hand; zoom 0: it has none (the case stayed shut)
#endif
#if CASE_BODY && (!defined(HOME_GUEST) || defined(COLD_TILES)) && defined(ARM9)   // (a host harness has no threads)
#define LID_AHEAD 1
// THE LID OPENS AND SHUTS FROM PICTURES THAT LIE READY (caseAhead.h). They are drawn while the case lies open and nothing on it moves, or stands shut in Details, below the
// menu's own thread, in a block that is taken only while plenty stays free, and is given back for everything that needs room.
// Without it, or with too few of them, the case is drawn as it always was.
// In Home the drawing ahead and the laying down are a loaded piece (coldPages.h, ColdPageLid; cold_pages_guest.ld names what lies there). LID_GATE: the ways into it. As long
// as there is a room (LidAhead::room) the piece is there: whoever wants its place calls gameCaseLidEnds() first.
#ifdef COLD_TILES
#define LID_GATE COLD_GATE
SELDOM bool lidHere() { if (coldPageIs(ColdPageLid)) return true; if (!navInputPending() && !gamePreviewBusy() && !gameSfxPriming() && !cardRunBusy()) coldLidStep(8 * 1024); return false; }
#else
#define LID_GATE
constexpr bool lidHere() { return true; }
#endif
struct LidAhead {
    // How much it takes, in what steps it asks, and what must stay free beside it: more, where it takes the last pictures of a way too (about 15 KB each).
    static constexpr size_t Most = 640 * 1024, Usual = 560 * 1024, Step = 36 * 1024; static constexpr size_t beside(size_t b) { return (b > Usual ? 512 : 128) * 1024; }
    struct Room { CaseAhead::Painter painter; CaseBody::SoftDot edges[CaseAhead::Painter::Edges]; alignas(8) u8 stack[8 * 1024]; };
    static constexpr size_t Fewest = sizeof(Room) + CaseAhead::Painter::Canvas + CaseAhead::Painter::Least + Step;
    Room *room = nullptr; Thread thread; bool goes = false, refused = false; int n = 0; u32 art = 0, inside = 0; const u16 *back = nullptr;
    // The log keeps only its last lines: each says all that happened lately. s, o: the way shut, open; +: KB taken (free beside it); else why it went, at which refresh, shown/drawn.
#ifdef HOME_GUEST                                              // Home keeps no such log
    void tell(const char *, ...) {} void asks(char, u32) {}
#else
    char story[90] = {}; u32 toldWhy = 0;
    void tell(const char *f, ...) { char one[28]; va_list a; va_start(a, f); vsnprintf(one, sizeof one, f, a); va_end(a); const size_t n1 = strlen(one) + 1, n0 = strlen(story); if (n0 + n1 >= sizeof story) memmove(story, story + n1 + 12, sizeof story - n1 - 12), story[sizeof story - n1 - 13] = 0; char *at = story + strlen(story); *at++ = ' '; strcpy(at, one); char note[120]; snprintf(note, sizeof note, "case: lid ahead%s", story); navLogNote(note); }
    void asks(char way, u32 no) { if (!navTrace()) return; no |= u32(way) << 24; if (no == toldWhy) return; toldWhy = no; tell("%c?%lx", way, (unsigned long)(no & 0xFFFFFF)); }   // what is missing before it may begin, a bit each
#endif
    static inline ThrListNode asleep{};
    // Asked and put to sleep in one piece: the menu may come in between with the very call that should wake it.
    static int run(void *p) { static_cast<Room *>(p)->painter.paint([](auto &&waits) { const ArmIrqState st = armIrqLockByPsr(); while (waits()) threadBlock(&asleep, 1); armIrqUnlockByPsr(st); }); return 0; }
    static void wake() { threadUnblockAllByValue(&asleep, 1); }
    // The trial must not be taken out: a compiler may hold that a block given back at once was always there.
    static size_t largest() { const size_t left = heapFreeBytes(); for (size_t b = Most; b >= Fewest; b -= Step) { if (b + beside(b) > left) continue; void *volatile p = malloc(b + 128 * 1024); if (p) { free(p); return b; } } return 0; }
    SELDOM void drop(int why = 0) {   // at once: a picture under way is given up within a few ms
        if (!room) return; if (navTrace()) { const auto &p = room->painter; tell("%c%d@%d:%d/%d", p.opens ? 'o' : 's', why, n, p.shown, p.drawn); } room->painter.stop = true; wake(); threadJoin(&thread); room->~Room(); free(room); room = nullptr; goes = false;
    }
    // `covered`: null for the way open. While the case is shut what is kept of the open one is free (TrayArt::under, kept), while it lies open the arena is.
    __attribute__((noinline)) void start(const CaseAhead::Way &way, const u16 *backdrop, const StageCompose::Covered *covered, const CaseBody::Art &with) {
        if (tex().bodyStageTinted()) refused = true;   // (caseShow colours the body's own dots by where the menu drew it last)
        if (room || refused) return; const size_t bytes = largest(); void *const at = bytes ? malloc(bytes) : nullptr;
        if (navTrace()) tell("%c+%lu(%lu)", covered ? 's' : 'o', (unsigned long)(bytes >> 10), (unsigned long)(heapFreeBytes() >> 10));
        if (!at) { refused = true; return; }
        room = new (at) Room; auto &p = room->painter; u8 *const rest = reinterpret_cast<u8 *>(at) + sizeof(Room); const size_t own = covered ? CaseAhead::Painter::Canvas : 0; p.ring.begin(rest + own, u32(bytes - sizeof(Room) - own));
        p.edges = room->edges; p.canvas = covered ? reinterpret_cast<u16 *>(rest) : trayArt->under; p.strength = reinterpret_cast<uint32_t *>(covered ? frame : trayArt->kept.px[0]); if (!covered) trayArt->kept.valid = false;
        static_assert(CaseAhead::Painter::Strength <= sizeof frame && CaseAhead::Painter::Strength <= sizeof(TrayArt::kept.px) && sizeof(Room) % 4 == 0 && CaseAhead::Painter::Canvas == sizeof(TrayArt::under)); p.art = with; p.inside = CaseBody::inside; p.begin(way, backdrop, covered);
        art = artRevision; inside = contentsRevision; back = backdrop; goes = false; n = 0;
        threadPrepare(&thread, run, room, room->stack + sizeof(room->stack), MAIN_THREAD_PRIO + 8); threadAttachLocalStorage(&thread, nullptr); threadStart(&thread);
    }
    // The shut case sways so slowly that a picture of it every third refresh shows no step (under half a dot each); that leaves the
    // painter a third of the time, or it would get none. Not while the case goes round, nor under a hand.
    u32 swayed = 0;
    bool swaySlow() const { return opens() && !goes && !room->painter.full && !room->painter.done && !interior.active() && automatic && fabsf(body.turn.v) < .3f && look.idle() && !carryBeat.held && vblankCount - swayed < 3; }
    static bool same(const CaseBody::Pose &a, const CaseBody::Pose &b) { return fabsf(a.yaw - b.yaw) < .004f && fabsf(a.tilt - b.tilt) < .004f && fabsf(a.roll - b.roll) < .004f && fabsf(a.y - b.y) < .2f && fabsf(a.z - b.z) < 2; }
    bool opens() const { return room && room->painter.opens; }
    // Before a refresh of the case: does the lid go from here, and do the pictures fit? `taken`: with this refresh it opens, from the hand that just took hold of it.
    // In Details the shut case stands still until its way open lies ready, and sways from then on: drawing the sway takes nearly all the time
    // there is, and what is in the case is read a piece a pass, so it is there sooner as well. For a second and a half at most from where it has
    // arrived; what is missing then is drawn between the pictures of the sway.
    static constexpr int Stands = 90; int stood = 0;
    bool still() { if (!details || interior.active() || !automatic || refused || quickLaunch) { stood = 0; return false; } if (scale == 4096 && climbs >= Climb && ++stood > Stands) return false; return !(opens() && (room->painter.full || room->painter.done)); }
    void before(bool taken) {
        if (!room) return; const auto &p = room->painter; const auto view = interior.view;
        if (art != artRevision || inside != contentsRevision || interior.extraction || view == GameCaseInterior::View::Item) { drop(9); return; }
        if (goes) { if (view != (p.opens ? GameCaseInterior::View::Open : GameCaseInterior::View::Closed) || interior.cut) drop(10); return; }   // turned back on the way, or a key hurries it
        if (p.opens) { if (view == GameCaseInterior::View::Closed) return; if (!interior.hinge && !interior.lid.open && !taken) return; if (!taken || gameCaseContentsLoading() || p.drawn <= CaseMove::Body::Soon) { drop(11); return; } }
        else { if (view == GameCaseInterior::View::Open) return; if (interior.hinge != 4096 || !p.drawn || !same(body.pose({}), p.way0.body.pose({}))) { drop(12); return; } }
        goes = true; n = 0;
    }
    void after() { if (goes) { ++n; if (p_done()) drop(90); } }
    bool p_done() const { return opens() ? interior.quiet >= 1 : !interior.active(); }
    int from() const { return opens() ? body.held.of : 0; }
    // This refresh has its picture in the ring, or the one that stands is still right: nothing is drawn.
    bool lays() { if (!goes || n <= from()) return false; if (room->painter.behind(n)) { drop(13); return false; } return true; }
} lidAhead;
SELDOM bool wayOpenWanted() { return details && !quickLaunch && !lidAhead.room && !lidAhead.refused && scale == 4096 && climbs >= Climb && automatic && !interior.active() && !cartridgeLaunch.active() && trayArtReady() && !gameCaseContentsLoading() && !asset && !coverOnWay(); }
// The painter draws in the same places: while the menu draws, what is half done there is put away.
LID_GATE bool lidAway() { return lidAhead.room->painter.aside.away(); }
LID_GATE void lidBack() { lidAhead.room->painter.aside.back(); }
struct LidAheadAside { bool half; explicit LidAheadAside(bool draws) : half(draws && lidAhead.room && lidAhead.room->painter.aside.half && lidAway()) {} ~LidAheadAside() { if (half) lidBack(); } };
LID_GATE bool lidChanges(const CaseBody::OpenKept &kept, const CaseBody::OpenPose &o) { return kept.changes(o); }
LID_GATE void lidStands() { if (lidHere()) body.stand(); }
// This refresh's picture out of the ring onto the stage; `w`: what it wrote.
LID_GATE bool lidShows(int (&w)[4]) { auto &p = lidAhead.room->painter; if (!p.show(lidAhead.n, lidAhead.from(), *caseStage.covered, caseStage.first - CaseStage::Column, w)) return false; p.leaves(*caseStage.covered); return true; }
// The way shut from where the open case rests; the way open from where the shut one stands.
LID_GATE void lidShutAhead() { if (!lidHere()) return; CaseAhead::Way way; way.in = interior; way.in.back(); way.body = body; way.automatic = automatic; way.faces = current.flags & 2; lidAhead.start(way, caseStage.back0 - CaseStage::Column, caseStage.covered, caseArt()); }
LID_GATE void lidOpenAhead() { if (!lidHere()) return; CaseAhead::Way way; way.in = interior; way.in.take(); way.in.quiet = 0; way.automatic = true; way.faces = current.flags & 2; lidAhead.start(way, caseStage.back0 - CaseStage::Column, nullptr, caseArt()); }
#endif
#if CASE_BODY
// What lies in the new inside: the manual under its clips, the card in its bed, without piece `out`. False: it was not so before.
struct Laid { const u16 *manual, *cart; bool original; };
Laid contentsNow() { const bool ready=contentsRead==ContentsBytes && !contentsComing(), original=ready&&(contentsFlags&2); return {ready&&(contentsFlags&1)?contents:nullptr,original||fallbackReady?contents+2*FacePixels:nullptr,original}; }
bool insideLaid(const Laid &c, int out) {
    auto &a=*trayArt; const u32 manualIs=c.manual?contentsRevision:~0u-1, cardIs=c.cart?contentsRevision*2+(c.original?1:0):~0u-1; const bool laid=manualIs==trayManualOf && cardIs==trayCardOf;
    if(c.manual) manualLaid(c.manual,manualIs,CaseInside::ManualH);
    if(c.cart && cardIs!=trayCardOf) CaseInside::smallCard(a.card,c.cart);
    trayManualOf=manualIs; trayCardOf=cardIs;
    CaseBody::inside.lidman=c.manual && out!=0?a.art.lid:a.plainLid; CaseBody::inside.card=c.cart && out!=1?a.card:nullptr; return laid;
}
#endif
void drawExterior(const Pose &pose);
void drawInterior(const Pose &base) {
    using namespace GameCaseInteriorRaster;
#ifdef LAUNCH_CARD
    handSeen.zoom=0;
#endif
    exteriorAlphaHeld = false;   // the tray, its cache and the piece in hand write the arena
    ensureCaseLanes();
    plasticFinish();
    const int h=interior.hinge, e=interior.extraction;
    arenaChangedNow.everything();
    // Drawn over the tray this frame: the cache puts it back next frame, the
    // composite rewrites it this frame (GameCaseTrayCache::Cache::damage).
    auto drawnOver=[&](const StageGround::Rect &r){ trayCache.drawnOver(r); arenaChangedNow.add(StageCompose::clipped(r)); };
    auto drawnOverAll=[&](){ trayCache.drawnOverAll(); arenaChangedNow.everything(); };
    // Leave a slight V in the hinge and look across the raised tray rather
    // than flattening all of its depth into a front-on diagram.
    const int alignYaw=quickLaunch?closedYaw*(4096-h)/4096+512*h/4096:caseOrigin.yawAt(h);
    const int caseTilt=quickLaunch?-300+1938*GameCaseInterior::Origin::tiltEase(h)/4096:caseOrigin.tiltAt(h);
    auto tray=GameCaseItem::openCase(itemTrig,base,h,alignYaw,caseTilt,
        !quickLaunch && caseOrigin.captured?caseOrigin.lift:base.lift);
    const Pose p=tray.pose;
    const bool ready=contentsRead==ContentsBytes && !contentsComing();
    const u16 *manual=ready&&(contentsFlags&1)?contents:nullptr;
    const bool originalCard=ready&&(contentsFlags&2);
    const u16 *cart=originalCard||fallbackReady?contents+2*FacePixels:nullptr;
    // The ARM9's small DTCM stack also contains the live Details call chain.
    // Reuse one main-thread arena for closed case, tray and extracted object.
    auto &scene=renderScene;
    scene.count=0;scene.overflowed=false;scene.offsetY=0;scene.pose=p;
    GameCaseItem::openTray(scene,itemTrig,h);
    const int which=interior.selected;
    if(h!=4096)trayCache.invalidate();
    const bool trayShown=(!quickLaunch || quickMotion.withCase) && (!cartridgeLaunch.active() || cartridgeLaunch.casePresence()>0);
    const u16 *overTray=nullptr; int overStride=Width; caseStraight=caseStraightNow=false;
#if CASE_BODY
    CaseBody::OpenPose lying; lying.a=-1;   // the open case under the piece in hand, when it is the new one
    // The new open case: drawn while the lid moves, once when it lies open, and after that only what a choice changes.
    if (trayShown && trayArtReady() && !quickLaunch && !cartridgeLaunch.active() && caseStageTaken() && !caseStage.colours) {   // (at any size: it may shrink away open)
#if CASE_OLD_TRAY_APART
        if (oldTray) oldTrayGive();
#endif
        auto &a=*trayArt; const int out=e?which:-1;
        const bool laid=insideLaid({manual,cart,originalCard},out);
        auto o=body.opened(bodyPose,h==4096?180.f:interior.lid.a,fabsf(interior.lid.w)>3 && h && h<4096,automatic,interior.quiet); const bool stands=h==4096 && interior.quiet>=1;
        if(!caseStage.again) {
            a.kept.valid=caseTrayKept=false; caseUnder.valid=false;
#if LID_AHEAD
            lidAhead.drop(1);   // another backdrop
#endif
        }
        caseUnder.strength=reinterpret_cast<uint32_t *>(frame); exteriorAlphaHeld=false; trayCache.arenaChanged();
        u16 *const screen=caseStage.first-CaseStage::Column-CaseStage::Row*CaseStage::Screen;
        for(int i=0;i<2;++i) { o.glow[i]=std::clamp(caseGlow[i].x,0.f,1.f); o.quiet[i]=std::clamp(caseQuiet[i].x,0.f,1.f); }
        o.raise[1]=std::max(0.f,caseRaise.x);
        if(!laid || !stands) a.kept.valid=caseTrayKept=false;
        int wrote[4]={GameCaseRaster::Height,-1,GameCaseRaster::Width,0}; bool drew=false;
        const auto sent=[&](int y0,int y1,int x0,int x1) { wrote[0]=std::min(wrote[0],y0); wrote[1]=std::max(wrote[1],y1); wrote[2]=std::min(wrote[2],x0); wrote[3]=std::max(wrote[3],x1); };
        const auto half=[&](int k) { sent(a.kept.y0[k]-CaseStage::Row,a.kept.y1[k]-1-CaseStage::Row,a.kept.left[k]-CaseStage::Column,a.kept.right[k]-CaseStage::Column); };
        const auto bed=[&](int piece) {   // the resting case without that piece, into `under`
            if(caseBed.piece==piece && caseBed.shade[0]==a.kept.shade(o,0) && caseBed.shade[1]==a.kept.shade(o,1)) return;
#if LID_AHEAD
            const LidAheadAside aside(true);
#endif
            a.kept.without(a.under-CaseStage::Row*CaseStage::Screen,screen,o,piece,a.plainLid); caseBed={piece,{a.kept.shade(o,0),a.kept.shade(o,1)}};
        };
        const auto drawn=[&](const CaseBody::OpenPose &as,CaseBody::OpenPlates *plates) {
#if LID_AHEAD
            if(!lidAhead.goes || lidAhead.n>lidAhead.from()) lidAhead.drop(2);   // what was drawn ahead is of another case, or does not come
            const LidAheadAside aside(true);   // (the first refreshes of the way open)
#endif
            auto to=caseTo(int(as.p.scale*4096),4096,int(-as.p.y*256),4096); CaseStage::open(to,as,caseArt(),plates); CaseStage::widen(to); sent(to.wrote[0],to.wrote[1],to.wrote[2],to.wrote[3]); drew=caseWide=true;
        };
        const bool rested=out>=0 && caseTrayWithout<0 && a.kept.valid, answer=rested && e<=100;
        if(answer) { auto down=o; if(!out) down.quiet[1]=.8f; CaseBody::inside.card=cart?a.card:nullptr; if(a.kept.half(screen,down,1-out)) half(1-out); }   // it still lies in its bed; the booklet goes into the shade as the card does when it is let down
        else if(rested) {
            bed(out);
            for(int k=0;k<2;++k) if(k==1-out || a.kept.dark[k]!=caseBed.shade[k] || a.kept.line[k] || (!k && a.kept.lift)) { half(k); for(int y=a.kept.y0[k];y<a.kept.y1[k];++y) memcpy(screen+y*CaseStage::Screen+a.kept.left[k],a.under+(y-CaseStage::Row)*CaseStage::Screen+a.kept.left[k],size_t(a.kept.right[k]-a.kept.left[k])*2); }
            drew=true; caseUnder.valid=false; caseUnderStands=true;
        } else if(out>=0) {
            // A piece is out: the case without it, drawn once, is the picture behind it. The other half keeps its shade.
            if(out!=caseTrayWithout || !laid || !caseStage.again || !caseUnderStands) {   // (until it stands still, with every picture)
                auto bare=o; bare.glow[0]=bare.glow[1]=bare.raise[1]=0; drawn(bare,nullptr);
                memcpy(a.under,caseStage.first-CaseStage::Column,sizeof a.under); caseUnder.valid=false; caseUnderStands=stands; caseBed.piece=-1;
            }
        } else if(caseTrayWithout>=0 && a.kept.valid && caseStage.again) {
            // It is back in its bed: what lay under it and its shadow, and both halves as they were.
            for(int y=0;y<Height;++y) { int l=caseUnder.from[y],r=caseUnder.to[y]; if(caseUnder.body0[y]<caseUnder.body1[y]) { l=std::min<int>(l,caseUnder.body0[y]); r=std::max<int>(r,caseUnder.body1[y]); }
                if(l<r) { l*=8; r=std::min(r*8,int(CaseStage::Screen)); memcpy(caseStage.first-CaseStage::Column+y*CaseStage::Screen+l,a.under+y*CaseStage::Screen+l,size_t(r-l)*2); sent(y,y,l-CaseStage::Column,r-CaseStage::Column); } }
            caseUnder.valid=false; a.kept.again(); a.kept.half(screen,o,0); a.kept.half(screen,o,1); half(0); half(1); drew=true;
        }
#if LID_AHEAD
        else if(h && lidAhead.lays()) {
            int w[4]={GameCaseRaster::Height,-1,CaseStage::Screen,0};
            if(lidShows(w)) { sent(w[0],w[1],w[2]-CaseStage::Column,w[3]-CaseStage::Column); drew=caseWide=true; caseUnder.valid=false; }
            lidAhead.wake();
        }
#endif
        else if(!a.kept.valid && !caseTrayKept) {
            static CaseBody::OpenPlates plates; plates.base.y0=plates.base.y1=plates.lid.y0=plates.lid.y1=0;   // 1.5 KB: not on the main stack, which ends in the interrupt table
            auto bare=o; bare.glow[0]=bare.glow[1]=bare.quiet[0]=bare.quiet[1]=bare.raise[1]=0;
            const u16 *const card=CaseBody::inside.card; if(stands) CaseBody::inside.card=nullptr;   // kept without its card (OpenKept)
            drawn(bare,&plates); CaseBody::inside.card=card;
            if(stands) { caseTrayKept=true; caseBed.piece=-1;
                if(a.kept.take(screen,o,plates)) { memcpy(a.under,caseStage.first-CaseStage::Column,sizeof a.under); for(int k=0;k<2;++k) if(a.kept.half(screen,o,k)) half(k); }   // the card goes on; if its stage was taken back, line and shade at once
                else if(card) drawn(bare,nullptr); }
        }
        caseTrayWithout=answer?-1:out;
        if(h==4096 && a.kept.valid && out<0 && !drew) {
            int k; {
#if LID_AHEAD
                const LidAheadAside aside(lidAhead.room && lidChanges(a.kept,o));
#endif
                k=a.kept.draw(screen,o); }
            if(k>=0) half(k);
            else if(interior.view==GameCaseInterior::View::Open && !interior.waits() && interior.selectable(which) && std::max(1-o.quiet[which],o.quiet[1-which])<.02f) {   // nothing to do: what A will need, then what B will
                const bool lies=caseBed.piece==which; bed(which);
#if LID_AHEAD
                if(!lidAhead.room) lidAhead.asks('s', u32(!lies) | u32(!caseStage.again) << 1 | u32(caseStage.second != nullptr) << 2 | u32(lidAhead.refused) << 7);
                if(lies && !lidAhead.room && !lidAhead.refused && caseStage.again && !caseStage.second) lidShutAhead();
#endif
            }
        }
        if(drew && caseStage.second) for(int y=wrote[0];y<=wrote[1];++y) memcpy(caseStage.second-CaseStage::Column+y*CaseStage::Screen,caseStage.first-CaseStage::Column+y*CaseStage::Screen,CaseStage::Screen*2);
        else if(caseStage.second) for(int y=wrote[0];y<=wrote[1];++y) memcpy(caseStage.second+y*CaseStage::Screen+wrote[2],caseStage.first+y*CaseStage::Screen+wrote[2],size_t(wrote[3]-wrote[2])*2);
        if(!e || answer) { arenaChangedNow.clear(); if(wrote[1]>=wrote[0]) caseWroteIs(wrote); else { caseStraight=true; caseNothingNew=true; } return; }
        const float turn=32768/(2*float(M_PI)); tray.yaw=int(o.p.yaw*turn); tray.tilt=int(o.p.tilt*turn); tray.pose.scale=int(o.p.scale*4096); tray.pose.lift=int(-o.p.y*256/o.p.scale);
        tray.pose.sinYaw=sinLerp(tray.yaw&32767); tray.pose.cosYaw=cosLerp(tray.yaw&32767); tray.pose.sinTilt=sinLerp(tray.tilt&32767); tray.pose.cosTilt=cosLerp(tray.tilt&32767);
        if(out==0) tray.hinge=CaseStage::FlatLid;
        overTray=a.under+CaseStage::Column; overStride=CaseStage::Screen; lying=o; caseTrayDrew=drew; memcpy(caseTrayWrote,wrote,sizeof wrote);
    }
#if LID_AHEAD
    if (!overTray) lidAhead.drop(3);
#endif
    if (!overTray && caseWide) { caseWide=false; ThemeTextures::stageMoved(); }   // the arena's own composite starts from the whole backdrop
#if CASE_OLD_GONE
    if (!overTray) {   // no moulded inside (no file, or no room for it) or no stage: it stays shut, the page below still offers its choices
        if (navTrace()) { static u32 said = 0; if (said < 12) { ++said; navLogNote(trayArtReady() ? "case: open, but no stage for it" : "case: open, but no inside for it"); } }
        drawExterior(base); return;
    }
#else
    // A game starts from the open case: that picture goes where it stands, and the card is drawn over it.
    const bool goes=trayShown && !overTray && cartridgeLaunch.active() && trayArtReady() && e && caseTrayWithout==which && h==4096;
    if (goes) {
        ThemeTextures::stageMoved();
        ThemeTextures::behindArena=[](u16 *rows,u16 *second) { const int amount=cartridgeLaunch.casePresence()*32/4096; if(amount && trayArt) StageCompose::fadeStage(rows,second,trayArt->under,trayArt->under,rows,amount,CaseStage::Screen*Height); };
    }
    if (trayShown && !overTray && !goes) {
#endif
#else
    if (trayShown) {
#endif
#if !CASE_OLD_GONE
#if CASE_OLD_TRAY_APART
    const u16 *const inner=oldTrayMade()?plastic:current.pixels;   // (refused: the cover again, never a crash)
#else
    const u16 *const inner=plastic;
#endif
    GameCaseTrayCache::Key cacheKey;
    cacheKey.pose=p;
    memcpy(cacheKey.caseId.data(),current.id,sizeof(current.id));memcpy(cacheKey.contentsId.data(),contentsId,sizeof(contentsId));
    cacheKey.artRevision=artRevision;cacheKey.contentsRevision=contentsRevision;
    cacheKey.caseFlags=current.flags;cacheKey.contentsFlags=contentsFlags;
    cacheKey.readiness=(ready?1u:0u)|(fallbackReady?2u:0u)|(asset?4u:0u)
        |(contentsComing()?8u:0u)|(!strcmp(attemptedId,current.id)?16u:0u);
    cacheKey.occupied=(manual && !(which==0&&e)?1u:0u)|(!(which==1&&e)?2u:0u);
#if STAGE_BANDS && NAV_SOFT_SHADOW
    // A piece in hand over the tray at rest: the tray's finished picture is what lies behind it, and the piece is drawn
    // straight onto the stage (below). One field and no colour table: that picture has only the one.
    if(e && h==4096 && !quickLaunch && !cartridgeLaunch.active() && scale==4096 && !(settle.halo && interior.selectable(which)) && !(which==0 && settle.clips>0)
        && tex().caseStageOpen(caseStage) && !caseStage.second && !caseStage.colours) {
        bool fresh=false; overTray=trayCache.flatten(cacheKey,caseStage.back0,caseStage.serial,fresh);
        if(fresh) caseUnder.valid=false;
    }
#endif
    StageCompose::Damage putBack;
    const bool restored=!overTray && h==4096 && trayCache.restoreDamage(cacheKey,frame,alpha,putBack);
    if(restored) arenaChangedNow=putBack;
    else if(!overTray) {
    trayCache.arenaChanged();
    memset(alpha,0,sizeof(alpha));
    if(!NAV_SOFT_SHADOW) { if(NAV_STAGE_GROUND) caseGround(scene,p.scale,p.lift); else scene.caseShadow(frame,alpha); }
    const u16 *spine=current.flags&4?current.pixels+FacePixels*2:nullptr;
    scene.casePanel(false,current.flags&2?current.pixels+FacePixels:nullptr,inner,spine);
    scene.casePanel(true,current.pixels,inner,spine);
    scene.caseHinge();scene.trayHardware();
    GameCaseItem::drawSeated(scene,itemTrig,tray,manual && !(which==0&&e),!(which==1&&e),
        manual,manual?contents+FacePixels:nullptr,cart,!originalCard);
    scene.moving=h!=4096;
    const auto drawnTray=scene.draw(frame,alpha);
    if(NAV_SOFT_SHADOW) scene.shadowBehind(frame,alpha,drawnTray,int(int64_t(p.scale)*4096/std::max(1,caseZoomNow())),GameCaseRaster::RestLift);
    if(h==4096 && !scene.overflowed)trayCache.save(cacheKey,frame,alpha);
    }
    if (cartridgeLaunch.active()) {
        const int presence=cartridgeLaunch.casePresence();
        for(auto &a:alpha) a=a*presence/4096;
        drawnOverAll();
    }
    if (settle.halo && interior.selectable(which) && !overTray) {
        // Always-visible edge with a soft pulse. The label below identifies
        // unavailable items instead of displaying invented artwork. It fades
        // in once a piece has landed and out as one lifts (Settle), rather
        // than switching on or off under it.
        Point points[4]; GameCaseItem::haloOutline(scene,p,which,points);
        StageGround::Rect edges[4];
        halo(points,20+sinLerp(caseClock*200)/512,frame,alpha,GameCaseItem::Settle::shown(settle.halo),edges);
        for(const auto &r:edges) drawnOver(r);
    }
    } else {
        // A launch may omit the tray; keep only the extracted item's alpha.
        trayCache.arenaChanged();
        memset(alpha,0,sizeof(alpha));
    }
#endif
    if (e) {
        // Lift out of the correct recess, turn toward the viewer and settle
        // at the same controllable inspection pose; reverse on B.
#if CASE_BODY
        // Its first picture out of the new case (at 101) stands where it lay, and lifts from there: that bit of the way by itself was
        // a step of two dots to the side, with the clips still over it.
        const int way=lying.a>=0?std::max(0,e-101)*4096/(4096-101):e;
#else
        const int way=e;
#endif
        auto at=GameCaseItem::place(itemTrig,tray,which,way,held);
        at.look.pages=manualPages;
#if CASE_BODY
        if(lying.a>=0) CaseStage::seat(at,scene,itemTrig,tray,which,way,lying);
#endif
        if(!cartridgeLaunch.active() && (look.yaw || look.perk)) {
            // The POWER-tap look on the piece in hand: its own yaw turned by the
            // look's, and the perk (navObjectLook.h). Rotation composed, not reset.
            const int ls=sinLerp(look.yaw & 32767), lc=cosLerp(look.yaw & 32767);
            const int sy=at.pose.sinYaw, cy=at.pose.cosYaw;
            at.pose.sinYaw=(sy*lc+cy*ls)>>12; at.pose.cosYaw=(cy*lc-sy*ls)>>12;
            at.pose.lift+=look.liftQ8();
        }
        if(cartridgeLaunch.active()) {
            const int turn=cartridgeLaunch.angle();
            at.pose.scale=cartridgeLaunch.size(at.pose.scale);
            at.pose.sinYaw=sinLerp(turn);at.pose.cosYaw=cosLerp(turn);
        }
        if(cartridgeLaunch.phase==GameCartridgeLaunch::Motion::Preparing && cartridgeLaunch.frame==GameCartridgeLaunch::Align && !cartridgeLaunch.inHand)
            at.pose.lift+=sinLerp(caseClock*160)/12;
        // The lid's clips close back over a manual landing, and open as one
        // lifts, instead of popping (Settle::clips, ClipPatch).
        #if !NAV_SHARED_CAMERA
        // Camera travel is the existing extraction, reversed on put-back.
        at.pose.camera=StageCamera::blend(CaseCamera,StageCamera::profile(which==0?StageCamera::Kind::Manual:StageCamera::Kind::Card),e);
#endif
#if !CASE_OLD_GONE
        const bool clips=which==0 && trayShown && settle.clips>0 && store;
        if(clips) store->clipPatch.keep(scene,itemTrig,tray,frame,alpha);
#endif
        scene.count=0;
        const auto seen=[&] {                                  // where a start finds the card
#ifdef LAUNCH_CARD
            if(which!=1) return;
            const Point top=surfacePoint(scene.transform({0,-18,0},false),scene.pose,0,0), foot=surfacePoint(scene.transform({0,18,0},false),scene.pose,0,0);
            handSeen={(top.x+foot.x)/32+at.nudgeX/16+StageCompose::StageColumn*16,(top.y+foot.y)/32+StageCompose::StageRow*16,(foot.y-top.y)/32,held.yaw+look.yaw};
#endif
        };
#if STAGE_BANDS && NAV_SOFT_SHADOW
        if(overTray) {
            GameCaseItem::drawHeld(scene,at,which,manual,manual?contents+FacePixels:nullptr,cart,!originalCard); seen();
            caseUnder.strength=reinterpret_cast<uint32_t *>(frame); caseUnder.valid=caseUnder.valid && caseStage.again; trayCache.arenaChanged();
            StageBands::Stage stage{caseStage.first,nullptr,overTray,nullptr,nullptr,*caseStage.covered,caseUnder};
            stage.backStride=overStride; stage.over=true;
            stage.law=StageShadow::law(GameCaseItem::heightOver(e,held.zoom),std::clamp(at.pose.presence,0,4096),StageShadow::OnCase);
#if CASE_BODY
            StageUnder::Ground ground{0,0,GameCaseItem::beyondCase(e,held.zoom,std::clamp(at.pose.presence,0,4096))};
            if(lying.a>=0) { CaseStage::ground(ground.y0,ground.y1); stage.ground=&ground; }
            if(tex().bodyStageTinted()) { stage.solidLeft=caseSolidLeft; stage.solidRight=caseSolidRight; pieceOwn=true; }
#endif
            StageBands::draw<STAGE_HAND_DEEP>(scene,stage);
            caseWrote[0]=stage.rowFirst; caseWrote[1]=stage.rowLast; caseWrote[2]=stage.colFirst; caseWrote[3]=stage.colEnd;
#if CASE_BODY
            if(lying.a>=0 && which==0) {
                u16 *const screen=caseStage.first-CaseStage::Column-CaseStage::Row*CaseStage::Screen; int y0=Height,y1=-1; bool more=false;
                if(e<640 || caseEdge) {
                    Point p[3]; GameCaseItem::holdFrame(scene,at); const auto f=BookletBody::frameOf(scene,at.look);
                    for(int i=0;i<3;++i) { p[i]=f.put(BookletBody::corner(at.look,i==2,i==1)); p[i].x+=at.nudgeX; }
                    more=CaseStage::edge(screen,trayArt->under,CaseStage::Screen,manual,p,y0,y1); caseEdge=e<640;
                }
                if(e<512 && trayArt->kept.valid) { CaseStage::clips(screen,trayArt->under,CaseStage::Screen,trayArt->kept,(512-e)*32/512); y0=std::min(y0,trayArt->kept.y0[1]-CaseStage::Row); y1=std::max(y1,trayArt->kept.y1[1]-1-CaseStage::Row); more=true; }
                if(more) { caseWrote[0]=std::min(caseWrote[0],y0); caseWrote[1]=std::max(caseWrote[1],y1); caseWrote[2]=std::min(caseWrote[2],-CaseStage::Beyond); caseWrote[3]=std::max(caseWrote[3],8); }
            }
            if(caseTrayDrew) { caseWrote[0]=std::min(caseWrote[0],caseTrayWrote[0]); caseWrote[1]=std::max(caseWrote[1],caseTrayWrote[1]); caseWrote[2]=std::min(caseWrote[2],caseTrayWrote[2]); caseWrote[3]=std::max(caseWrote[3],caseTrayWrote[3]); caseTrayDrew=false; }
#endif
            // With smooth colours the screen shows two pictures in turn. The piece is drawn on the first: without this it was there in every
            // second refresh only, and the owner saw a ghost of a cartridge (his own card, 25 Dec 2026).
            if(caseStage.second) {
                const int from=std::max(0,StageCompose::StageColumn+caseWrote[2]), to=std::min(int(CaseStage::Screen),StageCompose::StageColumn+caseWrote[3]);
                if(from<to) for(int y=std::max(0,caseWrote[0]);y<=std::min(Height-1,caseWrote[1]);++y)
                    memcpy(caseStage.second-CaseStage::Column+y*CaseStage::Screen+from,caseStage.first-CaseStage::Column+y*CaseStage::Screen+from,size_t(to-from)*2);
            }
            caseStraight=caseStraightNow=true;
            return;
        }
#endif
#if !CASE_OLD_GONE   // (it has always been drawn on the stage by now)
        if(NAV_SOFT_SHADOW) {
            // The piece in hand throws its shadow on the open case under it,
            // and on the picture beyond the case. A launch fades it as the
            // card turns to the slot: it leaves the stage for the console.
            int corners[8][3]; GameCaseItem::groundPoints(scene,at,which,corners);
            const int fade=cartridgeLaunch.active() && !cartridgeLaunch.inHand?4096-GameCartridgeLaunch::ease(cartridgeLaunch.frame,0,GameCartridgeLaunch::Align):4096;
            scene.pose=at.pose; scene.pose.presence=scene.pose.presence*fade/4096;
            const u32 t0=navTrace()?navTicks():0;
            const auto r=scene.shadowUnder(frame,alpha,corners,GameCaseItem::heightOver(e,held.zoom),at.nudgeX,cartridgeLaunch.active()?cartridgeLaunch.travel():0);
            drawnOver(r);
            if(navTrace()){groundUs+=navTicksToUs(navTicks()-t0);groundPx+=r.empty()?0:(r.x1-r.x0)*(r.y1-r.y0);}
            scene.pose=at.pose;
        } else if(NAV_STAGE_GROUND) {
            // The piece in hand casts its own shadow on the same floor. Lifted
            // out of the tray it floats over its floor line; the player's zoom
            // of it brings it (and its shadow) toward the viewer; a launch fades
            // it as the card turns to the slot - the card is leaving the stage
            // for the console (the insert crosses the floor line on purpose: the
            // slot is below the stage). The case and its shadow are already on
            // the floor, so this one goes under them (StageGround::drawUnder).
            int corners[8][3]; GameCaseItem::groundPoints(scene,at,which,corners);
            const int fade=cartridgeLaunch.active() && !cartridgeLaunch.inHand?4096-GameCartridgeLaunch::ease(cartridgeLaunch.frame,0,GameCartridgeLaunch::Align):4096;
            Pose shadowPose=at.pose; shadowPose.presence=shadowPose.presence*fade/4096; scene.pose=shadowPose;
            const u32 t0=navTrace()?navTicks():0;
            #if !NAV_SHARED_CAMERA
            const int heldFloor=StageCamera::lerp(CaseFloorQ8,which==0?ManualFloorQ8:CardFloorQ8,e);
            const int floorRow=StageGround::floorRow({heldFloor},caseZoomNow()*held.zoom/4096,at.pose.camera);
#else
            const int floorRow=StageGround::floorRow({GameCaseInteriorRaster::CaseFloorQ8},caseZoomNow()*held.zoom/4096,GameCaseInteriorRaster::CaseCamera);
#endif
            const auto r=scene.groundShadow(frame,alpha,corners,8,floorRow,
                                            at.pose.scale*4096/std::max(1,held.zoom),GameCaseRaster::RestLift,at.nudgeX,true);
            drawnOver(r);
            if(navTrace()){groundUs+=navTicksToUs(navTicks()-t0);groundPx+=r.empty()?0:(r.x1-r.x0)*(r.y1-r.y0);}
            scene.pose=at.pose;
        }
        GameCaseItem::drawHeld(scene,at,which,manual,manual?contents+FacePixels:nullptr,cart,!originalCard);
        seen();
        if(cartridgeLaunch.active()) {
            const int travel=cartridgeLaunch.travel();
            for(int f=0;f<scene.count;++f) for(auto &point:scene.faces[f].p) point.y+=travel;
        }
        scene.moving=e!=4096 || cartridgeLaunch.active();
        drawnOver(scene.draw(frame,alpha));
        if(clips) {
            store->clipPatch.restore(frame,alpha,GameCaseItem::Settle::shown(settle.clips));
            for(int k=0;k<store->clipPatch.count;++k) { const auto &c=store->clipPatch.regions[k]; drawnOver({c.x0,c.y0,c.x0+c.w,c.y0+c.h}); }
        }
        if(cartridgeLaunch.active()) {
            // The lower lip occludes the contacts first, rather than shrinking it
            // into a dot or fading it before it actually reaches the slot.
            if(cartridgeLaunch.frame>=GameCartridgeLaunch::Align && !cartridgeLaunch.inHand) {
                for(int y=GameCartridgeLaunch::SlotY;y<Height;++y) memset(alpha+y*Width,0,Width);
                drawnOver({0,GameCartridgeLaunch::SlotY,Width,Height});
            }
            if(cartridgeLaunch.frame>GameCartridgeLaunch::Settle) {
                const int presence=cartridgeLaunch.seatedPresence();
                for(int i=0;i<Pixels;++i) alpha[i]=alpha[i]*presence/4096;
                drawnOverAll();
            }
            const int opacity=cartridgeLaunch.slotPresence()*25/4096;
            // The card moves against the spring; the socket stays anchored.
            const int lip=GameCartridgeLaunch::SlotY;
            if(opacity) {
                for(int y=lip-1;y<=lip+1;++y) for(int x=69;x<=123;++x) {
                    const int at=y*Width+x;
                    frame[at]=y==lip-1?GameCaseRaster::rgb(16,18,19):GameCaseRaster::rgb(3,5,6);
                    alpha[at]=opacity;
                }
                drawnOver({69,lip-1,124,lip+2});
            }
        }
#endif
    }
}

void drawExterior(const Pose &pose) {
#if LID_AHEAD
    if (!lidAhead.opens()) lidAhead.drop(4);
#endif
    caseStraight=caseStraightNow=false;
    ensureCaseLanes();
    trayCache.invalidate();
    arenaChangedNow.everything();
#if STAGE_BANDS && NAV_SOFT_SHADOW
#if CASE_BODY
    if (pose.scale>0 && !quickLaunch && !cartridgeLaunch.active()) caseBatchBegins();
    if (pose.scale>0 && !quickLaunch && !cartridgeLaunch.active() && tex().bodyStageOpen(caseStage, scale==4096) && (scale==4096 || !caseStage.colours)) { caseStraight=caseStraightNow=true; pieceOwn=false; }   // the stage is cleared: the size is the case's own
#else
    if (pose.scale>0 && scale==4096 && !quickLaunch && !cartridgeLaunch.active() && tex().caseStageOpen(caseStage)) caseStraight=caseStraightNow=true;
#endif
#endif
    navStepHalf();
    if (caseStraight) { exteriorAlphaHeld = false; caseUnder.strength = reinterpret_cast<uint32_t *>(frame); caseUnder.valid = caseUnder.valid && caseStage.again; }
    else if (exteriorAlphaHeld) {
        const int x0 = std::max(0, exteriorAlpha.x0), x1 = std::min(Width, exteriorAlpha.x1);
        const int y0 = std::max(0, exteriorAlpha.y0), y1 = std::min(Height, exteriorAlpha.y1);
        if (x0 < x1) for (int y = y0; y < y1; ++y) memset(alpha + y * Width + x0, 0, size_t(x1 - x0));
    } else memset(alpha,0,sizeof(alpha));
    if (!caseStraight) { exteriorAlpha = StageGround::Rect{}; exteriorAlphaHeld = true; }   // all zero now
    if(pose.scale<=0)return;
#if CASE_BODY
    if (caseStraight && !caseStage.colours) {
        auto to=caseTo(pose.scale,int(int64_t(pose.scale)*4096/std::max(1,zoom)),quickLaunch?pose.lift:int(-bodyPose.y*256),pose.presence); 
#if LID_AHEAD
        if (lidAhead.room && (!caseStage.again || lidAhead.back != caseStage.back0 - CaseStage::Column)) lidAhead.drop(5);   // another backdrop
        lidAhead.swayed = vblankCount;
        { const LidAheadAside mine(true);
#endif
        CaseStage::closed(to,quickLaunch?CaseStage::poseOf(pose):bodyPose,caseArt());
#if LID_AHEAD
        }
        if (details && !lidAhead.room) lidAhead.asks('o', u32(!wayOpenWanted()) | u32(!caseStage.again) << 1 | u32(caseStage.second != nullptr) << 2 | u32(gameCaseContentsLoading()) << 4 | u32(!trayArtReady()) << 5 | u32(asset != nullptr) << 6 | u32(lidAhead.refused) << 7 | u32(!automatic) << 8 | u32(climbs < Climb) << 9 | coverRunsNow() << 12);
        if (wayOpenWanted() && caseStage.again && !caseStage.second) {
            insideLaid(contentsNow(), -1); lidOpenAhead(); }
#endif
#if CASE_ASIDE
        if ((asideWide = aside.on)) CaseStage::widen(to);
#endif
        caseWroteIs(to.wrote); return;
    }
#endif
    auto &scene=renderScene;
    scene.count=0;scene.overflowed=false;scene.offsetY=0;scene.pose=pose;
    scene.hingeSin=0;scene.hingeCos=4096;scene.shift=0;scene.offsetZ=0;
    if(NAV_SOFT_SHADOW) {} // drawn after the body, from it
    else if(NAV_STAGE_GROUND) exteriorAlphaAdd(caseGround(scene,zoom,GameCaseRaster::RestLift));
    else { scene.caseShadow(frame,alpha); exteriorAlphaHeld = false; }   // (its rectangle is not kept)
    const u16 *spine=current.flags&4?current.pixels+FacePixels*2:nullptr;
    scene.living=StageTurnLight::on; if(scene.living)scene.met=StageTurnLight::meet(pose);
    scene.casePanel(false,current.flags&2?current.pixels+FacePixels:nullptr,nullptr,spine);
    scene.casePanel(true,current.pixels,nullptr,spine);
    // The closed sleeve covers the hinge; its exposed gutter belongs only to
    // the opened interior. Drawing it here places plastic over the spine art.
#if STAGE_BANDS && NAV_SOFT_SHADOW
    if(caseStraight) {
        scene.sleeveFront=current.pixels;
        StageBands::Stage stage{caseStage.first,caseStage.second,caseStage.back0,caseStage.back1,caseStage.colours,*caseStage.covered,caseUnder};
        stage.solidLeft=caseSolidLeft; stage.solidRight=caseSolidRight;
        stage.law=StageShadow::law(StageShadow::heightOf(pose.scale,int(int64_t(pose.scale)*4096/std::max(1,zoom)),pose.lift,GameCaseRaster::RestLift),std::clamp(pose.presence,0,4096),StageShadow::Behind);
        StageBands::draw<false>(scene,stage);
        caseWrote[0]=stage.rowFirst; caseWrote[1]=stage.rowLast; caseWrote[2]=stage.colFirst; caseWrote[3]=stage.colEnd;
        scene.living=false;
        return;
    }
#endif
    scene.moving=false;
    const auto body=scene.draw(frame,alpha,/*convex*/STAGE_OVERHAUL); exteriorAlphaAdd(body);
    if(scene.living)scene.sleeveStreak(current.pixels,frame,alpha);
    scene.living=false;
    if(NAV_SOFT_SHADOW) {
        const u32 t0=navTrace()?navTicks():0;
        const auto r=scene.shadowBehind(frame,alpha,body,int(int64_t(pose.scale)*4096/std::max(1,zoom)),GameCaseRaster::RestLift);
        exteriorAlphaAdd(r); arenaChangedNow.covered=&StageShadow::Outline;
        if(navTrace()){groundUs+=navTicksToUs(navTicks()-t0);groundPx+=r.empty()?0:(r.x1-r.x0)*(r.y1-r.y0);}
    }
}

void closeAsset() { if (asset) fclose(asset); asset = nullptr; assetRead = 0; staging.reset(); }
#ifdef HOME_GUEST
void prepareCover() {
    if (!asset) return;
    // Only complete art is in current.pixels. A cancelled loan is retried
    // after the cover finishes, even when it was for this same selection.
    closeAsset(); attemptedId[0] = 0;
}
#endif
// Inspection/launch eligibility ONLY (Details, quick-launch) - unchanged
// from before the native c3 correction. A homebrew/TWLM entry's bnrRomType
// is 0, same as a commercial game, so this alone was never enough to tell
// them apart for ordinary browsing (see gameCaseBrowsingEligible below,
// which IS the corrected check) - but changing what Details/quick-launch
// consider eligible was never reviewed or asked for, so this predicate is
// deliberately left exactly as it was: ordinary-browsing presentation and
// inspection/launch eligibility are two different policy questions, and
// this menu is free to answer them differently.
bool nativeSelection() {
    return CURPOS >= 0 && CURPOS < 40 && !isDirectory[CURPOS] && isValid[CURPOS] && bnrRomType[CURPOS] == 0;
}
// Ordinary-browsing presentation eligibility for THIS row: real games and
// other-console ROMs only. gameCaseFront() (the 3D case's cover admission)
// uses this, not nativeSelection() - a homebrew/utility app previously
// satisfied nativeSelection() (bnrRomType==0) exactly as a real game does,
// so gameCaseFront() accepted its cover pixels as a real case cover and the
// 3D case rendered a generic fallback box over it before the App object
// took over (native c3 rejection: hiya.dsi frames 306-314).
// navObjectOwnsBrowsingRow (navObjectScene.h) is the exact classifier the
// object scene itself uses to decide who owns a row - reused here, not
// reimplemented, so this and the object scene can never disagree.
// fileBrowse.cpp's updateBoxArt()/moveCursor() consult the SAME classifier
// (via navObjectBoxArtPlan) for the ring/catalogue and TID-fallback paths
// that can also feed gameCaseFront() with pixels, so the generic/TID
// content is gated consistently everywhere it could reach the screen, not
// only at this one call site.
bool gameCaseBrowsingEligible() {
    if (printTile()) return false;
    return nativeSelection() && !navObjectOwnsBrowsingRow(false, false, bnrRomType[CURPOS], isHomebrew[CURPOS], isTwlm[CURPOS]);
}
// The file of a drawn box cannot be read: the row's object again, and the box is drawn anew (updateBoxArt).
void drawnSpoiled() {
    GameCaseDrawn::spoiled(current.id); closeAsset();
    wanted = boxArtLoaded = false; scale = velocity = 0; current.id[0] = heldShown[0] = 0; current.flags = 0;   // nor any plain paper
}
// A game's artwork file that is no good inside. Details may have promised the case from it alone (gameCaseBehindClip): its cover is
// looked for after all, and from then on this game goes that way. Without it the case was black for as long as Details was open.
bool promised = false; char spoiledFile[NavGameIdentity::KeySize] = {};
void fileSpoiled() {
    closeAsset(); if (!promised) return;
    promised = boxArtLoaded = false; strcpy(spoiledFile, current.id);
#if CASE_PAPER
    if (casePlain() || caseSmall()) return;   // it stands in plain paper, and its cover runs over that; or in its own cover already
#endif
    wanted = false; scale = velocity = 0; current.id[0] = 0;
}
char frontOnly[NavGameIdentity::KeySize] = {};       // the box that stands has its front and spine, its back is still being read (GameCaseDrawn::frontAlone)
char readsAgain[NavGameIdentity::KeySize] = {};      // the box whose file is read though it stands: for its back (backStep)
const u16 *handed(const char *key) {
    const u16 *const box = GameCaseDrawn::inHand(key);
    if (box) strcpy(frontOnly, GameCaseDrawn::frontAlone(key) ? key : "");
    return box;
}
#if CASE_PAPER
// THE ROW'S CASES. At a step the next case comes in at once: with its own cover if that was read ahead, else in plain paper with
// its icon (casePlain.h), and the cover runs over that when it has been read. What stands and what lies to both sides of it is
// kept, read in the same small steps as ever, while the menu has nothing else to do.
constexpr unsigned Plain = 8;                                  // in current.flags
constexpr unsigned Small = 16;                                 // there too: front and spine are the row's (rowCovers.h), and its artwork file has still to be read
CasePlain::Paper paper; CasePlain::Ground ground; bool grounded = false;   // a game without art: its paper is as the box will be that is drawn for it
void paperLaid() { if (grounded) CasePlain::make(paper, current.pixels, ground); else CasePlain::make(paper, current.pixels); }
int coverRuns = -1;                    // how far the cover is over it; -1: none is on its way (it lies in `next`)
bool coverOnWay() { return coverRuns >= 0; }
unsigned coverRunsNow() { return unsigned(std::max(coverRuns, 0)); }   // (at 0 it waits in `next`, and the paper is as it was: a picture made before that is still the right one)
bool frontWaits = false;                                       // its flat cover is here (in `next`), and goes on if there is no artwork file
#if CASE_AHEAD
struct Ahead { Case art; bool whole; };
std::unique_ptr<Ahead> ahead[3]; Ahead *aheadNow = nullptr; FILE *aheadFile = nullptr; size_t aheadRead = 0; bool aheadRefused = false; int aheadSide = 1;
#endif
constexpr unsigned OfFlat = 32;                                // beside Small: from a flat cover, which is decoded as ever once the row rests
bool casePlain() { return current.flags & Plain; }
#if CASE_COVERS
bool caseSmall() { return current.flags & Small; }             // it has its own cover, the row's: its artwork file is read while it stands
#else
bool caseSmall() { return false; }
#endif
const u16 *flatPaper() { return casePlain() && paper.bare ? paper.row : nullptr; }
bool plainWithout() { return casePlain() && coverRuns < 0 && !asset && !strcmp(attemptedId, current.id); }   // its artwork file was looked for: there is none
// On the row plain paper stands quite still until its cover is there, or known not to come. A cover picture is decoded only while the menu
// waits (coverLoad.h), a box is drawn a bite a pass (drawnStep), and each picture of a swaying case took that time: they came up to a second
// and a half later than over an empty stage.
bool paperWaits() { return casePlain() && !details && (coverRuns >= 0 || asset || awaited[0] || !boxArtLoaded || strcmp(attemptedId, current.id)) && vblankCount - selectedVb < 400; }
int coverLaid = 0;                                             // how far it is on the art itself: behind `coverRuns` while it only runs over the box on the screen (coverSweeps)
int sweepTries = 0;
void coverBegins() { coverRuns = coverLaid = sweepTries = 0; }
bool artRuns(const u16 *pixels, unsigned flags) {              // the art of a case that stands in plain paper
    if (!casePlain()) return false;
    if (pixels != next.pixels) memcpy(next.pixels, pixels, sizeof next.pixels);
    next.flags = flags; next.id[0] = 0; frontWaits = false; coverBegins(); return true;
}
bool leaf = false;                                   // the row ran and the case that stands became this game's: its cover is read at once, in few pieces
void coverIsOn() { memcpy(current.pixels, next.pixels, sizeof current.pixels); current.flags = next.flags; coverRuns = -1; leaf = false; artChanged(); }
// Whoever draws the box anew finds the cover as far on its art as on the screen.
void coverCatchesUp() {
    if (coverRuns <= coverLaid || !casePlain()) return;
    CasePlain::run(paper, current.pixels, next.pixels, next.flags, coverLaid, coverRuns); coverLaid = coverRuns; exteriorRasterValid = false;
}
// The way of a box that moves: each picture of it has the cover a step further.
void coverRunStep() {
    if (coverRuns < 0 || comes != Comes::No || scale != 4096) return;
    if (!interior.active() || interior.lid.a < 90) {           // (the lid lies open: nobody sees its front, and its picture is kept, not drawn anew)
        if (coverRuns < CasePlain::Runs) ++coverRuns;
        coverCatchesUp(); if (coverRuns < CasePlain::Runs) return;
    }
    coverIsOn();
}
// The way of a box that stands: finished it is drawn once, unseen, and each refresh lays the strip its cover has reached (caseSweep.h).
CaseSweep::Way sweepWay; std::unique_ptr<u16[], StagingFree> sweepRoom;   // there while it runs: the box as it stood, and as it will be
u32 sweepRefused = 0;                                // the art that goes the other way: no room, or the box does not lie straight on the stage
bool coverLands = false;                             // the box has just come down in its paper, with its cover in hand: that picture is the one it runs over
bool sweepMay() {
    return coverRuns >= 0 && (sweepRoom || !coverRuns) && sweepRefused != artRevision && wanted && comes == Comes::No && scale == 4096 && climbs == Climb && !quickLaunch && !interior.active() && !lifted && !hands.busy() && !carryBeat.held
#if CASE_ASIDE
        && !aside.on && !asideWide
#endif
        ;
}
// The strips are laid by the refresh (gameCaseCoverVBlank), one in each, whatever the menu does meanwhile: it looks for a clip, reads the card, puts
// Details together. The menu sets the run going, sees that nothing else has come, and puts the art in its place at the end.
struct Sweeps { volatile bool on = false; volatile int at = 0; u16 *first = nullptr, *second = nullptr; u16 white = 0xFFFF; } sweeps;
// Nobody has drawn on the box. A theme's tall clock or battery reaches into the stage's first rows, above it: that is none of the run's business.
bool sweepAlone() {
    if (ThemeTextures::_caseStageHeld) return true;
    for (int y = ThemeTextures::_caseTaken[0]; y < ThemeTextures::_caseTaken[1]; ++y) if (caseStage.covered->x0[y] < caseStage.covered->x1[y]) return false;
    return true;
}
// Those rows are taken back, and nothing else: the box that stands, or has just come down, need not be drawn anew for them.
void caseRowsBack() { if (!ThemeTextures::_caseStageHeld && ThemeTextures::_caseStageStraight && sweepAlone()
    && tex().bodyStageOpen(caseStage, true, /*mine*/true) && !caseStage.again) ThemeTextures::stageMoved(); }   // (with a colour table its page may only now have found room: then the whole stage was laid down, and the box is drawn anew)
void sweepStrip() {
    const int to = sweeps.at + 1; const u16 *const was = sweepRoom.get();
    const bool held = ThemeTextures::_caseStageHeld; const u8 from = ThemeTextures::_caseTaken[0], till = ThemeTextures::_caseTaken[1];
    const auto sent = CaseSweep::step(sweepWay, sweeps.first, sweeps.second, 256, was, was + sweepWay.dots, sweeps.at, to, sweeps.white);
    if (sent.y0 <= sent.y1) tex().caseStageClose(sent.y0, sent.y1, sent.x0 - CaseStage::Column, sent.x1 - CaseStage::Column, false);
    ThemeTextures::_caseStageHeld = held; ThemeTextures::_caseTaken[0] = from; ThemeTextures::_caseTaken[1] = till;   // (what others drew there, whoever draws the box next still has to know)
    sweeps.at = to; if (to == CasePlain::Runs) sweeps.on = false;
}
// The screen stays as it is from here on, and that is how far the cover is.
void sweepStops() { sweeps.on = false; if (!sweepRoom) return; asm volatile("" ::: "memory"); coverRuns = sweeps.at; sweepRoom.reset(); }
void coverGone() { sweepStops(); coverRuns = -1; frontWaits = false; }   // no cover is on its way any more
bool sweepBegins(const Pose &pose) {
#if LID_AHEAD
    lidAhead.drop(14);   // what is drawn ahead is of the paper; and the box is drawn here, in the painter's places
#endif
    u16 *first, *second; int dots = 0; s16 x0[Height], x1[Height]; int y0 = Height, y1 = 0;
    for (int y = 0; y < Height; ++y) { x0[y] = CaseStage::span0[y]; x1[y] = std::max(x0[y], CaseStage::span1[y]); if (x0[y] < x1[y]) { y0 = std::min(y0, y); y1 = y + 1; dots += x1[y] - x0[y]; } }
    if (!dots || dots * 2 > TexturePixels || !tex().stripOpen(first, second)) return false;
    // Lent for a dozen refreshes, and Details may be opened in one of them: what it makes for good (ensureStore) still finds its place.
    if (heapFreeBytes() < StagingBytes + (store ? 0 : sizeof(DetailsStore)) + 100 * 1024) return false;
    sweepRoom.reset(static_cast<u16 *>(aligned_alloc(32, StagingBytes))); if (!sweepRoom) return false;
    if (!tex().bodyStageOpen(caseStage, true) || caseStage.colours) { sweepRoom.reset(); return false; }
    first -= CaseStage::Column; if (second) second -= CaseStage::Column;
    u16 *const was = sweepRoom.get(), *const is = was + dots;
    for (int y = y0, at = 0; y < y1; at += x1[y] - x0[y], ++y) memcpy(was + at, first + y * 256 + x0[y], size_t(x1[y] - x0[y]) * 2);
    exteriorAlphaHeld = false; caseUnder.strength = reinterpret_cast<uint32_t *>(frame); caseUnder.valid = caseUnder.valid && caseStage.again; pieceOwn = false;
    const CaseBody::Art done{next.pixels, next.flags & 2 ? next.pixels + FacePixels : nullptr, next.flags & 4 ? next.pixels + FacePixels * 2 : nullptr, nullptr, artRevision * 16 + 15, nullptr};
    auto to = caseTo(pose.scale, int(int64_t(pose.scale) * 4096 / std::max(1, zoom)), int(-bodyPose.y * 256), pose.presence); CaseStage::closed(to, bodyPose, done);
    caseWroteIs(to.wrote); caseStraightNow = false; caseShow(to.wrote[0], to.wrote[1], to.wrote[2], to.wrote[3]);
    tex().caseStageClose(to.wrote[0], to.wrote[1], to.wrote[2], to.wrote[3], /*drop*/true);
    for (int y = y0, at = 0; y < y1; at += x1[y] - x0[y], ++y) {
        const size_t wide = size_t(x1[y] - x0[y]) * 2; memcpy(is + at, first + y * 256 + x0[y], wide);
        memcpy(first + y * 256 + x0[y], was + at, wide); if (second) memcpy(second + y * 256 + x0[y], was + at, wide);
    }
    s16 a[Height], b[Height]; const auto &p = CaseStage::papers[0]; const int top = std::max(p.y0 - CaseStage::Row, 0), bottom = std::min(p.y1 - CaseStage::Row, int(Height));
    for (int y = top; y < bottom; ++y) { a[y] = p.a[y + CaseStage::Row]; b[y] = p.b[y + CaseStage::Row]; }
    if (!memcmp(x0 + y0, CaseStage::span0 + y0, size_t(y1 - y0) * 2) && CaseSweep::lay(sweepWay, x0, x1, y0, y1, a, b, top, bottom)) return true;
    sweepRoom.reset(); exteriorRasterValid = false; return false;                // (drawn anew)
}
// True: the box is the refresh's.
bool coverSweeps(const Pose &pose) {
    const bool stands = sweepMay() && exteriorRasterValid && caseStraight && (sweepRoom ? sweepAlone() : ThemeTextures::_caseStageHeld) && caseShaded() && !ThemeTextures::bgSubLocked() && !ms().macroMode
        && (coverLands || (cachedExteriorArt == artRevision && cachedExteriorZoom == zoom && sameExteriorPose(pose))) && !memcmp(&bodyPose, &bodyDrawn, sizeof bodyPose);
    if (!stands) {
        sweepStops(); coverLands = false;
        if (sweepMay() && caseShaded() && ((exteriorRasterValid && !caseStraight) || ++sweepTries > 6)) sweepRefused = artRevision;
        return false;
    }
    if (sweepRoom) {
        if (sweeps.at < CasePlain::Runs) return true;
        sweepStops(); coverIsOn(); cachedExteriorArt = artRevision; cachedExteriorFlags = current.flags; return true;   // what stands there is the box with this art
    }
    if (tex().caseStageBusy(true)) return true;
    if (!sweepBegins(pose)) { sweepRefused = artRevision; coverLands = false; return false; }
    const bool lands = coverLands;
    if (coverLands) { coverLands = false; cachedExteriorPose = pose; cachedExteriorZoom = zoom; cachedExteriorFloorZoom = caseZoomNow(); }
    if (!tex().stripOpen(sweeps.first, sweeps.second)) { sweepRoom.reset(); return false; }
    sweeps.first -= CaseStage::Column; if (sweeps.second) sweeps.second -= CaseStage::Column;
    sweeps.white = tex().bodyStageTinted() ? u16(colorTable[0x7FFF] | 0x8000) : u16(0xFFFF);
    sweeps.at = coverRuns; sweepStrip();
    if (lands && !details && !cartridgeLaunch.active() && !gamePreviewOwnsTopScreen()) tex().stageBoxReady(alpha, scale, caseSolidLeft, caseSolidRight);   // a key in the next refresh sends it away at once, as any box that stands
    asm volatile("" ::: "memory"); sweeps.on = true; return true;
}
#if CASE_AHEAD
void aheadStop() { if (aheadFile) fclose(aheadFile); aheadFile = nullptr; aheadNow = nullptr; }
Ahead *aheadOf(const char *key) { for (auto &a : ahead) if (a && !strcmp(a->art.id, key)) return a.get(); return nullptr; }
void aheadGoes() { aheadStop(); for (auto &a : ahead) a.reset(); }
#ifdef HOME_GUEST
constexpr u32 AheadLeaves = 400 * 1024;              // Home's heap has room for this only now and then: what the row itself may still ask for stays free
u32 aheadRests = ~0u;                                // for this selection none is read ahead any more (GameCaseDrawn::drop)
#endif
// A neighbour's key, asked for once for each game selected and at most one a pass: navGameKey() knows only the last slot it was asked about, and asking
// for others in every pass read the card in every pass. null: not known yet, "": nothing to read ahead for it.
struct { u32 selected, asked; int slot = -1; bool made; char key[NavGameIdentity::KeySize]; } beside[2];   // made: a program's box, and still being made (aheadMakes): asked again now and then
const char *aheadKey(bool behind) {
    const int slot = CURPOS + (behind ? -aheadSide : aheadSide);
    if (slot < 0 || slot >= 40 || isDirectory[slot] || navSlotFile(slot).empty()
        || (ms().gamePreview && !gamePreviewNoneFor(slot))) return "";
    auto &b = beside[behind];
    if (b.slot == slot && b.selected == selectedVb && !(b.made && vblankCount - b.asked >= 16)) return b.key;
    const bool program = navObjectOwnsBrowsingRow(false, false, bnrRomType[slot], isHomebrew[slot], isTwlm[slot]);   // its drawn box, when that is on the card
    const char *const box = program ? GameCaseDrawn::keyFor(slot) : ""; const Ahead *const has = program ? aheadOf(box) : nullptr;
    const bool stands = program && ((has && has->whole) || (GameCaseDrawn::ready(slot) && !GameCaseDrawn::frontAlone(box)));
    strcpy(b.key, !program ? RowCovers::absent() ? navGameKey(slot, Kept::Case) : "" : stands ? box : ""); b.made = program && !stands; b.slot = slot; b.selected = selectedVb; b.asked = vblankCount; return nullptr;
}
#endif
#if CASE_COVERS
bool rideTo(int slot);   // below: a game whose case the row shows
// THE ROW'S OWN COVERS (rowCovers.h): the one in the frame, four on the way the row last went, three behind: beside a clip none can be read,
// and a row that then runs back began with two in hand and waited for the third. A name is asked for once, at most one a pass,
// and what is not certain is left out; the step itself asks again.
// A game without any art has its drawn box there (gameCaseDrawn.h), under that one's key: `box`. The file's own table says so, without the card, and
// before anybody knows who the game is: asked for by name first, the far end of a held run went by in paper.
struct CoverTile { char id[4]; u16 sum; bool same, known, looked; u8 flat; char key[NavGameIdentity::KeySize], box[NavGameIdentity::KeySize]; }; std::unique_ptr<CoverTile[]> coverTile;   // forty; null: no memory
u32 coversStoodVb = 0;                                         // since when the row has lain still, whatever stands above it
CoverTile *tileOf(int slot) {
    if (slot < 0 || slot >= 40 || !coverTile) return nullptr;
    static unsigned art = 0;                                   // the other artwork is wished: other boxes, by other names (navArtwork.h)
    if (const unsigned now = NavArtwork::turns(); now != art) { art = now; for (int i = 0; i < 40; ++i) coverTile[i].same = false; }
    auto &t = coverTile[slot];
    if (!t.same || memcmp(t.id, gameTid[slot], 4) || t.sum != headerCRC[slot]) { t = {}; memcpy(t.id, gameTid[slot], 4); t.sum = headerCRC[slot]; t.same = true; }
    if (!t.looked && RowCovers::on() && navSlotIsReady(slot) && !isHomebrew[slot])   // (a program has no cover there, and to know its box the card may be asked)
        if (const char *const box = GameCaseDrawn::keyFor(slot); *box) { t.looked = true; if (RowCovers::inFile(box) && !(t.known && RowCovers::inFile(t.key))) strcpy(t.box, box); }   // ("": its icon is not read yet)
    return &t;
}
const char *coverKey(int slot, bool &asks) {
    if (slot < 0 || slot >= 40 || !coverTile || !rideTo(slot)) return "";
    auto &t = *tileOf(slot);
    if (!t.known && !asks) {
        asks = true; strcpy(t.key, navGameKey(slot, Kept::Case)); t.known = !navGameGuessed();
        if (t.known && t.box[0] && RowCovers::inFile(t.key)) t.box[0] = 0;       // it has got art of its own
    }
    return t.box[0] ? t.box : t.known ? t.key : "";
}
// The drawn box of the game in the frame, when that is what the row shows of it.
const RowCovers::Cover *drawnCover() {
    const CoverTile *const t = tileOf(CURPOS);
    return t && t->box[0] ? RowCovers::have(t->box) : nullptr;
}
// What the row has in hand for the step's game: its cover, or its drawn box, whose key it goes by then. That one is no guess: it is by icon and title.
const RowCovers::Cover *rowCoverOf(const char *&key, bool &guess) {
    const RowCovers::Cover *c = guess ? nullptr : RowCovers::have(key);
    if (!c && (c = drawnCover())) { key = c->key; guess = false; }
    return c;
}
unsigned smallFlags(const RowCovers::Cover &c) { return (c.form & 5) | Small | (c.form & RowCovers::Flat ? OfFlat : 0); }
u32 coversRoom() {
#ifdef HOME_GUEST
    // Of some 700 KB on the row. They are given back before Details, which needs all of it (gameCaseSetDetails): what is left here is
    // for what the row itself still brings, its largest thing the big folder (164 KB), the launch voice beside it (130 KB).
    constexpr u32 leave = 340 * 1024; const u32 free = heapFreeBytes();
#else
    const u32 free = heapFreeBytes(), leave = plentyLeft();
#endif
    return free > leave ? free - leave : 0; }
// The game in the frame has none yet that could be here: a page was turned, or the row outran the reader. Held on, it is not that one's turn.
bool coverMissing() { bool asks = false; const char *const key = navInputRuns() ? "" : coverKey(CURPOS, asks); return *key && RowCovers::mayCome(key); }
void coversStep(int way) {
    static constexpr s8 Order[RowCovers::Slots] = {1, -1, 2, 0, 3, -2, 4, -3}, First[RowCovers::Slots] = {0, 1, -1, 2, 3, -2, 4, -3};   // (0 is there already: it stays for the way back)
    const s8 *const order = coverMissing() ? First : Order;
    RowCovers::Name keys[RowCovers::Slots]; bool asks = false;
    for (int i = 0; i < RowCovers::Slots; ++i) keys[i] = coverKey(CURPOS + order[i] * way, asks);
    RowCovers::step(keys, RowCovers::Slots, !gamePreviewBusy() && !gameSfxPriming(), coversRoom());
}
// Its cover came into memory after its paper had come to the row. Not drawn yet, the case has it from its first picture; standing, it runs over
// the paper. The artwork file is read after that, as for any case that came with one. (It was waited for: over a second behind a page's names.)
void coverComes() {
    if (!wanted || !casePlain() || coverRuns >= 0 || (asset && assetRead) || next.id[0] || details || quickLaunch || guessedAt >= 0) return;
    const bool unseen = comes == Comes::Clears;
#if CASE_ASIDE
    if (!unseen && aside.on) return;                           // it runs over a box that stands
#endif
    if (!unseen && (navInputPending() || navInputRuns() || vblankCount - selectedVb < (leaf ? 6 : 9))) return;
    const RowCovers::Cover *c = RowCovers::have(current.id);
    if (!c && !GameCaseDrawn::is(current.id) && selectedCase() && (c = drawnCover())) strcpy(current.id, c->key);
    if (!c) return;
    closeAsset(); attemptedId[0] = 0; frontWaits = false;
    Case &to = unseen ? current : next; RowCovers::paint(*c, to.pixels, to.pixels + FacePixels * 2); to.flags = smallFlags(*c);
    if (unseen) { leaf = false; artChanged(); } else coverBegins();
}
#endif
#if CASE_AHEAD
void aheadStep() {
#ifdef HOME_GUEST
    if (aheadRests == selectedVb) return;
#endif
#if NAV_HELD_CARD
    const bool held = !wanted && !scale && navHeldOnStage() && drawnWanted();   // Home rests on the game that waits: its picture stands there, no case
#else
    constexpr bool held = false;
#endif
#if CASE_ASIDE
    if (aside.on) return;   // one still slides
#endif
    if (aheadRefused || unseen || frontOnly[0] || details || quickLaunch || (!held && (comes != Comes::No || scale != 4096 || !wanted || next.id[0] || asset || casePlain() || strcmp(attemptedId, current.id)))
        || navInputPending() || cardRunBusy() || gamePreviewBusy() || gameSfxPriming() || vblankCount - selectedVb < 20) { if (aheadFile && ((!wanted && !held) || details)) aheadStop(); return; }
    if (aheadFile) {
        const size_t bytes = std::min<size_t>(8192, StagingBytes - aheadRead); cardVb = vblankCount;
        if (fread(reinterpret_cast<u8 *>(aheadNow->art.pixels) + aheadRead, 1, bytes, aheadFile) != bytes) { aheadStop(); return; }
        if ((aheadRead += bytes) == StagingBytes) { aheadNow->whole = true; aheadStop(); }
        return;
    }
    char keys[3][NavGameIdentity::KeySize]; strcpy(keys[0], held || !(RowCovers::absent() || GameCaseDrawn::is(current.id)) ? "" : current.id);   // (a game's comes from the row's covers)
    for (int i = 1; i < 3; ++i) { const char *const key = aheadKey(i == 2); if (!key) return; strcpy(keys[i], key); }
#ifdef HOME_GUEST
    std::swap(keys[0], keys[1]);   // there may be room for one alone: the next one's, then
#endif
    for (auto &key : keys) {
        if (!key[0] || aheadOf(key)) continue;
        std::unique_ptr<Ahead> *to = nullptr;
        for (auto &a : ahead) if (!a || (strcmp(a->art.id, keys[0]) && strcmp(a->art.id, keys[1]) && strcmp(a->art.id, keys[2]))) { to = &a; if (a) break; }
#ifdef HOME_GUEST
        if (!to || (!*to && heapFreeBytes() < sizeof(Ahead) + AheadLeaves + RowCovers::roomStill())) {   // no room for one more: in the place of one that matters less
            to = nullptr;
            for (int less = 2; &keys[less] != &key && !to; --less) for (auto &a : ahead) if (keys[less][0] && a && !strcmp(a->art.id, keys[less])) to = &a;
        }
        if (!to) break;
        if (!*to) to->reset(new (std::nothrow) Ahead);
        if (!*to) return;
#else
        if (!to) return;
        if (!*to) { if (heapFreeBytes() >= sizeof(Ahead) + plentyLeft()) to->reset(new (std::nothrow) Ahead); if (!*to) { aheadRefused = true; navLogNote("case: no memory to read covers ahead"); return; } }
#endif
        Ahead &a = **to; strcpy(a.art.id, key); a.whole = false;    // (never whole: looked for, and not there)
        if (!held && !strcmp(key, current.id)) { memcpy(&a.art, &current, sizeof(Case)); a.whole = true; return; }
        if (const u16 *const box = GameCaseDrawn::is(key) && !GameCaseDrawn::frontAlone(key) ? GameCaseDrawn::inHand(key) : nullptr) { memcpy(a.art.pixels, box, StagingBytes); a.art.flags = 7; a.whole = true; GameCaseDrawn::taken(); return; }   // just made, and still in memory
        char path[96]; GameCaseDrawn::path(path, sizeof path, key); unsigned char header[32]; cardVb = vblankCount;
        aheadFile = fopen(path, "rb"); aheadNow = &a; aheadRead = 0;
        if (!aheadFile || fread(header, 1, 32, aheadFile) != 32 || memcmp(header, "TWCB", 4) || header[4] != 1 || header[5] > 7 || !(header[5] & 1) || memcmp(header + 8, NavGameIdentity::keptId(key), 4) || header[12] != 128 || header[13] != 128 || header[14] != 16) { aheadStop(); return; }
        a.art.flags = header[5]; return;
    }
    // Nothing left to read. A program beside it whose box is on no card yet: some of it now, before the menu's work in the quiet, which can take all its passes for half a minute after a start.
    if (navBrowseWorks()) return;   // a change on the card is being made, and nobody can press a key before it is
    for (auto &b : beside) if (b.made && b.selected == selectedVb && !GameCaseDrawn::unwritten()) {
        const char *const key = GameCaseDrawn::keyFor(b.slot);
#ifdef HOME_GUEST
        if (GameCaseDrawn::inHand(key) && !GameCaseDrawn::frontAlone(key)) return;   // whole; the other's would take its place before the row has it
        const u32 Leaves = AheadLeaves - 100 * 1024 + RowCovers::roomStill();
#else
        constexpr u32 Leaves = 0;
#endif
        if (!GameCaseDrawn::begun(key) && heapFreeBytes() < BoxRoom + Leaves) return;
        if (GameCaseDrawn::frontAlone(key)) GameCaseDrawn::goesOn(8000);
        else if (GameCaseDrawn::draw(b.slot, 8000) == GameCaseDrawn::Draw::No) b.made = false;   // not for this visit
        cardVb = vblankCount;   // (after the bite, as in drawnStep)
        return;
    }
}
#endif
char bareKey[GameCaseDrawn::KeySize]; u32 bareVb = 0;          // the program without art that comes in plain paper (gameCaseBare), and its step: its drawn box runs over that
bool bareComes() { return bareKey[0] && gameCaseEnabled() && !strcmp(bareKey, GameCaseDrawn::keyFor(CURPOS)); }   // (not while it may still have a clip: it was gone again in the next pass)
// No step to a side (a folder was opened or left, an entry put down): a program, or a game found to have no art, comes in plain paper all the same, up over the hinge.
// But when the menu has only just started, nobody has made the stage's ground yet, and paper would wait for it for ever: nothing stands there until the box is drawn (gameCaseBoxComes).
u32 upFor = ~0u, upVb = 0; bool upGround = false;               // that step; when it was first asked for its paper (a folder takes its time to open); and was there a ground then
bool upMay() { if (upFor != selectedVb) { upFor = selectedVb; upVb = vblankCount; upGround = tex().gameCaseBackdropReady(); } return upGround; }
bool paperUp() { return !comesSide && (bareComes() || (gameCaseDrawnAwaited() && upMay())); }
// The selected game's case, shut: its own cover if that is in hand, else plain paper. Never another's. guess: its name is one (selectedKey).
void caseBecomes(const char *key, bool guess, bool stands) {   // stands: there is a box, and it becomes this game's: drawn first, whatever is in hand, and its cover runs over that
#if CASE_AHEAD
    if (const Ahead *a = guess || stands ? nullptr : aheadOf(key); a && a->whole) { memcpy(&current, &a->art, sizeof(Case)); strcpy(attemptedId, key); } else
#endif
#if CASE_COVERS
    if (const RowCovers::Cover *c = rowCoverOf(key, guess)) {
        RowCovers::paint(*c, current.pixels, current.pixels + FacePixels * 2); strcpy(current.id, key); current.flags = smallFlags(*c); attemptedId[0] = 0;
    } else
#endif
#if CASE_AHEAD
    if (const u16 *box = GameCaseDrawn::is(key) && !stands ? handed(key) : nullptr) {   // drawn already, and still in memory: finished from the first picture
        memcpy(current.pixels, box, StagingBytes); strcpy(current.id, key); strcpy(attemptedId, key); current.flags = 7; GameCaseDrawn::taken();
    } else
#endif
    {
        grounded = (GameCaseDrawn::is(key) || navGameWithoutArt(CURPOS, key)) && GameCaseDrawn::ground(CURPOS, paper.icon, ground);
        if (!grounded) {
        const u8 *const tiles = bnriconTile[CURPOS].icon; const u16 *const colours = bnriconTile[CURPOS].palette;
        for (int i = 0; i < 1024; ++i) { const int x = i & 31, y = i >> 5, c = tiles[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)] >> (x & 1 ? 4 : 0) & 15; paper.icon[i] = c ? 0x8000 | colours[c] : 0; }
        u16 only = 0; bool blank = true; for (const u16 v : paper.icon) if (v) { if (!only) only = v; else if (v != only) { blank = false; break; } }
#if CASE_ROW && !defined(HOME_GUEST)
        if (blank) GameCaseDrawn::letters(CURPOS, paper.icon);   // nothing to be seen in its icon: the letters its drawn box shows
#endif
        }
        paperLaid(); strcpy(current.id, key); current.flags = 7 | Plain; attemptedId[0] = 0;
    }
    artChanged(); next.id[0] = 0; guessedAt = guess ? CURPOS : -1;
}
#if CASE_COVERS
// QUICK STEPS. A case needs some twenty refreshes to come in. Steps that follow each other faster than that left the stage bare for as
// long as the key was held. So the case that stands, or is just coming in, stays: only its cover becomes the next game's, at every
// step. Where the next tile has no case it goes the way it always went.
constexpr u32 RideWithin = 22;
int rides = 0;                                       // the way of a step whose game the case has still to become
bool rideStarves = false;                            // it had no pass between this step and the last
bool rode = false;                                   // it became another's, and the row does not rest yet
bool stepTurn = false;                               // the turn the case has at a quick step's end (gameCaseStepped): the press after it waits already, and would for as long as they come
volatile int rideFrom = -1; volatile u8 rideMay = 0;   // read by the refresh that takes the press: from this tile it may; 1 to the right, 2 to the left
// Held, or the third quick press: two are no run, and the case would come only to go.
bool rowCaseMay() {
    return ms().gamePreview && gameCaseAvailable() && navLibraryEnabled() && ms().showBoxArt && !details && !quickLaunch && !gamePreviewCaseFallback() && gameCaseBrowsingEligible()
        && (navInputRuns() || quickSteps > 1);
}
bool rideTo(int slot) {
    return navSlotIsReady(slot) && !isDirectory[slot] && !navSlotFile(slot).empty()
        && !navObjectOwnsBrowsingRow(false, false, bnrRomType[slot], isHomebrew[slot], isTwlm[slot]);
}
void rideLook() {
    const bool there = wanted && !details && !quickLaunch && !paintPaused && current.id[0] && !topBoxOut() && !ThemeTextures::bgSubLocked() && !ms().macroMode && !gamePreviewOwnsTopScreen() && !navObjectOnStage()
        && (comes == Comes::Clears || comes == Comes::Flies || comes == Comes::Grows || (comes == Comes::No && scale == 4096 && climbs == Climb && !lifted))
#if CASE_ASIDE
        && !(aside.on && aside.leaves)
#endif
#ifdef HOME_GUEST
        && !homePictured()     // (the held game's own comes and goes its own way)
#endif
        ;
    rideMay = 0; rideFrom = CURPOS;
    if (there) rideMay = (rideTo(CURPOS + 1) ? 1 : 0) | (rideTo(CURPOS - 1) ? 2 : 0);
}
void rideStep() {
    if (!rides) return;
    if (!wanted || details || quickLaunch) { rides = 0; return; }
    if (!gameCaseTakesCover() && !(rowCase = rowCaseMay())) { const int way = rides; rides = 0; gameCaseLeave(true, way); return; }     // a clip, or no case after all
    if (comes == Comes::Flies) { topBoxHurry(); return; }          // the layer has the picture of the one before: it lands first
    if (comes != Comes::Clears && comes != Comes::Grows && (comes != Comes::No || scale != 4096)) return;
    // Held, and the next step is due before this picture could be made: that step's own turn does it. (After 9 none has come: the row's end.) Not the
    // first after it came in: it was left standing in the paper of the game before for a whole step more.
    if (const u32 since = vblankCount - selectedVb; rode && !stepTurn && navInputRuns() && since > 2 && since < 9) return;
    char key[NavGameIdentity::KeySize]; strcpy(key, selectedKey()); const bool guess = navGameGuessed();
#if CASE_AHEAD
    aheadStop(); aheadSide = rides;
#endif
    rides = 0;
    if (!guess && !strcmp(key, current.id)) return;                          // there and back
    coverGone(); closeAsset();
    caseBecomes(key, guess, true); rode = true; leaf = casePlain();
}
#elif CASE_PAPER
constexpr bool stepTurn = false;
#endif
// The row went to the side and the next game has a case: it comes in now.
void nextComes() {
    if (printTile()) return;
#if CASE_ASIDE
    // Its cover may have been asked for before what stood there was gone (the held game's picture takes ten refreshes, a slow pass more): paper all the same.
    const bool asked = wanted && next.id[0] && (aside.on ? aside.leaves : !current.id[0] && !scale) && !details && !strcmp(next.id, gameCaseTakesCover() ? selectedKey() : bareComes() ? bareKey : "");
#elif defined(HOME_GUEST)
    const bool asked = wanted && next.id[0] && (lifted || (!current.id[0] && !scale)) && !details && !strcmp(next.id, gameCaseTakesCover() ? selectedKey() : bareComes() ? bareKey : "");
#else
    constexpr bool asked = false;
#endif
    if (!(comesSide || paperUp()) || swaps != Swap::No || (wanted && !(asked && comesSide)) || details || quickLaunch || paintPaused || (navInputPending() && !stepTurn) || navTransitionHolding() || (!gameCaseTakesCover() && !bareComes()) || gamePreviewOwnsTopScreen() || gamePreviewLeaving()
        || navObjectOnStage() || !topBoxTakes() || !tex().gameCaseBackdropReady()) return;
#if CASE_ASIDE
    if (homePictured() || (unseen && homeMenuPausedSelection()) || (rowRuns() && !CASE_COVERS) || (scale > 1 && !aside.nearly())) return;   // the held game's picture comes its own way, its box too in the hidden visit; and one case at a time
    const int at = aside.turned && aside.place() * comesSide > 0 ? aside.place() : comesSide > 0 ? 4096 : -4096;
#elif defined(HOME_GUEST)
    if (homePictured() || (unseen && homeMenuPausedSelection())) return;                     // the held game's picture comes its own way
#endif
    char key[NavGameIdentity::KeySize]; const bool covers = gameCaseTakesCover(); strcpy(key, covers ? selectedKey() : bareKey); const bool guess = covers && navGameGuessed(); coverGone(); closeAsset();
    frontWaits = asked && std::any_of(next.pixels, next.pixels + FacePixels, [](u16 dot) { return dot != 0; });   // (all nought: only the artwork file was asked for)
#if CASE_AHEAD
    aheadStop(); if (comesSide) aheadSide = comesSide;
#endif
    caseBecomes(key, guess, false); wanted = true; lifted = false; look = NavObject::Look{}; carryBeat = NavObject::CarryBeat{};
    bodyAnew(); yaw = CaseRestYaw; automatic = true; motionAge = 0; zoom = 4096; interior.reset(); settle = {}; caseOrigin.clear(); contentsId[0] = 0;
    comes = Comes::Clears; clearStep = 0; scale = 1; velocity = 0; exteriorRasterValid = false;
#if CASE_ASIDE
    if (comesSide) aside.go(at, 0, false);
#endif
}
#elif CASE_BODY
constexpr int coverRuns = -1; bool coverLands = false; unsigned coverRunsNow() { return 0; } bool coverOnWay() { return false; }
const u16 *flatPaper() { return nullptr; }
#endif
#if !CASE_PAPER
void sweepStops() {}
constexpr bool caseSmall() { return false; }
#endif
bool artHeader(unsigned char (&header)[32], const char *id, FILE *from = asset) {
    return fread(header, 1, sizeof(header), from) == sizeof(header) && !memcmp(header, "TWCB", 4) && header[4] == 1 && header[5] <= 7 && (header[5] & 1)
        && !memcmp(header + 8, NavGameIdentity::keptId(id), 4) && header[12] == 128 && header[13] == 128 && header[14] == 16;
}
// No memory for the staging buffer: the file comes through `next` in one read. A case promised from its file alone (gameCaseFromFile)
// has nothing else to show and stood black. `next` lies idle here, unless this game's flat cover waits in it: then that is used.
void artWithoutRoom() {
#if CASE_PAPER
    if (frontWaits || coverRuns >= 0) { navLogNote("case: no memory for the artwork; the cover is used"); closeAsset(); return; }
#endif
    unsigned char header[32];
    const bool whole = artHeader(header, current.id) && fread(next.pixels, 1, StagingBytes, asset) == StagingBytes;
    navLogNote(whole ? "case: no memory for the artwork's buffer; read in one piece" : "case: no memory for the artwork's buffer, and the file is spoiled");
    if (!whole) { if (GameCaseDrawn::is(current.id)) drawnSpoiled(); else fileSpoiled(); return; }
    closeAsset();
#if CASE_PAPER
    if (artRuns(next.pixels, header[5])) return;
#endif
    artChanged(); memcpy(current.pixels, next.pixels, StagingBytes); current.flags = header[5];
}
// The stage is free of the last case: the next one is it now.
void nextTaken() {
#if CASE_PAPER
    coverGone();   // of the case before it: behind a folder no tick has seen `next`
#endif
    artChanged();
    memcpy(&current, &next, sizeof(Case)); next.id[0] = 0;
    look = NavObject::Look{};   // a new case: nothing of the old look carries over
    carryBeat = NavObject::CarryBeat{};
    bodyAnew(); yaw = CaseRestYaw; automatic = true; motionAge = 0; attemptedId[0] = 0; zoom = 4096;
    if (swaps == Swap::Whole && swapGood) { strcpy(attemptedId, current.id); if (swapHalf) strcpy(frontOnly, current.id); }   // read already; the back of a program's own box may still be on its way (backStep)
    swapTo(Swap::No);
    interior.reset();settle={};caseOrigin.clear();contentsId[0]=0;
}
// whole: the caller waits for all of it, nothing on the screen moves meanwhile: one read, not one a frame.
void loadStep(bool whole = false) {
#ifdef HOME_GUEST
    // Pending covers and synchronous decodes share this boundary in Browse
    // and Details. A delayed cover must also release the preceding selection's
    // partial sleeve; simply declining another read leaves its loan alive.
    if ((!boxArtLoaded && !heldShown[0]) || coverReaders) { prepareCover(); return; }
#endif
    // Resolve the sleeve before its entrance. The fallback cover can be a
    // different scan with different exposure; swapping it onto a visible case
    // caused the late, abrupt brightness change. A missing asset immediately
    // uses the existing front cover for the entire presentation.
    if (!wanted || !current.id[0] || next.id[0]
        || cardRunBusy() || gamePreviewBusy() || gameSfxPriming()) return;
    if (asset && strcmp(assetId, current.id)) { closeAsset(); return; }
#if CASE_PAPER
    if (casePlain() && (coverRuns >= 0 || (!details && (comes == Comes::Clears || navInputPending() || (keysHeld() & (KEY_LEFT | KEY_RIGHT)) || vblankCount - selectedVb < (leaf ? 6 : 9))))) return;   // a cover is read for a row that rests
    if (rowCase && casePlain()) return;                                          // the card is the clip's
    if (guessedAt >= 0) { selectedKey(); if (guessedAt >= 0) return; }
#if CASE_COVERS
#ifdef HOME_GUEST
    // Home: as soon as the box stands. It reads by itself, no music of the menu's plays beside it, so it need not wait for a longer rest.
    if (caseSmall() && !details && !hands.busy() && !lifted && (rowCase || navInputPending() || comes != Comes::No || gameCaseSlidesIn() || vblankCount - selectedVb < 12)) return;
#else
    if (caseSmall() && !details && !hands.busy() && !lifted && (rowCase || navInputPending() || vblankCount - selectedVb < 24)) return;
#endif
#endif
#endif
    if (!asset) {
        if (!strcmp(attemptedId, current.id)) return;
#if CASE_PAPER
        if (casePlain() && GameCaseDrawn::is(current.id) && !GameCaseDrawn::ready(CURPOS)) return;   // still being made: no file yet is no broken file
#endif
        strcpy(attemptedId, current.id);
        if (GameCaseDrawn::is(current.id) && (current.flags & 6) && current.flags < 8 && strcmp(readsAgain, current.id)) return;   // it came whole (gameCaseShowHeldMade); plain paper (8, casePlain) still waits for it
        cardVb = vblankCount;
#if CASE_AHEAD
        if (const Ahead *a = casePlain() ? aheadOf(current.id) : nullptr; a && a->whole) { artRuns(a->art.pixels, a->art.flags); return; }
#endif
        if (const u16 *drawn = handed(current.id)) {
#if CASE_PAPER
            if (!artRuns(drawn, 7))
#endif
            { artChanged();
            memcpy(current.pixels, drawn, StagingBytes); current.flags = 7; }
            GameCaseDrawn::taken();
            return;
        }
        char path[96];
        GameCaseDrawn::path(path, sizeof(path), current.id); readsAgain[0] = 0;
        asset = fopen(path, "rb");
        if (!asset) { if (GameCaseDrawn::is(current.id)) drawnSpoiled(); return; }
#ifdef HOME_GUEST
        setvbuf(asset, nullptr, _IONBF, 0);     // (the menu proper keeps its short card requests: its music plays beside them)
#endif
        staging.reset(static_cast<u16 *>(aligned_alloc(32, StagingBytes)));
        if (!staging) { artWithoutRoom(); return; }
        strcpy(assetId, current.id);
        assetRead = 0; assetFlags = 0;
        return;
    }
    strcpy(attemptedId, assetId);                                                // (also when it was opened before its case was the one, gameCaseFirstFromFile)
    if (!assetFlags) {
        cardVb = vblankCount;
        unsigned char header[32];
        if (!artHeader(header, assetId)) {
            navLogNote("case: invalid artwork header"); if (GameCaseDrawn::is(assetId)) drawnSpoiled(); else fileSpoiled(); return;
        }
        assetFlags = header[5]; return;
    }
    #if CASE_ROW && !defined(HOME_GUEST)
    whole = whole || (leaf && assetRead);                                        // in two halves: the row has come to rest, and this game's own case is what it is to rest under
    const size_t bite = leaf ? StagingBytes / 2 : 8192;
#elif defined(HOME_GUEST)
    constexpr size_t bite = 24576;                                               // some 6 ms: three refreshes for all of it, not nine
#else
    constexpr size_t bite = 8192;
#endif
    const size_t bytes = whole ? StagingBytes - assetRead : std::min(bite, StagingBytes - assetRead);
    cardVb = vblankCount;
    if (fread((u8 *)staging.get() + assetRead, 1, bytes, asset) != bytes) {
        navLogNote("case: truncated artwork"); if (GameCaseDrawn::is(assetId)) drawnSpoiled(); else fileSpoiled(); return;
    }
    assetRead += bytes;
    if (assetRead == StagingBytes) {
        if (!strcmp(assetId, current.id)) {
#if CASE_PAPER
            if (!artRuns(staging.get(), assetFlags))
#endif
            { artChanged();
            memcpy(current.pixels, staging.get(), StagingBytes); current.flags = assetFlags;
#if CASE_COVERS
            RowCovers::changed(current.id, current.pixels, current.flags & 4 ? current.pixels + FacePixels * 2 : nullptr);
#endif
            }
            char note[100]; snprintf(note, sizeof(note), "case: %s artwork ready flags=%u", current.id, assetFlags); navLogNote(note);
        }
        closeAsset();
    }
}
}

#ifdef HOME_GUEST
GameCaseCoverScope::GameCaseCoverScope() { ++coverReaders; prepareCover(); }
GameCaseCoverScope::~GameCaseCoverScope() { --coverReaders; }
#endif

bool gameCaseInDetails() { return details; }
// The case may look only while nothing else moves it: fully on stage, no case
// waiting to replace it, no launch, nothing turning or zooming it in the
// player's hands, and - in Details - either closed, or a piece held fully out
// of an open case (not while the lid or a piece is still moving).
static bool caseCanLook() {
    // Paused: Details opening, per-game settings, the cover and manual reader,
    // after Play - the case is not being drawn, so it cannot be seen to look.
    if (paintPaused) return false;
    if (quickLaunch || cartridgeLaunch.active() || !current.id[0] || next.id[0]) return false;
    if (scale != 4096 || velocity != 0 || hands.busy()) return false;
    if (!interior.active()) return true;
    return interior.view == GameCaseInterior::View::Item && interior.hinge == 4096 && interior.extraction == 4096;
}
bool gameCaseLook(int holdTicks) { return look.press(caseCanLook(), holdTicks); }
bool gameCaseLooking() { return !look.idle(); }
void gameCaseLookRelease() { look.release(); }
// The carry may move the case while it is simply on show in Browse: wanted, the
// case it shows is the one it will keep, and nothing else holds it (Details,
// quick launch, a launch, a paused renderer). It may still be arriving: a beat
// only kicks springs.
static bool caseCarryCanAct() {
    if (paintPaused || details || quickLaunch || cartridgeLaunch.active() || interior.active()) return false;
    return wanted && current.id[0] && !next.id[0] && scale > 0;
}
bool gameCaseCarryBeat(int event, int arg) {
    const bool took = carryBeat.beat(NavObject::CarryEvent(event), arg, NavObject::CarryWho::Case, caseCarryCanAct());
    if (took && NavObject::CarryEvent(event) == NavObject::CarryEvent::Lift) carryKept = true;
    return took;
}
// The player takes the case, or the piece in hand, while it is still looking
// (turns or zooms it, opens it, puts the piece back, launches): it goes on from
// where it is on screen. navObjectLook.h absorbInto(); the perk just settles.
static void handOverLook() {
    // The carry's turn first, the same way (it is over by the time Details can
    // open, but a quick hand is quicker than a spring).
    if (!interior.active() && !quickLaunch && !cartridgeLaunch.active()) { carryBeat.absorbInto(yaw); yaw &= 32767; }
    else carryBeat = NavObject::CarryBeat{};
    if (!look.yaw && !look.yawVel && !look.hold) return;
    if (!interior.active() && !quickLaunch && !cartridgeLaunch.active()) { look.absorbInto(yaw); yaw &= 32767; }
    else if (interior.extraction && !cartridgeLaunch.active()) look.absorbInto(held.yaw);
    else look = NavObject::Look{};
}
#if MENU_POWER_TAP_REPLY
// The box of what of ours stands on the stage - the object or the case, its
// shadow included - on screen (the arena is drawn at (32,20)). False when
// nothing of ours is there: a preview or a flat cover owns the top screen.
// One pass over the arena's alpha, once per reply.
bool gameCaseStageBounds(int &x0, int &y0, int &x1, int &y1) {
    const bool ours = !gamePreviewOwnsTopScreen() && !ThemeTextures::bgSubLocked() && !ms().macroMode && !paintPaused
        && (navObjectOnStage() || (scale > 0 && current.id[0]) || quickLaunch || details);
    if (!ours) return false;
    int ax0 = Width, ay0 = Height, ax1 = 0, ay1 = 0;
    // (Drawn straight onto the stage, the arena does not have it: the rows the stage remembers.)
    if (caseStraight) for (int y = 0; y < Height; ++y) {
        const int l = caseStage.covered->x0[y], r = caseStage.covered->x1[y];
        if (l < r) { ax0 = std::min(ax0, l); ax1 = std::max(ax1, r); ay0 = std::min(ay0, y); ay1 = y + 1; }
    } else for (int y = 0; y < Height; ++y) {
        const u8 *row = alpha + y * Width;
        for (int x = 0; x < Width; ++x)
            if (row[x]) { if (x < ax0) ax0 = x; if (x + 1 > ax1) ax1 = x + 1; if (y < ay0) ay0 = y; ay1 = y + 1; }
    }
    if (ax1 <= ax0) return false;
    x0 = ax0 + 32; y0 = ay0 + 20; x1 = ax1 + 32; y1 = ay1 + 20;
    // The closed case is turning: the box of its whole turn, not this moment's.
    if (!navObjectOnStage() && !interior.active() && !quickLaunch) PowerReply::caseTurnBox(x0, x1, scale * zoom / 4096, x1, y0);
    return true;
}
// What owns the top screen, as far as the case knows: Details, a paused
// renderer (per-game settings, the reader), quick launch, a launch. The reply
// lets its "?" go when this changes under it.
uint32_t gameCaseOwnerKey() { return (details ? 1u : 0u) | (paintPaused ? 2u : 0u) | (quickLaunch ? 4u : 0u) | (cartridgeLaunch.active() ? 8u : 0u); }
#endif
// Both rooms of the open case, each in one piece, before the covers and the clip lie in the working memory. They are kept for
// good once they are made; made at the first Details, a theme with large pictures left enough in all but no 240 KB in one
// piece, and the lid stayed shut.
void gameCasePrepare() {
#if CASE_BODY && !defined(HOME_GUEST)
    if (ms().macroMode || !ms().showBoxArt || heapFreeBytes() < 2048 * 1024) return;   // (a DS never has that much)
    if (!trayArt && !trayArtRefused) trayArt = trayArtMake();
    if (!storeRefused) ensureStore();
#endif
}
static bool asksDetails = false;   // gameCaseAsks()
void gameCaseAsks(bool of) { asksDetails = of; }
bool gameCaseEnabled() { return quickLaunch || (gameCaseAvailable() && navLibraryEnabled() && ms().showBoxArt &&
    (details || asksDetails || carryKept || rowCase || heldShown[0] || swaps != Swap::No || (!ms().gamePreview && navLibraryCaseArt()) || (ms().gamePreview && gamePreviewCaseFallback()))); }
bool gameCaseManual() { return !automatic; }
bool gameCaseBackVisible() { return cosLerp(yaw) < 0; }
void gameCasePausePaint(bool paused) {
    if (!paused) detailsComing = false;
#ifdef HOME_GUEST
    if (!paused) caseLanesUnavailable = false;                    // (gameCaseMemoryGive)
#endif
    // Service callbacks may resume repeatedly. Resetting an already-running
    // clock here starves motion immediately before gameCaseTick observes it.
    if (paintPaused == paused) return;
#if CASE_PAPER
    if (paused) sweepStops();                                    // somebody else paints there
#endif
#if LID_AHEAD
    if (paused) lidAhead.drop(6);                                 // the cover, the booklet, a start: they need the room
#endif
    paintPaused = paused; lastVb = vblankCount; exteriorRasterValid = false;
}
#ifdef HOME_GUEST
// Quick Swap is short of memory. What the box keeps for the next time goes, all but its picture: the colours spread for the raster alone are 128 KB, taken by the
// first box that was opened and never given back, and with them gone for good the page of the open games did not come any more.
void gameCaseMemoryGive() {
#if CASE_PAPER
    sweepStops();
#endif
#if LID_AHEAD
    lidAhead.drop(6);
#endif
#if CASE_AHEAD
    aheadGoes();
#endif
    releaseClosedStore();                                         // (only where neither Details nor a start has it)
    GameCaseRaster::registerLanes(nullptr, nullptr, 0); caseLanesBuilt = false; caseLanes.reset();
    caseLanesUnavailable = true;                                  // not again before Home has its screens back
}
bool gameCaseBoxDrawn() { return boxDrawn(); }
// The box that rests on the stage: its solid dots, row by row, in the arena. False: there is none, or it still moves.
bool gameCaseStands(s16 *left, s16 *right) {
    if (details || quickLaunch || paintPaused || !wanted || !current.id[0] || next.id[0] || scale != 4096 || comes != Comes::No || gameCaseSlidesIn() || !exteriorRasterValid
        || navObjectOnStage() || gamePreviewOwnsTopScreen() || ThemeTextures::bgSubLocked() || ms().macroMode) return false;
    bool any = false;
    for (int y = 0; y < Height; ++y) {
        int l = caseSolidLeft[y], r = caseSolidRight[y];
        if (!caseStraight) { const u8 *const a = alpha + y * Width; for (l = 0, r = Width; l < r && a[l] != 31; ++l) {} while (r > l && a[r - 1] != 31) --r; }
        left[y] = l; right[y] = std::max(l, r); any |= l < r;
    }
    return any;
}
#endif
#if defined(HOME_GUEST) || QUICK_SWAP
GameCaseStage gameCaseStageTake() { gameCasePausePaint(true); exteriorAlphaHeld = false; trayCache.arenaChanged(); return {frame, alpha, &renderScene}; }
#endif
#ifdef HOME_GUEST
bool gameCaseRestsWhole() {
#if CASE_BODY
    if (comes != Comes::No || climbs != Climb || !caseShaded()) return false;
#if CASE_ASIDE
    if (aside.on || asideWide) return false;
#endif
#endif
    return !details && !quickLaunch && !paintPaused && !lifted && !topBoxBusy() && wanted && scale == 4096 && current.id[0] && !next.id[0] && exteriorRasterValid && !topBoxOut() && !gamePreviewOwnsTopScreen();
}
void gameCaseMask() {
    if (!caseStraight) return;
    memset(alpha, 0, sizeof(alpha));
    for (int y = 0; y < Height; ++y) if (caseSolidLeft[y] < caseSolidRight[y]) memset(alpha + y * Width + caseSolidLeft[y], 31, size_t(caseSolidRight[y] - caseSolidLeft[y]));
}
#endif
bool gameCaseUsedCard() { return cardVb == vblankCount; }
void gameCaseCoverVBlank() {
#if CASE_PAPER
    if (sweeps.on && sweepAlone() && !ThemeTextures::bgSubDeferred() && !topBoxOut() && !ThemeTextures::bgSubLocked() && !ms().macroMode && !tex().caseStageBusy(true)) sweepStrip();
#endif
}
void gameCaseSetDetails(bool active) {
#ifdef HOME_GUEST
    detailsOpenPending = false;
    if (active && !details) prepareCover();
#else
    if (active) ensureStore();
#endif
#if LID_AHEAD
    lidAhead.drop(7); lidAhead.refused = false;
#endif
    exteriorRasterValid = false;
    trayCache.invalidate();
    detailsComing = active && !details;
    // Left turned or zoomed by hand, it goes back to its own turning on the row.
    if (!active && details && !automatic) gameCaseAuto();
#if CASE_COVERS && defined(HOME_GUEST)
    if (active) RowCovers::drop();                               // the pen, the booklet and the manual need the room; the row reads them again
#endif
    details = active; hands = {}; carryKept = false; if (!active) promised = false;   // (Y in Details comes here too, while the file may still be read)
#if CASE_COVERS
    rowCase = false;
#endif
#if NAV_HELD_CARD
    if (!active) behindHeld = false;
#endif
    if(!active) { interior.reset();settle={};caseOrigin.clear();cartridgeLaunch={};if(contentsComing())contentsId[0]=0;closeContents();look={};carryBeat={}; }   // leaving Details: a new presentation. What was only half read is nobody's: it was taken for whole, and a start showed the last game's label
    if (active && !wanted) { automatic = true; motionAge = 0; }
    else if (!gameCaseEnabled()) { wanted = false; closeAsset(); }
#ifdef HOME_GUEST
    if (!active) releaseClosedStore();
#endif
}
#if CASE_ROW && !defined(HOME_GUEST)
// A clip is there for the box that stands: the box goes to the clip's place, and the clip's picture runs over its cover on the way. false: nothing stands there that can.
__attribute__((optimize("Os"))) bool gameCaseToClip(const u8 *clip, const u16 *colours) {
    if (!gameCaseStandsWhole() || !caseStraight || details || quickLaunch || lifted || paintPaused || interior.active() || comes != Comes::No || climbs != Climb || sweeps.on || topBoxOut()
        || gameCaseBackVisible() || gamePreviewLeaving() || ThemeTextures::bgSubLocked() || ms().macroMode || navObjectOnStage()) return false;
    const auto &p = CaseStage::papers[0]; const int rows = p.y1 - p.y0, mid = (p.y0 + p.y1) / 2;
    if (rows < 16 || p.b[mid] - p.a[mid] < 16) return false;
    topBoxFrontIs((p.a[mid] + p.b[mid]) * 8, (p.y0 + p.y1) * 8, (p.b[mid] - p.a[mid]) * 16);
    if (!topBoxToClip({clip, colours, p.a, p.b, p.y0, p.y1})) return false;
    memset(alpha, 0, sizeof(alpha)); exteriorAlpha = StageGround::Rect{}; exteriorAlphaHeld = true;
    exteriorRasterValid = caseStraight = false; trayCache.arenaChanged(); ThemeTextures::stageMoved(); topBoxTake();
    return true;
}
#elif CASE_PAPER && defined(HOME_GUEST_HW)
// In Home it is drawn out of the stage's copy, in which it stands until the clip is up (graphics/clipFade.cpp).
bool gameCaseToClip(const u8 *, const u16 *) {
    if (!gameCaseStandsWhole() || !caseStraight || details || quickLaunch || paintPaused || interior.active() || gameCaseSlidesIn()
        || gameCaseBackVisible() || gamePreviewLeaving() || ms().macroMode || navObjectOnStage()) return false;
    const auto &p = CaseStage::papers[0]; const int rows = p.y1 - p.y0, mid = (p.y0 + p.y1) / 2;
    PreviewMotion::Grows *const g = rows < 16 || p.b[mid] - p.a[mid] < 16 ? nullptr : clipFadeGrows();
    if (!g) return false;
    g->y0 = 192; g->y1 = 0; g->top = p.y0 - 1; g->bottom = p.y1 + 1;
    g->x = (p.a[mid] + p.b[mid]) * 8; g->y = (p.y0 + p.y1) * 8; g->wide = (p.b[mid] - p.a[mid]) * 16;
    for (int y = 0; y < 192; ++y) {
        const int in = y - CaseStage::Row; const bool its = in >= 0 && in < CaseStage::Rows && CaseStage::span0[in] < CaseStage::span1[in];
        g->left[y] = its ? std::max<int>(0, CaseStage::span0[in]) : 0; g->right[y] = its ? std::min<int>(255, CaseStage::span1[in]) : 0;
        const int row = std::clamp<int>(y, p.y0, p.y1 - 1);           // a dot more on every side: its edge has some of the white paper in it, which larger was a row of specks round the clip
        g->a[y] = its ? std::max<int>(g->left[y], p.a[row] - 1) : 0; g->b[y] = its ? std::min<int>(g->right[y], p.b[row] + 1) : 0;
        if (its) { g->y0 = std::min(g->y0, y); g->y1 = y + 1; }
    }
    clipFadeGrowsOn();
    return true;
}
#endif
static bool toHeld = false;                                     // its picture takes the box's place (gameCaseToHeld)
void gameCaseLeave(bool step, int side) {
    swapTo(Swap::No); clipFadeNoBox(!toHeld);
    const TopBoxWay goes = !CASE_BODY ? TopBoxWay::Shrinks : !side ? TopBoxWay::Hinge : side > 0 ? TopBoxWay::Left : TopBoxWay::Right;
    if (navTrace()) {
        char note[180];
        snprintf(note, sizeof(note), "case: leave id=%s next=%s wanted=%d scale=%d paused=%d file=%d read=%u attempted=%s busy=%d/%d/%d",
            current.id, next.id, wanted, scale, paintPaused, asset != nullptr, unsigned(assetRead), attemptedId,
            cardRunBusy(), gamePreviewBusy(), gameSfxPriming());
        navLogNote(note);
    }
    wanted = false; selectedVb = vblankCount; carryKept = false; guessedAt = -1;
#if CASE_PAPER
    sweepStops();                                                // it goes as it stands on the screen
#endif
#if CASE_COVERS
    rides = rideMay = 0; rideStarves = rowCase = rowLate = rode = leaf = false;
#endif
#if CASE_BODY
    comesSide = side;
    if (comes == Comes::Flies) {   // not down yet: it turns round, and the stage forgets the picture that waited for it
        const bool early = topBoxOut(), there = topBoxTurns(goes) || early; if (early) topBoxTake(); comes = Comes::No; landingForget();
        memset(alpha, 0, sizeof(alpha)); exteriorAlpha = StageGround::Rect{}; exteriorAlphaHeld = true;
        exteriorRasterValid = caseStraight = false; trayCache.arenaChanged(); lifted = there; scale = there ? 4096 : 1; velocity = 0;
        ThemeTextures::stageMoved(); tex().drawGameCase(frame, alpha, lightUnseen ? 0 : 4096);
    }
    else comes = Comes::No;
#endif
#if CASE_ASIDE
    if (side) steppedVb = vblankCount;
    if (side && scale == 4096 && current.id[0] && !details && !quickLaunch && !paintPaused && !interior.active() && climbs == Climb && caseStraight && ThemeTextures::_caseStageHeld && !caseStage.colours) {
        const bool half = aside.on && !aside.leaves; aside.go(aside.place(), side > 0 ? -4096 : 4096, true); aside.turned = half; return;
    }
    aside = {};
#endif
    // It goes already: the press's own refresh took it (navEarly.h). Or it goes from here on, the same way.
    if (topBoxOut() || (!details && !quickLaunch && !paintPaused && !gamePreviewOwnsTopScreen() && !ThemeTextures::bgSubLocked() && !ms().macroMode && topBoxEarly(step, goes))) {
        const bool object = navObjectOnStage(); topBoxCatch();
        memset(alpha, 0, sizeof(alpha)); exteriorAlpha = StageGround::Rect{}; exteriorAlphaHeld = !object;
        exteriorRasterValid = false; trayCache.arenaChanged(); lifted = !object;
        ThemeTextures::stageMoved();
        topBoxTake();
        if (object) navObjectTaken();
        tex().drawGameCase(frame, alpha, object ? 4096 : scale);
    }
    // Drawn straight onto the stage, the arena does not say where the box is: said here, for the layer that takes it.
    if (caseStraight && exteriorRasterValid && !lifted) {
        memset(alpha, 0, sizeof(alpha));
        for (int y = 0; y < Height; ++y) if (caseSolidLeft[y] < caseSolidRight[y]) memset(alpha + y * Width + caseSolidLeft[y], 31, size_t(caseSolidRight[y] - caseSolidLeft[y]));
        exteriorAlphaHeld = caseStraight = false; exteriorRasterValid = ThemeTextures::_caseStageHeld;
    }
    // The picture of it that stands on the stage goes out by itself from here on, whatever the main loop does next.
    // (From Details too, shut: back down behind the hinge while the sheet below goes.)
    if (!lifted && exteriorRasterValid && scale > 0 && (!details || (CASE_BODY && !interior.active() && !cartridgeLaunch.active())) && !quickLaunch && !paintPaused && tex().gameCaseBackdropReady()
        && !gamePreviewOwnsTopScreen() && !ThemeTextures::bgSubLocked() && !ms().macroMode && topBoxLift(tex().bgSubStands(), alpha, scale)) {
        memset(alpha, 0, sizeof(alpha)); exteriorAlpha = StageGround::Rect{}; exteriorAlphaHeld = true;
        exteriorRasterValid = false; trayCache.arenaChanged(); lifted = true;
        tex().drawGameCase(frame, alpha, scale);
        topBoxGo(ThemeTextures::bgSubCommitSeqPending(), goes);
    }
    if (heldShown[0]) heldShown[0] = next.id[0] = 0;
}
#if CASE_BODY
namespace {
// A key while it still comes in: it hurries, and a short tap is not lost.
void caseHurry(int turn) {
    if (comes == Comes::No) return;
    topBoxHurry(); hands.keep(turn);
}
}
#else
static inline void caseHurry(int) {}
#endif
void gameCaseTurn(int direction, bool held) {
    if (!details || !gameCaseEnabled()) return;
    if(interior.view==GameCaseInterior::View::Open) return;
    if (direction) handOverLook();
    automatic = false;
    hands.press(direction, held);
    caseHurry(direction);
}
void gameCasePen(bool down, int dots) {
    if (!details || !gameCaseEnabled()) return;
    if (!down || interior.view == GameCaseInterior::View::Open) { hands.penUp(); return; }
    if (dots) handOverLook();
    automatic = false; hands.penMoves(dots);
    if (dots) caseHurry(0);
}
void gameCaseZoom(int direction) {
    if (!details || !gameCaseEnabled()) return;
    if (direction) handOverLook();
    hands.zoom = direction;
    caseHurry(0);
    if (direction) automatic = false;
}
void gameCaseAuto() {
    automatic = true; motionAge = 0; hands = {};
#if CASE_BODY
    body.rest();
#endif
}
int gameCaseInteriorView(){return int(interior.view);}
bool gameCaseChoicesWait() {
#if CASE_BODY
    return interior.stays();
#else
    return false;
#endif
}
int gameCaseLidTaps() {
#if CASE_BODY
    return lidTaps;
#else
    return -1;
#endif
}
bool gameCaseShutting(){return details && interior.view==GameCaseInterior::View::Closed && interior.active();}
int gameCaseSelectedItem(){return interior.selected;}
unsigned gameCaseManualPages(){return manualPages;}
bool gameCaseNoManual(){return contentsId[0]&&!(contentsFlags&1);}
bool gameCaseItemAvailable(int item){item=item<0?interior.selected:item;return item>=0&&item<2&&contentsRead==ContentsBytes&&!contentsComing()&&(contentsFlags&(1u<<item));}
bool gameCaseCardHasFace(){return gameCaseItemAvailable(1)||fallbackReady;}
bool gameCaseContentsLoading(){return asset || !contentsId[0] || contentsComing();}
bool gameCaseItemSelectable(int item){return interior.selectable(item<0?interior.selected:item);}
bool gameCaseTake(){
#ifdef HOME_GUEST
    if (!details || !gameCaseEnabled()) return false;
    if (!store) { detailsOpenPending = true; return false; }
    if (!current.id[0]) return false;
#else
    if(!details||!gameCaseEnabled()||!current.id[0]||!store)return false;
#endif
    handOverLook();
    caseHurry(0);
    if(!interior.active()) {
        // The lid opens from the case as it is on screen: its turn above, and the
        // look's perk while it settles.
        caseOrigin.capture(yaw,-420+(automatic?sinLerp(motionAge*36)/56:0),
            RestLift+(automatic?sinLerp(motionAge*36)/8:0)+look.liftQ8()+carryBeat.liftQ8(),zoom,automatic,motionAge);
        look.perk=look.perkVel=0; carryBeat=NavObject::CarryBeat{};
        closedYaw=((yaw+16384)&32767)-16384;
    }
    if(interior.view==GameCaseInterior::View::Closed)hands={};
    const bool read=interior.take();
    if(interior.view==GameCaseInterior::View::Item && !interior.extraction) {
        held.pickUp();
#if CASE_BODY
        if(trayArt && trayArt->kept.valid && caseTrayWithout<0) interior.press();
#endif
    }
    return read;
}
#ifdef HOME_GUEST
bool gameCaseBack(){detailsOpenPending=false;handOverLook();hands={};return interior.back();}
#else
bool gameCaseBack(){handOverLook();hands={};return interior.back();}
#endif
bool gameCaseChoose(int item){return interior.choose(item);}
bool gameCaseCartridgeReady() {
    return details && interior.view==GameCaseInterior::View::Item && interior.selected==1
        && !cartridgeLaunch.active();
}
bool gameCaseCartridgeSettled() {return interior.extraction==4096;}
#ifdef COLD_TILES
SELDOM void gameCaseLidEnds() { lidAhead.drop(16); }
#endif
void gameCasePrepareLaunch() {
    handOverLook();
#if LID_AHEAD
    lidAhead.drop(8);
#endif
    cartridgeLaunch.begin(held.yaw,held.zoom,quickLaunch&&!quickMotion.withCase?10:0); hands={};
    if(navTrace()) { char note[100];snprintf(note,sizeof(note),"cartridge: begin at=%luVB extraction=%d hinge=%d",(unsigned long)vblankCount,interior.extraction,interior.hinge);navLogNote(note); }
}
#ifdef HOME_GUEST
// The cartridge the player holds in Details, for the scene that ends the other game: it turns square to the player at
// the scene's own size while its case goes, and stays in the hand.
bool gameCaseHoldSquare(int size) {
    if(!gameCaseCartridgeReady() || !gameCaseCartridgeSettled()) return false;
    gameCasePrepareLaunch(); cartridgeLaunch.inHand=size;
    return true;
}
bool gameCaseHeldSquare() {return cartridgeLaunch.inHand && cartridgeLaunch.frame==GameCartridgeLaunch::Align;}
#endif
void gameCaseLaunchReady() {cartridgeLaunch.ready();}
void gameCaseLaunchCancel() {cartridgeLaunch.cancel();}
bool gameCaseLaunchActive() {return cartridgeLaunch.active();}
bool gameCaseLaunchFinished() {return cartridgeLaunch.phase==GameCartridgeLaunch::Motion::Finished;}
bool gameCaseLaunchCommitted() {return cartridgeLaunch.phase==GameCartridgeLaunch::Motion::Finished || (cartridgeLaunch.phase==GameCartridgeLaunch::Motion::Inserting && cartridgeLaunch.frame>=GameCartridgeLaunch::Seat);}
bool gameCaseLaunchClick() {return cartridgeLaunch.takeClick();}
int gameCaseLaunchSlot() {return cartridgeLaunch.phase==GameCartridgeLaunch::Motion::Inserting && cartridgeLaunch.frame>GameCartridgeLaunch::Align ? quickLaunch&&quickMotion.withCase?2:1 : 0;}
bool gameCaseLaunchFromCase() {return quickLaunch && quickMotion.withCase;}

// The case, or what is left of it while it leaves, is on the stage: the stage's
// pixels are its composite's and it takes them away itself (its own motion, then
// one empty composite). drawGameCase() marks the whole stage as the "cover
// rectangle" (boxArtWidth 256), so a clearBoxArt() now puts the theme's picture
// over all of it in one frame, and the case's next composite brings it back
// smaller (console, second kit: "going away and then coming up again and then
// going away").
bool gameCaseOnStage() { return !details && !quickLaunch && (scale > 0 || current.id[0]); }
bool gameCaseEntered() { return scale > 0; }   // its artwork is whole and it is on its way in, or stands
// The box on the row and the box in Details are one box. Read again on the way in, it stood frozen until the page was up,
// was gone for some frames and came back (console, fifth kit: "frozen and then flashes out and back in").
bool gameCaseStandsHere() {
    return wanted && scale > 0 && !quickLaunch && !next.id[0] && selectedCase() && (caseSmall() || (!asset && !strcmp(attemptedId, current.id)));
}
bool gameCaseStandsWhole() {   // ... with its cover, and drawn
#if CASE_PAPER
    if (casePlain() || coverRuns >= 0 || frontWaits) return false;
#endif
    return gameCaseStandsHere() && scale == 4096 && exteriorRasterValid;
}
bool gameCaseHasStage() { return !quickLaunch && (scale > 0 || current.id[0]); }
// Promised is as good: its file is there and is read once the clip has gone (gameCaseBehindClip). Looked for on top, a cover kept it waiting in Home.
bool gameCaseReadAhead() { return details && wanted && !next.id[0] && selectedCase() && (promised || (!asset && !strcmp(attemptedId, current.id))); }
void gameCaseKeep() { if (current.id[0] && !next.id[0]) wanted = carryKept = true; }
// Details opened over a game's clip: its last picture stands while the box is read, and fades as the page comes up. Read
// after that, the box left the stage bare for most of a second. False: no such file, or the stage is another's.
// Opened before the clip was there, the stage is bare: then the file is read while the page comes up (loadStep, a piece a tick),
// and the page waits for none of it. Looked for once the page stood, the box came half a second after it.
// So too when the clip was only just coming in and the page is not on its way yet (`pageMoves`): read whole before it, the box kept
// both screens standing for eleven refreshes after the clip had gone again.
bool gameCaseBehindClip(bool pageMoves) {
    const bool bare = !gamePreviewLeaving();
    if (!strcmp(spoiledFile, navGameKey(CURPOS, Kept::Case))) return false;   // (none yet is "": gameCaseFromFile() says no to that itself)
    // This game's own case is on its way in on the row, or stands in plain paper while its cover is read: it goes on, here too. It was
    // held where it was until the page stood, came in after that, and got its cover last.
    if (bare && wanted && current.id[0] && !next.id[0] && !quickLaunch && !GameCaseDrawn::is(current.id) && selectedCase()) return gameCaseFromFile() && (boxArtLoaded = promised = true);
    if ((bare && (gamePreviewOwnsTopScreen() || navObjectOnStage())) || scale || current.id[0] || next.id[0] || asset || quickLaunch || GameCaseDrawn::is(selectedKey()) || !gameCaseFromFile()) return false;
    artChanged();
#if CASE_PAPER
    coverGone();   // left behind by the case before the clip: no tick has seen `next`
#endif
    memcpy(&current, &next, sizeof(Case)); next.id[0] = attemptedId[0] = 0;
    look = NavObject::Look{}; carryBeat = NavObject::CarryBeat{};
    bodyAnew(); yaw = CaseRestYaw; automatic = true; motionAge = 0; zoom = 4096; velocity = 0; hands = {};
    interior.reset(); settle = {}; caseOrigin.clear(); contentsId[0] = 0;
    boxArtLoaded = promised = true;
#if CASE_PAPER && defined(CLIP_FADES)
    // The clip goes to where this box will stand, and waits there for its cover (caseComes). Its own picture is the front of a box that has none.
    if (!bare && clipFadeFront(current.pixels)) { CasePlain::pictured(paper, current.pixels); current.flags = 7 | Plain; pageFirst = false; return true; }
    if (details && !navObjectOnStage()) { paperLaid(); current.flags = 7 | Plain; pageFirst = false; return true; }      // no clip: plain paper, as on the row
#endif
    const bool whole = !bare && pageMoves;
    pageFirst = CASE_HOME && !whole;
    for (int i = 0; whole && i < 20 && (asset || strcmp(attemptedId, current.id)); ++i) loadStep();
    return true;
}
#if NAV_BURST
// The outline of the case as it was last drawn at rest. (The layer's own, topBoxShape, is not there after a case came in by its own movement until something
// draws it anew, and nothing does while a file is being put away.)
bool gameCaseShape(TopBoxShape &s) {
#if CASE_BODY
    if (!current.id[0] || scale != 4096 || !caseStraight || details || quickLaunch || gamePreviewOwnsTopScreen()) return false;
    s = {caseSolidLeft, caseSolidRight, Width, 0, Height, 0, 0, Width, 0, Height};
    for (int y = 0; y < Height; ++y) if (caseSolidLeft[y] < caseSolidRight[y]) {
        s.x0 = std::min<int>(s.x0, caseSolidLeft[y]); s.x1 = std::max<int>(s.x1, caseSolidRight[y]); s.y0 = std::min(s.y0, y); s.y1 = y + 1; }
    return s.x0 < s.x1;
#else
    return false;
#endif
}
#endif
#ifndef HOME_GUEST
// A game is lifted whose clip had the upper screen: its box comes up there and answers the carry, as where there are no clips. (The
// stage stood empty for as long as the game was in the hand, and there was nothing to be seen of it when it was deleted.)
static char handWaits[NavGameIdentity::KeySize];   // the game in the hand, while the case before it is still on its way out or flies in pieces: its own comes right after
void gameCaseInHand() {
    handWaits[0] = 0;
    carryKept = true;                             // (asked first: without it no case is wanted here)
    if (gameCaseBehindClip()) { promised = pageFirst = false; wanted = true; selectedVb = vblankCount; return; }
    carryKept = false;
    if (navBurstOnStage() || gameCaseLeaving()) snprintf(handWaits, sizeof(handWaits), "%s", selectedKey());
}
// Where the thing on the stage is, is kept with every picture of it (topBox.h), but not with the one it lands with. Asked for now, it is there two refreshes on.
void gameCaseOutline() {
    TopBoxShape s; if (topBoxShape(s)) return;
    exteriorRasterValid = false; ThemeTextures::stageMoved(); navObjectRepaint();
}
#endif
// An artwork file counts only whole: one cut short is no box, and was a black one in the question.
bool gameCaseFileWhole(const char *id) {
    char path[96]; GameCaseDrawn::path(path, sizeof(path), id);
    struct stat there;
    return stat(path, &there) == 0 && there.st_size == (off_t)(32 + StagingBytes);
}
#ifdef HOME_GUEST
// The question that ends the held game: that game's box, whichever tile asks. The one that stands stays; else it comes
// in from its artwork file. False: this game has no such file, and nothing changes.
bool gameCaseShowHeld(const char *id) {
    if (details || quickLaunch || !id || !id[0]) return false;
    if (strcmp(current.id, id)) {
        if (!gameCaseFileWhole(id)) return false;
        snprintf(next.id, sizeof(next.id), "%s", id); next.flags = 1; memset(next.pixels, 0, sizeof(next.pixels));
        const bool stands = current.id[0] && scale > 0;
        if (stands) { closeAsset(); attemptedId[0] = 0; }   // its own art may still have been on its way
        swapTo(stands ? Swap::Reads : Swap::No);
    } else { next.id[0] = 0; swapTo(Swap::No); }
    snprintf(heldShown, sizeof(heldShown), "%s", id);
    wanted = true; selectedVb = vblankCount;
    return true;
}
// The same for a game without that file, once its box is made (homeEnding.cpp): of its cover picture, which is a front
// alone, or drawn whole.
void gameCaseShowHeldMade(const char *id, const u16 *pixels, bool whole) {
    if (details || quickLaunch || !id[0]) return;
    if (strcmp(current.id, id)) {
        snprintf(next.id, sizeof(next.id), "%s", id); next.flags = whole ? 7 : 1;
        memcpy(next.pixels, pixels, (whole ? TexturePixels : FacePixels) * sizeof(u16));
        swapTo(Swap::Whole); swapGood = whole;
    } else { next.id[0] = 0; swapTo(Swap::No); }
    snprintf(heldShown, sizeof(heldShown), "%s", id);
    wanted = true; selectedVb = vblankCount;
}
#if NAV_HELD_CARD
// Details of the held game, whose picture stands: its box is read behind that. Read once the picture had gone, the stage
// stood bare for a second. False: this game has no artwork file, or the stage is not the picture's; it comes as any other.
bool gameCaseBehindHeld() {
    const char *id = selectedKey();
    if (!*id || !navHeldOnStage() || scale || (current.id[0] && strcmp(current.id, id))) return false;
    if (!gameCaseRecall(id)) {
        if (!gameCaseShowHeld(id)) return false;
        heldShown[0] = 0;
#if CASE_PAPER
        coverGone();   // of a case that was left while its cover ran: no tick has seen `next`
#endif
        if (next.id[0]) { artChanged(); memcpy(&current, &next, sizeof(Case)); next.id[0] = 0; }
        attemptedId[0] = 0;
    }
    look = NavObject::Look{}; carryBeat = NavObject::CarryBeat{};
    bodyAnew(); yaw = CaseRestYaw; automatic = true; motionAge = 0; zoom = 4096; velocity = 0; hands = {};
    interior.reset(); settle = {}; caseOrigin.clear(); contentsId[0] = 0;
    boxArtLoaded = behindHeld = true; behindAny = false; behindVb = vblankCount;
    // Under 100 KB, a few frames: now, before the page's text is laid out, in which nothing here moves.
    for (int i = 0; i < 20 && (asset || strcmp(attemptedId, current.id)); ++i) loadStep(true);
    return true;
}
// The same for a game without an artwork file: the page looks for its box as for any other's, and the picture stands until
// its cover picture is decoded or its box is drawn (over a second of bare stage), or there turns out to be neither.
bool gameCaseAnyBehindHeld() {
    if (!navHeldOnStage() || scale || quickLaunch) return false;
    boxArtLoaded = false; behindHeld = behindAny = true; behindVb = vblankCount;
    return true;
}
bool gameCaseHeldWaits() { return behindHeld; }
#endif
#endif
#if defined(HOME_GUEST) || QUICK_SWAP
// The closing scene has ended on this box where it rests, and Home stays: from this picture on it is the row's own box, with
// the artwork the scene had. False: another tile is selected, and the box stands until that one's own is whole.
bool gameCaseStandsFrom(const char *id, const u16 *pixels, bool whole) {
    if (details || quickLaunch || !id[0]) return false;
#if CASE_PAPER
    coverGone();   // of a case that was left while its cover ran: no tick has seen `next`
#endif
    closeAsset(); artChanged();
    if (current.pixels != pixels) memcpy(current.pixels, pixels, (whole ? TexturePixels : FacePixels) * sizeof(u16));
    snprintf(current.id, sizeof(current.id), "%s", id); snprintf(attemptedId, sizeof(attemptedId), "%s", id);
    current.flags = whole ? 7 : 1; next.id[0] = heldShown[0] = 0;
    bodyAnew(); yaw = CaseRestYaw; automatic = true; motionAge = 0; zoom = scale = 4096; velocity = 0; hands = {};
    look = NavObject::Look{}; carryBeat = NavObject::CarryBeat{}; interior.reset(); settle = {}; caseOrigin.clear(); contentsId[0] = 0;
#if CASE_BODY
    comes = Comes::No;
#endif
    lifted = carryKept = false; wanted = boxArtLoaded = true; selectedVb = vblankCount;
    swapTo(selectedCase() ? Swap::No : Swap::Waits);
    return swaps == Swap::No;
}
#endif
#ifdef HOME_GUEST
// The question was taken back over another game's tile: what stands there for the held game, its picture or its box, stays until
// this tile's own is whole. This tile's own is still there: it stays.
void gameCaseHeldMakesWay() {
    heldShown[0] = next.id[0] = 0; swapTo(Swap::No);
    if (navHeldOnStage()) { swapTo(Swap::Waits); return; }
    navObjectRelease();
    if (!current.id[0] || scale <= 0) { gameCaseLeave(); return; }
    wanted = true;
    if (!selectedCase()) swapTo(Swap::Waits);
}
bool gameCaseSwaps() { return swapHolds(); }
bool gameCaseWanted() { return wanted; }
// Nor is the selected tile's own box drawn on while the question has the stage: done, it took it from the held game's.
void gameCaseDrawnDrop() { awaited[0] = 0; }
void gameCaseHeldStays() { heldShown[0] = 0; }   // the question is over, on this game's own tile
// The case of the game whose artwork was the last one read, and is still here whole (a picture's card stood for the
// game since): it may come in again at once. False: another game's, or only a cover's; it is read anew.
bool gameCaseRecall(const char *id) {
    if (details || quickLaunch || !id || !id[0] || next.id[0] || asset || strcmp(attemptedId, id) || !(current.flags & 6)
        || (current.id[0] && strcmp(current.id, id))) return false;
    snprintf(current.id, sizeof(current.id), "%s", id);
    wanted = true;
    return true;
}
#endif
// A case that stands comes in anew, its cover to the front.
void gameCaseEnterAgain() {
    if (!wanted || !gameCaseEntered() || details || quickLaunch) return;
    bodyAnew(); yaw = CaseRestYaw; automatic = true; motionAge = 0; zoom = 4096; scale = 1; velocity = 0; hands = {};
    look = NavObject::Look{}; carryBeat = NavObject::CarryBeat{}; exteriorRasterValid = false;
}
namespace {
char viewKey[2][NavGameIdentity::KeySize];
const char *keyInView(int slot) {
    const char *key = navGameKey(slot, Kept::Case);
    if (!key || !*key) key = GameCaseDrawn::keyFor(slot);
    return key ? key : "";
}
}
void gameCaseViewRests(int view, int slot) {
    snprintf(viewKey[view & 1], sizeof(viewKey[0]), "%s", keyInView(slot));
}
bool gameCaseStaysAcross() {
    if (navRowMoves() || !viewKey[0][0] || strcmp(viewKey[0], viewKey[1]) || strcmp(viewKey[0], keyInView(CURPOS))) return false;   // (just stepped: the names are the tile's before)
    return wanted && scale > 0 && !lifted && !next.id[0] && !details && !quickLaunch
        && selectedCase() && !gamePreviewOwnsTopScreen() && !ThemeTextures::bgSubLocked();
}
void gameCaseStayAcross() { carryKept = across = true; }
#if CASE_COVERS
bool gameCaseRowOnly() { return rowCase; }
static bool rowHasCases() { return gameCaseAvailable() && navLibraryEnabled() && ms().showBoxArt && !ms().macroMode && (ms().gamePreview || navLibraryCaseArt()); }
bool gameCaseRowCovers() { return RowCovers::on() && rowHasCases(); }
// Once a pass of the row, whether a case stands there or a clip plays. True: the card was used.
bool gameCaseCoversStep() {
    static int at = -1, way = 1; static unsigned page = 0;
    if (!coverTile) coverTile.reset(new (std::nothrow) CoverTile[40]());
    // Another page: a row begins to the right, whichever way the last one went; and its names are asked for again while it rests. What the menu knows of
    // them it forgets with the page: asked for first by the step itself they were guesses, and the box came drawn with its cover in hand.
    if (const unsigned now = navPageNow(); now != page) { page = now; at = CURPOS + PAGENUM * 40; way = 1; coversStoodVb = vblankCount; for (int i = 0; coverTile && i < 40; ++i) coverTile[i].same = false; }
    if (const int is = CURPOS + PAGENUM * 40; is != at) { way = is > at ? 1 : -1; at = is; coversStoodVb = vblankCount; }
    RowCovers::polls();
    static int tile = 0; if (!navRowMoves()) tileOf(tile = (tile + 1) % 40);      // the drawn boxes of the whole page, one a pass: no card
    if (details || quickLaunch || !rowHasCases() || cardRunBusy() || navHeldMoves()) return false;
    // Who the games are comes first, for the frame's neighbours, and for the rest of the page while no cover is on its way: a held run reaches
    // the page's end sooner than it could be asked for on the way.
    const auto names = [](int reach) { return !gamePreviewBusy() && !gameSfxPriming() && !navInputPending() && !navObjectFolderOpens() && navGameNamesAhead(CURPOS, way, reach, navRowMoves() ? 1500 : 6000); };
    if (RowCovers::on() && coverMissing()) coversStep(way);
    if (cardRunBusy()) return false;
    // A name and a cover in one pass: in turns, each step of a row that ran into tiles not asked for yet had its name, and only every other one its cover.
    const bool asked = names(4);
    if (RowCovers::on()) coversStep(way);
    if (asked) return true;
    if (!cardRunBusy() && names(39)) return true;
    return vblankCount - coversStoodVb >= 24 && !navInputPending() && !gamePreviewBusy() && !gameSfxPriming() && RowCovers::opens();
}
#if !CASE_ROW || defined(HOME_GUEST)
bool gameCaseCoversMake() { return false; }                     // Home makes none: beside a waiting game nothing is written
#else
// What the file lacks is made: the games round the frame first, then the rest of the page, one question a pass. Only where a write is in nobody's way.
extern u16 *colorTable;
bool gameCaseCoversMake() {
    constexpr u64 Leave = 64 << 20;                            // of the card's room: a game's save needs some, and so does everybody else
    if (details || quickLaunch || !rowHasCases() || vblankCount - coversStoodVb < 60 || gameCaseArrives()) return false;
    static int next = 0; static unsigned turn = 0; static char flatOf[NavGameIdentity::KeySize];   // whose flat cover is being decoded (coverLoad.h), and which load that is
    static int flatSlot = 0; static u8 flatAt = 0;             // where that game is, and which of its places it was
    const auto makes = [](const char *key) { char path[96]; GameCaseDrawn::path(path, sizeof path, key); const GameCaseSways on(RowCovers::makesOnCard()); return RowCovers::makes(key, path, coversRoom()); };
    if (RowCovers::making()) return makes("");
    if (flatOf[0]) {
        CoverPixels image; unsigned w = 0, h = 0;
        if (coverLoadTurn() != turn) {                         // the row's own came in between: this one is begun again later
            if (CoverTile *const was = tileOf(flatSlot); was && !strcmp(was->key, flatOf)) was->flat = flatAt;
            flatOf[0] = 0; return false;
        }
        const CoverLoad is = coverLoadStep(); if (is == CoverLoad::Busy) return true;
        if (is == CoverLoad::Ready && coverLoadTake(image, w, h) && w && h && w <= 256 && h <= 192 && image.size() >= size_t(w) * h * 4)
            if (std::unique_ptr<u16[]> front{new (std::nothrow) u16[FacePixels]}) {
                for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) {
                    const unsigned char *const p = image.data() + ((y * h / 128) * w + x * w / 128) * 4; const u16 v = p[0] >> 3 | p[1] >> 3 << 5 | p[2] >> 3 << 10;
                    front[y * 128 + x] = 0x8000 | (colorTable ? colorTable[v] : v);
                }
                RowCovers::makesFlat(flatOf, front.get(), coversRoom());
            }
        coverLoadCancel(); flatOf[0] = 0; return true;
    }
    bool asks = false; const int slot = (CURPOS + next) % 40; coverKey(slot, asks); if (asks) return true;
    CoverTile *const t = coverTile && rideTo(slot) && coverTile[slot].known ? &coverTile[slot] : nullptr;
    const auto room = [] { struct statvfs card; return !statvfs("sd:/", &card) && u64(card.f_bfree) * card.f_bsize >= Leave; };
    if (t && RowCovers::lacks(t->key)) return room() && makes(t->key);
    if (t && t->flat < 3 && RowCovers::wantsFlat(t->key)) {
        if (navFlatCoverComes()) return false;                 // (else the selected game got this one's cover)
        flatSlot = slot; flatAt = t->flat;
        const std::string path = navFlatCover(slot, t->flat++); if (path.empty()) return false;
        if (struct stat there; stat(path.c_str(), &there) || !room()) return true;
        t->flat = 3; coverLoadStart(path.c_str(), nullptr, 0); turn = coverLoadTurn(); strcpy(flatOf, t->key); return true;
    }
    if (t) {                                                   // its own came later: that is the one now. Else the drawn box, once there is one
        if (RowCovers::inFile(t->key)) t->box[0] = 0;
        else if (const char *const box = GameCaseDrawn::keyFor(slot); *box && GameCaseDrawn::ready(slot) && !GameCaseDrawn::inHand(box)) {   // (in hand: not on the card yet)
            strcpy(t->box, box); if (RowCovers::lacks(t->box)) return room() && makes(t->box);
        }
    }
    next = (next + 1) % 40; return false;
}
#endif
void gameCaseCoversGive() { RowCovers::drop(); }
bool gameCaseHasRowCover() { return caseSmall() && !(current.flags & OfFlat) && wanted && !next.id[0] && selectedCase(); }
bool gameCaseRidesEarly(int way) { return !gamePreviewOwnsTopScreen() && rideFrom == CURPOS && (rideMay & (way > 0 ? 1 : 2)) && vblankCount - selectedVb < RideWithin; }
// CURPOS is the next tile's already.
bool gameCaseRides(int way) {
    if (rideFrom != CURPOS - way || !(rideMay & (way > 0 ? 1 : 2)) || vblankCount - selectedVb >= RideWithin || topBoxOut() || gamePreviewOwnsTopScreen()) return false;
    rideStarves = rides != 0;
    rides = way; selectedVb = vblankCount; carryKept = false; rideLook();
    return true;
}
void gameCaseStepped(bool quick) {
    // A fast step can ask the previous box to travel to this tile before
    // Browse has identified its picture. Give the photograph the stage.
    if (printTile()) {
        if (rides || wanted) gameCaseLeave(true, rides);
        return;
    }
    quickSteps = quick ? quickSteps + 1 : 0;
    if (quick && !rides && !gameCaseTakesCover()) rowCase = rowCaseMay();
    if (!rideStarves && !(quick && gameCaseComesWithStep())) return;
    rideStarves = false; stepTurn = true; gameCaseTick(); stepTurn = false;
}
bool gameCaseStepIsQuick() { return vblankCount - selectedVb < RideWithin; }
#else
bool gameCaseRidesEarly(int) { return false; }
bool gameCaseRides(int) { return false; }
void gameCaseStepped(bool) {}
bool gameCaseRowOnly() { return false; }
bool gameCaseRowCovers() { return false; }
bool gameCaseCoversStep() { return false; }
void gameCaseCoversGive() {}
bool gameCaseCoversMake() { return false; }
bool gameCaseHasRowCover() { return false; }
bool gameCaseStepIsQuick() { return false; }
#endif
bool gameCaseLeaving() { return !wanted && !details && !quickLaunch && scale > 0; }
// A closed case is on its way in, or its artwork is still being read or running over it: the card's writers wait (fileBrowse.cpp).
bool gameCaseArrives() {
#if CASE_PAPER
    if (comes != Comes::No || coverRuns >= 0) return wanted && !details && !quickLaunch;
#endif
    return wanted && !details && !quickLaunch && (scale != 4096 || asset);
}
#ifndef HOME_GUEST
// It is on its way in or out.
bool gameCaseMoves() {
#if CASE_BODY
    if (comes != Comes::No) return true;
#endif
    return lifted || gameCaseLeaving() || topBoxBusy() || topBoxOut();
}
// Another theme has put its picture on the stage (themeLive.cpp). What stood there stands there again: its backdrop is made in one
// go, the next pass draws it whole. A case that is only a picture still (covers are flat, and Details has just closed) is let go:
// it would take the cover and never be drawn.
void gameCaseThemeCame() {
    if (carryKept && (!ms().gamePreview || gamePreviewCaseFallback())) carryKept = false;
    if (!gameCaseEnabled()) {
        wanted = false; closeAsset();
        scale = velocity = 0; current.id[0] = next.id[0] = 0; look = NavObject::Look{}; carryBeat = NavObject::CarryBeat{};
    }
    exteriorRasterValid = false;
    if (!scale && !navObjectOnStage()) return;
    memset(alpha, 0, sizeof(alpha)); exteriorAlpha = StageGround::Rect{}; exteriorAlphaHeld = true; trayCache.arenaChanged();
    for (int i = 0; i < 12 && !tex().gameCaseBackdropReady(); ++i) if (!tex().drawGameCase(frame, alpha, 4096)) break;
    navObjectRepaint();
}
#endif
// The selection moved on AGAIN while the case was still leaving for the step
// before: the rest of the leave is not played (each of its composites holds the
// loop for several frames on a console, under presses that are still coming).
// The next tick ends it: nothing of the case, one empty composite.
void gameCaseLeaveNow() {
    if (!gameCaseLeaving()) return;
    scale = 1; velocity = 0;
}
// The start of a game: the box that stands can be taken off the stage as it is; it is on its way; or, where it can not (no layer, no memory), its place is laid bare.
bool gameCaseMayGo() { return !current.id[0] || !scale || lifted || (exteriorRasterValid && scale == 4096 && !velocity); }
bool gameCaseGoes() { return !current.id[0] || !scale || lifted; }
void gameCaseLeaveSoon() { scale = 1; velocity = 0; for (int i = 0; i < 8 && current.id[0]; ++i) { gameCaseTick(); swiWaitForVBlank(); } }
void gameCaseGone() { exteriorRasterValid = false; gameCaseLeave(); gameCaseLeaveNow(); }   // (what is not valid is not lifted onto the layer that takes it away)
#ifdef HOME_GUEST
// Nobody sees the stage (a hidden visit, homeBoxStand): the case's steps are made, its pictures are not.
void gameCaseUnseen(bool on) { unseen = on; }
// There: the selected game's box from its artwork file, whole and at once, with no cover looked for first (the file takes a
// cover's place anyway, loadStep). False: it has no such file, or not a good one: a cover is looked for as on the row.
bool gameCaseFromFileNow() {
    if (asset || current.id[0] || !gameCaseFromFile()) return false;
    artChanged();
#if CASE_PAPER
    coverGone();   // of a case that was left while its cover ran: no tick has seen `next`
#endif
    memcpy(&current, &next, sizeof(Case)); next.id[0] = attemptedId[0] = 0;
    boxArtLoaded = true;
    const u32 without = artRevision;
    for (int i = 0; i < 20 && (asset || strcmp(attemptedId, current.id)); ++i) loadStep(true);
    if (artRevision != without) return true;
    boxArtLoaded = wanted = false; current.id[0] = attemptedId[0] = 0;
    return false;
}
// Another object takes the whole stage in its next paint: the case is off it at once, with no composite of its own.
// (While any of it is left the tick sends every other object away and waits for that one's leaving to be over.)
void gameCaseGiveStage() {
    if (details || quickLaunch) return;
    gameCaseLeave();
    awaited[0] = 0;   // nor is its box drawn on beside that object: done, it would take the stage from it
    prepareCover();   // artwork half read is read again when it is next wanted
    scale = velocity = 0; current.id[0] = next.id[0] = 0;
    look = NavObject::Look{}; carryBeat = NavObject::CarryBeat{};
    exteriorRasterValid = exteriorAlphaHeld = false; trayCache.arenaChanged();
}
#endif
#ifdef HOME_GUEST_HW
extern void bgOperations(bool);
extern const u16 *homeMenuOpenPicture();
// It slid in from the side, onto a stage the box had left from one picture to the next.
void gameCaseToHeld() {
    for (int i = 0; i <= ClipOnto::Melts && clipFadeBusy() && !clipFadeWaits(); ++i) bgOperations(true);      // on its way to the box still
    toHeld = true;
    gameCaseSetDetails(false); gameCaseGiveStage(); boxArtLoaded = false;
    toHeld = clipFadeStage(true);
    memset(alpha, 0, sizeof(alpha)); ThemeTextures::stageMoved();
    navHeldLand(homeMenuOpenPicture(), true);
}
#endif
// Would gameCaseFront() take the selected row's cover? (Its own admission, without the pixels.)
bool gameCaseTakesCover() {
    if (!gameCaseEnabled() || !gameCaseBrowsingEligible()) return false;
    return *selectedKey();
}
bool gameCaseSlidesIn() {
#if CASE_ASIDE
    return aside.on && !aside.leaves && !details && !quickLaunch && vblankCount - steppedVb < 60;   // (never for good)
#else
    return false;
#endif
}
bool gameCaseComesWithStep() {
#if CASE_COVERS
#ifdef HOME_GUEST
    if (homePictured()) return false;                 // that one's picture is not the row's
#endif
    return !details && !quickLaunch && ((comesSide && !wanted) || comes == Comes::Clears || rides) && (gameCaseTakesCover() || bareComes());
#else
    return false;
#endif
}
bool gameCaseFront(const u16 *a, const u16 *b, int width, int height) {
    if (!gameCaseEnabled() || !gameCaseBrowsingEligible() || !a || width < 1 || height < 1) return false;
    const char *id = selectedKey();
    if (!*id) return false;
    wanted = true;
#if CASE_PAPER
    const bool without = !strcmp(current.id, id) && casePlain();   // it stands in plain paper: this cover is for the case that no artwork file is there
    if (without && (coverRuns >= 0 || asset || frontWaits)) { next.id[0] = 0; return true; }
#else
    constexpr bool without = false;
#endif
#if CASE_COVERS
    const bool same = !strcmp(current.id, id) && caseSmall() && (current.flags & OfFlat);   // it stands in the row's picture of this cover
#else
    constexpr bool same = false;
#endif
    if (!strcmp(current.id, id) && !without && !same) { next.id[0] = 0; return true; }
    if (!same && !strcmp(next.id, id)) return true;
    if (!without) strcpy(next.id, id); next.flags = 1;
    for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) {
        const int sx = x * width / 128, sy = y * height / 128, source = sy * width + sx;
        next.pixels[y * 128 + x] = b && ((source + sy) & 1) ? b[source] : a[source];
    }
#if CASE_COVERS
    if (same) {
        if (RowCovers::flatSeen(id, next.pixels) && coverTile && CURPOS >= 0 && CURPOS < 40) coverTile[CURPOS].flat = 0;
        memcpy(current.pixels, next.pixels, FacePixels * sizeof(u16)); current.flags = 1; next.id[0] = 0; artChanged(); return true;
    }
#endif
#if CASE_PAPER
    if (without) { next.id[0] = 0; frontWaits = true; return true; }
#endif
    selectedVb = vblankCount;
    return true;
}

bool gameCaseFromFile() {
    if (!gameCaseTakesCover()) return false;
    const char *id = selectedKey();
#if CASE_PAPER
    const bool plain = !strcmp(current.id, id) && casePlain();   // then it is asked whether there is a file at all
    if (plain && (coverRuns >= 0 || frontWaits)) { next.id[0] = 0; return wanted = true; }
#else
    constexpr bool plain = false;
#endif
    if (!strcmp(current.id, id) && !plain) next.id[0] = 0;
    else if (strcmp(next.id, id)) {
        char path[96]; NavGameIdentity::keptPath(path, sizeof(path), ms().secondaryDevice ? "fat" : "sd", "caseart", id, ".bin");
        struct stat there;
        if (stat(path, &there) != 0 || there.st_size != (off_t)(32 + StagingBytes)) return false;   // whole, or there is nothing to show
        if (plain) { next.id[0] = 0; return wanted = true; }
        strcpy(next.id, id); next.flags = 1; memset(next.pixels, 0, sizeof(next.pixels));
        selectedVb = vblankCount;
    }
    wanted = true;
    return true;
}

// A program without any art has a box drawn from its icon and title (gameCaseDrawn.h).
static bool drawnWanted() {
    return !printTile() && gameCaseAvailable() && navLibraryEnabled() && ms().showBoxArt && !ms().macroMode && (details || ms().gamePreview || navLibraryCaseArt());
}
bool gameCaseDrawnWanted() { return drawnWanted(); }
bool gameCaseMadeOfBeside() { return CURPOS >= 0 && CURPOS < 40 && isHomebrew[CURPOS] && gameCaseEnabled() && drawnWanted() && *GameCaseDrawn::keyFor(CURPOS); }
bool gameCaseDrawnReady() {
    if (!drawnWanted()) return false;
    return (GameCaseDrawn::is(current.id) && (current.flags & 6) && current.flags < 8 && selectedCase()) || GameCaseDrawn::ready(CURPOS);   // (8: only its paper, casePlain)
}
#ifdef HOME_GUEST
void GameCaseDrawn::drop() {
    forget(keyFor(CURPOS));
#if CASE_AHEAD
    aheadGoes(); aheadRests = selectedVb;
#endif
}
#endif
bool gameCaseBare() {
#if CASE_PAPER
    const char *id = GameCaseDrawn::keyFor(CURPOS);
    if (!*id || !drawnWanted()) return false;
    if (wanted && !strcmp(current.id, id)) return gameCaseEnabled();
    if (!wanted && bareVb != selectedVb) bareKey[0] = 0;   // that was for another step
#if CASE_HOME
    if (homePictured() || (unseen && homeMenuPausedSelection())) return false;   // no paper comes there (nextComes)
#endif
    if (wanted || details || quickLaunch || heapFreeBytes() < (70 + 45 + 100) * 1024) return false;   // (drawn at all: gameCaseDrawn)
    if (!comesSide && (gameCaseDrawnReady() || !upMay())) return false;                            // up over the hinge it comes whole, if it is there
    // Soon after the step or not at all: later its icon's block stands, and that stays until the box is drawn. While its clip is looked for, nothing does, as with a game.
    const bool soon = vblankCount - (comesSide ? selectedVb : upVb) < 40;   // (nothing is wanted yet: that is the step)
    if (gamePreviewSuppressCover()) return soon;
    if (!gameCaseEnabled() || (!soon && strcmp(bareKey, id))) return false;
    strcpy(bareKey, id); bareVb = selectedVb; return true;
#else
    return false;
#endif
}
// A game without any art: plain paper stands for it, or comes with this step, while its box is drawn. Else its icon's block does (fileBrowse).
bool gameCasePaperComes() {
#if CASE_HOME
    if (homePictured() || (unseen && homeMenuPausedSelection())) return false;   // nor there
#endif
#if CASE_PAPER
    return !details && !quickLaunch && gameCaseTakesCover() && (wanted ? casePlain() && selectedCase() : comesSide || (gameCaseDrawnAwaited() && upMay()));
#else
    return false;
#endif
}
#ifndef HOME_GUEST
// Its box is being drawn, or will be: the stage stays free for it. The icon's block stood there first after every start, and the box took its place a second later
// (only ever the box). The block is for what gets none: no room, or it could not be drawn (noBox). While its clip is looked for, nothing stands there either.
static char noBox[GameCaseDrawn::KeySize] = {};
bool gameCaseBoxComes() {
    const char *const id = GameCaseDrawn::keyFor(CURPOS);
    return *id && (gameCaseEnabled() || gamePreviewSuppressCover()) && drawnWanted() && !details && !quickLaunch && strcmp(noBox, id) && (gameCaseDrawnAwaited() || GameCaseDrawn::begun(id) || heapFreeBytes() >= BoxRoom);
}
#endif
bool gameCaseDrawnAwaited() { return awaited[0] && !strcmp(awaited, GameCaseDrawn::keyFor(CURPOS)); }
bool gameCaseDrawn() {
    awaited[0] = 0;
    if (!gameCaseEnabled() || !drawnWanted()) return false;
    const char *id = GameCaseDrawn::keyFor(CURPOS);
    if (!*id) return false;
    if (!gameCaseDrawnReady()) {
        if (heapFreeBytes() >= BoxRoom) strcpy(awaited, id);
        return false;
    }
    if (!strcmp(current.id, id)) next.id[0] = 0;
    else if (strcmp(next.id, id)) {
        strcpy(next.id, id); next.flags = 1; memset(next.pixels, 0, sizeof(next.pixels));
        selectedVb = vblankCount;
    }
    wanted = true;
    return true;
}
// The back of a box that stands with its front already.
static void backStep() {
#if CASE_PAPER
    if (!frontOnly[0]) return;
    if (strcmp(frontOnly, current.id) || (casePlain() && coverRuns < 0)) { frontOnly[0] = 0; return; }
    if (!wanted || next.id[0] || !selectedCase()) return;   // it slides out, or becomes another's; the row may still come back to it
    const bool free = !(cardRunBusy() || gamePreviewBusy() || gameSfxPriming() || navInputPending() || navBrowseWorks());
    if (GameCaseDrawn::frontAlone(frontOnly)) {
        if (comes != Comes::No) return;   // it comes in with the front that was in hand: first that
#if CASE_ASIDE
        if (aside.on) return;
#endif
        if (free) { GameCaseDrawn::goesOn(12000); cardVb = vblankCount; }
        return;
    }
    if (const u16 *const box = GameCaseDrawn::inHand(frontOnly)) {
        memcpy((coverRuns >= 0 ? next.pixels : current.pixels) + FacePixels, box + FacePixels, FacePixels * sizeof(u16));
        if (coverRuns < 0) artChanged();
        GameCaseDrawn::taken();
    }
    // Made while the row was elsewhere: written already, then it is read; or given up for another's, then it is made again.
    else if (GameCaseDrawn::ready(CURPOS)) { attemptedId[0] = 0; strcpy(readsAgain, frontOnly); }
    else if (!free) return;
    else { const auto now = GameCaseDrawn::draw(CURPOS, 12000); cardVb = vblankCount; if (now != GameCaseDrawn::Draw::No) return; }
    frontOnly[0] = 0;
#endif
}
// A few rows a tick while nothing else needs the card and no press waits; whole, it takes the object's place.
#ifdef HOME_GUEST
// One piece of the next box a pass, while the last one stands.
static void swapStep() {
    if (swaps == Swap::No) return;
    if (details || quickLaunch) { swapTo(Swap::No); return; }
    const bool held = navHeldOnStage();
    if (swaps != Swap::Whole && !held && (!current.id[0] || scale <= 0)) { swapTo(Swap::No); return; }
    if (swaps == Swap::Waits) {
        if (wanted && next.id[0]) { closeAsset(); swapTo(Swap::Reads); }
        else if (held ? navHeldLeaves() : navObjectWanted()) { if (held) swapTo(Swap::No); else gameCaseLeave(); return; }   // a folder's or a program's own comes
        // (A clip that is only being looked for sends no paused picture away: it stays until the clip has the screen, or there is none and the box comes.)
        else if ((gamePreviewSuppressCover() && (!held || gamePreviewOwnsTopScreen())) || vblankCount - swapVb > 150) { if (held) navObjectRelease(); gameCaseLeave(); return; }
        else return;
    }
    if (swaps != Swap::Reads) return;
    if (!next.id[0]) { swapTo(Swap::Waits); return; }
    if (cardRunBusy() || gamePreviewBusy() || gameSfxPriming()) return;
    if (!swapFile) {
        if (const u16 *drawn = GameCaseDrawn::inHand(next.id)) { memcpy(next.pixels, drawn, StagingBytes); next.flags = 7; const bool half = GameCaseDrawn::frontAlone(next.id); GameCaseDrawn::taken(); swapTo(Swap::Whole); swapGood = true; swapHalf = half; return; }
        cardVb = vblankCount;
        char path[96]; GameCaseDrawn::path(path, sizeof(path), next.id);
        struct stat there; unsigned char header[32];
        if (stat(path, &there) == 0 && there.st_size == off_t(32 + StagingBytes)) swapFile = fopen(path, "rb");
        if (swapFile) setvbuf(swapFile, nullptr, _IONBF, 0);
        if (!swapFile || !artHeader(header, next.id, swapFile)) { swapTo(Swap::Whole); return; }   // it has its cover alone, or comes as any other
        next.flags = header[5]; return;
    }
    cardVb = vblankCount;
    const size_t bytes = std::min<size_t>(16384, StagingBytes - swapRead);
    if (fread(reinterpret_cast<u8 *>(next.pixels) + swapRead, 1, bytes, swapFile) != bytes) { swapTo(Swap::Whole); return; }
    if ((swapRead += bytes) == StagingBytes) { swapTo(Swap::Whole); swapGood = true; }
}
#endif
static void drawnStep() {
    backStep();
    if (cardRunBusy() || gamePreviewBusy() || gameSfxPriming() || navInputPending()) return;
#if CASE_PAPER
    // A folder was opened on a program: until it is known that no clip comes, nothing stands there and nobody draws. Its box is begun then.
    if (!awaited[0] && !comesSide && upFor == selectedVb && vblankCount - upVb < 40 && !wanted && !details && !unseen && !navTransitionActive() && !navTransitionHolding()) { GameCaseDrawn::draw(CURPOS, 12000); cardVb = vblankCount; return; }
#endif
    if (!awaited[0]) return;
    if (!gameCaseDrawnAwaited()) { awaited[0] = 0; return; }
    if (unseen) return;   // Home's hidden visit, while the game waits: three quarters of a second more. The visit draws it
#if CASE_PAPER
    if (casePlain() && !details && (comes == Comes::Clears || comes == Comes::Grows)) return;   // its paper comes in first: a bite takes a picture's time
#endif
#if CASE_ASIDE
    if (casePlain() && !details && aside.on) return;
#endif
    // 12 ms of a frame's 16.7: a pass takes two frames with 6 too, beside the icon's plaque and on Details' page.
    // Under plain paper that stands still nothing else is drawn: there 18 ms fit into the same two frames. (In the menu the card's label waits for it: labelAhead.)
    const int drawUs =
#if CASE_PAPER
        paperWaits() && !gameCaseSlidesIn() ? 18000 :
#endif
        12000;
    const auto now = GameCaseDrawn::draw(CURPOS, drawUs);
    cardVb = vblankCount;                                                          // (a bite may end in the next refresh: the row does not read the card in that one either)
    if (now == GameCaseDrawn::Draw::On) return;
    if (now == GameCaseDrawn::Draw::No) {
#ifndef HOME_GUEST
        if (strcmp(noBox, awaited)) { strcpy(noBox, awaited); boxArtLoaded = false; }   // nothing stands there yet: now its icon's block
#endif
        awaited[0] = 0;
    }
    else if (gameCaseDrawn() && !swapHolds()) navObjectRelease();
}

#ifdef LAUNCH_CARD
// The label of the game the row rests on, a piece a pass, before anybody asks: a start has it in hand then and moves at once.
// It lies where Details has it too, in the last third of the contents.
namespace {
enum class Label : u8 { Waits, Runs, Whole, None } labelIs = Label::Waits;
char aheadFor[NavGameIdentity::KeySize + 8] = {};      // whose it is, or is to be
u32 aheadVb = 0;
constexpr u32 AheadRest = 20;                         // the row has lain still for so long
void labelOf(char *to) {
    const char *key = navGameKey(CURPOS, Kept::Inside);
    if (!*key) key = GameCaseDrawn::keyFor(CURPOS);
    snprintf(to, sizeof(aheadFor), "%s", *key ? key : "-");
}
void labelFor(const char *id) {
    if (labelIs == Label::Runs) { closeContents(); contentsId[0] = 0; }
    labelIs = Label::Waits; aheadVb = vblankCount - selectedVb < AheadRest ? selectedVb : vblankCount;   // counted from the step, though nothing was asked while the row moved (navRowMoves)
    snprintf(aheadFor, sizeof(aheadFor), "%s", id);
}
void labelPiece() {
    if (labelIs == Label::Waits) {
        // Details may have left it there, whole, with the manual's two faces: those stay for its next visit.
        if (contentsId[0] && !contentsComing() && !strcmp(contentsId, aheadFor) && ((contentsFlags & 2) || fallbackReady)) { labelIs = Label::Whole; return; }
        closeContents(); contentsId[0] = 0; contentsFlags = 0; fallbackReady = false;
        labelIs = Label::Runs;
    }
    labelAlone = true; contentsStep(); labelAlone = false;
    if (contentsComing()) return;
    labelIs = (contentsFlags & 2) || fallbackReady ? Label::Whole : Label::None;
    contentsId[0] = 0;
}
void labelAhead() {
    if (details) {              // it reads its own, all three thirds: a label that was still being read ahead is not taken for them (there was no manual then)
        if (labelIs == Label::Runs) { closeContents(); contentsId[0] = 0; }
        labelIs = Label::Waits; aheadFor[0] = 0; return;
    }
    if (navTransitionActive() || navRowMoves()) return;                            // whose it is, is a question to the card: not while a page is read from it, nor at each step of the row
    char id[sizeof(aheadFor)];
    labelOf(id);
    // Read before its box was drawn, it is the unknown card: read again, for the card that belongs to that box.
    if (strcmp(id, aheadFor) || (labelIs == Label::Whole && unknownCard && !askedDrawn && boxDrawn())) { labelFor(id); return; }
    if (labelIs > Label::Runs || asset || vblankCount - aheadVb < AheadRest || !nativeSelection()) return;
#if CASE_PAPER
    if (awaited[0] && paperWaits()) return;                                        // its box is being drawn: that first
#endif
    if (cardRunBusy() || gamePreviewBusy() || gameSfxPriming() || navInputPending()) return;
    if (!store && (storeRefused || heapFreeBytes() < sizeof(DetailsStore) + 100 * 1024 || !ensureStore())) return;
    labelPiece();
}
}
#endif
bool (*gameCaseYield)() = nullptr;
#if CASE_BODY
// The picture of a case that is on its way in. True: it is there, or never was away, and is drawn as ever.
static bool onClip;                                             // the next picture of it is the one the clip goes over into (clipFadeOnBox)
static bool caseComes() {
    if (comes == Comes::Clears) {
        landingForget(); lightUnseen = false;
        const bool photo = ms().showPhoto && tc().renderPhoto() && ThemeTextures::photoWindowShowsPhoto();
        // The light behind the case comes with the case. The wall goes out first as it is, without it (what else stood there is gone); the
        // light is laid while the case is drawn unseen, and goes to the screen with the picture it lands on. (It lay there 4 to 6 refreshes
        // before anything came: on a dark theme a grey cloud on an empty wall.)
        constexpr int WallAlone = 64; const bool dark = CASE_ROW && clearStep == WallAlone;
        if (CASE_ROW && !photo && !clearStep && !ThemeTextures::_caseStageHeld && tex().gameCaseBackdropReady()) {
            clearStep = WallAlone;
            memset(alpha, 0, sizeof(alpha)); exteriorAlpha = StageGround::Rect{}; exteriorAlphaHeld = true; trayCache.arenaChanged();
            tex().drawGameCase(frame, alpha, 0); return false;
        }
        if (!ThemeTextures::_caseStageHeld && !dark) {
            if (clearStep >= 12) { comes = Comes::Grows; return true; }   // no memory for a stage of its own
            const int presence = photo || clearStep ? std::min(4096, ++clearStep * 1366) : (clearStep = 3, 4096);
            if (presence == 4096) clearStep = 12;
            memset(alpha, 0, sizeof(alpha)); exteriorAlpha = StageGround::Rect{}; exteriorAlphaHeld = true; trayCache.arenaChanged();
            tex().drawGameCase(frame, alpha, presence); return false;
        }
#if CASE_PAPER && defined(CLIP_FADES)
        // The clip shrinks onto this box: it is drawn under it once and for all, in its place and with its cover. The cover is a second away at most; a box without one has the clip's picture.
        // (Home: or the picture of a paused game goes over into it, clipFadeStage(). Its box is not in plain paper.)
        if (clipFadeWaits()) {
            if (casePlain() && coverRuns < 0 && !plainWithout() && clipFadeShrunk() < 60) return false;
            tex().stageClaim(); if (coverRuns >= 0) coverIsOn();
            comes = Comes::No; comesSide = 0; scale = 4096; velocity = 0; climbs = Climb; shadeAge = ShadeWhole; exteriorRasterValid = false; onClip = true; return true;
        }
#endif
        if (gamePreviewLeaving()) { comes = Comes::No; scale = 4096; velocity = 0; climbs = 0; shadeAge = 0; exteriorRasterValid = false; return true; }
        tex().stageClaim();                                               // a folder was opened: the listing gave the area up, the stage is as its scene left it
        if (!tex().bodyStageOpen(caseStage, dark)) {                      // that picture is still on its way to the screen
            if (dark && !tex().caseStageBusy(true)) { comes = Comes::Grows; return true; }   // or there is no such stage now
            return false;
        }
        shadeAge = 0;
        if (caseStage.colours) { if (dark) ThemeTextures::stageMoved(); comes = Comes::Grows; return true; }   // (dark: the next picture brings the light, all of it)
        ThemeTextures::stageUnseen();   // it is drawn there while the wall is on the screen, and stays unseen until the case is down
#if CASE_ASIDE
        if (comesSide && !details) { if (!aside.on || aside.leaves) aside.go(comesSide > 0 ? 4096 : -4096, 0, false); aside.age = 1; comes = Comes::No; comesSide = 0; scale = 4096; velocity = 0; shadeAge = ShadeWhole; exteriorRasterValid = false; return true; }
#endif
        bodyPose = body.pose({}); bodyPose.scale = bodyPose.presence = 1;
        exteriorAlphaHeld = false; caseUnder.strength = reinterpret_cast<uint32_t *>(frame); caseUnder.valid = false; ensureCaseLanes();
        if (CASE_ROW) shadeAge = ShadeWhole;
#if LID_AHEAD
        lidAhead.drop(15);
#endif
        auto to = caseTo(4096, 4096, int(-bodyPose.y * 256), CASE_ROW ? 4096 : 0); CaseStage::closed(to, bodyPose, caseArt());
        memset(alpha, 0, sizeof(alpha));
        for (int y = 0; y < Height; ++y) if (caseSolidLeft[y] < caseSolidRight[y]) memset(alpha + y * Width + caseSolidLeft[y], 31, size_t(caseSolidRight[y] - caseSolidLeft[y]));
        pieceOwn = false; caseShow(to.wrote[0], to.wrote[1], to.wrote[2], to.wrote[3]);
        const bool flies = topBoxLift(tex().bgSubStands(), alpha, 4096, frame);
        memset(alpha, 0, sizeof(alpha)); exteriorAlpha = StageGround::Rect{}; exteriorAlphaHeld = true; exteriorRasterValid = false;
        tex().caseStageClose(to.wrote[0], to.wrote[1], to.wrote[2], to.wrote[3], /*drop*/true);   // it stays off the screen until it lands
        if (!flies) { if (CASE_ROW) shadeAge = 0; if (dark) ThemeTextures::stageMoved(); comes = Comes::Grows; return true; }
        if (CASE_ROW) { landing.on = true; lightUnseen = dark; landing.art = artRevision * 16 + coverRunsNow(); std::copy(to.wrote, to.wrote + 4, landing.wrote); }
        topBoxCome(!comesSide || details ? TopBoxWay::Hinge : comesSide > 0 ? TopBoxWay::Right : TopBoxWay::Left);
        comes = Comes::Flies; return false;
    }
    if (comes == Comes::Flies) {
        if (topBoxComes() && !topBoxLanded()) return false;
        caseLands = topBoxLanded(); comes = Comes::No; lightUnseen = false; scale = 4096; velocity = 0; shadeAge = CASE_ROW ? ShadeWhole : 0;
        if ((!comesSide || details) && coverRuns < 0) body.nod.v += .55f;   // (with its cover in hand it is that which moves)
        comesSide = 0; exteriorRasterValid = false;
        // Down: the picture that waited goes out, if it is still this case's and nobody drew on the stage meanwhile. (What it knew
        // of its shadow is not kept: the next one's picture may have waited in that memory, topBoxLift.)
#if CASE_ROW
        if (landing.on && caseLands) caseRowsBack();
#endif
        if (CASE_ROW && landing.on && caseLands && ThemeTextures::_caseStageHeld && landing.art == artRevision * 16 + coverRunsNow() && !ThemeTextures::bgSubLocked() && !ms().macroMode) {
            landing.on = caseLands = caseUnder.valid = false;
            tex().caseStageClose(landing.wrote[0], landing.wrote[1], landing.wrote[2], landing.wrote[3], false);
            topBoxEnds(ThemeTextures::bgSubCommitSeqPending());
            exteriorRasterValid = caseStraight = true; coverLands = coverRuns >= 0; if (coverLands) bodyDrawn = bodyPose; else bodyDrawn.scale = 0;   // it stands there, for a key that sends it away at once; the next picture is drawn all the same
            return false;
        }
        landingForget();
    }
    return true;
}
#endif
// THE SWAY GOES ON while the menu waits for the card. History and settings are 130 to 190 ms of it, and the box stood still for that long in the
// middle of its sway, a second and a half after every step. The thread wakes with each refresh and does the pass the menu would do, without what
// that reads or makes; the menu goes on writing in the time between, most of which the card needs by itself.
namespace Sways {
bool alone = false;                                            // this pass is the thread's
#if CASE_BODY && defined(ARM9)
constexpr u32 Stack = 8192;
Thread thread; std::unique_ptr<u64[]> stack; volatile bool runs = false, on = false; volatile u32 until = 0;
// A shut box at rest on the row whose last picture is this one's ground. Its sharp cover may still be on its way: the menu reads that in passes
// of its own, never while somebody has asked for this, and what is drawn meanwhile is the cover that is there.
bool may() {
    return wanted && current.id[0] && !next.id[0] && scale == 4096 && !velocity && comes == Comes::No && climbs == Climb && !caseLands && !details && !quickLaunch && !interior.active() && !cartridgeLaunch.active()
        && !lifted && !paintPaused && !across && !carryBeat.held && exteriorRasterValid && caseStraight && ThemeTextures::_caseStageHeld && (store || storeRefused)
#if CASE_PAPER
        && coverRuns < 0
#endif
#if CASE_ASIDE
        && !aside.on
#endif
        && !topBoxOut() && !topBoxBusy() && !gamePreviewOwnsTopScreen() && !ThemeTextures::bgSubLocked() && !navTransitionActive();
}
int swaysOn(void *) {
    do { threadWaitForVBlank(); if (on && !navInputPending()) { alone = true; gameCaseTick(); alone = false; } } while (on || int32_t(until - vblankCount) > 0);
    runs = false; return 0;
}
void begins() {
    until = vblankCount + 60; on = true; if (runs) return;
    if (!stack) stack.reset(new (std::nothrow) u64[Stack / 8]);
    if (!stack) { on = false; return; }                        // no room: it stands, as it did
    if (navTrace()) std::fill_n(stack.get(), Stack / 8, 0xA5A5A5A5A5A5A5A5ull);
    runs = true; threadPrepare(&thread, swaysOn, nullptr, stack.get() + Stack / 8, MAIN_THREAD_PRIO - 2); threadAttachLocalStorage(&thread, nullptr); threadStart(&thread);
}
void ends() {
    if (runs || !stack) return;
    if (navTrace()) { u32 left = 0; while (left < Stack / 8 && stack[left] == 0xA5A5A5A5A5A5A5A5ull) ++left; char note[64]; snprintf(note, sizeof note, "case: swayed on by itself, %lu B of its stack left", (unsigned long)left * 8); navLogNote(note); }
    stack.reset();
}
#else
void ends() {}
#endif
}
#if CASE_BODY && defined(ARM9)
GameCaseSways::GameCaseSways(bool wants) { if (wants && Sways::may()) Sways::begins(); }
GameCaseSways::~GameCaseSways() { Sways::on = false; }
#else
GameCaseSways::GameCaseSways(bool) {}
GameCaseSways::~GameCaseSways() {}
#endif
#ifdef HOME_GUEST_HW
bool gameCaseWentLate(unsigned long passVb) {
    const bool drew = casePictured; casePictured = false;
    return drew && vblankCount != passVb && ThemeTextures::caseStageLate();
}
#endif
// The box of the game that a folder has just been opened to is what everybody looks for: until it stands (or it is known that there is
// none) nothing is read that nobody has asked for yet, and its artwork is read as fast as in Details.
static bool firstBox = false; static u32 firstVb = 0; static char noFile[NavGameIdentity::KeySize] = {};   // noFile: looked for a moment ago, and not there
bool gameCaseFirst() { return firstBox || navObjectFolderBrings(); }
void gameCaseFirstBegins() { noFile[0] = 0; firstBox = true; firstVb = vblankCount; }
bool gameCaseFirstReads() { return gameCaseFirst() && wanted && !scale; }
#ifndef HOME_GUEST
// Its artwork file is opened at once, and no cover is looked for: the file takes a cover's place anyway. False: there is no such file, or it was
// no good (fileSpoiled, for the case is promised from it alone): then a cover is looked for as on the row.
bool gameCaseFirstFromFile() {
    if (!gameCaseFirst() || asset || details || quickLaunch || scale || cardRunBusy() || gamePreviewBusy() || !gameCaseTakesCover()) return false;
    const char *const id = selectedKey(); if (!strcmp(spoiledFile, id) || !strcmp(current.id, id) || !strcmp(next.id, id) || !strcmp(noFile, id)) return false;
    char path[96]; GameCaseDrawn::path(path, sizeof path, id); cardVb = vblankCount;
    asset = fopen(path, "rb"); if (!asset) { strcpy(noFile, id); return false; }
    staging.reset(static_cast<u16 *>(aligned_alloc(32, StagingBytes))); if (!staging) { closeAsset(); return false; }
    strcpy(assetId, id); assetRead = 0; assetFlags = 0;
    strcpy(next.id, id); next.flags = 1; memset(next.pixels, 0, sizeof next.pixels); selectedVb = vblankCount;
    return wanted = boxArtLoaded = promised = true;
}
#endif
static void firstBoxStep() {
    static bool opening = false;                                                // (a folder opened again before its games were back in it has none to let out: then from the moment it has gone)
    const bool opens = navObjectFolderOpens(), went = opening && !opens && !navObjectFolderWanted(); opening = opens;
    if (navObjectFolderBrings() || (went && !firstBox && !isDirectory[CURPOS])) { if (!firstBox) noFile[0] = 0; firstBox = true; firstVb = vblankCount; }
    else if (firstBox) {
        firstBox = !details && !quickLaunch && !gamePreviewOwnsTopScreen() && vblankCount - firstVb < 60 && (!boxArtLoaded || gameCaseArrives());
        if (!firstBox && !details) promised = false;   // (in Details it holds until those are left)
    }
}
void gameCaseTick() {
    if (!Sways::alone) Sways::ends();
    if (Sways::alone ? navBurstRuns() : navBurstTick()) return;   // what was deleted has the stage; the sway's own thread never draws it
#ifndef HOME_GUEST
    if (!Sways::alone && handWaits[0] && !scale && !current.id[0] && !next.id[0]) { if (!strcmp(handWaits, selectedKey())) gameCaseInHand(); handWaits[0] = 0; }
#endif
#if CASE_COVERS
    if (!Sways::alone) RowCovers::polls();
#endif
    // A carry never waits on the top screen: with an arrow already waiting,
    // this pass leaves its paint to the next one (its clock catches up then).
    if (gameCaseYield && gameCaseYield()) return;
    if (lastVb == vblankCount) return;
#if CASE_ASIDE
    if (aside.on && navInputPending()) return;   // on the row in Home too: quick presses go before a picture of the case
#endif
    if (across) {
        if (navInputPending() || navTransitionHolding()) return;
        if (!navTransitionActive()) across = false;
    }
    const int elapsed = std::min<u32>(3, vblankCount - lastVb); lastVb = vblankCount;
    if (!Sways::alone) firstBoxStep();
#if CASE_COVERS
    struct Rides { ~Rides() { rideLook(); } } looks;       // however this pass ends
#endif
    caseClock += elapsed;
    if (lifted && ((details && wanted) || quickLaunch)) { lifted = lightUnseen = false; topBoxDrop(); }
    if (topBoxOutLong()) topBoxBack();   // nobody asked it to go after all
    if (topBoxCameBack()) { exteriorRasterValid = false; ThemeTextures::stageMoved(); navObjectRepaint(); }
#if NAV_FOLDER_POP
    // The box is off the screen already (its own layer took it away), and a folder waits for the stage: it gets it now. What was left
    // was a shrinking nobody sees, a picture of the light behind it for every step of it.
    if (lifted && !topBoxBusy() && !topBoxOut() && !wanted && !next.id[0] && !details && !quickLaunch && !paintPaused && navObjectWanted()) {
        scale = velocity = 0; lifted = lightUnseen = false; current.id[0] = 0; look = NavObject::Look{}; carryBeat = NavObject::CarryBeat{};
        exteriorRasterValid = exteriorAlphaHeld = false; topBoxUnready(); trayCache.arenaChanged(); memset(alpha, 0, sizeof(alpha));
    }
#endif
    if (topBoxOut()) return;
#ifdef HOME_GUEST
    if (homeEndingBack()) return;   // a question was taken back: its cartridge turns into the held picture again
#endif
    if (paintPaused) return;
#ifdef CLIP_FADES
    if (gamePreviewWaits() && gameCaseStandsWhole()) return;      // the clip that comes begins where this box stands (gameCaseToClip): it is not forgotten before
#endif
    // The carry's hold on the case ends once the preview speaks for it again.
    if (carryKept && (gamePreviewOwnsTopScreen() || !ms().gamePreview || gamePreviewCaseFallback() || !current.id[0])) carryKept = false;
#if CASE_COVERS
    if (rowCase && (gamePreviewOwnsTopScreen() || !ms().gamePreview || gamePreviewCaseFallback())) { rowCase = false; rowLate = gamePreviewOwnsTopScreen(); }
    else if (rowLate && !gamePreviewOwnsTopScreen()) {   // free now, a refresh or two after the step: the case does not wait for the next one
        rowLate = false; if (!rides && navRowMoves() && !gameCaseTakesCover()) rowCase = rowCaseMay();
    }
#endif
    if(quickLaunch && gamePreviewOwnsTopScreen()) {
        // Load only the label while video/audio recede; never render a blank
        // cartridge and replace its material after the player has seen it.
        contentsStep();return;
    }
    if (!quickLaunch && !Sways::alone) drawnStep();
#ifdef HOME_GUEST
    swapStep();
#endif
#if CASE_AHEAD && defined(HOME_GUEST)
    static bool roomGiven = false;
    if (Sways::alone) {}
    else if (!details && !quickLaunch) roomGiven = false;
    else if (!roomGiven) { roomGiven = true; aheadGoes(); GameCaseDrawn::forget(GameCaseDrawn::keyFor(CURPOS)); }   // they need the room; none comes while they are there
#if NAV_HELD_CARD
    if (!Sways::alone && !details && !quickLaunch && !wanted && navHeldOnStage() && !navHeldMoves()) aheadStep();   // its picture has the rest of this pass
#endif
#endif
#ifdef LAUNCH_CARD
    if (!quickLaunch && !Sways::alone && !firstBox) labelAhead();
#endif
#if NAV_HELD_CARD
    // Details of the held game: its picture goes its own way first, then the case comes.
    const bool heldLeaves = navHeldOnStage() && !gamePreviewOwnsTopScreen() && !ThemeTextures::bgSubLocked();
    if (quickLaunch && navHeldOnStage()) navObjectReset();
    if (behindHeld) {
        if (details && heldLeaves && !behindAny) loadStep();
        // Whole, or not to be had in good time: the picture never waits on it for good.
        const bool whole = behindAny ? (wanted && (current.id[0] || next.id[0])) || (boxArtLoaded && !awaited[0]) : !asset && !strcmp(attemptedId, current.id);
        if (!heldLeaves || whole || vblankCount - behindVb > (behindAny ? 300 : 120)) behindHeld = false;   // drawn beside all else: up to two seconds
    }
#ifdef HOME_GUEST_HW
    // It becomes the box, where it stands: the box is drawn behind it whole, at rest. It went off to the side before the box came up, and the stage stood empty in between.
    if (details && heldLeaves && !behindHeld && wanted && current.id[0] && !next.id[0] && navHeldStands() && clipFadeStage()) {
        navObjectReset(); memset(alpha, 0, sizeof(alpha)); exteriorRasterValid = exteriorAlphaHeld = false; trayCache.arenaChanged(); ThemeTextures::stageMoved(); scale = velocity = 0;
    }
    else
#endif
    if (details && heldLeaves && !behindHeld) navObjectRelease();
    const bool heldWaits = behindHeld;
#else
    constexpr bool heldLeaves = false, heldWaits = false;
#endif
    if (!quickLaunch && (!details || heldLeaves)) {
        // Folders, the parent entry and applications share this arena. One
        // owner per tick: the object scene runs only while the case is fully
        // idle, and while it is leaving the stage the case waits for it.
        const bool otherOwner = gamePreviewOwnsTopScreen() || ThemeTextures::bgSubLocked() || ms().macroMode
            || !navLibraryEnabled() || !ms().showBoxArt || !gameCaseAvailable();
#if CASE_ASIDE
        // Back on the held game: its picture is ready and waits for nothing but the stage. Plain paper the row only ran past is off it
        // at once; a case that stood there shows one picture of its way out.
        if (aside.on && aside.leaves && !details && !otherOwner && homeMenuPausedSelection() && navObjectWanted() && !gameCaseDrawnAwaited() && tex().gameCaseBackdropReady() && (casePlain() || aside.age >= 3)) {
            gameCaseGiveStage();
            if (asideWide) { asideWide = false; ThemeTextures::stageMoved(); }
        }
#endif
        const bool caseBusy = wanted || scale || current.id[0] || next.id[0] || topBoxBusy();
        if (navTrace()) {
            // One line per change of the gate, so a missing object can be
            // attributed to preview ownership, a locked stage, or a busy case.
            static unsigned lastGate = ~0u;
            const unsigned gate = (otherOwner ? 1u : 0u) | (caseBusy ? 2u : 0u) | (gamePreviewOwnsTopScreen() ? 4u : 0u)
                | (ThemeTextures::bgSubLocked() ? 8u : 0u) | (!ms().showBoxArt ? 16u : 0u) | (navObjectOnStage() ? 32u : 0u);
            if (gate != lastGate) { lastGate = gate; char note[96]; snprintf(note, sizeof(note), "object: gate other=%u busy=%u preview=%u locked=%u art_off=%u onstage=%u", gate & 1, gate >> 1 & 1, gate >> 2 & 1, gate >> 3 & 1, gate >> 4 & 1, gate >> 5 & 1); navLogNote(note); }
        }
        if (otherOwner) navObjectReset();
        // A case that is only leaving takes nothing: the object the new tile asked for waits for it. Told to go here, it never
        // came at all when the listing was quicker than the box (out of a folder for the second time).
        else if (caseBusy && wanted && !heldWaits && !swapHolds()) navObjectRelease();
        if (!otherOwner && (navObjectOnStage() || !caseBusy)) {
            exteriorAlphaHeld = false;   // the object scene writes the same arena
            // Behind a folder on its way out its first game's box is made ready, and comes as soon as the stage is free.
            if (wanted && !scale && navObjectFolderBrings()) { if (next.id[0]) nextTaken(); for (int n = 0; (n < 2 || (asset && n < 12)) && !navInputPending(); ++n) loadStep(); }
            const bool drew = navObjectTick(elapsed, frame, alpha);
            if (toHeld && navHeldPainted() && navHeldStands()) { toHeld = false; clipFadeOnBox(ThemeTextures::bgSubCommitSeqPending()); }
            if (drew) { exteriorRasterValid=false; trayCache.arenaChanged(); return; }
        }
    }
    // A box that was stepped away from leaves by its own motion though the new tile shows no case (its preview does, or its
    // box is not drawn yet). Without this it stood still until that preview dissolved over it, or the clean-up at rest.
#if CASE_COVERS
    rideStep();
#endif
    const bool goes = gameCaseLeaving() && gameCaseAvailable() && navLibraryEnabled() && ms().showBoxArt;
    if ((!gameCaseEnabled() && !goes) || gamePreviewOwnsTopScreen() || ThemeTextures::bgSubLocked()) {
#ifndef HOME_GUEST
        if (gamePreviewOwnsTopScreen() && ms().showBoxArt && navLibraryEnabled()) tex().gameCaseBackdropAhead();   // what comes after the clip needs it
#endif
        exteriorRasterValid = false; sweepStops();
        if (asset) closeAsset();
        if (!details && !quickLaunch) { scale = velocity = 0; current.id[0] = next.id[0] = 0; look = NavObject::Look{}; carryBeat = NavObject::CarryBeat{}; }   // no case: no look to keep
#if CASE_ASIDE
        if (!details && !quickLaunch) aside = {};   // nor a way: the next one would slide in from its place
#endif
        return;
    }
#if CASE_PAPER
    nextComes();
#endif
    // Details of a game without a box: what was coming on the row comes here too, and stands. Nothing moved it on: pressed
    // while it was the first speck, half transparent, that speck stood there for as long as Details was open.
    if (details && !wanted && !scale && !quickLaunch && !current.id[0] && !next.id[0] && (navObjectOnStage() || navObjectWanted())) {
        exteriorAlphaHeld = false;
        if (navObjectTick(elapsed, frame, alpha)) { exteriorRasterValid = false; trayCache.arenaChanged(); }
        return;
    }
    if (!wanted && !scale && !quickLaunch) {
        // Left before it was drawn, it does not shrink away, and nothing else took its name: the stage counted as taken, and the
        // held game's picture (a folder's too) never came.
        if (!details) { closeAsset(); current.id[0] = next.id[0] = 0; }
        return;
    }
    if (!Sways::alone) {                                       // what is read, looked for and made: the menu's own passes
#if CASE_HOME
    if (pageFirst) { pageFirst = false; return; }
    // On the row its cover is read while it stands: what a pass reads as well as draws, the row's next step waits for. Then in three
    // bites, for a pass takes three refreshes here.
    const bool paperStands = casePlain() && !details && !quickLaunch;
    const bool setsOff = details && casePlain() && !asset && comes != Comes::Flies && scale < 4096 && !clipFadeWaits();      // to find a file takes up to thirty refreshes: once it is on its way
    if (!quickLaunch && !setsOff && !(paperStands && (gameCaseSlidesIn() || navInputPending()))) loadStep();
    for (int more = 0; more < 2 && asset && paperStands && !gameCaseSlidesIn() && !navInputPending(); ++more) loadStep();
#else
    if(!quickLaunch) loadStep();
#if CASE_ROW
    for (int more = 0; more < 2 && leaf && asset && !assetRead && !quickLaunch && !navInputPending(); ++more) loadStep();   // found, looked at and half read in one pass
#endif
#endif
    // In Details nothing of it is seen before it is whole (or it is on its way in, in plain paper), and the page above which it comes in moves by itself: a piece a pass left
    // the card idle for most of that time.
#if CASE_PAPER
    const bool quickly = (details || firstBox) && !quickLaunch && (!scale || casePlain() || caseSmall());
#else
    const bool quickly = (details || firstBox) && !quickLaunch && !scale;
#endif
    for (int more = 0; more < (firstBox ? 12 : 3) && asset && quickly && (details || !navInputPending()); ++more) loadStep();
#if CASE_PAPER
    // `next` is another case's now, and `current` only the one that leaves (or left: its paper stays behind without its name). What was to run over that
    // paper is gone: it ran on over the new case. If its game is selected again after all, its art is read anew.
#if CASE_COVERS
    coverComes();
#endif
    const bool strange = next.id[0] && !(casePlain() && selectedCase());
    if (next.id[0] && (coverRuns >= 0 || frontWaits)) { coverGone(); attemptedId[0] = 0; }
    // No art but a box drawn from its icon and title: that is its sleeve then.
    if (wanted && !strange && casePlain() && coverRuns < 0 && GameCaseDrawn::is(next.id)) {
        strcpy(current.id, next.id); next.id[0] = attemptedId[0] = 0;
        if (unknownCard) {   // read ahead before this was known: its own card then
            closeContents(); contentsId[0] = 0; unknownCard = false;
#ifdef LAUNCH_CARD
            aheadFor[0] = 0;
#endif
        }
    }
    if (frontWaits && plainWithout()) { frontWaits = false; coverBegins(); }
#if CASE_AHEAD
    aheadStep();
#endif
#endif
    if (!detailsComing) contentsStep();
    // The case is opened and not all that lies in it is there: that comes before a fluent picture, and the lid holds back for it (caseLid.h).
    for (int more = 0; more < 2 && details && !quickLaunch && interior.active() && contentsComing(); ++more) contentsStep();
    if(!quickLaunch)interior.setAvailable(gameCaseContentsLoading()?0:
        (gameCaseItemAvailable(0)?1u:0u)|(nativeSelection()?2u:0u));
    // Where the plastic was drawn when it was static: the store is made here
    // (unless the heap has already said no) and its plastic drawn in full. Home
    // postpones the loan until an owner needs the interior; the closed raster
    // never reads it. Home Details waits for cover/sleeve preparation; the
    // ordinary menu and quick-launch entry keep their existing acquisition.
#ifdef HOME_GUEST
    if (!store && !storeRefused && (quickLaunch ||
        (details && !detailsComing && boxArtLoaded && !asset && !next.id[0]
         && selectedCase() && !strcmp(attemptedId, current.id))))
        ensureStore();
#else
    if (!store && !storeRefused) ensureStore();
#endif
    plasticFinish();
#if CASE_BODY
    if (interior.active()) trayArtStep(TrayArtBytes); else if (scale==4096 && !asset && !contentsComing() && !quickLaunch && !navRowMoves()) trayArtStep(CASE_ROW && !CASE_HOME && details ? 16384 : 4096);   // (every step of a row that runs would wait for it)
    // The manual and the card go into their places while the case is still shut: at the lid's first picture it was a wait of 70 ms.
    if (details && scale==4096 && !interior.active() && !quickLaunch && trayArtReady() && (contentsRead==ContentsBytes || fallbackReady) && !contentsComing()) {
        const u32 cardIs=contentsRevision*2+(contentsFlags&2?1:0);
        if (contentsFlags&1 && trayManualOf!=contentsRevision) manualLaid(contents,contentsRevision,6);
        else if ((contentsFlags&2 || fallbackReady) && trayCardOf!=cardIs) { CaseInside::smallCard(trayArt->card,contents+2*FacePixels); trayCardOf=cardIs; }
    }
#endif
    }
#ifdef HOME_GUEST
    if (store && detailsOpenPending) {
        detailsOpenPending = false;
        gameCaseTake(); // the retained first press opens the lid, never the reader
    }
#endif
    const int launchFrameBefore=cartridgeLaunch.frame;
    for (int i = 0; i < elapsed; ++i) {
        look.tick(caseCanLook());
        carryBeat.tick(NavObject::CarryWho::Case, caseCarryCanAct());
        if(quickLaunch) {
            if(!cartridgeLaunch.active() && (!contentsComing() || quickMotion.returning || (quickMotion.withCase && quickMotion.frame<8))) quickMotion.tick();
            interior.hinge=quickMotion.hinge();interior.extraction=quickMotion.extraction();
            interior.view=GameCaseInterior::View::Item;interior.selected=1;
#if CASE_BODY
            if(quickMotion.withCase && interior.hinge==4096 && !lidLay) interior.told=true;
            lidLay=interior.hinge==4096;
#endif
            scale=quickMotion.withCase?quickSource.scale:quickMotion.presence();
            zoom=quickMotion.withCase?quickSource.zoom:4096;
            if(cartridgeLaunch.active()){
                cartridgeLaunch.tick();
                if(quickMotion.withCase)cartridgeLaunch.tick();
            }
            continue;
        }
        const bool wasInterior=interior.active();
#if CASE_BODY
        const bool pressed=interior.lid.press;
#endif
#if CASE_BODY
        if (comes == Comes::Flies || comes == Comes::Clears) { body.still = 0; continue; }   // its place is the layer's; what was pressed goes on when it is down
        if (shadeAge < ShadeWhole) ++shadeAge;
#if CASE_PAPER
        const bool holdsStill = sweepMay();                      // the cover runs over it as it stands
        if (!holdsStill) coverRunStep();
#endif
        if (climbs < Climb && ++climbs == Climb) body.nod.v += .55f;
#endif
#if CASE_BODY
        // A can open the lid mid-POWER reply. Give the body the visible turn before take() captures its starting pose.
        if(((yaw-bodyYaw)&32767)) body.hand+=(((yaw-bodyYaw+16384)&32767)-16384)*(360/32768.f);
        interior.away = body.away(); interior.lid.waits = details && gameCaseContentsLoading();
#endif
#if CASE_BODY
        const bool taken = details && !quickLaunch && interior.view == GameCaseInterior::View::Open && !interior.hinge && !interior.lid.open && !interior.extraction && !interior.away && body.take(automatic, current.flags & 2);
        if (taken) { yaw = bodyYaw = CaseMove::units(body.yaw()) & 32767; look = {}; }
#if LID_AHEAD
        lidAhead.before(taken);
#endif
#endif
        interior.tick();
        settle.tick(interior);
        hands.penFrame();
#if CASE_BODY
        hands.keptFrame();
        body.feel(interior.lid,pressed);
#if CASE_PAPER
        if (paperWaits()) body.still = 0;
#endif
#if LID_AHEAD
        if (lidAhead.still()) lidStands();
#endif
#if CASE_COVERS
        if (rode && (details || vblankCount - selectedVb >= RideWithin)) rode = false;
#endif
#if CASE_PAPER
        if (!holdsStill)
#endif
        body.tick(interior.active()?GameCaseHandling::Hands{}:hands,automatic,interior.active(),current.flags&2,carryBeat.held);
        yaw=bodyYaw=CaseMove::units(body.yaw())&32767; zoom=int(body.zoom.x*4096);
#if LID_AHEAD
        lidAhead.after();
#endif
        caseChoiceTick();
#endif
        const bool returned=wasInterior && !interior.active() && caseOrigin.captured;
        if(returned && CASE_BODY) { caseOrigin.clear();hands={}; }   // the case never went anywhere: it turns back as it opened
        else if(returned) {
            yaw=caseOrigin.yaw;zoom=caseOrigin.zoom;automatic=caseOrigin.automatic;motionAge=caseOrigin.motionAge;
            caseOrigin.clear();hands={};
        }
        if(cartridgeLaunch.active()) cartridgeLaunch.tick();
        else if(interior.view==GameCaseInterior::View::Item)
            GameCaseItem::handFrame(hands,held,interior,automatic);
        const bool prepared = tex().gameCaseBackdropReady() &&
#if CASE_PAPER
            (casePlain() || caseSmall() || !current.id[0] || (!asset && !strcmp(attemptedId, current.id)));   // in plain paper it stands while its cover is read
#else
            (!current.id[0] || (!asset && !strcmp(attemptedId, current.id)));
#endif
        const int target = ((wanted && !next.id[0] && prepared) || (swapHolds() && current.id[0] && scale > 0)) && !lifted && !topBoxBusy() ? 4096 : 0;
#if CASE_BODY
        if (target && scale <= 1 && ThemeTextures::stageShut()) { scale = 4096; velocity = 0; climbs = Climb; shadeAge = 0; exteriorRasterValid = false; continue; }   // its picture stands there already
        if (target && scale <= 1 && comes == Comes::No) { comes = Comes::Clears; clearStep = 0; scale = 1; velocity = 0; body.still = 0; exteriorRasterValid = false; continue; }
#endif
#if CASE_ASIDE
        if (aside.on) {
            if (target && aside.leaves) aside.go(aside.place(), 0, false);   // the row is back on it
            ++aside.age;
            if (!aside.leaves) { if (aside.there()) aside.on = false; }
            else {
                if (aside.nearly()) { nextComes(); if (!aside.leaves) continue; }
                if (!aside.there() && (i || aside.age < 4 || !rowRuns())) continue;   // (the row runs: one picture of its way out)
                aside.on = false; scale = 1; velocity = 0;                     // out of sight, and nothing comes
            }
        }
#endif
        velocity += (target - scale) * 5 / 32 - velocity * 5 / 8;
        scale = std::clamp(scale + velocity, 0, 4352);
        // Fixed-point damping can settle a few units short. Finish at the
        // exact rest pose so compositing can use its steady cached path.
        if (target == 4096 && std::abs(target-scale) < 16 && std::abs(velocity) < 8) {
            scale = target; velocity = 0;
#if CASE_BODY
            comes = Comes::No;
#endif
        }
        if (target == 0 && ((scale < 24 && std::abs(velocity) < 32) || ((goes || swaps == Swap::Whole) && scale < 512))) {   // goes: no speck of it waits for the preview
            scale = velocity = 0;
            if (wanted && next.id[0]) nextTaken();
            else if (!wanted) { current.id[0] = 0; look = NavObject::Look{}; }   // gone: nothing to carry
            if (!current.id[0]) carryBeat = NavObject::CarryBeat{};   // nor of the carry
        }
        if(CASE_BODY || interior.active() || returned) continue;
        // The reference feel (gameCaseHandling.h): a tap visibly turns the
        // sleeve; a hold reaches a full revolution in about 1.4 s; zoom runs
        // at a steady rate. Release stops both precisely. With nothing held,
        // Auto presents the case.
        const auto moved=GameCaseHandling::caseFrame(hands,yaw,zoom);
        if (!moved.zoomed && automatic) zoom += std::abs(4096 - zoom) < 8 ? 4096 - zoom : (4096 - zoom) / 8;
        if (!moved.turned && automatic && current.id[0]) {
            // Carried, it comes round to its FRONT - the cover is what says which
            // game is in the hand (2026-09-25; it used to stop at whichever face
            // was nearer, and half the carries showed the back) - and is held
            // there, square to you, while it is in the hand (its turn into each
            // step reads against it). It never turns back against its spin: on
            // round the way it was going, speeding up from its own idle speed
            // and braking into the front (GameCaseAutoMotion::ComeRound); only
            // just past the front, where it barely moves, does it square up the
            // short way. Until 2026-09-25 it always went the short way, so a case
            // lifted while turning away from you swung back (rig, v59e40 + lane).
            // Set down, it goes on from where it is. The same curve; nothing jumps.
            constexpr u32 Period = GameCaseAutoMotion::Period;
            if (!carryBeat.held) { ++motionAge; comeRound = {}; }
            else if (current.flags & 2) motionAge = GameCaseAutoMotion::comeRoundTick(comeRound, motionAge, yaw, [](int a) { return int(sinLerp(a)); });
            else {
                // A one-faced case only sways about its front: the short way.
                const u32 phase = motionAge % Period, left = phase <= Period / 2 ? phase : Period - phase;
                const u32 by = std::min<u32>(left, std::min<u32>(6, left / 8 + 1));
                motionAge += phase <= Period / 2 ? u32(0) - by : by;
            }
            // Keep moving through front/back presentations, slowing at each
            // face and picking up through the edges. Select owns still reading.
            int targetYaw = -2000;
            if (current.flags & 2) {
                const int phase = motionAge % GameCaseAutoMotion::Period;
                targetYaw = GameCaseAutoMotion::targetYaw(phase, sinLerp(GameCaseAutoMotion::waveAngle(phase)));
            } else targetYaw += sinLerp(motionAge * 48) / 12;
            const int delta = ((targetYaw - yaw + 16384) & 32767) - 16384;
            // Coming round in the hand, the case is drawn where the turn is
            // (it is its own easing); otherwise it eases toward its curve.
            if (comeRound.on) yaw = comeRound.pos;
            else yaw += delta / 4;
        }
    }
    if(navTrace() && cartridgeLaunch.active() &&
       (launchFrameBefore==0 || (launchFrameBefore<GameCartridgeLaunch::Align && cartridgeLaunch.frame>=GameCartridgeLaunch::Align))) {
        char note[100];snprintf(note,sizeof(note),"cartridge: pose at=%luVB frame=%d phase=%d step=%d",(unsigned long)vblankCount,cartridgeLaunch.frame,int(cartridgeLaunch.phase),elapsed);navLogNote(note);
    }
    yaw &= 32767;
    // Unseen: only the stage's own background is made. The case's first picture is drawn when it comes in.
    if (unseen && tex().gameCaseBackdropReady()) { exteriorRasterValid = false; return; }
    // What stood on the row before Details has no tick of its own there: from this picture on it is gone. Left to finish
    // its way out after Details, it did so on top of the box, and cut its own small rectangle out of it.
    if (details && !heldLeaves && navObjectOnStage()) { navObjectRelease(); navObjectReset(); }
#if CASE_BODY
    if (!caseComes()) return;
#endif
    if (lifted && scale) { tex().drawGameCase(frame, alpha, lightUnseen ? 0 : scale); return; }
    if (lifted) { lifted = false; exteriorAlphaHeld = false; }
    if (!current.id[0] && !quickLaunch) {
        exteriorRasterValid = false; topBoxUnready();
#if CASE_ASIDE
        if (asideWide) { asideWide = false; ThemeTextures::stageMoved(); }   // (the arena's own composite would leave what lies beyond it)
#endif
        trayCache.arenaChanged(); exteriorAlphaHeld = false; memset(alpha, 0, sizeof(alpha)); tex().drawGameCase(frame, alpha); return;
    }
#if CASE_BODY
    if (scale && !quickLaunch && !cartridgeLaunch.active() && tex().caseStageBusy(scale == 4096)) return;                    // the last picture is still on its way to the screen: the next pass draws
#endif
#if LID_AHEAD
    if (lidAhead.swaySlow()) return;
#endif
    const u32 start = navTrace() ? navTicks() : 0;
    // The POWER-tap look turns and perks the closed case; with the case open it
    // belongs to the piece in hand (drawInterior), never to the tray.
    const bool lookOnCase = !interior.active() && !quickLaunch && !cartridgeLaunch.active();
    // The carry turns, lifts and tips the closed case the same way (navObjectCarry.h).
    const int tilt = -420 + (automatic ? sinLerp(motionAge * 36) / 56 : 0) + (lookOnCase ? carryBeat.tilt : 0);
    const int shownYaw = (yaw + (lookOnCase ? look.yaw : 0) + (lookOnCase ? carryBeat.yaw : 0)) & 32767;
    const int lift = GameCaseRaster::RestLift + (automatic ? sinLerp(motionAge * 36) / 8 : 0) + (lookOnCase ? look.liftQ8() : 0) + (lookOnCase ? carryBeat.liftQ8() : 0);
    const GameCaseRaster::Pose pose{sinLerp(shownYaw),cosLerp(shownYaw),sinLerp(tilt),cosLerp(tilt),scale * zoom / 4096,lift,scale};
#if CASE_BODY
    // `scale` is only how much of it has come in; its nearness is in the pose.
    bodyPose=body.pose(lookOnCase?CaseMove::Body::Looks{look.yaw+carryBeat.yaw,carryBeat.tilt,look.liftQ8()+carryBeat.liftQ8()}:CaseMove::Body::Looks{}); bodyPose.scale=scale/4096.f; bodyPose.presence=1;
#if CASE_ASIDE
    CaseBody::lightGoes = 0;
    if (const int at = aside.place()) {   // turned about its middle and further off, as the layer shows it
        const float side = at < 0 ? -1.f : 1.f, away = std::abs(at) / 4096.f;
        bodyPose.x += side*158*away; bodyPose.y -= 3*CaseBody::sine(away*float(M_PI)); bodyPose.yaw += CaseBody::lightGoes = side*78*away*CaseBody::Deg; bodyPose.z += 260*away*away;
    }
#endif
    if (climbs < Climb) { const float away=1-ClimbAt[climbs]/92.f; bodyPose.y+=170*away+3*CaseBody::sine(away*float(M_PI)); bodyPose.tilt-=30*away*CaseBody::Deg; }
#endif
#if CASE_PAPER
    // Only for a box that stays as it was drawn. One that sways is drawn now, and those rows go out with it in one picture: sent by themselves
    // they were still on their way when it was to be drawn, and that picture of it was made the old way, without its light and its edge.
    if (exteriorRasterValid && caseStraight && scale == 4096 && (coverRuns >= 0 || (cachedExteriorArt == artRevision && !memcmp(&bodyPose, &bodyDrawn, sizeof bodyPose)))) caseRowsBack();
    if (coverSweeps(pose)) return;
#if CASE_COVERS
    // The row runs, and this box stands there with its game's cover: no picture for its sway alone. One takes two refreshes, and the next step waited for it.
    if (navInputRuns() && vblankCount - selectedVb < 9 && ThemeTextures::_caseStageHeld && exteriorRasterValid && caseStraight && scale == 4096 && coverRuns < 0 && !caseLands && cachedExteriorArt == artRevision
        && !details && !interior.active() && !quickLaunch && !cartridgeLaunch.active()) return;
#endif
    coverCatchesUp();
    if (scale && !quickLaunch && !cartridgeLaunch.active() && ThemeTextures::_caseStageHeld && tex().caseStageBusy(scale == 4096)) return;   // they are on their way: the next pass draws (not where the whole stage was laid bare for them: there the box comes back at once)
#endif
    if (interior.active() || quickLaunch || cartridgeLaunch.active()) {
        exteriorRasterValid = false;
#if CASE_BODY
        const bool inside = interior.active() && (interior.hinge || interior.lid.a > 0 || interior.extraction || quickLaunch || cartridgeLaunch.active());   // still coming round, it is a shut case
#else
        const bool inside = interior.active();
#endif
        if (inside) drawInterior(pose); else drawExterior(pose);
    } else if (exteriorRasterValid && (!caseStraight || (ThemeTextures::_caseStageHeld && scale==4096)) && caseShaded() && cachedExteriorArt==artRevision
               && cachedExteriorFlags==current.flags && sameExteriorPose(pose)
               && cachedExteriorZoom==zoom && cachedExteriorFloorZoom==caseZoomNow()
#if CASE_BODY
               && !memcmp(&bodyPose,&bodyDrawn,sizeof bodyPose)
#endif
#if LID_AHEAD
               && !wayOpenWanted()
#endif
               ) {
        if (navTrace()) ++rasterCacheHits;
        arenaChangedNow.clear();   // the arena the last composite composed: nothing to rewrite
    } else {
        drawExterior(pose);
        cachedExteriorPose=pose; cachedExteriorArt=artRevision; cachedExteriorFlags=current.flags;
        cachedExteriorZoom=zoom; cachedExteriorFloorZoom=caseZoomNow();
#if CASE_BODY
        bodyDrawn=bodyPose;
#endif
        exteriorRasterValid=true;
    }
    if(renderScene.overflowed && navTrace())navLogNote("case: scene capacity exceeded");
    if (navTrace()) rasterTotalUs += navTicksToUs(navTicks() - start);
    // The still case: the raster (its ground shadow included) is the last one,
    // wholly on stage, and nothing else has drawn on the stage since the last
    // composite (ThemeTextures::_caseStageHeld, cleared by every other writer
    // of its rows). That composite is on screen as it is: nothing to do.
    // (drawGameCase would rewrite no pixel and queue no row either.)
    const bool stillCase = arenaChangedNow.empty() && ThemeTextures::_caseStageHeld && scale == 4096
                           && !cartridgeLaunch.active() && !interior.active() && !quickLaunch;
    const bool straight = caseStraightNow; caseStraightNow = false;
#if CASE_BODY
    struct Sent { ~Sent() { caseBatchEnds(); } } sent;
    if (caseNothingNew) { caseNothingNew = false; topBoxUnready(); if (navTrace()) ++composeCacheHits; return; }   // the open case stands as it was laid down
    if (straight) caseShow(caseWrote[0], caseWrote[1], caseWrote[2], caseWrote[3]);
#endif
    if (straight) tex().caseStageClose(caseWrote[0], caseWrote[1], caseWrote[2], caseWrote[3], /*drop*/topBoxOut());
#if CASE_BODY
    if (straight && !topBoxOut() && navStepTogether.halved && navStepTogether.state == NavStepTogether::Draws) { caseBatchEnds(); navStepDrawn(); }   // it is whole: what follows is for later
#endif
    if (topBoxOut()) { exteriorRasterValid = false; return; }   // gone while this picture of it was drawn
#if CASE_BODY
    if (onClip) { onClip = false; if (!straight) tex().drawGameCase(frame, alpha, scale, 0, &arenaChangedNow); clipFadeOnBox(ThemeTextures::bgSubCommitSeqPending()); return; }
    if (caseLands) { caseLands = false; if (!straight) tex().drawGameCase(frame, alpha, scale, 0, &arenaChangedNow); topBoxEnds(ThemeTextures::bgSubCommitSeqPending()); return; }
#endif
    if (stillCase) { if (navTrace()) ++composeCacheHits; }
    else {
#ifdef HOME_GUEST_HW
        casePictured = straight && !Sways::alone;              // (what the sway draws by itself goes out in its own time)
#endif
        const bool rests = !details && !cartridgeLaunch.active() && !interior.active() && !quickLaunch && wanted && !gamePreviewOwnsTopScreen();
        if (!rests) topBoxUnready();
        if (!straight) tex().drawGameCase(frame, alpha, scale, cartridgeLaunch.active()?cartridgeLaunch.stageOffset():0, &arenaChangedNow);
        if (rests) tex().stageBoxReady(alpha, scale, straight ? caseSolidLeft : nullptr, straight ? caseSolidRight : nullptr);
    }
#if CASE_BODY
    if (interior.told) { interior.told = false; ++lidTaps; }   // the picture with the lid down is on its way to the screen
#endif
    if (navTrace() && !Sways::alone) {                         // (the menu may be writing that very log)
        const u32 us = navTicksToUs(navTicks() - start);
        renderTotalUs += us; renderMaxUs = std::max(renderMaxUs, us);
        if (++renderCount == 300) {
            char note[190]; snprintf(note,sizeof(note),"case: draw mean=%luus max=%luus raster=%luus shadow=%luus shadowpx=%lu still=%lu/%lu frames=300",(unsigned long)(renderTotalUs/300),(unsigned long)renderMaxUs,(unsigned long)(rasterTotalUs/300),(unsigned long)(groundUs/300),(unsigned long)(groundPx/300),(unsigned long)composeCacheHits,(unsigned long)rasterCacheHits);navLogNote(note);
            renderCount = renderTotalUs = renderMaxUs = rasterTotalUs = 0; groundUs = groundPx = 0; composeCacheHits = rasterCacheHits = 0;
        }
    }
}

#ifdef LAUNCH_CARD
bool gameCaseLaunchStands() { return !quickLaunch && !details && ensureStore(); }
u16 *gameCaseLaunchStore() {
    if(quickLaunch || details || !ensureStore()) return nullptr;
    trayCache.invalidate();
    return contents;
}
// What is not in hand yet, in one go. The start uses the other two thirds: what Details kept there is forgotten.
bool gameCaseLaunchLabel() {
    closeAsset();
    char id[sizeof(aheadFor)];
    labelOf(id);
    if (strcmp(id, aheadFor)) labelFor(id);
    while (labelIs <= Label::Runs) labelPiece();
    contentsId[0] = 0;
    return labelIs == Label::Whole;
}
#endif
#ifdef LAUNCH_CARD
// The card in the hand goes on its layer and the case out of the picture. Nothing the case has in memory is lost by it.
// What the start needs for its picture is borrowed from the heap while it runs; a start that goes through ends the program with it.
static u16 *handRoom=nullptr;
extern u16 *colorTable;
static void handCase() {                                        // the picture with the held card, taken apart: the case, and where the card and its shadow are
    static u8 piece[GameCaseRaster::Height][2];
#if CASE_BODY
    if(trayArtReady() && caseTrayWithout==1 && caseUnder.valid && !colorTable) {
        static_assert(offsetof(TrayArt,under)%4==0);
        for(int y=0;y<GameCaseRaster::Height;++y) {
            int l=caseUnder.from[y],r=caseUnder.to[y];
            if(caseUnder.body0[y]<caseUnder.body1[y]) { if(l>=r) { l=32;r=0; } l=std::min<int>(l,caseUnder.body0[y]); r=std::max<int>(r,caseUnder.body1[y]); }
            piece[y][0]=l; piece[y][1]=std::min(r,32);
        }
        launchCardCase(trayArt->under,piece);
        return;
    }
#endif
    launchCardCase(nullptr,nullptr);
}
bool gameCaseLaunchHandComes() { return store && gameCaseCartridgeReady() && (!gameCaseCartridgeSettled() || contentsComing()); }
bool gameCaseLaunchHand() {
    if(!gameCaseCartridgeReady() || !gameCaseCartridgeSettled() || !store || contentsComing() || !launchCardCan()) return false;
    if(!handRoom) handRoom=static_cast<u16 *>(aligned_alloc(32,(2*2*FacePixels+12*1024+96+31)&~31));
    u16 *const room=handRoom;
    if(!room) return false;
    const bool original=contentsFlags&2;
    u16 *const label=contents+2*FacePixels;
    if(!original && !fallbackReady) for(int i=0;i<FacePixels;++i) label[i]=RGB15(8,8,8);
    handCase();
    trayCache.invalidate(); paintPaused=true;
    if(handSeen.zoom<=0) {                                     // the case could not open, so no card was drawn: it comes out of the middle of the shut case
        const Pose shut{sinLerp(::yaw&32767),cosLerp(::yaw&32767),sinLerp(-420),cosLerp(-420),scale*zoom/4096,GameCaseRaster::RestLift,scale};
        const auto mid=GameCaseInteriorRaster::surfacePoint({0,0,0},shut,0,0);
        handSeen={mid.x/16+StageCompose::StageColumn*16,mid.y/16+StageCompose::StageRow*16,96,0};
    }
    const int yaw=((handSeen.yaw+16384)&32767)-16384;
    if(std::abs(yaw)>=8192) {                                  // seen from behind: that side as it is, straight on and as large as the layer has it
        GameCaseItem::Placement at; at.pose=renderScene.pose;
        at.pose.sinYaw=0;at.pose.cosYaw=-4096;at.pose.sinTilt=0;at.pose.cosTilt=4096;at.pose.lift=0;at.z0=-3;at.z1=3;at.shift=-renderScene.hingeGap();
        at.pose.scale=renderScene.pose.scale*1024/std::max(1,handSeen.zoom);
        renderScene.count=0; memset(alpha,0,sizeof(alpha));
        GameCaseItem::drawHeld(renderScene,at,1,nullptr,nullptr,label,!original);
        renderScene.draw(frame,alpha);
        for(int y=0;y<128;++y) for(int x=0;x<128;++x) { const int i=(y+GameCaseRaster::CenterY-64)*Width+x+32; room[FacePixels+y*128+x]=alpha[i]>15?frame[i]|0x8000:0; }
    }
    launchCardHand(handSeen,room+FacePixels);
#if CASE_BODY
    if(caseWide) { caseWide=false; ThemeTextures::stageMoved(); }   // the open case is wider than the arena: the whole stage anew
    caseUnder.valid=false; caseTrayWithout=-1; if(trayArt) trayArt->kept.valid=false; caseTrayKept=false;
#endif
    memset(alpha,0,sizeof(alpha)); exteriorAlphaHeld=false; exteriorRasterValid=false;
    tex().drawGameCaseControls(false);
    tex().drawGameCase(frame,alpha);
    launchCardStageMade();
    return launchCardGo(room,label);
}
// Called back: the stage's picture has the case and the hand again as they were.
void gameCaseLaunchHandHome() {
    const Pose pose{sinLerp(yaw&32767),cosLerp(yaw&32767),sinLerp(-420),cosLerp(-420),scale*zoom/4096,GameCaseRaster::RestLift,scale};
    for(int i=0;i<4 && tex().caseStageBusy(scale==4096);++i) swiWaitForVBlank();   // the last picture is still on its way
    drawInterior(pose);
    handCase();
    const bool straight=caseStraightNow; caseStraightNow=false;    // drawn on the stage itself, or in the arena
#if CASE_BODY
    if(straight) caseShow(caseWrote[0],caseWrote[1],caseWrote[2],caseWrote[3]);
#endif
    if(straight) tex().caseStageClose(caseWrote[0],caseWrote[1],caseWrote[2],caseWrote[3],false); else tex().drawGameCase(frame,alpha,scale);
#if CASE_BODY
    caseBatchEnds();
#endif
}
void gameCaseLaunchHandOver() { free(handRoom); handRoom=nullptr; paintPaused=false; lastVb=vblankCount; }
#endif
#if !CASE_OLD_GONE
bool gameCaseBeginQuickLaunch() {
    if(quickLaunch || details || !nativeSelection() || !gameCaseAvailable()) return false;
    ensureStore();   // without it the launch still plays, with a plain card
    handOverLook();
    trayCache.invalidate();
#if CASE_BODY
    if (comes == Comes::Flies) { topBoxDrop(); scale = 4096; velocity = 0; landingForget(); }   // it is there
    comes = Comes::No;
#if CASE_ASIDE
    aside = {};
#endif
#endif
    quickSource={scale,velocity,yaw,zoom,motionAge,automatic,wanted};
    quickMotion={};
    quickMotion.withCase=gameCaseEnabled() && scale>512 && !next.id[0] && selectedCase();
    quickLaunch=true;wanted=true;automatic=false;paintPaused=false;
    closedYaw=((yaw+16384)&32767)-16384;held={};
    if(!quickMotion.withCase)scale=0;
    interior.reset();settle={};interior.view=GameCaseInterior::View::Item;interior.selected=1;
    cartridgeLaunch={};lastVb=vblankCount;
    return true;
}
void gameCaseCancelQuickLaunch(){if(quickLaunch)quickMotion.returning=true;}
bool gameCaseQuickLaunchSettled(){return quickLaunch&&quickMotion.settled();}
bool gameCaseQuickLaunchReturning(){return quickLaunch&&!quickMotion.restored();}
void gameCaseEndQuickLaunch(bool committed) {
    if(!quickLaunch)return;
    if(!committed) {
        scale=quickSource.scale;velocity=quickSource.velocity;yaw=quickSource.yaw;zoom=quickSource.zoom;
        motionAge=quickSource.motionAge;automatic=quickSource.automatic;wanted=quickSource.wanted;
        // Clear the moved slot strip before releasing its staging ownership.
        if(!quickMotion.withCase && !gamePreviewOwnsTopScreen()){trayCache.arenaChanged();exteriorAlphaHeld=false;memset(alpha,0,sizeof(alpha));tex().drawGameCase(frame,alpha);}
    }
    interior.reset();settle={};cartridgeLaunch={};quickLaunch=false;lastVb=vblankCount-1;
    if(committed)paintPaused=true;
    closeContents();contentsId[0]=0;
#ifdef HOME_GUEST
    releaseClosedStore();
#endif
}
#endif
extern u16 *colorTable;
bool gameCaseBooklet(GameCaseBooklet &b) {
#if CASE_BODY
    if (!store || interior.view != GameCaseInterior::View::Item || interior.selected || interior.extraction < 4080 || !(contentsFlags & 1) || contentsComing()
        || !trayArtReady() || caseTrayWithout || !caseUnder.valid || colorTable) return false;
    b = {contents, contents + FacePixels, trayArt->under, held.yaw + look.yaw, held.zoom};
    return true;
#else
    return false;
#endif
}
#ifndef HOME_GUEST
const u16 *gameCaseFace(const char *key, bool back) { return !strcmp(current.id, key) && !next.id[0] && !asset && selectedCase() && (!back || (current.flags & 2 && !GameCaseDrawn::frontAlone(key))) ? current.pixels + back * FacePixels : nullptr; }
#endif
FILE *gameCaseFaceFile(const char *key, bool back) {
    char path[96]; unsigned char h[32];
    if (!*key) return nullptr;
    GameCaseDrawn::path(path, sizeof(path), key); cardVb = vblankCount;
    FILE *const f = fopen(path, "rb");
    if (!f || (artHeader(h, key, f) && (!back || (h[5] & 2 && !fseek(f, FacePixels * 2, SEEK_CUR))))) return f;
    fclose(f); return nullptr;
}
#if defined(HOME_GUEST) && CASE_BODY
// The manual that is read wants the room the moulded inside lies in (homeRoom.h): without it the reader had none for its page below, and came up as it was before it
// had one. The shut case is drawn without that inside, and one that lies open under the booklet is the reader's own picture meanwhile.
void gameCaseReaderTakes() {
#if LID_AHEAD
    lidAhead.drop(14);
#endif
    trayArtRelease();
}
void gameCaseReaderGives() { if (interior.view != GameCaseInterior::View::Closed) for (int i = 0; i < 2 && !trayArtReady() && !trayArtRefused; ++i) trayArtStep(TrayArtBytes); }
#endif
bool gameCaseBookletRests() { return interior.view == GameCaseInterior::View::Item && !interior.selected && interior.extraction == 4096 && gameCaseItemAvailable(0); }
void gameCaseBookletFaces() { GameCaseHandling::faceFront(hands, held.yaw); look = {}; }
