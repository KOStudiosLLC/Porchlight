#pragma once
// Top-screen non-game objects: folders, the parent (Back) entry and non-game
// applications. Pure state, staging and painting; no I/O, no allocation, no
// platform calls. The target glue (navObjectScene) and the host oracle drive
// exactly this code.
//
// Ownership: the object scene paints into the case's frame/alpha arena only
// when the case is fully idle.
// Each staged object carries a generation; paint only ever reads the current
// generation, and staging that finishes for an older generation is discarded
// before its slot is reused. Borrowed icon bytes are copied at select().
//
// Geometry (revision 4): real shaped objects, no tile backgrounds.
//  Folder: back panel with a top-left tab, a contents card carrying the
//          category art, and a front panel hinged along the bottom edge whose
//          opening angle is an animation capability only (select peek, enter,
//          return, deselect); the front panel carries the seated category art.
//  Back:   a freestanding extruded curved return arrow in the native mark's
//          pose and palette, with visible thickness and shaded sides.
//  App:    provisional icon plaque (the app's own icon with a rim in its own
//          dominant colour) pending design review.
// Rendering: a purpose-built span rasterizer over pre-lit textures (no per-
// pixel lighting or depth test; painter order by projected depth), tracked
// dirty rectangles so the composite touches only what changed. The raster
// hot path carries GAME_CASE_ARM (ARM code, as the case rasterizer does);
// on the host the attribute is empty, so host output is unchanged by it.
#include "navFolderSwitch.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include "gameCaseInterior.h"
#include "gameCaseRaster.h"
#include "stageLight.h"
#include "stageGround.h"
#include "stageShadow.h"
#include "stageRuns.h"
#ifndef NAV_OBJECT_SMOOTH
#define NAV_OBJECT_SMOOTH 1   // the plaque's edges (drawBatch): 0: stepped, as they were
#endif
#include "gameCaseInteriorRaster.h"
#include "navFolderShell.h"
#include "navFolderContents.h"
// The Back arrow as an object on the top screen. In an empty folder the menu shows the folder itself (fileBrowse.cpp), so
// nothing asks for the arrow any more. 0: neither its pictures nor its code are in the menu. 1: as it was.
#ifndef NAV_TOP_BACK_ARROW
#define NAV_TOP_BACK_ARROW 0
#endif
#if NAV_TOP_BACK_ARROW
#include "navBackArrowFrames.h"
#endif
#include "navHeldCard.h"
#if defined(HOME_GUEST) && HOME_GUEST_ASSETS_ON_STORAGE
#include "homeGuest/assetsOnStorage.h"
#endif

namespace NavObject {
// Kind::Held (navHeldCard.h): the framed picture of a paused game. It has its own painter (navPrintRow.h); paint() below does not know it.
#ifndef NAV_HELD_CARD
#if (defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6) || (QUICK_SWAP && !defined(HOME_GUEST))
#define NAV_HELD_CARD 1
#else
#define NAV_HELD_CARD 0
#endif
#endif
enum class Kind : uint8_t { None, Folder, Back, App, Held };
constexpr bool isFolder(Kind k) { return !NAV_FOLDER_POP && k == Kind::Folder; }   // with navFolderPop.h nothing here is one
enum class Action : uint8_t { Enter, Back };
constexpr int Icon = 32, IconPixels = Icon * Icon;
constexpr int RowsPerTick = 32;       // bounded staging: the 32x32 icon converts in one tick
constexpr int RestScale = 6144;       // geometry at 1.5x; finished icon pixels have their own native grid
constexpr int Max = 4096;
constexpr int PeekTicks = 7;          // select anticipation: the front panel breathes open a little, then settles
constexpr int EntryTurn = -900;       // objects arrive turned slightly away and settle square; they leave turning away
// Native-decidable switches (override on the compiler line): idle life repaints
// a visible object every second tick; the silhouette outline scans the body
// bounds once per paint. Set either to 0 to remove its cost entirely.
#ifndef NAV_OBJECT_IDLE_LIFE
#define NAV_OBJECT_IDLE_LIFE 1
#endif
#define NAV_OBJECT_REV 5 // flat-art cut, swap continuity (regressions detect this)
// The folder body is one continuous folded sheet (see "THE FOLDER IS ONE
// CONTINUOUS FOLDED SHEET" below). Probes and regressions use this to pick the
// right flap->fold mapping; nothing in the body itself branches on it.
#define NAV_FOLDER_CONTINUOUS 1
#ifndef NAV_OBJECT_OUTLINE
#define NAV_OBJECT_OUTLINE 0
#endif
// THE BACK ARROW IS A SET OF PRE-RENDERED PICTURES, NOT A SOLID BUILT EVERY
// FRAME.
//
// arrowBody() below builds the return mark out of prisms and rasterises it on
// every paint: 73,433 instructions, measured at 3,298.57 us a paint at rest on
// the owner's own DSi (V57b packet, lead-native-dsi/smoke/objects/menu/
// arrow-rest.json). The owner rejected how that arrow looks ("it still looks
// faceted"), and the smooth replacement was held back because it cost 67.6%
// more again.
//
// With this switch on, the Back object draws one stored picture instead. The
// pictures are the design lane's (ds/top-nongame-20260916/
// back-arrow-3d-prerender-20260919/round4), re-packed by
// tools/arrow-prerender/build-frames.py into navBackArrowFrames.h. THE MOTION
// IS NOT NEW: every stored frame is one pose of the springs in this file, so
// the arrow arrives, leaves, answers A/B and idles on exactly the law the
// folder and the plaque use. The springs still decide when things happen; all
// that changes is that the picture is looked up instead of built.
//
// Set to 0 and the polygon arrow below is back, unchanged, including its own
// rest yaw and its own shadow box - so the two can be compared on hardware and
// the new one reverted in one line until the owner has accepted it.
#ifndef NAV_BACK_ARROW_PRERENDER
#define NAV_BACK_ARROW_PRERENDER NAV_TOP_BACK_ARROW
#endif
constexpr int IdleTurn = NAV_OBJECT_IDLE_LIFE ? 170 : 0, IdleBob = NAV_OBJECT_IDLE_LIFE ? 96 : 0; // restrained life: about 1.9 degrees of slow turn and 0.4 px of bob
constexpr int IdlePeriod = 300;       // ticks per idle cycle (5 s); the idle phase advances every second tick


// Source art for one object. The theme box tile is referenced in place only to
// derive materials (resident ThemeTextures member for the whole run). The icon
// is BORROWED at select time (bnriconTile slots are reused by the next
// listing): State::select copies it into owned storage.
struct Source {
    const uint8_t *material = nullptr; const uint16_t *materialPalette = nullptr; unsigned materialColours = 0;
    const uint8_t *icon = nullptr;  const uint16_t *iconPalette = nullptr; // input only; consumed by adopt()
    // iconBytes word-aligned: a folder's face copies and compares it whenever
    // its tile steps to another frame (State::updateIcon), and newlib only
    // moves whole words between aligned buffers.
    bool hasIcon = false; alignas(4) uint8_t iconBytes[512]; uint16_t iconPal[16];
    // How the icon is read: the flips of the bottom tile's current banner step,
    // for a folder whose face follows its tile (State::updateIcon).
    bool iconFlipX = false, iconFlipY = false;

    // A folder's own immediate children (see navFolderContents.h), never the
    // category art repeated: at most MaxChildren, each borrowed the same way
    // the main icon is (the caller's own snapshot, e.g. straight out of
    // NavFolderContents::tick()'s Sample - which is itself already owned
    // bytes, not a reusable row slot, but the same borrow-then-adopt
    // discipline is used for one reason to follow, not two: adopt() copies
    // synchronously inside select(), so a caller with no stable buffer of
    // its own can point straight at a temporary and still be safe).
    static constexpr int MaxChildren = NAV_FOLDER_POP ? 1 : 3;   // (no folder here with navFolderPop.h: no room kept for its games)
    struct ChildIn { int kind = 0; bool hasIcon = false; const uint8_t *icon = nullptr; const uint16_t *iconPalette = nullptr; }; // kind: 0=Folder, 1=File
    int childCount = 0;
    ChildIn children[MaxChildren];
    bool childHasIcon[MaxChildren] = {}; int childKind[MaxChildren] = {};
    uint8_t childIconBytes[MaxChildren][512]; uint16_t childIconPal[MaxChildren][16];

