#pragma once
// The top screen's 3D objects as the menu draws and composes them, for the host
// proofs and the ARM9 cost tool: gameCase.cpp's drawing (drawExterior,
// drawInterior, caseGround, gameCaseTick's picture with its exterior and tray
// caches and the POWER-tap look), navObjectScene.cpp's paint and composite
// (navObjectTick, the charge rattle, composeGround, the folder face's refresh,
// Back's lean) and ThemeTextures.cpp's composite (drawGameCase,
// drawObjectRectFrom), transcribed function by function because those files
// need libnds; every function they call is the product's own. Synthetic art,
// made here, so nothing outside the tree is read.
//
// Used by render_identity_test.cpp (pictures byte for byte against the base)
// and render_cost/driver.cpp (what each picture costs the ARM9). RENDER_PHASE(n)
// marks where the time goes; the host leaves it empty.
#ifndef NO_LANES
#define NO_LANES 0
#endif
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#ifndef RENDER_PHASE
#define RENDER_PHASE(n) ((void)0)
#endif
// Phases (render_cost): 1 ground shadow, 2 scene build, 3 raster, 4 tray cache,
// 5 halo, 6 composite, 7 arena clear, 8 clip patch, 9 object paint, 10 object
// composite, 11 object tick, 0 the rest.
#include "case_raster/nds_trig_host.h"
#define NAV_TOP_BACK_ARROW 1   // the menu leaves it out; its rules are still tested here
#include "navObjectMotion.h"
#include "objectUnder.h"
#include "gameCaseInteriorRaster.h"
#include "gameCaseInterior.h"
#include "gameCaseItem.h"
#include "gameCaseHandling.h"
#include "gameCaseAutoMotion.h"
#include "gameCaseQuickLaunch.h"
#include "gameCartridgeLaunch.h"
#include "gameCaseTrayCache.h"
#include "stageGround.h"
#if __has_include("stageShadow.h")
#include "stageShadow.h"
#else
#define NAV_SOFT_SHADOW 0
#endif
#if __has_include("stageCompose.h")
#include "stageCompose.h"
#ifdef STAGE_BANDS_ON
#include "stageBands.h"
#endif
#define PRODUCT_COMPOSE 1
#else
#define PRODUCT_COMPOSE 0
#endif
// The POWER-tap look (navObjectLook.h, through navObjectMotion.h) and the
// folder's face following its tile (navFolderFace.h), where the tree has them.
#if __has_include("navObjectLook.h")
#define RENDER_MODEL_LOOK 1
#else
#define RENDER_MODEL_LOOK 0
#endif
#if __has_include("navFolderFace.h")
#include "navFolderFace.h"
#define RENDER_MODEL_FACE 1
#else
#define RENDER_MODEL_FACE 0
#endif

using namespace NavObject;
typedef uint16_t u16; typedef uint8_t u8; typedef uint32_t u32;
static const int W = GameCaseRaster::Width, H = GameCaseRaster::Height;
static int nsin(int a) { return sinLerp(a); }
static int ncos(int a) { return cosLerp(a); }
static const Trig trig{nsin, ncos};
struct ItemTrig { int sin(int a) const { return sinLerp(a); } int cos(int a) const { return cosLerp(a); } };
static const ItemTrig itemTrig;

// FNV-1a 64.
struct Hasher {
    uint64_t h = 1469598103934665603ull;
    void bytes(const void *p, size_t n) { const u8 *b = (const u8 *)p; for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; } }
    void word(uint64_t v) { bytes(&v, sizeof v); }
};

// ------------------------------------------------------------------ synthetic art
// Noise with structure: every texel differs from its neighbours (any change in
// which texel or which blend weight a pixel reads shows), over a gradient so
// the lanes carry every value.
static u32 mix32(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static u16 noiseTexel(u32 seed, int x, int y) {
    const u32 h = mix32(seed * 0x9E3779B9u ^ u32(x) * 0x85EBCA6Bu ^ u32(y) * 0xC2B2AE35u);
    const int r = (x * 31 / 127 + int(h & 7)) & 31, g = (y * 31 / 127 + int(h >> 3 & 7)) & 31, b = int(h >> 6) & 31;
    return u16(0x8000 | r | g << 5 | b << 10);
}
static u16 art[128 * 128 * 2 + 16 * 128], contents[3 * 128 * 128], plastic[128 * 128];
static u8 boxTile[64 * 128 / 2]; static u16 boxPal[16];
static u8 icons[5][512]; static u16 pals[5][16];
static u16 backdrop[2][256 * 152], themeTop[2][256 * 192];   // per de-band field
// A folder's own animated art, as its bottom tile holds it (bnriconTile's
// dsi_icon and dsi_palette): eight bitmaps, eight palette lines. Bitmap 5 is
// bitmap 1 again - another frame index with the very same picture.
static u8 dsiIcons[8][512]; static u16 dsiPals[8][16];
static void makeIcon(u8 *out, int seed, int radius, int cx, int cy) {
    memset(out, 0, 512);
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
        const int dx = x - cx, dy = y - cy; if (dx * dx + dy * dy > radius * radius) continue;
        const unsigned c = 1 + mix32(u32(seed * 1000 + y * 32 + x)) % 15;
        const int tile = (y / 8) * 4 + x / 8, at = tile * 32 + (y % 8) * 4 + (x % 8) / 2;
        out[at] = u8((x & 1) ? (out[at] & 15) | c << 4 : (out[at] & 240) | c);
    }
}
#ifdef GAME_CASE_LANES
// gameCase.cpp's caseLanes: the cover art's front and back, ready spread into
// the raster's lanes and registered, so the proofs draw through blendRunLanes
// as the console does (RENDER_MODEL_NO_LANES: the texel-by-texel path, for
// comparison).
static u32 artLanes[128 * 128 * 2];
#endif
static void makeArt() {
    for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) { art[y * 128 + x] = noiseTexel(1, x, y); art[128 * 128 + y * 128 + x] = noiseTexel(2, x, y); }
    for (int y = 0; y < 128; ++y) for (int x = 0; x < 16; ++x) art[2 * 128 * 128 + y * 16 + x] = noiseTexel(3, x * 8, y);
#if defined(GAME_CASE_LANES) && !defined(RENDER_MODEL_NO_LANES)
    for (int i = 0; i < 128 * 128 * 2; ++i) artLanes[i] = GameCaseRaster::textureLanes(art[i]);
#ifdef RENDER_MODEL_MUTANT_LANES
    for (int i = 0; i < 128 * 128 * 2; i += 97) artLanes[i] ^= 1;   // a deliberate mutant: a lanes copy one unit off in some texels
#endif
    if (!NO_LANES) GameCaseRaster::registerLanes(art, artLanes, 128 * 128 * 2);
#endif
    for (int k = 0; k < 3; ++k) for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) contents[k * 128 * 128 + y * 128 + x] = noiseTexel(10 + k, x, y);
    GameCaseInteriorRaster::casePlastic(plastic);
    for (int k = 0; k < 16; ++k) boxPal[k] = u16(0x8000 | (k * 2) | (31 - k) << 5 | ((k * 5) & 31) << 10);
    for (int y = 0; y < 128; ++y) for (int x = 0; x < 64; ++x) nav_folder_write(boxTile, 32, x, y, 1 + (mix32(u32(x * 131 + y * 7)) % 15));
    // Icons: a disc of art on a transparent ground (index 0), so the objects'
    // transparent texels are exercised.
    for (int i = 0; i < 5; ++i) {
        for (int k = 0; k < 16; ++k) pals[i][k] = u16(0x8000 | ((k * 2 + i * 3) & 31) | ((31 - k + i) & 31) << 5 | ((k * 7 + i) & 31) << 10);
        makeIcon(icons[i], i, 13 + i, 16, 15);
    }
    // Off-centre discs, so a flip moves the picture.
    for (int i = 0; i < 8; ++i) {
        for (int k = 0; k < 16; ++k) dsiPals[i][k] = u16(0x8000 | ((k * 3 + i * 5) & 31) | ((k + i * 7) & 31) << 5 | ((31 - k * 2 + i) & 31) << 10);
        makeIcon(dsiIcons[i], 50 + i, 9 + i, 11 + i, 13 + (i & 3));
    }
    memcpy(dsiIcons[5], dsiIcons[1], 512);
    for (int f = 0; f < 2; ++f) {
        for (int y = 0; y < 152; ++y) for (int x = 0; x < 256; ++x) backdrop[f][y * 256 + x] = noiseTexel(20 + f, x / 2, y);
        for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) themeTop[f][y * 256 + x] = noiseTexel(30 + f, x, y / 2);
    }
}

