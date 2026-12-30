#include "navGames.h"
#include "navObjectScene.h"
#include "navLetters.h"
#include "fileBrowse.h"
#include "navFolderPreview.h"
#include "navObjectMotion.h"
#include "objectUnder.h"
#include "navFolderFace.h"
#include "navFolderPop.h"
#include "graphics/ThemeTextures.h"
#include "graphics/topSprites.h"
#include "graphics/topBox.h"
#include "graphics/Texture.h"
#include "common/twlmenusettings.h"
#include "ndsheaderbanner.h"
#include "iconTitle.h"
#include "navTrace.h"
#include "navCatalogue.h"
#include "navTransition.h"
#include "gamePreview.h"
#include <nds.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

extern volatile u32 vblankCount;

// What the white below a paused game's picture says, in the quick swap and above the row alike. brief: for a small card, without the first word.
void homePausedSince(time_t left, char *to, int size, bool brief) {
	if (!left) { snprintf(to, size, "Paused"); return; }
	char since[24]; const time_t now = time(nullptr); const long m = std::max(0L, long(now - left)) / 60, h = m / 60; const struct tm a = *localtime(&now), b = *localtime(&left);
	if (m < 1) snprintf(since, sizeof(since), "Just now");
	else if (h < 1) snprintf(since, sizeof(since), "%ld min ago", m);
	else if (a.tm_yday == b.tm_yday && a.tm_year == b.tm_year) snprintf(since, sizeof(since), "%ld hour%s ago", h, h == 1 ? "" : "s");
	else if (h < 48 && (a.tm_wday + 6) % 7 == b.tm_wday) snprintf(since, sizeof(since), "Yesterday");
	else { static constexpr char Months[] = "JanFebMarAprMayJunJulAugSepOctNovDec"; snprintf(since, sizeof(since), "%.3s %d", Months + b.tm_mon * 3, b.tm_mday); }
	if (!brief && (!strcmp(since, "Just now") || !strcmp(since, "Yesterday"))) since[0] |= 32;
	snprintf(to, size, brief ? "%s" : "Paused %s", since);
}