    // Copies only the children, leaving the main (category) icon fields
    // completely untouched - children can arrive later than the main
    // selection (the folder's own contents sample is a bounded, staged scan
    // that finishes on its own schedule, not necessarily by the time the
    // folder itself is select()ed), so attaching them must never re-run the
    // main icon's own adopt() and risk clobbering it (icon/iconPalette are
    // already null by then; re-checking `hasIcon = icon && iconPalette`
    // would wrongly clear an icon that was already adopted).
    void adoptChildren() {
        if (childCount > MaxChildren) childCount = MaxChildren; // cap 3, however the caller counted
        for (int i = 0; i < MaxChildren; ++i) {
            childKind[i] = i < childCount ? children[i].kind : 0;
            childHasIcon[i] = i < childCount && children[i].hasIcon && children[i].icon && children[i].iconPalette;
            if (childHasIcon[i]) { memcpy(childIconBytes[i], children[i].icon, sizeof childIconBytes[i]); memcpy(childIconPal[i], children[i].iconPalette, sizeof childIconPal[i]); }
            children[i] = ChildIn{};
        }
    }
    void adopt() {
        hasIcon = icon && iconPalette;
        if (hasIcon) { memcpy(iconBytes, icon, sizeof iconBytes); memcpy(iconPal, iconPalette, sizeof iconPal); }
        icon = nullptr; iconPalette = nullptr;
        adoptChildren();
    }
};

struct Materials { uint16_t base, dark, edge, paper, rim, front, top, side, sideDark, bottom; };

struct Slot {
    Kind kind = Kind::None; uint32_t id = 0, generation = 0;
    uint16_t icon[IconPixels];        // pre-lit RGB15, 0 = transparent
    uint16_t childIcon[Source::MaxChildren][IconPixels]; // pre-lit RGB15 per child that has one
    Materials m{};
    int rows = 0; bool ready = false, materialsBuilt = false, childrenConverted = false, plated = false;
    // Bumped every time convertChildren() actually re-lights childIcon[], so
    // paintKey() can detect a real children sample landing on an already-
    // ready, already-visible current() slot - something changing generation
    // alone would never catch, since generation is unchanged across a late
    // sample (see navObjectAttachChildren, which calls convertChildren()
    // directly instead of relying on stage(), which never touches current()).
    uint32_t childRevision = 0;
    // The same for the face: bumped every time State::updateIcon() re-lights
    // icon[] with another frame of the folder's own animated art, which changes
    // what folderBody() draws without touching the pose or the generation.
    uint32_t iconRevision = 0;
    // Each child's own paper sheet is a real, persistent spring (position
    // 0..Max "tucked" to "risen", plus its own velocity) - not a function
    // recomputed from flap alone - so an interrupted open/close blends from
    // wherever the sheet actually is and however fast it was moving, the
    // same way flap/travel themselves already do, rather than snapping or
    // restarting. Advanced once per LOGICAL tick (State::tick(), using only
    // flap - never projectV/pose, which paint() may skip entirely on an
    // unchanged-pose frame) toward a cheap, generous, per-sheet-staggered
    // target; the real per-frame occlusion clip in folderBody (reusing
    // folderRowRevealedBelow, unchanged) is what actually guarantees a sheet
    // never becomes visible before the panel has genuinely swung clear of
    // it, regardless of how far this spring has already driven it - the
    // spring only has to feel right, not be geometrically authoritative.
    int sheetLift[Source::MaxChildren] = {}, sheetLiftVel[Source::MaxChildren] = {};
    // Each sheet's own rock as it lands, and a latch so the kick fires once per
    // arrival rather than every tick it happens to be near the top.
    int sheetSpin[Source::MaxChildren] = {}, sheetSpinVel[Source::MaxChildren] = {};
    int paperTick = 0;                       // ticks since this folder became present; drives PaperCue
    int hopWait = -1, hopSheet = -1, hopClock = 0, hopApex = 0, hopSpin = 0;   // hopWait -1: not yet scheduled
    int popTick = 0, lastPop = -1, answerWait = 0, answerSheet = -1, answerApex = 0;
    int hopDrift = 0, hopShiver = 0;                             // the staged moment's sideways push (1/Sub units/tick) and wind-up rock
    int sheetShift[Source::MaxChildren] = {}, sheetShiftVel[Source::MaxChildren] = {};   // sideways, 1/Sub units; springs back to 0
    uint32_t paperRng = 1;
    bool sheetLanded[Source::MaxChildren] = {};
    Source source;
    // Set by State::commit() while THIS slot has an Enter/Back travel in
    // flight that has not yet reached its own target; cleared once travel
    // settles (State::tick()). The browser's chdir() after Enter is
    // synchronous - the very next selection announce can retarget wantedKind
    // to a different identity before this object's own committed travel has
    // gone anywhere, which used to let ordinary "no longer wanted" presence
    // fade (and the swap-out it gates) cut the animation short mid-flight,
    // fading the object out - and revealing its own children's art only in
    // that fade - before the panel had genuinely finished opening. While
    // true, State::tick()'s wantVisible treats this slot as wanted
    // regardless of wantedKind, so the committed travel (and the real
    // per-row occlusion reveal riding on it) gets to finish on its own
    // terms; this adds no fixed delay and never touches directory I/O, since
    // it is bounded purely by the SAME travel spring already driving the
    // animation, not a new timer.
    bool committed = false;
    void clear() { kind = Kind::None; id = generation = 0; rows = 0; ready = materialsBuilt = childrenConverted = false; childRevision = iconRevision = 0; committed = false; source = Source{}; for (int i = 0; i < Source::MaxChildren; ++i) { sheetLift[i] = sheetLiftVel[i] = sheetSpin[i] = sheetSpinVel[i] = 0; sheetLanded[i] = false; } paperTick = 0; hopWait = -1; hopClock = 0; hopSheet = -1; hopApex = hopSpin = 0; popTick = answerWait = answerApex = hopDrift = hopShiver = 0; lastPop = answerSheet = -1; paperRng = 1; for (int i = 0; i < Source::MaxChildren; ++i) sheetShift[i] = sheetShiftVel[i] = 0; }
};

inline uint32_t identity(const char *text) {
    uint32_t h = 2166136261u;
    for (; text && *text; ++text) { h ^= (uint8_t)*text; h *= 16777619u; }
    return h ? h : 1;
}
inline int luma(uint16_t c) { return 3 * (c & 31) + 6 * ((c >> 5) & 31) + ((c >> 10) & 31); }

// The theme tile's base rows name the body colour; its lightest entry names the
// paper of the contents card. Sides and edges are the body darkened with the
// same lane arithmetic the case uses. Nothing here is a fixed colour except
// the native return mark's own palette for the arrow.
inline Materials materialsFrom(const uint8_t *tile, const uint16_t *palette, unsigned colours) {
    using GameCaseRaster::light; using GameCaseRaster::rgb;
    Materials m{rgb(14, 14, 16), rgb(9, 9, 11), rgb(6, 6, 8), rgb(29, 29, 30), rgb(11, 11, 13), rgb(17, 17, 19), rgb(24, 24, 25), rgb(20, 20, 22), rgb(8, 8, 9), rgb(6, 6, 7)};
    if (!tile || !palette || colours < 2) return m;
    unsigned counts[16] = {}; int lightest = 1;
    for (int y = 56; y < 64; ++y) for (int x = 0; x < 64; ++x) { const unsigned c = nav_folder_read(tile, 32, x, y); if (c && c < colours) ++counts[c]; }
    unsigned best = 1; for (unsigned i = 1; i < 16 && i < colours; ++i) { if (counts[i] > counts[best]) best = i; if (luma(palette[i]) > luma(palette[lightest])) lightest = i; }
    m.base = 0x8000 | (palette[best] & 0x7FFF);
    m.dark = light(m.base, 22, 0); m.edge = light(m.base, 15, 0); m.rim = light(m.base, 26, 0);
    m.paper = 0x8000 | (palette[lightest] & 0x7FFF);
    // One light, upper right and in front: the top edge is brightest, the
    // visible right side lit, the left side and underside shaded, the back
    // darkest. Lift (shine) rather than darken, so black theme panels read.
    m.front = light(m.base, 32, 4);
    m.top = light(m.base, 32, 15); m.side = light(m.base, 32, 10);
    m.sideDark = light(m.base, 16, 0); m.bottom = light(m.base, 10, 0);
    return m;
}
inline unsigned iconPixel(const uint8_t *icon, int x, int y) {
    const int tile = (y / 8) * 4 + x / 8, at = tile * 32 + (y % 8) * 4 + (x % 8) / 2;
    const uint8_t v = icon[at];
    return (x & 1) ? v >> 4 : v & 15;
}
// ---- an app's plate
// THE SWITCH. 0: the plate in the icon's most used colour, as before - the
// very colour that then swallows most of the icon (a green leaf on green).
#ifndef NAV_APP_PLATE
#define NAV_APP_PLATE STAGE_OVERHAUL
#endif
// The app's own colour is the frame; its icon stands on a field that its
// outline reads against, whatever the icon is: a pale tint of that colour, or
// a deep shade where the outline is pale itself, or half way for one that is
// both. No icon is known by name. (On 403 different icons the old plate hid
// more than a quarter of the outline of 295, this one of 11, never half.)
struct Plate { uint16_t frame, field; };
constexpr int brightness(uint16_t c) { return (3 * (c & 31) + 6 * (c >> 5 & 31) + (c >> 10 & 31)) / 10; }   // 0..31
constexpr uint16_t blend(uint16_t c, int to, int part) {      // c with `part`/32 of a grey `to`
    const int k = 32 - part, a = to * part + 16;
    return uint16_t(0x8000 | ((c & 31) * k + a) >> 5 | (((c >> 5 & 31) * k + a) >> 5) << 5 | (((c >> 10 & 31) * k + a) >> 5) << 10);
}
constexpr int apart(uint16_t a, uint16_t b) {                 // how different two colours look, squared: 441 is a clear step
    const int r = (a & 31) - (b & 31), g = (a >> 5 & 31) - (b >> 5 & 31), l = (a >> 10 & 31) - (b >> 10 & 31);
    return 2 * r * r + 4 * g * g + 3 * l * l;
}
inline bool plateOf(const Source &src, Plate &out) {
    unsigned dots[16] = {}, rim[16] = {}, all = 0;            // of each colour: how many dots, and how many that touch the field
    uint32_t above = 0, row = 0, below = 0;                   // which dots of a line the icon has
    auto line = [&](int y) { uint32_t m = 0; if (y < Icon) for (int x = 0; x < Icon; ++x) if (iconPixel(src.iconBytes, x, y)) m |= 1u << x; return m; };
    for (int y = 0; y < Icon; ++y) {
        row = y ? below : line(0); below = line(y + 1);
        const uint32_t inside = above & below & row << 1 & row >> 1;
        for (int x = 0; x < Icon; ++x) if (row >> x & 1) { const unsigned c = iconPixel(src.iconBytes, x, y); ++dots[c]; if (!(inside >> x & 1)) { ++rim[c]; ++all; } }
        above = row;
    }
    if (!all) return false;                                   // no icon: the theme's own material
    unsigned most = 0, own = 1;                               // the app's colour: used much, and a colour rather than a grey
    for (unsigned i = 1; i < 16; ++i) {
        const int r = src.iconPal[i] & 31, g = src.iconPal[i] >> 5 & 31, b = src.iconPal[i] >> 10 & 31, strong = std::max({r, g, b}) - std::min({r, g, b});
        const unsigned weight = dots[i] * unsigned(1 + strong * strong); if (weight > most) { most = weight; own = i; }
    }
    const uint16_t colour = uint16_t(0x8000 | src.iconPal[own]), fields[3] = {blend(colour, 31, 28), blend(colour, 0, 24), blend(colour, 31, 14)};
    unsigned least = ~0u;
    for (uint16_t field : fields) {
        unsigned lost = 0; for (unsigned i = 1; i < 16; ++i) if (rim[i] && apart(src.iconPal[i], field) < 441) lost += rim[i];
        if (lost < least) { least = lost; out.field = field; }
        if (lost * 100 <= all * 12) { out.field = field; break; }
    }
    out.frame = blend(colour, 20, 5);                         // a little calmer than a pure screen colour
    // Never so dark that the plaque is lost on a black theme: there no shadow sets it off, only its own edge does.
    for (int part = 7; part <= 14 && brightness(out.frame) < 8; ++part) out.frame = blend(colour, 31, part);
    if (apart(out.frame, out.field) < 441) out.frame = blend(colour, out.field & 16 ? 0 : 31, 9);
    return true;
}
// Convert up to 3 child icons into pre-lit RGB15, the same lighting the main
// icon gets. Callable on ANY slot - staging, mid-stage(), or an already-
// swapped-in current() whose children a late navFolderContents sample
// enriches after the object is already visible - unlike the main icon's
// row-by-row budget, this is small and bounded (<=3*32*32 texels, the same
// single-shot cost stage() already paid for it before this was pulled out),
// so it always finishes in the one call that invokes it. Idempotent: safe to
// call again with the same source (re-lights the same pixels), but callers
// should call it once per real sample (see navObjectAttachChildren).
inline void convertChildren(Slot &s) {
    const Source &src = s.source;
    for (int ci = 0; ci < Source::MaxChildren; ++ci) {
        // A child with no art must leave an all-transparent buffer, not
        // whatever the slot's memory happened to hold. The existing regression
        // asserts this, but nothing made it true: Slot::childIcon has no
        // initialiser and clear() never touched it, so the property held only
        // as long as the stack happened to be zero - r2's own extra Slot
        // fields shifted the layout and the assertion failed. Bounded: at most
        // 2 KB per absent child, once per children sample, never per frame.
        if (!src.childHasIcon[ci]) { memset(s.childIcon[ci], 0, sizeof s.childIcon[ci]); continue; }
        for (int y = 0; y < Icon; ++y) for (int x = 0; x < Icon; ++x) {
            const unsigned c = iconPixel(src.childIconBytes[ci], x, y);
            s.childIcon[ci][y * Icon + x] = c ? GameCaseRaster::light(0x8000 | (src.childIconPal[ci][c] & 0x7FFF), 30, 0) : 0;
        }
    }
    s.childrenConverted = true;
    ++s.childRevision;
}
// Icon rows [begin, end) into pre-lit RGB15, read through the source's flips.
// The 16 colours are lit once and every texel is then a lookup: bit for bit
// what lighting each texel on its own gives (the host proof checks it), and it
// is all a folder's face costs when its tile steps to another frame
// (State::updateIcon). ARM code, like the rasterizer that reads the result.
GAME_CASE_ARM inline void convertIconRows(Slot &s, int begin, int end) {
    const Source &src = s.source;
    if (begin >= end) return;
    if (!src.hasIcon) { memset(s.icon + begin * Icon, 0, size_t(end - begin) * Icon * sizeof *s.icon); return; }
    uint32_t lit[16]; lit[0] = 0;   // words: one scaled load a texel
    for (int c = 1; c < 16; ++c) lit[c] = GameCaseRaster::light(0x8000 | (src.iconPal[c] & 0x7FFF), 30, 0);
    for (int y = begin; y < end; ++y) {
        // iconPixel()'s layout: 8x8 tiles, 4 across, 32 bytes a tile, 4 bytes a
        // tile row, the left texel of each pair in the low nibble.
        const int sy = src.iconFlipY ? Icon - 1 - y : y;
        const uint8_t *row = src.iconBytes + (sy >> 3) * 128 + (sy & 7) * 4;
        if (!src.iconFlipX) {
            uint16_t *out = s.icon + y * Icon;
            for (int t = 0; t < 4; ++t, row += 32)
                for (int b = 0; b < 4; ++b, out += 2) { const unsigned v = row[b]; out[0] = uint16_t(lit[v & 15]); out[1] = uint16_t(lit[v >> 4]); }
        } else {
            uint16_t *out = s.icon + y * Icon + Icon - 1;
            for (int t = 0; t < 4; ++t, row += 32)
                for (int b = 0; b < 4; ++b, out -= 2) { const unsigned v = row[b]; out[0] = uint16_t(lit[v & 15]); out[-1] = uint16_t(lit[v >> 4]); }
        }
    }
}
// Stage up to `rows` icon rows. Pre-lights texels once so the rasterizer
// copies them. Pure and resumable; a retarget can abandon it between ticks.
inline bool stage(Slot &s, int rows) {
    if (s.ready || s.kind == Kind::None) return s.ready;
#if NAV_HELD_CARD
    if (s.kind == Kind::Held) return s.ready = true;   // its picture is the photo itself
#endif
    const Source &src = s.source;
    if (!s.materialsBuilt) {
        s.m = materialsFrom(src.material, src.materialPalette, src.materialColours);
        Plate plate{};
        if (NAV_APP_PLATE && s.kind == Kind::App && src.hasIcon && plateOf(src, plate)) {
            using GameCaseRaster::light;
            s.m.base = plate.frame; s.m.dark = light(plate.frame, 20, 0); s.m.edge = light(plate.frame, 14, 0);
            s.m.top = light(plate.frame, 32, 8); s.m.side = light(plate.frame, 28, 3); s.m.sideDark = light(plate.frame, 21, 0); s.m.bottom = light(plate.frame, 15, 0);
            s.m.paper = plate.field; s.m.rim = light(plate.frame, 22, 0); s.plated = true;
        } else if (!NAV_APP_PLATE && s.kind == Kind::App && src.hasIcon) {
            // The plaque takes the icon's own dominant colour: its identity.
            unsigned counts[16] = {}; for (int i = 0; i < 512; ++i) { ++counts[src.iconBytes[i] & 15]; ++counts[src.iconBytes[i] >> 4]; }
            unsigned best = 1; for (unsigned i = 2; i < 16; ++i) if (counts[i] > counts[best]) best = i;
            // A program without a banner has an icon of nothing but transparent
            // texels and an all-zero palette: it has no colour of its own, and
            // entry 1 of that palette is black. Its plaque keeps the theme's
            // material, as a folder does.
            if (counts[best]) { s.m.base = 0x8000 | (src.iconPal[best] & 0x7FFF); s.m.dark = GameCaseRaster::light(s.m.base, 20, 0); s.m.edge = GameCaseRaster::light(s.m.base, 14, 0); }
        }
        s.materialsBuilt = true;
    }
    const int end = std::min(Icon, s.rows + rows);
    if (end > s.rows) { convertIconRows(s, s.rows, end); s.rows = end; }
    // Up to 3 child icons, the same pre-lighting the main icon gets, done
    // once the main icon itself is fully converted (same tick, same order of
    // work as the icon it follows - the main icon's own 32 rows already
    // convert in one step at RowsPerTick=32). Whatever children the source
    // carries AT THIS MOMENT (possibly none yet - a real sample can still be
    // in flight in navFolderContents.h and land later via
    // navObjectAttachChildren, which calls convertChildren() directly on
    // whichever slot - staging or current - still wants it).
    if (s.rows == Icon && !s.childrenConverted) convertChildren(s);
    s.ready = s.rows == Icon && s.childrenConverted;
    return s.ready;
}

// ---------------------------------------------------------- choreography
// Every beat the owner asked for, one named constant each so the feel can be
// tuned without reading the code. All of them are KICKS to damped springs
// whose target is zero: a beat interrupted by another beat adds to the current
// velocity and blends from the current pose, exactly like flap/travel/turn -
// nothing here can snap or restart. All are driven only for Kind::Folder, so
// the Back arrow and the App plaque render byte-identically to before.
constexpr int SelectNodKick    = 260;  // a friendly nod when a folder arrives on stage
// The dip back before the leaf swings open. 420 was too small to be a dip at
// all: the flap spring is already at 682/4096 on the first tick after Enter, and
// 420 only takes 229 of that back, so the leaf never stops opening - it just
// opened a little more slowly. 1500 holds the leaf at or under its own resting
// fold for the first two ticks, which is the beat you can actually see, and its
// own rebound then carries the leaf slightly PAST where the flap spring has got
// to (the overshoot) before settling. The wobble limit below is raised to suit,
// so a kick this size is never flattened by its own clamp.
#ifndef NAV_FOLDER_ANTICIP
#define NAV_FOLDER_ANTICIP 1500
#endif
constexpr int EnterAnticipKick = NAV_FOLDER_ANTICIP;
// On Back, shut the fold as the object recedes.
#ifndef NAV_OBJECT_BACK_SHUTS
#define NAV_OBJECT_BACK_SHUTS 1
#endif
// ------------------------------------------------ Back: crouch, hold, hop away
// Until 2026-09-22 a Back drove travel to -Max: the object turned 1800 toward
// the camera (nearly square on, so it read as a flat card), shrank a fifth and
// lifted 18 px - then held that pose, motionless, for as long as the parent
// listing took (250-370 ms on the test DSi, v59e26). The owner: "it just kind of goes
// like 2D I guess for a second and then stays completely still".
//
// The first replacement (v59e27, never on a card) braced on a spring while the
// listing ran and leapt after it. The owner, on the clip: the duck "is so
// abrupt and unnatural ... it feels like it got cut halfway through and then it
// had to like quickly go back to where it started to do the rest". Both halves
// were true. The listing lets the menu draw only 1-3 frames (hold=2/3, 3/6 in
// the v59e26 log), so the crouch snapped in and froze; and the brace spring
// released back toward rest as the leap began. Then, on a squash-and-stretch
// proposal: never squeeze the art - "if you're going to be stretching and
// scaling the assets, you need to make sure that it all is visually correct",
// the printed tile art and the papers' icons included. So nothing here scales
// unevenly: the weight comes from the folder's own parts.
//
//  * CROUCH, played in full BEFORE the listing starts (fileBrowse runs these
//    frames itself; navObjectCrouching()): it eases down, its mouth flexes open
//    as if pressed from above, the papers are pushed down into the pocket, it
//    leans back and begins to turn away.
//  * CHARGE, for as long as the listing runs: it keeps squeezing down, slower
//    and slower, mouth flexing wider, and it TREMBLES - a whole-pixel shake that
//    grows as it charges. The owner, of a crouch that then simply held: "how
//    stiff the folder is on the charge before the leap. Especially for how
//    quick the charge is ... it lost the impression that it was charging a
//    leap". The listing leaves the menu one repaint in four, and a repaint of
//    this object costs ~80% of a frame, so the tremble is not rendered at all:
//    navObjectScene re-places the last picture a pixel over (chargeTremble()),
//    which costs a composite, every frame. The slow squeeze is rendered, and a
//    squeeze that slow reads fine at the listing's rate.
//  * HOP, the moment the parent's selection is known and every frame is drawn
//    again: the leaf claps shut, the body springs out of the crouch with a
//    small pop, the papers are flicked up, and it rises away - still turning
//    and leaning the same way it started, so nothing ever reverses - shrinking
//    and fading at the top. The parent's own folder then arrives as before.
// Folder and App only (the plaque has no leaf or papers, so it just crouches and
// hops); the Back arrow plays its own stored strips. Every curve is authored per
// tick, not a spring, so the whole gesture is the same every time.
constexpr int CrouchTicks  = 6;          // B to crouched (100 ms, before the listing)
constexpr int CrouchSink   = 3 * 256;    // Q8 px it sinks
constexpr int CrouchFlex   = 760;        // flap units its mouth opens at the bottom (~19% of a full open)
constexpr int CrouchLean   = -420;       // tilt: leans back, top edge away
constexpr int CrouchTurn   = -480;       // yaw: the first of the turn it leaves on
constexpr int CrouchDuck   = 800;        // sheet units the papers are pushed down (~3 px)
// Per tick, Q12 of the amounts above: an ease in and out - no bounce at the
// bottom, because the charge carries straight on down from there and a bounce
// would be a reversal. Mouth, lean and sink all follow it.
constexpr int CrouchSinkCurve[CrouchTicks + 1] = {0, 300, 1050, 2048, 3046, 3796, 4096};
// The charge: how much further it squeezes (ease-out over ChargeTicks, then
// held), and the tremble - off for the first ticks, then a whole-pixel shake
// that alternates every other tick. Offsets are applied when the object is
// placed on the screen, never to what it renders, so nothing is ever distorted.
// The charge is ALL placement: the rendered pose holds the crouch exactly, and
// the picture itself sinks (ChargeDrop) and trembles. So nothing is rendered
// while the listing runs - the owner saw the squeeze's renders stutter there.
constexpr int ChargeTicks  = 18;         // ticks over which it sinks ChargeDrop further
constexpr int8_t ChargeDrop[ChargeTicks + 1] = {0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2};   // whole px, down
constexpr int TrembleFrom  = 2;          // charge ticks before it starts to tremble
// The shortest charge before the hop may push off, however fast the parent's
// listing comes back. The charge used to last exactly as long as the listing
// took (70-225 ms on the test DSi); with listings kept in RAM a revisited parent is
// ready at once, and the charge - and the papers' rattle, which needs its first
// three charge ticks to be prepared - would all but vanish, so Back would feel
// different depending on whether you had been there before. Eight ticks shows
// the squeeze and three tremble beats every time and stays within the quick
// Back the owner asked for (crouch 6 + charge 8 + hop 12 = 26 ticks).
constexpr int ChargeMinTicks = 8;
constexpr int8_t TrembleX[16] = {1, 1, -1, -1, 0, 0, 1, 1, -1, -1, 1, 1, 0, 0, -1, -1};
constexpr int HopTicks     = 12;         // push-off to gone (200 ms)
constexpr int HopRise      = 26 * 256;   // Q8 SCREEN px of rise at the top of the arc (see paint(): corrected for the shrink)
constexpr int HopTurn      = -3400;      // yaw it has turned by the end (~37 deg, crouch included; never edge-on)
constexpr int HopLean      = -1300;      // tilt it has leaned by the end, crouch included
constexpr int HopShrink    = 3000;       // of Max: size lost into the distance (uniform - it is going AWAY)
constexpr int HopFadeFrom  = 4;          // fully there through the push-off, then fades
constexpr int HopPopKick   = 260;        // react: a small, even pop as it leaves the ground
// The clap: the leaf snaps from open to a little past shut in two ticks, then
// rebounds once and settles (flap units, replacing the crouch's flex).
constexpr int HopClap[7] = {760, -520, -700, -300, 120, 40, 0};
#ifndef NAV_BACK_HOP_TOSS
#define NAV_BACK_HOP_TOSS 900
#endif
constexpr int HopToss      = 2;          // the hop tick the papers are flicked up on...
constexpr int HopTossApex  = NAV_BACK_HOP_TOSS;   // ...by this much (~3 px over their duck); 0 leaves it to the carry alone
// How far Enter sinks the object, in screen pixels at the case's own 1x scale.
// r1 used 28, and at the settled-open pose that put the front leaf's own bottom
// corner at screen row 169.7 on a canvas 152 rows tall: the leaf, the spine and
// the hindmost paper sheet were all being cut off by the bottom of the arena
// (host-measured, oracle/framescan.cpp - the whole queued body spans rows
// 62..170), and there was no room under the object for a ground shadow at all.
// At 16 the same pose spans rows 37..146 and fits whole, with the footprint
// landing on rows 146..151. See RESULT.md: this is the one pose r1 already
// showed the owner that this packet deliberately moves, and it is one constant
// to put back.
#ifndef NAV_OBJECT_ENTER_SINK
#define NAV_OBJECT_ENTER_SINK 16
#endif
constexpr int EnterSink = NAV_OBJECT_ENTER_SINK;
// With the ground (stageGround.h) the open folder must not reach its own floor:
// at 1.34x and sunk 16 units its lowest edge came down 30 rows past the line
// its shadow lies on (host-measured, sfscan folder-enter). NAV_OBJECT_ENTER_HOVER
// keeps the lean toward the viewer but stops the sink where the open folder's
// lowest edge is MinClearRows plus its shadow's own reach above the floor - it
// settles toward its shadow and never lands on it. The number is solved from
// the open pose's own geometry at compile time (EnterSinkQ8, with the ground
// section below); 0 puts the old 16-unit sink back.
#ifndef NAV_OBJECT_ENTER_HOVER
#define NAV_OBJECT_ENTER_HOVER 1
#endif
inline int enterSinkQ8();   // Q8 object units; defined with the ground section (it needs the folder's geometry)
// SECONDARY MOTION: the papers ride in the folder, so they feel it move. The
// owner, 2026-09-22: "during these transitions ... how are the cards reacting?
// physics-wise ... do they feel kind of a little stiff the whole time or do they
// feel like they're natural and organic part of the ... animation". They were
// rigid: every turn, nod, lurch and leap carried them like a picture painted on.
// Now the folder's deliberate motion (bodyMotion below) is differentiated twice
// each tick and fed to every paper that is out, as an inertial force on the
// papers' own springs: accelerate the folder up and they are pressed into the
// pocket, slow it at the top of a leap and they float, swing it round and they
// lag, slide and lean, then catch up. One mechanism, so every transition -
// arrival, deselect, Enter, Back's brace and leap, the parent's return - gets it
// and nothing is authored per transition. The idle sway and bob are left out on
// purpose (the papers must come to rest between moments, and the family's slow
// sway carries them as one body), and so is the landing dip (a landing already
// jostles its neighbours).
constexpr int CarryPx    = 270;   // sheet lift units per screen pixel at rest size (SheetDrop over Max, 1.53 px a unit)
constexpr int CarryMaxG  = 380;   // the most one tick may push a sheet (1.4 g): a hard push-off presses, never slams
constexpr int CarrySlide = 26;    // Q8: yaw acceleration -> sideways slide (1/Sub units per angle unit per tick^2)
constexpr int CarryLean  = 300;   // Q8: yaw acceleration -> roll
constexpr int CarryWeight[3] = {256, 300, 220};   // Q8 per sheet: not three copies of one card
// Presence through the hop: all there through the push-off, then an ease-in
// fade - it lingers, then goes - reaching 0 on the last tick exactly.
inline int hopPresence(int n) {
    if (n < HopFadeFrom) return Max;
    const int f = std::min(n - HopFadeFrom, HopTicks - HopFadeFrom) * 4096 / (HopTicks - HopFadeFrom);
    return Max - Max * f / 4096 * f / 4096;
}
inline int easeSmooth(int p) { return p * p / 4096 * (3 * 4096 - 2 * p) / 4096; }   // Q12 in, Q12 out
inline int easeOut(int p) { return 4096 - (4096 - p) * (4096 - p) / 4096; }
// The hop's rise: velocity ramps up over the first two ticks and peaks a third
// of the way in, then it slows toward the top - 1-(1-v)^3(1+3v), a take-off
// rather than a teleport (a plain ease-out moved it 10 px in its first frame).
inline int hopRiseCurve(int v) {
    const int64_t q = 4096 - v;
    return int(4096 - q * q / 4096 * q / 4096 * (4096 + 3 * v) / 4096);
}
// Back's pose offsets at a given crouch tick (0..CrouchTicks, held) and hop tick
// (0 = not yet, 1..HopTicks). lift: Q8 px in the object's own units, up
// positive; rise: Q8 SCREEN px, up positive (paint() divides it by the object's
// current size, because the projection multiplies lift by it); flex: flap
// units, open positive; shrink: of Max.
struct BackPose { int lift = 0, rise = 0, yaw = 0, tilt = 0, shrink = 0, flex = 0; };
inline BackPose backPose(int crouch, int hop, int charge) {
    BackPose b;
    if (crouch <= 0 && hop <= 0) return b;
    const int c = std::clamp(crouch, 0, CrouchTicks);
    const int e = easeSmooth(c * 4096 / CrouchTicks);
    (void)charge;   // the charge is placement only (chargePlacement)
    const int sink = CrouchSink * CrouchSinkCurve[c] / 4096;
    const int lean = CrouchLean * CrouchSinkCurve[c] / 4096, turn = CrouchTurn * e / 4096;
    const int flexHeld = CrouchFlex * CrouchSinkCurve[c] / 4096;
    if (hop <= 0) { b.lift = -sink; b.flex = flexHeld; b.tilt = lean; b.yaw = turn; return b; }
    const int h = std::min(hop, HopTicks), v = h * 4096 / HopTicks;
    // The crouch lets go over the first two ticks (the push-off) while the rise takes over.
    b.lift = h == 1 ? -sink * 1800 / 4096 : h == 2 ? -sink * 500 / 4096 : 0;
    b.rise = int(int64_t(HopRise) * hopRiseCurve(v) / 4096);
    b.flex = h < 7 ? HopClap[h] * flexHeld / CrouchFlex : 0;   // the clap, as wide as the mouth it shuts
    b.tilt = lean + (HopLean - lean) * easeOut(v) / 4096;
    b.yaw = turn + (HopTurn - turn) * easeSmooth(v) / 4096;
    b.shrink = h > 2 ? HopShrink * easeSmooth((h - 2) * 4096 / (HopTicks - 2)) / 4096 : 0;
    return b;
}
// The folder's DELIBERATE motion in screen terms: everything paint() adds on top
// of the idle sway, the bob and the landing dip - the Enter lurch (travel), the
// arrival and leave turn, the nod, Back's crouch and hop. paint() builds its
// pose from this and tick() differentiates it for the papers, so the two cannot
// disagree. lift: Q8 px, up positive. yaw: angle units.
struct BodyMotion { int lift = 0, yaw = 0; };
// Back's charge, in whole screen pixels: where to place the last rendered
// picture this tick - sinking and trembling. Not part of the pose and not in
// paintKey(): the scene re-places the picture without rendering it.
struct Placement { int dx = 0, dy = 0; };
inline Placement chargePlacement(bool leaving, int crouch, int hop, int charge) {
    Placement p;
    if (!leaving || hop != 0 || crouch < CrouchTicks) return p;
    p.dy = ChargeDrop[std::clamp(charge, 0, ChargeTicks)];
    if (charge >= TrembleFrom) p.dx = TrembleX[(charge - TrembleFrom) & 15];
    return p;
}
// The papers rattle with the tremble. The owner, 2026-09-22: during the jiggle
// "the cards are perfectly stiff in the folder ... that little extra polish I
// think can go a long way". They lag the folder: it lurches right, they lean
// left and hop (pose 1); left, they lean right (pose 2); centred, as crouched
// (0). The scene renders poses 1 and 2 ONCE when the charge begins and then
// only places them, so the rattle costs nothing while the listing runs.
constexpr int RattleRoll = 280;   // spin units they lean (~2.4 deg)
constexpr int RattleLift = 300;   // sheet lift units they hop (~1.1 px): they are ducked, so only their tops show
inline int chargeRattle(bool leaving, int crouch, int hop, int charge) {
    const Placement p = chargePlacement(leaving, crouch, hop, charge);
    return p.dx > 0 ? 1 : p.dx < 0 ? 2 : 0;
}
// Rattle pose v's offsets for sheet ci: weighted per sheet, and not all the
// same height, so they read as three loose cards rather than one.
inline void rattleOffsets(int v, int ci, int &dLift, int &dSpin) {
    dLift = dSpin = 0;
    if (v <= 0) return;
    const int w = CarryWeight[std::clamp(ci, 0, 2)];
    dSpin = (v == 1 ? -RattleRoll : RattleRoll) * w / 256;
    dLift = RattleLift * w / 256 * (((ci + v) & 1) ? 3 : 2) / 3;
}
inline BodyMotion bodyMotion(int travel, int turn, int nod, int crouch, int hop, int charge) {
    const BackPose bp = backPose(crouch, hop, charge);
    BodyMotion m;
    m.lift = -(travel > 0 ? int(int64_t(travel) * enterSinkQ8() / Max) : 0) + (travel < 0 ? -travel * 18 * 256 / Max : 0) + bp.lift + bp.rise;
    m.yaw = turn + nod + (travel < 0 ? -travel * 1800 / Max : travel * 1200 / Max) + bp.yaw;
    return m;
}
constexpr int SheetLandKick    = 300;  // each sheet's own rock as it lands (700 rocked a small hop 6 deg: read as shaking)
constexpr int FolderReactKick  = 190;  // the folder's tiny answer as a sheet lands
// The jolt as the leaf finishes swinging: the whole folder squashes a little and
// settles, once per Enter. It rides on `react`, the same spring a sheet landing
// uses, so "the folder just got knocked" is one spring with one shape however it
// was knocked - and it reaches the shadow through `ground`, so the arrival
// darkens and widens the footprint at the same moment.
constexpr int EnterArriveKick  = 520;
// How long an opened folder holds on a row that puts nothing on the stage
// (State::holdSpent): a second and a half, then it fades.
#ifndef NAV_FOLDER_ENTER_HOLD_TICKS
#define NAV_FOLDER_ENTER_HOLD_TICKS 90
#endif
constexpr int EnterHoldTicks = NAV_FOLDER_ENTER_HOLD_TICKS;
// The small settle as a folder stops being the selection: it relaxes out of its
// nod as it turns away, rather than simply fading.
constexpr int DeselectSettleKick = 300;
// Which fraction of the hinge each sheet waits for before it starts to rise.
// Max/6 was too tight to be a stagger: the flap spring passes 0, 682 and 1365 in
// under two ticks, so sheets 1 and 2 started on the SAME tick (traced). Max/3
// spreads them over ticks 0, 1 and 3 - a ripple you can see - and has the side
// benefit that the select peek (which only reaches flap 979) now wakes one
// sheet's spring instead of two. The occlusion clip, not this, is still what
// guarantees a sheet is never SEEN early.
// ---- Folder papers, ported from the tuned exemplar
// ds/top-nongame-20260916/folder-papers-personality-20260919/work/variants/fd3.h
//
// The model is NOT "scale one lift toward Max". Per that file's paperFloor():
//   tucked -> 0        folder OPEN -> Max        peeking -> Max + PaperPeek
// so Max is SEATED IN THE POCKET and the resting pose sits ABOVE it. The product
// geometry already expresses that: drop = (Max - lift) * SheetDrop / Max goes
// negative past Max, which lifts the sheet above its seated place. It had simply
// never been given a lift above Max.
//
// Where the top of each sheet rests relative to seated, by how many sheets there
// are (rows: 1, 2, 3+). Uneven on purpose, so the tops make a skyline rather than
// a ruled line. In sheetLift units; at the resting fold one 1000 is ~3.6 px.
//
// OWNER, 2026-09-22, on the exemplar's own numbers ({2460}, {2870,1840},
// {2870,1640,2250}): "the cards are just a bit too high which kinda covers up
// back flap/top strip of the folder which gives it a bit of character". Measured
// at rest (flap 0, where a selected folder sits): every paper stood 5-9 px ABOVE
// the back leaf's top edge, so the folder's own outline was gone but for a
// corner of the tab. The room is small - a SEATED sheet is already only ~10 px
// above the lip and ~1 px inside the back edge - so this is a trade between
// flap and paper, chosen on real renders (oracle/papercells, the pastel theme) from
// three: all inside the edge read as blank slivers, the old heights hid the
// flap. These let ONE paper peek above the flap with its art readable (n=3:
// 3.5 px above the edge, 12.6 px above the lip) and keep the others just
// inside the edge line (0.4-0.8 px), a negative entry meaning below seated, so the back flap's top edge and the tab read across
// most of the width. The idle hop still carries each paper up to show its art.
// nav_sheet_visibility_test holds both sides of this: paper clears the lip,
// and at most one paper stands above the flap, by at most 4 px.
constexpr int PaperPeek[3][3] = {{1126, 0, 0}, {1305, 307, 0}, {1305, 76, -205}};
// When each sheet goes, in ticks after the folder becomes present. Uneven gaps
// are what make it popcorn rather than a wave: pop ... pop, pop. A spring
// threshold cannot produce this - it is even by construction, which is why the
// earlier threshold version still read as a wave.
constexpr int PaperCue[3][3]  = {{2, 0, 0}, {2, 6, 0}, {2, 5, 8}};
// ---- Paper physics, from the tuned exemplar (fd3.h, "the beats"). A sheet is a
// small body with a height and a speed: gravity always pulls; below its resting
// height the pocket pushes back through a short damped spring (a landing dips
// once and is still); above it, air - light going up, heavier coming down, which
// is how paper falls. Every beat is a PUSH and nothing is ever placed, so
// whatever interrupts a beat only changes the forces and the sheet carries on
// from where it is, at the speed it has.
// This replaces a heavily damped spring that could not jump at all: kicked, a
// sheet rose 2.6-3.6 px and sank straight back - the idle pop the owner said
// "happens so rarely and also I don't know if it's a glitch or if it's
// intentional".
constexpr int PaperGravity   = 280;   // per tick^2 (the exemplar's 200 read as slow on the console: "the initial folder intro animation is just too slow")
constexpr int PaperDragDown  = 5;     // air, on the way down only: paper comes down a touch softer than it went up
constexpr int PaperFloorK    = 4;     // the pocket's give as a sheet lands in it
constexpr int PaperFloorD    = 3;     // and how fast that give dies away (one dip, no ringing)
constexpr int PaperMaxPush   = 300;   // the most the pocket pushes back: let up from deep, a sheet rises, it is not fired
constexpr int PaperFreeSpeed = 260;   // rising faster than this, a sheet is in flight and the pocket lets it go
// The arrival: each sheet is LAUNCHED at its own cue (PaperCue), aimed this far
// above where it will rest - so the intro is pop ... pop, pop, not a rise.
constexpr int PaperApex[3][3] = {{1600, 0, 0}, {1500, 1800, 0}, {1500, 1300, 1850}};   // 4.5-6.5 px over rest; the exemplar's 3100-4500 took a second to come down
constexpr int PaperPopSpin = 420;     // the tilt picked up leaving the mouth (outer sheets lean out)
constexpr int paperApexMax() { int m = 0; for (const auto &row : PaperApex) for (int v : row) if (v > m) m = v; return m; }
// Integer square root, bit by bit (16 rounds, no divide). Once per launch, never per frame.
inline int paperRoot(int v) { if (v <= 0) return 0; uint32_t op = uint32_t(v), res = 0, one = 1u << 30; while (one > op) one >>= 2; for (; one; one >>= 2) { if (op >= res + one) { op -= res + one; res = (res >> 1) + one; } else res >>= 1; } return int(res); }

// ---- Idle popcorn. The owner, 2026-09-22, in order: the pops are "popcorn
// eagerly waiting, almost begging the user to play with them" and "it can't be
// overly aggressive/constant jumping, it's gotta feel cozy and natural"; then, on
// the console, of the first cut (8-11 px, one card at a time, every 2.5-5.5 s):
// "the individual popcorn jumps... just jump straight up in a very unnatural
// way", "a bit too high and feel just out of place", "they always all jump the
// same height which feels off", "only one card at a time... very unnatural".
// So: MOSTLY SMALL and never the same twice (a jiggle, a small hop, a medium
// hop, rarely a real pop, heights drawn per event); NEVER STRAIGHT UP (every hop
// drifts sideways and leans into it, then slides back into its slot); NOT ALONE
// (a hop can set off a smaller one in a neighbour, and a real pop bumps the
// others); and a lived-in rhythm, livelier when you arrive, calmer as you stay.
constexpr int PopFirstMin  = 70,  PopFirstSpan = 50;   // the first moment 1.2-2 s after every paper has landed
constexpr int PopGapMin    = 150, PopGapSpan   = 210;  // then 2.5-6 s between hops...
constexpr int PopCalmAfter = 1500;                     // ...and after 25 s of hovering,
constexpr int PopCalmMin   = 270, PopCalmSpan  = 270;  // 4.5-9 s
// The kinds of moment, out of 100, and their heights over rest (lift units; at
// the resting fold 280 is about 1 px).
// No jiggles: the owner saw the cards "shaking constantly... while not popcorn
// jumping" - between moments the papers are still.
constexpr int PopJiggleOdds = 0, PopSmallOdds = 55, PopMediumOdds = 35;    // the rest (10) are real pops
constexpr int PopSmallMin = 420,  PopSmallSpan = 440;   // 1.5-3 px
constexpr int PopMediumMin = 860, PopMediumSpan = 540;  // 3-5 px
constexpr int PopBigMin = 1400,   PopBigSpan = 560;     // 5-7 px
constexpr int PopJiggle = 320;                          // a jiggle: - + - rock in place, no hop
constexpr int PopChainOdds = 4;                         // one hop in four sets off a neighbour...
constexpr int PopChainMin = 5, PopChainSpan = 7;        // ...5-11 ticks later...
constexpr int PopChainPct = 55;                         // ...at about half the height
constexpr int PopSympathy = 260;                        // a real pop's landing bumps the others up ~1 px
constexpr int PopCrouchTicks = 4;                       // the wind-up before any hop...
constexpr int PopCrouchPct = 22;                        // ...sinks it by this share of the hop's height
constexpr int PopShiver = 60;                           // ...with the faintest - + - rock as it goes
constexpr int PopSpinMin = 220, PopSpinSpan = 260;      // the lean it takes into the hop
// Sideways, in 1/Sub object units: a hop drifts 0.6-1.6 units (1.4-3.7 px at rest
// size) and the sheet's own spring carries it back into its slot as it lands.
constexpr int PopDriftMin = 10, PopDriftSpan = 16;
// ---- The folder catching a sheet, each scaled by how hard it lands (0..700).
// Soft by construction: the air caps a falling sheet at two gravities a tick,
// so every landing is a catch, never a slam.
constexpr int LandDipKick  = 220;   // the body dips ~1 px and springs back (its OWN spring: Enter's jolt is untouched)
constexpr int LandGulpKick = 500;   // the front leaf flexes open a hair (~2.5 deg, ~1 px at the lip) and shuts: it gulps the card
constexpr int LandJostle   = 110;   // the sheets already inside rock, barely
// The renderer IS the exemplar's now (see Sub / projectS / LayerStep in the
// drawing half), so PaperPeek is used exactly as written: a resting sheet stands
// ABOVE seated, its top clear of the lip, held in front of the front leaf by the
// explicit layering rather than by an averaged depth.
//
// Between 2026-09-20 12:00 and this change the rest heights were mapped into a
// band strictly BELOW Max, because the whole-unit renderer could not draw a lift
// above Max without pushing sheets through leaf geometry. That mapping worked as
// designed and was wrong as a result: it put every sheet inside the fold, and
// the owner reported exactly that - "they're just all submerged too low into the
// folder where I can't even see them any more". The mapping is deleted. Nothing
// replaces it: the geometry now handles the range.
//
// The ceiling is the highest a sheet can ever be asked to go - its tallest rest
// height plus a full hop apex - and exists only to bound the spring, not to
// shape the pose. Bottom stays 0 (tucked), which a retraction still needs.
constexpr int paperPeekMax() { int m = 0; for (const auto &row : PaperPeek) for (int v : row) if (v > m) m = v; return m; }
constexpr int SheetLiftCeiling = Max + paperPeekMax() + (paperApexMax() > PopBigMin + PopBigSpan ? paperApexMax() : PopBigMin + PopBigSpan) + 1024;

// How far the select anticipation actually pulls `flap`. Named because the sheet
// stagger has to be measured against THIS, not against Max: the peek reaches
// 1100, so absolute thresholds of ci*SheetStagger (0/1365/2730) meant only the
// first sheet ever rose while a folder was merely selected. The owner saw
// exactly one card on the left, every time, and all of them only once the
// folder was entered (2026-09-20).
constexpr int PeekFlap = 1100;
// Ticks over which the peek's contribution tapers away. Without this the goal
// handed to the spring STEPS from PeekFlap to flapTarget in a single frame, and
// a stepped target reads as a teleport however good the spring is.
constexpr int PeekEase = 5;
// The carry (navObjectCarry.h): how far the leaf falls open while the folder is
// held by its spine (~1/4 of the select peek), and its papers' flicks - on the
// lift, together, a few ticks after the rise has pressed them in; on a set-down
// somewhere new, one after another (a hop each, the last a real pop); put back,
// one small sigh; each step, a riffle across them the way it moved (its height
// is the folder's CarryPersona::stepRiffle).
constexpr int CarryFlap = 300;
constexpr int CarryPaperLiftAt = 6, CarryPaperLiftApex = 700;
constexpr int CarryPaperLandAt = 1, CarryPaperStagger = 3, CarryPaperLandApex = 420, CarryPaperPopApex = 1100;
constexpr int CarryPaperSighApex = 600;
constexpr int CarryPaperRiffleAt = 1, CarryPaperRiffleStagger = 2;   // a step's riffle: the first paper a tick after, then one every 2
}  // namespace NavObject
#include "navWobble.h"       // wobble(), the family's spring (the bottom row's carry uses it too)
#include "navObjectLook.h"   // the POWER-tap look: needs wobble() above
#include "navObjectCarry.h"  // the carried object's answer to the carry (lift, steps, set-down)
namespace NavObject {
struct Stats { uint32_t selects = 0, retargets = 0, commits = 0, rejectedCommits = 0, emptyCommits = 0, staleDrops = 0, swaps = 0, paints = 0, skippedPaints = 0, resets = 0; };

struct State {
    Slot slots[2]; int currentSlot = 0;
    uint32_t generation = 0;
    Kind wantedKind = Kind::None; uint32_t wantedId = 0; Source wantedSource;
    int presence = 0, presenceVel = 0, flap = 0, flapVel = 0, travel = 0, travelVel = 0;
    int flapTarget = 0, travelTarget = 0, peek = 0;
    // Choreography springs (see the constants above). Folder-only.
    int nod = 0, nodVel = 0, antic = 0, anticVel = 0, react = 0, reactVel = 0;
    int land = 0, landVel = 0;   // the body's dip as it catches a landing sheet (paint() lowers the folder by it)
    // Latches, so a beat fires once per event rather than on every tick the
    // condition happens to hold. `arrived` re-arms when the leaf shuts again,
    // `wasWanted` is simply last tick's answer.
    bool arrived = false, wasWanted = false;
    // This object was opened by an Enter (commit) and has not been swapped out or
    // reset since: paint() lets such a folder go away at its own size.
    bool entered = false;
    // The hold after Enter. An opened folder stays, fully there, while the row the
    // new listing starts on has not put anything on the stage yet: that row's
    // picture is read from the card with the main loop stopped, and a folder that
    // had begun to fade stood there half gone for as long as the read took (the
    // owner's folder walk: about ten frames; the lead: "no frozen half-way
    // frame"). It leaves in one go when the stage is taken - a picture (reset()),
    // the game case or anything else that asks by name (release()), another
    // object (select()), Back - or, on a row with nothing to show, after
    // EnterHoldTicks with the leaf open.
    bool holdSpent = true; int holdTicks = 0;
    int turn = 0, turnVel = 0; uint32_t life = 0, ticks = 0; // turn: entry/exit grace; life: slow idle phase (0..32767)
    Look look;   // the POWER-tap look (navObjectLook.h): added to the pose, never to `turn`
#if NAV_HELD_CARD
    HeldMotion held;   // the held game's card (navHeldCard.h)
    // The opening stroke is about to end, or has just ended, on this card: it stands at the rest pose at once.
    void landHeld(uint32_t id) {
        const bool stands = current().kind == Kind::Held && presence > 0;
        if (!stands) { reset(); Slot &s = current(); s.kind = Kind::Held; s.id = id; s.generation = ++generation; s.ready = true; }
        else { if (staging().kind != Kind::None) staging().clear(); leaving = false; crouch = hop = charge = 0; look = Look{}; carry = CarryBeat{}; returnPending = false; Slot &s = current(); s.committed = false; if (s.id != id) { s.id = id; s.generation = ++generation; } }      // (another open game's: at once, no turn)
        presence = Max; presenceVel = 0; turn = turnVel = travel = travelVel = travelTarget = 0; flap = flapVel = flapTarget = peek = 0; holdSpent = true; wasWanted = true;
        wantedKind = Kind::Held; wantedId = id;
        held.land(false);
    }
#endif
    CarryBeat carry;   // the carry's beats (navObjectCarry.h): added to the pose like the look
    bool returnPending = false;
    // Back (see Crouch*/Hop* above). `leaving` is set by a Back commit on a
    // folder or plaque and cleared once the object is gone (or wanted again);
    // `crouch` counts the crouch's ticks and holds at CrouchTicks (it counts
    // back down if the object is wanted again before it hops); `hop` counts
    // the hop's ticks, 0 while it has not started; `hopFrom` is the presence
    // it hopped from.
    bool leaving = false; int crouch = 0, hop = 0, hopFrom = Max, charge = 0;   // charge: ticks charging, after the crouch
    // The folder's deliberate motion over the last two ticks (bodyMotion), for
    // the papers' secondary motion; invalid until the current object's first tick.
    int carryLift1 = 0, carryLift2 = 0, carryYaw1 = 0, carryYaw2 = 0; bool carryValid = false;
    uint32_t lastPaintKey = 0; bool lastPaintValid = false;
    Stats stats;
#if NAV_BACK_ARROW_PRERENDER
    // Which stored picture the Back arrow is showing. `backStrip` is also its
    // mode - arriving, resting, leaving, travelling on A/B, coming back - and
    // `backFrame` is how far through that strip it is. `backLife` is the
    // arrow's OWN idle phase, which restarts at 0 every time it comes to rest
    // and stands still while it is arriving, leaving or travelling; that is
    // what makes every strip start and end on the same picture. The shared
    // `life` above is deliberately left alone, so the folder and the plaque
    // sway exactly as they do today.
    uint8_t backStrip = NavBackArrowFrames::Idle; bool backOn = false;
    int16_t backFrame = 0; uint16_t backLife = 0, backTicks = 0;
#endif

    Slot &current() { return slots[currentSlot]; }
    Slot &staging() { return slots[currentSlot ^ 1]; }
    const Slot &current() const { return slots[currentSlot]; }
    const Slot &staging() const { return slots[currentSlot ^ 1]; }
    bool idle() const { return presence == 0 && presenceVel == 0 && current().kind == Kind::None && staging().kind == Kind::None; }
    bool visible() const { return presence > 0 && current().kind != Kind::None; }
    // Something to tick or paint next frame. After the invisible swap at
    // presence 0 the new object is current and wanted, so the scene must not
    // treat that frame as the object having left (one blank frame and two full
    // composites between two objects, seen in the test DSi's log as a zero-paint
    // "cleared" session).
    bool active() const { return visible() || presenceVel != 0 || (wantedKind != Kind::None && current().kind == wantedKind && current().id == wantedId); }
    // The POWER-tap look (navObjectLook.h) may start or hold only while the
    // object is simply there: wanted, fully present, square (the arrival and
    // leave turn settled), not opening, entering, leaving, crouched or
    // hopping, and nothing staged to replace it. A busy object is left alone.
    bool lookCanAct() const {
        const Slot &o = current();
        return o.kind != Kind::None && wantedKind == o.kind && wantedId == o.id && staging().kind == Kind::None
            && presence == Max && presenceVel == 0 && turn == 0 && turnVel == 0
            && travel == 0 && travelVel == 0 && travelTarget == 0 && flapTarget == 0 && flapVel == 0 && peek == 0
            && !leaving && crouch == 0 && hop == 0 && !o.committed
#if NAV_BACK_ARROW_PRERENDER
            && (o.kind != Kind::Back || backStrip == NavBackArrowFrames::Idle)
#endif
            ;
    }

    // The carry's beats (navObjectCarry.h) reach the object that is simply the
    // selection: wanted, nothing staged over it, not entering, leaving,
    // crouched or hopping. It may still be arriving - a beat is only a kick to
    // springs that blend with the arrival - but the tick it stops being the
    // selection its beats let go and decay from where they are.
    bool carryCanAct() const {
        const Slot &o = current();
        return o.kind != Kind::None && wantedKind == o.kind && wantedId == o.id && staging().kind == Kind::None
            && presence > 0 && !leaving && crouch == 0 && hop == 0 && !o.committed && travelTarget == 0 && flapTarget == 0;
    }
    CarryWho carryWho() const { return isFolder(current().kind) ? CarryWho::Folder : current().kind == Kind::Back ? CarryWho::Back : CarryWho::App; }
    bool carryBeat(CarryEvent e, int arg) { return carry.beat(e, arg, carryWho(), carryCanAct()); }