#if RENDER_MODEL_FACE
// What a folder's bottom tile shows at tick t (the VBlank pass steps it, as
// playBannerSequence does): a looping sequence of bitmap, palette line, flips
// and hold, with one stretch where the sequence stops and the still icon shows.
static NavFolderFace::Frame tileFrame(int t) {
    struct Step { int bitmap, line; bool flipX, flipY; int ticks; };
    static const Step steps[] = {{0, 0, false, false, 8}, {1, 0, false, false, 8}, {5, 0, false, false, 8}, {2, 1, false, false, 6},
                                 {3, 1, true, false, 10}, {3, 1, true, false, 4}, {2, 2, false, true, 6}, {4, 3, true, true, 8},
                                 {6, 4, false, false, 5}, {-1, 0, false, false, 12}, {7, 7, false, true, 9}};
    int period = 0; for (const Step &s : steps) period += s.ticks;
    int at = t % period; const Step *s = steps;
    while (at >= s->ticks) at -= (s++)->ticks;
    return NavFolderFace::pick(s->bitmap >= 0, s->bitmap, s->line, s->flipX, s->flipY, 1, icons[0], pals[0], dsiIcons, dsiPals);
}
#endif

// ------------------------------------------------------------------ the top screen
// ThemeTextures' _bgSubBuffer and _bgSubBuffer2 (the de-band fields), and the
// rows the frame published (queueBgSubCommitRows / endCompose).
struct Screen {
    u16 field[2][256 * 192];
    int pubY0 = 192, pubY1 = 0;
    // ...and the columns: the product's commit is a bounding box of the rows
    // and the columns queued (queueBgSubCommitRect), in eight-pixel groups.
    int pubX0 = 256, pubX1 = 0;
    u16 before[2][256 * 192];
    void reset() { memcpy(field, themeTop, sizeof field); pubY0 = 192; pubY1 = 0; pubX0 = 256; pubX1 = 0; }
    void publish(int y0, int h, int x0 = 0, int x1 = 256) {
        if (h <= 0) return;
        x0 = std::max(0, x0) & ~7; x1 = std::min(256, (x1 + 7) & ~7);
        if (x0 >= x1) return;
        pubY0 = std::min(pubY0, y0); pubY1 = std::max(pubY1, y0 + h);
        pubX0 = std::min(pubX0, x0); pubX1 = std::max(pubX1, x1);
    }
    void begin() { memcpy(before, field, sizeof field); pubY0 = 192; pubY1 = 0; pubX0 = 256; pubX1 = 0; }
    // Rows that changed but were not published this frame.
    long unpublished() const {
        long n = 0;
        for (int f = 0; f < 2; ++f) for (int y = 0; y < 192; ++y) {
            if (y < pubY0 || y >= pubY1) { if (memcmp(field[f] + y * 256, before[f] + y * 256, 512)) ++n; continue; }
            // Inside the band: a changed pixel outside its columns was never sent.
            if (pubX0 > 0 && memcmp(field[f] + y * 256, before[f] + y * 256, pubX0 * 2)) { ++n; continue; }
            if (pubX1 < 256 && memcmp(field[f] + y * 256 + pubX1, before[f] + y * 256 + pubX1, (256 - pubX1) * 2)) ++n;
        }
        return n;
    }
    uint64_t hash() const { Hasher h; h.bytes(field, sizeof field); return h.h; }
};
static Screen screen;
static int caseStageOffset = 0;
// How many de-band fields the composite writes: the proofs compose both (a
// console with PHOTO_BOXART_COLOR_DEBAND on); the cost tool can price one (the test DSi).
static int composeFields = 2;