namespace {
NavObject::State state;
NavObject::Batch batch;           // 96 faces, ~10 KiB static; the object scene's own, never the case's
NavObject::Rect lastRect;         // where the previous frame drew (shadow included)
int lastShiftX = 0, lastShiftY = 0;   // where that picture was last placed: Back's charge (whole px)
int lastVariant = 0;                  // which of the charge rattle's poses was last placed
NavObject::Rect placedRect;           // the source window of the last placement (lastRect, or the rattle's)
// The ground shadow's own layer (navObjectMotion.h GroundLayer): composited apart
// from the body, and only when it changes. lastRect is the body alone.
NavObject::GroundLayer groundLayer;
NavObject::Rect lastGroundRect;       // where the ground was last composited (arena), and at what sideways shift
int lastGroundShiftX = 0;
u32 traceTicks() { return navTicks(); }
// The selected folder's face follows its bottom tile (navFolderFace.h).
NavFolderFace::Binding folderFace;
// What `slot`'s tile shows now. The VBlank pass steps these fields
// (playBannerSequence), so they are read together with it masked; the pixels
// they point at only ever change on this thread.
NavFolderFace::Frame faceFrame(int slot) {
    if (!isDirectory[slot] && iconMissing(slot)) {   // the "?" of its tile
        static struct { u16 palette[16]; u8 tiles[512]; } none; static bool made = false;
        if (made || (made = unknownIcon(none.palette, none.tiles))) { NavFolderFace::Frame f; f.bytes = none.tiles; f.palette = none.palette; f.epoch = bannerSlotEpoch[slot]; return f; }
    }
    const int irq = enterCriticalSection();
    const bool playing = bnriconisDSi[slot];
    const int bitmap = bnriconframenumY[slot], line = bnriconPalLine[slot], flip = bannerFlip[slot];
    const u32 epoch = bannerSlotEpoch[slot];
    leaveCriticalSection(irq);
    const sNDSBannerSlot &b = bnriconTile[slot];
    return NavFolderFace::pick(playing, bitmap, line, (flip & GL_FLIP_H) != 0, (flip & GL_FLIP_V) != 0, epoch,
                               b.icon, b.palette, b.dsi_icon, b.dsi_palette);
}
#if OBJECT_UNDER
// The object's shadow straight onto the stage (objectUnder.h). `straight`: the last picture was made so, and the arena
// holds the object alone. Whatever shows the arena itself (a held B, its rattle) asks for the shadow first.
ObjectUnder::Kept under; bool straight = false;
void shadowIntoArena(u16 *frame, u8 *alpha) {
    if (!straight) return;
    straight = false; const NavObject::Rect &b = groundLayer.body; if (b.empty()) return;
    const StageGround::Rect r = StageShadow::behind({b.x0, b.y0, b.x1, b.y1}, groundLayer.law, frame, alpha);
    if (!r.empty()) { lastRect.add(r.x0, r.y0); lastRect.add(r.x1 - 1, r.y1 - 1); }
}
#endif
void groundReset() {
    groundLayer = NavObject::GroundLayer{}; lastGroundRect = NavObject::Rect{}; lastGroundShiftX = 0;
#if OBJECT_UNDER
    straight = false;
#endif
}
// Back's charge rattle: the crouched picture and its two rattled poses, kept as
// three planes of one window of the arena. Poses 1 and 2 are rendered once, one
// per call, when the charge begins; after that the charge only places them.
struct RattleCache {
    u16 *px = nullptr; u8 *al = nullptr;
    NavObject::Rect rect; int w = 0, h = 0;
    bool ready[3] = {}; bool failed = false; uint32_t key = 0;
    const u16 *planePx(int v) const { return px + size_t(v) * w * h; }
    const u8 *planeAl(int v) const { return al + size_t(v) * w * h; }
    void release() { free(px); free(al); px = nullptr; al = nullptr; ready[0] = ready[1] = ready[2] = false; failed = false; key = 0; rect = NavObject::Rect{}; w = h = 0; }
} rattle;
// A rect of the arena as it lands on the screen when placed (dx, dy) over.
NavObject::Rect shifted(NavObject::Rect r, int dx, int dy) { if (!r.empty()) { r.x0 += dx; r.x1 += dx; r.y0 += dy; r.y1 += dy; } return r; }
// The ground's composite. Sideways placement (Back's tremble) moves the shadow
// with the object; the charge's sink is vertical, so the shadow stays on the
// floor. Returns the pixels composited (0: nothing to do).
u32 composeGround(const u16 *frame, const u8 *alpha, int shiftX, bool force) {
    if (!force && !groundLayer.changed && shiftX == lastGroundShiftX) return 0;
    NavObject::Rect touched = shifted(groundLayer.valid ? groundLayer.rect : NavObject::Rect{}, shiftX, 0);
    touched.unite(shifted(lastGroundRect, lastGroundShiftX, 0));
    if (!touched.empty() && !tex().drawObjectRectShifted(frame, alpha, touched.x0, touched.y0, touched.x1, touched.y1, shiftX, 0)) return 0;
    lastGroundRect = groundLayer.valid ? groundLayer.rect : NavObject::Rect{}; lastGroundShiftX = shiftX;
    return touched.pixels();
}
// While a row transition holds (listing in progress), the next paint is due no
// earlier than this many VBlanks after the previous paint COMPLETED.
//
// V34, from the hardware logs (ds/rig-responsive/folder-entry-latency-20260918):
// 1 was measured and does not throttle anything. One repaint costs 18 ms mean
// and 68 ms max (raster 11912/37236us + compose 6530/31226us, session-v25.log),
// i.e. 1-4 VBlanks on its own, so by the time the listing loop calls back the
// VBlank counter has ALREADY moved at least one past the completed paint and
// the gate is false every time. Entering a 15-subfolder folder spent 1273 ms of
// its 2006 ms inside bgOperations() for exactly this reason, and the same
// folder measured 819-886 ms on the builds that predate the object scene.
// The value is now a setting so the cadence can be swept on hardware without a
// rebuild; 4 (~67 ms between samples while loading) is the shipped default.
// It applies ONLY while navTransitionHolding() - the synchronous window between
// the A press and the row slide. Idle and selection motion never reach this
// gate, so the browsing animation the owner likes is untouched.
#ifndef NAV_OBJECT_HOLD_PAINT_VBLANKS
#define NAV_OBJECT_HOLD_PAINT_VBLANKS 4
#endif
// The build-time value is the fallback for a settings file that predates the
// knob; ms() supplies the live one, already clamped to 0..30 on load.
u32 holdPaintVblanks() {
    const int v = ms().navHoldPaintVblanks;
    return v >= 0 ? (u32)v : (u32)NAV_OBJECT_HOLD_PAINT_VBLANKS;
}
const NavObject::Trig trig{[](int a) { return int(sinLerp(a)); }, [](int a) { return int(cosLerp(a)); }};
// Copy the rattle window of the arena into plane v.
void rattleKeep(int v, const u16 *frame, const u8 *alpha) {
    u16 *dp = rattle.px + size_t(v) * rattle.w * rattle.h; u8 *da = rattle.al + size_t(v) * rattle.w * rattle.h;
    for (int y = 0; y < rattle.h; ++y) {
        const int ay = rattle.rect.y0 + y;
#if OBJECT_UNDER
        if (!(rattle.w & 3)) {   // (the window begins and ends at multiples of four)
            typedef StageRuns::Word Word; const int at = ay * GameCaseRaster::Width + rattle.rect.x0;
            StageRuns::copy(reinterpret_cast<Word *>(dp + y * rattle.w), reinterpret_cast<const Word *>(frame + at), rattle.w >> 1);
            StageRuns::copy(reinterpret_cast<Word *>(da + y * rattle.w), reinterpret_cast<const Word *>(alpha + at), rattle.w >> 2);
            continue;
        }
#endif
        memcpy(dp + y * rattle.w, frame + ay * GameCaseRaster::Width + rattle.rect.x0, rattle.w * sizeof(u16));
        memcpy(da + y * rattle.w, alpha + ay * GameCaseRaster::Width + rattle.rect.x0, rattle.w);
    }
    rattle.ready[v] = true;
}
// One step of getting the rattle ready: keep the crouched picture, or render
// one rattled pose. Called only while charging with the crouched pose painted,
// so the arena holds exactly that pose when plane 0 is taken.
void rattlePrepare(uint32_t key, u16 *frame, u8 *alpha) {
    if (rattle.failed) return;
    if (rattle.key != key) { rattle.release(); rattle.key = key; }
    if (!rattle.px) {
        if (lastRect.empty()) { rattle.failed = true; return; }
        NavObject::Rect r = lastRect;   // the crouched picture, with room for the papers' hop
        r.x0 = std::max(0, r.x0 - 4); r.y0 = std::max(0, r.y0 - 6);
        r.x1 = std::min(GameCaseRaster::Width, r.x1 + 4); r.y1 = std::min(GameCaseRaster::Height, r.y1 + 2);
#if OBJECT_UNDER
        r.x0 &= ~3; r.x1 = (r.x1 + 3) & ~3;   // (the arena is 192 wide)
#endif
        rattle.rect = r; rattle.w = r.x1 - r.x0; rattle.h = r.y1 - r.y0;
        const size_t n = size_t(rattle.w) * rattle.h;
        rattle.px = (u16 *)malloc(n * 3 * sizeof(u16)); rattle.al = (u8 *)malloc(n * 3);
        if (!rattle.px || !rattle.al) { rattle.release(); rattle.failed = true; return; }   // no rattle, still correct
        rattleKeep(0, frame, alpha);
        return;
    }
    for (int v = 1; v <= 2; ++v) {
        if (rattle.ready[v]) continue;
        NavObject::Slot &o = state.current();
        int saveLift[NavObject::Source::MaxChildren], saveSpin[NavObject::Source::MaxChildren];
        for (int ci = 0; ci < NavObject::Source::MaxChildren; ++ci) {
            saveLift[ci] = o.sheetLift[ci]; saveSpin[ci] = o.sheetSpin[ci];
            int dLift, dSpin; NavObject::rattleOffsets(v, ci, dLift, dSpin);
            o.sheetLift[ci] += dLift; o.sheetSpin[ci] += dSpin;
        }
        const NavObject::Rect drawn = NavObject::paint(state, batch, trig, frame, alpha, rattle.rect, NavObject::PaintAll, &groundLayer);
        for (int ci = 0; ci < NavObject::Source::MaxChildren; ++ci) { o.sheetLift[ci] = saveLift[ci]; o.sheetSpin[ci] = saveSpin[ci]; }
        rattleKeep(v, frame, alpha);
        // What this left in the arena must be cleared by the next full paint.
        lastRect.unite(drawn); lastRect.unite(rattle.rect);
        return;   // one render per call
    }
}
// Bounded per-object timing for native QA: accumulated on the main thread,
// reported once when the object leaves the stage (one short nav-log line per
// object) plus the existing 300-paint summary. Never touched from an IRQ.
struct Session {
    NavObject::Kind kind = NavObject::Kind::None; uint32_t id = 0, generation = 0;
    u32 paints = 0, skipped = 0, fullComposites = 0, holdPaints = 0, holdDeferred = 0, tickSum = 0, tickMax = 0, rasterSum = 0, rasterMax = 0, composeSum = 0, composeMax = 0, rectSum = 0, rectMax = 0, firstVb = 0;
    // The ground shadow (stageGround.h) and the cadence of the whole object.
    u32 groundSum = 0, groundMax = 0, groundPxSum = 0, groundPxMax = 0, groundSkips = 0, groundRectSum = 0, texShadeSum = 0, texShadeMax = 0;
    u32 gaps[4] = {};   // VBlanks between completed paints: 1, 2, 3, 4 or more. Steady = one bucket.
} session;
void sessionNote(const char *why) {
    if (!navTrace() || session.kind == NavObject::Kind::None) return;
    char note[240];
    snprintf(note, sizeof(note), "object: %s kind=%d id=%08lx gen=%lu frames=%lu paints=%lu skipped=%lu full=%lu hold=%lu/%lu tick=%lu/%luus raster=%lu/%luus compose=%lu/%luus rect=%lu/%lupx",
             why, int(session.kind), (unsigned long)session.id, (unsigned long)session.generation, (unsigned long)(vblankCount - session.firstVb),
             (unsigned long)session.paints, (unsigned long)session.skipped, (unsigned long)session.fullComposites, (unsigned long)session.holdPaints, (unsigned long)session.holdDeferred,
             (unsigned long)(session.paints ? session.tickSum / session.paints : 0), (unsigned long)session.tickMax,
             (unsigned long)(session.paints ? session.rasterSum / session.paints : 0), (unsigned long)session.rasterMax,
             (unsigned long)(session.paints ? session.composeSum / session.paints : 0), (unsigned long)session.composeMax,
             (unsigned long)(session.paints ? session.rectSum / session.paints : 0), (unsigned long)session.rectMax);
    navLogNote(note);
    // The same session's ground shadow and cadence, on a line of its own so the
    // line above keeps its shape for the existing log parsers.
    const u32 n = session.paints ? session.paints : 1;
    snprintf(note, sizeof(note), "object: ground kind=%d id=%08lx ground=%lu/%luus groundpx=%lu/%lu groundskips=%lu groundrect=%lu texshade=%lu/%lu gaps=1:%lu,2:%lu,3:%lu,4+:%lu",
             int(session.kind), (unsigned long)session.id,
             (unsigned long)(session.groundSum / n), (unsigned long)session.groundMax, (unsigned long)(session.groundPxSum / n), (unsigned long)session.groundPxMax,
             (unsigned long)session.groundSkips, (unsigned long)(session.groundRectSum / n), (unsigned long)(session.texShadeSum / n), (unsigned long)session.texShadeMax,
             (unsigned long)session.gaps[0], (unsigned long)session.gaps[1], (unsigned long)session.gaps[2], (unsigned long)session.gaps[3]);
    navLogNote(note);
}

bool paletted64(const Texture *t, unsigned frames) {
    return t && (t->type() & TextureType::Paletted) && t->texWidth() == 64 && t->texHeight() == 64 * frames
        && t->paletteLength() >= 2 && t->paletteLength() <= 16 && t->bytes() && t->palette();
}
// One line per change of (kind, id, flat, result); a repeated identical
// announcement (the idle loop re-announces every iteration under a preview
// gate) logs nothing. Bounded by selection changes, main thread only.
struct LastAnnounce { int kind = -1; uint32_t id = 0; bool flat = false; int result = -1; } lastAnnounce;
void announceTrace(int kind, uint32_t id, int slot, bool customIcon, bool flat, int result) {
    static const char *const names[] = {"staged", "kept", "none:game", "none:flat", "none:theme-tile", "none:slot"};
    if (!navTrace()) return;
    if (lastAnnounce.kind == kind && lastAnnounce.id == id && lastAnnounce.flat == flat && lastAnnounce.result == result) return;
    lastAnnounce = {kind, id, flat, result};
    char note[128];
    snprintf(note, sizeof(note), "object: select kind=%d id=%08lx slot=%d icon=%d flat=%d -> %s", kind, (unsigned long)id, slot, customIcon ? 1 : 0, flat ? 1 : 0, names[result]);
    navLogNote(note);
}
}