    void select(Kind kind, uint32_t id, const Source &src, bool flatArtShown) {
        ++stats.selects;
        // Flat art (a cover, a user PNG, the ring's record) has just been drawn
        // over the whole stage: it owns the top screen now. The object leaves
        // instantly and composites nothing more; an animated exit would cut a
        // window of backdrop into the new art (the test DSi: "one thing inside another").
        if (flatArtShown) { reset(); release(); return; }
        // A row that needs no object. Not release(): nothing has asked for the stage,
        // so an opened folder keeps its hold (see holdSpent).
        if (kind == Kind::None) { unwant(); return; }
        holdSpent = true;
        wantedSource = src; wantedSource.adopt();
        if (current().kind == kind && current().id == id) {
            if (staging().kind != Kind::None) { staging().clear(); ++stats.staleDrops; }
            // Re-affirming the already-current object. Ordinarily a no-op,
            // but if it still carries a non-zero flap/travel target with no
            // committed animation actually driving it, that is a stray
            // remnant left by an out-of-order commit() (Back is identity-
            // free and can land on an object still finishing an EARLIER
            // Enter's own committed travel, one real gap this fix does not
            // try to close - see State::commit()'s own comment) that never
            // went through an actual swap to reset it - the only other place
            // these targets are ever reset. Reconcile it here to plain "at
            // rest, on screen" rather than leave it stuck animating toward a
            // target nothing still asks for.
            if (!current().committed) { flapTarget = travelTarget = 0; }
            // Wanted again while still crouched (a Back that landed on the same
            // listing - B at the root): stand back up (tick() plays the crouch
            // back out). Once the hop has begun it runs out, and the object
            // returns from nothing (see tick()).
            if (leaving && hop == 0) leaving = false;
            wantedKind = kind; wantedId = id; return;
        }
        if (staging().kind == kind && staging().id == id) { wantedKind = kind; wantedId = id; return; }
        if (staging().kind != Kind::None) ++stats.staleDrops;
        if (wantedKind != Kind::None) ++stats.retargets;
        Slot &s = staging(); s.clear();
        s.kind = kind; s.id = id; s.generation = ++generation; s.source = wantedSource;
        wantedKind = kind; wantedId = id;
    }
    // One refresh of its way on or off the stage. ridden: whoever draws it takes these steps, one in every refresh, and tick() leaves them out.
    volatile bool ridden = false;
    void presenceStep(int target) {
        presenceVel += (target - presence) * 5 / 32 - presenceVel * 5 / 8;
        presence = std::clamp(presence + presenceVel, 0, Max + 256);
        if (target == Max && std::abs(target - presence) < 16 && std::abs(presenceVel) < 8) { presence = target; presenceVel = 0; }
    }
    void release() { unwant(); holdSpent = true; }
    void unwant() {
        if (staging().kind != Kind::None) { staging().clear(); ++stats.staleDrops; }
        wantedKind = Kind::None; wantedId = 0;
    }
    // Bound to the identity fileBrowse acted on at its press edge; Back is a
    // stage direction and applies to whatever is visible. Nothing is rebound.
    // The hinge is driven only here and by select/deselect: never by the user.
    void commit(Action action, uint32_t id) {
        ++stats.commits;
        if (!visible()) { ++stats.emptyCommits; return; }
        if (action == Action::Enter && (id != current().id || !isFolder(current().kind))) { ++stats.rejectedCommits; return; }
        peek = 0;
        if (action != Action::Enter) holdSpent = true;   // Back is the newer intent: an opened folder's hold ends
        // Only Enter arms Slot::committed. Back is deliberately identity-free
        // ("applies to whatever is visible", per the comment above) and can
        // therefore land on an object that has not yet swapped out from an
        // EARLIER Enter whose own committed travel already finished (a real
        // gap between the browser's own logical position and this object's
        // lagging presence-driven swap - unrelated to this fix). Re-arming
        // committed from that stray Back would block the swap indefinitely,
        // since this same slot can later become "wanted" again in place
        // (no swap ever fires to reset flapTarget/travelTarget) - ground-
        // truthed by the T4 oracle case. Back interrupting a STILL-in-flight
        // committed Enter is unaffected: committed is already true from the
        // Enter and this leaves it alone, so the reversal stays protected.
        // Anticipation: the leaf dips back a little before it swings open, and
        // shuts with a small bounce. Both are kicks to the same decaying
        // spring, so they cost no extra ticks - the flap target is set in the
        // same breath and its own spring converges on exactly the old schedule.
        if (action == Action::Enter) { flapTarget = Max; travelTarget = Max; current().committed = true; entered = true; holdSpent = false; holdTicks = 0;
                                       if (isFolder(current().kind)) anticVel += EnterAnticipKick; }
        else if (current().kind == Kind::Back) { travelTarget = -Max; }
        else { // crouch now, hop once the parent's selection is known
               // Already crouching or hopping, or no longer the selection at all
               // (the cursor moved and it is on its way out): a B changes nothing
               // here. It only arms the parent's return below - and ends an
               // Enter still playing out on it (the new folder's listing came
               // back before the leaf had opened): Back is the newer intent.
               if (leaving || wantedKind != current().kind || wantedId != current().id) { current().committed = false; returnPending = true; return; }
               if (NAV_OBJECT_BACK_SHUTS) flapTarget = 0;
               // A Back that lands on an Enter still swinging open supersedes
               // it: with the leaf now shutting it would never reach the open
               // rest that releases `committed`, and the object could never leave.
               current().committed = false;
               travelTarget = 0; leaving = true; hop = 0; }
        returnPending = action == Action::Back;
    }
    void reset() {
        if (slots[0].kind == Kind::None && slots[1].kind == Kind::None && !presence && !flap && !travel) {
            // Nothing on stage: clear residual spring velocity too (no tick runs
            // while another owner holds the top), without counting a reset.
            presenceVel = flapVel = travelVel = turnVel = 0; turn = 0; flapTarget = travelTarget = peek = 0; nod = nodVel = antic = anticVel = react = reactVel = land = landVel = 0; arrived = wasWanted = entered = false; lastPaintValid = false;
            leaving = false; crouch = hop = charge = 0; carryValid = false; look = Look{}; carry = CarryBeat{}; return;
        }
        slots[0].clear(); slots[1].clear();
        presence = presenceVel = flap = flapVel = travel = travelVel = 0; flapTarget = travelTarget = peek = 0; turn = turnVel = 0; entered = false;
        nod = nodVel = antic = anticVel = react = reactVel = land = landVel = 0; arrived = wasWanted = false;
        leaving = false; crouch = hop = charge = 0; carryValid = false; look = Look{}; carry = CarryBeat{};
        returnPending = false; lastPaintValid = false;
#if NAV_BACK_ARROW_PRERENDER
        backOn = false;
#endif
        ++stats.resets;
    }
#if NAV_BACK_ARROW_PRERENDER
    // ------------------------------------------- the Back arrow's own sequencer
    //
    // The springs above decide WHEN things happen. This decides WHICH stored
    // picture is on the screen while they do. It is the design lane's own
    // mapping (round4/src/clips4.py) written against this file's own state, and
    // it runs once per tick iteration AFTER every spring has stepped, so it can
    // never read a half-stepped tick.
    //
    // Where a strip is ENTERED part way through, the entry frame is the one
    // whose own stored presence (or travel) is nearest the spring's value right
    // now, so the picture never jumps at the join. On every path the design lane
    // measured this picks frame 0 and the sequence is theirs exactly (proved
    // tick by tick - see the host harness); what it adds is the paths they did
    // not cover, above all "the cursor moved off again before the arrow had
    // finished arriving", which is ordinary scrolling and would otherwise pop
    // from a part-grown arrow to a full-sized one.
    static int backCount(uint8_t strip) { return int(NavBackArrowFrames::Strips[strip].count); }
    void backEnter(uint8_t strip, bool byTravel) {
        const NavBackArrowFrames::Strip &s = NavBackArrowFrames::Strips[strip];
        const int want = byTravel ? travel : presence;
        int best = 0, bestDist = 1 << 30;
        for (unsigned i = 0; i < s.count; ++i) {
            const NavBackArrowFrames::Frame &f = NavBackArrowFrames::Frames[s.first + i];
            const int d = std::abs((byTravel ? int(f.travel) : int(f.presence)) - want);
            if (d < bestDist) { bestDist = d; best = int(i); }
        }
        backStrip = strip; backFrame = int16_t(best);
    }
    // A TRAVEL THAT STARTED BEFORE THE ARROW HAD FINISHED GROWING.
    //
    // `commit` and `home` were both stored from the settled arrow, so every one
    // of their pictures is at full presence. A press landing inside the 15-tick
    // arrival - which a quick hand does every time - therefore had nothing
    // part-grown to show and put a FULL-SIZED arrow on the screen for that tick:
    // 41 px of edge and 14.7 px of centroid in one frame at the worst tick,
    // against the folder's own 13 and 5.1 doing the same thing (both measured on
    // the host). That was the one visible regression V59a reported.
    //
    // `grow` is the missing region, stored as a small grid rather than a line,
    // because two independent ladders are running at once: the arrival's
    // presence (which a press does not touch) and the commit's travel (which the
    // arrival does not touch). Both ladders live in the Frame record already, so
    // the entry rule is the same "nearest stored value" rule the rest of this
    // sequencer uses, just on both axes at once. It is re-evaluated every tick
    // instead of advancing an index: the cell is then a pure function of the two
    // springs, so a press, a change of mind and a re-press all land on the right
    // picture without this having to remember how it got there.
    //
    // On the plain path both axes match exactly - the springs step onto stored
    // stations - so the pose the picture was rendered at IS the pose the springs
    // are at, and the harness proves that tick by tick.
    // The nearest stored picture over a SET of strips, on both axes at once.
    // `grow` and `commit` (or `grow` and `home`) are offered together and the
    // nearer one wins, rather than a hard presence threshold picking between
    // them: that way the hand-over happens where the error is smallest instead
    // of at a number someone chose. On the design lane's own paths presence is
    // 4096 on every frame of `commit` and `home`, so the presence term is zero
    // and this reduces exactly to their own "nearest travel" rule - which is
    // why their sequences come out unchanged, tick for tick.
    void backEnterNearest(const uint8_t *strips, int n) {
        int bestStrip = strips[0], bestFrame = 0, bestDist = 1 << 30;
        const int p = presence < Max ? presence : Max;
        for (int k = 0; k < n; ++k) {
            const NavBackArrowFrames::Strip &s = NavBackArrowFrames::Strips[strips[k]];
            for (unsigned i = 0; i < s.count; ++i) {
                const NavBackArrowFrames::Frame &f = NavBackArrowFrames::Frames[s.first + i];
                const int d = std::abs(int(f.presence) - p) + std::abs(int(f.travel) - travel);
                if (d < bestDist) { bestDist = d; bestStrip = int(strips[k]); bestFrame = int(i); }
            }
        }
        backStrip = uint8_t(bestStrip); backFrame = int16_t(bestFrame);
    }
    // `grow` is offered only over the range of sizes it actually holds pictures
    // for. Outside it the arrow has either grown past the grid or shrunk below
    // it, and letting a cell it has left behind win on the travel axis makes it
    // hold its size still for two or three ticks and then step - which is the
    // very thing this is here to stop (measured: 14 px in one frame, at the
    // bottom of the grid, before this was put in).
    bool backGrowHasIt() const {
        return presence >= NavBackArrowFrames::GrowBottomPresence && presence <= NavBackArrowFrames::GrowTopPresence;
    }
    void backEnterTravel(uint8_t settled) {          // settled: Commit going out, Home coming back
        if (!backGrowHasIt()) { backEnter(settled, true); return; }
        const uint8_t pair[2] = {NavBackArrowFrames::Grow, settled};
        backEnterNearest(pair, 2);
    }
    // Leaving. `leave` and `gone` are the SAME presence ladder stored at the two
    // ENDS of the travel axis - 0 and -Max - and `grow` is the middle of it, so
    // all three are offered and the nearest wins. From rest that picks `leave`
    // and from a settled travel `gone`, exactly as before, which is why the
    // design lane's own clips come out unchanged. What it fixes is the cursor
    // moving off half way OUT, where the only picture on offer used to be the
    // fully travelled one: 11 px of lift in a single frame (measured).
    void backEnterLeaving() {
        const uint8_t three[3] = {NavBackArrowFrames::Leave, NavBackArrowFrames::Gone, NavBackArrowFrames::Grow};
        backEnterNearest(three, backGrowHasIt() ? 3 : 2);
    }
    // One phase step of the objects' own idle law, and the station it lands on.
    // The law visits 150 phases in its 5-second cycle (life += LifeStep every
    // second tick); the strip stores every `hold`-th one, so a station is held
    // for `hold` phases. hold = 2 in this build: 75 stations, the lead's memory
    // decision, largest centroid step 0.163 px and no cadence (measured).
    static constexpr int LifeStep = 32768 / IdlePeriod * 2;   // 218
    void backIdleStep() {
        ++backTicks;
        if (backTicks & 1) backLife = uint16_t((backLife + LifeStep) & 32767);
        const int stations = backCount(NavBackArrowFrames::Idle);
        const int hold = stations > 0 ? 150 / stations : 1;
        backStrip = NavBackArrowFrames::Idle;
        backFrame = NAV_OBJECT_IDLE_LIFE ? int16_t((backLife / (LifeStep * hold)) % stations) : 0;
    }
    void backTick(bool wantVisible, bool swapped) {
        if (current().kind != Kind::Back) { backOn = false; return; }
        if (swapped) {
            // The swap tick itself paints nothing (presence is 0); the next one
            // is arrive[0], the 15.6%-grown, 3.4-degrees-turned first frame
            // anyone actually sees.
            backOn = true; backStrip = NavBackArrowFrames::Arrive; backFrame = -1; backTicks = backLife = 0; return;
        }
        if (!backOn) { backOn = true; backStrip = NavBackArrowFrames::Idle; backFrame = 0; backTicks = backLife = 0; return; }
        const bool leaving = backStrip == NavBackArrowFrames::Leave || backStrip == NavBackArrowFrames::Gone;
        const bool travelling = backStrip == NavBackArrowFrames::Commit || backStrip == NavBackArrowFrames::Grow;
        if (!wantVisible) {
            if (!leaving) { backEnterLeaving(); return; }
        } else if (leaving) {
            backEnter(NavBackArrowFrames::Arrive, false); return;   // came back before it had gone
        } else if (travelTarget == -Max) {
            // The travel, from wherever the arrow has grown to. While it is
            // still part grown that picture is in `grow`; once it is grown the
            // stored `commit` is nearer and takes over on its own.
            if (backStrip != NavBackArrowFrames::Commit || presence < Max) { backEnterTravel(NavBackArrowFrames::Commit); return; }
        } else if (travelling) {
            backEnterTravel(NavBackArrowFrames::Home); return;      // the change of mind
        }
        if (backStrip == NavBackArrowFrames::Idle) { backIdleStep(); return; }
        if (backFrame + 1 < backCount(backStrip)) { ++backFrame; return; }
        // Off the end of the strip.
        if (backStrip == NavBackArrowFrames::Arrive) { backTicks = backLife = 0; backIdleStep(); return; }
        if (backStrip == NavBackArrowFrames::Home) {
            // home's last picture IS idle station 0, so the counter restarts
            // there rather than one step past it.
            backStrip = NavBackArrowFrames::Idle; backFrame = 0; backTicks = 1; backLife = 0; return;
        }
        // Commit holds its settled picture; leave and gone hold their last one
        // until presence reaches 0 and nothing is painted at all.
    }
#endif
    // One tick of motion and bounded staging. `motion` false stages only (the
    // stage is not ours yet, e.g. the backdrop is still being prepared).
    bool tick(int elapsed, bool motion = true) {
        elapsed = std::clamp(elapsed, 1, 3);
        if (wantedKind != Kind::None && staging().kind == Kind::None && !(current().kind == wantedKind && current().id == wantedId)) {
            Slot &s = staging(); s.clear(); s.kind = wantedKind; s.id = wantedId; s.generation = ++generation; s.source = wantedSource;
        }
        if (staging().kind != Kind::None) stage(staging(), RowsPerTick * elapsed);
        if (!motion) return active();
        for (int i = 0; i < elapsed; ++i) {
            // Flap's own spring is stepped FIRST, ahead of wantVisible/
            // presence below, purely so Slot::committed can clear in time to
            // affect THIS SAME iteration rather than one tick later (flap's
            // formula depends only on flapTarget/peek and its own prior
            // state, never on wantVisible/presence/turn, so moving its step
            // earlier changes nothing about its own result).
            //
            // Committed is released once the leaf has swung ALL the way open
            // and come to rest there (the spring snaps onto Max: 17 ticks,
            // 283 ms from the press) - the whole Enter, every time. It used to
            // be released at ~83% open (tick 6), which made the Enter only as
            // long as the new folder's listing: a folder of games read from
            // the card kept the folder wanted long enough to open, arrive and
            // settle (the look the owner approved on hardware), but an empty
            // folder, one holding only folders, or any folder listed from RAM
            // announced its first selection within a frame or two, and the
            // folder faded out at 84% open with its arrival squash half gone
            // (the test DSi v59e36, 2026-09-23: "no animation at all" / "really
            // brief"). Nothing here depends on the listing any more. Back
            // still ends it at once (commit()), and the flapTarget test
            // releases it if anything else ever takes the leaf off Max, so an
            // Enter can never hold the stage past its own open.
            int flapGoal = flapTarget;
            if (peek > 0) {
                --peek;
                // Taper the last PeekEase ticks. The spring is fine; what read as
                // a teleport was us stepping its TARGET.
                const int lift = peek >= PeekEase ? PeekFlap : PeekFlap * peek / PeekEase;
                flapGoal = std::max(flapGoal, lift);
            }
            // Carried by its spine, the leaf falls open a hair (navObjectCarry.h).
            if (carry.held) flapGoal = std::max(flapGoal, CarryFlap);
            GameCaseInterior::Motion::spring(flap, flapVel, isFolder(current().kind) ? flapGoal : 0);
            if (current().kind != Kind::None && (flapTarget != Max || (flap == Max && flapVel == 0))) current().committed = false;
            bool swapped = false;
            const bool wantSwap = staging().kind != Kind::None && staging().ready;
            // A slot with its own committed Enter still in flight (State::
            // commit()) stays wanted regardless of what a meanwhile-
            // announced new selection sets wantedKind to, and regardless of
            // wantSwap - see Slot::committed's own comment. Cleared above
            // once flap has opened far enough for content to actually be
            // revealed, at which point ordinary selection-driven visibility
            // (and any swap it enables) resumes exactly as before.
            // The hold after Enter (holdSpent): counted only while the leaf stands open,
            // and only in ticks, so a stopped main loop does not use it up.
            const bool hold = entered && !holdSpent && !leaving && wantedKind == Kind::None && isFolder(current().kind);
            if (hold && !current().committed && ++holdTicks > EnterHoldTicks) holdSpent = true;
            const bool wantVisible = (wantedKind != Kind::None && current().kind == wantedKind && current().id == wantedId && !wantSwap) || current().committed || (hold && !holdSpent);
            // Deselect: the moment this object stops being what the cursor is
            // on, it relaxes out of its nod as it turns away. Edge-triggered on
            // wantVisible, so a long exit does not keep re-kicking it.
            // (Not for Back's hop: it has its own one-way turn, and a nod would
            // swing it back the other way at the push-off.)
            if (wasWanted && !wantVisible && isFolder(current().kind) && !leaving) nodVel -= DeselectSettleKick;
            wasWanted = wantVisible;
            // Arrival: the leaf has finished swinging open. One squash, once per
            // Enter, released again when it shuts past halfway.
            if (isFolder(current().kind)) {
                if (!arrived && flapTarget == Max && flap >= Max - Max / 10) { arrived = true; reactVel += EnterArriveKick; }
                else if (arrived && flap < Max / 2) arrived = false;
            } else arrived = false;
            const int target = wantVisible ? Max : 0;
            const int presenceBefore = presence;   // Back's hop starts from here, not from the spring's first step down
            if (!ridden) presenceStep(target);
            // Back: crouched for as long as this is still the selection; the
            // moment it is not (the parent's selection has been announced, or
            // nothing is), the hop starts, and it owns presence until it has run
            // out. Wanted again before it hopped, it stands back up.
            if (leaving) {
                if (hop == 0 && !wantVisible && crouch >= CrouchTicks && charge >= ChargeMinTicks) {
                    hop = 1; hopFrom = std::min(presenceBefore, Max);   // from wherever it is (still arriving, say)
                    if (isFolder(current().kind)) reactVel += HopPopKick;
                } else if (hop == 0) {
                    if (crouch < CrouchTicks) ++crouch; else if (charge < 1 << 20) ++charge;
                    // Not wanted any more but not yet charged: hold, fully there.
                    if (!wantVisible) { presence = presenceBefore; presenceVel = 0; }
                }
                else if (hop < HopTicks) ++hop;
                if (hop > 0) { presence = hopFrom * hopPresence(hop) / Max; presenceVel = 0; }
            } else if (crouch > 0 && hop == 0) { charge = 0; --crouch; }
#if NAV_HELD_CARD
            // The spring's last tenth is out of sight: with the held card on either side of the change it is not waited for.
            const bool gone = (presence < 24 && std::abs(presenceVel) < 32)
                || (wantSwap && !leaving && presence < 400 && (staging().kind == Kind::Held || current().kind == Kind::Held))
                || (current().kind == Kind::Held && wantedKind == Kind::None && !leaving && presence < 400);   // a preview waits for the stage
#else
            const bool gone = presence < 24 && std::abs(presenceVel) < 32;
#endif
            if (target == 0 && gone) {
                presence = presenceVel = 0;
                if (wantSwap) {
                    currentSlot ^= 1; staging().clear(); ++stats.swaps; swapped = true; carryValid = false;
                    flapVel = travelVel = 0; flapTarget = travelTarget = 0; peek = 0; entered = false;
                    // The beats belong to the object that just left, not to the
                    // one arriving. Clearing them here cannot show a jump: the
                    // swap only ever happens at presence 0, with nothing on
                    // screen. Without this the incoming folder's own nod is
                    // whatever is left of the outgoing one's deselect settle.
                    nod = nodVel = antic = anticVel = react = reactVel = land = landVel = 0; arrived = false;
                    look = Look{};   // the swap happens at presence 0: nothing on screen to snap
                    carry = CarryBeat{};   // and the carry's beats belonged to the object that left
                    turn = EntryTurn; turnVel = 0; // arrive turned a little away, settle square
#if NAV_HELD_CARD
                    if (current().kind == Kind::Held) { turn = 0; held.arrive(); }
#endif
                    if (isFolder(current().kind)) nodVel += SelectNodKick; // a friendly nod as it lands on stage
                    if (returnPending && isFolder(current().kind)) { flap = Max; travel = Max; }
                    else { flap = travel = 0; if (isFolder(current().kind)) peek = PeekTicks; }
                    returnPending = false;
                } else if (wantedKind == Kind::None && current().kind != Kind::None) {
                    current().clear(); flap = travel = 0; flapTarget = travelTarget = peek = 0; entered = false;
                }
            }
            // The hop has run out and nothing is on screen: whatever comes next
            // (the swap above, an empty stage, or this same object wanted back)
            // starts from rest. Resetting it any earlier would snap the pose.
            if (leaving && hop >= HopTicks && presence == 0) { leaving = false; hop = crouch = charge = 0; }
            // Grace: while wanted, the turn settles to square; while leaving, it turns away.
            // Back's hop turns the other way on its own curve, so the grace turn
            // stays out of it - together they swung back at the push-off.
#if NAV_HELD_CARD
            if (current().kind == Kind::Held) held.tick();
            const int turnTarget = wantVisible || leaving || current().kind == Kind::Held ? 0 : -EntryTurn;   // its own swing
#else
            const int turnTarget = wantVisible || leaving ? 0 : -EntryTurn;
#endif
            if (current().kind == Kind::None) { turn = turnTarget; turnVel = 0; } // nothing to turn: rest, no residual velocity
            else {
                turnVel += (turnTarget - turn) / 5 - turnVel * 2 / 3;
                turn = std::clamp(turn + turnVel, -2 * Max, 2 * Max);
                if (std::abs(turnTarget - turn) < 12 && std::abs(turnVel) < 8) { turn = turnTarget; turnVel = 0; }
            }
            look.tick(lookCanAct());
            if (current().kind != Kind::None) carry.tick(carryWho(), carryCanAct()); else carry = CarryBeat{};
            // Restrained life: the idle phase advances every second tick while an object is visible.
            // (Held still during a Back: the crouch and charge replace it, and a
            // swaying pose would be re-rendered through the listing - the stutter
            // the charge is built to avoid.)
            ++ticks; if (NAV_OBJECT_IDLE_LIFE && visible() && !leaving && (ticks & 1)) life = (life + 32768 / IdlePeriod * 2) & 32767;
            travelVel += (travelTarget - travel) / 6 - travelVel * 2 / 3;
            travel = std::clamp(travel + travelVel, -Max, Max);
            if (std::abs(travelTarget - travel) < 12 && std::abs(travelVel) < 8) { travel = travelTarget; travelVel = 0; }
            // Each child's own paper sheet: a real spring (not a function of
            // flap alone), so an interrupted open/close blends from the
            // sheet's own current position AND velocity - never a reset -
            // exactly like flap/travel above. The target is a cheap,
            // per-sheet-staggered read of flap alone (no pose, no
            // projectV - paint() may skip entirely on an unchanged-pose
            // frame, so this must not depend on anything only computed
            // there); a slightly early target is safe, since folderBody's
            // own real occlusion clip (folderRowRevealedBelow, unchanged) is
            // what actually keeps an unrevealed sheet from ever being seen,
            // regardless of how far this spring alone has driven it. k1=6,
            // vel/2 gives a small (~4% of the full travel), quick bounce
            // and a soft settle within about 16 ticks - restrained, not a
            // flail - matching this file's other springs in shape.
            if (isFolder(current().kind)) {
                // Stagger across the height THIS gesture actually reaches, not
                // across Max. Merely selected, flap only reaches PeekFlap (1100);
                // committed, it reaches Max (4096). The old absolute thresholds
                // (ci * SheetStagger = 0/1365/2730) were calibrated for the
                // committed open and then reused for the peek, so sheet 1 missed
                // its threshold by 265 and sheet 2 never had a chance: one card,
                // always the first, every time a folder was highlighted.
                // Sheets follow PRESENCE, not the select peek.
                //
                // Driving them off `flap` was wrong in kind, not degree: flap only
                // rises for the PeekTicks anticipation and then collapses back to
                // flapTarget, so the sheets rose and immediately retracted. There
                // was never a settled pose to settle INTO - which is why easing the
                // peek made the target smooth and the owner still saw them "jumping
                // down or teleporting away". Simulated, the old path ran
                // 4266/4255/2661 at the peak and was back to 0/0/0 twenty ticks
                // later, dipping ~170 BELOW the fold on the way.
                //
                // Papers follow the exemplar's model (PaperPeek/PaperCue above):
                // 0 tucked, Max seated, Max+peek resting above the pocket rim.
                // Arrival is an explicit per-sheet TICK table, not a spring
                // threshold - a threshold produces even gaps by construction and
                // reads as a wave; PaperCue's uneven gaps are what make it pop.
                Slot &o = current();
                const int n = std::min(o.source.childCount, int(Source::MaxChildren));
                const int row = std::clamp(n - 1, 0, 2);
                if (presence > 0) ++o.paperTick; else o.paperTick = 0;
                auto dice = [&o]() { o.paperRng = o.paperRng * 1664525u + 1013904223u; return o.paperRng >> 8; };
                auto isOut = [&](int ci) { return ci < n && o.source.childHasIcon[ci] && o.paperTick >= PaperCue[row][ci]; };
                // Where a sheet rests: tucked, seated while the folder is open or
                // opening, otherwise PaperPeek - sunk by the crouch while it winds up.
                // "Open" is flapTarget == Max, the exemplar's own test. It is NOT
                // Slot::committed: that marks an Enter in flight and clears once the
                // leaf has opened (it was five-sixths), so testing it put the papers back to
                // peeking - and let the idle pops resume - inside an open folder
                // (oracle, Enter then hold: a pop at +2.2 s).
                const bool open = o.committed || flapTarget == Max;
                auto floorOf = [&](int ci) {
                    if (!isOut(ci)) return 0;
                    // pushed down by Back's crouch (they follow on their own springs), and flicked from there
                    if (leaving || crouch > 0) return std::max(0, Max + PaperPeek[row][ci] - CrouchDuck * easeSmooth(std::min(crouch, CrouchTicks) * 4096 / CrouchTicks) / 4096);
                    int f = open ? Max : Max + PaperPeek[row][ci];
                    if (ci == o.hopSheet && o.hopClock > 0) f -= o.hopApex * PopCrouchPct / 100;
                    return f;
                };
                // A launch is AIMED: the push is whatever takes the sheet from where
                // it is now to `apex` above where it rests, so a sheet caught half
                // way is sent to the same height and never over the top.
                auto launch = [&](int ci, int apex, int spin) {
                    const int rise = floorOf(ci) + apex - o.sheetLift[ci];
                    if (rise > 0) o.sheetLiftVel[ci] = std::max(o.sheetLiftVel[ci], paperRoot(2 * PaperGravity * rise) + PaperGravity / 2);
                    o.sheetSpinVel[ci] += spin;
                    o.sheetLanded[ci] = false;
                };
                // Stage one moment on sheet ci: apex 0 is a jiggle (a rock in place),
                // anything else a hop of that height. Lean and drift share one
                // side, so the sheet tips the way it travels.
                auto stageMoment = [&](int ci, int apex) {
                    const int side = (dice() & 1) ? 1 : -1;
                    o.hopSheet = ci; o.hopApex = apex;
                    o.hopClock = apex ? PopCrouchTicks : 7;
                    o.hopShiver = apex ? PopShiver : PopJiggle;
                    o.hopSpin = side * (PopSpinMin + int(dice() % unsigned(PopSpinSpan)));
                    o.hopDrift = side * (PopDriftMin + int(dice() % unsigned(PopDriftSpan)));
                };
                // The arrival: each sheet goes at its own cue.
                if (wantVisible)
                    for (int ci = 0; ci < n; ++ci)
                        if (o.source.childHasIcon[ci] && o.paperTick == PaperCue[row][ci])
                            launch(ci, PaperApex[row][ci], (2 * ci - (n - 1)) * PaperPopSpin / 2 + (n == 1 ? PaperPopSpin / 2 : 0));
                // Back: the push-off flicks the papers up out of their duck -
                // cartoon physics on top of the carry, which alone only makes
                // them lighter as the hop slows (they would ride it level).
                if (leaving && hop == HopToss && HopTossApex > 0)
                    for (int ci = 0; ci < n; ++ci)
                        if (isOut(ci)) launch(ci, HopTossApex, (2 * ci - (n - 1)) * PaperPopSpin / 2 + (n == 1 ? PaperPopSpin / 2 : 0));
                // The carry (navObjectCarry.h). Lifted: the lift has pressed the
                // papers into the pocket (their inertia, below); a moment later they
                // pop up together and lean out. Set down somewhere new: they hop and
                // land one after another, the last one a real pop. Put back: one
                // paper, the middle one, sighs up and settles.
                if (carry.paperCue != CarryBeat::PaperNone) {
                    const int age = carry.paperAge;
                    for (int ci = 0; ci < n; ++ci) {
                        if (!isOut(ci)) continue;
                        const int lean = (2 * ci - (n - 1)) * PaperPopSpin / 2 + (n == 1 ? PaperPopSpin / 2 : 0);
                        if (carry.paperCue == CarryBeat::PaperLift && age == CarryPaperLiftAt + ci) launch(ci, CarryPaperLiftApex, lean);
                        else if (carry.paperCue == CarryBeat::PaperLand && age == CarryPaperLandAt + CarryPaperStagger * ci)
                            launch(ci, ci == n - 1 && n > 1 ? CarryPaperPopApex : CarryPaperLandApex, lean / 2);
                        else if (carry.paperCue == CarryBeat::PaperSigh && age == CarryPaperLandAt && ci == (n - 1) / 2) launch(ci, CarryPaperSighApex, lean / 2);
                        else if (carry.paperCue == CarryBeat::PaperRiffle) {
                            // A step: the papers riffle across the pocket the way it
                            // moved, one after another, each tipping that way.
                            const int order = carry.paperDir > 0 ? ci : n - 1 - ci;
                            if (age == CarryPaperRiffleAt + CarryPaperRiffleStagger * order) launch(ci, carry.paperApex, carry.paperDir * PaperPopSpin / 2);
                        }
                    }
                }

                // Idle popcorn (see the Pop* constants). Only while merely the
                // selection and fully on stage; everything pending is dropped the
                // moment that stops, and a sheet already in the air just lands.
                const bool popsAllowed = wantVisible && !open && n > 0 && presence >= Max && !leaving && carry.idle();
                if (!popsAllowed) {
                    o.hopWait = -1; o.hopClock = 0; o.hopSheet = -1; o.answerWait = 0; o.answerSheet = -1; o.popTick = 0;
                } else {
                    bool down = o.paperTick > PaperCue[row][n - 1];
                    for (int ci = 0; ci < n && down; ++ci)
                        if (o.source.childHasIcon[ci] && (!o.sheetLanded[ci] || std::abs(o.sheetLiftVel[ci]) > 8)) down = false;
                    if (down) ++o.popTick;
                    // A chained hop goes on its own short timer, even while the first is
                    // still in the air - that overlap is what makes it read as a pot.
                    if (o.answerSheet >= 0 && o.hopClock == 0 && --o.answerWait <= 0) { stageMoment(o.answerSheet, o.answerApex); o.answerSheet = -1; }
                    if (down && o.hopClock == 0 && o.answerSheet < 0) {
                        if (o.hopWait < 0) o.hopWait = PopFirstMin + int(dice() % unsigned(PopFirstSpan));
                        else if (o.hopWait > 0) --o.hopWait;
                        else {
                            int ci = int(dice() % unsigned(n));
                            if (n > 1 && ci == o.lastPop) ci = (ci + 1 + int(dice() % unsigned(n - 1))) % n;
                            if (o.source.childHasIcon[ci]) {
                                const unsigned kind = dice() % 100u;
                                int apex = 0;                                                  // jiggle
                                if (kind >= unsigned(PopJiggleOdds + PopSmallOdds + PopMediumOdds)) apex = PopBigMin + int(dice() % unsigned(PopBigSpan));
                                else if (kind >= unsigned(PopJiggleOdds + PopSmallOdds)) apex = PopMediumMin + int(dice() % unsigned(PopMediumSpan));
                                else if (kind >= unsigned(PopJiggleOdds)) apex = PopSmallMin + int(dice() % unsigned(PopSmallSpan));
                                stageMoment(ci, apex);
                                o.lastPop = ci;
                                if (apex && n > 1 && dice() % unsigned(PopChainOdds) == 0) {
                                    const int cj = (ci + 1 + int(dice() % unsigned(n - 1))) % n;
                                    if (o.source.childHasIcon[cj]) {
                                        o.answerSheet = cj; o.answerApex = std::max(PopSmallMin, apex * PopChainPct / 100);
                                        o.answerWait = PopChainMin + int(dice() % unsigned(PopChainSpan));
                                    }
                                }
                            }
                            o.hopWait = o.popTick > PopCalmAfter ? PopCalmMin + int(dice() % unsigned(PopCalmSpan))
                                                                 : PopGapMin + int(dice() % unsigned(PopGapSpan));
                        }
                    }
                    // The wind-up: a tiny - + - rock while it sinks, then away.
                    if (o.hopClock > 0 && o.hopSheet >= 0 && (o.hopClock & 1))
                        o.sheetSpinVel[o.hopSheet] += (o.hopClock & 2) ? o.hopShiver : -o.hopShiver;
                }

                // Secondary motion (Carry* above): the folder's own acceleration this tick.
                BodyMotion bm = bodyMotion(travel, turn + look.yaw + carry.yaw, nod, crouch, hop, charge);
                bm.lift += carry.liftQ8();   // carried: the papers feel it rise, fall and touch down
                if (!carryValid) { carryLift1 = carryLift2 = bm.lift; carryYaw1 = carryYaw2 = bm.yaw; carryValid = true; }
                const int accLift = bm.lift - 2 * carryLift1 + carryLift2, accYaw = bm.yaw - 2 * carryYaw1 + carryYaw2;
                carryLift2 = carryLift1; carryLift1 = bm.lift; carryYaw2 = carryYaw1; carryYaw1 = bm.yaw;

                for (int ci = 0; ci < Source::MaxChildren; ++ci) {
                    const bool out = isOut(ci);
                    const int floor = floorOf(ci);
                    int &pos = o.sheetLift[ci]; int &vel = o.sheetLiftVel[ci];
                    // Back's crouch HOLDS the papers: they ease down with it - half the
                    // way to their duck every tick, rock and slide halving too - and
                    // are exactly still when it is. Left to their springs they bobbed
                    // on into the listing, where the menu draws one frame in four and
                    // every change of theirs forces a full repaint (the owner's
                    // stutter). The hop hands them back to physics with its flick.
                    const bool crouchHold = leaving && hop == 0;
                    if (crouchHold && out) {
                        // Ride the duck exactly (its own eased curve), and halve any
                        // difference a paper brought in (one caught mid-pop) each tick.
                        // The crouch has already stepped this tick, so last tick's duck
                        // is one crouch step back - unless it is holding (charging).
                        const int prevCrouch = charge > 0 ? crouch : std::max(0, crouch - 1);
                        const int wasFloor = std::max(0, Max + PaperPeek[row][ci] - CrouchDuck * easeSmooth(prevCrouch * 4096 / CrouchTicks) / 4096);
                        pos = floor + (pos - wasFloor) / 2; if (std::abs(floor - pos) < 8) pos = floor;
                        vel = 0; o.sheetLanded[ci] = true;
                        o.sheetSpin[ci] -= o.sheetSpin[ci] / 2; if (std::abs(o.sheetSpin[ci]) < 8) o.sheetSpin[ci] = 0;
                        o.sheetShift[ci] -= o.sheetShift[ci] / 2; if (std::abs(o.sheetShift[ci]) < 4) o.sheetShift[ci] = 0;
                        o.sheetSpinVel[ci] = o.sheetShiftVel[ci] = 0;
                        continue;
                    }
                    if (out && (accLift | accYaw)) {
                        const int w = CarryWeight[ci];
                        vel -= std::clamp(accLift * CarryPx / 256, -CarryMaxG, CarryMaxG) * w / 256;
                        o.sheetShiftVel[ci] -= accYaw * CarrySlide / 256 * w / 256;
                        o.sheetSpinVel[ci] -= accYaw * CarryLean / 256 * w / 256;
                    }
                    // Gravity always; below its resting height the pocket pushes back
                    // unless the sheet is on its way up in flight; above it, air.
                    const int anchor = floor + PaperGravity * PaperFloorK, damp = vel / PaperFloorD;
                    vel -= PaperGravity;
                    if (pos < anchor && vel <= PaperFreeSpeed) vel += std::min((anchor - pos) / PaperFloorK, PaperGravity + PaperMaxPush) - damp;
                    else if (vel < 0) vel -= vel / PaperDragDown;
                    pos = std::clamp(pos + vel, 0, SheetLiftCeiling);
                    if (pos == 0 && vel < 0) vel = 0;
                    if (std::abs(floor - pos) < 6 && std::abs(vel) < 6) { pos = floor; vel = 0; }
                    // Touchdown, latched and released again once the sheet is back
                    // in the air. The sheet rocks; and while the folder is merely
                    // selected it CATCHES the sheet - the body dips and springs back,
                    // the front leaf flexes open a hair and shuts, the papers already
                    // in the pocket rock - all in proportion to how hard it came down.
                    // (While the folder is open the sheets are only being seated; the
                    // leaf is busy with the Enter swing, so no catch.)
                    bool &landed = o.sheetLanded[ci];
                    if (!landed && out && vel <= 0 && pos <= floor + 200) {
                        landed = true; const int hit = std::min(-vel, 700);
                        o.sheetSpinVel[ci] += ((ci & 1) ? -SheetLandKick : SheetLandKick) * hit / 700;
                        reactVel += FolderReactKick * hit / 700;
                        if (!open) {
                            landVel += LandDipKick * hit / 700;
                            anticVel -= LandGulpKick * hit / 700;
                            for (int cj = 0; cj < n; ++cj)
                                if (cj != ci && o.sheetLanded[cj]) {
                                    o.sheetSpinVel[cj] += (((cj + ci) & 1) ? -LandJostle : LandJostle) * hit / 700;
                                    // Only a real pop lands this hard (small hops arrive at
                                    // ~400, medium ~560): the others are bumped up ~1 px.
                                    if (hit > 600) o.sheetLiftVel[cj] += PopSympathy * (hit - 600) / 100;
                                }
                        }
                    } else if (landed && pos > floor + 500) landed = false;
                    wobble(o.sheetSpin[ci], o.sheetSpinVel[ci], 2048);
                    // Sideways: back into the sheet's own slot on the file's own wobble
                    // spring (peak about equals the push, home in ~10 ticks). NOT a
                    // hand-rolled integer spring: the first cut used -x/5 - v/3, whose
                    // truncating divides stop damping below |v| 3, so it never reached its
                    // snap and each sheet kept oscillating by a sixteenth of a unit
                    // forever - every edge flickering, which the owner saw as the cards
                    // "shaking constantly". wobble()'s snap thresholds are sized for this.
                    wobble(o.sheetShift[ci], o.sheetShiftVel[ci], 64);
                }
                // The crouch ran out: let it go.
                if (o.hopClock > 0 && --o.hopClock == 0) {
                    const int ci = o.hopSheet;
                    o.hopSheet = -1;
                    if (popsAllowed && ci >= 0 && ci < n && o.source.childHasIcon[ci] && o.hopApex > 0) {
                        launch(ci, o.hopApex, o.hopSpin);
                        o.sheetShiftVel[ci] += o.hopDrift;
                    }
                }
            }
            // The folder's own beats. Folder-only, so the arrow and the plaque
            // are untouched; each decays to rest from wherever it is.
            if (isFolder(current().kind)) { wobble(land, landVel, 1024); wobble(nod, nodVel, 1024); wobble(antic, anticVel, 2400); wobble(react, reactVel, 1024); }
            else { nod = nodVel = antic = anticVel = react = reactVel = land = landVel = 0; }
#if NAV_BACK_ARROW_PRERENDER
            // Last, so every spring this reads has already stepped.
            backTick(wantVisible, swapped);
#else
            (void)swapped;
#endif
        }
        return active();
    }
    // The full identity-matching decision for a folder's own children sample
    // (navFolderContents.h), factored out of the platform glue
    // (navObjectScene.cpp's navObjectAttachChildren, which cannot be
    // host-compiled at all - it pulls in gl2d.h through ThemeTextures.h) so
    // the actual behavior production runs is host-testable here, the same
    // way NavFolderContentsCoordinator makes the tick-arbitration side
    // host-testable. Matches by (id, generation) against whichever of our
    // two slots still wants it - id alone would let a sample meant for an
    // EARLIER visit to the same id (the user left and came back) land on the
    // current visit. Converts immediately via convertChildren() rather than
    // relying on stage(), which never runs on current() - this is what makes
    // a late sample reaching an already-visible, already-ready folder still
    // take effect. Returns false (no-op) for a stale, cancelled, or
    // not-yet-ready sample.
    bool attachChildren(uint32_t id, uint32_t generation, const NavFolderContents::Sample &sample) {
        if (!sample.ready) return false;
        Slot *target = nullptr;
        if (isFolder(staging().kind) && staging().id == id && staging().generation == generation) target = &staging();
        else if (isFolder(current().kind) && current().id == id && current().generation == generation) target = &current();
        if (!target) return false;
        Source &src = target->source;
        src.childCount = sample.count;
        for (int i = 0; i < sample.count && i < Source::MaxChildren; ++i) {
            const auto &c = sample.children[i];
            src.children[i].kind = c.kind == NavFolderContents::Kind::Folder ? 0 : 1;
            src.children[i].hasIcon = c.hasIcon;
            // Borrowed for exactly this call: adoptChildren() below copies
            // into owned storage synchronously, before returning to a
            // caller whose Sample (a single static inside
            // navFolderContents.cpp) the very next tick() for a different
            // identity will overwrite.
            src.children[i].icon = c.hasIcon ? c.icon : nullptr;
            src.children[i].iconPalette = c.hasIcon ? c.palette : nullptr;
        }
        src.adoptChildren();
        convertChildren(*target); // bounded and immediate - touches only source/childIcon/childrenConverted/childRevision, never presence/flap/travel/turn
        return true;
    }
    // A selected folder's face, and an app's plaque, follow the bottom tile (navFolderFace.h): the
    // tile has stepped to another frame of the folder's own animated art, and
    // the face takes the same bitmap, palette and flips - the whole icon, onto
    // the same seated quad as the still art (folderBody, plaqueBody), so it is placed,
    // never stretched. Only the WANTED object, found by id in whichever slot
    // holds it; wantedSource follows too, so an object staged again after a
    // reset() starts on the tile's frame. Presence, the leaf, travel, the turn
    // and the papers are not touched, so a frame never restarts the
    // choreography; the repaint comes from iconRevision in paintKey().
    // Held while Back takes the current object away: the charge is placement
    // only (chargePlacement), and a new frame there would be a full render
    // inside the parent's listing. Returns true when the face shows these
    // pixels (or will, once staged); false when held or no longer wanted, and
    // the caller simply offers the frame again next tick.
    bool updateIcon(uint32_t id, const uint8_t *bytes, const uint16_t *palette, bool flipX, bool flipY) {
        const Kind kind = wantedKind;
        if (!bytes || !palette || (kind != Kind::Folder && kind != Kind::App) || wantedId != id || !wantedSource.hasIcon) return false;
        Slot *target = nullptr;
        if (staging().kind == kind && staging().id == id) target = &staging();
        else if (current().kind == kind && current().id == id) target = &current();
        if (target == &current() && leaving) return false;
        auto take = [&](Source &src) {
            memcpy(src.iconBytes, bytes, sizeof src.iconBytes); memcpy(src.iconPal, palette, sizeof src.iconPal);
            src.iconFlipX = flipX; src.iconFlipY = flipY;
        };
        take(wantedSource);
        if (!target || !target->source.hasIcon) return true;
        // Another frame index can hold the very same picture: then there is
        // nothing to re-light and nothing to repaint.
        Source &src = target->source;
        if (src.iconFlipX == flipX && src.iconFlipY == flipY && !memcmp(src.iconBytes, bytes, sizeof src.iconBytes)
            && !memcmp(src.iconPal, palette, sizeof src.iconPal)) return true;
        take(src);
        // Only the rows already staged are re-lit here; stage() lights the rest
        // from the same source.
        convertIconRows(*target, 0, target->rows);
        ++target->iconRevision;
        return true;
    }
    // True when nothing but the family's slow idle sway will move for at least
    // `ticks` ticks: no presence, leaf, travel, turn or beat in motion, no Back
    // in flight, and no paper in the air, winding up or due to pop. The menu's
    // card WRITES (history, settings, the log) wait for this, so their 40-110 ms
    // stalls never land inside an animation - in v59e28 a history save (75 ms)
    // and a settings save (108 ms) landed in the middle of Back's hop.
    bool quietFor(int ticks) const {
        if (leaving || crouch || hop) return false;
        if (!look.idle()) return false;
        if (!carry.idle()) return false;
        if (presenceVel || flapVel || travelVel || turnVel || nodVel || anticVel || reactVel || landVel) return false;
        if (nod || antic || react || land) return false;
        if (presence != 0 && presence != Max) return false;
        if (staging().kind != Kind::None) return false;   // something is about to arrive
        const Slot &o = current();
        if (presence == 0 || !isFolder(o.kind)) return true;
        const int n = std::min(o.source.childCount, int(Source::MaxChildren));
        if (n > 0 && o.paperTick <= PaperCue[std::clamp(n - 1, 0, 2)][n - 1] + 30) return false;   // still arriving
        for (int ci = 0; ci < n; ++ci)
            if (o.source.childHasIcon[ci]   // a paper without an icon is never drawn and never lands
                && (!o.sheetLanded[ci] || o.sheetLiftVel[ci] || o.sheetSpinVel[ci] || o.sheetShiftVel[ci]
                    || o.sheetSpin[ci] || o.sheetShift[ci])) return false;   // a rocking paper has no speed on the tick it turns round
        if (o.hopClock > 0 || o.answerSheet >= 0) return false;
        if (o.hopWait >= 0 && o.hopWait < ticks) return false;
        return true;
    }
    uint32_t paintKey() const {
        uint32_t k = current().generation * 2654435761u;
        k ^= uint32_t(presence) * 40503u; k ^= uint32_t(flap + 8192) * 2246822519u; k ^= uint32_t(travel + 8192) * 3266489917u;
        k ^= uint32_t(turn + 16384) * 2654435769u;
#if NAV_BACK_ARROW_PRERENDER
        // A pre-rendered arrow's picture is decided entirely by WHICH stored
        // frame it is showing: same frame, same pixels, same ground shadow, same
        // fade, same rectangle. So its key carries the frame rather than `life`,
        // and the scene's existing dirty check does the still-frame work for
        // free - the 75-station idle holds one picture for two phase steps, so
        // half of today's idle repaints stop happening. Local to Back: every
        // other kind hashes exactly what it hashed before.
        if (current().kind == Kind::Back) k ^= (uint32_t(backStrip) * 4096u + uint32_t(uint16_t(backFrame)) + 1u) * 1597334677u;
        else
#endif
        // A plaque that only breathes is painted 15 times a second: its edges move a third of a dot a second at the most.
        // It mostly stands in for a program's box while that is being drawn, and the box gets the time.
        if (NAV_APP_PLATE && current().kind == Kind::App) k ^= life / (32768 / IdlePeriod * 4) * 1597334677u;
        else k ^= life * 1597334677u;
        // A late children sample landing on an already-visible current() slot
        // changes what folderBody() draws without touching pose or generation
        // (see navObjectAttachChildren/convertChildren) - fold it in so the
        // dirty-check above does not skip a repaint the new art actually needs.
        k ^= current().childRevision * 374761393u;
        // ...and the face following its tile (updateIcon), the same way.
        k ^= current().iconRevision * 2146121005u;
        // Each child's own paper sheet keeps rising/bouncing/settling on its
        // OWN spring after flap/travel/presence/turn have already stopped
        // changing (the sheet's own settle can legitimately outlast the
        // panel's, per its own "small quick bounce, soft settle" tuning) -
        // without folding this in, those trailing ticks hash identically to
        // the previous frame and the dirty-check above skips repainting them,
        // silently freezing the last visible moment of a sheet's own motion
        // (and, while it is still climbing toward first becoming visible,
        // any tick where nothing else happened to change either) even though
        // it is still moving. Folded in per child so a single spring's own
        // motion is never masked by another's unrelated value colliding.
        for (int ci = 0; ci < Source::MaxChildren; ++ci) k ^= uint32_t(current().sheetLift[ci] + 4096) * (2246822519u + unsigned(ci) * 374761393u);
        // The choreography springs keep moving after flap/travel/presence/turn
        // have stopped; without folding them in the dirty-check would freeze a
        // nod, a reaction or a sheet's rock mid-motion.
        for (int ci = 0; ci < Source::MaxChildren; ++ci) k ^= uint32_t(current().sheetSpin[ci] + 4096) * (2654435761u + unsigned(ci) * 40503u);
        for (int ci = 0; ci < Source::MaxChildren; ++ci) k ^= uint32_t(current().sheetShift[ci] + 4096) * (1597334677u + unsigned(ci) * 2246822519u);
        k ^= uint32_t(nod + 4096) * 2246822519u; k ^= uint32_t(antic + 4096) * 374761393u; k ^= uint32_t(react + 4096) * 3266489917u;
        k ^= uint32_t(land + 4096) * 668265263u;
        if (current().kind != Kind::Back) { k ^= uint32_t(look.yaw + 16384) * 3550635116u; k ^= uint32_t(look.perk + 4096) * 4252017349u; }
        if (current().kind != Kind::Back) { k ^= uint32_t(carry.yaw + 16384) * 2860486313u; k ^= uint32_t(carry.liftQ8() + 8192) * 3037000493u; k ^= uint32_t(carry.tilt + 4096) * 1181783497u; }
        // Not the charge: it is applied when the picture is placed (chargePlacement), never rendered.
        k ^= uint32_t(crouch + 1) * 1103515245u; k ^= uint32_t(hop + 1) * 2891336453u;
        return k ? k : 1;
    }
};

// ------------------------------------------------------------------ rendering
struct Trig { int (*sin)(int); int (*cos)(int); };
// The Back arrow's rest yaw moved with the pre-rendered art: -3400 (-37.35 deg)
// is outside the range the rest of the family is seen from (folder -2800, case
// -2000, plaque -1800), and it is where the hook reads most closed. -2400 is
// exactly half way between the folder's and the case's, and it is the most
// turned-away angle at which the hook has finished opening (measured over 29
// yaws: MEASURES.md section 1). With the pre-rendered arrow the number is
// carried in the stored poses as well and this constant only documents it; with
// the switch off the polygon arrow gets its own old angle back untouched.
constexpr int YawFolder = -2800, YawBack = NAV_BACK_ARROW_PRERENDER ? -2400 : -3400, YawApp = -1800, TiltRest = -1200;
// How far below the corners' own origin the ground sits, in the same object-
// unit space the body geometry (folderBody/arrowBody/plaqueBody) is built in.
// GameCaseRaster::FloorY (64) is calibrated for the case's own silhouette and
// its 1x rest scale; these objects render on a smaller silhouette at 1.5x
// (RestScale below), so reusing FloorY projected the floor past the bottom of
// the 152-row canvas and the shadow rasterized with zero coverage on every
// pose (host-measured; see the shadow regression). This value keeps the
// footprint just under the body's own drawn base across the full hover, turn,
// entry and exit range this file exercises.
constexpr int ShadowFloorY = 24;
// The folder's own floor, one sheet thickness lower, because the continuous
// sheet's lowest drawn point is the spine rather than the crease. This is not
// cosmetic: at this tilt the projected footprint is only about two pixels tall,
// and with the floor left at 24 the folder's hull thinned to 2.09px and the
// rasterized shadow broke into two lobes with a 25px hole between them at rest
// (host-measured). Deliberately a folder-only value, passed at the call, so the
// Back arrow's and the App plaque's own calibrated shadows are untouched.
constexpr int FolderShadowFloorY = ShadowFloorY + 4; // + FoldThick, which is declared with the body geometry below
using GameCaseRaster::Width; using GameCaseRaster::Height; using GameCaseRaster::Pixels; using GameCaseRaster::Point; using GameCaseRaster::Pose;

// ------------------------------------------------------- the object's shadow
//
// WHY THIS IS NOT GameCaseRaster::shadow ANY MORE.
//
// Two measured faults, neither of them a tuning question:
//
//  1. IT QUANTISES TO A SINGLE ALPHA STEP. That function casts a convex hull
//     onto the floor and blurs it with a separable triangular kernel whose
//     smallest vertical radius is 3 px. The case's own footprint is 125 x 11 px
//     and survives that; these objects render 1.5x larger on a much smaller
//     silhouette, and their footprint is 97.5 x 2.3 px at the settled rest pose
//     (host-measured). Blurring 2.3 px with a 3 px radius dilutes the peak
//     coverage until it rounds to alpha 1 of 31 - and it does so uniformly:
//     all 268 covered pixels came back at exactly 1, with no other value
//     anywhere in the histogram. There is no gradient left to amplify. Raising
//     the level inside that function's own output is not possible: any gain on
//     a single alpha step gives a hard-edged uniform blob, which is worse than
//     the invisible film it replaces.
//  2. IT WAS DETACHED FROM THE BODY. The body's own projection subtracts
//     pose.lift (the hover); the floor projection does not. At the settled rest
//     pose that leaves the footprint 9 px below the folder's drawn base and
//     17 px below the arrow's and the plaque's - a separate smudge, not a
//     shadow - and at the fully-open pose, where lift goes negative and the
//     object sinks, it leaves it 17 px INSIDE the body, where nothing of it can
//     be seen. The floor constants above were already chosen to sit "just under
//     the body's own drawn base"; the missing lift term is why they do not.
//
// So the objects cast their own footprint, built to the SAME language: the same
// camera, the same floor projection, the same above-left light push (wx grows
// with height), the same softness formulas, and the same height-driven opacity
// falloff. What is different is that the floor is carried by the object's own
// lift, so the shadow is always under the body it belongs to; that the blur is
// one row-major pass over a tight box instead of a horizontal pass plus a
// column-major vertical pass over a padded one; and that its darkness, size and
// softness all read one pose-driven number (see `ground` in paint()).
#ifndef NAV_OBJECT_SHADOW
#define NAV_OBJECT_SHADOW 1
#endif
// Peak alpha of a settled object's own shadow, Q8 (256 = one step of 31).
// The case's own established shadow peaks at 2 steps - host-measured, see
// RESULT.md - and this is deliberately above it, because the owner reported the
// objects' shadow as absent and asked for one that reads. This is the ONE
// number to change if hardware says it is too strong or still too faint;
// NAV_OBJECT_SHADOW_PEAK=512 reproduces the case's own level exactly.
#ifndef NAV_OBJECT_SHADOW_PEAK
#define NAV_OBJECT_SHADOW_PEAK (5 * 256)
#endif
constexpr int ShadowPeak = NAV_OBJECT_SHADOW_PEAK;
// How much `ground` moves the footprint's size (Q12 of the full swing) and how
// hard a landing/anticipation beat moves `ground` itself. Both are restrained
// on purpose: the shadow answers the motion, it does not perform.
constexpr int ShadowGroundSize = 1024, ShadowBeatKick = 2048;
// The most weight the shadow will ever read, so a pose that drives the object
// hard toward the floor cannot turn a soft footprint into a dark bar: 1.5x the
// settled rest reading, which at the shipped peak is alpha 7 of 31 against 5
// at rest.
constexpr int ShadowGroundMax = 6144;
// A soft 1-D falloff, (1 - t^2)^2 sampled 33 times over 0..1. Quartic rather
// than linear because a finite light gives a broad core and a long tail, which
// is the same shape the case's own two triangular blur passes approximate.
// Compile-time constant, 66 bytes, no per-frame table build and no divide in
// the inner loop that uses it.
constexpr int ShadowProfileN = 32;
struct ShadowProfileTable { uint16_t v[ShadowProfileN + 1]; };
constexpr ShadowProfileTable shadowProfileTable() {
    ShadowProfileTable p{};
    for (int i = 0; i <= ShadowProfileN; ++i) {
        const int t = i * 256 / ShadowProfileN;              // normalised distance, Q8
        const int s = 65536 - t * t;                         // 1 - t^2, Q16
        const int q = int((int64_t(s) * s) >> 24);           // (1 - t^2)^2, 0..256
        p.v[i] = uint16_t(q > 256 ? 256 : q);
    }
    return p;
}
constexpr ShadowProfileTable ShadowProfile = shadowProfileTable();

struct Rect {
    int x0 = Width, y0 = Height, x1 = 0, y1 = 0;
    bool empty() const { return x0 >= x1 || y0 >= y1; }
    void add(int x, int y) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x + 1); y1 = std::max(y1, y + 1); }
    void unite(const Rect &o) { if (o.empty()) return; if (empty()) { *this = o; return; } x0 = std::min(x0, o.x0); y0 = std::min(y0, o.y0); x1 = std::max(x1, o.x1); y1 = std::max(y1, o.y1); }
    int pixels() const { return empty() ? 0 : (x1 - x0) * (y1 - y0); }
};
// CAST SHADOWS, receiver-split (2026-09-22). A receiving face carries the
// screen outlines of the shadows that fall on it - each an umbra or a penumbra
// - and fill() cuts each of its rows at them, drawing the shadowed parts in the
// face's own darker tones (solid faces: tones made once per face; textured
// faces: the texel darkened as it is written). Every pixel is still written
// exactly once, nothing reads back what was drawn before, and where shadows
// overlap on one face the darkest tone covering a pixel wins, so they never
// double up. It works the same under the painter sort and under a front-to-back
// renderer, because the cut happens inside whatever span the receiver draws.
struct ShadowEdge { int y0, y1, x0, dx; };                  // screen 1/256 px: x at y0, and its change per 256 of y
struct ShadowPoly { ShadowEdge e[8]; int n = 0, y0 = 0, y1 = 0, x0 = 0, x1 = 0; uint8_t tone = 0; };   // convex; tone 1 = penumbra, 2 = umbra
struct ShadowSet { ShadowPoly poly[8]; int count = 0; uint8_t shade[3] = {32, 27, 22}; };   // shade[1] penumbra, shade[2] umbra: this receiver's own depth of shadow
#ifndef NAV_UMBRA_SHADE
#define NAV_UMBRA_SHADE 21
#endif
#ifndef NAV_PENUMBRA_SHADE
#define NAV_PENUMBRA_SHADE 26
#endif
constexpr int UmbraShade = NAV_UMBRA_SHADE, PenumbraShade = NAV_PENUMBRA_SHADE;
#ifndef NAV_PAPER_UMBRA_SHADE
#define NAV_PAPER_UMBRA_SHADE 32
#endif
#ifndef NAV_PAPER_PENUMBRA_SHADE
#define NAV_PAPER_PENUMBRA_SHADE 32
#endif
constexpr int PaperUmbraShade = NAV_PAPER_UMBRA_SHADE, PaperPenumbraShade = NAV_PAPER_PENUMBRA_SHADE;   // stacked paper throws a lighter shadow
// A sheet in front threw its shadow onto the sheet behind in two flat tones
// with a hard edge. On a card that is nearly all picture that edge cut straight
// through the picture (the owner, 2026-12-17: "how off it looks with the
// shadows there"). This renderer has no soft edge to give it, so the papers
// take no cast shadow: 32/32 is "none", and then nothing is cast or cut at all.
constexpr bool PaperShadows = PaperUmbraShade < 32 || PaperPenumbraShade < 32;
struct Face { Point p[4]; int n; const uint16_t *tex; int depth; uint16_t solid; const ShadowSet *shadow = nullptr; uint16_t tone[3] = {0, 0, 0}; };
constexpr int MaxFaces = 96;
// PAPERS: the painter sort is an AVERAGE of each face's projected depth, and
// that average is the wrong question for a thin sheet standing in a fold. A
// strip of paper showing over the lip has all its vertices near its own far top
// edge, so it averages out FARTHER than the whole back leaf behind it and the
// plain sort paints the leaf straight over it (measured on the exemplar: the
// middle and right sheets vanish at rest - which is exactly what the owner
// reported on 2026-09-20). The folder therefore states its own back-to-front
// order instead of asking an average to work it out: `layer` is added to the
// averaged depth, and `order`, when non-zero, IS the depth. Both are 0 for
// everything that is not the folder, so the arrow and the plaque sort exactly
// as they did.
constexpr int LayerStep = 1 << 20;     // far above any averaged depth (about 16,384 +/- 15%)
struct Batch { Face faces[MaxFaces]; int count = 0; bool overflowed = false; int layer = 0, order = 0; const ShadowSet *shadow = nullptr; ShadowSet sets[4]; };
struct V { int x, y, z; };