#ifdef GAME_CASE_TRAY_DAMAGE
typedef StageCompose::Damage ArenaDamage;
#else
struct ArenaDamage;   // older trees: no damage passed
#endif
#if PRODUCT_COMPOSE
// ThemeTextures::drawGameCase as it is now: the stage's rows through the
// product's own stageCompose.h (the whole stage laid down, or only what changed
// since the last composite), under the same conditions, the same bookkeeping.
static StageCompose::Covered caseCovered;
static void stageChanged() { caseCovered.valid = false; }                       // ThemeTextures::stageChanged
static bool arenaIsUnder = false;   // ThemeTextures::_caseStageStraight
static void drawGameCase(const u16 *pixels, const u8 *alpha, int presence, int stageOffset, const ArenaDamage *changed = nullptr) {
    arenaIsUnder = false;
    stageOffset = std::clamp(stageOffset, 0, 20);
    if (caseCovered.valid && presence == 4096 && !stageOffset && !caseStageOffset) {
        int first, last;
        u16 *const stage0 = screen.field[0] + 20 * 256, *const stage1 = composeFields > 1 ? screen.field[1] + 20 * 256 : nullptr;
#ifdef STAGE_COMPOSE_COLUMNS
        int colFirst, colEnd;
        if (changed && !changed->all) StageCompose::recomposeDamage(stage0, stage1, backdrop[0], backdrop[1], pixels, alpha, nullptr, caseCovered, *changed, first, last, colFirst, colEnd);
#if NAV_SOFT_SHADOW
        else StageCompose::recompose(stage0, stage1, backdrop[0], backdrop[1], pixels, alpha, nullptr, caseCovered, first, last, colFirst, colEnd, changed ? changed->covered : nullptr);
#else
        else StageCompose::recompose(stage0, stage1, backdrop[0], backdrop[1], pixels, alpha, nullptr, caseCovered, first, last, colFirst, colEnd);
#endif
        screen.publish(20 + first, last - first + 1, StageCompose::StageColumn + colFirst, StageCompose::StageColumn + colEnd);
        return;
#else
#ifdef GAME_CASE_TRAY_DAMAGE
        if (changed && !changed->all) StageCompose::recomposeDamage(stage0, stage1, backdrop[0], backdrop[1], pixels, alpha, nullptr, caseCovered, *changed, first, last);
        else
#else
        (void)changed;
#endif
        StageCompose::recompose(stage0, stage1, backdrop[0], backdrop[1], pixels, alpha, nullptr, caseCovered, first, last);
        screen.publish(20 + first, last - first + 1);
        return;
#endif
    }
    caseCovered.valid = false;
    int y0 = 20, y1 = 172;
    if (stageOffset || caseStageOffset) {
        for (int f = 0; f < composeFields; ++f) memcpy(screen.field[f] + 172 * 256, themeTop[f] + 172 * 256, 20 * 256 * sizeof(u16));
        y1 = 192;
    }
    caseStageOffset = stageOffset;
#ifdef STAGE_COMPOSE_FADE
    // ThemeTextures now fades each field's backdrop over the theme's picture
    // in one pass (StageCompose::fadeStage) rather than putting the picture
    // down and blending over it. The model's two fields have two pictures, so
    // each field goes through the product's fade on its own.
    if (presence > 0 && presence < 4096) {
        for (int f = 0; f < composeFields; ++f)
            StageCompose::fadeStage(screen.field[f] + 20 * 256, nullptr, backdrop[f], nullptr, themeTop[f] + 20 * 256,
                                    std::clamp(presence * 32 / 4096, 0, 32), 256 * 152);
    } else {
        if (presence < 4096) for (int f = 0; f < composeFields; ++f) memcpy(screen.field[f] + 20 * 256, themeTop[f] + 20 * 256, 152 * 256 * sizeof(u16));
        if (presence > 0) for (int f = 0; f < composeFields; ++f) memcpy(screen.field[f] + 20 * 256, backdrop[f], 256 * 152 * sizeof(u16));
    }
#else
    if (presence < 4096) for (int f = 0; f < composeFields; ++f) memcpy(screen.field[f] + 20 * 256, themeTop[f] + 20 * 256, 152 * 256 * sizeof(u16));
    if (presence > 0) for (int f = 0; f < composeFields; ++f) {
        u16 *dst = screen.field[f] + 20 * 256; const u16 *src = backdrop[f];
        const int amount = std::clamp(presence * 32 / 4096, 0, 32);
        if (amount == 32) memcpy(dst, src, 256 * 152 * sizeof(u16));
        else for (int i = 0; i < 256 * 152; ++i) {
            constexpr u32 mask = 0x03E07C1F;
            const u32 a = (src[i] | (u32(src[i]) << 16)) & mask, b = (dst[i] | (u32(dst[i]) << 16)) & mask;
            const u32 mixed = ((a * amount + b * (32 - amount)) >> 5) & mask;
            dst[i] = u16(0x8000 | mixed | (mixed >> 16));
        }
    }
#endif
    StageCompose::overlay(screen.field[0] + (20 + stageOffset) * 256, composeFields > 1 ? screen.field[1] + (20 + stageOffset) * 256 : nullptr,
                          pixels, alpha, nullptr, caseCovered);
    screen.publish(y0, y1 - y0);
    caseCovered.valid = presence == 4096 && !stageOffset;
}
#else
static void stageChanged() {}
// ThemeTextures::drawGameCase (graphics/ThemeTextures.cpp), as it stood on the
// lane base: with the stage established (256 x Height, backdrop ready, no
// macro mode, no photo), both de-band fields, no colour table.
static void drawGameCase(const u16 *pixels, const u8 *alpha, int presence, int stageOffset) {
    arenaIsUnder = false;
    int y0 = 20, y1 = 172;
    stageOffset = std::clamp(stageOffset, 0, 20);
    if (stageOffset || caseStageOffset) {
        for (int f = 0; f < composeFields; ++f) memcpy(screen.field[f] + 172 * 256, themeTop[f] + 172 * 256, 20 * 256 * sizeof(u16));
        y1 = 192;
    }
    caseStageOffset = stageOffset;
    // restoreBoxArtRectPixels(..., false): the theme's picture without the photo, rows 20..172.
    if (presence < 4096) for (int f = 0; f < composeFields; ++f) memcpy(screen.field[f] + 20 * 256, themeTop[f] + 20 * 256, 152 * 256 * sizeof(u16));
    if (presence > 0) for (int f = 0; f < composeFields; ++f) {
        u16 *dst = screen.field[f] + 20 * 256; const u16 *src = backdrop[f];
        const int amount = std::clamp(presence * 32 / 4096, 0, 32);
        if (amount == 32) memcpy(dst, src, 256 * 152 * sizeof(u16));
        else for (int i = 0; i < 256 * 152; ++i) {
            constexpr u32 mask = 0x03E07C1F;
            const u32 a = (src[i] | (u32(src[i]) << 16)) & mask, b = (dst[i] | (u32(dst[i]) << 16)) & mask;
            const u32 mixed = ((a * amount + b * (32 - amount)) >> 5) & mask;
            dst[i] = u16(0x8000 | mixed | (mixed >> 16));
        }
    }
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const int source = y * W + x, a = alpha[source];
        if (!a) continue;
        const int target = (20 + stageOffset + y) * 256 + 32 + x;
        const u16 c = pixels[source];
        for (int f = 0; f < composeFields; ++f) {
            u16 &b = screen.field[f][target];
            if (a == 31) { b = c; continue; }
            constexpr u32 mask = 0x03E07C1F;
            const u32 fg = (c | (u32(c) << 16)) & mask, bg = (b | (u32(b) << 16)) & mask;
            const u32 mixed = ((fg * a + bg * (32 - a)) >> 5) & mask;
            b = u16(0x8000 | mixed | (mixed >> 16));
        }
    }
    screen.publish(y0, y1 - y0);
}
#endif
// ThemeTextures::drawObjectRectFrom (and drawObjectRect, its dx = dy = 0 case).
static bool drawObjectRectFrom(const u16 *pixels, const u8 *alpha, int stride, int ox, int oy, int bw, int bh, int x0, int y0, int x1, int y1, int dx, int dy) {
    if (caseStageOffset) return false;
    x0 = std::clamp(x0, 0, W); x1 = std::clamp(x1, 0, W); y0 = std::clamp(y0, 0, H); y1 = std::clamp(y1, 0, H);
    if (x0 >= x1 || y0 >= y1) return true;
    stageChanged();
    for (int y = y0; y < y1; ++y) {
        const int sy = y - dy - oy; const bool rowIn = sy >= 0 && sy < bh;
        const u16 *srcRow = pixels + (rowIn ? sy : 0) * stride; const u8 *alphaRow = alpha + (rowIn ? sy : 0) * stride;
#if OBJECT_UNDER
        {
            const bool dual = composeFields > 1; u16 *row0 = screen.field[0] + (20 + y) * 256 + 32, *row1 = dual ? screen.field[1] + (20 + y) * 256 + 32 : nullptr;
            const u16 *back0 = backdrop[0] + y * 256 + 32, *back1 = dual ? backdrop[1] + y * 256 + 32 : nullptr;
            const int in = rowIn ? std::clamp(ox + dx, x0, x1) : x1, out = rowIn ? std::clamp(ox + dx + bw, in, x1) : x1;
            memcpy(row0 + x0, back0 + x0, (in - x0) * 2); memcpy(row0 + out, back0 + out, (x1 - out) * 2);
            if (dual) { memcpy(row1 + x0, back1 + x0, (in - x0) * 2); memcpy(row1 + out, back1 + out, (x1 - out) * 2); }
            StageCompose::composeRow(row0, row1, back0, back1, srcRow - ox - dx, alphaRow - ox - dx, in, out, nullptr);
            continue;
        }
#endif
        for (int f = 0; f < composeFields; ++f) {
            u16 *row = screen.field[f] + (20 + y) * 256 + 32; const u16 *back = backdrop[f] + y * 256 + 32;
            for (int x = x0; x < x1; ++x) {
                const int sx = x - dx - ox;
                const int a = (rowIn && sx >= 0 && sx < bw) ? alphaRow[sx] : 0;
                if (!a) { row[x] = back[x]; continue; }
                const u16 c = srcRow[sx];
                if (a == 31) { row[x] = c; continue; }
                constexpr u32 mask = 0x03E07C1F;
                const u32 fg = (c | (u32(c) << 16)) & mask, b0 = (back[x] | (u32(back[x]) << 16)) & mask, m0 = ((fg * a + b0 * (32 - a)) >> 5) & mask;
                row[x] = u16(0x8000 | m0 | (m0 >> 16));
            }
        }
    }
    screen.publish(20 + y0, y1 - y0);
    return true;
}
// ThemeTextures::drawObjectRect: the same rule without the window and shift
// (drawObjectRectShifted takes it when dx = dy = 0).
static bool drawObjectRect(const u16 *pixels, const u8 *alpha, int x0, int y0, int x1, int y1) {
    if (caseStageOffset) return false;
    x0 = std::clamp(x0, 0, W); x1 = std::clamp(x1, 0, W); y0 = std::clamp(y0, 0, H); y1 = std::clamp(y1, 0, H);
    if (x0 >= x1 || y0 >= y1) return true;
    stageChanged();
    for (int y = y0; y < y1; ++y) {
        const u16 *srcRow = pixels + y * W; const u8 *alphaRow = alpha + y * W;
        u16 *row0 = screen.field[0] + (20 + y) * 256 + 32, *row1 = composeFields > 1 ? screen.field[1] + (20 + y) * 256 + 32 : nullptr;
        const u16 *back0 = backdrop[0] + y * 256 + 32, *back1 = backdrop[1] + y * 256 + 32;
#if PRODUCT_COMPOSE && defined(STAGE_COMPOSE_ROW)
        StageCompose::composeRow(row0, row1, back0, row1 ? back1 : nullptr, srcRow, alphaRow, x0, x1, nullptr);   // ThemeTextures::drawObjectRect now
        continue;
#endif
        for (int x = x0; x < x1; ++x) {
            const int a = alphaRow[x];
            if (!a) { row0[x] = back0[x]; if (row1) row1[x] = back1[x]; continue; }
            const u16 c = srcRow[x];
            if (a == 31) { row0[x] = c; if (row1) row1[x] = c; continue; }
            constexpr u32 mask = 0x03E07C1F;
            const u32 fg = (c | (u32(c) << 16)) & mask;
            const u32 b0 = (back0[x] | (u32(back0[x]) << 16)) & mask, m0 = ((fg * a + b0 * (32 - a)) >> 5) & mask;
            row0[x] = u16(0x8000 | m0 | (m0 >> 16));
            if (row1) { const u32 b1 = (back1[x] | (u32(back1[x]) << 16)) & mask, m1 = ((fg * a + b1 * (32 - a)) >> 5) & mask; row1[x] = u16(0x8000 | m1 | (m1 >> 16)); }
        }
    }
    screen.publish(20 + y0, y1 - y0);
    return true;
}
static bool drawObjectRectShifted(const u16 *pixels, const u8 *alpha, int x0, int y0, int x1, int y1, int dx, int dy) {
    if (!dx && !dy) return drawObjectRect(pixels, alpha, x0, y0, x1, y1);
    return drawObjectRectFrom(pixels, alpha, W, 0, 0, W, H, x0, y0, x1, y1, dx, dy);
}