namespace {
// With the games' own row a folder's tile stands beside folders from elsewhere on the card: it is known by its own path, not by the row's.
uint32_t ofPath(std::string path) {
    while (!path.empty() && path.back() == '/') path.pop_back();
    const size_t at = path.find_last_of('/'); const std::string leaf = path.substr(at + 1); path.resize(at == std::string::npos ? 0 : at);
    return NavObject::identity(leaf.c_str()) ^ (NavObject::identity(path.c_str()) * 2654435761u);
}
}
uint32_t navObjectIdentity(const char *name) {
    if (NavGames::on() && NavGames::at() == NavGames::At::Row) {
        if (navLetterIs(name)) return ofPath(std::string("games:/") + name);
        const size_t n = strlen(name);
        for (const NavGames::Entry &e : NavGames::row().folders)
            if (e.path.size() > n && e.path[e.path.size() - n - 1] == '/' && !e.path.compare(e.path.size() - n, n, name)) return ofPath(NavGames::device() + e.path);
    }
    return NavObject::identity(name) ^ (NavObject::identity(ms().romfolder[ms().secondaryDevice].c_str()) * 2654435761u);
}

uint32_t navObjectHereIdentity() {
    if (NavGames::on() && (NavGames::at() == NavGames::At::Letter || (NavGames::at() == NavGames::At::Folder && NavGames::folderEndsInRow(ms().romfolder[ms().secondaryDevice]))))
        return ofPath(NavGames::at() == NavGames::At::Letter ? NavGames::key() : ms().romfolder[ms().secondaryDevice]);
    std::string path = ms().romfolder[ms().secondaryDevice];
    if (NavGames::at() == NavGames::At::Letter) return navObjectIdentity(NavGames::under().name.c_str());
    if (const std::string leaf = path.substr(path.rfind('/') + 1); NavGames::on() && NavGames::folderInRow(path) == path)   // as its tile in the row, wherever it lies
        return NavObject::identity(leaf.c_str()) ^ (NavObject::identity(NavGames::home().c_str()) * 2654435761u);
    const bool slash = path.size() > 1 && path.back() == '/';
    if (slash) path.pop_back();
    const size_t at = path.find_last_of('/');
    if (at == std::string::npos) return navObjectIdentity("..");
    const std::string leaf = path.substr(at + 1);
    path.resize(at + slash);
    return NavObject::identity(leaf.c_str()) ^ (NavObject::identity(path.c_str()) * 2654435761u);
}