// FEATURE: NAV_NATIVE_ICON_GRID. Geometry is allowed to turn and breathe;
// finished 32x32 pixel art is not. Anchor its native screen grid at the
// projected centre, inside the same face (and the same occlusion/shadows).
// Only arrival/departure presence scales the picture; a fully present icon
// always has one source pixel per screen pixel, including the idle sway.
// This changes UVs, never a spring, the face's shape, depth or clip boundary.
GAME_CASE_ARM inline void nativeIconGrid(Face &f, Point centre, int presence) {
    const int size = std::clamp(presence, 1, Max);
    const int half = Icon * 128 * size / Max;
    const int left = ((centre.x - half + 128) >> 8) * 256;
    const int top = ((centre.y - half + 128) >> 8) * 256;
    for (int i = 0; i < f.n; ++i) {
        f.p[i].u = int(int64_t(f.p[i].x - left) * 256 * Max / size);
        f.p[i].v = int(int64_t(f.p[i].y - top) * 256 * Max / size);
    }
}
// A grid can be smaller than its supporting face. Outside the drawing is
// transparent, not the last texel stretched out to the face's edge.
GAME_CASE_ARM inline uint16_t iconPixel(const uint16_t *tex, int u, int v) {
    const unsigned x = unsigned(u >> 16), y = unsigned(v >> 16);
    return x < Icon && y < Icon ? tex[y * Icon + x] : 0;
}

// Projection shared with the case (fractional until the divide).
GAME_CASE_ARM inline Point projectV(V v, const Pose &p, int u, int tv) { return GameCaseInteriorRaster::surfacePoint({v.x, v.y, v.z}, p, u, tv); }