// ------------------------------------------------------------------ the case (gameCase.cpp, transcribed)
// The state gameCaseTick reads and its drawing (drawExterior, drawInterior,
// caseGround), with the product's two caches: the exterior raster kept while
// the pose holds, and the settled tray (GameCaseTrayCache).
struct CaseSim {
    int scale = 0, velocity = 0, yaw = -2000, zoom = 4096; u32 motionAge = 0;
    bool automatic = true, wanted = true, details = false;
    GameCaseHandling::Hands hands;
    GameCaseInterior::Motion interior; GameCaseInterior::Origin origin;
    GameCaseItem::Held held; GameCaseItem::Settle settle;
    bool quickLaunch = false; GameCaseQuickLaunch::Motion quickMotion;
    struct QuickSource { int scale = 0, velocity = 0, yaw = 0, zoom = 4096; u32 motionAge = 0; bool automatic = false, wanted = false; } quickSource;
    GameCartridgeLaunch::Motion launch; int closedYaw = 0;
    u32 vblank = 0;
    unsigned contentsFlags = 3;      // 1 manual, 2 authentic label
    bool fallbackReady = false;      // the built-in label when the card has none
    int tilt() const { return -420 + (automatic ? sinLerp(int(motionAge * 36)) / 56 : 0); }
    int lift() const { return GameCaseRaster::RestLift + (automatic ? sinLerp(int(motionAge * 36)) / 8 : 0); }
    int caseZoom() const { return quickLaunch ? 4096 : origin.captured ? origin.zoom : zoom; }   // caseZoomNow
#if RENDER_MODEL_LOOK
    // The POWER-tap look, on the closed case or on the piece held in Details.
    NavObject::Look look;
    bool canLook() const {                                                     // caseCanLook
        if (quickLaunch || launch.active()) return false;
        if (scale != 4096 || velocity != 0 || hands.busy()) return false;
        if (!interior.active()) return true;
        return interior.view == GameCaseInterior::View::Item && interior.hinge == 4096 && interior.extraction == 4096;
    }
    bool press(int holdTicks) { return look.press(canLook(), holdTicks); }     // gameCaseLook
    void handOverLook() {                                                      // handOverLook
        if (!look.yaw && !look.yawVel && !look.hold) return;
        if (!interior.active() && !quickLaunch && !launch.active()) { look.absorbInto(yaw); yaw &= 32767; }
        else if (interior.extraction && !launch.active()) look.absorbInto(held.yaw);
        else look = NavObject::Look{};
    }
    int lookLift() const { return look.liftQ8(); }
#else
    void handOverLook() {}
    int lookLift() const { return 0; }
#endif
    void input(int direction, bool newPress, int zoomDir) {                    // gameOverview.cpp's Details loop
        if (!details) return;
        if (direction || !automatic) turn(direction, !newPress);
        zoomBy(zoomDir);
    }
    void turn(int direction, bool heldKey) {                                   // gameCaseTurn
        if (interior.view == GameCaseInterior::View::Open) return;
        if (direction) handOverLook();
        automatic = false; hands.press(direction, heldKey);
    }
    void zoomBy(int direction) {                                               // gameCaseZoom
        if (direction) handOverLook();
        hands.zoom = direction; if (direction) automatic = false;
    }
    void take() {                                                              // gameCaseTake
        if (!details) return;
        handOverLook();
        if (!interior.active()) {
            origin.capture(yaw, tilt(), lift() + lookLift(), zoom, automatic, motionAge);
#if RENDER_MODEL_LOOK
            look.perk = look.perkVel = 0;
#endif
            closedYaw = ((yaw + 16384) & 32767) - 16384;
        }
        if (interior.view == GameCaseInterior::View::Closed) hands = {};
        interior.take();
        if (interior.view == GameCaseInterior::View::Item && !interior.extraction) held.pickUp();
    }
    void back() { handOverLook(); hands = {}; interior.back(); }                // gameCaseBack
    void choose(int item) { interior.choose(item); }
    void beginQuick(bool withCase) {                                           // gameCaseBeginQuickLaunch
        handOverLook();
        quickSource = {scale, velocity, yaw, zoom, motionAge, automatic, wanted};
        quickMotion = {}; quickMotion.withCase = withCase;
        quickLaunch = true; wanted = true; automatic = false;
        closedYaw = ((yaw + 16384) & 32767) - 16384; held = {};
        if (!withCase) scale = 0;
        interior.reset(); settle = {}; interior.view = GameCaseInterior::View::Item; interior.selected = 1;
        launch = {};
    }
    bool quickSettled() const { return quickLaunch && quickMotion.settled(); }
    void prepareLaunch() { handOverLook(); launch.begin(held.yaw, held.zoom, quickLaunch && !quickMotion.withCase ? 10 : 0); hands = {}; }   // gameCasePrepareLaunch
    void launchReady() { launch.ready(); }
    void tick() {                                                              // gameCaseTick's per-tick body
        ++vblank;
#if RENDER_MODEL_LOOK
        look.tick(canLook());
#endif
        if (quickLaunch) {
            if (!launch.active()) quickMotion.tick();
            interior.hinge = quickMotion.hinge(); interior.extraction = quickMotion.extraction();
            interior.view = GameCaseInterior::View::Item; interior.selected = 1;
            scale = quickMotion.withCase ? quickSource.scale : quickMotion.presence();
            zoom = quickMotion.withCase ? quickSource.zoom : 4096;
            if (launch.active()) { launch.tick(); if (quickMotion.withCase) launch.tick(); }
            return;
        }
        if (!quickLaunch) interior.setAvailable((contentsFlags & 1 ? 1u : 0u) | 2u);
        const bool wasInterior = interior.active();
        interior.tick();
        settle.tick(interior);
        const bool returned = wasInterior && !interior.active() && origin.captured;
        if (returned) { yaw = origin.yaw; zoom = origin.zoom; automatic = origin.automatic; motionAge = origin.motionAge; origin.clear(); hands = {}; }
        if (launch.active()) launch.tick();
        else if (interior.view == GameCaseInterior::View::Item) GameCaseItem::handFrame(hands, held, interior, automatic);
        const int target = wanted ? 4096 : 0;
        velocity += (target - scale) * 5 / 32 - velocity * 5 / 8;
        scale = std::clamp(scale + velocity, 0, 4352);
        if (target == 4096 && std::abs(target - scale) < 16 && std::abs(velocity) < 8) { scale = target; velocity = 0; }
        if (target == 0 && scale < 24 && std::abs(velocity) < 32) {
            scale = velocity = 0;
#if RENDER_MODEL_LOOK
            if (!wanted) look = NavObject::Look{};   // gone: nothing to carry
#endif
        }
        if (!interior.active() && !returned) {
            const auto moved = GameCaseHandling::caseFrame(hands, yaw, zoom);
            if (!moved.zoomed && automatic) zoom += std::abs(4096 - zoom) < 8 ? 4096 - zoom : (4096 - zoom) / 8;
            if (!moved.turned && automatic) {
                ++motionAge;
                const int phase = int(motionAge % GameCaseAutoMotion::Period);
                const int targetYaw = GameCaseAutoMotion::targetYaw(phase, sinLerp(GameCaseAutoMotion::waveAngle(phase)));
                yaw += (((targetYaw - yaw + 16384) & 32767) - 16384) / 4;
            }
        }
        yaw &= 32767;
    }
};
// gameCase.cpp's file-scope arena and caches.
alignas(4) static u16 frame[GameCaseRaster::Pixels]; alignas(4) static u8 alpha[GameCaseRaster::Pixels];   // as gameCase.cpp's
static GameCaseInteriorRaster::Scene renderScene;
static GameCaseTrayCache::Cache trayCache;
static GameCaseItem::ClipPatch clipPatch;
static GameCaseRaster::Pose cachedExteriorPose{};
static bool exteriorRasterValid = false;
static int cachedExteriorZoom = 0, cachedExteriorFloorZoom = 0;   // gameCase.cpp: the ground's inputs are in the key too
static bool sameExteriorPose(const GameCaseRaster::Pose &p) {
    const GameCaseRaster::Pose &q = cachedExteriorPose;
    return p.sinYaw == q.sinYaw && p.cosYaw == q.cosYaw && p.sinTilt == q.sinTilt && p.cosTilt == q.cosTilt && p.scale == q.scale && p.lift == q.lift && p.presence == q.presence;
}
static StageGround::Rect caseGround(const CaseSim &c, GameCaseInteriorRaster::Scene &scene, int restScale, int restLift) {   // caseGround
    RENDER_PHASE(1);
    int corners[16][3]; scene.caseCorners(corners);
    const StageGround::Rect r = scene.groundShadow(frame, alpha, corners, 16, StageGround::floorRow({GameCaseInteriorRaster::CaseFloorQ8}, c.caseZoom(), GameCaseInteriorRaster::CaseCamera), restScale, restLift);
    RENDER_PHASE(0);
    return r;
}
// gameCase.cpp's exteriorAlpha: what the last exterior picture wrote, while
// nothing else has written the arena since (RENDER_MODEL_WHOLE_CLEAR: the
// whole arena cleared every time, as before).
static StageGround::Rect exteriorAlpha;
static bool exteriorAlphaHeld = false;
static void exteriorAlphaAdd(const StageGround::Rect &r) {
    if (r.empty()) return;
    exteriorAlpha.x0 = std::min(exteriorAlpha.x0, r.x0); exteriorAlpha.y0 = std::min(exteriorAlpha.y0, r.y0);
    exteriorAlpha.x1 = std::max(exteriorAlpha.x1, r.x1); exteriorAlpha.y1 = std::max(exteriorAlpha.y1, r.y1);
}
#ifdef GAME_CASE_TRAY_DAMAGE
// gameCase.cpp's arenaChangedNow and the drawnOver/drawnOverAll bookkeeping.
static StageCompose::Damage arenaChangedNow;
static void drawnOver(const StageGround::Rect &r) { trayCache.drawnOver(r); arenaChangedNow.add(StageCompose::clipped(r)); }
static void drawnOverAll() { trayCache.drawnOverAll(); arenaChangedNow.everything(); }
static void arenaChanged() { trayCache.arenaChanged(); }
#else
struct NoDamage { void everything() {} void clear() {} };
static NoDamage arenaChangedNow;
static void drawnOver(const StageGround::Rect &) {}
static void drawnOverAll() {}
static void arenaChanged() {}
#endif
#ifdef STAGE_BANDS_ON
static StageUnder::Kept caseUnder;
static bool bandsDirect = STAGE_BANDS_ON, bandsLaid = false;   // laid: drawExterior has put the case on the stage itself
#endif
static void drawInterior(const CaseSim &c, const GameCaseRaster::Pose &base) {                                 // drawInterior
    using namespace GameCaseInteriorRaster;
    exteriorAlphaHeld = false;
    const int h = c.interior.hinge, e = c.interior.extraction;
    arenaChangedNow.everything();
    const int alignYaw = c.quickLaunch ? c.closedYaw * (4096 - h) / 4096 + 512 * h / 4096 : c.origin.yawAt(h);
    const int caseTilt = c.quickLaunch ? -300 + 1938 * GameCaseInterior::Origin::tiltEase(h) / 4096 : c.origin.tiltAt(h);
    const auto tray = GameCaseItem::openCase(itemTrig, base, h, alignYaw, caseTilt, !c.quickLaunch && c.origin.captured ? c.origin.lift : base.lift);
    const GameCaseRaster::Pose p = tray.pose;
    const u16 *manual = (c.contentsFlags & 1) ? contents : nullptr;
    const bool originalCard = (c.contentsFlags & 2) != 0;
    const u16 *cart = originalCard || c.fallbackReady ? contents + 2 * 128 * 128 : nullptr;
    auto &scene = renderScene;
    scene.count = 0; scene.overflowed = false; scene.offsetY = 0; scene.pose = p;
    GameCaseItem::openTray(scene, itemTrig, h);
    const int which = c.interior.selected;
    if (h != 4096) trayCache.invalidate();
    const bool trayShown = (!c.quickLaunch || c.quickMotion.withCase) && (!c.launch.active() || c.launch.casePresence() > 0);
    [[maybe_unused]] bool overTray = false;
    if (trayShown) {
        GameCaseTrayCache::Key cacheKey;
        cacheKey.pose = p;
        cacheKey.caseId = {'A', 'M', 'C', 'E', 0}; cacheKey.contentsId = {'A', 'M', 'C', 'E', 0};
        cacheKey.caseFlags = 7; cacheKey.contentsFlags = c.contentsFlags; cacheKey.readiness = 1u | (c.fallbackReady ? 2u : 0u) | 16u;
        cacheKey.occupied = (manual && !(which == 0 && e) ? 1u : 0u) | (!(which == 1 && e) ? 2u : 0u);
        RENDER_PHASE(4);
#if defined(STAGE_BANDS_ON) && NAV_SOFT_SHADOW
        if (bandsDirect && e && h == 4096 && !c.quickLaunch && !c.launch.active() && c.scale == 4096 && !(c.settle.halo && c.interior.selectable(which)) && !(which == 0 && c.settle.clips > 0)
            && trayCache.valid && trayCache.key == cacheKey && caseCovered.valid && !caseStageOffset && composeFields == 1) {
            bool fresh = false; overTray = trayCache.flatten(backdrop[0] + StageCompose::StageColumn, 256, 0, fresh);
            if (fresh) caseUnder.valid = false;
        }
#endif
#ifdef GAME_CASE_TRAY_DAMAGE
        StageCompose::Damage putBack;
        const bool restored = !overTray && h == 4096 && trayCache.restoreDamage(cacheKey, frame, alpha, putBack);
        if (restored) arenaChangedNow = putBack;
#else
        const bool restored = h == 4096 && trayCache.restore(cacheKey, frame, alpha);
#endif
        RENDER_PHASE(0);
        if (!restored && !overTray) {
            arenaChanged();
            RENDER_PHASE(7); memset(alpha, 0, sizeof(alpha)); RENDER_PHASE(0);
            if (!NAV_SOFT_SHADOW) caseGround(c, scene, p.scale, p.lift);
            RENDER_PHASE(2);
            const u16 *spine = art + 128 * 128 * 2;
            scene.casePanel(false, art + 128 * 128, plastic, spine);
            scene.casePanel(true, art, plastic, spine);
            scene.caseHinge(); scene.trayHardware();
            GameCaseItem::drawSeated(scene, itemTrig, tray, manual && !(which == 0 && e), !(which == 1 && e), manual, contents + 128 * 128, cart, !originalCard);
            RENDER_PHASE(3);
            scene.moving = h != 4096;
            [[maybe_unused]] const auto drawnTray = scene.draw(frame, alpha);
            RENDER_PHASE(1);
#if NAV_SOFT_SHADOW
            scene.shadowBehind(frame, alpha, drawnTray, int(int64_t(p.scale) * 4096 / std::max(1, c.caseZoom())), GameCaseRaster::RestLift);
#endif
            RENDER_PHASE(4);
            if (h == 4096 && !scene.overflowed) trayCache.save(cacheKey, frame, alpha);
            RENDER_PHASE(0);
        }
        if (c.launch.active()) { const int presence = c.launch.casePresence(); for (auto &a : alpha) a = u8(a * presence / 4096); drawnOverAll(); }
        if (c.settle.halo && c.interior.selectable(which)) {
            RENDER_PHASE(5);
            GameCaseRaster::Point points[4]; GameCaseItem::haloOutline(scene, p, which, points);
#ifdef GAME_CASE_TRAY_DAMAGE
            StageGround::Rect edges[4];
            halo(points, 20 + sinLerp(int(c.vblank * 200)) / 512, frame, alpha, GameCaseItem::Settle::shown(c.settle.halo), edges);
            for (const auto &r : edges) drawnOver(r);
#else
            halo(points, 20 + sinLerp(int(c.vblank * 200)) / 512, frame, alpha, GameCaseItem::Settle::shown(c.settle.halo));
#endif
            RENDER_PHASE(0);
        }
    } else { arenaChanged(); memset(alpha, 0, sizeof(alpha)); }
    if (!e) return;
    auto at = GameCaseItem::place(itemTrig, tray, which, e, c.held);
#if RENDER_MODEL_LOOK
    if (!c.launch.active() && (c.look.yaw || c.look.perk)) {
        // The POWER-tap look on the piece in hand: its own yaw turned by the look's, and the perk.
        const int ls = sinLerp(c.look.yaw & 32767), lc = cosLerp(c.look.yaw & 32767);
        const int sy = at.pose.sinYaw, cy = at.pose.cosYaw;
        at.pose.sinYaw = (sy * lc + cy * ls) >> 12; at.pose.cosYaw = (cy * lc - sy * ls) >> 12;
        at.pose.lift += c.look.liftQ8();
    }
#endif
    if (c.launch.active()) { const int turn = c.launch.angle(); at.pose.scale = c.launch.size(at.pose.scale); at.pose.sinYaw = sinLerp(turn); at.pose.cosYaw = cosLerp(turn); }
    if (c.launch.phase == GameCartridgeLaunch::Motion::Preparing && c.launch.frame == GameCartridgeLaunch::Align) at.pose.lift += sinLerp(int(c.vblank * 160)) / 12;
#if defined(NAV_SHARED_CAMERA) && !NAV_SHARED_CAMERA
    // lane/camera-kind: the piece in hand travels from the case's camera to its
    // own over the extraction, reversed on put-back.
    at.pose.camera = StageCamera::blend(GameCaseInteriorRaster::CaseCamera,
        StageCamera::profile(which == 0 ? StageCamera::Kind::Manual : StageCamera::Kind::Card), e);
#endif
    const bool clips = which == 0 && trayShown && c.settle.clips > 0;
    if (clips) { RENDER_PHASE(8); clipPatch.keep(scene, itemTrig, tray, frame, alpha); RENDER_PHASE(0); }
    scene.count = 0;
#if defined(STAGE_BANDS_ON) && NAV_SOFT_SHADOW
    if (overTray) {
        RENDER_PHASE(2); GameCaseItem::drawHeld(scene, at, which, manual, manual ? contents + 128 * 128 : nullptr, cart, !originalCard); RENDER_PHASE(3);
        caseUnder.strength = reinterpret_cast<uint32_t *>(frame); caseUnder.valid = caseUnder.valid && arenaIsUnder; trayCache.arenaChanged();
        StageBands::Stage stage{screen.field[0] + 20 * 256 + StageCompose::StageColumn, nullptr, trayCache.pixels, nullptr, nullptr, caseCovered, caseUnder};
        stage.backStride = W; stage.over = true;
        stage.law = StageShadow::law(GameCaseItem::heightOver(e, c.held.zoom), std::clamp(at.pose.presence, 0, 4096), StageShadow::OnCase);
#ifndef NO_CASE_GROUND                                          // (a desk switch: one law everywhere, as it was)
        const StageUnder::Ground ground{27, 118, GameCaseItem::beyondCase(e, c.held.zoom, std::clamp(at.pose.presence, 0, 4096))}; stage.ground = &ground;   // CaseStage::ground, the case at rest
#endif
        StageBands::draw<STAGE_HAND_DEEP>(scene, stage); arenaIsUnder = true;
        screen.publish(20 + stage.rowFirst, stage.rowLast - stage.rowFirst + 1, StageCompose::StageColumn + stage.colFirst, StageCompose::StageColumn + stage.colEnd);
        bandsLaid = true; RENDER_PHASE(0); return;
    }
#endif
#if NAV_SOFT_SHADOW
    {
        RENDER_PHASE(1);
        int corners[8][3]; GameCaseItem::groundPoints(scene, at, which, corners);
        const int fade = c.launch.active() ? 4096 - GameCartridgeLaunch::ease(c.launch.frame, 0, GameCartridgeLaunch::Align) : 4096;
        scene.pose = at.pose; scene.pose.presence = scene.pose.presence * fade / 4096;
        drawnOver(scene.shadowUnder(frame, alpha, corners, GameCaseItem::heightOver(e, c.held.zoom), at.nudgeX, c.launch.active() ? c.launch.travel() : 0));
        scene.pose = at.pose;
    }
#else
    {
        RENDER_PHASE(1);
        int corners[8][3]; GameCaseItem::groundPoints(scene, at, which, corners);
        const int fade = c.launch.active() ? 4096 - GameCartridgeLaunch::ease(c.launch.frame, 0, GameCartridgeLaunch::Align) : 4096;
        GameCaseRaster::Pose shadowPose = at.pose; shadowPose.presence = shadowPose.presence * fade / 4096; scene.pose = shadowPose;
#if defined(NAV_SHARED_CAMERA) && !NAV_SHARED_CAMERA
        // lane/camera-kind: its floor moves from the case's to its own with it.
        const int heldFloor = StageCamera::lerp(GameCaseInteriorRaster::CaseFloorQ8, which == 0 ? GameCaseInteriorRaster::ManualFloorQ8 : GameCaseInteriorRaster::CardFloorQ8, e);
        const int floorRow = StageGround::floorRow({heldFloor}, c.caseZoom() * c.held.zoom / 4096, at.pose.camera);
#else
        const int floorRow = StageGround::floorRow({GameCaseInteriorRaster::CaseFloorQ8}, c.caseZoom() * c.held.zoom / 4096, GameCaseInteriorRaster::CaseCamera);
#endif
        drawnOver(scene.groundShadow(frame, alpha, corners, 8, floorRow,
                                     at.pose.scale * 4096 / std::max(1, c.held.zoom), GameCaseRaster::RestLift, at.nudgeX, true));
        scene.pose = at.pose;
    }
#endif
    RENDER_PHASE(2);
    GameCaseItem::drawHeld(scene, at, which, manual, manual ? contents + 128 * 128 : nullptr, cart, !originalCard);
    if (c.launch.active()) { const int travel = c.launch.travel(); for (int f = 0; f < scene.count; ++f) for (auto &point : scene.faces[f].p) point.y += travel; }
    RENDER_PHASE(3);
#ifdef GAME_CASE_TRAY_DAMAGE
    scene.moving = e != 4096 || c.launch.active();
    drawnOver(scene.draw(frame, alpha));
#else
    scene.draw(frame, alpha);
#endif
    RENDER_PHASE(0);
    if (clips) {
        RENDER_PHASE(8); clipPatch.restore(frame, alpha, GameCaseItem::Settle::shown(c.settle.clips)); RENDER_PHASE(0);
        for (int k = 0; k < clipPatch.count; ++k) { const auto &r = clipPatch.regions[k]; drawnOver({r.x0, r.y0, r.x0 + r.w, r.y0 + r.h}); }
    }
    if (c.launch.active()) {
        if (c.launch.frame >= GameCartridgeLaunch::Align) { for (int y = GameCartridgeLaunch::SlotY; y < H; ++y) memset(alpha + y * W, 0, W); drawnOver({0, GameCartridgeLaunch::SlotY, W, H}); }
        if (c.launch.frame > GameCartridgeLaunch::Settle) { const int presence = c.launch.seatedPresence(); for (int i = 0; i < W * H; ++i) alpha[i] = u8(alpha[i] * presence / 4096); drawnOverAll(); }
        const int opacity = c.launch.slotPresence() * 25 / 4096, lip = GameCartridgeLaunch::SlotY;
        if (opacity) {
            for (int y = lip - 1; y <= lip + 1; ++y) for (int x = 69; x <= 123; ++x) {
                const int at2 = y * W + x;
                frame[at2] = y == lip - 1 ? GameCaseRaster::rgb(16, 18, 19) : GameCaseRaster::rgb(3, 5, 6); alpha[at2] = u8(opacity);
            }
            drawnOver({69, lip - 1, 124, lip + 2});
        }
    }
}
static void drawExterior(const CaseSim &c, const GameCaseRaster::Pose &pose) {                                // drawExterior
    trayCache.invalidate();
    arenaChangedNow.everything();
#ifdef STAGE_BANDS_ON
    const bool straight = NAV_SOFT_SHADOW && bandsDirect && caseCovered.valid && c.scale == 4096 && !caseStageOffset && pose.scale > 0;
#else
    constexpr bool straight = false;
#endif
    RENDER_PHASE(7);
#if defined(GAME_CASE_TRAY_DAMAGE) && !defined(RENDER_MODEL_WHOLE_CLEAR)   // (a base without either clears it all)
#ifdef STAGE_BANDS_ON
    if (straight) { exteriorAlphaHeld = false; caseUnder.strength = reinterpret_cast<uint32_t *>(frame); caseUnder.valid = caseUnder.valid && arenaIsUnder; } else
#endif
    if (exteriorAlphaHeld) {
        const int x0 = std::max(0, exteriorAlpha.x0), x1 = std::min(W, exteriorAlpha.x1);
        const int y0 = std::max(0, exteriorAlpha.y0), y1 = std::min(H, exteriorAlpha.y1);
#ifdef RENDER_MODEL_MUTANT_ALPHA_SHORT
        if (x0 < x1) for (int y = y0; y < y1 - 1; ++y) memset(alpha + y * W + x0, 0, size_t(x1 - x0));   // a deliberate mutant: the last row left
#else
        if (x0 < x1) for (int y = y0; y < y1; ++y) memset(alpha + y * W + x0, 0, size_t(x1 - x0));
#endif
    } else
#endif
    memset(alpha, 0, sizeof(alpha));
    RENDER_PHASE(0);
    if (!straight) { exteriorAlpha = StageGround::Rect{}; exteriorAlphaHeld = true; }
    if (pose.scale <= 0) return;
    auto &scene = renderScene;
    scene.count = 0; scene.overflowed = false; scene.offsetY = 0; scene.pose = pose;
    scene.hingeSin = 0; scene.hingeCos = 4096; scene.shift = 0; scene.offsetZ = 0;
    if (!NAV_SOFT_SHADOW) exteriorAlphaAdd(caseGround(c, scene, c.zoom, GameCaseRaster::RestLift));
    RENDER_PHASE(2);
    const u16 *spine = art + 128 * 128 * 2;
    scene.living = StageTurnLight::on; if (scene.living) scene.met = StageTurnLight::meet(pose);
    scene.casePanel(false, art + 128 * 128, nullptr, spine);
    scene.casePanel(true, art, nullptr, spine);
    RENDER_PHASE(3);
#ifdef STAGE_BANDS_ON
    scene.sleeveFront = art;
    if (bandsDirect && caseCovered.valid && c.scale == 4096 && !caseStageOffset) {
        static int16_t solidLeft[H], solidRight[H];
        StageBands::Stage stage{screen.field[0] + 20 * 256 + StageCompose::StageColumn, composeFields > 1 ? screen.field[1] + 20 * 256 + StageCompose::StageColumn : nullptr,
                                backdrop[0] + StageCompose::StageColumn, backdrop[1] + StageCompose::StageColumn, nullptr, caseCovered, caseUnder};
        stage.solidLeft = solidLeft; stage.solidRight = solidRight;
#if NAV_SOFT_SHADOW
        
        stage.law = StageShadow::law(StageShadow::heightOf(pose.scale, int(int64_t(pose.scale) * 4096 / std::max(1, c.zoom)), pose.lift, GameCaseRaster::RestLift), std::clamp(pose.presence, 0, 4096), StageShadow::Behind);
#endif
        StageBands::draw<false>(scene, stage); arenaIsUnder = true;
        screen.publish(20 + stage.rowFirst, stage.rowLast - stage.rowFirst + 1, StageCompose::StageColumn + stage.colFirst, StageCompose::StageColumn + stage.colEnd);
        bandsLaid = true;
    scene.living = false; RENDER_PHASE(0); return;
    }
#endif
#ifdef GAME_CASE_TRAY_DAMAGE
    scene.moving = false;
    const auto body = scene.draw(frame, alpha, /*convex*/STAGE_OVERHAUL); exteriorAlphaAdd(body);
    if (scene.living) scene.sleeveStreak(art, frame, alpha);
    scene.living = false;
    RENDER_PHASE(1);
#if NAV_SOFT_SHADOW
    exteriorAlphaAdd(scene.shadowBehind(frame, alpha, body, int(int64_t(pose.scale) * 4096 / std::max(1, c.zoom)), GameCaseRaster::RestLift));
    arenaChangedNow.covered = &StageShadow::Outline;
#endif
#else
    scene.draw(frame, alpha);
#endif
    RENDER_PHASE(0);
}
// gameCaseTick's picture, after its ticks: the pose, the raster (or its
// caches), and the composite.
static void caseFrame(const CaseSim &c) {
    const int tilt = -420 + (c.automatic ? sinLerp(int(c.motionAge * 36)) / 56 : 0);
    // The POWER-tap look turns and perks the closed case; with the case open it
    // belongs to the piece in hand (drawInterior), never to the tray.
    const bool lookOnCase = !c.interior.active() && !c.quickLaunch && !c.launch.active();
#if RENDER_MODEL_LOOK
    const int shownYaw = (c.yaw + (lookOnCase ? c.look.yaw : 0)) & 32767;
#else
    const int shownYaw = c.yaw;
#endif
    const int lift = GameCaseRaster::RestLift + (c.automatic ? sinLerp(int(c.motionAge * 36)) / 8 : 0) + (lookOnCase ? c.lookLift() : 0);
    const GameCaseRaster::Pose pose{sinLerp(shownYaw), cosLerp(shownYaw), sinLerp(tilt), cosLerp(tilt), c.scale * c.zoom / 4096, lift, c.scale};
    if (c.interior.active() || c.quickLaunch || c.launch.active()) {
        exteriorRasterValid = false;
        if (c.interior.active()) drawInterior(c, pose); else drawExterior(c, pose);
    } else if (exteriorRasterValid && sameExteriorPose(pose) && cachedExteriorZoom == c.zoom && cachedExteriorFloorZoom == c.caseZoom()) {
        arenaChangedNow.clear();
    } else {
        drawExterior(c, pose);
        cachedExteriorPose = pose; cachedExteriorZoom = c.zoom; cachedExteriorFloorZoom = c.caseZoom(); exteriorRasterValid = true;
    }
#ifdef STAGE_BANDS_ON
    if (bandsLaid) { bandsLaid = false; RENDER_PHASE(0); return; }
#endif
    RENDER_PHASE(6);
#ifdef GAME_CASE_TRAY_DAMAGE
    drawGameCase(frame, alpha, c.scale, c.launch.active() ? c.launch.stageOffset() : 0, &arenaChangedNow);
#else
    drawGameCase(frame, alpha, c.scale, c.launch.active() ? c.launch.stageOffset() : 0);
#endif
    RENDER_PHASE(0);
}
static void resetCase() {
    memset(frame, 0, sizeof frame); memset(alpha, 0, sizeof alpha);
    trayCache.invalidate(); exteriorRasterValid = false; caseStageOffset = 0; exteriorAlphaHeld = false;
    screen.reset(); stageChanged();
}
// ------------------------------------------------------------------ the objects (navObjectScene.cpp, transcribed)
static Source sourceFor(Kind k) {
    Source s; s.material = boxTile; s.materialPalette = boxPal; s.materialColours = 16;
    const int i = k == Kind::Folder ? 0 : k == Kind::App ? 4 : 1;
    s.icon = icons[i]; s.iconPalette = pals[i];
    return s;
}
static void attach3(State &st) {
    NavFolderContents::Sample smp; smp.ready = true; smp.count = 3; smp.empty = false; smp.unknown = false;
    for (int i = 0; i < 3; ++i) { smp.children[i].kind = NavFolderContents::Kind::File; smp.children[i].hasIcon = true;
        memcpy(smp.children[i].icon, icons[1 + i], 512); memcpy(smp.children[i].palette, pals[1 + i], 32); }
    for (Slot *slot : {&st.staging(), &st.current()}) if (slot->kind == Kind::Folder && st.attachChildren(slot->id, slot->generation, smp)) return;
}
struct ObjScene {
    State *st = new State;
    Batch batch;
    Rect lastRect, placedRect, lastGroundRect;
    int lastShiftX = 0, lastShiftY = 0, lastVariant = 0, lastGroundShiftX = 0;
#if RENDER_MODEL_FACE
    // The selected folder's face follows its bottom tile (navFolderFace.h):
    // `tile` is what the tile shows this tick (the drive steps it).
    NavFolderFace::Binding face; NavFolderFace::Frame tile;
#endif
    GroundLayer groundLayer;
    struct RattleCache {                                                       // navObjectScene.cpp RattleCache
        u16 *px = nullptr; u8 *al = nullptr;
        Rect rect; int w = 0, h = 0;
        bool ready[3] = {}; bool failed = false; uint32_t key = 0;
        const u16 *planePx(int v) const { return px + size_t(v) * w * h; }
        const u8 *planeAl(int v) const { return al + size_t(v) * w * h; }
        void release() { free(px); free(al); px = nullptr; al = nullptr; ready[0] = ready[1] = ready[2] = false; failed = false; key = 0; rect = Rect{}; w = h = 0; }
    } rattle;
    ~ObjScene() { rattle.release(); delete st; }
#if OBJECT_UNDER
    ObjectUnder::Kept under; bool straight = false;                            // navObjectScene.cpp, the same
    void shadowIntoArena() {
        if (!straight) return;
        straight = false; const Rect &b = groundLayer.body; if (b.empty()) return;
        const StageGround::Rect r = StageShadow::behind({b.x0, b.y0, b.x1, b.y1}, groundLayer.law, frame, alpha);
        if (!r.empty()) { lastRect.add(r.x0, r.y0); lastRect.add(r.x1 - 1, r.y1 - 1); }
    }
#endif
    static Rect shifted(Rect r, int dx, int dy) { if (!r.empty()) { r.x0 += dx; r.x1 += dx; r.y0 += dy; r.y1 += dy; } return r; }
    void groundReset() {
        groundLayer = GroundLayer{}; lastGroundRect = Rect{}; lastGroundShiftX = 0;
#if OBJECT_UNDER
        straight = false;
#endif
    }
    void composeGround(int shiftX, bool force) {                               // composeGround
        if (!force && !groundLayer.changed && shiftX == lastGroundShiftX) return;
        Rect touched = shifted(groundLayer.valid ? groundLayer.rect : Rect{}, shiftX, 0);
        touched.unite(shifted(lastGroundRect, lastGroundShiftX, 0));
        if (!touched.empty() && !drawObjectRectShifted(frame, alpha, touched.x0, touched.y0, touched.x1, touched.y1, shiftX, 0)) return;
        lastGroundRect = groundLayer.valid ? groundLayer.rect : Rect{}; lastGroundShiftX = shiftX;
    }
    void rattleKeep(int v) {                                                   // rattleKeep
        u16 *dp = rattle.px + size_t(v) * rattle.w * rattle.h; u8 *da = rattle.al + size_t(v) * rattle.w * rattle.h;
        for (int y = 0; y < rattle.h; ++y) {
            const int ay = rattle.rect.y0 + y;
#if OBJECT_UNDER
            if (!(rattle.w & 3)) {
                typedef StageRuns::Word Word; const int at = ay * W + rattle.rect.x0;
                StageRuns::copy(reinterpret_cast<Word *>(dp + y * rattle.w), reinterpret_cast<const Word *>(frame + at), rattle.w >> 1);
                StageRuns::copy(reinterpret_cast<Word *>(da + y * rattle.w), reinterpret_cast<const Word *>(alpha + at), rattle.w >> 2);
                continue;
            }
#endif
            memcpy(dp + y * rattle.w, frame + ay * W + rattle.rect.x0, rattle.w * sizeof(u16));
            memcpy(da + y * rattle.w, alpha + ay * W + rattle.rect.x0, rattle.w);
        }
        rattle.ready[v] = true;
    }
    void rattlePrepare(uint32_t key) {                                         // rattlePrepare
        if (rattle.failed) return;
        if (rattle.key != key) { rattle.release(); rattle.key = key; }
        if (!rattle.px) {
            if (lastRect.empty()) { rattle.failed = true; return; }
            Rect r = lastRect;
            r.x0 = std::max(0, r.x0 - 4); r.y0 = std::max(0, r.y0 - 6);
            r.x1 = std::min(W, r.x1 + 4); r.y1 = std::min(H, r.y1 + 2);
#if OBJECT_UNDER
            r.x0 &= ~3; r.x1 = (r.x1 + 3) & ~3;
#endif
            rattle.rect = r; rattle.w = r.x1 - r.x0; rattle.h = r.y1 - r.y0;
            const size_t n = size_t(rattle.w) * rattle.h;
            rattle.px = (u16 *)malloc(n * 3 * sizeof(u16)); rattle.al = (u8 *)malloc(n * 3);
            if (!rattle.px || !rattle.al) { rattle.release(); rattle.failed = true; return; }
            rattleKeep(0);
            return;
        }
        for (int v = 1; v <= 2; ++v) {
            if (rattle.ready[v]) continue;
            Slot &o = st->current();
            int saveLift[Source::MaxChildren], saveSpin[Source::MaxChildren];
            for (int ci = 0; ci < Source::MaxChildren; ++ci) {
                saveLift[ci] = o.sheetLift[ci]; saveSpin[ci] = o.sheetSpin[ci];
                int dLift, dSpin; rattleOffsets(v, ci, dLift, dSpin);
                o.sheetLift[ci] += dLift; o.sheetSpin[ci] += dSpin;
            }
            const Rect drawn = paint(*st, batch, trig, frame, alpha, rattle.rect, PaintAll, &groundLayer);
            for (int ci = 0; ci < Source::MaxChildren; ++ci) { o.sheetLift[ci] = saveLift[ci]; o.sheetSpin[ci] = saveSpin[ci]; }
            rattleKeep(v);
            lastRect.unite(drawn); lastRect.unite(rattle.rect);
            return;
        }
    }
    // navObjectTick (navObjectScene.cpp), with the backdrop ready, no trace,
    // and no listing hold (navTransitionHolding() false). elapsed: the screen's refreshes since the last picture (Home: 2 or 3).
    bool tick(int elapsed = 1) {
        exteriorAlphaHeld = false;   // gameCase.cpp: the object scene writes the same arena
        RENDER_PHASE(11);
#if RENDER_MODEL_FACE
        if (face.bound()) face.refresh(*st, tile);   // before the tick, so a frame the tile stepped to lands in this paint
#endif
        const bool active = st->tick(elapsed, true);
        RENDER_PHASE(0);
        if (!active) {
            if (st->lastPaintValid) {
                memset(alpha, 0, GameCaseRaster::Pixels); drawGameCase(frame, alpha, 0, 0);
                st->lastPaintValid = false; lastRect = placedRect = Rect{}; lastShiftX = lastShiftY = lastVariant = 0; rattle.release(); groundReset();
                return true;
            }
            return false;
        }
        const uint32_t key = st->paintKey();
        const Placement place = chargePlacement(st->leaving, st->crouch, st->hop, st->charge);
#if RENDER_MODEL_LOOK
        // Back's arrow is pre-rendered, so its POWER-tap look is a lean by placement.
        const bool backLook = st->current().kind == Kind::Back;
        const int shiftX = place.dx + (backLook ? st->look.placeX() : 0), shiftY = place.dy + (backLook ? st->look.placeY() : 0);
#else
        const int shiftX = place.dx, shiftY = place.dy;
#endif
        const bool charging = st->leaving && st->hop == 0 && st->crouch == CrouchTicks;
        if (!charging && rattle.px) rattle.release();
#if OBJECT_UNDER
        if (charging) shadowIntoArena();
#endif
        if (charging && st->lastPaintValid && key == st->lastPaintKey) rattlePrepare(key);
        int variant = charging ? chargeRattle(st->leaving, st->crouch, st->hop, st->charge) : 0;
        if (!rattle.ready[variant]) variant = 0;
        auto replace = [&]() {
            if ((shiftX == lastShiftX && shiftY == lastShiftY && variant == lastVariant) || !st->lastPaintValid) return;
#if OBJECT_UNDER
            shadowIntoArena();
#endif
            const bool fromPlanes = charging && rattle.ready[0];
            const Rect src = fromPlanes ? rattle.rect : lastRect;
            Rect touched = shifted(src, shiftX, shiftY); touched.unite(shifted(placedRect.empty() ? lastRect : placedRect, lastShiftX, lastShiftY));
            const bool ok = fromPlanes
                ? drawObjectRectFrom(rattle.planePx(variant), rattle.planeAl(variant), rattle.w, rattle.rect.x0, rattle.rect.y0, rattle.w, rattle.h,
                                     touched.x0, touched.y0, touched.x1, touched.y1, shiftX, shiftY)
                : drawObjectRectShifted(frame, alpha, touched.x0, touched.y0, touched.x1, touched.y1, shiftX, shiftY);
            if (ok) { lastShiftX = shiftX; lastShiftY = shiftY; lastVariant = fromPlanes ? variant : 0; placedRect = src; }
            composeGround(shiftX, false);
        };
        if (st->lastPaintValid && key == st->lastPaintKey) {
            if (shiftX == lastShiftX && shiftY == lastShiftY && variant == lastVariant) return true;
            replace(); return true;
        }
        if (!st->lastPaintValid) { memset(alpha, 0, GameCaseRaster::Pixels); groundReset(); }
        RENDER_PHASE(9);
#if OBJECT_UNDER
        const Kind kind = st->current().kind;
        groundLayer.apart = st->lastPaintValid && !charging && !shiftX && !shiftY && !lastShiftX && !lastShiftY && !lastVariant
                            && (kind == Kind::Folder || kind == Kind::App) && composeFields == 1 && !caseStageOffset;
        groundLayer.law = StageShadow::Law{}; groundLayer.body = Rect{};
#endif
        const Rect drawn = paint(*st, batch, trig, frame, alpha, lastRect, PaintAll, &groundLayer);
        RENDER_PHASE(10);
        Rect touched = shifted(drawn, shiftX, shiftY); touched.unite(shifted(placedRect.empty() ? lastRect : placedRect, lastShiftX, lastShiftY)); touched.unite(shifted(lastRect, lastShiftX, lastShiftY));
        bool full = !st->lastPaintValid;
        int placedX = shiftX, placedY = shiftY;
#if OBJECT_UNDER
        Rect onStage = drawn;
        if (groundLayer.apart) {
            stageChanged();
            if (!straight) { Rect was = placedRect; was.unite(lastRect); under.begin({was.x0, was.y0, was.x1, was.y1}); }
            const Rect &b = groundLayer.body;
            const StageGround::Rect sent = ObjectUnder::draw({screen.field[0] + 20 * 256, backdrop[0], nullptr}, frame, alpha, {b.x0, b.y0, b.x1, b.y1}, groundLayer.law, groundLayer.solid, under);
            if (sent.y0 < sent.y1) screen.publish(20 + sent.y0, sent.y1 - sent.y0);
            const StageGround::Rect r = under.touched(); onStage = Rect{}; if (!r.empty()) { onStage.add(r.x0, r.y0); onStage.add(r.x1 - 1, r.y1 - 1); }
            straight = true;
        } else
#endif
        if (!full && !drawObjectRectShifted(frame, alpha, touched.x0, touched.y0, touched.x1, touched.y1, shiftX, shiftY)) full = true;
        if (!full) composeGround(shiftX, false);
        if (full) { drawGameCase(frame, alpha, Max, 0); placedX = placedY = 0; lastGroundRect = groundLayer.valid ? groundLayer.rect : Rect{}; lastGroundShiftX = 0; }
        RENDER_PHASE(0);
        lastRect = drawn; lastShiftX = placedX; lastShiftY = placedY; lastVariant = 0; placedRect = drawn; st->lastPaintKey = key; st->lastPaintValid = true;
#if OBJECT_UNDER
        if (!groundLayer.apart) straight = false;
        if (straight) placedRect = onStage;
#endif
        return true;
    }
};