#if NAV_FOLDER_POP
extern const char *navSlotFolder(int slot);                    // fileBrowse.cpp
// Where in the row this folder is, -1: not on this page.
int navObjectFolderAt(uint32_t id) {
    for (int slot = 0; slot < 40; ++slot) if (const char *const name = navSlotFolder(slot); name && navObjectIdentity(name) == id) return slot + ms().pagenum[ms().secondaryDevice] * 40;
    return -1;
}
// The folder beside the one that stands there, one step on that way, as its tile shows it.
bool navObjectBeside(int way, uint32_t &id, NavObject::Source &src, int &sheets, int &system) {
    const int slot = ms().cursorPosition[ms().secondaryDevice] + way; const char *const name = slot >= 0 && slot < 40 ? navSlotFolder(slot) : nullptr; const Texture *const box = tex().boxTexture(); if (!name || !paletted64(box, 2)) return false;
    id = navObjectIdentity(name); src.material = box->bytes(); src.materialPalette = box->palette(); src.materialColours = box->paletteLength(); sheets = system = 0;
    if (customIcon[slot] > 0) { const NavFolderFace::Frame f = faceFrame(slot); src.icon = f.bytes; src.iconPalette = f.palette; src.iconFlipX = f.flipX; src.iconFlipY = f.flipY; }
    else if (NavFolderPreview::hasIcon(slot)) { sheets = 1 + NavFolderPreview::cardsBehind(slot); system = NavFolderPreview::systemIcon(slot); src.icon = bnriconTile[slot].icon; src.iconPalette = bnriconTile[slot].palette; }
    return true;
}
#endif
#if NAV_HELD_CARD
static void heldRides();
#endif
void navObjectSelect(int kind, uint32_t id, int iconSlot, bool customIcon, bool flatArtShown) {
    NavObject::Source src;
    const Texture *box = tex().boxTexture();
    const bool boxOk = paletted64(box, 2), slotOk = iconSlot >= 0 && iconSlot < 40;
    NavObject::Kind k = kind == NavObjectFolder ? NavObject::Kind::Folder : NAV_TOP_BACK_ARROW && kind == NavObjectBack ? NavObject::Kind::Back : kind == NavObjectApp ? NavObject::Kind::App : NavObject::Kind::None;
    if (boxOk) { src.material = box->bytes(); src.materialPalette = box->palette(); src.materialColours = box->paletteLength(); }
    // The entry's own icon bytes: a folder's category art (only when it has
    // one), the native parent mark, or the application's banner icon.
    if (slotOk && k != NavObject::Kind::None && (k != NavObject::Kind::Folder || customIcon)) { src.icon = bnriconTile[iconSlot].icon; src.iconPalette = bnriconTile[iconSlot].palette; }
    // A folder's own art, and the icon on an app's plaque, is whatever the tile shows right now, flips included,
    // and from here on its face follows the tile (navFolderFace.h).
    if (slotOk && boxOk && !flatArtShown && ((k == NavObject::Kind::Folder && customIcon) || k == NavObject::Kind::App)) {
        const NavFolderFace::Frame f = faceFrame(iconSlot);
        src.icon = f.bytes; src.iconPalette = f.palette; src.iconFlipX = f.flipX; src.iconFlipY = f.flipY;
        folderFace.bind(id, iconSlot, f.epoch);
    } else folderFace.clear();
    int result = kind == NavObjectNone ? 2 : flatArtShown ? 3 : !slotOk ? 5 : !boxOk ? 4 : (state.current().kind == k && state.current().id == id) ? 1 : 0;
    if (!boxOk || !slotOk) k = NavObject::Kind::None;
#if NAV_FOLDER_POP
    if (!NavFolderPop::here()) { if (k == NavObject::Kind::Folder) k = NavObject::Kind::None; }   // no memory: the stage stays empty
    else {
        if (flatArtShown) NavFolderPop::vanish();
        else if (k == NavObject::Kind::Folder) { state.unwant(); const bool back = navBackTile(iconSlot); int sheets = 0; if (!customIcon && !back && NavFolderPreview::hasIcon(iconSlot)) { sheets = 1 + NavFolderPreview::cardsBehind(iconSlot); src.icon = bnriconTile[iconSlot].icon; src.iconPalette = bnriconTile[iconSlot].palette; } NavFolderPop::select(id, src, back, sheets, sheets ? NavFolderPreview::systemIcon(iconSlot) : 0); announceTrace(kind, id, iconSlot, customIcon, flatArtShown, NavFolderPop::onStage() ? 1 : 0); return; }
        else if (k == NavObject::Kind::None) NavFolderPop::unwant();
        else NavFolderPop::release();
    }
#endif
    state.select(k, id, src, flatArtShown);
#if NAV_HELD_CARD
    if (!flatArtShown && state.current().kind == NavObject::Kind::Held) heldRides();      // it makes room for this one
#endif
    if (flatArtShown) { lastRect = placedRect = NavObject::Rect{}; lastShiftX = lastShiftY = lastVariant = 0; rattle.release(); groundReset(); } // nothing of ours is on the stage any more
    announceTrace(kind, id, iconSlot, customIcon, flatArtShown, result);
}

#if NAV_HELD_CARD
constexpr uint32_t HeldId = 0x48454C44;
#include "navPrintRow.h"
// A folder has a stage of its own and is told apart (navObjectSelect does it for all the others): without it the folder stood on
// for good over the waiting game's tile, from the row of folders up to "Recently played".
void navHeldSelect(const u16 *other) {
    folderFace.clear(); NavObject::Source none;
    const u32 id = other ? u32(other) : HeldId;
    if (state.current().kind == NavObject::Kind::Held && state.presence > 0 && state.current().id != id) {
        if (printSource(id)) printCaption(id, true);
#ifdef HOME_GUEST_HW
        if (id == HeldId) topHeldPhotoStep(192);      // it joins cards that are on their way already, and quick swap or a page had the room of its small picture: shrunk anew in every refresh, the two of them were cut through
#endif
        const int irq = enterCriticalSection();       // the cards may be on their way by themselves
        printSlide.change(state.current().id, id, state.held.dir, verticalStep, asideX, asideY); asideX = asideY = 0;
        state.landHeld(id); state.held.arrive();
        state.lastPaintKey = printRides;
        leaveCriticalSection(irq);
    }
    state.select(NavObject::Kind::Held, id, none, false);
#if NAV_FOLDER_POP
    if (NavFolderPop::here()) NavFolderPop::release();
#endif
    printRideBegins();
}
static void heldRides() { printRideBegins(); }
// Up or down leads to another game or to a folder: it goes at once.
void navHeldGoes() {
#if NAV_FOLDER_POP
    if (NavFolderPop::wanted()) { NavFolderPop::unwant(); return; }
#endif
    if (state.current().kind != NavObject::Kind::Held || state.wantedKind != NavObject::Kind::Held) return;
    state.unwant(); printRideBegins();
}
void navHeldRideEnds() { printRides = false; while (printRiderRuns) swiWaitForVBlank(); }
void navHeldLand(const u16 *other, bool whole) {   // painted again: another visit has another picture
    printRides = false;
#if NAV_FOLDER_POP
    NavFolderPop::vanish(); ThemeTextures::stageMoved();   // a folder at rest leaves without it, and its lower edge stood on under the card
#endif
    folderFace.clear(); state.landHeld(other ? u32(other) : HeldId); state.held.land(whole); state.lastPaintKey = 0;
    printSlide = {};
}
// A visit without a picture has no card: off the stage and no longer wanted (reset() alone keeps the wish, and the next
// tick brought it in again, black). What was painted stays known, so that tick gives the theme its top screen back.
void navHeldDrop() { folderFace.clear(); state.unwant(); const bool painted = state.lastPaintValid; state.reset(); state.lastPaintValid = painted; }
void navHeldStep(bool right) { verticalStep = false; state.held.dir = right ? 1 : -1; }
void navHeldVertical(bool down) { verticalStep = true; state.held.dir = down ? 1 : -1; }
bool navHeldOnStage() { return navObjectOnStage() && (state.current().kind == NavObject::Kind::Held || state.staging().kind == NavObject::Kind::Held); }
bool navHeldMoves() { return state.current().kind == NavObject::Kind::Held && printMoves(); }
bool navHeldPainted() { return state.lastPaintValid && state.lastPaintKey; }
bool navHeldComes() {
    if (state.wantedKind != NavObject::Kind::Held) return false;
    return state.current().kind != NavObject::Kind::Held || (!state.held.landed && state.held.age < NavObject::HeldMotion::RestTicks);
}
bool navHeldLeaves() { return state.current().kind == NavObject::Kind::Held && state.wantedKind != NavObject::Kind::Held && navObjectOnStage(); }
bool navHeldStands() { return state.current().kind == NavObject::Kind::Held && state.wantedKind == NavObject::Kind::Held && state.presence >= NavObject::Max && !state.presenceVel && state.held.settled() && !printSlide.active() && !printAway; }
bool navObjectStandsWhole() {
    const auto kind = state.current().kind;
    return kind != NavObject::Kind::None && kind != NavObject::Kind::Held && state.wantedKind == kind && state.presence >= NavObject::Max && !state.presenceVel && state.lastPaintValid && !gamePreviewOwnsTopScreen()
#if NAV_FOLDER_POP
        && !NavFolderPop::onStage()
#endif
        ;
}
int navHeldSide() { return state.held.dir; }
void navHeldWhole(u16 *frame, u8 *alpha) {   // its shadow lies on the stage alone: whoever takes the card from the arena takes the shadow with it
#if OBJECT_UNDER
    const NavObject::Rect &b = groundLayer.body;
    if (straight && !b.empty()) ObjectUnder::firm(alpha, {b.x0, b.y0, b.x1, b.y1});
    shadowIntoArena(frame, alpha);
#endif
}
#endif