// Add a convex face (3 or 4 vertices, counter-clockwise as seen from its
// outside). Back faces are culled by projected winding like the case does.
GAME_CASE_ARM inline void face(Batch &b, const Pose &pose, const V *v, int n, const uint16_t *tex, uint16_t solid, const int (*uv)[2] = nullptr) {
    Face f{}; f.n = n; f.tex = tex; f.solid = solid; int64_t depth = 0;
    for (int i = 0; i < n; ++i) { f.p[i] = projectV(v[i], pose, uv ? uv[i][0] : 0, uv ? uv[i][1] : 0); depth += f.p[i].depth; }
    const int64_t area = int64_t(f.p[1].x - f.p[0].x) * (f.p[2].y - f.p[0].y) - int64_t(f.p[1].y - f.p[0].y) * (f.p[2].x - f.p[0].x);
    if (area <= 0) return;
    f.depth = b.order ? b.order : int(GameCaseRaster::divide(depth, n)) + b.layer;
    if (b.shadow) { f.shadow = b.shadow; if (!f.tex) { f.tone[1] = GameCaseRaster::light(f.solid, b.shadow->shade[1], 0); f.tone[2] = GameCaseRaster::light(f.solid, b.shadow->shade[2], 0); } }
    if (b.count < MaxFaces) b.faces[b.count++] = f; else b.overflowed = true;
}
// PAPERS: sub-unit vertices. Every vertex above is a whole object unit, which is
// 1.53 screen pixels at the rest size, and the hinge and the sheets are the two
// things that MOVE in object space - so they moved in 1.5 px steps. That is the
// "snapping into a specific spot" at the end of a sheet's arrival: `drop` is a
// whole-unit integer, so an easing sheet steps 3 -> 2 -> 1 -> 0 units and each
// step is a 1.5 px jump on screen, however smooth the spring behind it. These
// vertices are now carried at 1/16 unit. A vertex that is a whole unit takes the
// product's own projection, bit for bit, so the back leaf is unchanged and every
// edge shared with it stays watertight.
constexpr int Sub = 16;
GAME_CASE_ARM inline Point projectS(V v, const Pose &p, int u, int tv) {
    if (!((v.x | v.y | v.z) & (Sub - 1))) return projectV({v.x / Sub, v.y / Sub, v.z / Sub}, p, u, tv);
    const int64_t rx = int64_t(v.x) * p.cosYaw + int64_t(v.z) * p.sinYaw;
    const int64_t rz = -int64_t(v.x) * p.sinYaw + int64_t(v.z) * p.cosYaw;
    const int64_t ry = int64_t(v.y) * p.cosTilt + (-rz * p.sinTilt >> 12);
    const int64_t depth = int64_t(v.y) * p.sinTilt + (rz * p.cosTilt >> 12);
    #if !NAV_SHARED_CAMERA
    int64_t vy = ry - int64_t(p.lift) * 16 * Sub, vz = depth; StageCamera::view(vy,vz,p.camera);
    const int64_t camera = int64_t(p.camera.distance) * 4096 * Sub + vz;
#else
    const int64_t camera = int64_t(GameCaseRaster::CameraDistance) * 4096 * Sub + depth;
#endif
    // ONE long divide per vertex, not three: the reciprocal of the camera term is
    // taken once (2^44 / camera, about 2^18, so the products below stay under 2^60)
    // and x, y and the sort depth are multiplies. A long divide is the dearest
    // single operation in this file on the ARM9 (about 90 instructions against
    // about 10 for a long multiply), and the papers add some forty projected
    // vertices a frame. The error against the three-divide form is under 1/100 px.
    const int64_t inv = GameCaseRaster::divide(int64_t(1) << 44, camera);
    #if !NAV_SHARED_CAMERA
    const int64_t sx = rx * p.scale * p.camera.projectionScale, sy = vy * p.scale * p.camera.projectionScale;
#else
    const int64_t sx = rx * p.scale * GameCaseRaster::ProjectionScale, sy = (ry - int64_t(p.lift) * 16 * Sub) * p.scale * GameCaseRaster::ProjectionScale;
#endif
    // (rounds toward zero, as the divide it replaces does)
    const int px = sx >= 0 ? int((sx * inv) >> 44) : -int((-sx * inv) >> 44), py = sy >= 0 ? int((sy * inv) >> 44) : -int((-sy * inv) >> 44);
    #if !NAV_SHARED_CAMERA
    return {p.camera.axisXQ8 + px, p.camera.eyeRowQ8 + py, u << 16, tv << 16, int(inv >> 4)};
#else
    return {96 * 256 + px, GameCaseRaster::CenterY * 256 + py, u << 16, tv << 16, int(inv >> 4)};
#endif
}
GAME_CASE_ARM inline void faceS(Batch &b, const Pose &pose, const V *v, int n, const uint16_t *tex, uint16_t solid, const int (*uv)[2] = nullptr) {
    Face f{}; f.n = n; f.tex = tex; f.solid = solid; int64_t depth = 0;
    for (int i = 0; i < n; ++i) { f.p[i] = projectS(v[i], pose, uv ? uv[i][0] : 0, uv ? uv[i][1] : 0); depth += f.p[i].depth; }
    const int64_t area = int64_t(f.p[1].x - f.p[0].x) * (f.p[2].y - f.p[0].y) - int64_t(f.p[1].y - f.p[0].y) * (f.p[2].x - f.p[0].x);
    if (area <= 0) return;
    f.depth = b.order ? b.order : int(GameCaseRaster::divide(depth, n)) + b.layer;
    if (b.shadow) { f.shadow = b.shadow; if (!f.tex) { f.tone[1] = GameCaseRaster::light(f.solid, b.shadow->shade[1], 0); f.tone[2] = GameCaseRaster::light(f.solid, b.shadow->shade[2], 0); } }
    if (b.count < MaxFaces) b.faces[b.count++] = f; else b.overflowed = true;
}
// Rotate about an axis parallel to x through (y0,z0), Q12 sin/cos.
GAME_CASE_ARM inline V hingeX(V v, int y0, int z0, int s, int c) { const int dy = v.y - y0, dz = v.z - z0; return {v.x, y0 + (dy * c - dz * s) / 4096, z0 + (dy * s + dz * c) / 4096}; }