void navObjectPrepare() {
#if NAV_FOLDER_POP
    NavFolderPop::here();
#endif
}
bool navObjectPaper(const u8 *icon, const u16 *palette, uint32_t folder, float *board, float *inside, float &night) {
#if NAV_FOLDER_POP
    NavObject::Source src; const Texture *box = tex().boxTexture(); NavFolderPop::Paper p;
    if (!paletted64(box, 2)) return false;
    src.material = box->bytes(); src.materialPalette = box->palette(); src.materialColours = box->paletteLength(); src.icon = icon; src.iconPalette = palette;
    if (!NavFolderPop::paper(src, folder, p)) return false;
    for (int i = 0; i < 3; ++i) { board[i] = p.board[i]; inside[i] = p.inside[i]; } night = p.night; return true;
#else
    return false;
#endif
}
bool navObjectFolderStands() {
#if NAV_FOLDER_POP
    return NavFolderPop::stands();
#else
    return false;
#endif
}
bool navObjectFolderPops() {
#if NAV_FOLDER_POP
    return NavFolderPop::here();
#else
    return false;
#endif
}
bool navObjectFolderAwaited(uint32_t id) {
#if NAV_FOLDER_POP
    return NavFolderPop::awaited(id);
#else
    return false;
#endif
}
void navObjectFolderBegins() {
#if NAV_FOLDER_POP
    if (NavFolderPop::here()) NavFolderPop::begins();
#endif
}
bool navObjectFolderOpens() {
#if NAV_FOLDER_POP
    return NavFolderPop::opens();
#else
    return false;
#endif
}
bool navObjectFolderReturns() {
#if NAV_FOLDER_POP
    return NavFolderPop::comesBack();
#else
    return false;
#endif
}
bool navObjectFolderHolds() {
#if NAV_FOLDER_POP
    return NavFolderPop::holds();
#else
    return false;
#endif
}
bool navObjectFolderBrings() {
#if NAV_FOLDER_POP
    return NavFolderPop::brings();
#else
    return false;
#endif
}
bool navObjectFolderWanted() {
#if NAV_FOLDER_POP
    return NavFolderPop::wanted();
#else
    return state.current().kind == NavObject::Kind::Folder;
#endif
}
void navObjectRenamed(uint32_t from, uint32_t to) {
#if NAV_FOLDER_POP
    if (NavFolderPop::here()) NavFolderPop::renamed(from, to);
#endif
}
void navObjectReceive(const NavFolderContents::Sample &what) {
#if NAV_FOLDER_POP
    if (NavFolderPop::here()) NavFolderPop::receive(what);
#endif
}
void navObjectBring(const NavFolderContents::Sample &row) {
#if NAV_FOLDER_POP
    if (NavFolderPop::here()) NavFolderPop::bring(navObjectHereIdentity(), row);
#endif
}
void navObjectRowComes(int slot) {
#if NAV_FOLDER_POP
    NavFolderPop::rowComes(slot);
#endif
}
bool navObjectTileFace(int slot, NavObjectFace &face) {
    if (isDirectory[slot] && customIcon[slot] <= 0) return false;
    const NavFolderFace::Frame f = faceFrame(slot); face = {f.bytes, f.palette, f.flipX, f.flipY}; return f.bytes && f.palette;
}
void navObjectGamesVBlank() {
#if NAV_FOLDER_POP
    NavFolderPop::gamesVBlank();
#endif
}
void navObjectCommit(int action, uint32_t id) {
#if NAV_FOLDER_POP
    if (NavFolderPop::here()) { if (action == NavObjectReturn) NavFolderPop::back(navObjectHereIdentity()); else NavFolderPop::enter(id); }
#endif
    state.commit(action == NavObjectReturn ? NavObject::Action::Back : NavObject::Action::Enter, id);
}
void navObjectRelease() { folderFace.clear(); state.release(); announceTrace(NavObjectNone, 0, -1, false, false, 2);
#if NAV_FOLDER_POP
    if (NavFolderPop::here()) NavFolderPop::release();
#endif
}
// The last VBlank the object owned the arena (navObjectTick() returned true):
// a look can start only on an object that is being drawn (not one frozen under
// Details, per-game settings or quick launch of its row).
static u32 ownedVb = 0;
bool navObjectLook(int holdTicks) {
    const bool drawn = vblankCount - ownedVb <= 4;   // a pass can span a few VBlanks while loading
#if NAV_FOLDER_POP
    if (NavFolderPop::look(drawn, holdTicks)) return true;
#endif
    return state.look.press(drawn && state.lookCanAct(), holdTicks);
}
#if NAV_FOLDER_POP
bool navObjectLooking() { return !state.look.idle() || NavFolderPop::looking(); }
#else
bool navObjectLooking() { return !state.look.idle(); }
#endif
// The carry's beats (navObjectCarry.h): a lift (or Back's refusal) is taken by
// the object only while it is being drawn, like the look.
bool navObjectCarryBeat(int event, int arg) {
    const NavObject::CarryEvent e = NavObject::CarryEvent(event);
#if NAV_FOLDER_POP
    if (NavFolderPop::onStage()) return (vblankCount - ownedVb <= 4 || NavFolderPop::carried()) && NavFolderPop::carry(e, arg);
#endif
    // Once it holds a carry, every beat of that carry is taken, drawn lately or
    // not: the main loop can stall for a few frames (the drop's save holds the
    // top screen still; the bar's battery redraw took 4 frames once a second on
    // the rig, v59e41) and a step pressed then was dropped - its turn and riffle
    // never came. A carried object must never miss a beat or be left up in the air.
    const bool drawn = vblankCount - ownedVb <= 4 || (e != NavObject::CarryEvent::Lift && e != NavObject::CarryEvent::Refuse && state.carry.held);
    return drawn && state.carryBeat(e, arg);
}
void navObjectLookRelease() {
    state.look.release();
#if NAV_FOLDER_POP
    NavFolderPop::lookRelease();
#endif
}
bool navObjectCrouching() { return state.leaving && state.hop == 0 && state.crouch < NavObject::CrouchTicks; }
#if NAV_FOLDER_POP
bool navObjectQuietFor(int ticks) { return state.quietFor(ticks) && NavFolderPop::still(); }
#else
bool navObjectQuietFor(int ticks) { return state.quietFor(ticks); }
#endif
#if NAV_FOLDER_POP
void navObjectReset() { state.reset(); topBoxUnready(); NavFolderPop::vanish(); }
#else
void navObjectReset() { state.reset(); topBoxUnready(); }
#endif
void navObjectTaken() {
    folderFace.clear(); state.unwant(); state.reset(); state.lastPaintValid = true; state.lastPaintKey = 0;
    lastRect = placedRect = NavObject::Rect{}; lastShiftX = lastShiftY = lastVariant = 0; rattle.release(); groundReset();
#if NAV_FOLDER_POP
    NavFolderPop::vanish(true);
#endif
}
void navObjectThemeCame() {
#if NAV_FOLDER_POP
    NavFolderPop::themeCame();
#endif
}
bool navObjectDressed() {
#if NAV_FOLDER_POP
    return NavFolderPop::dressed();
#else
    return true;
#endif
}
void navObjectRepaint() {
    state.lastPaintValid = false;
#if NAV_FOLDER_POP
    NavFolderPop::repaint();
#endif
}
#if NAV_FOLDER_POP
bool navObjectWanted() { return state.wantedKind != NavObject::Kind::None || NavFolderPop::wanted(); }
#else
bool navObjectWanted() { return state.wantedKind != NavObject::Kind::None; }
#endif
// On the stage still, and nothing asks for it any more: its motion off it is all that is left.
#if NAV_FOLDER_POP
bool navObjectLeaving() { return navObjectOnStage() && state.wantedKind == NavObject::Kind::None && !NavFolderPop::wanted(); }
bool navObjectMoves() { return navObjectLeaving() || (NavFolderPop::onStage() && !NavFolderPop::still()); }
bool navObjectOnStage() { return state.presence > 0 || state.presenceVel != 0 || state.lastPaintValid || NavFolderPop::onStage(); }
#else
bool navObjectLeaving() { return navObjectOnStage() && state.wantedKind == NavObject::Kind::None; }
bool navObjectMoves() { return navObjectLeaving(); }
bool navObjectOnStage() { return state.presence > 0 || state.presenceVel != 0 || state.lastPaintValid; }
#endif

#if NAV_FOLDER_POP
bool navObjectFolderShape(TopBoxShape &s) { return NavFolderPop::shape(s); }
bool navObjectStands() { return (NavFolderPop::stands() && NavFolderPop::still()) || (state.visible() && state.presence == NavObject::Max && !state.presenceVel && state.lastPaintValid); }
#else
bool navObjectFolderShape(TopBoxShape &) { return false; }
bool navObjectStands() { return state.visible() && state.presence == NavObject::Max && !state.presenceVel && state.lastPaintValid; }
#endif

static bool objectTick(int elapsed, u16 *frame, u8 *alpha);
bool navObjectTick(int elapsed, u16 *frame, u8 *alpha) {
    const bool owned = objectTick(elapsed, frame, alpha);
    if (owned) ownedVb = vblankCount;
    return owned;
}
static bool objectTick(int elapsed, u16 *frame, u8 *alpha) {
    const bool trace = navTrace();
#if NAV_HELD_CARD
    state.ridden = printRides;
#endif
    // The case backdrop is prepared incrementally by drawGameCase; like the
    // case, the object waits (staging meanwhile) until it is ready.
    const bool backdropReady = tex().gameCaseBackdropReady();
    const u32 t0 = trace ? navTicks() : 0;
    // Before the tick, so a frame the tile stepped to lands in this paint. Kept
    // across navObjectReset(): the folder is still wanted, and an object staged
    // again afterwards picks the face straight back up.
#if NAV_FOLDER_POP
    if (folderFace.bound() && NavFolderPop::wanted()) { NavFolderPop::Face pop; folderFace.refresh(pop, faceFrame(folderFace.slot)); }
    else
#endif
    if (folderFace.bound()) folderFace.refresh(state, faceFrame(folderFace.slot));
#if NAV_FOLDER_POP
    // The new folder draws straight onto the stage, by itself. What stood there before goes its own way first.
    if (NavFolderPop::wanted() || NavFolderPop::onStage()) {
        if (!backdropReady) { memset(alpha, 0, GameCaseRaster::Pixels); tex().drawGameCase(frame, alpha); NavFolderPop::awaits(elapsed); return true; }
        const bool bare = !state.active() && !state.lastPaintValid && !topBoxBusy();
        if (NavFolderPop::tick(elapsed, frame, alpha, bare)) { state.tick(elapsed, false); return true; }
        if (bare) return false;
    } else NavFolderPop::prepare();
#endif
#if NAV_HELD_CARD
    // Home's page is not up yet: the card is the photo at rest until it is, and its motion begins with it. (It ran on
    // behind the photo: the page came up with a card some ticks into its landing, a jump under the change.)
#ifndef HOME_GUEST_HW
    const bool active = state.tick(elapsed, backdropReady && !topBoxBusy());
#else
    const bool waits = topSpritesHeld() && state.current().kind == NavObject::Kind::Held && state.wantedKind == NavObject::Kind::Held && state.presence > 0;
    if (waits) state.held.land(state.held.whole || state.held.frame == NavObject::HeldMotion::Whole);      // (white that has grown stays: out of quick swap an older game's card lost its edge and it grew once more)
    const bool active = waits ? state.active() : state.tick(elapsed, backdropReady);
#endif
#else
    const bool active = state.tick(elapsed, backdropReady && !topBoxBusy());   // what comes next waits until the last one has gone
#endif
    const u32 tickUs = trace ? navTicksToUs(navTicks() - t0) : 0;
    if (!backdropReady && state.wantedKind != NavObject::Kind::None && !state.lastPaintValid) {
        memset(alpha, 0, GameCaseRaster::Pixels); tex().drawGameCase(frame, alpha); return true; // advances the backdrop rows
    }
    if (trace && (state.current().kind != session.kind || state.current().id != session.id || state.current().generation != session.generation)) {
        sessionNote("left");
        session = Session{}; session.kind = state.current().kind; session.id = state.current().id; session.generation = state.current().generation; session.firstVb = vblankCount;
    }
    if (!active) {
        if (state.lastPaintValid) {
            // The object has left: give the theme its top screen back once.
            topBoxUnready();
            memset(alpha, 0, GameCaseRaster::Pixels);
            tex().drawGameCase(frame, alpha);
#if NAV_HELD_CARD
            printWide = printAway = false;
#endif
            state.lastPaintValid = false; lastRect = placedRect = NavObject::Rect{}; lastShiftX = lastShiftY = lastVariant = 0; rattle.release(); groundReset();
            if (trace) { sessionNote("cleared"); session = Session{}; }
            return true;
        }
        return false;
    }
    uint32_t key = state.paintKey();
#if NAV_HELD_CARD
    if (state.current().kind != NavObject::Kind::Held) { printRides = false; printsOff(); }
    else if (printRideBegins()) return true;
    else {
#ifdef HOME_GUEST_HW
        if (!state.held.landed) topHeldPhotoStep(64);   // never beside the landing's own pictures: until then its own rows are drawn, which look the same
#endif
        key = state.current().id ^ (state.presence * 65537u) ^ (state.held.frame << 16) ^ (vblankCount / 3600);
        if (printSlide.active()) key ^= vblankCount * 7919u;
    }
#endif
    const NavObject::Placement place = NavObject::chargePlacement(state.leaving, state.crouch, state.hop, state.charge);
    // Back's arrow is pre-rendered, so its POWER-tap look is a lean by placement
    // (navObjectLook.h): the same re-placing as the charge, no raster.
    const bool backLook = state.current().kind == NavObject::Kind::Back;
    // Its refused lift's "no" is placement too (navObjectCarry.h).
    const int shiftX = place.dx + (backLook ? state.look.placeX() + state.carry.placeX() : 0), shiftY = place.dy + (backLook ? state.look.placeY() : 0);
    // Back's charge tremble: the last picture, placed a pixel over. No raster,
    // so it runs every frame even while a listing holds the menu (one full
    // paint in four there, at ~80% of a frame each) - including the frames
    // whose new pose that hold is deferring.
    // The charge rattle: once plane 0 is kept the arena is scratch (rattled
    // poses are rendered into it), so every charge placement reads the planes.
    const bool charging = state.leaving && state.hop == 0 && state.crouch == NavObject::CrouchTicks;
    if (!charging && rattle.px) rattle.release();
#if OBJECT_UNDER
    if (charging) shadowIntoArena(frame, alpha);
#endif
    if (charging && state.lastPaintValid && key == state.lastPaintKey) rattlePrepare(key, frame, alpha);
    int variant = charging ? NavObject::chargeRattle(state.leaving, state.crouch, state.hop, state.charge) : 0;
    if (!rattle.ready[variant]) variant = 0;
    auto replace = [&]() {
        if ((shiftX == lastShiftX && shiftY == lastShiftY && variant == lastVariant) || !state.lastPaintValid) return;
        topBoxUnready();   // its outline is not where it was painted
#if OBJECT_UNDER
        shadowIntoArena(frame, alpha);
#endif
        const bool fromPlanes = charging && rattle.ready[0];
        const NavObject::Rect src = fromPlanes ? rattle.rect : lastRect;
        NavObject::Rect touched = shifted(src, shiftX, shiftY); touched.unite(shifted(placedRect.empty() ? lastRect : placedRect, lastShiftX, lastShiftY));
        const bool ok = fromPlanes
            ? tex().drawObjectRectFrom(rattle.planePx(variant), rattle.planeAl(variant), rattle.w, rattle.rect.x0, rattle.rect.y0, rattle.w, rattle.h,
                                       touched.x0, touched.y0, touched.x1, touched.y1, shiftX, shiftY)
            : tex().drawObjectRectShifted(frame, alpha, touched.x0, touched.y0, touched.x1, touched.y1, shiftX, shiftY);
        if (ok) { lastShiftX = shiftX; lastShiftY = shiftY; lastVariant = fromPlanes ? variant : 0; placedRect = src; }
        composeGround(frame, alpha, shiftX, false);
    };
    if (state.lastPaintValid && key == state.lastPaintKey) {
        if (shiftX == lastShiftX && shiftY == lastShiftY && variant == lastVariant) { ++state.stats.skippedPaints; ++session.skipped; return true; }
        replace(); return true;
    }
    // Bounded cadence while a row transition holds: the listing loops call the
    // background service once per directory entry, and every call that found
    // a new pose repainted the open folder (raster and compose, 18-50 ms on
    // the DSi) - the size-dependent hold the test DSi reported. Springs and idle life
    // keep ticking with real elapsed time above (state.tick() ran before this
    // gate), so the motion itself never slows down - only the SAMPLING of it is
    // bounded: the next paint waits until holdPaintVblanks() VBlanks have passed
    // since the last paint completed. Audio and input service in the caller are
    // untouched, and the first paint of a presentation is never deferred
    // (lastPaintValid is false until it has happened), so the folder's opening
    // frame still appears immediately.
    static u32 lastPaintVb = 0;
    const bool holding = navTransitionHolding();
    if (holding && state.lastPaintValid && vblankCount - lastPaintVb < holdPaintVblanks()) { ++session.holdDeferred; replace(); return true; }
#if NAV_HELD_CARD
    if (state.current().kind == NavObject::Kind::Held) {
        printStep(elapsed);
        if (state.lastPaintValid && !shiftX && !shiftY && !lastShiftX && !lastShiftY && (printWide || printMoves())) {
            NavObject::Rect was = placedRect; was.unite(lastRect);
            if (printAcross(was)) {
                groundReset(); lastRect = placedRect = NavObject::Rect{0, 0, NavObject::Width, NavObject::Height};       // (the arena's next picture finds dots anywhere)
                lastVariant = 0; state.lastPaintKey = printMoves() ? key : ~key; lastPaintVb = vblankCount; topBoxUnready();
                ++state.stats.paints; if (holding) ++session.holdPaints;
                return true;
            }
        }
    }
#endif
    const u32 start = trace ? navTicks() : 0;
    const u32 previousPaintVb = lastPaintVb;
    NavObject::texShadePixels = 0;
    // A case/preview/flat-art handoff can leave a larger image in this shared
    // arena. Our old dirty rectangle describes only our own prior paint.
    // Acquire a clean alpha plane before the first full-stage composite.
    if (!state.lastPaintValid) { memset(alpha, 0, GameCaseRaster::Pixels); groundReset(); }
    groundLayer.ticks = trace ? traceTicks : nullptr;
#if OBJECT_UNDER
    const NavObject::Kind kind = state.current().kind;
    groundLayer.apart = state.lastPaintValid && !charging && !shiftX && !shiftY && !lastShiftX && !lastShiftY && !lastVariant
                        && (kind == NavObject::Kind::Folder || kind == NavObject::Kind::App || kind == NavObject::Kind::Held) && tex().objectStageOpen(nullptr);
    groundLayer.law = StageShadow::Law{}; groundLayer.body = NavObject::Rect{};
#endif
    const NavObject::Rect drawn =
#if NAV_HELD_CARD
        state.current().kind == NavObject::Kind::Held ? printPaint(frame, alpha) :
#endif
        NavObject::paint(state, batch, trig, frame, alpha, lastRect, NavObject::PaintAll, &groundLayer);
    const u32 rasterUs = trace ? navTicksToUs(navTicks() - start) : 0;
    if (batch.overflowed && trace) navLogNote("object: face capacity exceeded");
    NavObject::Rect touched = shifted(drawn, shiftX, shiftY); touched.unite(shifted(placedRect.empty() ? lastRect : placedRect, lastShiftX, lastShiftY)); touched.unite(shifted(lastRect, lastShiftX, lastShiftY));
    const u32 composeStart = trace ? navTicks() : 0;
    // First frame of a presentation establishes the backdrop over the whole
    // stage (one full composite); every later frame touches only the union
    // of the previous and current rectangles.
    bool full = !state.lastPaintValid;
    int placedX = shiftX, placedY = shiftY;
#if OBJECT_UNDER
    ThemeTextures::ObjectStage stage; NavObject::Rect onStage = drawn;
    if (groundLayer.apart && tex().objectStageOpen(&stage)) {
        if (!straight || !stage.again) { NavObject::Rect was = placedRect; was.unite(lastRect); under.begin({was.x0, was.y0, was.x1, was.y1}); }
        const NavObject::Rect &b = groundLayer.body;
        const StageGround::Rect sent = ObjectUnder::draw({stage.first, stage.back, stage.colours}, frame, alpha, {b.x0, b.y0, b.x1, b.y1}, groundLayer.law, groundLayer.solid, under);
        tex().objectStageClose(stage, sent.x0, sent.y0, sent.x1, sent.y1);
        const StageGround::Rect r = under.touched(); onStage = NavObject::Rect{}; if (!r.empty()) { onStage.add(r.x0, r.y0); onStage.add(r.x1 - 1, r.y1 - 1); }
        straight = true;
    } else
#endif
    if (!full && !tex().drawObjectRectShifted(frame, alpha, touched.x0, touched.y0, touched.x1, touched.y1, shiftX, shiftY)) full = true;
    u32 groundComposed = 0;
    if (!full) groundComposed = composeGround(frame, alpha, shiftX, false);
    if (full) { tex().drawGameCase(frame, alpha, NavObject::Max); placedX = placedY = 0;
                lastGroundRect = groundLayer.valid ? groundLayer.rect : NavObject::Rect{}; lastGroundShiftX = 0; }
    const u32 composeUs = trace ? navTicksToUs(navTicks() - composeStart) : 0;
#if NAV_HELD_CARD
    printWide = printAway = false;
#endif
#if OBJECT_UNDER
    lastRect = drawn; lastShiftX = placedX; lastShiftY = placedY; lastVariant = 0; state.lastPaintKey = key;
    if (!groundLayer.apart) straight = false;
    placedRect = straight ? onStage : drawn;
    state.lastPaintValid = true; lastPaintVb = vblankCount;
#else
    lastRect = drawn; lastShiftX = placedX; lastShiftY = placedY; lastVariant = 0; placedRect = drawn; state.lastPaintKey = key; state.lastPaintValid = true; lastPaintVb = vblankCount;
#endif
    if (holding) ++session.holdPaints;
    // The row owns both ends of a slide. The early box sprite would
    // otherwise grab the old print on key-down and shrink it to a point.
#if QUICK_SWAP && NAV_HELD_CARD
    if (state.current().kind == NavObject::Kind::Held) topBoxUnready();
    else
#endif
    if (placedX || placedY || state.leaving || state.presence <= 0) topBoxUnready();
    else {
        NavObject::Rect all = drawn; all.unite(lastGroundRect);
        tex().stageObjectReady(alpha, all.x0, all.y0, all.x1, all.y1, std::max(4, std::min(state.presence, NavObject::Max) * 23 / NavObject::Max));
    }
    if (trace) {
        const u32 groundUs = navTicksToUs(groundLayer.spent), shade = NavObject::texShadePixels;
        session.groundSum += groundUs; session.groundMax = std::max(session.groundMax, groundUs);
        if (groundLayer.changed) { session.groundPxSum += u32(groundLayer.px); session.groundPxMax = std::max<u32>(session.groundPxMax, u32(groundLayer.px)); }
        else ++session.groundSkips;
        session.groundRectSum += groundComposed;
        session.texShadeSum += shade; session.texShadeMax = std::max(session.texShadeMax, shade);
        if (session.paints) { const u32 gap = vblankCount - previousPaintVb; ++session.gaps[gap <= 1 ? 0 : gap == 2 ? 1 : gap == 3 ? 2 : 3]; }
        ++session.paints; session.tickSum += tickUs; session.tickMax = std::max(session.tickMax, tickUs);
        session.rasterSum += rasterUs; session.rasterMax = std::max(session.rasterMax, rasterUs);
        session.composeSum += composeUs; session.composeMax = std::max(session.composeMax, composeUs);
        session.rectSum += touched.pixels(); session.rectMax = std::max<u32>(session.rectMax, touched.pixels()); if (full) ++session.fullComposites;
    }
    if (++state.stats.paints % 300 == 0 && trace) {
        char note[160];
        snprintf(note, sizeof(note), "object: paints=%lu skipped=%lu swaps=%lu retargets=%lu rejected=%lu stale=%lu resets=%lu last=%luus",
                 (unsigned long)state.stats.paints, (unsigned long)state.stats.skippedPaints, (unsigned long)state.stats.swaps,
                 (unsigned long)state.stats.retargets, (unsigned long)state.stats.rejectedCommits, (unsigned long)state.stats.staleDrops,
                 (unsigned long)state.stats.resets, (unsigned long)navTicksToUs(navTicks() - start));
        navLogNote(note);
    }
    return true;
}