// A box with per-side colours: front, back, and sides shaded by orientation.
GAME_CASE_ARM inline void box(Batch &b, const Pose &pose, int x0, int y0, int z0, int x1, int y1, int z1, const Materials &m,
                V (*xf)(V, const int *), const int *xfArg, uint16_t frontColour, uint16_t backColour, bool front = true) {
    V c[8] = {{x0,y0,z0},{x1,y0,z0},{x1,y1,z0},{x0,y1,z0},{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}};
    if (xf) for (auto &v : c) v = xf(v, xfArg);
    constexpr unsigned char q[6][4] = {{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{4,5,1,0},{3,2,6,7}};
    const uint16_t colours[6] = {frontColour, backColour, m.sideDark, m.side, m.top, m.bottom}; // front, back, left (shaded), right (lit), top (brightest), bottom
    for (int f = front ? 0 : 1; f < 6; ++f) { V v[4]; for (int i = 0; i < 4; ++i) v[i] = c[q[f][i]]; face(b, pose, v, 4, nullptr, colours[f]); }
}
// Extrude a convex outline (counter-clockwise in x/y, z toward the viewer is
// negative) between zNear and zFar with sides on the flagged outer edges.
// A single side (wall) face between two outline points, `a` toward `b`
// (matching the outline's own winding), through [zNear,zFar]. Shared by
// prism()'s per-edge loop and by a caller that needs a wall over only part of
// an edge (see arrowBody's head, whose right edge is a boundary above and
// below the shaft but a seam - no wall - where the shaft attaches).
GAME_CASE_ARM inline void wallFace(Batch &b, const Pose &pose, V a, V c, int zNear, int zFar, uint16_t sideLit, uint16_t sideDark) {
    V s[4] = {{c.x, c.y, zNear}, {a.x, a.y, zNear}, {a.x, a.y, zFar}, {c.x, c.y, zFar}};
    // Edges whose outward normal points up-left catch the light.
    const int nx = c.y - a.y, ny = -(c.x - a.x);
    face(b, pose, s, 4, nullptr, (nx - ny) < 0 ? sideLit : sideDark);
}
GAME_CASE_ARM inline void prism(Batch &b, const Pose &pose, const V *outline, int n, unsigned outerEdges, int zNear, int zFar,
                  uint16_t front, uint16_t back, uint16_t sideLit, uint16_t sideDark) {
    V fr[4] = {}, bk[4] = {};
    for (int i = 0; i < n; ++i) { fr[i] = {outline[i].x, outline[i].y, zNear}; bk[n - 1 - i] = {outline[i].x, outline[i].y, zFar}; }
    face(b, pose, fr, n, nullptr, front); face(b, pose, bk, n, nullptr, back);
    for (int i = 0; i < n; ++i) {
        if (!(outerEdges & (1u << i))) continue;
        wallFace(b, pose, outline[i], outline[(i + 1) % n], zNear, zFar, sideLit, sideDark);
    }
}

// Convex polygon span rasterizer: pixel-centre sampling with the same span
// rules as GameCaseRaster::triangle (identical solid coverage), pre-lit
// texels copied straight in, 0 texels transparent. No depth buffer.
// Textured pixels drawn in shadow (each darkened as it is written): the cost
// the receiver-split pays per pixel. navObjectScene reads and clears it per
// paint for the log; if Pink shows more than about 1,000 a paint,
// pre-darkened copies of the art become cheaper (2 KB an icon).
inline uint32_t texShadePixels = 0;
// A solid run of n pixels: the colour two pixels to a word and the coverage
// with memset, instead of two single stores a pixel - the same bytes, a
// quarter of the stores (each one a trip through the write buffer to main RAM).
typedef uint32_t __attribute__((may_alias)) PixelPair;
GAME_CASE_ARM inline void solidRun(uint16_t *px, uint8_t *al, int n, uint16_t c) {
    if (n < 8) { for (int x = 0; x < n; ++x) { px[x] = c; al[x] = 31; } return; }   // short: the plain loop is cheaper
#if OBJECT_UNDER
    StageRuns::bytes(al, 31, n);
    if (uintptr_t(px) & 2) { *px++ = c; --n; }
    StageRuns::set(reinterpret_cast<StageRuns::Word *>(px), c | uint32_t(c) << 16, n >> 1);
    if (n & 1) px[n - 1] = c;
    return;
#endif
    int m = n;   // coverage: bytes up to a word boundary, then four at a time
    while (m && (uintptr_t(al) & 3)) { *al++ = 31; --m; }
    PixelPair *aw = reinterpret_cast<PixelPair *>(al);
    for (; m >= 4; m -= 4) *aw++ = 0x1F1F1F1Fu;
    al = reinterpret_cast<uint8_t *>(aw);
    while (m--) *al++ = 31;
    if (uintptr_t(px) & 2) { *px++ = c; --n; }   // colour: two pixels a word
    PixelPair *w = reinterpret_cast<PixelPair *>(px); const uint32_t cc = c | uint32_t(c) << 16;
    for (; n >= 2; n -= 2) *w++ = cc;
    if (n) *reinterpret_cast<uint16_t *>(w) = c;
}
GAME_CASE_ARM inline void fill(const Face &f, uint16_t *pixels, uint8_t *alpha, Rect &dirty) {
    if (f.tex && f.n == 4) {
        // Textured quads split on the same diagonal the case rasterizer uses,
        // so the texel mapping is identical (per-triangle affine).
        Face a = f, b = f; a.n = b.n = 3; b.p[1] = f.p[2]; b.p[2] = f.p[3];
        fill(a, pixels, alpha, dirty); fill(b, pixels, alpha, dirty); return;
    }
    int minY = f.p[0].y, maxY = f.p[0].y;
    for (int i = 1; i < f.n; ++i) { minY = std::min(minY, f.p[i].y); maxY = std::max(maxY, f.p[i].y); }
    const int top = std::max(0, (minY + 127) >> 8), bottom = std::min(Height, (maxY + 127) >> 8);
    struct Edge { Point p, q; int64_t dx; int du, dv; } e[4];   // dx: 1/65536 px a row, as the edge pass has it
    for (int i = 0; i < f.n; ++i) {
        Point p = f.p[i], q = f.p[i + 1 < f.n ? i + 1 : 0]; if (p.y > q.y) std::swap(p, q);
        const int dy = q.y - p.y;
        const GameCaseRaster::Divisor byDy(dy ? dy : 1);   // exact, as / (gameCaseRaster.h)
        e[i] = {p, q, dy ? GameCaseRaster::edgeSlope(p, q) : 0, dy && f.tex ? int(byDy(int64_t(q.u - p.u) * 256)) : 0, dy && f.tex ? int(byDy(int64_t(q.v - p.v) * 256)) : 0};
    }
    // A receiver keeps only the shadow outlines that can touch it.
    const ShadowPoly *live[8]; int nLive = 0;
    if (f.shadow) {
        int fx0 = f.p[0].x, fx1 = f.p[0].x; for (int i = 1; i < f.n; ++i) { fx0 = std::min(fx0, f.p[i].x); fx1 = std::max(fx1, f.p[i].x); }
        for (int i = 0; i < f.shadow->count; ++i) { const ShadowPoly &sp = f.shadow->poly[i];
            if (sp.y1 > minY && sp.y0 < maxY && sp.x1 > fx0 && sp.x0 < fx1) live[nLive++] = &sp; }
    }
    for (int y = top; y < bottom; ++y) {
        const int py = y * 256 + 128; Point l{INT32_MAX, 0, 0, 0}, r{INT32_MIN, 0, 0, 0}; int hits = 0, lAt = INT32_MAX, rAt = INT32_MIN;
        for (int i = 0; i < f.n; ++i) {
            const Edge &ed = e[i]; if (py < ed.p.y || py >= ed.q.y) continue;
            const int dy = py - ed.p.y; const int place = GameCaseRaster::edgeAt(ed.p, ed.dx, y); Point at{place >> 8, 0, f.tex ? ed.p.u + int(int64_t(ed.du) * dy >> 8) : 0, f.tex ? ed.p.v + int(int64_t(ed.dv) * dy >> 8) : 0};
            if (place < lAt) { l = at; lAt = place; }
            if (place > rAt) { r = at; rAt = place; }
            ++hits;
        }
        if (hits < 2 || r.x == l.x) continue;
        const int x0 = std::max(0, GameCaseRaster::edgePixel(lAt)), x1 = std::min(Width, GameCaseRaster::edgePixel(rAt));
        if (x0 >= x1) continue;
        uint16_t *px = pixels + y * Width; uint8_t *al = alpha + y * Width;
        dirty.add(x0, y); dirty.add(x1 - 1, y);
        if (!nLive) {
            if (!f.tex) { solidRun(px + x0, al + x0, x1 - x0, f.solid); continue; }
            const int su = (r.u - l.u) * 256, sv = (r.v - l.v) * 256;
            const GameCaseRaster::Divisor byWidth(r.x - l.x);
            const int du = int(byWidth(su)), dv = int(byWidth(sv));
            int u = l.u + int(int64_t(du) * (x0 * 256 + 128 - l.x) >> 8), v = l.v + int(int64_t(dv) * (x0 * 256 + 128 - l.x) >> 8);
            for (int x = x0; x < x1; ++x, u += du, v += dv) {
                const uint16_t c = iconPixel(f.tex, u, v);
                if (c) { px[x] = c; al[x] = 31; }
            }
            continue;
        }
        // A shadow receiver: the row's intervals under each outline, then each
        // stretch between breakpoints in the darkest tone that covers it.
        int du = 0, dv = 0;
        if (f.tex) { const int su = (r.u - l.u) * 256, sv = (r.v - l.v) * 256; const GameCaseRaster::Divisor byWidth(r.x - l.x); du = int(byWidth(su)); dv = int(byWidth(sv)); }
        // Everything the stretches need, copied into locals so the pixel loops
        // keep them in registers (a by-reference capture reloads them per pixel).
        const uint16_t *const tex = f.tex; const uint16_t solid0 = f.solid, solid1 = f.tone[1], solid2 = f.tone[2];
        const int lu = l.u, lv = l.v, lx0 = l.x, shade1 = f.shadow ? f.shadow->shade[1] : 32, shade2 = f.shadow ? f.shadow->shade[2] : 32;
        auto run = [=](int s0, int s1, int tone) {
            if (!tex) { solidRun(px + s0, al + s0, s1 - s0, tone == 2 ? solid2 : tone ? solid1 : solid0); return; }
            int u = lu + int(int64_t(du) * (s0 * 256 + 128 - lx0) >> 8), v = lv + int(int64_t(dv) * (s0 * 256 + 128 - lx0) >> 8);
            if (!tone) {
                for (int x = s0; x < s1; ++x, u += du, v += dv) {
                    const uint16_t c = iconPixel(tex, u, v);
                    if (c) { px[x] = c; al[x] = 31; }
                }
                return;
            }
            const int shade = tone == 2 ? shade2 : shade1;
            texShadePixels += uint32_t(s1 - s0);
            for (int x = s0; x < s1; ++x, u += du, v += dv) {
                const uint16_t c = iconPixel(tex, u, v);
                if (c) { px[x] = GameCaseRaster::light(c, shade, 0); al[x] = 31; }
            }
        };
        int ex[16], ed[16], k = 0;                                   // events: x, and +/- tone
        for (int i = 0; i < nLive; ++i) {
            const ShadowPoly &sp = *live[i];
            if (py < sp.y0 || py >= sp.y1) continue;
            int lx = INT32_MAX, rx = INT32_MIN;
            for (int j = 0; j < sp.n; ++j) {
                const ShadowEdge &se = sp.e[j]; if (py < se.y0 || py >= se.y1) continue;
                const int x = se.x0 + int(int64_t(se.dx) * (py - se.y0) >> 8);
                lx = std::min(lx, x); rx = std::max(rx, x);
            }
            if (lx >= rx) continue;
            const int a0 = std::max(x0, (lx + 127) >> 8), a1 = std::min(x1, (rx + 127) >> 8);
            if (a0 >= a1) continue;
            ex[k] = a0; ed[k++] = sp.tone; ex[k] = a1; ed[k++] = -sp.tone;
        }
        if (!k) { run(x0, x1, 0); continue; }
        for (int i = 1; i < k; ++i) { const int x = ex[i], d = ed[i]; int j = i; while (j && ex[j - 1] > x) { ex[j] = ex[j - 1]; ed[j] = ed[j - 1]; --j; } ex[j] = x; ed[j] = d; }
        int c1 = 0, c2 = 0, cur = x0;
        for (int i = 0; i < k; ++i) {
            if (ex[i] > cur) { run(cur, ex[i], c2 ? 2 : c1 ? 1 : 0); cur = ex[i]; }
            if (ed[i] == 1) ++c1; else if (ed[i] == -1) --c1; else if (ed[i] == 2) ++c2; else --c2;
        }
        if (cur < x1) run(cur, x1, c2 ? 2 : c1 ? 1 : 0);
    }
}
// Add one shadow outline (screen points, either winding, convex) to a set.
GAME_CASE_ARM inline void addShadow(ShadowSet &s, const Point *p, int n, uint8_t tone) {
    if (s.count >= 8 || n < 3) return;
    ShadowPoly &sp = s.poly[s.count]; sp.n = 0; sp.tone = tone; sp.y0 = sp.x0 = INT32_MAX; sp.y1 = sp.x1 = INT32_MIN;
    for (int i = 0; i < n; ++i) { sp.x0 = std::min(sp.x0, p[i].x); sp.x1 = std::max(sp.x1, p[i].x); }
    for (int i = 0; i < n && sp.n < 8; ++i) {
        Point a = p[i], c = p[i + 1 < n ? i + 1 : 0]; if (a.y > c.y) std::swap(a, c);
        sp.y0 = std::min(sp.y0, a.y); sp.y1 = std::max(sp.y1, c.y);
        if (c.y == a.y) continue;
        sp.e[sp.n++] = {a.y, c.y, a.x, int(GameCaseRaster::divide(int64_t(c.x - a.x) * 256, c.y - a.y))};
    }
    if (sp.n >= 2 && sp.y1 > sp.y0) ++s.count;
}
GAME_CASE_ARM inline void drawBatch(Batch &b, uint16_t *pixels, uint8_t *alpha, Rect &dirty, bool smooth) {   // smooth: with its edges walked after it (stageEdges.h), for a body of few faces
    uint8_t order[MaxFaces]; for (int i = 0; i < b.count; ++i) order[i] = uint8_t(i);   // their numbers sorted, not the faces (108 bytes each): far first
    std::sort(order, order + b.count, [&b](uint8_t x, uint8_t y) { return b.faces[x].depth < b.faces[y].depth; });
    constexpr int Few = 16; if (!smooth || b.count > Few) { for (int i = 0; i < b.count; ++i) fill(b.faces[order[i]], pixels, alpha, dirty); return; }
    // Far first, and each face's edges right after it, over what stands behind it (stageEdges.h); an edge two faces
    // share is the later one's. Drawn pictures (tex) keep their own grid.
    using namespace StageEdges;
    constexpr uint16_t Alone = 0xFFFF, Later = 0xFFFE;
    uint16_t met[Few * 4];   // the earlier face's edge there, or none, or: a later face has it too
    const int bits = Meeting::bits(b.count), size = 1 << bits; auto &table = Meeting::table(); memset(table.slot, 0xFF, size_t(size) * sizeof(table.slot[0])); memset(met, 0xFF, sizeof met);
    auto at = [&](int i) -> const Face & { return b.faces[order[i]]; };
    for (int i = 0; i < b.count; ++i) for (int e = 0; e < at(i).n; ++e) {
        const Face &f = at(i); if (f.tex) break;
        const Point &p = f.p[e], &q = f.p[e + 1 < f.n ? e + 1 : 0];
        if (p.x == q.x && p.y == q.y) continue;
        for (unsigned h = Meeting::hash(p, q, bits);; h = (h + 1) & unsigned(size - 1)) {
            const int id = table.slot[h];
            if (id == 0xFFFF) { table.slot[h] = uint16_t(i * 4 + e); break; }
            const Face &g = at(id >> 2); const Point &c = g.p[id & 3], &d = g.p[(id & 3) + 1 < g.n ? (id & 3) + 1 : 0];
            if (met[id] == Alone && c.x == q.x && c.y == q.y && d.x == p.x && d.y == p.y) { met[id] = Later; met[i * 4 + e] = uint16_t(id); break; }
        }
    }
    for (int i = 0; i < b.count; ++i) {
        const Face &f = at(i); fill(f, pixels, alpha, dirty);
        if (f.tex) continue;
        Walk walk(pixels, alpha, nullptr);
        for (int pass = 0; pass < 2; ++pass) for (int e = 0; e < f.n; ++e) {
            const int other = met[i * 4 + e];
            if (other == Later || (other == Alone) != (pass == 0)) continue;
            const int next = pass ? at(other >> 2).solid : Outline;
            if (next != f.solid) walk.add(f.p[e], f.p[e + 1 < f.n ? e + 1 : 0], f.solid, next, nullptr);
        }
    }
    if (!dirty.empty()) { dirty.x0 = std::max(0, dirty.x0 - 1); dirty.y0 = std::max(0, dirty.y0 - 1); dirty.x1 = std::min(Width, dirty.x1 + 1); dirty.y1 = std::min(Height, dirty.y1 + 1); }
}

// The object's own soft contact shadow (see "the object's shadow" above for why
// it is not GameCaseRaster::shadow). Returns the exact rectangle it wrote a
// non-zero alpha into, so the caller does not have to scan for it.
//
// `ground` is how firmly the object is on the ground this frame, 4096 at the
// settled rest pose. Darkness, size and softness all read it, so they can never
// disagree with each other or pop relative to each other; it is built from
// springs in paint(), so it is continuous by construction and no state change
// can step it.
//
// Cost, by construction: one pass, row-major, over the footprint's own tight
// box. Per row, one test that can skip the whole row. Per pixel, two 1-D table
// lookups, three multiplies and two stores - no divide, no second pass, no
// column-major traversal, no prefix array and no scratch image. The horizontal
// walk starts at the row's own centre and stops at the first pixel that rounds
// to zero on each side, so nothing outside the visible footprint is touched and
// the reported rectangle is exact rather than an over-estimate.
GAME_CASE_ARM inline Rect objectShadow(const Pose &p, uint16_t *pixels, uint8_t *alpha,
                                       const int (*corners)[3], int cornerCount, int floorY, int ground) {
    Rect drawn;
    if (p.scale <= 0 || cornerCount <= 0) return drawn;
    // Cast every corner onto the object's own floor, exactly the way the case
    // casts its own - same camera, same light push, same arithmetic - except
    // that the floor plane is carried by the object's own lift, so the
    // footprint stays under the body instead of being left behind by the hover.
    // `above` is a rigid-body property (the lift cancels out of it), so the
    // light push depends on the object's own shape and not on how high the
    // whole assembly is being held.
    const int floor = floorY * 256 - p.lift;
    int x0 = INT32_MAX, x1 = INT32_MIN, y0 = INT32_MAX, y1 = INT32_MIN;
    int yAtMinX = 0, yAtMaxX = 0;
    int64_t heightSum = 0;
    for (int i = 0; i < cornerCount; ++i) {
        const int x = corners[i][0], y = corners[i][1], z = corners[i][2];
        const int rx = (x * p.cosYaw + z * p.sinYaw) >> 12;
        const int rz = (-x * p.sinYaw + z * p.cosYaw) >> 12;
        const int ry = (y * p.cosTilt - rz * p.sinTilt) >> 12;
        const int depth = (y * p.sinTilt + rz * p.cosTilt) >> 12;
        const int above = std::max(0, floorY * 256 - ry * 256);
        heightSum += above;
        const int wx = rx * 256 + above / 128, wz = depth * 256 + above / 4;
        const int persp = GameCaseRaster::CameraDistance * 256 + wz;
        if (persp <= 0) continue;
        const int sx = 96 * 256 + int(int64_t(wx) * p.scale * GameCaseRaster::ProjectionScale / persp);
        const int sy = GameCaseRaster::CenterY * 256 + int(int64_t(floor) * p.scale * GameCaseRaster::ProjectionScale / persp);
        if (sx < x0) { x0 = sx; yAtMinX = sy; }
        if (sx > x1) { x1 = sx; yAtMaxX = sy; }
        y0 = std::min(y0, sy); y1 = std::max(y1, sy);
    }
    if (x0 > x1) return drawn;
    // The footprint's own lean: how far its long axis rises or falls across its
    // width. Read along x, not down y - the footprint is a wide, very shallow
    // parallelogram (97 x 2.3 px at rest), so the slope that means anything is
    // dy/dx. This is what makes the shadow skew with tilt and yaw instead of
    // sitting as an axis-aligned smudge under a turned object.
    const int span = x1 - x0;
    // Clamped to an eighth. The real lean at every pose this scene reaches is
    // about 0.024 (2.3 px of fall across 97 px of width at rest); the clamp is
    // there so a degenerate footprint - one corner set collapsing to almost no
    // width - cannot produce an axis so steep that the row loop below has to
    // walk a box many times taller than the shadow.
    const int lean = std::clamp(span > 256 ? int(int64_t(yAtMaxX - yAtMinX) * 4096 / span) : 0, -512, 512);
    const int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    const int projectedHeight = int(heightSum / cornerCount * p.scale / 4096);
    // The case's own softness formulas, verbatim, so the objects' shadow blurs
    // like the box's does rather than to a look picked here.
    const int softX = std::clamp(2 * 256 + span / 32 + projectedHeight / 16, 3 * 256, 12 * 256);
    const int softY = std::clamp(2 * 256 + projectedHeight / 24, 3 * 256, 7 * 256);
    const int weight = std::clamp(ground, 0, ShadowGroundMax);
    const int sizeGain = std::clamp(4096 + (weight - 4096) * ShadowGroundSize / 4096, 2048, 8192);
    const int hw = int((int64_t(span / 2 + softX) * sizeGain) >> 12);
    const int hh = int((int64_t((y1 - y0) / 2 + softY) * sizeGain) >> 12);
    const int opacity = int(int64_t(ShadowPeak) * weight / 4096);
    if (hw <= 0 || hh <= 0 || opacity <= 0) return drawn;
    // Profile steps per Q8 screen pixel. One divide each, once per frame.
    const int stepU = (ShadowProfileN << 20) / hw, stepV = (ShadowProfileN << 20) / hh;
    const int leanSpan = std::abs(int(int64_t(lean) * hw >> 12));
    const int py0 = std::max(0, (cy - hh - leanSpan) >> 8), py1 = std::min(Height, ((cy + hh + leanSpan) >> 8) + 1);
    const int px0 = std::max(0, (cx - hw) >> 8), px1 = std::min(Width, ((cx + hw) >> 8) + 1);
    const int cxPix = std::clamp(cx >> 8, px0, px1 - 1);
    const uint16_t shadowColour = GameCaseRaster::rgb(0, 0, 0);
    for (int y = py0; y < py1; ++y) {
        // The nearest this row ever gets to the footprint's own axis, given how
        // far the lean moves that axis across the row. Cheaper than finding the
        // row's exact support, and it skips whole rows rather than scanning
        // them: at the rest pose it removes about a third of the box.
        const int dyRow = std::abs((y * 256 + 128) - cy);
        if (dyRow - leanSpan >= hh) continue;
        uint16_t *px = pixels + y * Width; uint8_t *al = alpha + y * Width;
        int rowMin = px1, rowMax = px0 - 1;
        // Walk out from the row's own centre in both directions and stop at the
        // first pixel that rounds to nothing: the profile is unimodal, so there
        // is nothing beyond it, and the rectangle this builds is therefore the
        // exact set of pixels written rather than a bound on it.
        for (int dir = 0; dir < 2; ++dir) {
            const int step = dir ? 1 : -1;
            for (int x = dir ? cxPix + 1 : cxPix; x >= px0 && x < px1; x += step) {
                // Both distances are bounded against the half-extent BEFORE
                // they are scaled, so each product is strictly under
                // ShadowProfileN<<20 and every multiply in this loop stays in
                // 32 bits. That is not a detail on the target: a 64-bit
                // multiply is the expensive instruction in this whole file
                // (see the parallel raster lane's own measurements), and there
                // is no reason for one here.
                const int au = std::abs((x * 256 + 128) - cx);
                if (au >= hw) break;                  // past the footprint's own width: nothing further out
                const int u = (x * 256 + 128) - cx;
                const int av = std::abs((y * 256 + 128) - cy - (lean * u >> 12));
                // |v| is V-shaped in x when the footprint leans, so a pixel
                // outside the band can still be followed by one inside it:
                // skip, never break.
                if (av >= hh) continue;
                const int iu = int(au * stepU >> 20), iv = int(av * stepV >> 20);
                const int cov = ShadowProfile.v[iu] * ShadowProfile.v[iv] >> 8;   // 0..256
                const int a = (cov * opacity + 32768) >> 16;
                if (a <= 0) continue;
                px[x] = shadowColour; al[x] = uint8_t(a > 31 ? 31 : a);
                if (x < rowMin) rowMin = x;
                if (x > rowMax) rowMax = x;
            }
        }
        if (rowMax >= rowMin) { drawn.add(rowMin, y); drawn.add(rowMax, y); }
    }
    return drawn;
}

#if NAV_BACK_ARROW_PRERENDER
// ------------------------------------------------- the Back arrow's own blit
//
// One stored picture into the scene buffer, at the strip's own anchor. Nothing
// is scaled, rotated or moved by a whole-pixel offset here: every position,
// including the very slow ends of the sway and of the way home, is baked into
// its own frame at sub-pixel precision. A blit offset is what made the previous
// attempt step a pixel at a time.
//
// Cost, by construction: per run one byte read and a branch; per written pixel
// one 16-bit store and one 8-bit store; per row two byte reads. There is no
// divide and no multiply in the loop, and no scan of anything. Tone 0 is a hole
// - the arrow's own counter is one - and is skipped, which is the hard 1-bit
// alpha every object in this family has (STYLE-FAMILY.md section 1).
//
// The generator has already checked that every cell sits inside the arena and
// that every row fits its byte fields, so this writes no bounds test per pixel.
GAME_CASE_ARM inline Rect blitBackArrow(int strip, int frame, uint16_t *pixels, uint8_t *alpha) {
    using namespace NavBackArrowFrames;
    Rect drawn;
    const Strip &s = Strips[strip];
    const Frame &f = Frames[s.first + frame];
    if (f.x1 <= f.x0) return drawn;   // the tail of leave/gone: the body is under a pixel and renders as nothing
#if defined(HOME_GUEST) && HOME_GUEST_ASSETS_ON_STORAGE
    const uint8_t *blob = navBackArrowBytes();   // L4: read from storage, not the image
    if (!blob) return drawn;
    const uint8_t *p = blob + f.rle;
#else
    const uint8_t *p = Bytes + f.rle;
#endif
    int y = s.cellY + *p++;
    for (int rows = *p++; rows--; ++y) {
        int x = s.cellX + *p++;
        int runs = *p++;
        uint16_t *px = pixels + y * Width;
        uint8_t *al = alpha + y * Width;
        while (runs--) {
            const unsigned b = *p++;
            int n = int(b >> 3) + 1;
            if (b & 7) { const uint16_t c = Palette[b & 7]; do { px[x] = c; al[x] = 31; ++x; } while (--n); }
            else x += n;
        }
    }
    drawn.add(s.cellX + f.x0, s.cellY + f.y0);
    drawn.add(s.cellX + f.x1 - 1, s.cellY + f.y1 - 1);
    return drawn;
}
#endif

// ---- object bodies (object units; y down; z toward the viewer negative)
//
// THE FOLDER IS ONE CONTINUOUS FOLDED SHEET.
//
// What it replaced, and why: the folder used to be three unrelated axis-
// aligned boxes - a tab box (y -30..-22, z 2..6), a back box (y -22..22,
// z 2..6) and a front box (y -20..22, z -8..-4) hinged about (y=22, z=-6).
// Two measured consequences, both of them exactly what the owner reported:
//  * The tab box's own BOTTOM face and the back box's own TOP face are two
//    real, coincident, full-width faces in the y=-22 plane. One of them
//    survives the winding cull at every pose, and it is painted in m.bottom
//    (the darkest lane, base*10/32) or m.top (the brightest) - a hard,
//    high-contrast horizontal band right where the 2D folder art has no
//    line at all. That was the divider between "the top flap and the back
//    slab", and it was not shading: it was two interior faces of two
//    separate solids.
//  * The hinge axis (z=-6) lay inside the FRONT box and 8 units in front of
//    the back box's nearest surface, and the two boxes shared no vertex at
//    all. At the bottom centreline the back box's near face projected to
//    (94.5, 100.8) and the front box's far face to (99.1, 99.1) - about
//    five pixels of open air, at every flap angle. That was the bottom gap:
//    two parallel slabs that never touched, let alone folded.
//
// What this is instead: ONE sheet of card, FoldThick units thick. Its inner
// surface runs from the top of the tab, down the back leaf, THROUGH the
// crease, and back up the front leaf. The crease is a single line of
// vertices at (y=CreaseY, z=InnerZ) that both leaves literally contain, and
// the hinge rotates about exactly that line - hingeX leaves its own axis
// fixed, so the two leaves cannot separate by so much as one unit at any
// angle. The tab is not a box on top of the back: it is the same plane,
// emitted as two coplanar same-coloured quads that tile exactly under this
// rasterizer's own fill rule, so no edge, no shading step and no outline can
// appear between tab and back. Thickness is carried by an outer surface
// offset by FoldThick and closed at the bottom by the fold's own rounded
// spine (two facets) plus a sector cap at each x end - the end caps the
// earlier crease attempt omitted, and the reason this solid is watertight
// rather than a bridge between two slabs.
constexpr int FoldThick = 4;                      // card stock, object units
constexpr int CreaseY = 22;                       // the fold line: hinge axis y
constexpr int InnerZ = 2;                         // the compartment-side surface; the crease lies ON it
constexpr int OuterZ = InnerZ + FoldThick;        // back leaf's outer (rear) surface
constexpr int FrontOuterZ = InnerZ - FoldThick;   // front leaf's outer surface, unfolded
constexpr int HalfW = 32, BackTopY = -22;
// Tab and shoulder, proportioned off the theme's own 2D folder icon rather
// than guessed (oracle/measure-icon.py prints the measurement). In the
// the pastel theme icon the folder glyph is 33 x 27 px: the tab's flat top runs
// x 17..28 at y 19, the back leaf's top edge runs y 21..22 from x 29, and the
// outline steps between them over x 28..29 - a run of about 2 px against a
// rise of 3 px. As fractions that is a tab 0.39 of the glyph width, a rise
// 0.111 of its height and a shoulder run 0.061 of its width. Against this
// object's own 64-wide, 52-tall back leaf that is a 6-unit rise and a 4-unit
// run, and a tab whose flat top ends at 0.375 of the width - within one icon
// pixel of the asset. The shoulder is ONE straight chamfer, not a multi-facet
// curve: at this object's scale the run is about 5 screen pixels against an
// 8-pixel rise, so the rasterizer quantises either into the same staircase
// (measured: the two differ by at most 1 px anywhere on the silhouette), and
// the icon's own shoulder is itself a 2-pixel staircase.
#ifndef NAV_FOLDER_TAB_RISE
#define NAV_FOLDER_TAB_RISE 6
#endif
#ifndef NAV_FOLDER_SHOULDER_RUN
#define NAV_FOLDER_SHOULDER_RUN 4
#endif
constexpr int TabRise = NAV_FOLDER_TAB_RISE;             // how far the tab stands above the back leaf's top
constexpr int TabTopY = BackTopY - TabRise;              // -28
constexpr int TabFlatRightX = -8;                        // where the tab's flat top ends
constexpr int ShoulderRun = NAV_FOLDER_SHOULDER_RUN;     // horizontal run of the sloped shoulder
constexpr int TabRightX = TabFlatRightX + ShoulderRun;   // where the shoulder lands on the back leaf's top
// The front leaf is deliberately SHORTER than the back leaf, so a thin strip
// of the back leaf's top edge shows above it across the full width, the way
// the 2D icon does (icon: the back leaf's top outline at y 21-22, one row of
// its own face at y 23, then the front leaf's top outline at y 24-25). It has
// to be shorter by more than the icon's own margin, because this leaf is
// tipped forward at the rest fold and therefore projects nearer, larger and
// HIGHER than a flat panel of the same height would - host-swept, see
// oracle/backstrip-sweep.cpp.
#ifndef NAV_FOLDER_FRONT_TOP_Y
#define NAV_FOLDER_FRONT_TOP_Y -16
#endif
constexpr int FrontTopY = NAV_FOLDER_FRONT_TOP_Y;
// The icon's supporting face is still 32 object units across. This preserves
// the original centring, clipping, depth and geometric placement. These UVs
// describe the old projected mapping (also exercised by the negative controls);
// nativeIconGrid replaces them with the finished art's screen-pixel grid.
constexpr int IconArtHalf = Icon / 2;
constexpr int FaceArtMinAspect = 1843;   // of 4096: the leaf's picture is drawn while it stands at least 0.45 as high as it is wide
constexpr int WholeIconUV[4][2] = {{0, 0}, {Icon, 0}, {Icon, Icon}, {0, Icon}};
// WHERE THE FOLDER'S ART SITS: the centre of the front leaf's outer face, in the
// leaf's own units - across, between its two sides (-HalfW..HalfW); down,
// between its lip (FrontTopY) and the crease (CreaseY). Every folder's art -
// its animated icon, a still icon, a category picture - is this one quad.
// Owner, 2026-09-22, of art that sat two units high: "top aligned ... it kind
// of looks weird ... can we make all of them center aligned, vertically and
// horizontally?"
constexpr int FaceArtCentreX = 0;                                  // (-HalfW + HalfW) / 2
constexpr int FaceArtCentreYSub = (FrontTopY + CreaseY) * Sub / 2; // in 1/Sub units: exact for any lip height
// Lift for an OPTICAL centre, in 1/Sub units (16 is one texel), should the
// geometric centre ever read low. It does not: at rest it lands on the leaf's
// own screen midpoint to within 0.1 px, leaving 5 px of leaf above the art and
// 4-5 below. Lifted 1 px that became 4 and 5-6, lifted 2 px 3 and 6 - back
// toward the 2 and 7 he called top aligned (host-measured, side by side in
// ds/agent-coordination-20260916/folder-face/stills/optical-centre-*).
#ifndef NAV_FOLDER_FACE_LIFT
#define NAV_FOLDER_FACE_LIFT 0
#endif
// The fold angle never returns to zero: a folder at rest stands slightly
// open, so the settled pose reads as a folded sheet rather than a closed
// slab. flap 0..Max maps onto RestFold..FullFold; every spring, target and
// threshold in State is untouched by this.
// ~17.6 degrees. Chosen by rendering 13/17.6/21 degrees against the theme art
// and reading the result: at 13 the two leaves barely separate and the settled
// pose still reads flat, at 21 the seated category art is visibly foreshortened
// and the folder starts to look permanently half-open. At 17.6 the back leaf is
// visible over the front leaf's lip and the leaves measurably converge to zero
// separation at the crease, while the art stays square enough to read.
#ifndef NAV_FOLDER_REST_FOLD
#define NAV_FOLDER_REST_FOLD 1600
#endif
constexpr int RestFold = NAV_FOLDER_REST_FOLD;    // the settled V
constexpr int FullFold = 6600;                    // ~73 degrees open, as before
inline int foldAngle(int flap) { return RestFold + int(int64_t(flap) * (FullFold - RestFold) / Max); }
GAME_CASE_ARM inline V folderFlap(V v, const int *a) { return hingeX(v, CreaseY, InnerZ, a[0], a[1]); }
// The contents' own local bounds. The sheets never move in y; what changes
// as flap opens is how much of them the front leaf's own hinged geometry
// still covers - computed for real below, not assumed from a flap threshold.
constexpr int CardY0 = -18, CardY1 = 18, CardHeight = CardY1 - CardY0;
// Where the paper sheets sit inside the fold: just in front of the back
// leaf's inner surface, each one a little nearer than the last. They must
// stay behind InnerZ or they would be inside the back leaf's own material.
constexpr int ContentZ = 0;                       // representative content plane, for the occlusion probe
GAME_CASE_ARM inline void quad(Batch &b, const Pose &pose, V a0, V a1, V a2, V a3, uint16_t colour) {
    const V v[4] = {a0, a1, a2, a3}; face(b, pose, v, 4, nullptr, colour);
}
// Real occlusion, not a threshold or an always-on-top layer: is the front
// panel material that used to cover local row `y` still in the way, given
// the CURRENT hinge angle? The panel hinges at (y0=22, z0=-6); a point that
// started at (x=0, y, z=-6) - the panel's own mid-depth, tracked at the
// card's x=0 centreline - moves under the exact same hingeX() transform
// folderFlap() applies to the visible panel geometry. If that point's OWN
// projected screen Y has moved below (numerically past) the fixed card
// row's screen Y, the panel has swung clear of that row from this camera's
// point of view; otherwise it is still in front of it. Host-measured (see
// oracle/folder-occlusion-regression.cpp): with this hinge and camera, nothing
// clears before roughly 40% open, and every row clears by roughly 60% -
// consistent with "near closed shows nothing, then a real, fast reveal
// tracking the actual swing," not a slow uniform wipe over the whole motion.
//
// This is deliberately an APPROXIMATION, not full geometric occlusion: one
// representative point at the card's own x=0 centreline stands in for the
// panel's whole width. A real per-pixel visibility test (or even a per-
// column one) would cost far more than this span rasterizer's own budget
// allows for a background flourish, and the single-point read is what the
// scan below is built to tolerate (see its own comment on why it is a
// first-gap scan, not a bisection). It should not be read as, or extended
// to stand in for, a claim of exact per-pixel correctness elsewhere in this
// body - the rear-panel opacity fix nearby is a real, unconditional face,
// not an occlusion approximation, precisely because "probably covered" is
// not an acceptable standard for whether the menu's own background can
// show through the case at rest.
// You see into a real folder over the LIP of its front leaf - that leaf's own
// top edge, carried by the SAME hingeX() the visible geometry uses. So the
// boundary below is a real silhouette of the real panel rather than a stand-in
// tracking point: a content row projecting above the lip is genuinely not
// behind any of the leaf's material, one below it is. Two properties follow
// that the previous per-row probe had to work around rather than have:
//  * it is monotone in y by construction (one threshold, one comparison), so
//    the "isolated pocket further down tests clear while a row above it does
//    not" artefact - and the frame-to-frame flicker that came with it - cannot
//    arise at all, from any pose, rather than being suppressed by scanning for
//    the first gap;
//  * the lip projects once per frame instead of once per scanned row, which
//    halves this test's per-frame cost on the way.
// It remains an approximation in one respect, stated plainly: both the lip and
// the rows are read on the object's own x=0 centreline, so a sheet far off to
// one side is judged by the middle of the leaf rather than by the part of the
// leaf actually in front of it.
// PAPERS: carried at 1/Sub unit like the leaf it belongs to (a clip that steps in
// whole units under a leaf that does not would open and close a 1 px seam
// between a sheet's foot and the lip), and readable at any x, because the lip
// slants across the screen and a sheet 13 units off centre is judged at its own x.
GAME_CASE_ARM inline int folderLipYAt(const Pose &pose, int hingeS, int hingeC, int xSub) {
    return projectS(hingeX({xSub, FrontTopY * Sub, FrontOuterZ * Sub}, CreaseY * Sub, InnerZ * Sub, hingeS, hingeC), pose, 0, 0).y;
}
GAME_CASE_ARM inline int folderLipY(const Pose &pose, int hingeS, int hingeC) { return folderLipYAt(pose, hingeS, hingeC, 0); }
GAME_CASE_ARM inline bool folderRowRevealedBelow(const Pose &pose, int lipY, int y) {
    return projectV({0, y, ContentZ}, pose, 0, 0).y < lipY;
}
// ---- paper sheets, in the FOLDER's own frame -------------------------------
// The owner's rejection of the previous sheets, in his words: "they're face-on
// to the camera, which breaks the immersion compared with the folder's angled,
// three-dimensional depth - it feels like 2D drawn on a 2D screen... they
// should stay with the folder's orientation and rotation."
//
// Measured cause, not a guess. The sheets were flat quads in the object's own
// x/y plane at a fixed z, fanned in x and y. At the settled-open pose the
// object's travel drives tilt from -1200 to -300 and yaw from -2800 to -1600,
// so the whole scene is nearly head on: the back leaf's top edge falls 2.30 px
// across 122 px of width and a sheet's own top edge falls 0.80 px across 50,
// with its left edge vertical to within 0.08 px. The folder still read as 3D
// at that pose because it has thickness and a leaf folded 73 degrees away; the
// sheets had neither, so they lost every perspective cue and read as decals.
//
// Now each sheet STANDS ON THE CREASE and leans back against the back leaf, at
// its own fraction of the leaf's own fold angle - so it tips forward with the
// folder as it opens and is never in front of the leaf. Sheets are fanned in
// DEPTH along the fold's own axis (front-most nearest and lowest), each with
// its own roll and yaw, so no two are parallel and their edges converge under
// the same camera as the body. Every vertex goes through the same hingeX the
// leaves use, so "in the folder's frame" is structural rather than a look.
// 2026-12-17, the owner on the opening: "the pictures are not even actually on
// the papers ... nor are they aligned with the papers". Measured cause: a
// picture was a window, not a print. Its quad stood SheetArtLift = 3 units in
// front of its paper (a painter-sort workaround from before the explicit
// layers), hung from the top of a 26 x 40 sheet, and nativeIconGrid then laid
// the picture's pixels on the SCREEN's grid inside that window - upright and
// unscaled whatever the sheet did. Now a sheet is a card, the picture plus an
// even margin (26 x 26 units), and the picture is mapped onto the card itself:
// same plane (lift 0), centred, its edges parallel to the card's at every pose.
// The same holds for the folder's own picture on the front leaf, which used to
// stay upright while the leaf folded away under it.
// The numbers the taller sheet was chosen for still hold in another way: in
// the closed folder every card stands SheetFoot above the crease (its top where
// the tall sheet's was, so it peeks over the lip as before), and as the leaf
// opens each settles to its own seat (SheetFootBy), just behind the lip.
constexpr int SheetArtHalf = 11;      // half-width of a child's own art on its sheet
constexpr int SheetMargin = 2;        // paper border around the art
constexpr int SheetHalfW = SheetArtHalf + SheetMargin;
// A sheet of paper is taller than the picture printed on it, and it STANDS on
// the crease rather than floating in the middle of the compartment. Both come
// from the same measurement: with a paper only as tall as its art, standing on
// the crease put every top at object y -6, twelve units below where the old
// floating sheets sat, and the front leaf's lip hid almost all of them at the
// open pose. Taller paper keeps the physical placement and puts the art back
// where it can be read.
//
// 22, not 17, and the lean fractions below are gentler than they were: at 17
// the compartment was measurably half empty at the pose the owner actually
// looks at. Host-measured at the settled-open pose (oracle/sheetscan.cpp): the
// back leaf's own inner face runs from screen y 75.6 at its top edge down to
// y 163.9 at the crease, and the front leaf's lip sits at y 148.1 - so 72 px
// of compartment is genuinely uncovered. The 17-unit sheets started at y 101.8,
// 111.6 and 132.0, leaving a 26 px band of bare back leaf above the first one
// and hiding 64% of the third. A sheet standing on the crease reaches object
// y = CreaseY - SheetFoot - 2*SheetHalfH before it leans, so the height is what
// decides whether it fills the compartment; the lean then trades height for
// depth.
#ifndef NAV_FOLDER_SHEET_HALF_H
#define NAV_FOLDER_SHEET_HALF_H 13
#endif
constexpr int SheetHalfH = NAV_FOLDER_SHEET_HALF_H;
#ifndef NAV_FOLDER_SHEET_FOOT
#define NAV_FOLDER_SHEET_FOOT {7, 10, 13}
#endif
constexpr int SheetFootBy[3] = NAV_FOLDER_SHEET_FOOT;   // how far above the crease each sheet stands in the OPEN folder
constexpr int SheetFoot = 16;                           // ...and in the closed one, where every sheet stands this high
// The foot at a given fold, in 1/Sub units: a function of the leaf's own
// position and nothing else, so it reverses and retriggers with the leaf.
constexpr int sheetFootSub(int i, int flap) {
    const int open = flap < 0 ? 0 : (flap > Max ? Max : flap);
    return SheetFootBy[i] * Sub + (SheetFoot - SheetFootBy[i]) * Sub * (Max - open) / Max;
}
#ifndef NAV_FOLDER_SHEET_SPREAD
#define NAV_FOLDER_SHEET_SPREAD 11
#endif
#ifndef NAV_FOLDER_SHEET_SHIFT
#define NAV_FOLDER_SHEET_SHIFT (-80)
#endif
constexpr int SheetSpreadX = NAV_FOLDER_SHEET_SPREAD;   // sideways offset between sheets
// The whole fan's sideways offset, in 1/Sub units for each sheet after the first
// (so one sheet stays centred): the front sheet leans toward the viewer, and
// the camera stands to the folder's left, so on screen the fan drifts right.
constexpr int SheetFanShift = NAV_FOLDER_SHEET_SHIFT;
// 11 and -80 (was 13 and 0): with three cards the front one's corner reached
// past the back leaf's right edge, over whatever is behind the folder. Host
// render at the settled-open pose: the fan now ends about 4 px inside it.
constexpr int SheetDepthStep = 5;     // depth between sheets along the fold's own axis
constexpr int SheetDrop = 10;         // how far a tucked sheet sits below its resting place
constexpr int SheetThick = 1;         // the paper's own visible edge
// A sheet must never reach above the back leaf's OWN top edge: its top would
// then stand against the menu background over the top of the folder, which is
// exactly the "2D card pasted on" reading this revision exists to remove. The
// lean only ever lowers that top on screen (it rotates the sheet away from the
// viewer about a crease BELOW it), so the un-leaned, fully-risen top is the
// extreme case and this one static inequality covers every pose and every
// fold - measured: at 22 the hindmost sheet's own top edge stood 0.9 px proud
// of the back leaf at the 75%-open pose. Kept as a static_assert rather than a
// comment so a later retune cannot quietly break it.
static_assert(CreaseY - SheetFoot - 2 * SheetHalfH - SheetThick >= BackTopY + 1,
              "a paper sheet would reach above the back leaf's top edge: lower NAV_FOLDER_SHEET_HALF_H");
// PAPERS: that inequality still holds for the SEATED sheet (the open pose is
// untouched). What changes is that a sheet is no longer always seated: at rest
// it peeks, and in a pop it leaves the mouth altogether, so its top does stand
// against the menu background - deliberately. The owner's complaint was that he
// could not see the papers at all; papers that never rise above the lip cannot
// answer it. Between the lip and the back leaf's top edge there are about 3 px
// of room at the rest pose, and the explicit layering (see LayerStep) is what
// keeps a risen sheet in front of the leaf instead of behind it.
//
// This replaces the SheetLiftCeiling <= Max guard added on 2026-09-20. That
// guard was right for the whole-unit renderer it was written against - a lift
// above Max made drop negative and pushed the sheet top through leaf geometry -
// but it bought safety by holding every sheet down inside the fold, which is
// the "submerged, I can't see them any more" the owner reported the same day.
// The range is now supported rather than forbidden.
constexpr int SheetClipMargin = 2;    // units of paper drawn below the lip line, under the front leaf, so no seam can open
// The top edge of a sheet, seen from just above, is what separates white paper
// from a pale screen behind it. A two-unit edge projects to 0.4 px at the rest
// pose - a broken line, which is what a "glitchy" top edge on a nearly-flat
// sheet actually is. While the folder is closed the edge is deepened (per sheet,
// because each leans differently) to project to one whole pixel; it returns to
// its own true depth as the folder opens, so the open pose is unchanged.
// In 1/Sub units.
constexpr int SheetEdgeExtra[3] = {26, 20, 16};
// How far in front of its own paper the art sits: 0, it is printed on it. (It
// was 3 while the painter sort alone ordered paper and art; each now has its
// own explicit order, see b.order below.) The older note, for the record:
// there
// is no depth buffer, only an averaged-depth painter sort, and the art quad is
// smaller and sits lower on the sheet than the paper behind it, so at one unit
// of separation the y-extent difference outweighed the z offset and the paper
// sorted IN FRONT of its own art - measured, every sheet drew blank. Swept
// below (oracle/sheet-order-regression.cpp keeps it honest).
#ifndef NAV_FOLDER_SHEET_ART_LIFT
#define NAV_FOLDER_SHEET_ART_LIFT 0
#endif
constexpr int SheetArtLift = NAV_FOLDER_SHEET_ART_LIFT;
// Each sheet's lean as a fraction of the leaf's own fold, so lean < fold at
// every angle by construction: a sheet can never poke through the front leaf.
//
// Gentler than the first cut ({1500,2100,2700}), for a measured reason. Papers
// in an open folder rest AGAINST the back leaf and fan forward by a few degrees
// each; the first cut had them at 26.5, 37.2 and 47.8 degrees off the back leaf
// at the settled-open pose, and because every sheet pivots on the crease at the
// BOTTOM of the compartment, more lean means a lower top: the third sheet's top
// landed only 16 px above the front leaf's lip and 64% of it was cut away.
// {900,1500,2100} gives 15.9, 26.6 and 37.2 degrees - still a clear fan, still
// strictly under the leaf's own fold at every angle, and the tops come up into
// the compartment where they can be seen.
#ifndef NAV_FOLDER_SHEET_LEAN
#define NAV_FOLDER_SHEET_LEAN {800, 1200, 1600}
#endif
constexpr int SheetLeanFrac[3] = NAV_FOLDER_SHEET_LEAN;
constexpr int SheetRoll = 320;        // per-sheet roll, so the stack is not a set of parallel cards
constexpr int SheetYawSplay = 520;    // per-sheet yaw
// The contact darkening under a sheet: how far it sits below and to the side of
// its own paper. Down and to the LEFT, for a reason that is geometry rather
// than taste: a shadow lands on whatever is BEHIND the thing casting it, and
// the sheets fan forward to the right (sheet 0 backmost and leftmost, sheet 2
// frontmost and rightmost). Only a leftward push puts each sheet's darkening on
// the sheet behind it, and sheet 0's on the back leaf. A rightward push - which
// is the direction the GROUND shadow's own light throws, and the first thing
// tried here - lands every sheet's darkening on a sheet in FRONT of it, where
// nothing of it can be drawn, and the only part that showed was a hard dark
// stub poking out past the top right corner. Down-left also agrees with this
// object's own material lighting, which is one light "upper right and in
// front" (see materialsFrom).
// One unit, not three. At three the rim projected to about five screen pixels
// at the settled-open pose and read as a grey stripe painted down the middle of
// the sheet behind it, not as contact. One unit is 1.5-1.8 px there, which is
// what a sheet of paper resting against another actually darkens.
// The cheaper variant, for the budget. Set NAV_FOLDER_SHEET_CONTACT to 0 and
// each sheet loses its contact quad: three fewer faces and their span pixels at
// the open poses, at the price of the darkening where the sheets overlap and
// where the hindmost one meets the back leaf. Measured both ways in RESULT.md.
#ifndef NAV_FOLDER_SHEET_CONTACT
#define NAV_FOLDER_SHEET_CONTACT 0
#endif
constexpr int SheetContactDrop = 2;   // how far the contact darkening sits below its sheet
constexpr int SheetContactSide = -1;  // and how far toward the shaded side, so a rim shows
// Surface shades, from the owner's review of the Back charge (2026-09-22): "can
// I like see through that top left corner of that card?" and "is the folder
// having some kind of like connected flap that connects the back and the front
// slabs together ... like accordion ... the gray part underneath". Both were
// shading, not geometry. Each is a fraction of 32 through the same light()
// lanes as everything else here, so every theme keeps its own hue.
// * A paper's top edge is PAPER. It was m.top - the folder's own lit edge - so
//   a white card wore a grey band along its top and its corner read as a hole
//   onto the folder behind it.
constexpr int SheetEdgeShade = 26;
// * The contact rim beside a sheet: softer than m.dark (22), which read as a
//   slot cut next to the card. It lands on the back leaf for sheet 0 and on the
//   paper of the sheet behind for the others; both shades stay darker than the
//   back leaf, so a rim that spills past the sheet behind never shows lighter.
constexpr int SheetRimShadeBack = 26, SheetRimShadePaper = 29;
// * The card stock's own edges on the shaded side, and the outside of the
//   fold: well above m.sideDark (16), just under the leaves, so they read as
//   the boards' edges framing the pocket, not as outlines that made stripes
//   of the side. The owner chose these lighter edges over 25 (2026-09-22).
constexpr int FolderEdgeShade = 27;
// One sheet's placement: roll in its own plane, yaw about its own vertical,
// then stand it in the fold and lean it back about the crease. Three integer
// rotations per vertex; no divides beyond the fixed-point shifts.
struct SheetFrame { int cx, cy, cz, rs, rc, ys, yc, ls, lc; };
GAME_CASE_ARM inline V sheetPoint(const SheetFrame &f, int lx, int ly, int lz) {
    const int x = (lx * f.rc - ly * f.rs) / 4096, y = (lx * f.rs + ly * f.rc) / 4096;
    const int x2 = (x * f.yc + lz * f.ys) / 4096, z2 = (-x * f.ys + lz * f.yc) / 4096;
    return hingeX(V{f.cx + x2, f.cy + y, f.cz + z2}, CreaseY * Sub, InnerZ * Sub, f.ls, f.lc);   // PAPERS: everything here is in 1/Sub units
}
// ---- ONE LIGHT: StageLight (stageLight.h), shared by every object on the stage.
// How fast a shadow's soft edge widens with the caster's distance off its
// receiver (per 4096): hard where a card's foot rests on the leaf, softer the
// further it stands off - contact hardening, from the geometry alone.
#ifndef NAV_PENUMBRA_SPREAD
#define NAV_PENUMBRA_SPREAD 410
#endif
constexpr int PenumbraSpread = NAV_PENUMBRA_SPREAD;
// Darkening deep in the fold (ambient occlusion): the last AoHeight units above
// the crease step down to AoDeepShade, one shade at a time, most of it near the
// crease. It is under every shadow, so where the pocket is in shadow the two
// multiply, and where light reaches into the fold it still reads as a corner.
#ifndef NAV_AO_HEIGHT
#define NAV_AO_HEIGHT 20
#endif
#ifndef NAV_AO_DEEP
#define NAV_AO_DEEP 26
#endif
constexpr int AoHeight = NAV_AO_HEIGHT, AoDeepShade = NAV_AO_DEEP;
struct L3 { int64_t x, y, z; };
GAME_CASE_ARM inline int64_t isqrt64(int64_t v) {
    if (v <= 0) return 0;
    int64_t r = 0, bit = int64_t(1) << 62; while (bit > v) bit >>= 2;
    while (bit) { if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; } else r >>= 1; bit >>= 2; }
    return r;
}
// Object point -> a sheet's own frame (the inverse of sheetPoint), and a
// direction the same way without the translation.
GAME_CASE_ARM inline L3 toSheet(const SheetFrame &f, V p) {
    const V u = hingeX(p, CreaseY * Sub, InnerZ * Sub, -f.ls, f.lc);
    const int64_t x2 = u.x - f.cx, y = u.y - f.cy, z2 = u.z - f.cz;
    const int64_t x = (x2 * f.yc - z2 * f.ys) / 4096, lz = (x2 * f.ys + z2 * f.yc) / 4096;
    return {(x * f.rc + y * f.rs) / 4096, (-x * f.rs + y * f.rc) / 4096, lz};
}
GAME_CASE_ARM inline L3 dirToSheet(const SheetFrame &f, L3 d) {
    const int64_t uy = (d.y * f.lc + d.z * f.ls) / 4096, uz = (-d.y * f.ls + d.z * f.lc) / 4096;
    const int64_t x = (d.x * f.yc - uz * f.ys) / 4096, lz = (d.x * f.ys + uz * f.yc) / 4096;
    return {(x * f.rc + uy * f.rs) / 4096, (-x * f.rs + uy * f.rc) / 4096, lz};
}
// Cast one outline onto one receiver plane and add its umbra and penumbra to
// the receiver's set. `pts` are in the receiver's own coordinates: x and y
// across the plane, z = height OFF the plane on the lit side. `d` is the light
// in the same coordinates (d.z < 0: travelling into the plane). `toScreen`
// maps a plane point to the screen. The part of the caster behind the plane
// casts nothing and is clipped away first.
// Cheap vector length for soft-edge widths (alpha-max-plus-beta-min, within
// about 6%): a width that is off by a few percent is invisible; a square root
// per corner every frame is not free on the ARM9.
GAME_CASE_ARM inline int64_t approxLen(int64_t x, int64_t y) { x = x < 0 ? -x : x; y = y < 0 ? -y : y; return x > y ? x + y * 3 / 8 : y + x * 3 / 8; }
template <class ToScreen>
GAME_CASE_ARM inline void castShadow(ShadowSet &set, const L3 *pts, int n, L3 d, ToScreen toScreen, int64_t skipBelowY = INT64_MAX) {
    if (d.z >= 0 || n < 3 || set.count > 6) return;
    L3 c[8]; int m = 0;
    for (int i = 0; i < n && m < 7; ++i) {                          // keep z >= 0
        const L3 &p = pts[i], &q = pts[i + 1 < n ? i + 1 : 0];
        if (p.z >= 0) c[m++] = p;
        if ((p.z >= 0) != (q.z >= 0) && m < 8) { const GameCaseRaster::Divisor den(p.z - q.z); c[m++] = {p.x + den((q.x - p.x) * p.z), p.y + den((q.y - p.y) * p.z), 0}; }
    }
    if (m < 3) return;
    int64_t ux[8], uy[8], w[8], top = INT64_MAX;
    const GameCaseRaster::Divisor alongLight(-d.z);
    for (int i = 0; i < m; ++i) {                                   // along the light onto z = 0
        ux[i] = c[i].x + alongLight(c[i].z * d.x); uy[i] = c[i].y + alongLight(c[i].z * d.y);
        w[i] = c[i].z * PenumbraSpread / 4096; top = std::min(top, uy[i] - w[i]);
    }
    if (top >= skipBelowY) return;                                  // lands wholly where the receiver is not drawn
    Point um[8], pe[8];
    for (int i = 0; i < m; ++i) um[i] = toScreen(ux[i], uy[i]);
    // Soft edge in SCREEN space: each corner pushed out along its bisector by
    // its own width, scaled from plane units to pixels by this outline's own
    // first edge - no second projection per corner.
    const int64_t planeLen = approxLen(ux[1] - ux[0], uy[1] - uy[0]), screenLen = approxLen(um[1].x - um[0].x, um[1].y - um[0].y);
    int64_t area2 = 0; for (int i = 0; i < m; ++i) { const int j = i + 1 < m ? i + 1 : 0; area2 += int64_t(um[i].x) * um[j].y - int64_t(um[j].x) * um[i].y; }
    if (!area2) return;
    const int sg = area2 > 0 ? 1 : -1;
    for (int i = 0; i < m; ++i) {
        const int h = i ? i - 1 : m - 1, j = i + 1 < m ? i + 1 : 0;
        auto normal = [&](int a, int b, int64_t &nx, int64_t &ny) {  // outward unit normal of screen edge a->b, Q12
            const int64_t ex = um[b].x - um[a].x, ey = um[b].y - um[a].y, len = approxLen(ex, ey);
            if (!len) { nx = ny = 0; return; }
            const GameCaseRaster::Divisor byLen(len);
            nx = byLen(sg * ey * 4096); ny = byLen(-sg * ex * 4096);
        };
        int64_t n1x, n1y, n2x, n2y; normal(h, i, n1x, n1y); normal(i, j, n2x, n2y);
        const int64_t dot = (n1x * n2x + n1y * n2y) >> 12, den = std::max<int64_t>(4096 + dot, 1024);
        const int64_t wpx = planeLen ? GameCaseRaster::divide(w[i] * screenLen, planeLen) : 0;
        const GameCaseRaster::Divisor byDen(den);
        pe[i] = um[i]; pe[i].x += int(byDen((n1x + n2x) * wpx)); pe[i].y += int(byDen((n1y + n2y) * wpx));
    }
    addShadow(set, pe, m, 1);
    addShadow(set, um, m, 2);
}
GAME_CASE_ARM inline void folderBody(Batch &b, const Pose &pose, const Slot &o, int flap, const Trig &trig) {
    const Materials &m = o.m;
    // The fold, computed once and reused for the leaf geometry, the spine and
    // the real occlusion test.
    const int angle = foldAngle(flap); const int a[2] = {trig.sin(angle & 32767), trig.cos(angle & 32767)};
    const uint16_t sideEdge = GameCaseRaster::light(m.base, FolderEdgeShade, 0);   // shaded-side edges and the fold's outside
    // The papers' frames, computed once up front: the shadows need every
    // sheet's place before any face that receives one is queued.
    const int nSheets = std::clamp(o.source.childCount, 0, Source::MaxChildren);
    SheetFrame sf[Source::MaxChildren] = {}; bool sheetOn[Source::MaxChildren] = {};
    for (int i = 0; i < nSheets; ++i) {
        if (!o.source.childHasIcon[i]) continue;
        const int n = nSheets;
        const int lift = o.sheetLift[i];
        const int dropS = (Max - lift) * (SheetDrop * Sub) / Max;
        const int lean = int(int64_t(angle) * SheetLeanFrac[i] / Max);
        SheetFrame f{};
        f.cx = ((2 * i - (n - 1)) * SheetSpreadX / 2) * Sub + (n - 1) * SheetFanShift / 2 + o.sheetShift[i];
        f.cy = (CreaseY - SheetHalfH) * Sub - sheetFootSub(i, flap) + dropS;
        f.cz = (InnerZ - 1 - i * SheetDepthStep) * Sub;
        const int roll = (2 * i - (n - 1)) * SheetRoll / 2 + o.sheetSpin[i];
        const int yaw  = (2 * i - (n - 1)) * SheetYawSplay / 2;
        f.rs = trig.sin(roll & 32767); f.rc = trig.cos(roll & 32767);
        f.ys = trig.sin(yaw & 32767);  f.yc = trig.cos(yaw & 32767);
        f.ls = trig.sin(lean & 32767); f.lc = trig.cos(lean & 32767);
        sf[i] = f; sheetOn[i] = true;
    }
    // Each sheet's clip against the front leaf's lip (read at the sheet's own x),
    // done once here for both the drawing below and the shadows' early skip.
    int sheetT[Source::MaxChildren] = {}, sheetYBot[Source::MaxChildren] = {};
    for (int i = 0; i < nSheets; ++i) if (sheetOn[i]) {
        const int H2 = SheetHalfH * Sub;
        const int lipY = folderLipYAt(pose, a[0], a[1], sf[i].cx);
        const Point pTop = projectS(sheetPoint(sf[i], 0, -H2, 0), pose, 0, 0);
        const Point pBot = projectS(sheetPoint(sf[i], 0,  H2, 0), pose, 0, 0);
        int t = 4096;
        if (pTop.y >= lipY) t = 0;
        else if (pBot.y >= lipY) t = int(int64_t(lipY - pTop.y) * 4096 / std::max(1, pBot.y - pTop.y));
        sheetT[i] = t;
        sheetYBot[i] = std::min(H2, -H2 + 2 * H2 * t / 4096 + SheetClipMargin * Sub);
    }
    // CAST SHADOWS. Casters: the front leaf (its inner face, lip to crease) and
    // every sheet, whole. Receivers: the back leaf's inner plane (set 0) and each
    // sheet's paper (set 1 + i), which takes the front leaf and the sheets in
    // front of it.
    {
        const V lip0 = hingeX(V{-HalfW * Sub, FrontTopY * Sub, InnerZ * Sub}, CreaseY * Sub, InnerZ * Sub, a[0], a[1]);
        const V lip1 = hingeX(V{ HalfW * Sub, FrontTopY * Sub, InnerZ * Sub}, CreaseY * Sub, InnerZ * Sub, a[0], a[1]);
        const V frontLeaf[4] = {lip0, lip1, V{HalfW * Sub, CreaseY * Sub, InnerZ * Sub}, V{-HalfW * Sub, CreaseY * Sub, InnerZ * Sub}};
        V sheetCorner[Source::MaxChildren][4];
        const int H2 = SheetHalfH * Sub, W2 = SheetHalfW * Sub;
        for (int i = 0; i < nSheets; ++i) if (sheetOn[i]) {
            sheetCorner[i][0] = sheetPoint(sf[i], -W2, -H2, 0); sheetCorner[i][1] = sheetPoint(sf[i], W2, -H2, 0);
            sheetCorner[i][2] = sheetPoint(sf[i], W2, H2, 0);   sheetCorner[i][3] = sheetPoint(sf[i], -W2, H2, 0);
        }
        // Back leaf: plane z = InnerZ; "height off it" is toward the viewer.
        { ShadowSet &set = b.sets[0]; set.shade[1] = PenumbraShade; set.shade[2] = UmbraShade;
          auto toScreen = [&](int64_t x, int64_t y) { return projectS(V{int(x), int(y), InnerZ * Sub}, pose, 0, 0); };
          const L3 d{StageLight::X, StageLight::Y, -StageLight::Z};
          auto cast = [&](const V *c) { L3 q[4]; for (int k = 0; k < 4; ++k) q[k] = {c[k].x, c[k].y, InnerZ * Sub - c[k].z}; castShadow(set, q, 4, d, toScreen); };
          cast(frontLeaf);
          for (int i = 0; i < nSheets; ++i) if (sheetOn[i]) cast(sheetCorner[i]); }
        // Each sheet: its own plane; the front leaf and the sheets in front of it.
        // (No shadows are thrown onto the papers any more - see PaperShadows.)
        if (PaperShadows) for (int j = 0; j < nSheets; ++j) if (sheetOn[j] && sheetT[j] > 0) {
            ShadowSet &set = b.sets[1 + j]; set.shade[1] = PaperPenumbraShade; set.shade[2] = PaperUmbraShade;
            const SheetFrame &fj = sf[j];
            auto toScreen = [&](int64_t x, int64_t y) { return projectS(sheetPoint(fj, int(x), int(y), 0), pose, 0, 0); };
            const L3 dl = dirToSheet(fj, L3{int64_t(StageLight::X) * 4096, int64_t(StageLight::Y) * 4096, int64_t(StageLight::Z) * 4096});
            const L3 d{dl.x, dl.y, -dl.z};                               // height off the paper is toward -lz
            auto cast = [&](const V *c) { L3 q[4]; for (int k = 0; k < 4; ++k) { const L3 l = toSheet(fj, c[k]); q[k] = {l.x, l.y, -l.z}; } castShadow(set, q, 4, d, toScreen, sheetYBot[j]); };
            cast(frontLeaf);
            for (int i = j + 1; i < nSheets; ++i) if (sheetOn[i]) cast(sheetCorner[i]);
        }
    }

    // --- BACK LEAF, tab included: ONE surface, no interior edge.
    // Two coplanar, same-coloured quads of the same plane z=InnerZ. Under this
    // rasterizer's own fill rule adjacent coplanar quads tile with neither a
    // gap nor an overlap, so the tab and the back read as a single continuous
    // face: the two quads SHARE the edge at y=BackTopY, and no face lies in
    // that plane at all. That plane is exactly where the old tab box's own
    // bottom face and the old back box's own top face both sat, and where the
    // divider got drawn.
    // The L is split ACROSS the tab's own bottom line, not down its right
    // edge. Both splits tile seamlessly, but this one keeps the big quad's
    // vertical extent equal to the front leaf's: there is no depth buffer
    // here, only an averaged-depth painter sort, and a back-leaf quad that
    // reaches eight units higher than anything on the front leaf can average
    // out NEARER than it and paint straight over it. Measured, not assumed -
    // the vertical split did exactly that at rest, covering a quarter of the
    // front leaf with back-leaf material.
    // The tab quad is a trapezium, not a rectangle: its right-hand edge is the
    // icon's sloped shoulder, running from the end of the tab's flat top down
    // onto the back leaf's own top edge. Still one convex quad, still coplanar
    // with the main quad below it and in the same colour, so tab, shoulder and
    // back remain one unbroken surface with no seam and no step.
    b.shadow = &b.sets[0];
    quad(b, pose, {-HalfW,TabTopY,InnerZ},   {TabFlatRightX,TabTopY,InnerZ},  {TabRightX,BackTopY,InnerZ},{-HalfW,BackTopY,InnerZ},  m.base);
    // The pocket's darkness is no longer painted on: it is the front leaf's own
    // cast shadow (set 0), and the fold's corner darkening below. Coplanar
    // quads sharing their edges, so they tile with no seam.
    { // The main quad, lit, down to where the fold starts to close; then the
      // fold's own darkening in one-shade bands (AoHeight, AoDeepShade). All of
      // it receives the cast shadows (set 0).
      const int yAo = (CreaseY - AoHeight) * Sub;
      const V lit[4] = {{-HalfW * Sub, BackTopY * Sub, InnerZ * Sub}, {HalfW * Sub, BackTopY * Sub, InnerZ * Sub}, {HalfW * Sub, yAo, InnerZ * Sub}, {-HalfW * Sub, yAo, InnerZ * Sub}};
      faceS(b, pose, lit, 4, nullptr, m.base);
      constexpr int Steps = 32 - AoDeepShade + 1;
      int from = yAo;
      for (int k = 1; k <= Steps; ++k) {
          const uint16_t c = GameCaseRaster::light(m.base, 33 - k, 0);
          const bool last = k == Steps;
          if (!last && GameCaseRaster::light(m.base, 32 - k, 0) == c) continue;
          const int g = k * 4096 / Steps, to = last ? CreaseY * Sub : yAo + int(int64_t(CreaseY * Sub - yAo) * (g * g / 4096) / 4096);
          const V q[4] = {{-HalfW * Sub, from, InnerZ * Sub}, {HalfW * Sub, from, InnerZ * Sub}, {HalfW * Sub, to, InnerZ * Sub}, {-HalfW * Sub, to, InnerZ * Sub}};
          faceS(b, pose, q, 4, nullptr, c);
          from = to;
      }
      b.shadow = nullptr;
    }
    // The opaque back. Facing away at every yaw this scene reaches, so the
    // winding cull normally drops it before any span is filled; queued anyway
    // so no pose can open a hole onto the menu background.
    quad(b, pose, {TabFlatRightX,TabTopY,OuterZ},{-HalfW,TabTopY,OuterZ}, {-HalfW,BackTopY,OuterZ},   {TabRightX,BackTopY,OuterZ},m.dark);
    quad(b, pose, {HalfW,BackTopY,OuterZ},   {-HalfW,BackTopY,OuterZ},    {-HalfW,CreaseY,OuterZ},    {HalfW,CreaseY,OuterZ},    m.dark);
    // Back leaf boundary walls: the two top edges (tab, then back), the tab's
    // own right edge, and the two long sides. There is deliberately NO bottom
    // wall - the back leaf has no free bottom edge any more; it turns into the
    // spine.
    quad(b, pose, {-HalfW,TabTopY,OuterZ},   {TabFlatRightX,TabTopY,OuterZ}, {TabFlatRightX,TabTopY,InnerZ}, {-HalfW,TabTopY,InnerZ}, m.top);
    quad(b, pose, {TabRightX,BackTopY,OuterZ},{HalfW,BackTopY,OuterZ},    {HalfW,BackTopY,InnerZ},    {TabRightX,BackTopY,InnerZ},m.top);
    // The shoulder's own wall, carrying the sheet's thickness along the slope
    // exactly as the flat edges do. wallFace picks its shade from the edge's
    // own outward normal, so a sloped edge is lit as a sloped edge rather than
    // taking the flat side's colour.
    wallFace(b, pose, {TabFlatRightX,TabTopY,0}, {TabRightX,BackTopY,0}, InnerZ, OuterZ, m.side, m.sideDark);
    quad(b, pose, {-HalfW,TabTopY,OuterZ},   {-HalfW,TabTopY,InnerZ},     {-HalfW,CreaseY,InnerZ},    {-HalfW,CreaseY,OuterZ},   sideEdge);
    quad(b, pose, {HalfW,BackTopY,InnerZ},   {HalfW,BackTopY,OuterZ},     {HalfW,CreaseY,OuterZ},     {HalfW,CreaseY,InnerZ},    m.side);
    // Contents: a small sample of the folder's own immediate children, never
    // the category art repeated - that stays outside, on the front leaf. Drawn
    // only as far down as the leaf has ACTUALLY swung clear, never past it -
    // real occlusion, not a layer that always wins and not a z pushed out far
    // enough to cheat the depth sort (both tried and rejected: the first
    // painted geometrically hidden content straight through the panel; the
    // second inflated the content's own apparent size enough to cover the
    // object's ground shadow).
    //
    // The boundary is the front leaf's own lip (folderRowRevealedBelow). That
    // test is a single threshold, so it is monotone in y by construction and
    // the scan below simply walks down until it stops being clear. The
    // previous test tracked one representative point of the panel per row and
    // was host-measured NOT monotonic mid-motion - a transient pocket further
    // down could test "revealed" while a row above it still did not - which is
    // why it had to stop at the first gap rather than bisect, and why a
    // bisection produced a real flicker. That artefact cannot arise here: the
    // rows are compared against one lip, not each against its own moving
    // point. The first-gap walk is kept because it is also the cheapest way to
    // find the boundary and it costs two projections while closed.
    int revealedHeight = 0;
    {
        constexpr int Step = 4;
        // One projection for the lip, then one per scanned row - half the
        // per-row work the two-point probe used to cost. The old gate on
        // flap > 0 is gone with it: the sheet now rests slightly open, so
        // "closed" is a real pose the lip test has to answer for rather
        // than a special case, and it answers "nothing clear" for it.
        const int lipY = folderLipY(pose, a[0], a[1]);
        int y = CardY0;
        for (; y <= CardY1; y += Step) { if (!folderRowRevealedBelow(pose, lipY, y)) break; }
        revealedHeight = std::min(y, CardY1) - CardY0;
    }
    if (revealedHeight > 0 || true) {
      const int n = std::clamp(o.source.childCount, 0, Source::MaxChildren);
      // Up to 3 SEPARATE sheets, each carrying one child's own real artwork -
      // never a shared carrier card with small icons pasted on it. Each is its
      // own paper-coloured backing with a visible border, the art on top, a
      // thin edge for real thickness, and a contact shadow cast onto whatever
      // is behind it. All four are built in the folder's own frame (see
      // SheetFrame above), so they rotate, lean and foreshorten with the body.
      // PAPERS: layered explicitly between the back leaf and the front leaf,
      // back sheet first, because an averaged depth gets this wrong (see Batch).
      for (int i = 0; i < n; ++i) {
          if (!o.source.childHasIcon[i]) continue; // real icon or honestly omitted - a flat rectangle is not a folder/file glyph
          // The sheet's own persistent spring (State::tick, sheetLift/sheetSpin)
          // - not a function of flap - so an interrupted open/close blends from
          // wherever the sheet already is and however fast it was moving.
          const SheetFrame &f = sf[i];                                 // built once, up front (the shadows need them first)
          // Occlusion: a sheet and the front leaf pivot on the SAME crease, so
          // the leaf is either wholly in front of a sheet or wholly behind it -
          // what actually reveals a sheet is the leaf's lip sweeping down past
          // it. Two projections per sheet find where the sheet crosses that
          // lip, and the sheet is clipped there with proportional UV, exactly
          // as before. Cheaper than the old per-row scan, and correct for a
          // leaning sheet, which a fixed object-space y row is not.
          // PAPERS: the lip is read at the sheet's OWN x (it slants across the
          // screen, and a sheet 13 units off centre was being judged by the
          // middle of the leaf), and the clip is taken a little BELOW it, under
          // the leaf that is painted next, so no seam can open at the foot.
          const int H2 = SheetHalfH * Sub, W2 = SheetHalfW * Sub;
          const int t = sheetT[i];                                     // the lip clip, from the pre-pass
          if (t <= 0) continue;                                  // still wholly behind the leaf
          const int yTop = -H2, yBot = sheetYBot[i];
          // Contact darkening first, so the depth sort puts it behind its own
          // sheet: a darkened copy pushed back, down and to the lit side,
          // landing on the back leaf (for the sheet resting against it) or on
          // the sheet behind (for the ones in front), which is exactly where a
          // real stack of paper darkens. One quad, no blur, no extra pass - the
          // same face count the first cut had.
          //
          // Offset sideways because the first cut
          // offset it straight down by 3 units only: with the sheets nearly
          // parallel to the leaf that left a hairline that host-measured 141
          // pixels against 1963 pixels of paper, i.e. invisible. Offsetting it
          // along the light as well puts a readable rim down one side and under
          // the foot of every sheet.
          if (NAV_FOLDER_SHEET_CONTACT) { const int sz = (SheetThick + 1) * Sub, side = SheetContactSide * Sub;
            const int cTop = yTop + SheetContactDrop * Sub, cBot = std::min(H2 + SheetContactDrop * Sub, yBot + SheetContactDrop * Sub);
            // PAPERS: while the lip still hides the sheet's foot, the only part of
            // the darkening that can be seen is the rim down its shaded side (it
            // lies behind, below and to the left of its paper, and the camera is
            // to the left and above). Drawing just that rim instead of a second
            // full-size quad under the paper removes a third of the papers' fill.
            // A fully revealed sheet keeps the whole quad, foot included.
            const int cRight = t < 4096 ? -W2 + Sub : W2 + side;
            V sh[4] = {sheetPoint(f, -W2 + side - Sub, cTop, sz), sheetPoint(f, cRight, cTop, sz),
                       sheetPoint(f, cRight, cBot, sz), sheetPoint(f, -W2 + side - Sub, cBot, sz)};
            if (t >= 4096) { sh[0] = sheetPoint(f, -W2 + side, cTop, sz); sh[3] = sheetPoint(f, -W2 + side, cBot, sz); }
            // The darkening lands on the back leaf (m.base) for sheet 0 and on
            // another sheet's paper (m.paper, the palette's lightest entry) for
            // the ones in front, so it must be a lane darker than BOTH - hence
            // base-derived. Softer than the m.dark (base*22/32) it used to be:
            // on the back leaf that read as a slot cut beside the card, and on
            // white paper as a hard grey stripe (SheetRimShadeBack/Paper).
            b.order = LayerStep + 16 * i + 1; faceS(b, pose, sh, 4, nullptr, GameCaseRaster::light(m.base, i == 0 ? SheetRimShadeBack : SheetRimShadePaper, 0)); }
          V paper[4] = {sheetPoint(f, -W2, yTop, 0), sheetPoint(f, W2, yTop, 0),
                        sheetPoint(f, W2, yBot, 0), sheetPoint(f, -W2, yBot, 0)};
          b.shadow = PaperShadows ? &b.sets[1 + i] : nullptr;
          b.order = LayerStep + 16 * i + 2; faceS(b, pose, paper, 4, nullptr, m.paper);
          // The art rides near the TOP of the paper, not centred on it, with
          // the paper's own margin above it. Two reasons, both measured: the
          // part of a sheet the front leaf eats is always its BOTTOM, so blank
          // paper is what should be down there; and on a 44-unit sheet a
          // centred 22-unit picture left the art starting 11 units down, which
          // at the settled-open pose put it behind the leaf's lip on the
          // hindmost sheet. Hung from the top, every sheet that is revealed at
          // all shows its picture first.
          const int aFull = 2 * SheetArtHalf * Sub, A2 = SheetArtHalf * Sub, aTop = -A2;   // centred on its sheet
          const int yArt = std::min(H2, yTop + 2 * H2 * t / 4096);      // the art is cut AT the lip: there is paper under it, so no seam can show
          if (aTop < yArt) {
              const int aBot = std::min(aTop + aFull, yArt);
              const int vClip = (aBot - aTop) * Icon / aFull;   // proportional UV: the visible slice is the icon's own top rows, never squashed
              V art[4] = {sheetPoint(f, -A2, aTop, -SheetArtLift * Sub), sheetPoint(f, A2, aTop, -SheetArtLift * Sub),
                          sheetPoint(f, A2, aBot, -SheetArtLift * Sub), sheetPoint(f, -A2, aBot, -SheetArtLift * Sub)};
              const int uv[4][2] = {{0,0},{Icon,0},{Icon,vClip},{0,vClip}};
              b.order = LayerStep + 16 * i + 3; faceS(b, pose, art, 4, o.childIcon[i], 0, uv);
          }
          b.shadow = nullptr;
          // The sheet's own top edge, showing its thickness. This is the cue
          // that makes it read as a piece of paper standing in the fold rather
          // than a picture pasted on one. Deepened while the folder is closed so
          // it projects to a whole pixel instead of a broken line (SheetEdgeExtra)
          // - but never to MORE than one: the table was tuned at the rest
          // camera, and wherever the folder leans back (the Back crouch, the
          // charge) the same depth projected to 2-4 px, a grey band across the
          // top of the card. The edge is painted in the paper's own tone
          // (SheetEdgeShade), never the folder's.
          { int deep = SheetThick * Sub + SheetEdgeExtra[i] * std::clamp(Max - flap, 0, Max) / Max;
            if (deep > SheetThick * Sub) {
                const Point e0 = projectS(sheetPoint(f, 0, yTop, -SheetThick * Sub), pose, 0, 0);
                const Point e1 = projectS(sheetPoint(f, 0, yTop, deep), pose, 0, 0);
                const int h = std::abs(e1.y - e0.y), total = deep + SheetThick * Sub;
                if (h > 256) deep = std::max(SheetThick * Sub, int(int64_t(total) * 256 / h) - SheetThick * Sub);
            }
            V edge[4] = {sheetPoint(f, -W2, yTop, -SheetThick * Sub), sheetPoint(f, W2, yTop, -SheetThick * Sub),
                         sheetPoint(f, W2, yTop, deep), sheetPoint(f, -W2, yTop, deep)};
            b.order = LayerStep + 16 * i + 4; faceS(b, pose, edge, 4, nullptr, GameCaseRaster::light(m.paper, SheetEdgeShade, 0)); }
      }
      b.order = 0;
    }
    // --- FRONT LEAF: the same sheet, past the crease. Every vertex goes
    // through the SAME folderFlap() the crease itself is the axis of, so its
    // inner surface's bottom edge and the back leaf's inner surface's bottom
    // edge are the identical two points at every angle - a gap is not
    // representable here, not merely avoided. No bottom wall, for the same
    // reason the back leaf has none.
    // PAPERS: its hinged vertices are carried at 1/Sub unit so the lip moves by
    // sub-pixel steps (it used to sit still for several ticks and then jump a
    // whole unit when the flap spring snapped home); the crease vertices are
    // whole units and so take the product's own projection - they remain the
    // identical two points the back leaf ends on, so the seam stays watertight.
    // Everything from here down is the front assembly: layer 2, in front of
    // every sheet no matter how its own average depth works out.
    b.layer = 2 * LayerStep;
    auto FS = [&](int x, int y, int z) { return hingeX(V{x * Sub, y * Sub, z * Sub}, CreaseY * Sub, InnerZ * Sub, a[0], a[1]); };
    auto quadS = [&](V a0, V a1, V a2, V a3, uint16_t colour) { const V v[4] = {a0, a1, a2, a3}; faceS(b, pose, v, 4, nullptr, colour); };
    quadS(FS(-HalfW,FrontTopY,FrontOuterZ), FS(HalfW,FrontTopY,FrontOuterZ), FS(HalfW,CreaseY,FrontOuterZ), FS(-HalfW,CreaseY,FrontOuterZ), m.front);
    quadS(FS(HalfW,FrontTopY,InnerZ),       FS(-HalfW,FrontTopY,InnerZ),     FS(-HalfW,CreaseY,InnerZ),     FS(HalfW,CreaseY,InnerZ),       m.rim);
    quadS(FS(-HalfW,FrontTopY,InnerZ),      FS(HalfW,FrontTopY,InnerZ),      FS(HalfW,FrontTopY,FrontOuterZ),FS(-HalfW,FrontTopY,FrontOuterZ),m.top);
    quadS(FS(-HalfW,FrontTopY,InnerZ),      FS(-HalfW,FrontTopY,FrontOuterZ),FS(-HalfW,CreaseY,FrontOuterZ),FS(-HalfW,CreaseY,InnerZ),      sideEdge);
    quadS(FS(HalfW,FrontTopY,FrontOuterZ),  FS(HalfW,FrontTopY,InnerZ),      FS(HalfW,CreaseY,InnerZ),      FS(HalfW,CreaseY,FrontOuterZ),  m.side);
    // --- SPINE: the outside of the fold. The inner surface creases sharply on
    // the hinge line; the outer surface has to travel around it, so it bends
    // over a radius of exactly the sheet's own thickness. Two facets, sharing
    // a midpoint on that arc, running between two edges that are NOT computed
    // here: the back leaf's own outer bottom edge (the literal OuterZ constant
    // it is built from) and the front leaf's own outer bottom edge (the same
    // folderFlap() call its geometry uses). Both therefore match bit for bit,
    // and the spine closes the bottom at every angle by construction.
    // Shaded, not outlined: the near facet takes the same lane as a shaded
    // side, the far one a step darker, so the fold reads as a rounded bend
    // rather than the black bar the old tab boundary drew.
    const int halfArc = (16384 + angle) / 2;
    const int ms = trig.sin(halfArc & 32767), mc = trig.cos(halfArc & 32767);
    const int midY = CreaseY * Sub + FoldThick * Sub * ms / 4096, midZ = InnerZ * Sub - FoldThick * Sub * mc / 4096;
    const V nearL = FS(-HalfW, CreaseY, FrontOuterZ), nearR = FS(HalfW, CreaseY, FrontOuterZ);
    const V midL{-HalfW * Sub, midY, midZ}, midR{HalfW * Sub, midY, midZ};
    const V farL{-HalfW * Sub, CreaseY * Sub, OuterZ * Sub}, farR{HalfW * Sub, CreaseY * Sub, OuterZ * Sub};
    quadS(nearL, nearR, midR, midL, sideEdge);
    quadS(midL,  midR,  farR, farL, m.edge);
    // Sector caps: the spine's own two ends, centred on the crease. These are
    // the faces the earlier crease attempt left out, and they are why the
    // bottom of this object is closed rather than a visible hollow from the
    // side.
    const V creaseL{-HalfW * Sub, CreaseY * Sub, InnerZ * Sub}, creaseR{HalfW * Sub, CreaseY * Sub, InnerZ * Sub};
    quadS(creaseL, nearL, midL, farL, sideEdge);
    quadS(creaseR, farR,  midR, nearR, m.side);
    // The seated category art rides on the front leaf's outer surface - on its
    // own layer, above the leaf it is printed on. Sorted among the leaf's faces
    // by average depth it lost to the leaf face whenever the folder leaned back
    // (the leaf's centroid sits higher than the art's, so tilting swaps their
    // averages): Back's brace hid it outright. Nothing else can be in front of
    // the leaf's outer surface, and the art is culled with it when it faces away.
    // Still art and a folder's animated face (State::updateIcon) share this
    // carrier quad and the same native pixel grid.
    // CENTRED on the leaf's outer face, in the leaf's own units (FaceArt*), and
    // printed ON that face rather than a unit in front of it: it turns, leans,
    // crouches and opens with the leaf, so it stays centred at every pose - a
    // decal standing off the surface slid against the leaf's edges by parallax,
    // up to 2.7 units at the open pose.
    if (o.source.hasIcon) {
        // One source pixel per screen pixel at the rest size: the leaf's units are 1.5 px there.
        const int cx = FaceArtCentreX * Sub, cy = FaceArtCentreYSub - NAV_FOLDER_FACE_LIFT, h = IconArtHalf * Sub * Max / RestScale;
        auto FA = [&](int x, int y) { return hingeX(V{x, y, FrontOuterZ * Sub}, CreaseY * Sub, InnerZ * Sub, a[0], a[1]); };
        V art[4] = {FA(cx - h, cy - h), FA(cx + h, cy - h), FA(cx + h, cy + h), FA(cx - h, cy + h)};
        const int before = b.count;
        b.layer = 3 * LayerStep; faceS(b, pose, art, 4, o.icon, 0, WholeIconUV);
        // Nearly edge on (the leaf folded down, seen from just above its plane)
        // the picture is a strip a few pixels high that reads as a fault, not as
        // a picture: it is left out below FaceArtMinAspect of its width.
        if (b.count > before) {
            const Face &af = b.faces[before];
            int x0 = af.p[0].x, x1 = x0, y0 = af.p[0].y, y1 = y0;
            for (int k = 1; k < af.n; ++k) { x0 = std::min(x0, af.p[k].x); x1 = std::max(x1, af.p[k].x); y0 = std::min(y0, af.p[k].y); y1 = std::max(y1, af.p[k].y); }
            if (int64_t(y1 - y0) * 4096 < int64_t(x1 - x0) * FaceArtMinAspect) b.count = before;
        }
    }
    b.layer = 0;
}
// The native return mark: head left, shaft, a bend curving down and a tail
// pointing back left; extruded with the mark's own palette.
GAME_CASE_ARM inline void arrowBody(Batch &b, const Pose &pose) {
    using GameCaseRaster::rgb;
    // Native mark palette: face, outline (back), highlight (lit sides), thickness (shaded sides).
    const uint16_t faceC = rgb(17, 22, 26), backC = rgb(5, 7, 10), lit = rgb(29, 30, 31), dark = rgb(5, 8, 12);
    const int zN = -6, zF = 6; auto P = [](int x, int y) { return V{(x - 12) * 2, (y - 11) * 2, 0}; };
    // The head's right edge (P(8,0)..P(8,14)) is a boundary above and below
    // the shaft but a seam - no wall - along the middle third where the
    // shaft attaches (P(8,4)..P(8,10), the shaft's own left edge): edge1 is
    // dropped from the mask and its two genuinely open sub-spans are walled
    // directly instead of the whole edge.
    { V head[3] = {P(0,7), P(8,0), P(8,14)}; prism(b, pose, head, 3, 0b101, zN, zF, faceC, backC, lit, dark);
      wallFace(b, pose, P(8,0), P(8,4), zN, zF, lit, dark);
      wallFace(b, pose, P(8,10), P(8,14), zN, zF, lit, dark); }
    // Shaft: top (edge1) and bottom (edge3) are the true outline, open to the
    // air; left (edge0, against the head) and right (edge2, against the bend's
    // first segment below) are seams shared with an adjacent solid piece and
    // must stay unwalled, or the seam gets a spurious internal side face and
    // the true top/bottom boundary is left open (background showing through).
    { V shaft[4] = {P(8,10), P(8,4), P(19,4), P(19,10)}; prism(b, pose, shaft, 4, 0b1010, zN, zF, faceC, backC, lit, dark); }
    // Bend: outer radius 8, inner 2 around (19,12), from the top round to the
    // bottom. Every segment's two radial edges (0 and 2) are seams - shared
    // with the previous/next segment for k=1,2, with the shaft for k=0's
    // start, with the tail for k=3's end - never open air; only the outer arc
    // (edge1) and the inner "hole" arc (edge3) are the true silhouette. The
    // previous mask (0b0101) had this backwards: it walled every internal
    // radial seam and left both arcs open, which is the reported dark
    // spike/gap at the bend-to-tail joint - a spurious seam wall plus a real
    // hole in the outer boundary at the same spot.
    static const int ang[5][2] = {{0,-1000},{707,-707},{1000,0},{707,707},{0,1000}};
    for (int k = 0; k < 4; ++k) {
        auto o = [&](int i) { return V{(19 - 12) * 2 + 16 * ang[i][0] / 1000, (12 - 11) * 2 + 16 * ang[i][1] / 1000, 0}; };
        auto in = [&](int i) { return V{(19 - 12) * 2 + 4 * ang[i][0] / 1000, (12 - 11) * 2 + 4 * ang[i][1] / 1000, 0}; };
        V seg[4] = {in(k), o(k), o(k + 1), in(k + 1)};
        prism(b, pose, seg, 4, 0b1010, zN, zF, faceC, backC, lit, dark);
    }
    { V tail[4] = {P(14,14), P(19,14), P(19,20), P(14,20)}; prism(b, pose, tail, 4, 0b1101, zN, zF, faceC, backC, lit, dark); }
}
GAME_CASE_ARM inline void plaqueBody(Batch &b, const Pose &pose, const Slot &o) {
    const Materials &m = o.m;
    const bool plated = NAV_APP_PLATE && o.plated;
    box(b, pose, -18, -18, 0, 18, 18, 6, m, nullptr, nullptr, m.base, m.dark, !plated);
    // The app's icon: a native pixel grid with its carrier centred on
    // the box's front face. A unit in front of that face, not on it: the plaque
    // has no layers, and that unit is what sorts the icon over its own face.
    if (plated) {                                             // the field, standing a little proud of the frame
        // Three layers over the plate: the thin edge, the field, the icon. Of the frame and the edge only what the
        // field leaves in sight is painted: strips with mitred corners that end a unit inside the field.
        constexpr int O = 18 * Sub, F = 14 * Sub, D = Sub * 3 / 4, I = F - Sub;
        const V out[4] = {{-O,-O,0},{O,-O,0},{O,O,0},{-O,O,0}}, in[4] = {{-I,-I,0},{I,-I,0},{I,I,0},{-I,I,0}}, field[4] = {{-F,-F,0},{F,-F,0},{F,F,0},{-F,F,0}};
        for (int i = 0; i < 4; ++i) { const int k = (i + 1) & 3; const V side[4] = {out[i], out[k], in[k], in[i]}; faceS(b, pose, side, 4, nullptr, m.base); }
        const V left[4] = {{-F-D,F+D,0},{-F-D,-F+D,0},{-I,-F+D,0},{-I,I,0}}, below[4] = {{F-D,F+D,0},{-F-D,F+D,0},{-I,I,0},{F-D,I,0}};
        b.layer = LayerStep; faceS(b, pose, left, 4, nullptr, m.rim); faceS(b, pose, below, 4, nullptr, m.rim);
        b.layer = 2 * LayerStep; faceS(b, pose, field, 4, nullptr, m.paper);
        b.layer = 3 * LayerStep;
    }
    if (o.source.hasIcon) {
        const int h = IconArtHalf; V art[4] = {{-h,-h,-1},{h,-h,-1},{h,h,-1},{-h,h,-1}};
        const int before = b.count;
        face(b, pose, art, 4, o.icon, 0, WholeIconUV);
        if (b.count > before) nativeIconGrid(b.faces[before], projectV({0,0,-1}, pose, 0, 0), pose.presence);
    }
    b.layer = 0;
}