uint32_t navObjectGenerationFor(uint32_t id) {
#if NAV_FOLDER_POP
    if (const uint32_t g = NavFolderPop::generation(id)) return g;
#endif
    if (state.staging().kind == NavObject::Kind::Folder && state.staging().id == id) return state.staging().generation;
    if (state.current().kind == NavObject::Kind::Folder && state.current().id == id) return state.current().generation;
    return 0;
}

// A folder's own immediate children arrive on their own bounded schedule
// (navFolderContents.h's staged scan, arbitrated through
// NavFolderContentsCoordinator), independent of the select() that put the
// folder itself on stage - the sample this call receives can finish a few
// ticks (or, for an uncached folder, dozens) after the folder was selected,
// possibly after the user left and came back to the SAME id with a new
// generation, or after a retarget moved staging on to a different identity
// altogether. The actual identity-matching decision - (id, generation)
// against whichever of our two slots still wants it, converting immediately
// rather than through stage() (which never runs on current()) - lives in
// State::attachChildren (navObjectMotion.h), so it is host-testable; this
// platform glue, which pulls in gl2d.h through ThemeTextures.h and so cannot
// itself be compiled on the host, is reduced to a trivial pass-through.
void navObjectAttachChildren(int /*device*/, uint32_t id, uint32_t generation, const NavFolderContents::Sample &sample) {
#if NAV_FOLDER_POP
    if (NavFolderPop::children(id, generation, sample)) return;
#endif
    if (!sample.ready) return;                                 // (only the folder above shows them one by one)
    state.attachChildren(id, generation, sample);
}