constexpr int HeldLift = 12 * 256;
#if NAV_HELD_CARD
// A dot of the picture at half its size: of the photo's own rows the dot with its right and lower neighbours, as the finer picture has them
// (topHeldPhotoStep), so that both look the same.
GAME_CASE_ARM inline __attribute__((always_inline)) uint16_t halfDot(const uint16_t *photo, int x, int y) {
    const uint32_t M = 0x03E07C1Fu;
    const uint16_t *p = photo + y * 512 + 2 * x; auto apart = [M](uint32_t c) { return (c | c << 16) & M; };
    const uint32_t m = ((apart(p[0]) + apart(p[1]) + apart(p[256]) + apart(p[257]) + 0x00400802u) >> 2) & M;
    return uint16_t(m | m >> 16);
}
#endif

// ------------------------------------------------------- the ground (stageGround.h)
//
// Where each object's floor is and the shadow it casts on it, through the one
// model every 3D object on this screen shares (stageGround.h). Set to 0 and
// objectShadow() above is back exactly as it shipped - carried by the hover,
// pushed to the right - for a comparison on hardware in one line.
#ifndef NAV_STAGE_GROUND
#define NAV_STAGE_GROUND 1
#endif
// The points each kind casts from, object units. They include the body's real
// lowest point: the shadow's darkness is read from it.
constexpr int PlaqueGround[8][3] = {{-18,-18,0},{18,-18,0},{18,18,0},{-18,18,0},{-18,-18,6},{18,-18,6},{18,18,6},{-18,18,6}};
// The pre-rendered arrow: its old shadow box (27 wide, see objectShadow's note
// in paint()), from the head's top to the tail's foot.
constexpr int ArrowGround[8][3] = {{-27,-22,-6},{27,-22,-6},{27,18,-6},{-27,18,-6},{-27,-22,6},{27,-22,6},{27,18,6},{-27,18,6}};
// The folder's: both leaves down to the crease (the front leaf through its
// hinge, at `fold`) and the outside of the fold, which is its lowest point.
struct FolderPoints { int p[18][3]; };
constexpr FolderPoints folderPoints(int sinFold, int cosFold, int sinHalf, int cosHalf) {
    FolderPoints f{};
    for (int i = 0; i < 8; ++i) { f.p[i][0] = i & 4 ? HalfW : -HalfW; f.p[i][1] = i & 2 ? CreaseY : TabTopY; f.p[i][2] = i & 1 ? OuterZ : InnerZ; }
    for (int i = 0; i < 8; ++i) {   // folderFlap(), inline: hingeX about (CreaseY, InnerZ)
        const int y = i & 2 ? CreaseY : FrontTopY, z = i & 1 ? InnerZ : FrontOuterZ, dy = y - CreaseY, dz = z - InnerZ;
        f.p[8 + i][0] = i & 4 ? HalfW : -HalfW; f.p[8 + i][1] = CreaseY + (dy * cosFold - dz * sinFold) / 4096; f.p[8 + i][2] = InnerZ + (dy * sinFold + dz * cosFold) / 4096;
    }
    const int midY = CreaseY + FoldThick * sinHalf / 4096, midZ = InnerZ - FoldThick * cosHalf / 4096;
    f.p[16][0] = -HalfW; f.p[16][1] = midY; f.p[16][2] = midZ; f.p[17][0] = HalfW; f.p[17][1] = midY; f.p[17][2] = midZ;
    return f;
}
constexpr int q12(double v) { return int(v * 4096.0 + (v < 0 ? -0.5 : 0.5)); }
constexpr FolderPoints folderPointsAt(int fold) {
    using namespace StageGround;
    return folderPoints(q12(cSin(cRadians(fold))), q12(cCos(cRadians(fold))), q12(cSin(cRadians((16384 + fold) / 2))), q12(cCos(cRadians((16384 + fold) / 2))));
}
constexpr FolderPoints FolderRest = folderPointsAt(RestFold), FolderOpen = folderPointsAt(FullFold);
// EACH KIND'S FLOOR LINE: HoverPx under its lowest point at its settled pose,
// and lower still by whatever its own animations reach below that pose (the
// "envelope" - measured over every pose each kind's animations reach by
// tools/host-tests/stage_ground_test.cpp, which fails if a line leaves an
// object fewer than MinClearRows clear rows above its shadow). The line holds
// for the object's whole presentation: the hover, the idle bob, A/B, arriving
// and leaving never move it. (One line per object, not one for the whole
// screen: see ds/agent-coordination-20260916/shadow-floor/PLAN.md, decision 2.)
#if NAV_HELD_CARD
// The held card: a unit is a dot at the card's front (projectionScale / distance = 1/16), seen level from the
// stage's eye line, 12 dots under it: 128 x 96 at (32,20) of the arena, where the opening stroke leaves the photo.
constexpr StageCamera::Camera HeldCamera{1280, 80, 96 * 256, 80 * 256};
#endif
// EACH KIND'S CAMERA: the projection its body is drawn with, which its floor
// line, footprint and shadow are cast with too (stageGround.h, "the camera").
// The chosen profile drives the body, floor, Enter lift and shadow together.
// The diagnostic shared-camera build restores the original projection.
constexpr StageGround::Camera cameraFor(Kind kind) {
#if NAV_HELD_CARD
    if (kind==Kind::Held) return HeldCamera;
#endif
    return StageCamera::profile(kind==Kind::Folder?StageCamera::Kind::Folder:kind==Kind::Back?StageCamera::Kind::Back:StageCamera::Kind::App);
}
#if NAV_SHARED_CAMERA
static_assert(StageGround::sameCamera(cameraFor(Kind::Folder), StageGround::SharedCamera) && StageGround::sameCamera(cameraFor(Kind::App), StageGround::SharedCamera)
              && StageGround::sameCamera(cameraFor(Kind::Back), StageGround::SharedCamera),
              "a kind's ground is cast with the camera its body is drawn with: the body's projection is still the shared one");
#endif
constexpr int CameraGroundRoomPx = NAV_SHARED_CAMERA ? 0 : 8; // selected folder camera (B)
constexpr int FolderEnvelopePx = 5 + CameraGroundRoomPx;   // Back's crouch sinks it and leans it back
constexpr int ArrowEnvelopePx = 0, PlaqueEnvelopePx = 4;   // the plaque crouches too
constexpr int FolderFloorQ8 = StageGround::floorUnder(StageGround::lowestRowQ8(FolderRest.p, 18, YawFolder, TiltRest, RestScale, GameCaseRaster::RestLift, cameraFor(Kind::Folder))) + FolderEnvelopePx * 256;
constexpr int PlaqueFloorQ8 = StageGround::floorUnder(StageGround::lowestRowQ8(PlaqueGround, 8, YawApp, TiltRest, RestScale, GameCaseRaster::RestLift, cameraFor(Kind::App))) + PlaqueEnvelopePx * 256;
#if NAV_BACK_ARROW_PRERENDER
// The pre-rendered arrow's line comes from its stored idle picture's own foot,
// which was rendered with its camera: a camera of its own means rendering the
// strips with it, and this line follows the pictures.
constexpr int ArrowFloorQ8 = StageGround::floorUnder((NavBackArrowFrames::Strips[NavBackArrowFrames::Idle].cellY
    + NavBackArrowFrames::Frames[NavBackArrowFrames::Strips[NavBackArrowFrames::Idle].first].y1) * 256) + ArrowEnvelopePx * 256;
#else
constexpr int ArrowFloorQ8 = StageGround::floorUnder(StageGround::lowestRowQ8(ArrowGround, 8, YawBack, TiltRest, RestScale, GameCaseRaster::RestLift, cameraFor(Kind::Back))) + ArrowEnvelopePx * 256;
#endif
constexpr int floorFor(Kind k) { return k == Kind::Folder ? FolderFloorQ8 : k == Kind::Back ? ArrowFloorQ8 : PlaqueFloorQ8; }
// Enter settles the open folder toward its shadow and stops MinClearRows plus
// the shadow's own reach (about 7 rows at the open pose) above its floor line:
// the lift at full travel is solved from the open pose's own geometry - the
// same yaw, tilt, size and fold paint() gives it at travel = Max.
constexpr int OpenShadowReachPx = 7 + CameraGroundRoomPx;
constexpr int64_t enterLiftQ8() {
    using namespace StageGround;
    const int yaw = YawFolder + 1200, tilt = TiltRest + 900, scale = int(int64_t(RestScale) * (Max + 1400) / Max);
    const int target = FolderFloorQ8 - (MinClearRows + OpenShadowReachPx) * 256;
    // lowestRowQ8 is linear in the lift (every point moves by lift * scale); solve it from two lifts.
    const Camera cam = cameraFor(Kind::Folder);
    const int r0 = lowestRowQ8(FolderOpen.p, 18, yaw, tilt, scale, 0, cam), r1 = lowestRowQ8(FolderOpen.p, 18, yaw, tilt, scale, 4096, cam);
    return int64_t(target - r0) * 4096 / (r1 - r0);
}
inline int enterSinkQ8() {
    constexpr int sink = NAV_OBJECT_ENTER_HOVER ? int(GameCaseRaster::RestLift - enterLiftQ8()) : EnterSink * 256;
    return sink;
}
static_assert(!NAV_OBJECT_ENTER_HOVER || enterLiftQ8() < 64 * 256, "the open folder's lift is solved inside the arena");

// Paint the current object. `clearRect` is where the previous frame drew;
// its alpha is cleared first so the caller can composite the union of both
// rectangles. Returns the rectangle drawn this frame (shadow included).
// `layers` lets the host proofs draw the body and its ground shadow apart with
// the product's own numbers (PaintBody, PaintGround); the menu draws both.
// `gl`, when given, is the ground shadow's own layer (below): the scene keeps it
// between paints and composites it apart from the body (navObjectScene.cpp).
constexpr int PaintBody = 1, PaintGround = 2, PaintAll = 3;
// THE GROUND SHADOW'S OWN LAYER. With the floor below the object (instead of
// under its lowest edge) one rectangle round body and shadow takes in the clear
// rows between them: composited as one it grew the folder's per-paint
// composite by 53% (8,894 -> 13,649 px, host-measured); as two it is +4%. And
// the shadow changes far less often than the body (papers hopping, Back's
// charge, a landing dip do not move it), so it is redrawn and recomposited only
// when its key() changes. The caller keeps this between paints; `clearRect` is
// then the previous BODY rectangle only. Pass nullptr to get one rectangle, as
// before.
struct GroundLayer {
    Rect rect; uint32_t key = 0; bool valid = false, changed = false;
    uint32_t (*ticks)() = nullptr; uint32_t spent = 0; int px = 0;   // navTrace: the ground's cost this paint
#if OBJECT_UNDER
    bool apart = false; int solid = 0; StageShadow::Law law{}; Rect body;     // apart: no soft shadow is painted; `law` is what it would have been, `body` the object, `solid`: what a dot of its inside has (objectUnder.h)
#endif
};
GAME_CASE_ARM inline bool overlaps(const Rect &a, const Rect &b) { return !a.empty() && !b.empty() && a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }
GAME_CASE_ARM inline Rect paint(const State &st, Batch &b, const Trig &trig, uint16_t *pixels, uint8_t *alpha, const Rect &clearRect,
                                int layers = PaintAll, GroundLayer *gl = nullptr) {
    Rect drawn, bodyRect;
#if OBJECT_UNDER
    for (int y = clearRect.y0; y < clearRect.y1; ++y) StageRuns::bytes(alpha + y * Width + clearRect.x0, 0, clearRect.x1 - clearRect.x0);
#else
    for (int y = clearRect.y0; y < clearRect.y1; ++y) memset(alpha + y * Width + clearRect.x0, 0, clearRect.x1 - clearRect.x0);
#endif
    // Nothing to stand: take the ground layer off the stage with the body.
    auto dropGround = [&]() {
        if (!gl) return;
        gl->changed = gl->valid;
        if (gl->valid) for (int y = gl->rect.y0; y < gl->rect.y1; ++y) memset(alpha + y * Width + gl->rect.x0, 0, gl->rect.x1 - gl->rect.x0);
        gl->valid = false; gl->key = 0; gl->px = 0; gl->spent = 0;
    };
    const Slot &o = st.current();
    if (o.kind == Kind::None || st.presence <= 0) { dropGround(); return drawn; }
    const int t = st.travel;
    // The anticipation/snap spring is expressed in fold-angle units; convert it
    // once into flap units here so folderBody, the content lip and the shadow
    // footprint all see the SAME dipped leaf and keep their own signatures.
    // Back's crouch flexes the mouth open and its hop claps it shut (BackPose::flex).
    const BackPose bp = backPose(st.crouch, st.hop, st.charge);
    const int flapDrawn = std::clamp(st.flap - int(int64_t(st.antic) * Max / (FullFold - RestFold)) + (isFolder(o.kind) ? bp.flex : 0), -Max / 4, Max);
    // Every object on this screen - folder, case, plaque - shares this slow idle
    // sway and bob; it is the family's resting motion. (It was taken off the
    // folder for an afternoon on 2026-09-22 while chasing the papers' "shaking",
    // whose real cause was a drift spring that never settled; the owner at once
    // found the still folder "unbelievably stiff... nothing else in the top
    // screen 3D renders is that stiff".)
    const int sway = trig.sin(st.life & 32767), bob = trig.sin((st.life * 2) & 32767);
    // Back's crouch and hop: all zero unless a Back is in flight (Crouch*/Hop*).
    BodyMotion bm = bodyMotion(t, st.turn + st.look.yaw + st.carry.yaw, st.nod, st.crouch, st.hop, st.charge);
    bm.lift += st.carry.liftQ8();   // the carry's rise and set-down (navObjectCarry.h): body lift, like the look's perk
    int yaw = (isFolder(o.kind) ? YawFolder : o.kind == Kind::Back ? YawBack : YawApp) + bm.yaw + sway * IdleTurn / 4096;
    int tilt = TiltRest + (t > 0 ? t * 900 / Max : 0) + bp.tilt + st.carry.tilt;
    const int restScale = RestScale, restLift = GameCaseRaster::RestLift;
    const int grow = (t > 0 ? Max + t * 1400 / Max : Max + t * 800 / Max) * (Max - bp.shrink) / Max;
    // The landing reaction: a tiny squash as each sheet arrives. react is only
    // ever non-zero for a folder, so the arrow and the plaque are unaffected.
    // AN OPENED FOLDER GOES AWAY AT ITS OWN SIZE. Presence is both how big an
    // object is drawn and how much of it is there (the fade below), which is
    // right for a selection coming and going. But a folder that has been
    // entered leaves while the next listing is read from the card, and the main
    // loop stops for that: the picture froze wherever the shrink had got to, a
    // different size from build to build (stage 1a's reviewer, walk touch,
    // frames 1949-1975), and the stage's own fade then took that away. The more
    // the leaf is open, the less presence shrinks it; fully open it only fades,
    // so wherever it is held it is the same folder, fading as one piece. A
    // function of the two springs alone, so it cannot jump.
    // Only a folder opened by Enter (State::entered): one that ARRIVES open, coming
    // back out to its parent, grows in with its presence as every arrival does.
    const int openness = isFolder(o.kind) && st.entered ? std::clamp(st.flap, 0, Max) : 0;
    const int sizePresence = st.presence >= Max ? st.presence : st.presence + int(int64_t(Max - st.presence) * openness / Max);
    const int scale = int(int64_t(restScale) * sizePresence / Max * grow / Max) * (4096 + st.react / 8) / 4096;
    // - st.land: the folder dips as it catches a landing sheet (Q8 px; ~1 px for a
    // typical landing) and its shadow tightens with it, being read from this lift.
    // The hop's rise is a screen height: the projection multiplies lift by the
    // object's size, so as the hop shrinks and fades the object an uncorrected
    // rise would fall back toward the centre (measured: it stopped half way up
    // and sank 25 px as it faded). Divided by the current size, it keeps rising.
    // Below 1/32 of its size a hopping object is a faint pixel or two; it is
    // simply not drawn, so the correction never needs to be capped (a 1/6 cap
    // pulled the last frames back down 15 px) and its lift stays well inside
    // the projections' 64-bit range.
    const int relSize = std::max(int(int64_t(sizePresence) * grow / Max), 1);
    if (st.hop > 0 && relSize < Max / 32) { dropGround(); return drawn; }
    // + the POWER-tap look's perk (navObjectLook.h). Like the landing dip it is
    // body lift, so the ground cast below reads it from pose.lift as it does
    // every other lift: the shadow stays on its floor line and lightens a hair
    // while the object perks up, and its key changes only while it moves.
    const int lift = restLift + bob * IdleBob / 4096 + bm.lift - bp.rise + int(int64_t(bp.rise) * Max / relSize) - st.land * 3 / 2 + st.look.liftQ8();
    // How firmly this object is on the ground THIS frame; 4096 is the settled
    // rest pose. The shadow's darkness, its size and its softness all read this
    // one number, so they can never disagree with each other or pop relative to
    // each other, and because every term is a spring already folded into
    // paintKey() it cannot step between frames either.
    //
    //  * The lift term is the case's own opacity law - the same linear fall
    //    with height, normalised so the settled rest pose reads 4096: an object
    //    that rises toward the camera on Back takes its weight off the ground,
    //    one that sinks toward the viewer on Enter puts more of it down. Its
    //    slope is deliberately HALF the case's (lift/4, not lift/2). The case's
    //    own lift barely moves; these objects' swings from -2048 at the open
    //    pose to +6656 on the way out, and at the case's slope the fastest tick
    //    of a Back reversal changed the peak by three of the five alpha steps
    //    the whole shadow has - measured, and visible as a flicker rather than
    //    as weight. At half the slope the same tick moves it by one.
    //  * The beat term is the choreography. `react` is the squash as a sheet
    //    lands, so a landing presses in - darker and wider. `antic` is the dip
    //    before the leaf swings, which lifts the body's weight for a moment -
    //    lighter and smaller. Both are folder-only springs (State::tick clears
    //    them for every other kind), so the arrow and the plaque read the lift
    //    term alone.
    constexpr int GroundRest = 9 * 256 - GameCaseRaster::RestLift / 4;
    const int beat = st.react - st.antic / 2;
    int ground = std::clamp(std::clamp(9 * 256 - lift / 4, 0, 9 * 256) * 4096 / GroundRest
                            + beat * ShadowBeatKick / 4096, 0, 2 * 4096);
    Pose pose{trig.sin(yaw & 32767), trig.cos(yaw & 32767), trig.sin(tilt & 32767), trig.cos(tilt & 32767), scale, lift, std::min(st.presence, Max)};
#if !NAV_SHARED_CAMERA
    pose.camera = cameraFor(o.kind); // incoming object carries its camera through the existing slide
#endif
    // How much of the object is on the screen this frame. The last line of this
    // function multiplies the whole drawn rectangle by it: that is how this
    // family fades in and out, body and ground shadow together, and the arrow
    // uses exactly it rather than a dash of its own.
    int fade = st.presence;
    b.count = 0; b.overflowed = false; b.layer = b.order = 0; b.shadow = nullptr; for (ShadowSet &ss : b.sets) ss.count = 0;
#if NAV_BACK_ARROW_PRERENDER
    // EVERYTHING the Back arrow looks like this frame comes from the one stored
    // picture its sequencer chose: the pixels, the pose the ground shadow is
    // cast from, and the fade. They therefore cannot disagree with each other,
    // and an unchanged frame index means a byte-identical result - which is what
    // lets paintKey() skip the repaint (see its own note). The batch stays empty
    // for a Back, so the projection path, the 96-face batch and drawBatch() are
    // exactly as they are for the folder and the plaque, and arrowBody() below
    // is not reachable at all in this build.
    if (o.kind == Kind::Back) {
        const NavBackArrowFrames::Frame &f =
            NavBackArrowFrames::Frames[NavBackArrowFrames::Strips[st.backStrip].first + std::max<int>(0, st.backFrame)];
        pose = Pose{trig.sin(f.yaw & 32767), trig.cos(f.yaw & 32767), trig.sin(f.tilt & 32767), trig.cos(f.tilt & 32767),
                    f.scale, f.lift, std::min<int>(f.presence, Max)};
        #if !NAV_SHARED_CAMERA
        pose.camera = cameraFor(Kind::Back);
#endif
        ground = f.ground;
        fade = f.presence;
    }
    else if (isFolder(o.kind)) folderBody(b, pose, o, flapDrawn, trig);
    else plaqueBody(b, pose, o);
#else
    if (isFolder(o.kind)) folderBody(b, pose, o, flapDrawn, trig);
#if NAV_TOP_BACK_ARROW
    else if (o.kind == Kind::Back) arrowBody(b, pose);
#endif
    else plaqueBody(b, pose, o);
#endif
    // Ground shadow from the object's own footprint: real body extent, not a
    // synthetic box, so it needs no per-kind visual tuning. The folder casts
    // it from BOTH panels - the back panel's static bounds and the front
    // panel's bounds run through the same hinge transform folderBody applies
    // to its geometry - so the footprint visibly grows as the panel swings
    // forward and is exactly square-on when closed, tracking the hinge the
    // way the body itself does. Back and App cast it from their own real
    // extrusion depth. Every other pose dependency (hover bob, turn, travel,
    // entry/exit scale and fade) already reaches the footprint through `pose`
    // and `st.presence`, the same as the body.
    if (NAV_SOFT_SHADOW) { if (gl) gl->changed = gl->valid = false; }   // drawn below, from the finished body
    else if (NAV_OBJECT_SHADOW && (layers & PaintGround)) { int corners[16][3]; int cornerCount;
      if (isFolder(o.kind)) {
          // Back leaf. Deliberately taken down to the CREASE and not to the
          // spine's own bulge one thickness below it. FolderShadowFloorY
          // already accounts for the spine; feeding corners that sit BELOW the
          // floor into the same hull mixes light-pushed and unpushed points and
          // measurably thins the footprint further. The spine is a 4-unit
          // rounding on a soft blob, so leaving it out costs nothing visible.
          for (int i = 0; i < 8; ++i) { corners[i][0] = i & 4 ? HalfW : -HalfW; corners[i][1] = i & 2 ? CreaseY : TabTopY; corners[i][2] = i & 1 ? OuterZ : InnerZ; }
          const int angle = foldAngle(flapDrawn); const int a[2] = {trig.sin(angle & 32767), trig.cos(angle & 32767)};
          for (int i = 0; i < 8; ++i) { const V v = folderFlap({i & 4 ? HalfW : -HalfW, i & 2 ? CreaseY : FrontTopY, i & 1 ? InnerZ : FrontOuterZ}, a); corners[8 + i][0] = v.x; corners[8 + i][1] = v.y; corners[8 + i][2] = v.z; }
          cornerCount = 16;
      } else {
          // The family's shadows are as wide as their bodies: the folder's is
          // 95 px under a 97 px body, the plaque's 54 under 54, the case's 125
          // under 123. At the pre-rendered arrow's own pose the body is 79 px
          // wide, and 27 is the half-box that makes its footprint 79 px too
          // (measured: 26 -> 76, 27 -> 79, 28 -> 82). 26 is the polygon arrow's
          // own number and goes back with it.
          const int hx = o.kind == Kind::Back ? (NAV_BACK_ARROW_PRERENDER ? 27 : 26) : 18, hy = o.kind == Kind::Back ? 22 : 18;
          const int zlo = o.kind == Kind::Back ? -6 : 0, zhi = 6;
          for (int i = 0; i < 8; ++i) { corners[i][0] = i & 4 ? hx : -hx; corners[i][1] = i & 2 ? hy : -hy; corners[i][2] = i & 1 ? zhi : zlo; }
          cornerCount = 8;
      }
      const int floorY = isFolder(o.kind) ? FolderShadowFloorY : ShadowFloorY;
      if (NAV_STAGE_GROUND) {
          // The ground (stageGround.h): cast from the kind's own points onto its
          // own floor line, from its REST height. paint() fades body and shadow
          // together below, so the cast itself takes full presence.
          const uint32_t t0 = gl && gl->ticks ? gl->ticks() : 0;
          // The fade is in the cast (and so in its key), not multiplied in
          // afterwards like the body's: a kept shadow must already be right.
          const StageGround::Look look{pose.sinYaw, pose.cosYaw, pose.sinTilt, pose.cosTilt, pose.scale, pose.lift, RestScale, GameCaseRaster::RestLift, 0, 0, std::clamp(fade, 0, Max)};
          StageGround::Band band;
          if (isFolder(o.kind)) {
              const int angle = foldAngle(flapDrawn), half = (16384 + angle) / 2;
              const FolderPoints fp = folderPoints(trig.sin(angle & 32767), trig.cos(angle & 32767), trig.sin(half & 32767), trig.cos(half & 32767));
              band = StageGround::cast({fp.p, 18}, look, FolderFloorQ8, cameraFor(o.kind));
          } else band = StageGround::cast({o.kind == Kind::Back ? ArrowGround : PlaqueGround, 8}, look, floorFor(o.kind), cameraFor(o.kind));
          const uint32_t key = StageGround::key(band);
          if (!gl) {
              const StageGround::Rect r = StageGround::draw(band, pixels, alpha);
              if (!r.empty()) { drawn.add(r.x0, r.y0); drawn.add(r.x1 - 1, r.y1 - 1); }
          } else if (!gl->valid || key != gl->key || overlaps(gl->rect, clearRect)) {
              for (int y = gl->rect.y0; y < gl->rect.y1; ++y) memset(alpha + y * Width + gl->rect.x0, 0, gl->rect.x1 - gl->rect.x0);
              const StageGround::Rect r = StageGround::draw(band, pixels, alpha);
              gl->rect = Rect{}; if (!r.empty()) { gl->rect.add(r.x0, r.y0); gl->rect.add(r.x1 - 1, r.y1 - 1); }
              gl->key = key; gl->valid = key != 0; gl->changed = true; gl->px = gl->rect.pixels();
          } else gl->changed = false;
          if (gl && gl->ticks) gl->spent = gl->ticks() - t0;
      } else
      // objectShadow() reports the exact rectangle it wrote, so the 130 x 40
      // alpha scan that used to hunt for the previous shadow's own footprint is
      // gone with it - about 5,200 reads a frame that nothing else needed.
      bodyRect.unite(objectShadow(pose, pixels, alpha, corners, cornerCount, floorY, ground)); }
#if NAV_BACK_ARROW_PRERENDER
    // One stored picture, over the shadow, at the strip's own anchor. The batch
    // is empty for a Back, so drawBatch() below walks nothing and costs nothing.
    if (o.kind == Kind::Back && (layers & PaintBody)) bodyRect.unite(blitBackArrow(st.backStrip, std::max<int>(0, st.backFrame), pixels, alpha));
#endif
    if (layers & PaintBody) drawBatch(b, pixels, alpha, bodyRect, StageEdges::on && NAV_OBJECT_SMOOTH && o.kind == Kind::App);
    // Pixel-art silhouette: one darker pixel where an opaque object pixel meets
    // anything that is not opaque object (background or soft shadow). Scanned
    // only inside the body's own projected bounds (never the shadow rows); a
    // row's opaque runs are found once and only their ends and the pixels whose
    // vertical neighbours are not opaque are touched.
    // A pre-rendered Back arrow is skipped here: its own one-pixel dark line is
    // already in the art, sub-pixel placed, in the approved tile's two navy
    // tones, and running the neighbour rule over it as well would lay a second
    // ring on top of the first. (The pass is compiled out in this build anyway.)
    if (NAV_OBJECT_OUTLINE && !(NAV_BACK_ARROW_PRERENDER && o.kind == Kind::Back)) {
        Rect body; for (int i = 0; i < b.count; ++i) for (int k = 0; k < b.faces[i].n; ++k) body.add(std::clamp(b.faces[i].p[k].x >> 8, 0, Width - 1), std::clamp(b.faces[i].p[k].y >> 8, 0, Height - 1));
        const int bx0 = std::max(1, body.x0), bx1 = std::min(Width - 1, body.x1 + 1), by0 = std::max(1, body.y0), by1 = std::min(Height - 1, body.y1 + 1);
        for (int y = by0; y < by1; ++y) {
            const uint8_t *row = alpha + y * Width, *up = row - Width, *down = row + Width; uint16_t *px = pixels + y * Width;
            for (int x = bx0; x < bx1; ++x) {
                if (row[x] != 31) continue;
                if (row[x - 1] != 31 || row[x + 1] != 31 || up[x] != 31 || down[x] != 31) px[x] = GameCaseRaster::light(px[x], 15, 0);
            }
        }
    }
    if (fade < Max && !bodyRect.empty()) {
        // alpha * fade / Max for each of the 32 coverage values, once: the same
        // numbers as working it out a pixel at a time.
        // The body's coverage is almost all 0 or 31: four bytes of either at a
        // time, anything else byte by byte.
        uint8_t faded[32];
        for (int a = 0; a < 32; ++a) faded[a] = uint8_t(a * fade / Max);
        const uint32_t full = 0x01010101u * faded[31];
        for (int y = bodyRect.y0; y < bodyRect.y1; ++y) {
            uint8_t *row = alpha + y * Width;
            int x = bodyRect.x0;
            auto one = [&](int at) { if (const uint8_t a = row[at]) row[at] = a < 32 ? faded[a] : uint8_t(a * fade / Max); };
            for (; x < bodyRect.x1 && ((uintptr_t(row + x)) & 3); ++x) one(x);
            for (; x + 4 <= bodyRect.x1; x += 4) {
                PixelPair &w = *reinterpret_cast<PixelPair *>(row + x);
                if (!w) continue;
                if (w == 0x1F1F1F1Fu) { w = full; continue; }
                one(x); one(x + 1); one(x + 2); one(x + 3);
            }
            for (; x < bodyRect.x1; ++x) one(x);
        }
    }
    drawn.unite(bodyRect);
    // Its shadow (stageShadow.h), from the picture of it that now stands in the
    // arena, faded as it is.
    if (NAV_SOFT_SHADOW && NAV_OBJECT_SHADOW && (layers & PaintGround) && !bodyRect.empty()) {
        const uint32_t t0 = gl && gl->ticks ? gl->ticks() : 0;
        const int h = StageShadow::heightOf(pose.scale, RestScale, pose.lift, GameCaseRaster::RestLift);
        const int solid = o.kind == Kind::App ? 31 * std::clamp(fade, 0, Max) / Max : 0;   // the plaque's edges are soft
#if OBJECT_UNDER
        const StageShadow::Law law = StageShadow::law(h, std::clamp(fade, 0, Max), StageShadow::Behind);
        if (gl) { gl->law = law; gl->body = bodyRect; gl->solid = fade >= Max ? 31 : solid; }
        if (gl && gl->apart) return drawn;
        const StageGround::Rect r = StageShadow::behind({bodyRect.x0, bodyRect.y0, bodyRect.x1, bodyRect.y1}, law, pixels, alpha, solid);
#else
        const StageGround::Rect r = StageShadow::behind({bodyRect.x0, bodyRect.y0, bodyRect.x1, bodyRect.y1}, StageShadow::law(h, std::clamp(fade, 0, Max), StageShadow::Behind), pixels, alpha, solid);
#endif
        if (!r.empty()) { drawn.add(r.x0, r.y0); drawn.add(r.x1 - 1, r.y1 - 1); }
        if (gl) { gl->px = r.empty() ? 0 : (r.x1 - r.x0) * (r.y1 - r.y0); if (gl->ticks) gl->spent = gl->ticks() - t0; }
    }
    return drawn;
}

}
